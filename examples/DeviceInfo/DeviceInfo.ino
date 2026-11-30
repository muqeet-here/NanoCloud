// Publishes this board's codename and pin wiring to devices/<codename>/info,
// then mirrors a relay from devices/<codename>/relay.
#include <WiFi.h>
#include <NanoCloud.h>

const char *WIFI_SSID = "YOUR_WIFI";
const char *WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";
const char *API_KEY = "YOUR_API_KEY"; // rtdb_... from the API keys page

const int RELAY_PIN = 21;
const int LED_PIN = 2;

NanoCloud cloud;
NanoDevice device("desk-lamp"); // codename: data lives under devices/desk-lamp

void setup() {
    Serial.begin(115200);
    pinMode(RELAY_PIN, OUTPUT);
    pinMode(LED_PIN, OUTPUT);

    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    while (WiFi.status() != WL_CONNECTED) delay(500);

    cloud.begin(API_KEY);

    device.model("Desk lamp controller").firmware("1.0.0")
          .pin(RELAY_PIN, "relay", "Desk lamp (230 V)")
          .pin(LED_PIN, "led", "Status LED");

    if (cloud.publish(device)) Serial.println("Published " + device.path("info"));
    else Serial.println("publish failed: " + cloud.lastError());
}

void loop() {
    bool on;
    if (cloud.getBool(device.path("relay"), on)) {
        digitalWrite(RELAY_PIN, on);
        digitalWrite(LED_PIN, on);
    }
    delay(1000);
}
