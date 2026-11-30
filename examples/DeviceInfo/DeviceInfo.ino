// Publishes this board's codename and relay GPIO to Nano Cloud, then switches
// the relay from devices/<codename>/pins/gpio<N>/state (true / false).
#include <WiFi.h>
#include <NanoCloud.h>

const char *WIFI_SSID = "YOUR_WIFI";
const char *WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";
const char *API_KEY = "YOUR_API_KEY"; // rtdb_... from the API keys page

const int RELAY_PIN = 21;

NanoCloud cloud;
NanoDevice device("desk-lamp"); // codename: data lives under devices/desk-lamp

void setup() {
    Serial.begin(115200);
    pinMode(RELAY_PIN, OUTPUT);

    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    while (WiFi.status() != WL_CONNECTED) delay(500);

    cloud.begin(API_KEY);
    device.model("Desk lamp controller").firmware("1.0.0").pin(RELAY_PIN, "relay");
    if (!cloud.publish(device)) Serial.println("publish failed: " + cloud.lastError());
}

void loop() {
    bool on;
    if (cloud.getBool(device.pinPath(RELAY_PIN, "state"), on)) digitalWrite(RELAY_PIN, on);
    delay(1000);
}
