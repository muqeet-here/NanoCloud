/*
  Smart plug: a relay you switch from the Nano Cloud app.
  Board: any ESP32. Template in the app: "Smart plug".

  1. Wire a relay module's IN pin to GPIO 26 (change RELAY_PIN below).
  2. Upload, then open Nano Cloud → Add device → Smart plug. The board's light blinks while it waits.
  3. Tools → Partition Scheme → "Minimal SPIFFS (1.9MB APP with OTA)" if the sketch is too big.
*/
#include <NanoCloud.h>

#define RELAY_PIN 26
#define LED_PIN 2            // on-board LED on most ESP32 dev boards

NanoCloud nano("smart-plug");

void onPower(const NanoValue &v) {
  bool on = v.asBool();
  digitalWrite(RELAY_PIN, on ? HIGH : LOW);
  nano.send("power", on);    // tell the app it happened
}

void setup() {
  Serial.begin(115200);
  pinMode(RELAY_PIN, OUTPUT);
  nano.setDebug(Serial);
  nano.setLed(LED_PIN);
  nano.setFirmwareVersion("1.0.0");
  nano.onWrite("power", onPower);
  nano.begin();
}

void loop() {
  nano.run();
}
