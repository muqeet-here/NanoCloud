/*
  A sensor reading and a relay (ESP32).
  Datastreams: V0 "Temperature" (Double, °C, -40–125), V1 "Relay" (Integer, 0–1), V2 "Status" (String).
  Dashboard: Gauge on V0, Chart on V0, Switch on V1, Value or Terminal on V2.
*/
#define NANO_TEMPLATE_ID   "TMPLxxxxxxxx"
#define NANO_TEMPLATE_NAME "Greenhouse"
#define NANO_AUTH_TOKEN    "YourAuthToken"

#include <NanoCloud.h>

char ssid[] = "YourWiFi";
char pass[] = "YourWiFiPassword";

const int RELAY = 26;

NANO_WRITE(V1) {
  bool on = param.asInt();
  digitalWrite(RELAY, on);
  Nano.virtualWrite(V1, on);
  Nano.virtualWrite(V2, on ? "Pump running" : "Pump stopped");
}

void sendTemperature() {
  float t = temperatureRead();          // the chip's own sensor; swap in your DHT22 / DS18B20 / BME280 reading
  Nano.virtualWrite(V0, t);
}

void setup() {
  Serial.begin(115200);
  pinMode(RELAY, OUTPUT);
  Nano.setDebug(Serial);
  Nano.begin(NANO_AUTH_TOKEN, ssid, pass);
  Nano.every(5000, sendTemperature);
}

void loop() {
  Nano.run();
}
