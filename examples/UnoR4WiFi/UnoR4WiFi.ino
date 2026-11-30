/*
  Arduino UNO R4 WiFi.
  Datastreams: V0 "Light level" (Integer, 0–1023), V1 "LED" (Integer, 0–1).
  Dashboard: Gauge on V0, Switch on V1.
*/
#define NANO_TEMPLATE_ID   "TMPLxxxxxxxx"
#define NANO_TEMPLATE_NAME "UNO R4"
#define NANO_AUTH_TOKEN    "YourAuthToken"

#include <NanoCloud.h>

char ssid[] = "YourWiFi";
char pass[] = "YourWiFiPassword";

NANO_WRITE(V1) {
  digitalWrite(LED_BUILTIN, param.asInt());
  Nano.virtualWrite(V1, param.asInt());
}

void sendLight() {
  Nano.virtualWrite(V0, analogRead(A0));
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_BUILTIN, OUTPUT);
  Nano.setDebug(Serial);
  Nano.begin(NANO_AUTH_TOKEN, ssid, pass);
  Nano.every(5000, sendLight);
}

void loop() {
  Nano.run();
}
