// ESP32 family: setup over Bluetooth (BLE GATT) and the "Nano-XXXX" hotspot page, claim over HTTPS,
// then MQTT over secure WebSocket (ESP-IDF esp-mqtt, certificates checked with the built-in CA bundle).
// Needs the Arduino-ESP32 core 3.x. Partition scheme: one with ≥1.9 MB app space (e.g. "Minimal SPIFFS").
#if defined(ARDUINO_ARCH_ESP32)
#include "NanoCloud.h"
#include "NanoPortal.h"
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Preferences.h>
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "mqtt_client.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#if NANO_HAS_BLE
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLE2902.h>
#endif

#if !defined(ESP_ARDUINO_VERSION_MAJOR) || ESP_ARDUINO_VERSION_MAJOR < 3
#error "NanoCloud needs the ESP32 Arduino core 3.0 or newer (Boards Manager → esp32 by Espressif)."
#endif

// UUIDs shared with the Nano Cloud app (web/lib/ble.ts)
#define NANO_SVC   "6e616e6f-0001-4c0d-b10e-6e616e6f636c"
#define NANO_INFO  "6e616e6f-0002-4c0d-b10e-6e616e6f636c"
#define NANO_PROV  "6e616e6f-0003-4c0d-b10e-6e616e6f636c"
#define NANO_STAT  "6e616e6f-0004-4c0d-b10e-6e616e6f636c"
#define NANO_NETS  "6e616e6f-0005-4c0d-b10e-6e616e6f636c"

