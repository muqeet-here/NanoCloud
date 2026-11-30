// NanoCloud: read and write values in a Nano Cloud realtime database from
// an ESP32.
//
//   NanoCloud cloud;
//   cloud.begin("rtdb_...");                       // API key from the API keys page
//   cloud.set("devices/esp32-1/temp", 23.5);       // write
//   bool led;
//   if (cloud.getBool("devices/esp32-1/led", led)) // read
//       digitalWrite(2, led);
//
// Every call blocks until the server answers (or the timeout passes). The
// TLS connection is kept open between calls, so only the first one pays for
// the handshake.
#pragma once

#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>

#define NANOCLOUD_DEFAULT_SERVER "https://cloud.thenanoindustries.com"

class NanoCloud {
public:
    // apiKey: an "rtdb_..." key from the API keys page. server: the hosted
    // service (default) or the https:// address of a self-hosted server.
    void begin(const String &apiKey, const String &server = NANOCLOUD_DEFAULT_SERVER);

    // Certificate checks are off by default, so self-signed servers work out
    // of the box. Pass a PEM root certificate to turn verification on. The
    // string must stay valid while in use.
    void setCACert(const char *rootCaPem);

    // Connect + response timeout for each request. Default 5000 ms.
    void setTimeout(uint32_t ms);

    // ---- Write: replace the value at path (HTTP PUT) ----------------------
    bool set(const String &path, bool value);
    bool set(const String &path, int value);
    bool set(const String &path, unsigned int value);
    bool set(const String &path, long value);
    bool set(const String &path, unsigned long value);
    bool set(const String &path, double value, uint8_t decimals = 3);
    bool set(const String &path, const char *value); // stored as a JSON string
    bool set(const String &path, const String &value);
    bool setJson(const String &path, const String &json); // raw JSON, e.g. "{\"on\":true}"
    bool remove(const String &path);                      // delete the value and everything under it

    // ---- Read (HTTP GET) ---------------------------------------------------
    // Each returns false on a network/HTTP error, when nothing is stored at
    // path, or when the stored value has a different type. `out` is only
    // changed on success.
    bool getBool(const String &path, bool &out);
    bool getInt(const String &path, long &out);
    bool getFloat(const String &path, double &out);
    bool getString(const String &path, String &out);
    bool getJson(const String &path, String &json); // raw JSON text, "null" if empty

    // ---- Diagnostics -------------------------------------------------------
    int lastStatus() const { return _status; }          // HTTP code, or <0 for network errors
    const String &lastError() const { return _error; }  // empty after a successful call

    // Close the kept-open connection (e.g. before deep sleep).
    void end();

private:
    bool request(const char *method, const String &path, const String *body, String *response);
    bool getValue(const String &path, String &json);

    WiFiClientSecure _client;
    HTTPClient _http;
    String _server, _apiKey;
    uint32_t _timeout = 5000;
    int _status = 0;
    String _error;
};
