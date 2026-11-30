/*
  Nano Cloud quickstart (ESP32).
  1. In Nano Cloud: Templates → New template; add datastreams V0 "Uptime" (Integer) and V1 "LED" (Integer, 0–1).
  2. Web dashboard: a Value widget on V0 and a Switch on V1.
  3. Devices → New device from the template; copy the three lines from its Device info tab over the ones below.
*/
#define NANO_TEMPLATE_ID   "TMPLxxxxxxxx"
#define NANO_TEMPLATE_NAME "Quickstart"
#define NANO_AUTH_TOKEN    "YourAuthToken"

#include <NanoCloud.h>

char ssid[] = "YourWiFi";
char pass[] = "YourWiFiPassword";

const int LED = 2;            // on-board LED on most ESP32 dev boards

NANO_WRITE(V1) {              // the Switch on V1 changed
  int on = param.asInt();
  digitalWrite(LED, on);
  Nano.virtualWrite(V1, on);  // report the real state back
}

NANO_CONNECTED() {
  Nano.syncVirtual(V1);       // restore the LED after a restart
}

void sendUptime() {
  Nano.virtualWrite(V0, millis() / 1000);
}

void setup() {
  Serial.begin(115200);
  pinMode(LED, OUTPUT);
  Nano.setDebug(Serial);
  Nano.begin(NANO_AUTH_TOKEN, ssid, pass);
  Nano.every(1000, sendUptime);
}

void loop() {
  Nano.run();
}
