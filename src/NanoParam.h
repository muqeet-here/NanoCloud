// The value the app sent to a virtual pin (inside NANO_WRITE(Vn) { … } it is called `param`).
#pragma once
#include <Arduino.h>

class NanoParam {
 public:
  NanoParam(uint8_t pin, const char *raw) : _pin(pin), _raw(raw) {
    // JSON text values arrive quoted: "hello" -> hello
    if (_raw.length() >= 2 && _raw[0] == '"' && _raw[_raw.length() - 1] == '"') {
      _str = _raw.substring(1, _raw.length() - 1);
      _str.replace("\\\"", "\""); _str.replace("\\\\", "\\"); _str.replace("\\n", "\n");
    } else _str = _raw;
  }
  uint8_t pin() const { return _pin; }
  int asInt() const { return _str == "true" ? 1 : _str == "false" ? 0 : (int)lround(_str.toFloat()); }
  long asLong() const { return _str == "true" ? 1 : _str == "false" ? 0 : lround(_str.toDouble()); }
  float asFloat() const { return _str == "true" ? 1 : _str.toFloat(); }
  double asDouble() const { return _str == "true" ? 1 : _str.toDouble(); }
  bool asBool() const { return _str == "true" || _str == "on" || _str == "ON" || asFloat() != 0; }
  const char *asStr() const { return _str.c_str(); }
  const String &asString() const { return _str; }
  const String &raw() const { return _raw; }      // as sent (JSON), for objects like {"x":1,"y":2}
 private:
  uint8_t _pin;
  String _raw, _str;
};

typedef void (*NanoWriteFn)(const NanoParam &param);