namespace {
enum Phase : uint8_t { P_SETUP, P_JOIN, P_CLAIM, P_RUN };

struct Msg { char key[48]; char data[400]; uint16_t len; };

struct Ctx {
  NanoCloud *nano = nullptr;
  Preferences prefs;
  Phase phase = P_SETUP;
  // saved link
  String ssid, pass, devId, token, mqttUrl, cloud;
  // setup in progress
  String pSsid, pPass, pCode, pCloud;
  volatile bool pending = false;
  String stage = "waiting", detail;
  unsigned long joinStart = 0, doneAt = 0, lastStatus = 0, lastWifiTry = 0;
  volatile uint8_t lastReason = 0;
  // hotspot portal
  WebServer *web = nullptr;
  DNSServer *dns = nullptr;
  String apName;
  String netsJson = "[]";
  unsigned long lastScan = 0;
  // mqtt
  esp_mqtt_client_handle_t mqtt = nullptr;
  volatile bool mqttUp = false, justConnected = false;
  QueueHandle_t inbox = nullptr;
  String willTopic, downPrefix, fw;
#if NANO_HAS_BLE
  BLECharacteristic *stat = nullptr, *nets = nullptr;
  bool bleOn = false;
#endif
} C;

String chipName() { return String(ESP.getChipModel()); }
String macStr() { return WiFi.macAddress(); }
bool privateHost(const String &url) {
  int s = url.indexOf("://"); String h = url.substring(s < 0 ? 0 : s + 3);
  return h.startsWith("192.168.") || h.startsWith("10.") || h.startsWith("172.") || h.startsWith("localhost");
}

// ---------- HTTPS (claim) ----------
int httpPostJson(const String &url, const String &body, String &out) {
  esp_http_client_config_t c = {};
  c.url = url.c_str();
  c.method = HTTP_METHOD_POST;
  c.timeout_ms = 15000;
  if (url.startsWith("https")) c.crt_bundle_attach = esp_crt_bundle_attach;
  esp_http_client_handle_t h = esp_http_client_init(&c);
  if (!h) return -1;
  esp_http_client_set_header(h, "Content-Type", "application/json");
  esp_http_client_set_header(h, "User-Agent", "NanoCloud-Arduino/" NANO_CLOUD_VERSION);
  int status = -1;
  if (esp_http_client_open(h, body.length()) == ESP_OK) {
    esp_http_client_write(h, body.c_str(), body.length());
    esp_http_client_fetch_headers(h);
    status = esp_http_client_get_status_code(h);
    char buf[256]; int n;
    while ((n = esp_http_client_read(h, buf, sizeof buf)) > 0 && out.length() < 4096) out.concat(buf, n);
  }
  esp_http_client_close(h);
  esp_http_client_cleanup(h);
  return status;
}

void setStage(const String &stage, const String &detail = "") {
  C.stage = stage; C.detail = detail;
  if (C.nano) C.nano->_log("setup: %s %s", stage.c_str(), detail.c_str());
#if NANO_HAS_BLE
  if (C.bleOn && C.stat) {
    String j = "{\"stage\":\"" + stage + "\"" + (detail.length() ? ",\"detail\":\"" + detail + "\"" : String("")) + "}";
    C.stat->setValue(j.c_str());
    C.stat->notify();
  }
#endif
}

// Wi-Fi gives a reason when it drops or can't join: turn it into what the app explains to people
void onWifiEvent(arduino_event_id_t ev, arduino_event_info_t info) {
  if (ev == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) C.lastReason = info.wifi_sta_disconnected.reason;
}
const char *reasonCode(uint8_t r) {
  switch (r) {
    case WIFI_REASON_AUTH_FAIL: case WIFI_REASON_HANDSHAKE_TIMEOUT: case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_AUTH_EXPIRE: case WIFI_REASON_MIC_FAILURE: return "wifi_password";
    default: return "wifi_not_found";
  }
}

// ---------- the hotspot setup page ----------
void scanJson() {
  int n = WiFi.scanComplete();
  if (n == WIFI_SCAN_RUNNING) return;
  if (n >= 0) {
    JsonDocument d; JsonArray a = d.to<JsonArray>();
    for (int i = 0; i < n && i < 20; i++) {
      if (!WiFi.SSID(i).length()) continue;
      JsonObject o = a.add<JsonObject>();
      o["ssid"] = WiFi.SSID(i); o["rssi"] = WiFi.RSSI(i); o["secure"] = WiFi.encryptionType(i) != WIFI_AUTH_OPEN; o["band"] = "2.4";
    }
    C.netsJson = ""; serializeJson(d, C.netsJson);
    WiFi.scanDelete();
#if NANO_HAS_BLE
    if (C.nets) { String s = C.netsJson.length() > 500 ? C.netsJson.substring(0, C.netsJson.lastIndexOf(",{", 480)) + "]" : C.netsJson; C.nets->setValue(s.c_str()); }
#endif
  }
  if (millis() - C.lastScan > 15000 && C.phase == P_SETUP) { C.lastScan = millis(); WiFi.scanNetworks(true); }
}

void portalStart() {
  C.web = new WebServer(80);
  C.dns = new DNSServer();
  C.dns->start(53, "*", WiFi.softAPIP());
  C.web->on("/", HTTP_GET, [] { C.web->sendHeader("Cache-Control", "no-store"); C.web->send_P(200, "text/html", NANO_PORTAL_HTML); });
  C.web->on("/scan", HTTP_GET, [] { C.web->send(200, "application/json", C.netsJson); });
  C.web->on("/state", HTTP_GET, [] {
    C.web->send(200, "application/json", "{\"stage\":\"" + C.stage + "\",\"detail\":\"" + C.detail + "\"}");
  });
  C.web->on("/connect", HTTP_POST, [] {
    C.pSsid = C.web->arg("ssid"); C.pPass = C.web->arg("pass"); C.pCode = C.web->arg("code"); C.pCloud = C.web->arg("cloud");
    C.pending = C.pSsid.length() > 0 && C.pCode.length() > 0;
    C.web->send(200, "application/json", "{\"ok\":true}");
  });
  // phones probe these to detect a captive portal: send them to the setup page
  C.web->onNotFound([] { C.web->sendHeader("Location", "http://192.168.4.1/", true); C.web->send(302, "text/plain", ""); });
  C.web->begin();
}

void portalStop() {
  if (C.web) { C.web->stop(); delete C.web; C.web = nullptr; }
  if (C.dns) { C.dns->stop(); delete C.dns; C.dns = nullptr; }
}

// ---------- Bluetooth setup ----------
#if NANO_HAS_BLE
class ProvCb : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic *c) override {
    String v = String(c->getValue().c_str());
    JsonDocument d;
    if (deserializeJson(d, v)) { setStage("failed", "bad_request"); return; }
    C.pSsid = d["ssid"] | ""; C.pPass = d["password"] | ""; C.pCode = d["code"] | ""; C.pCloud = d["cloud"] | "";
    C.pending = C.pSsid.length() > 0 && C.pCode.length() > 0;
  }
};
class ServerCb : public BLEServerCallbacks {
  void onDisconnect(BLEServer *s) override { if (C.bleOn) s->startAdvertising(); }
};

