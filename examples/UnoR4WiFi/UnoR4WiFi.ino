/*
  Arduino UNO R4 WiFi with the "My own board" template.
    V0  reading from A0 (0–100 %)
    V2  switch: the on-board LED
  Setup: upload, then in Nano Cloud → Add device → My own board → "Connect through its Wi-Fi hotspot".
  (The UNO R4 has no Bluetooth setup; the hotspot works on any phone.)
*/
#include <NanoCloud.h>

NanoCloud nano("custom");

void onV2(const NanoValue &v) { digitalWrite(LED_BUILTIN, v.asBool()); nano.send("V2", v.asBool()); }

void setup() {
  Serial.begin(115200);
  pinMode(LED_BUILTIN, OUTPUT);
  nano.setDebug(Serial);
  nano.setButton(2);                 // a push button from pin 2 to GND: hold 5 s to run setup again
  nano.onWrite("V2", onV2);
  nano.every(5000, [] { nano.send("V0", analogRead(A0) * 100.0 / 1023, 1); });
  nano.begin();
}

void loop() {
  nano.run();
}
