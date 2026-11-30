// Writes the chip temperature to devices/esp32-1/temp and drives the
// onboard LED from devices/esp32-1/led (true / false), every 2 seconds.
#include <WiFi.h>
#include <NanoCloud.h>

const char *WIFI_SSID = "YOUR_WIFI";
const char *WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";
const char *API_KEY = "YOUR_API_KEY"; // rtdb_... from the API keys page
const char *DEVICE = "esp32-1";
const int LED_PIN = 2;

NanoCloud cloud;

void setup() {
    Serial.begin(115200);
    pinMode(LED_PIN, OUTPUT);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    while (WiFi.status() != WL_CONNECTED) delay(500);
    Serial.println("Wi-Fi connected");

    cloud.begin(API_KEY); // defaults to https://cloud.thenanoindustries.com
}

void loop() {
    String base = String("devices/") + DEVICE;

    if (!cloud.set(base + "/temp", temperatureRead(), 1))
        Serial.println("write failed: " + cloud.lastError());

    bool led;
    if (cloud.getBool(base + "/led", led)) digitalWrite(LED_PIN, led);
    else Serial.println("read failed: " + cloud.lastError());

    delay(2000);
}