void bleStart(const String &name, const String &info) {
  BLEDevice::init(name.c_str());
  BLEDevice::setMTU(247);
  BLEServer *srv = BLEDevice::createServer();
  srv->setCallbacks(new ServerCb());
  BLEService *svc = srv->createService(BLEUUID(NANO_SVC), 20);
  BLECharacteristic *ci = svc->createCharacteristic(NANO_INFO, BLECharacteristic::PROPERTY_READ);
  ci->setValue(info.c_str());
  C.nets = svc->createCharacteristic(NANO_NETS, BLECharacteristic::PROPERTY_READ);
  C.nets->setValue(C.netsJson.c_str());
  BLECharacteristic *cp = svc->createCharacteristic(NANO_PROV, BLECharacteristic::PROPERTY_WRITE);
  cp->setCallbacks(new ProvCb());
  C.stat = svc->createCharacteristic(NANO_STAT, BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY);
  C.stat->addDescriptor(new BLE2902());
  C.stat->setValue("{\"stage\":\"waiting\"}");
  svc->start();
  BLEAdvertising *adv = BLEDevice::getAdvertising();
  adv->addServiceUUID(NANO_SVC);
  adv->setScanResponse(true);
  BLEDevice::startAdvertising();
  C.bleOn = true;
}
void bleStop() {
  if (!C.bleOn) return;
  C.bleOn = false; C.stat = C.nets = nullptr;
  BLEDevice::deinit(true);     // frees the Bluetooth memory for TLS
}
#endif

// ---------- MQTT ----------
void mqttEvent(void *arg, esp_event_base_t, int32_t id, void *data) {
  auto *e = (esp_mqtt_event_handle_t)data;
  switch ((esp_mqtt_event_id_t)id) {
    case MQTT_EVENT_CONNECTED: C.mqttUp = true; C.justConnected = true; break;
    case MQTT_EVENT_DISCONNECTED: C.mqttUp = false; break;
    case MQTT_EVENT_DATA: {
      if (e->current_data_offset != 0 || e->data_len != e->total_data_len) break;   // ignore oversized/multipart
      String topic; topic.concat(e->topic, e->topic_len);
      if (!topic.startsWith(C.downPrefix)) break;
      Msg m; memset(&m, 0, sizeof m);
      strncpy(m.key, topic.c_str() + C.downPrefix.length(), sizeof m.key - 1);
      m.len = min((int)sizeof m.data - 1, e->data_len);
      memcpy(m.data, e->data, m.len);
      xQueueSend(C.inbox, &m, 0);          // handled on the loop task (nano.run), so user code is safe
      break;
    }
    default: break;
  }
}

void mqttStart() {
  if (C.mqtt) return;
  if (!C.inbox) C.inbox = xQueueCreate(8, sizeof(Msg));
  C.willTopic = "nano/" + C.devId + "/status";
  C.downPrefix = "nano/" + C.devId + "/down/";
  esp_mqtt_client_config_t cfg = {};
  cfg.broker.address.uri = C.mqttUrl.c_str();
  if (C.mqttUrl.startsWith("wss") || C.mqttUrl.startsWith("mqtts")) cfg.broker.verification.crt_bundle_attach = esp_crt_bundle_attach;
  cfg.credentials.username = C.devId.c_str();
  cfg.credentials.client_id = C.devId.c_str();
  cfg.credentials.authentication.password = C.token.c_str();
  cfg.session.keepalive = 30;
  cfg.session.last_will.topic = C.willTopic.c_str();
  cfg.session.last_will.msg = "{\"online\":false}";
  cfg.session.last_will.qos = 1;
  cfg.session.last_will.retain = 1;
  cfg.network.reconnect_timeout_ms = 5000;
  cfg.buffer.size = 2048;
  C.mqtt = esp_mqtt_client_init(&cfg);
  esp_mqtt_client_register_event(C.mqtt, MQTT_EVENT_ANY, mqttEvent, nullptr);
  esp_mqtt_client_start(C.mqtt);
  C.nano->_log("connecting to %s as %s", C.mqttUrl.c_str(), C.devId.c_str());
}

