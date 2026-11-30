// Parts shared by every board: handlers, timers, status LED, reset button, value formatting.
#include "NanoCloud.h"
#include <stdarg.h>

NanoCloud::NanoCloud(const char *deviceType) : _type(deviceType) {
#if defined(ARDUINO_ARCH_ESP32)
  _button = 0;   // BOOT button on nearly every ESP32 board
#endif
}

void NanoCloud::setLed(int pin, bool activeHigh) { _led = pin; _ledHigh = activeHigh; }
void NanoCloud::setButton(int pin, bool activeLow) { _button = pin; _buttonLow = activeLow; }
void NanoCloud::setFirmwareVersion(const char *v) { _fw = v; }
void NanoCloud::setCloud(const char *url) { _cloud = url; }
void NanoCloud::setDebug(Stream &out) { _dbg = &out; }

bool NanoCloud::onWrite(const char *key, NanoWriteHandler fn) {
  if (_nHandlers >= NANO_MAX_HANDLERS) return false;
  _handlers[_nHandlers++] = {key, fn};
  return true;
}

bool NanoCloud::every(unsigned long ms, void (*fn)()) {
  if (_nTimers >= NANO_MAX_TIMERS || !ms) return false;
  _timers[_nTimers++] = {ms, millis(), fn};
  return true;
}

void NanoCloud::begin() {
  if (_led >= 0) pinMode(_led, OUTPUT);
  if (_button >= 0) pinMode(_button, _buttonLow ? INPUT_PULLUP : INPUT);
  _log("NanoCloud %s, firmware %s, type \"%s\"", NANO_CLOUD_VERSION, _fw, _type);
  platformBegin();
}

void NanoCloud::run() {
  platformRun();
  tickLed();
  tickButton();
  tickTimers();
}

void NanoCloud::_dispatch(const char *key, const char *payload, size_t len) {
  String raw; raw.reserve(len + 1);
  for (size_t i = 0; i < len; i++) raw += payload[i];
  _log("<- %s = %s", key, raw.c_str());
  NanoValue v(raw);
  for (uint8_t i = 0; i < _nHandlers; i++)
    if (strcmp(_handlers[i].key, key) == 0) _handlers[i].fn(v);
}

bool NanoCloud::publish(const char *key, const char *payload) {
  if (_state != ONLINE) return false;
  return platformPublish(key, payload);
}

bool NanoCloud::send(const char *key, float v, uint8_t decimals) {
  if (isnan(v) || isinf(v)) return false;
  char b[24]; dtostrf(v, 1, decimals, b);
  char *s = b; while (*s == ' ') s++;
  return publish(key, s);
}
bool NanoCloud::send(const char *key, int v) { char b[16]; snprintf(b, sizeof b, "%d", v); return publish(key, b); }
bool NanoCloud::send(const char *key, long v) { char b[24]; snprintf(b, sizeof b, "%ld", v); return publish(key, b); }
bool NanoCloud::send(const char *key, unsigned long v) { char b[24]; snprintf(b, sizeof b, "%lu", v); return publish(key, b); }
bool NanoCloud::send(const char *key, bool v) { return publish(key, v ? "true" : "false"); }
bool NanoCloud::send(const char *key, const char *text) {
  JsonDocument d; d.set(text);
  String s; serializeJson(d, s);      // quoted and escaped
  return publish(key, s.c_str());
}
bool NanoCloud::sendColor(const char *key, uint8_t r, uint8_t g, uint8_t b) {
  char s[12]; snprintf(s, sizeof s, "\"#%02x%02x%02x\"", r, g, b); return publish(key, s);
}
bool NanoCloud::sendLocation(const char *key, double lat, double lon) {
  char a[20], o[20], s[64]; dtostrf(lat, 1, 6, a); dtostrf(lon, 1, 6, o);
  char *pa = a, *po = o; while (*pa == ' ') pa++; while (*po == ' ') po++;
  snprintf(s, sizeof s, "{\"lat\":%s,\"lon\":%s}", pa, po); return publish(key, s);
}
bool NanoCloud::sendJson(const char *key, const char *json) { return publish(key, json); }

void NanoCloud::factoryReset() {
  _log("factory reset: forgetting Wi-Fi and the cloud link");
  platformReset();
}

// ---- status light: setup = fast blink, connecting = slow blink, online = steady on
void NanoCloud::tickLed() {
  if (_led < 0) return;
  unsigned long t = millis();
  bool on = _state == ONLINE ? true : _state == CONNECTING ? (t / 700) % 2 : (t / 150) % 2;
  digitalWrite(_led, on == _ledHigh ? HIGH : LOW);
}

// ---- hold the button 5 s: factory reset (the light flickers from 2 s on as a warning)
void NanoCloud::tickButton() {
  if (_button < 0) return;
  bool down = digitalRead(_button) == (_buttonLow ? LOW : HIGH);
  if (!down) { _buttonSince = 0; return; }
  if (!_buttonSince) _buttonSince = millis();
  unsigned long held = millis() - _buttonSince;
  if (held > 2000 && _led >= 0) digitalWrite(_led, (millis() / 50) % 2);
  if (held > 5000) { _buttonSince = 0; factoryReset(); }
}

void NanoCloud::tickTimers() {
  unsigned long t = millis();
  for (uint8_t i = 0; i < _nTimers; i++)
    if (t - _timers[i].last >= _timers[i].every) { _timers[i].last = t; _timers[i].fn(); }
}

void NanoCloud::_log(const char *fmt, ...) {
  if (!_dbg) return;
  char b[200];
  va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
  _dbg->print("[nano] "); _dbg->println(b);
}
