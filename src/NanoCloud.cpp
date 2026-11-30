// Shared parts: handler registry, timers, value formatting.
#include "NanoCloud.h"
#include <stdarg.h>

NanoCloudClass Nano;

namespace {
struct Reg { NanoWriteFn fn[256]; void (*connected[8])(); uint8_t nConn; };
Reg &reg() { static Reg r = {}; return r; }      // function-static: safe from static-init order
}

void nanoRegisterWrite(uint8_t pin, NanoWriteFn fn) { reg().fn[pin] = fn; }
void nanoRegisterConnected(void (*fn)()) { if (reg().nConn < 8) reg().connected[reg().nConn++] = fn; }

void NanoCloudClass::_dispatch(uint8_t pin, const char *payload) {
  _log("<- V%u = %s", pin, payload);
  if (reg().fn[pin]) reg().fn[pin](NanoParam(pin, payload));
}

void NanoCloudClass::_onConnected() {
  _log("connected ✓ (%s)", _deviceId);
  for (uint8_t i = 0; i < reg().nConn; i++) reg().connected[i]();
}

bool NanoCloudClass::every(unsigned long ms, void (*fn)()) {
  if (_nTimers >= NANO_MAX_TIMERS || !ms) return false;
  _timers[_nTimers++] = {ms, millis(), fn};
  return true;
}

void NanoCloudClass::config(const char *token, const char *server) {
  _token = token;
  _server = server;
  while (_server.endsWith("/")) _server.remove(_server.length() - 1);
}

bool NanoCloudClass::virtualWrite(uint8_t pin, int v) { char b[16]; snprintf(b, sizeof b, "%d", v); return _publish(pin, b); }
bool NanoCloudClass::virtualWrite(uint8_t pin, long v) { char b[24]; snprintf(b, sizeof b, "%ld", v); return _publish(pin, b); }
bool NanoCloudClass::virtualWrite(uint8_t pin, unsigned long v) { char b[24]; snprintf(b, sizeof b, "%lu", v); return _publish(pin, b); }
bool NanoCloudClass::virtualWrite(uint8_t pin, float v) {
  if (isnan(v) || isinf(v)) return false;
  char b[24]; dtostrf(v, 1, 3, b);
  char *s = b; while (*s == ' ') s++;
  // trim trailing zeros: 23.500 -> 23.5
  char *e = s + strlen(s) - 1;
  if (strchr(s, '.')) { while (e > s && *e == '0') *e-- = 0; if (*e == '.') *e = 0; }
  return _publish(pin, s);
}
bool NanoCloudClass::virtualWrite(uint8_t pin, const char *text) {
  String j; j.reserve(strlen(text) + 2); j += '"';
  for (const char *p = text; *p; p++) {
    if (*p == '"' || *p == '\\') { j += '\\'; j += *p; }
    else if (*p == '\n') j += "\\n";
    else if ((uint8_t)*p >= 0x20) j += *p;
  }
  j += '"';
  return _publish(pin, j.c_str());
}

void NanoCloudClass::_log(const char *fmt, ...) {
  if (!_dbg) return;
  char b[200];
  va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
  _dbg->print("[nano] "); _dbg->println(b);
}

void NanoCloudClass::_runTimers() {
  unsigned long t = millis();
  for (uint8_t i = 0; i < _nTimers; i++)
    if (t - _timers[i].last >= _timers[i].every) { _timers[i].last = t; _timers[i].fn(); }
}
