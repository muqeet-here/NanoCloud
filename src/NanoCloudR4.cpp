// Arduino UNO R4 WiFi: setup through the "Nano-XXXX" hotspot page, then the Nano Cloud HTTPS device API
// (readings are batched every 2 s; commands are fetched every 3 s). The Wi-Fi module can't run its hotspot
// and join your network at once, so the hotspot closes while it tries; if joining fails, it comes back and
// its page explains why.
#if defined(ARDUINO_UNOR4_WIFI)
#include "NanoCloud.h"
#include "NanoPortal.h"
#include <WiFiS3.h>
#include <EEPROM.h>

namespace {
struct Saved {               // kept in EEPROM
  uint32_t magic;
  char ssid[33], pass[65], id[24], token[48], cloud[96];
};
const uint32_t MAGIC = 0x4E414E31;   // "NAN1"
Saved S;
WiFiServer *web = nullptr;
String pSsid, pPass, pCode, pCloud, stage = "waiting", detail;
bool linked = false, pending = false;
unsigned long lastFlush = 0, lastPoll = 0, lastStatus = 0, lastTry = 0;
JsonDocument outbox;
NanoCloud *self = nullptr;

void save() { S.magic = MAGIC; EEPROM.put(0, S); }

String urlDecode(const String &s) {
  String o; o.reserve(s.length());
  for (unsigned i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '+') o += ' ';
    else if (c == '%' && i + 2 < s.length()) { o += (char)strtol(s.substring(i + 1, i + 3).c_str(), nullptr, 16); i += 2; }
    else o += c;
  }
  return o;
}
String formField(const String &body, const char *name) {
  String key = String(name) + "=";
  int at = body.startsWith(key) ? 0 : body.indexOf("&" + key);
  if (at < 0) return "";
  if (at > 0) at++;
  int end = body.indexOf('&', at);
  return urlDecode(body.substring(at + key.length(), end < 0 ? body.length() : end));
}

// split "https://host:port" into parts
bool splitUrl(const String &url, bool &tls, String &host, uint16_t &port) {
  tls = url.startsWith("https://");
  int s = url.indexOf("://"); if (s < 0) return false;
  String rest = url.substring(s + 3); int slash = rest.indexOf('/'); if (slash >= 0) rest = rest.substring(0, slash);
  int colon = rest.indexOf(':');
  host = colon < 0 ? rest : rest.substring(0, colon);
  port = colon < 0 ? (tls ? 443 : 80) : rest.substring(colon + 1).toInt();
  return host.length() > 0;
}

/** One HTTP(S) request; returns the status code (-1 = couldn't connect). */
int request(const char *method, const String &base, const String &path, const String &body, String &out, const char *token = nullptr) {
  bool tls; String host; uint16_t port;
  if (!splitUrl(base, tls, host, port)) return -1;
  WiFiSSLClient sc; WiFiClient pc;
  Client &c = tls ? (Client &)sc : (Client &)pc;
  if (!c.connect(host.c_str(), port)) return -1;
  c.print(String(method) + " " + path + " HTTP/1.1\r\nHost: " + host + "\r\nUser-Agent: NanoCloud-Arduino/" NANO_CLOUD_VERSION "\r\nConnection: close\r\n");
  if (token) c.print(String("Authorization: Bearer ") + token + "\r\n");
  if (body.length()) c.print("Content-Type: application/json\r\nContent-Length: " + String(body.length()) + "\r\n");
  c.print("\r\n"); if (body.length()) c.print(body);
  unsigned long t0 = millis();
  String head; int status = -1; bool inBody = false;
  while ((c.connected() || c.available()) && millis() - t0 < 15000) {
    if (!c.available()) { delay(5); continue; }
    char ch = c.read();
    if (!inBody) { head += ch; if (head.endsWith("\r\n\r\n")) { inBody = true; status = head.substring(9, 12).toInt(); } }
    else if (out.length() < 2048) out += ch;
  }
  c.stop();
  return status;
}

void startHotspot() {
  byte mac[6]; WiFi.macAddress(mac);
  char name[16]; snprintf(name, sizeof name, "Nano-%02X%02X", mac[1], mac[0]);
  WiFi.beginAP(name);
  delay(500);
  if (!web) web = new WiFiServer(80);
  web->begin();
  self->_log("setup mode: join the Wi-Fi \"%s\" and open http://192.168.4.1", name);
}

