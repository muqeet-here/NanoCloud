#include "NanoCloud.h"

#include <WiFi.h>
#include <math.h>
#include <stdlib.h>

namespace {

bool isUnreserved(char c) {
    return isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_' || c == '.' || c == '~';
}

// Percent-encode a database path, keeping "/" as the separator.
String encodePath(const String &in) {
    static const char hex[] = "0123456789ABCDEF";
    String out;
    out.reserve(in.length() + 8);
    for (size_t i = 0; i < in.length(); ++i) {
        char c = in[i];
        if (isUnreserved(c) || c == '/') {
            out += c;
        } else {
            uint8_t b = static_cast<uint8_t>(c);
            out += '%';
            out += hex[b >> 4];
            out += hex[b & 0x0F];
        }
    }
    return out;
}

String jsonQuote(const String &in) {
    static const char hex[] = "0123456789abcdef";
    String out;
    out.reserve(in.length() + 2);
    out += '"';
    for (size_t i = 0; i < in.length(); ++i) {
        char c = in[i];
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            default:
                if (static_cast<uint8_t>(c) < 0x20) {
                    out += "\\u00";
                    out += hex[(c >> 4) & 0x0F];
                    out += hex[c & 0x0F];
                } else {
                    out += c;
                }
        }
    }
    out += '"';
    return out;
}

