/*
  NanoCloud: connect ESP32 and Arduino UNO R4 WiFi boards to Nano Cloud (https://cloud.thenanoindustries.com).

    #define NANO_TEMPLATE_ID   "TMPLxxxxxxxx"      // from the template's Info tab
    #define NANO_TEMPLATE_NAME "Greenhouse"
    #define NANO_AUTH_TOKEN    "YourAuthToken"     // from the device's Device info tab
    #include <NanoCloud.h>

    NANO_WRITE(V1) {                 // runs when V1 changes in the app
      digitalWrite(2, param.asInt());
    }

    void setup() {
      Nano.begin(NANO_AUTH_TOKEN, "YourWiFi", "YourPassword");
      Nano.every(5000, [] { Nano.virtualWrite(V0, analogRead(34)); });
    }
    void loop() { Nano.run(); }
*/
#pragma once
#include <Arduino.h>
#include "NanoPins.h"
#include "NanoParam.h"

#define NANO_CLOUD_VERSION "3.0.0"
#ifndef NANO_SERVER
#define NANO_SERVER "https://cloud.thenanoindustries.com"
#endif
#ifndef NANO_MAX_TIMERS
#define NANO_MAX_TIMERS 10
#endif

#if !defined(ARDUINO_ARCH_ESP32) && !defined(ARDUINO_UNOR4_WIFI)
#error "NanoCloud supports ESP32 boards and the Arduino UNO R4 WiFi."
#endif

// ---- handlers, registered at start-up by the macros below
void nanoRegisterWrite(uint8_t pin, NanoWriteFn fn);
void nanoRegisterConnected(void (*fn)());
struct NanoWriteReg { NanoWriteReg(uint8_t pin, NanoWriteFn fn) { nanoRegisterWrite(pin, fn); } };
struct NanoConnReg { NanoConnReg(void (*fn)()) { nanoRegisterConnected(fn); } };

/** NANO_WRITE(V1) { … param.asInt() … }: runs when the app sets virtual pin V1 (and on connect, with its last value). */
#define NANO_WRITE(vpin)                                                     \
  static void _nano_write_##vpin(const NanoParam &param);                    \
  static NanoWriteReg _nano_write_reg_##vpin(vpin, _nano_write_##vpin);      \
  static void _nano_write_##vpin(const NanoParam &param)

/** NANO_CONNECTED() { … }: runs every time the board (re)connects to Nano Cloud. */
#define NANO_CONNECTED()                                                     \
  static void _nano_connected();                                             \
  static NanoConnReg _nano_conn_reg(_nano_connected);                        \
  static void _nano_connected()

class NanoCloudClass {
 public:
  /** Join Wi-Fi and connect (waits up to 20 s for Wi-Fi, then keeps trying from run()). */
  void begin(const char *authToken, const char *ssid, const char *pass, const char *server = NANO_SERVER);
  /** Use this instead of begin() when your sketch handles Wi-Fi itself. */
  void config(const char *authToken, const char *server = NANO_SERVER);
  /** Call from loop(), often. Keep loop() free of long delay()s. */
  void run();

  // ---- send a value to a virtual pin
  bool virtualWrite(uint8_t pin, int v);
  bool virtualWrite(uint8_t pin, long v);
  bool virtualWrite(uint8_t pin, unsigned int v) { return virtualWrite(pin, (long)v); }
  bool virtualWrite(uint8_t pin, unsigned long v);
  bool virtualWrite(uint8_t pin, float v);
  bool virtualWrite(uint8_t pin, double v) { return virtualWrite(pin, (float)v); }
  bool virtualWrite(uint8_t pin, bool v) { return virtualWrite(pin, (int)v); }
  bool virtualWrite(uint8_t pin, const char *text);
  bool virtualWrite(uint8_t pin, const String &text) { return virtualWrite(pin, text.c_str()); }

  /** Ask for the current value of a pin (its NANO_WRITE handler runs with it). */
  void syncVirtual(uint8_t pin);
  /** …of every pin that has a value. */
  void syncAll();

  /** Run fn every `ms` milliseconds, from run(). */
  bool every(unsigned long ms, void (*fn)());

  bool connected() const { return _connected; }
  const char *deviceId() const { return _deviceId; }
  /** Print what's happening to a Serial port: Nano.setDebug(Serial). */
  void setDebug(Stream &s) { _dbg = &s; }

  // internal (used by the board-specific code)
  void _dispatch(uint8_t pin, const char *payload);
  void _onConnected();
  void _runTimers();
  void _log(const char *fmt, ...);
  bool _publish(uint8_t pin, const char *json);
  const char *_token = "";
  String _server = NANO_SERVER;
  char _deviceId[24] = {0};
  bool _connected = false;
  const char *_ssid = nullptr, *_pass = nullptr;

 private:
  struct Timer { unsigned long every, last; void (*fn)(); };
  Timer _timers[NANO_MAX_TIMERS];
  uint8_t _nTimers = 0;
  Stream *_dbg = nullptr;
};

extern NanoCloudClass Nano;