void publishStatus() {
  if (!C.mqtt || !C.mqttUp) return;
  char b[256];
  snprintf(b, sizeof b, "{\"online\":true,\"fw\":\"%s\",\"rssi\":%d,\"ip\":\"%s\",\"board\":\"esp32\",\"chip\":\"%s\",\"lib\":\"%s\",\"heap\":%u}",
           C.fw.c_str(), WiFi.RSSI(), WiFi.localIP().toString().c_str(), chipName().c_str(), NANO_CLOUD_VERSION, (unsigned)ESP.getFreeHeap());
  esp_mqtt_client_publish(C.mqtt, C.willTopic.c_str(), b, 0, 1, 1);
}
}  // namespace

// ---------- the board's side of NanoCloud ----------
struct NanoPlatform {
  static void setState(NanoCloud *n, NanoCloud::State s) { n->_state = s; }
  static const char *fw(NanoCloud *n) { return n->_fw; }
  static const char *type(NanoCloud *n) { return n->_type; }
  static String cloud(NanoCloud *n) { return n->_cloud; }
  static void setId(NanoCloud *n, const String &id) { strncpy(n->_deviceId, id.c_str(), sizeof n->_deviceId - 1); }
};

void NanoCloud::platformBegin() {
  C.nano = this;
  C.fw = _fw;
  WiFi.onEvent(onWifiEvent);
  C.prefs.begin("nanocloud", false);
  C.ssid = C.prefs.getString("ssid", ""); C.pass = C.prefs.getString("pass", "");
  C.devId = C.prefs.getString("id", ""); C.token = C.prefs.getString("token", "");
  C.mqttUrl = C.prefs.getString("mqtt", ""); C.cloud = C.prefs.getString("cloud", _cloud);
  if (C.ssid.length() && C.devId.length() && C.token.length() && C.mqttUrl.length()) {
    NanoPlatform::setId(this, C.devId);
    _log("linked as %s; joining \"%s\"", C.devId.c_str(), C.ssid.c_str());
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(C.ssid.c_str(), C.pass.c_str());
    C.phase = P_RUN; _state = CONNECTING;
    return;
  }
  // first boot (or after a reset): setup mode
  uint8_t mac[6]; WiFi.macAddress(mac);
  char name[16]; snprintf(name, sizeof name, "Nano-%02X%02X", mac[4], mac[5]);
  C.apName = name;
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(name);
  delay(100);
  WiFi.scanNetworks(true); C.lastScan = millis();
  portalStart();
#if NANO_HAS_BLE
  JsonDocument d;
  d["type"] = _type; d["board"] = "esp32"; d["chip"] = chipName(); d["mac"] = macStr(); d["fw"] = _fw; d["lib"] = NANO_CLOUD_VERSION;
  String info; serializeJson(d, info);
  bleStart(C.apName, info);
#endif
  C.phase = P_SETUP; _state = SETUP;
  _log("setup mode: join the Wi-Fi \"%s\" or use Bluetooth in the Nano Cloud app", name);
}

