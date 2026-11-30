/*
  NanoCloud: connect a board to Nano Cloud (https://cloud.thenanoindustries.com) with no tokens in your code.

    #include <NanoCloud.h>
    NanoCloud nano("smart-plug");

    void onPower(const NanoValue &v) { digitalWrite(RELAY, v.asBool()); nano.send("power", v.asBool()); }

    void setup() {
      nano.onWrite("power", onPower);
      nano.begin();                 // first boot: setup mode (Bluetooth + "Nano-XXXX" hotspot); afterwards: connects by itself
    }
    void loop() {
      nano.run();
      // nano.send("temp", 21.5);   // readings, as often as you like (use nano.every() to pace them)
    }

  Boards: ESP32 family (ESP32, S2, S3, C3, C6; Arduino Nano ESP32) with Bluetooth + hotspot setup and MQTT,
          Arduino UNO R4 WiFi with hotspot setup and the HTTPS API.
  Hold the BOOT button (or the one set with setButton) for 5 seconds to forget Wi-Fi and run setup again.
*/
#pragma once
#include <Arduino.h>
#include "NanoValue.h"

#define NANO_CLOUD_VERSION "2.0.0"
#ifndef NANO_DEFAULT_CLOUD
#define NANO_DEFAULT_CLOUD "https://cloud.thenanoindustries.com"
#endif
#ifndef NANO_MAX_HANDLERS
#define NANO_MAX_HANDLERS 16
#endif
#ifndef NANO_MAX_TIMERS
#define NANO_MAX_TIMERS 8
#endif

#if defined(ARDUINO_ARCH_ESP32)
#define NANO_HAS_MQTT 1
#if __has_include(<BLEDevice.h>) && !defined(NANO_NO_BLE) && (defined(CONFIG_BT_ENABLED) || defined(CONFIG_BT_BLE_ENABLED))
#define NANO_HAS_BLE 1
#endif
#elif defined(ARDUINO_UNOR4_WIFI)
#define NANO_HAS_HTTP_ONLY 1
#else
#error "NanoCloud supports ESP32 boards and the Arduino UNO R4 WiFi."
#endif

class NanoCloud {
 public:
  enum State : uint8_t { SETUP, CONNECTING, ONLINE };

  /** deviceType: the Nano Cloud template slug this firmware matches, e.g. "smart-plug". */
  explicit NanoCloud(const char *deviceType = "custom");

  // ---- options (call before begin())
  void setLed(int pin, bool activeHigh = true);         // status light: fast blink = setup, slow = connecting, on = online
  void setButton(int pin, bool activeLow = true);       // hold 5 s = factory reset (default: GPIO0 / BOOT on ESP32)
  void setFirmwareVersion(const char *version);
  void setCloud(const char *baseUrl);                   // only for your own server; the app normally tells the board
  void setDebug(Stream &out);                           // log to Serial

  // ---- receive values from the app (switches, sliders, colour pickers…)
  bool onWrite(const char *key, NanoWriteHandler handler);

  // ---- run
  void begin();
  void run();                                           // call often from loop(); never blocks for long

  // ---- send readings
  bool send(const char *key, float value, uint8_t decimals = 2);
  bool send(const char *key, double value, uint8_t decimals = 2) { return send(key, (float)value, decimals); }
  bool send(const char *key, int value);
  bool send(const char *key, long value);
  bool send(const char *key, unsigned long value);
  bool send(const char *key, bool value);
  bool send(const char *key, const char *text);
  bool send(const char *key, const String &text) { return send(key, text.c_str()); }
  bool sendColor(const char *key, uint8_t r, uint8_t g, uint8_t b);
  bool sendLocation(const char *key, double lat, double lon);
  bool sendJson(const char *key, const char *json);     // any JSON value/object, sent as-is

  /** Call fn every `ms` milliseconds from run() (simple timer, no delay() needed). */
  bool every(unsigned long ms, void (*fn)());

  // ---- state
  State state() const { return _state; }
  bool isOnline() const { return _state == ONLINE; }
  const char *deviceId() const { return _deviceId; }
  /** Forget Wi-Fi and the cloud link, then restart into setup mode. */
  void factoryReset();

  // internal (platform code)
  void _dispatch(const char *key, const char *payload, size_t len);
  void _log(const char *fmt, ...);

 private:
  struct Handler { const char *key; NanoWriteHandler fn; };
  struct Timer { unsigned long every, last; void (*fn)(); };
  Handler _handlers[NANO_MAX_HANDLERS];
  Timer _timers[NANO_MAX_TIMERS];
  uint8_t _nHandlers = 0, _nTimers = 0;
  const char *_type;
  const char *_fw = "1.0.0";
  String _cloud = NANO_DEFAULT_CLOUD;
  char _deviceId[24] = {0};
  int _led = -1, _button = -1;
  bool _ledHigh = true, _buttonLow = true;
  unsigned long _buttonSince = 0;
  Stream *_dbg = nullptr;
  volatile State _state = SETUP;

  bool publish(const char *key, const char *payload);
  void tickLed();
  void tickButton();
  void tickTimers();

  // platform parts (NanoCloudESP32.cpp / NanoCloudR4.cpp)
  void platformBegin();
  void platformRun();
  bool platformPublish(const char *key, const char *payload);
  void platformReset();
  friend struct NanoPlatform;
};
