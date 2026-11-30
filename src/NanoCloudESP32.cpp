// ESP32: Wi-Fi from the sketch, the auth token tells the cloud who we are (GET /api/device/v1/connect),
// then MQTT over secure WebSocket (ESP-IDF esp-mqtt, certificates checked with the built-in CA bundle).
#if defined(ARDUINO_ARCH_ESP32)
#include "NanoCloud.h"
#include <WiFi.h>
#include <ArduinoJson.h>
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "mqtt_client.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

#if !defined(ESP_ARDUINO_VERSION_MAJOR) || ESP_ARDUINO_VERSION_MAJOR < 3
#error "NanoCloud needs the ESP32 Arduino core 3.0 or newer (Boards Manager → esp32 by Espressif)."
#endif

namespace {
struct Msg { uint8_t pin; char data[400]; };
esp_mqtt_client_handle_t mqtt = nullptr;
volatile bool mqttUp = false, justConnected = false;
QueueHandle_t inbox = nullptr;
String mqttUrl, statusTopic, downPrefix;
unsigned long lastWifiTry = 0, lastConnectTry = 0, lastStatus = 0, retryEvery = 5000;

int httpGet(const String &url, const char *token, String &out) {
  esp_http_client_config_t c = {};
  c.url = url.c_str(); c.method = HTTP_METHOD_GET; c.timeout_ms = 15000;
  if (url.startsWith("https")) c.crt_bundle_attach = esp_crt_bundle_attach;
  esp_http_client_handle_t h = esp_http_client_init(&c);
  if (!h) return -1;
  String auth = String("Bearer ") + token;
  esp_http_client_set_header(h, "Authorization", auth.c_str());
  esp_http_client_set_header(h, "User-Agent", "NanoCloud-Arduino/" NANO_CLOUD_VERSION);
  int status = -1;
  if (esp_http_client_open(h, 0) == ESP_OK) {
    esp_http_client_fetch_headers(h);
    status = esp_http_client_get_status_code(h);
    char buf[256]; int n;
    while ((n = esp_http_client_read(h, buf, sizeof buf)) > 0 && out.length() < 4096) out.concat(buf, n);
  }
  esp_http_client_close(h); esp_http_client_cleanup(h);
  return status;
}

void mqttEvent(void *, esp_event_base_t, int32_t id, void *data) {
  auto *e = (esp_mqtt_event_handle_t)data;
  switch ((esp_mqtt_event_id_t)id) {
    case MQTT_EVENT_CONNECTED: mqttUp = true; justConnected = true; break;
    case MQTT_EVENT_DISCONNECTED: mqttUp = false; break;
    case MQTT_EVENT_DATA: {
      if (e->current_data_offset != 0 || e->data_len != e->total_data_len) break;
      String topic; topic.concat(e->topic, e->topic_len);
      if (!topic.startsWith(downPrefix)) break;
      String key = topic.substring(downPrefix.length());          // "V12"
      if (key.length() < 2 || key[0] != 'V') break;
      long pin = key.substring(1).toInt();
      if (pin < 0 || pin > 255) break;
      Msg m; memset(&m, 0, sizeof m); m.pin = (uint8_t)pin;
      memcpy(m.data, e->data, min((int)sizeof m.data - 1, e->data_len));
      xQueueSend(inbox, &m, 0);              // handled in Nano.run(), on the loop task
      break;
    }
    default: break;
  }
}

void publishStatus() {
  char b[200];
  snprintf(b, sizeof b, "{\"online\":true,\"fw\":\"%s\",\"rssi\":%d,\"ip\":\"%s\",\"board\":\"esp32\",\"chip\":\"%s\"}",
           NANO_CLOUD_VERSION, WiFi.RSSI(), WiFi.localIP().toString().c_str(), ESP.getChipModel());
  esp_mqtt_client_publish(mqtt, statusTopic.c_str(), b, 0, 1, 1);
}
}  // namespace

void NanoCloudClass::begin(const char *token, const char *ssid, const char *pass, const char *server) {
  config(token, server);
  _ssid = ssid; _pass = pass;
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  _log("joining Wi-Fi \"%s\"…", ssid);
  WiFi.begin(ssid, pass);
  unsigned long t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000) delay(200);
  if (WiFi.status() == WL_CONNECTED) _log("Wi-Fi ok, IP %s", WiFi.localIP().toString().c_str());
  else _log("no Wi-Fi yet; will keep trying (only 2.4 GHz networks work)");
  lastWifiTry = millis();
  run();
}

