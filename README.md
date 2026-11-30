# NanoCloud

Arduino library for reading and writing values in a
[Nano Cloud](https://cloud.thenanoindustries.com) realtime database from an
ESP32.

```cpp
cloud.set("devices/esp32-1/temp", 23.5);         // write

bool led;
if (cloud.getBool("devices/esp32-1/led", led))   // read
    digitalWrite(2, led);
```

- One call per read or write, with typed helpers for `bool`, integers,
  floats and strings, plus raw JSON.
- Keeps the HTTPS connection open between calls, so only the first request
  pays for the TLS handshake (about 1 s on an ESP32).
- Never crashes or hangs on network trouble: every call returns `true` or
  `false`, and `lastError()` says what went wrong.

## Installation

**PlatformIO**: add the repository to `lib_deps` in `platformio.ini`:

```ini
lib_deps =
    https://github.com/muqeet-here/NanoCloud.git
```

**Arduino IDE**: download this repository as a ZIP (*Code → Download ZIP*),
then *Sketch → Include Library → Add .ZIP Library…*.

Requires the ESP32 Arduino core. No other dependencies.

## Getting started

1. In Nano Cloud, open **Realtime Database → Connect a device** and create an
   API key on the **API keys** page. Keys start with `rtdb_`.
2. Flash this sketch with your Wi-Fi details and key:

```cpp
#include <WiFi.h>
#include <NanoCloud.h>

NanoCloud cloud;

void setup() {
    Serial.begin(115200);
    pinMode(2, OUTPUT);

    WiFi.begin("YOUR_WIFI", "YOUR_WIFI_PASSWORD");
    while (WiFi.status() != WL_CONNECTED) delay(500);

    cloud.begin("rtdb_your_api_key");
}

void loop() {
    // Write the chip temperature
    if (!cloud.set("devices/esp32-1/temp", temperatureRead(), 1))
        Serial.println("write failed: " + cloud.lastError());

    // Drive the LED from a true/false value in the database
    bool led;
    if (cloud.getBool("devices/esp32-1/led", led)) digitalWrite(2, led);
    else Serial.println("read failed: " + cloud.lastError());

    delay(2000);
}
```

3. Set `devices/esp32-1/led` to `true` or `false` in the Nano Cloud dashboard
   and watch the LED follow it.

The same sketch is in [`examples/BasicReadWrite`](examples/BasicReadWrite).

## API

### Setup

| Method | Description |
|---|---|
| `begin(apiKey)` | Connect to the hosted service at `https://cloud.thenanoindustries.com`. |
| `begin(apiKey, server)` | Use a different server, e.g. a self-hosted one: `begin(key, "https://192.168.1.20")`. |
| `setTimeout(ms)` | Connect and response timeout for each request. Default `5000`. |
| `setCACert(pem)` | Verify the server's certificate against a PEM root certificate. Verification is **off** by default so self-signed servers work; turn it on for production devices. |
| `end()` | Close the open connection, e.g. before deep sleep. |

### Writing

`set` replaces whatever is stored at the path.

| Method | Stored as |
|---|---|
| `set(path, bool)` | `true` / `false` |
| `set(path, int / long / unsigned …)` | number |
| `set(path, double, decimals = 3)` | number with the given decimals |
| `set(path, const char* / String)` | JSON string (quotes and special characters are escaped for you) |
| `setJson(path, json)` | raw JSON, e.g. `setJson("devices/lamp", "{\"on\":true,\"level\":40}")` |
| `remove(path)` | deletes the value and everything under it |

Values written with `setJson` can be read back field by field:
`getBool("devices/lamp/on", on)`.

### Reading

Each getter takes the path and a variable to fill. It returns `true` on
success; on failure it returns `false` and leaves the variable unchanged.

| Method | Reads |
|---|---|
| `getBool(path, bool &out)` | `true` / `false` |
| `getInt(path, long &out)` | whole number |
| `getFloat(path, double &out)` | any number |
| `getString(path, String &out)` | string, with JSON escapes decoded |
| `getJson(path, String &json)` | the raw JSON text, or `"null"` if nothing is stored |

A getter returns `false` when the request fails, when nothing is stored at the
path, or when the stored value is a different type (for example `getBool` on
a number).

### Describing a device

`NanoDevice` gives a device a **codename** and lists **which GPIOs it uses**.
The codename is where the device keeps its data: `devices/<codename>/…`.
Pins have no names in the firmware; name them from your app.

```cpp
NanoDevice device("smart-relay");
device.model("Smart Relay 2CH").firmware("1.1.0")
      .pin(21, "relay")
      .pin(22, "relay");

cloud.publish(device);                          // info + pins
cloud.set(device.pinPath(21, "state"), true);   // switch GPIO21 on
```

Resulting database:

```
devices/smart-relay/
  info          { "codename": "smart-relay", "model": "Smart Relay 2CH", "firmware": "1.1.0",
                  "chip": "ESP32-D0WD-V3", "mac": "88:57:21:B3:34:E4" }
  pins/gpio21   { "gpio": 21, "type": "relay", "mode": "output", "state": true }
  pins/gpio22   { "gpio": 22, "type": "relay", "mode": "output", "state": false }
```

Your app can add any field to a pin, such as `"name": "Living room light"`.
`publish()` writes only `gpio`, `type` and `mode`, one field at a time, so it
never overwrites names or state.

| Method | Description |
|---|---|
| `NanoDevice(codename)` | Codename: short id with letters, digits, `-` or `_`, e.g. `kitchen-1`. Give every board its own. |
| `NanoDevice(codename, root)` | Same, under a different folder than `devices`. |
| `model(text)`, `firmware(text)` | Optional details for `info`. |
| `pin(gpio, type, mode = Output)` | Declares a GPIO. `type` is the kind of part: `relay`, `led`, `button`, `sensor`, … Up to 24 pins. |
| `path(child)` | `devices/<codename>/<child>` |
| `pinPath(gpio, child)` | `devices/<codename>/pins/gpio<N>/<child>`, e.g. `pinPath(21, "state")` |
| `cloud.publish(device)` | Writes `info` and each pin's `gpio`/`type`/`mode`. Call once after connecting. |

Pins are stored as `gpio21` rather than `21`, because some databases turn
number-like keys into arrays. A full sketch is in
[`examples/DeviceInfo`](examples/DeviceInfo).

### Errors

| Method | Description |
|---|---|
| `lastError()` | Why the last call failed, e.g. `Wi-Fi not connected`, `could not connect to https://…`, `HTTP 401: {"error":"Invalid API key."}`, `no value at devices/esp32-1/led`. Empty after a successful call. |
| `lastStatus()` | HTTP status of the last call, or a negative number for network errors (see `HTTPClient::errorToString`). |

## Notes

- **Paths** are slash-separated, like `devices/esp32-1/temp`. A leading `/`
  is ignored, and other special characters are URL-encoded for you.
- **Blocking**: each call waits for the server's answer (or the timeout).
  Avoid calling it from time-critical code or interrupt handlers.
- **API key**: sent in the `Authorization: Bearer` header, not the URL.
  Anyone with the key can read and write your database, so don't commit it to
  a public repository.

## License

[MIT](LICENSE)
