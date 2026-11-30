# NanoCloud for Arduino

Connect **ESP32** boards and the **Arduino UNO R4 WiFi** to [Nano Cloud](https://cloud.thenanoindustries.com).

1. In Nano Cloud: **Templates → New template**, add **datastreams** (virtual pins V0–V255) and design its **web dashboard**.
2. **Devices → New device** from the template; copy the three `#define` lines from its **Device info** tab.
3. Use them in your sketch:

```cpp
#define NANO_TEMPLATE_ID   "TMPLxxxxxxxx"
#define NANO_TEMPLATE_NAME "Greenhouse"
#define NANO_AUTH_TOKEN    "YourAuthToken"

#include <NanoCloud.h>

char ssid[] = "YourWiFi";
char pass[] = "YourWiFiPassword";

NANO_WRITE(V1) {                  // runs when V1 changes in the app
  digitalWrite(2, param.asInt());
}

NANO_CONNECTED() {                // runs on every (re)connect
  Nano.syncVirtual(V1);
}

void sendTemperature() {
  Nano.virtualWrite(V0, 23.5);
}

void setup() {
  pinMode(2, OUTPUT);
  Nano.begin(NANO_AUTH_TOKEN, ssid, pass);
  Nano.every(5000, sendTemperature);
}

void loop() {
  Nano.run();
}
```

## Install

* Arduino IDE: **Sketch → Include Library → Add .ZIP Library…** with this repository's ZIP, plus **ArduinoJson** 7 from the Library Manager.
* ESP32: Boards Manager → *esp32 by Espressif* **3.0 or newer**. UNO R4 WiFi: *Arduino UNO R4 Boards*.

## API

| | |
|---|---|
| `Nano.begin(token, ssid, pass)` | join Wi-Fi and connect (`Nano.config(token)` if you handle Wi-Fi yourself) |
| `Nano.run()` | call from `loop()`; avoid long `delay()`s |
| `Nano.virtualWrite(V0, value)` | send a number, `true`/`false` or text to a virtual pin |
| `NANO_WRITE(Vn) { … }` | runs when the app changes Vn; `param.asInt()`, `asFloat()`, `asDouble()`, `asStr()`, `asString()` |
| `NANO_CONNECTED() { … }` | runs on every (re)connect |
| `Nano.syncVirtual(Vn)` / `Nano.syncAll()` | get the current value(s) again |
| `Nano.every(ms, fn)` | repeat a function |
| `Nano.connected()`, `Nano.setDebug(Serial)` | state, logging |

`#define NANO_SERVER "https://…"` before the include points the library at another Nano Cloud server.

ESP32 uses MQTT over secure WebSocket (certificates checked); the UNO R4 WiFi uses the HTTPS API.

Older versions: v2.0.0 (setup-code flow) and v0.3.0 (realtime-database client) are tagged in this repository.

MIT © The Nano Industries