void NanoCloudClass::run() {
  if (WiFi.status() != WL_CONNECTED) {
    _connected = false;
    if (_ssid && millis() - lastWifiTry > 15000) { lastWifiTry = millis(); WiFi.disconnect(); WiFi.begin(_ssid, _pass); }
    _runTimers();
    return;
  }
  // who am I? (once; the token is all the board knows)
  if (!mqtt && millis() - lastConnectTry >= retryEvery) {
    lastConnectTry = millis();
    String out;
    int st = httpGet(_server + "/api/device/v1/connect", _token, out);
    JsonDocument r;
    if (st == 200 && !deserializeJson(r, out) && r["deviceId"].is<const char *>()) {
      strncpy(_deviceId, r["deviceId"], sizeof _deviceId - 1);
      mqttUrl = r["mqtt"]["url"] | "";
      statusTopic = String("nano/") + _deviceId + "/status";
      downPrefix = String("nano/") + _deviceId + "/down/";
      if (!inbox) inbox = xQueueCreate(8, sizeof(Msg));
      esp_mqtt_client_config_t cfg = {};
      cfg.broker.address.uri = mqttUrl.c_str();
      if (mqttUrl.startsWith("wss") || mqttUrl.startsWith("mqtts")) cfg.broker.verification.crt_bundle_attach = esp_crt_bundle_attach;
      cfg.credentials.username = _deviceId;
      cfg.credentials.client_id = _deviceId;
      cfg.credentials.authentication.password = _token;
      cfg.session.keepalive = 30;
      cfg.session.last_will.topic = statusTopic.c_str();
      cfg.session.last_will.msg = "{\"online\":false}";
      cfg.session.last_will.qos = 1;
      cfg.session.last_will.retain = 1;
      cfg.network.reconnect_timeout_ms = 5000;
      cfg.buffer.size = 2048;
      mqtt = esp_mqtt_client_init(&cfg);
      esp_mqtt_client_register_event(mqtt, MQTT_EVENT_ANY, mqttEvent, nullptr);
      esp_mqtt_client_start(mqtt);
      _log("device %s, connecting…", _deviceId);
    } else if (st == 401) {
      _log("the auth token isn't valid: copy it again from Device info");
      retryEvery = 60000;
    } else {
      _log("can't reach %s (HTTP %d); retrying", _server.c_str(), st);
      retryEvery = min(retryEvery * 2, 60000UL);
    }
  }
  if (justConnected) {
    justConnected = false; _connected = true;
    String sub = downPrefix + "#";
    esp_mqtt_client_subscribe(mqtt, sub.c_str(), 1);      // the last value of every pin arrives now
    publishStatus(); lastStatus = millis();
    _onConnected();
  }
  _connected = mqttUp;
  if (mqttUp && millis() - lastStatus > 60000) { lastStatus = millis(); publishStatus(); }
  Msg m;
  while (inbox && xQueueReceive(inbox, &m, 0) == pdTRUE) _dispatch(m.pin, m.data);
  _runTimers();
}

bool NanoCloudClass::_publish(uint8_t pin, const char *json) {
  if (!mqtt || !mqttUp) return false;
  char t[48]; snprintf(t, sizeof t, "nano/%s/up/V%u", _deviceId, pin);
  return esp_mqtt_client_publish(mqtt, t, json, 0, 0, 0) >= 0;
}

void NanoCloudClass::syncVirtual(uint8_t pin) {
  if (!mqtt || !mqttUp) return;
  char t[48]; snprintf(t, sizeof t, "%sV%u", downPrefix.c_str(), pin);
  esp_mqtt_client_unsubscribe(mqtt, t);      // re-subscribing delivers its last value again
  esp_mqtt_client_subscribe(mqtt, t, 1);
}

void NanoCloudClass::syncAll() {
  if (!mqtt || !mqttUp) return;
  String sub = downPrefix + "#";
  esp_mqtt_client_unsubscribe(mqtt, sub.c_str());
  esp_mqtt_client_subscribe(mqtt, sub.c_str(), 1);
}
#endif
