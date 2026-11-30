// Arduino UNO R4 WiFi: the Nano Cloud HTTPS device API with the auth token. Readings are batched every 2 s,
// changes from the app are fetched every 2 s; on connect each pin's last value is fetched (like the ESP32).
#if defined(ARDUINO_UNOR4_WIFI)
#include "NanoCloud.h"
#include <WiFiS3.h>
#include <ArduinoJson.h>

namespace {
JsonDocument outbox;
unsigned long lastFlush = 0, lastPoll = 0, lastStatus = 0, lastTry = 0;
bool everConnected = false;

bool splitUrl(const String &url, bool &tls, String &host, uint16_t &port) {
  tls = url.startsWith("https://");
  int s = url.indexOf("://"); if (s < 0) return false;
  String rest = url.substring(s + 3); int slash = rest.indexOf('/'); if (slash >= 0) rest = rest.substring(0, slash);
  int colon = rest.indexOf(':');
  host = colon < 0 ? rest : rest.substring(0, colon);
  port = colon < 0 ? (tls ? 443 : 80) : rest.substring(colon + 1).toInt();
  return host.length() > 0;
}

int request(const char *method, const String &path, const String &body, String &out) {
  bool tls; String host; uint16_t port;
  if (!splitUrl(Nano._server, tls, host, port)) return -1;
  WiFiSSLClient sc; WiFiClient pc;
  Client &c = tls ? (Client &)sc : (Client &)pc;
  if (!c.connect(host.c_str(), port)) return -1;
  c.print(String(method) + " " + path + " HTTP/1.1\r\nHost: " + host + "\r\nUser-Agent: NanoCloud-Arduino/" NANO_CLOUD_VERSION
          "\r\nConnection: close\r\nAuthorization: Bearer " + Nano._token + "\r\n");
  if (body.length()) c.print("Content-Type: application/json\r\nContent-Length: " + String(body.length()) + "\r\n");
  c.print("\r\n"); if (body.length()) c.print(body);
  unsigned long t0 = millis(); String head; int status = -1; bool inBody = false;
  while ((c.connected() || c.available()) && millis() - t0 < 15000) {
    if (!c.available()) { delay(2); continue; }
    char ch = c.read();
    if (!inBody) { head += ch; if (head.endsWith("\r\n\r\n")) { inBody = true; status = head.substring(9, 12).toInt(); } }
    else if (out.length() < 3072) out += ch;
  }
  c.stop();
  return status;
}

/** Last value of each pin from the cloud; runs NANO_WRITE handlers (all pins, or only `only`). */
void pullState(int only = -1) {
  String out;
  if (request("GET", "/api/device/v1/config", "", out) != 200) return;
  JsonDocument r; if (deserializeJson(r, out)) return;
  for (JsonPair kv : r["state"].as<JsonObject>()) {
    const char *k = kv.key().c_str();
    if (k[0] != 'V') continue;
    int pin = atoi(k + 1);
    if (pin < 0 || pin > 255 || (only >= 0 && pin != only)) continue;
    String v; serializeJson(kv.value(), v);
    Nano._dispatch(pin, v.c_str());
  }
}
}  // namespace

void NanoCloudClass::begin(const char *token, const char *ssid, const char *pass, const char *server) {
  config(token, server);
  _ssid = ssid; _pass = pass;
  _log("joining Wi-Fi \"%s\"…", ssid);
  WiFi.begin(ssid, pass);
  unsigned long t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000) delay(250);
  lastTry = millis();
  run();
}

void NanoCloudClass::run() {
  _runTimers();
  if (WiFi.status() != WL_CONNECTED) {
    _connected = false;
    if (_ssid && millis() - lastTry > 15000) { lastTry = millis(); WiFi.begin(_ssid, _pass); }
    return;
  }
  unsigned long t = millis();
  if (!lastStatus || t - lastStatus > 60000) {
    lastStatus = t;
    char b[160]; IPAddress ip = WiFi.localIP();
    snprintf(b, sizeof b, "{\"fw\":\"%s\",\"rssi\":%ld,\"ip\":\"%d.%d.%d.%d\",\"board\":\"uno-r4-wifi\"}", NANO_CLOUD_VERSION, (long)WiFi.RSSI(), ip[0], ip[1], ip[2], ip[3]);
    String out;
    int st = request("POST", "/api/device/v1/status", b, out);
    if (st == 401) { _log("the auth token isn't valid: copy it again from Device info"); _connected = false; return; }
    bool was = _connected;
    _connected = st == 200;
    if (_connected && !was) {
      if (!everConnected) { everConnected = true; pullState(); }
      _onConnected();
    }
  }
  if (outbox.size() && t - lastFlush > 2000) {
    lastFlush = t;
    String body, out; serializeJson(outbox, body); outbox.clear();
    _connected = request("POST", "/api/device/v1/data", body, out) == 200;
  }
  if (t - lastPoll > 2000) {
    lastPoll = t;
    String out;
    if (request("GET", "/api/device/v1/commands", "", out) == 200) {
      JsonDocument r; deserializeJson(r, out);
      for (JsonPair kv : r["commands"].as<JsonObject>()) {
        const char *k = kv.key().c_str();
        if (k[0] != 'V') continue;
        String v; serializeJson(kv.value(), v);
        _dispatch(atoi(k + 1), v.c_str());
      }
    }
  }
}

bool NanoCloudClass::_publish(uint8_t pin, const char *json) {
  JsonDocument v;
  if (deserializeJson(v, json)) return false;
  char k[6]; snprintf(k, sizeof k, "V%u", pin);
  outbox[k].set(v.as<JsonVariantConst>());       // latest value per pin, sent with the next batch
  return true;
}

void NanoCloudClass::syncVirtual(uint8_t pin) { pullState(pin); }
void NanoCloudClass::syncAll() { pullState(); }
#endif