String networksJson() {
  int n = WiFi.scanNetworks();
  JsonDocument d; JsonArray a = d.to<JsonArray>();
  for (int i = 0; i < n && i < 15; i++) {
    if (!strlen(WiFi.SSID(i))) continue;
    JsonObject o = a.add<JsonObject>(); o["ssid"] = WiFi.SSID(i); o["rssi"] = WiFi.RSSI(i); o["secure"] = WiFi.encryptionType(i) != ENC_TYPE_NONE;
  }
  String s; serializeJson(d, s); return s;
}
String cachedNets = "[]";

void servePortal() {
  WiFiClient c = web->available();
  if (!c) return;
  String line, method, path, body; int len = 0; unsigned long t0 = millis();
  while (c.connected() && millis() - t0 < 2000) {          // request line + headers
    if (!c.available()) continue;
    char ch = c.read();
    if (ch == '\n') {
      if (!method.length()) { int sp = line.indexOf(' '); method = line.substring(0, sp); path = line.substring(sp + 1, line.indexOf(' ', sp + 1)); }
      else if (line.startsWith("Content-Length:") || line.startsWith("content-length:")) len = line.substring(15).toInt();
      if (line == "\r" || line == "") break;
      line = "";
    } else line += ch;
  }
  while ((int)body.length() < len && c.connected() && millis() - t0 < 3000) if (c.available()) body += (char)c.read();
  auto send = [&](const char *type, const String &b) {
    c.print(String("HTTP/1.1 200 OK\r\nContent-Type: ") + type + "\r\nCache-Control: no-store\r\nConnection: close\r\nContent-Length: " + b.length() + "\r\n\r\n");
    c.print(b);
  };
  if (path == "/" || path.startsWith("/?")) {
    size_t n = strlen_P(NANO_PORTAL_HTML);
    c.print("HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nConnection: close\r\nContent-Length: " + String(n) + "\r\n\r\n");
    char buf[256];
    for (size_t i = 0; i < n; i += sizeof buf) { size_t k = min(sizeof buf, n - i); memcpy_P(buf, NANO_PORTAL_HTML + i, k); c.write((const uint8_t *)buf, k); }
  } else if (path == "/scan") send("application/json", cachedNets);
  else if (path == "/state") send("application/json", "{\"stage\":\"" + stage + "\",\"detail\":\"" + detail + "\"}");
  else if (path == "/connect" && method == "POST") {
    pSsid = formField(body, "ssid"); pPass = formField(body, "pass"); pCode = formField(body, "code"); pCloud = formField(body, "cloud");
    pending = pSsid.length() && pCode.length();
    stage = "wifi"; detail = "";
    send("application/json", "{\"ok\":true}");
  } else {
    c.print("HTTP/1.1 302 Found\r\nLocation: http://192.168.4.1/\r\nConnection: close\r\n\r\n");
  }
  delay(5);
  c.stop();
}

void fail(const char *why) {
  stage = "failed"; detail = why;
  self->_log("setup failed: %s", why);
  WiFi.disconnect();
  startHotspot();
}
}  // namespace

struct NanoPlatform {
  static void setState(NanoCloud *n, NanoCloud::State s) { n->_state = s; }
  static void setId(NanoCloud *n, const char *id) { strncpy(n->_deviceId, id, sizeof n->_deviceId - 1); }
  static String cloud(NanoCloud *n) { return n->_cloud; }
  static const char *fw(NanoCloud *n) { return n->_fw; }
};

void NanoCloud::platformBegin() {
  self = this;
  EEPROM.get(0, S);
  if (S.magic == MAGIC && S.ssid[0] && S.id[0] && S.token[0]) {
    linked = true;
    strncpy(_deviceId, S.id, sizeof _deviceId - 1);
    _log("linked as %s; joining \"%s\"", S.id, S.ssid);
    WiFi.begin(S.ssid, S.pass);
    _state = CONNECTING;
    return;
  }
  cachedNets = networksJson();
  startHotspot();
  _state = SETUP;
}