void NanoCloud::platformRun() {
  // ---- setup: hotspot page, Bluetooth, joining Wi-Fi, claiming
  if (C.phase == P_SETUP || C.phase == P_JOIN || C.phase == P_CLAIM) {
    if (C.dns) C.dns->processNextRequest();
    if (C.web) C.web->handleClient();
    scanJson();
    if (C.pending && C.phase == P_SETUP) {
      C.pending = false;
      C.lastReason = 0;
      setStage("wifi");
      _state = CONNECTING;
      WiFi.disconnect(false, false);
      WiFi.begin(C.pSsid.c_str(), C.pPass.c_str());
      C.joinStart = millis(); C.phase = P_JOIN;
    }
    if (C.phase == P_JOIN) {
      if (WiFi.status() == WL_CONNECTED) { setStage("cloud"); C.phase = P_CLAIM; }
      else if ((C.lastReason && millis() - C.joinStart > 4000) || millis() - C.joinStart > 25000) {
        setStage("failed", C.lastReason ? reasonCode(C.lastReason) : "wifi_not_found");
        WiFi.disconnect(false, false);
        C.phase = P_SETUP; _state = SETUP;
      }
    }
    if (C.phase == P_CLAIM) {
      String base = C.pCloud.length() ? C.pCloud : NanoPlatform::cloud(this);
      while (base.endsWith("/")) base.remove(base.length() - 1);
      JsonDocument d;
      d["code"] = C.pCode; d["board"] = "esp32"; d["chip"] = chipName(); d["mac"] = macStr(); d["fw"] = _fw;
      String body, out; serializeJson(d, body);
      int st = httpPostJson(base + "/api/device/v1/claim", body, out);
      JsonDocument r; deserializeJson(r, out);
      if (st == 200 && r["deviceId"].is<const char *>()) {
        C.devId = r["deviceId"].as<const char *>(); C.token = r["token"].as<const char *>(); C.mqttUrl = r["mqtt"]["url"] | "";
        C.ssid = C.pSsid; C.pass = C.pPass; C.cloud = base;
        C.prefs.putString("ssid", C.ssid); C.prefs.putString("pass", C.pass); C.prefs.putString("id", C.devId);
        C.prefs.putString("token", C.token); C.prefs.putString("mqtt", C.mqttUrl); C.prefs.putString("cloud", C.cloud);
        NanoPlatform::setId(this, C.devId);
        setStage("done");
        C.doneAt = millis(); C.phase = P_RUN;     // keep the hotspot a few seconds so its page can show "Connected"
        mqttStart();
      } else {
        const char *why = st == 404 ? "bad_code" : st == 410 ? "code_expired" : st == 409 ? "bad_code" : st < 0 ? (privateHost(base) ? "cloud_unreachable" : "no_internet") : "cloud_unreachable";
        _log("claim failed: HTTP %d %s", st, out.c_str());
        setStage("failed", why);
        WiFi.disconnect(false, false);
        C.phase = P_SETUP; _state = SETUP;
      }
    }
    return;
  }

  // ---- linked: finish setup, keep MQTT going
  if (C.doneAt && millis() - C.doneAt > 8000) {
    C.doneAt = 0;
    portalStop();
#if NANO_HAS_BLE
    bleStop();
#endif
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
  } else if (C.doneAt) {
    if (C.dns) C.dns->processNextRequest();
    if (C.web) C.web->handleClient();
  }
  if (WiFi.status() == WL_CONNECTED && !C.mqtt) mqttStart();
  if (WiFi.status() != WL_CONNECTED && millis() - C.lastWifiTry > 30000) { C.lastWifiTry = millis(); WiFi.reconnect(); }
  if (C.justConnected) {
    C.justConnected = false;
    String sub = C.downPrefix + "#";
    esp_mqtt_client_subscribe(C.mqtt, sub.c_str(), 1);
    publishStatus(); C.lastStatus = millis();
    _log("online ✓");
  }
  _state = C.mqttUp ? ONLINE : CONNECTING;
  if (C.mqttUp && millis() - C.lastStatus > 60000) { C.lastStatus = millis(); publishStatus(); }
  Msg m;
  while (C.inbox && xQueueReceive(C.inbox, &m, 0) == pdTRUE) _dispatch(m.key, m.data, m.len);
}

bool NanoCloud::platformPublish(const char *key, const char *payload) {
  if (!C.mqtt || !C.mqttUp) return false;
  String t = "nano/" + C.devId + "/up/" + key;
  return esp_mqtt_client_publish(C.mqtt, t.c_str(), payload, 0, 0, 0) >= 0;
}

void NanoCloud::platformReset() {
  if (C.mqtt && C.mqttUp) esp_mqtt_client_publish(C.mqtt, C.willTopic.c_str(), "{\"online\":false}", 0, 1, 1);
  C.prefs.clear();
  WiFi.disconnect(true, true);
  delay(300);
  ESP.restart();
}
#endif
