# Device protocol

The Nano Arduino library does all of this for you. This page is for people writing their own firmware.

## 1. Setup (claim)

The app gives the board an 8-character **setup code** (over Bluetooth or the board's hotspot page).
Once the board is on Wi-Fi:

```http
POST /api/device/v1/claim/progress     {"code":"K7QP3MXA","stage":"wifi"}            (optional, shows progress)
POST /api/device/v1/claim              {"code":"K7QP3MXA","board":"esp32","chip":"ESP32-S3","mac":"AA:BB:…","fw":"1.0.0"}
```

Answer (store it in flash; it is shown nowhere else):

```json
{ "deviceId": "nd_k3m9…", "token": "…",
  "mqtt": { "url": "wss://cloud.thenanoindustries.com/mqtt", "username": "nd_k3m9…", "clientId": "nd_k3m9…", "base": "nano/nd_k3m9…", "keepalive": 30 },
  "http": { "base": "https://cloud.thenanoindustries.com/api/device/v1" } }
```

If Wi-Fi fails, report why so the app can explain it, then reopen the hotspot:
`{"code":…,"stage":"failed","detail":"wifi_password" | "wifi_not_found" | "wifi_5ghz" | "no_internet" | "cloud_unreachable"}`.

## 2. MQTT (recommended)

| | |
|---|---|
| URL | `wss://cloud.thenanoindustries.com/mqtt` (MQTT 3.1.1 or 5 over WebSocket, TLS) |
| client id / username | the device id |
| password | the token |
| last will | `nano/<id>/status` = `{"online":false}`, retained, QoS 1 |

| Topic | Direction | Payload |
|---|---|---|
| `nano/<id>/status` | device → cloud, retained | `{"online":true,"fw":"1.0.0","rssi":-60,"ip":"192.168.1.20","battery":87}` after connecting; repeat every 60 s for fresh RSSI/battery |
| `nano/<id>/up/<stream>` | device → cloud | one value: `21.5`, `true`, `"text"`, `"#ff8800"`, `{"lat":33.6,"lon":73.0}` |
| `nano/<id>/up` | device → cloud | several values: `{"temp":21.5,"hum":40}` |
| `nano/<id>/down/<stream>` | cloud → device, retained | a value the user/automation set (JSON). Retained, so after a reboot the board gets the latest state again |
| `nano/<id>/ota` | device → cloud | `{"status":"downloading","progress":40}` · `installing` · `done` · `failed` · `rolled_back` |
| `nano/<id>/ota/cmd` | cloud → device | `{"url":…,"version":…,"sha256":…,"signature":…}` |

After acting on a command, publish the new value back on `up/<stream>`: that's how the app knows it happened.

## 3. HTTP (boards without MQTT)

`Authorization: Bearer <token>` on every call.

```http
POST /api/device/v1/data        {"temp":21.5,"hum":40}        or ?key=temp&value=21.5
POST /api/device/v1/status      {"fw":"1.0.0","rssi":-60,"battery":87}
GET  /api/device/v1/commands?wait=25    → {"commands":{"power":true}}   (long poll: answers as soon as there is one)
GET  /api/device/v1/config      → streams + last values (restore state after a reboot)
```

An HTTP device counts as offline after three missed heartbeats (template setting, default 60 s).

## 4. Setup transports (what the app talks to)

**Bluetooth (ESP32)**: advertises as `Nano-XXXX` with service `6e616e6f-0001-4c0d-b10e-6e616e6f636c`:

| Characteristic | UUID | |
|---|---|---|
| info | `6e616e6f-0002-…` | read: `{"type","board","chip","mac","fw","lib"}` |
| provision | `6e616e6f-0003-…` | write: `{"ssid","password","code","cloud"}` |
| status | `6e616e6f-0004-…` | notify: `{"stage":"wifi"|"cloud"|"done"|"failed","detail":…}` |
| networks | `6e616e6f-0005-…` | read: `[{"ssid","rssi","secure","band"}]` |

**Hotspot**: open network `Nano-XXXX`, page at `http://192.168.4.1/?code=…&cloud=…&ssid=…`;
`GET /scan`, `POST /connect` (form: ssid, pass, code, cloud), `GET /state` → `{"stage","detail"}`.
