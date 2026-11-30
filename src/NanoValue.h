// A value sent from the Nano Cloud app (a switch, slider, colour picker…).
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

class NanoValue {
 public:
  NanoValue() {}
  explicit NanoValue(const String &raw) : _raw(raw) { deserializeJson(_doc, raw); }

  bool isNull() const { return _doc.isNull(); }
  bool asBool() const {
    JsonVariantConst v = _doc.as<JsonVariantConst>();
    if (v.is<bool>()) return v.as<bool>();
    if (v.is<float>()) return v.as<float>() != 0;
    if (v.is<const char *>()) { String s = v.as<const char *>(); s.toLowerCase(); return s == "on" || s == "true" || s == "1" || s == "yes"; }
    return false;
  }
  long asInt() const { JsonVariantConst v = _doc.as<JsonVariantConst>(); return v.is<bool>() ? (long)v.as<bool>() : v.is<const char *>() ? String(v.as<const char *>()).toInt() : (long)lround(v.as<float>()); }
  float asFloat() const { JsonVariantConst v = _doc.as<JsonVariantConst>(); return v.is<bool>() ? (float)v.as<bool>() : v.is<const char *>() ? String(v.as<const char *>()).toFloat() : v.as<float>(); }
  String asString() const { JsonVariantConst v = _doc.as<JsonVariantConst>(); return v.is<const char *>() ? String(v.as<const char *>()) : _raw; }
  /** "#ff8800" from a colour picker as r, g, b (0–255). */
  bool asColor(uint8_t &r, uint8_t &g, uint8_t &b) const {
    String s = asString(); if (s.startsWith("#")) s.remove(0, 1);
    if (s.length() != 6) return false;
    long n = strtol(s.c_str(), nullptr, 16); r = (n >> 16) & 255; g = (n >> 8) & 255; b = n & 255; return true;
  }
  /** Objects and arrays (joystick {x,y}, schedules, JSON streams). */
  JsonVariantConst json() const { return _doc.as<JsonVariantConst>(); }
  const String &raw() const { return _raw; }

 private:
  String _raw;
  JsonDocument _doc;
};

typedef void (*NanoWriteHandler)(const NanoValue &value);
