# NanoCloud for Arduino

Connect an **ESP32** or **Arduino UNO R4 WiFi** to [Nano Cloud](https://cloud.thenanoindustries.com) and control it
from your phone. There are no Wi-Fi passwords or tokens in your code: the app sets the board up in three taps.

> **Version 2** is a new library for the new Nano Cloud (devices, dashboards, three-tap setup).
> The previous realtime-database client (0.3.x: `set`/`get` over HTTPS) lives on the
> [`v1` branch](https://github.com/muqeet-here/NanoCloud/tree/v1) (tag `v0.3.0`) and keeps working with existing boards.

```cpp
#include <NanoCloud.h>

NanoCloud nano("smart-plug");

void onPower(const NanoValue &v) {
  digitalWrite(26, v.asBool());
  nano.send("power", v.asBool());      // tell the app it happened
}

void setup() {
  pinMode(26, OUTPUT);
  nano.onWrite("power", onPower);
  nano.begin();
}

void loop() {
  nano.run();
}
```

## Install

1. **Arduino IDE → Sketch → Include Library → Add .ZIP Library…** and pick the ZIP of this repository
   (green **Code** button → *Download ZIP*).
2. Install **ArduinoJson** (by Benoit Blanchon, version 7) from the Library Manager.
3. Board support:
   * **ESP32**: Boards Manager → *esp32 by Espressif*, **version 3.0 or newer**.
     Choose **Tools → Partition Scheme → "Minimal SPIFFS (1.9MB APP with OTA)"** (Bluetooth + Wi-Fi + TLS need the room).
   * **UNO R4 WiFi**: Boards Manager → *Arduino UNO R4 Boards*.

## Set up a board

1. Upload one of the examples (**File → Examples → NanoCloud**).
2. The board's light **blinks fast**: it's in setup mode, advertising Bluetooth and a Wi-Fi hotspot called `Nano-XXXX`.
3. In the Nano Cloud app tap **＋ Add device**, pick the matching type, then:
   * **Find it with Bluetooth** (ESP32, on Android or desktop Chrome/Edge), or
   * **Connect through its Wi-Fi hotspot** (any phone, and the only option on the UNO R4).
4. Type your Wi-Fi password. The board joins your network, links itself to your account, and the app
   celebrates when it comes online. Its dashboard is ready straight away.

The board remembers everything. To start over (new Wi-Fi, new owner), **hold the BOOT button for 5 seconds**
(on the UNO R4, the button you set with `setButton()`); the light flickers, then setup mode starts again.

| Light | Meaning |
|---|---|
| fast blink | setup mode: waiting for the app |
| slow blink | joining Wi-Fi / connecting to Nano Cloud |
| steady on | online |

## API

| | |
|---|---|
| `NanoCloud nano("type")` | `type` = the template it matches: `temperature-sensor`, `smart-plug`, `rgb-light`, `custom` (My own board) or your own |
| `nano.onWrite("key", fn)` | `fn(const NanoValue &v)` runs when the app sets that datastream (switch, slider, colour…) |
| `nano.send("key", value)` | send a reading: `float` (`send("temp", 21.5, 1)` = 1 decimal), `int`, `bool`, text |
| `nano.sendColor("key", r, g, b)` · `nano.sendLocation("key", lat, lon)` · `nano.sendJson("key", "{…}")` | colours, GPS, anything else |
| `nano.every(ms, fn)` | run `fn` every `ms` milliseconds (no `delay()` needed) |
| `nano.run()` | call from `loop()`; keep `loop()` free of long `delay()`s |
| `nano.isOnline()` · `nano.deviceId()` · `nano.factoryReset()` | state |
| `nano.setLed(pin)` · `nano.setButton(pin)` · `nano.setFirmwareVersion("1.2.0")` · `nano.setDebug(Serial)` | options, before `begin()` |

`NanoValue`: `asBool()`, `asInt()`, `asFloat()`, `asString()`, `asColor(r, g, b)`, and `json()` for objects
(joystick `{"x":…,"y":…}`, schedules).

After acting on a command, `send()` the new value back. That's how the app knows it worked; the switch shows the
board's real state. On reconnect the board receives the last value of every control, so it comes back the way you left it.

## How it works

* **Setup**: the app makes a short-lived, single-use setup code and hands it to the board with your Wi-Fi details
  (over Bluetooth, or through the board's setup page at `http://192.168.4.1`). The board joins Wi-Fi and trades the code
  for its own credentials, stored in flash. Your Wi-Fi password goes only to the board.
* **ESP32**: MQTT over secure WebSocket (port 443, works through firewalls), certificates checked against the ESP32's
  built-in CA bundle. Each board has its own login and can only touch its own topics.
* **UNO R4 WiFi**: the HTTPS device API. Readings are batched every 2 s and commands fetched every 3 s.
* Protocol details: [device protocol](https://github.com/muqeet-here/NanoCloud/blob/main/PROTOCOL.md).

## Troubleshooting

| | |
|---|---|
| “Your Wi-Fi password didn’t work” | It's case-sensitive. Hold BOOT for 5 s and try again. |
| “The board couldn’t find your Wi-Fi” | ESP32 and UNO R4 only use **2.4 GHz** networks. Many routers show it with “2.4G” in the name. |
| Sketch too big | ESP32: Tools → Partition Scheme → *Minimal SPIFFS (1.9MB APP with OTA)* or *Huge APP*. |
| Nothing in the app | Open the Serial Monitor at 115200 with `nano.setDebug(Serial)` to see each step. |

## License

MIT © The Nano Industries