void appendUtf8(String &out, uint32_t cp) {
    if (cp < 0x80) {
        out += static_cast<char>(cp);
    } else if (cp < 0x800) {
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

// Decode a JSON string literal ("..."), returns false if `in` isn't one.
bool jsonUnquote(const String &in, String &out) {
    if (in.length() < 2 || in[0] != '"' || in[in.length() - 1] != '"') return false;
    String s;
    s.reserve(in.length());
    for (size_t i = 1; i + 1 < in.length(); ++i) {
        char c = in[i];
        if (c != '\\') {
            s += c;
            continue;
        }
        if (++i + 1 >= in.length()) return false;
        switch (in[i]) {
            case '"': s += '"'; break;
            case '\\': s += '\\'; break;
            case '/': s += '/'; break;
            case 'b': s += '\b'; break;
            case 'f': s += '\f'; break;
            case 'n': s += '\n'; break;
            case 'r': s += '\r'; break;
            case 't': s += '\t'; break;
            case 'u': {
                if (i + 4 > in.length() - 2) return false; // need 4 hex digits before the closing quote
                String hex = in.substring(i + 1, i + 5);
                char *end = nullptr;
                uint32_t cp = strtoul(hex.c_str(), &end, 16);
                if (!end || *end) return false;
                appendUtf8(s, cp);
                i += 4;
                break;
            }
            default: return false;
        }
    }
    out = s;
    return true;
}

} // namespace

void NanoCloud::begin(const String &apiKey, const String &server) {
    _apiKey = apiKey;
    _server = server;
    while (_server.endsWith("/")) _server.remove(_server.length() - 1);
    _client.setInsecure();
    _http.setReuse(true);
}

void NanoCloud::setCACert(const char *rootCaPem) {
    end();
    if (rootCaPem) _client.setCACert(rootCaPem);
    else _client.setInsecure();
}

void NanoCloud::setTimeout(uint32_t ms) { _timeout = ms; }

void NanoCloud::end() {
    _http.setReuse(false);
    _http.end();
    _client.stop();
    _http.setReuse(true);
}

bool NanoCloud::request(const char *method, const String &path, const String *body, String *response) {
    _status = 0;
    _error = "";
    if (!_apiKey.length()) {
        _error = "begin() not called";
        return false;
    }
    if (WiFi.status() != WL_CONNECTED) {
        _error = "Wi-Fi not connected";
        return false;
    }

    String clean = path;
    while (clean.startsWith("/")) clean.remove(0, 1);
    String url = _server + "/api/v1/db/" + encodePath(clean);

    _http.setConnectTimeout(_timeout);
    _http.setTimeout(_timeout);
    if (!_http.begin(_client, url)) {
        _error = "invalid server address";
        return false;
    }
    // Key goes in a header, not the URL, so it never shows up in access logs.
    _http.addHeader("Authorization", "Bearer " + _apiKey);
    if (body) _http.addHeader("Content-Type", "application/json");
    int code = body ? _http.sendRequest(method, *body) : _http.sendRequest(method);
    _status = code;

    if (code <= 0) {
        // HTTPClient reports every failed connect (timeout, DNS, TLS) as
        // "connection refused", which is misleading; say what we know.
        _error = code == HTTPC_ERROR_CONNECTION_REFUSED ? String("could not connect to ") + _server
                                                        : HTTPClient::errorToString(code);
        _http.end();
        _client.stop(); // drop a half-dead connection so the next call starts fresh
        return false;
    }
    String text = _http.getString();
    _http.end();
    text.trim();

    if (code < 200 || code >= 300) {
        _error = "HTTP " + String(code);
        if (text.length()) _error += ": " + text.substring(0, 120);
        return false;
    }
    if (response) *response = text;
    return true;
}

bool NanoCloud::getValue(const String &path, String &json) {
    if (!request("GET", path, nullptr, &json)) return false;
    if (json.length() == 0 || json == "null") {
        _error = "no value at " + path;
        return false;
    }
    return true;
}

// ---- Write -----------------------------------------------------------------

bool NanoCloud::setJson(const String &path, const String &json) { return request("PUT", path, &json, nullptr); }

bool NanoCloud::remove(const String &path) { return setJson(path, "null"); }

bool NanoCloud::set(const String &path, bool value) { return setJson(path, value ? "true" : "false"); }
bool NanoCloud::set(const String &path, int value) { return setJson(path, String(value)); }
bool NanoCloud::set(const String &path, unsigned int value) { return setJson(path, String(value)); }
bool NanoCloud::set(const String &path, long value) { return setJson(path, String(value)); }
bool NanoCloud::set(const String &path, unsigned long value) { return setJson(path, String(value)); }
bool NanoCloud::set(const String &path, const char *value) { return setJson(path, jsonQuote(value ? value : "")); }
bool NanoCloud::set(const String &path, const String &value) { return setJson(path, jsonQuote(value)); }

bool NanoCloud::set(const String &path, double value, uint8_t decimals) {
    if (!isfinite(value)) {
        _status = 0;
        _error = "value is NaN or infinite (not valid JSON)";
        return false;
    }
    return setJson(path, String(value, static_cast<unsigned int>(decimals)));
}

// ---- Read ------------------------------------------------------------------

bool NanoCloud::getJson(const String &path, String &json) { return request("GET", path, nullptr, &json); }

bool NanoCloud::getBool(const String &path, bool &out) {
    String json;
    if (!getValue(path, json)) return false;
    if (json == "true") out = true;
    else if (json == "false") out = false;
    else {
        _error = "not a boolean: " + json.substring(0, 40);
        return false;
    }
    return true;
}

bool NanoCloud::getInt(const String &path, long &out) {
    String json;
    if (!getValue(path, json)) return false;
    char *end = nullptr;
    long value = strtol(json.c_str(), &end, 10);
    if (end == json.c_str() || *end) {
        _error = "not an integer: " + json.substring(0, 40);
        return false;
    }
    out = value;
    return true;
}

bool NanoCloud::getFloat(const String &path, double &out) {
    String json;
    if (!getValue(path, json)) return false;
    char *end = nullptr;
    double value = strtod(json.c_str(), &end);
    if (end == json.c_str() || *end) {
        _error = "not a number: " + json.substring(0, 40);
        return false;
    }
    out = value;
    return true;
}

bool NanoCloud::getString(const String &path, String &out) {
    String json;
    if (!getValue(path, json)) return false;
    if (!jsonUnquote(json, out)) {
        _error = "not a string: " + json.substring(0, 40);
        return false;
    }
    return true;
}

// ---- Devices ---------------------------------------------------------------

NanoDevice::NanoDevice(const String &codename, const String &root) : _codename(codename), _root(root) {
    while (_root.endsWith("/")) _root.remove(_root.length() - 1);
}

NanoDevice &NanoDevice::model(const String &model) {
    _model = model;
    return *this;
}

NanoDevice &NanoDevice::firmware(const String &version) {
    _firmware = version;
    return *this;
}

NanoDevice &NanoDevice::pin(uint8_t gpio, const String &type, NanoPinMode mode) {
    for (uint8_t i = 0; i < _pinCount; ++i) {
        if (_pins[i].gpio == gpio) {
            _pins[i] = {gpio, type, mode};
            return *this;
        }
    }
    if (_pinCount < MAX_PINS) _pins[_pinCount++] = {gpio, type, mode};
    return *this;
}

String NanoDevice::path(const String &child) const {
    String out = _root + "/" + _codename;
    if (child.length()) out += (child.startsWith("/") ? "" : "/") + child;
    return out;
}

// "gpio21" rather than "21": number-like keys can turn into arrays.
String NanoDevice::pinPath(uint8_t gpio, const String &child) const {
    String out = path("pins/gpio" + String(gpio));
    if (child.length()) out += "/" + child;
    return out;
}

String NanoDevice::infoJson() const {
    String json = "{\"codename\":" + jsonQuote(_codename);
    if (_model.length()) json += ",\"model\":" + jsonQuote(_model);
    if (_firmware.length()) json += ",\"firmware\":" + jsonQuote(_firmware);
    json += ",\"chip\":" + jsonQuote(ESP.getChipModel());
    json += ",\"mac\":" + jsonQuote(WiFi.macAddress());
    json += "}";
    return json;
}

bool NanoCloud::publish(const NanoDevice &device) {
    if (!setJson(device.path("info"), device.infoJson())) return false;
    for (uint8_t i = 0; i < device._pinCount; ++i) {
        const NanoDevice::Pin &p = device._pins[i];
        // Field by field, so a name or state set from an app is kept.
        if (!set(device.pinPath(p.gpio, "gpio"), static_cast<int>(p.gpio)) ||
            !set(device.pinPath(p.gpio, "type"), p.type) ||
            !set(device.pinPath(p.gpio, "mode"), p.mode == NanoPinMode::Input ? "input" : "output"))
            return false;
    }
    return true;
}