void NanoCloud::platformRun() {
  if (!linked) {
    servePortal();
    if (!pending) return;
    pending = false;
    _state = CONNECTING;
    WiFi.end();                                  // the module can't host the hotspot and join at once
    WiFi.begin(pSsid.c_str(), pPass.c_str());
    unsigned long t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000) delay(250);
    if (WiFi.status() != WL_CONNECTED) { _state = SETUP; fail("wifi_password"); return; }   // the module doesn't say why; wrong password is most common
    String base = pCloud.length() ? pCloud : _cloud;
    while (base.endsWith("/")) base.remove(base.length() - 1);
    JsonDocument d; d["code"] = pCode; d["board"] = "uno-r4-wifi"; d["chip"] = "RA4M1 + ESP32-S3"; d["fw"] = _fw;
    byte mac[6]; WiFi.macAddress(mac); char m[18]; snprintf(m, sizeof m, "%02X:%02X:%02X:%02X:%02X:%02X", mac[5], mac[4], mac[3], mac[2], mac[1], mac[0]); d["mac"] = m;
    String body, out; serializeJson(d, body);
    int st = request("POST", base, "/api/device/v1/claim", body, out);
    JsonDocument r; deserializeJson(r, out);
    if (st != 200 || !r["deviceId"].is<const char *>()) { _state = SETUP; fail(st == 404 || st == 409 ? "bad_code" : st == 410 ? "code_expired" : "cloud_unreachable"); return; }
    memset(&S, 0, sizeof S);
    strncpy(S.ssid, pSsid.c_str(), sizeof S.ssid - 1); strncpy(S.pass, pPass.c_str(), sizeof S.pass - 1);
    strncpy(S.id, r["deviceId"].as<const char *>(), sizeof S.id - 1); strncpy(S.token, r["token"].as<const char *>(), sizeof S.token - 1); strncpy(S.cloud, base.c_str(), sizeof S.cloud - 1);
    save();
    strncpy(_deviceId, S.id, sizeof _deviceId - 1);
    linked = true;
    _log("claimed as %s", S.id);
    lastStatus = 0;
  }
  // ---- linked: HTTPS API
  if (WiFi.status() != WL_CONNECTED) {
    _state = CONNECTING;
    if (millis() - lastTry > 15000) { lastTry = millis(); WiFi.begin(S.ssid, S.pass); }
    return;
  }
  unsigned long t = millis();
  if (!lastStatus || t - lastStatus > 60000) {
    lastStatus = t;
    char b[160]; IPAddress ip = WiFi.localIP();
    snprintf(b, sizeof b, "{\"fw\":\"%s\",\"rssi\":%ld,\"ip\":\"%d.%d.%d.%d\",\"board\":\"uno-r4-wifi\"}", _fw, (long)WiFi.RSSI(), ip[0], ip[1], ip[2], ip[3]);
    String out;
    int st = request("POST", S.cloud, "/api/device/v1/status", b, out, S.token);
    if (st == 401) { _log("this board was removed from Nano Cloud; starting setup again"); factoryReset(); return; }
    _state = st == 200 ? ONLINE : CONNECTING;
  }
  if (outbox.size() && t - lastFlush > 2000) {
    lastFlush = t;
    String body, out; serializeJson(outbox, body); outbox.clear();
    int st = request("POST", S.cloud, "/api/device/v1/data", body, out, S.token);
    _state = st == 200 ? ONLINE : CONNECTING;
  }
  if (t - lastPoll > 3000) {
    lastPoll = t;
    String out;
    if (request("GET", S.cloud, "/api/device/v1/commands", "", out, S.token) == 200) {
      _state = ONLINE;
      JsonDocument r; deserializeJson(r, out);
      for (JsonPair kv : r["commands"].as<JsonObject>()) { String v; serializeJson(kv.value(), v); _dispatch(kv.key().c_str(), v.c_str(), v.length()); }
    }
  }
}

bool NanoCloud::platformPublish(const char *key, const char *payload) {
  JsonDocument v;
  if (deserializeJson(v, payload)) return false;
  outbox[key].set(v.as<JsonVariantConst>());   // latest value per key, sent with the next batch
  return true;
}

void NanoCloud::platformReset() {
  memset(&S, 0, sizeof S); EEPROM.put(0, S);
  WiFi.disconnect();
  delay(300);
  NVIC_SystemReset();
}
#endif
