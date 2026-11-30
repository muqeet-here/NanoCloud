/*
  My own board: the "My own board" template's general-purpose streams.
    V0  reading  (here: a potentiometer / sensor on GPIO 34)
    V1  slider   (here: LED brightness on GPIO 2)
    V2  switch   (here: GPIO 4 on/off)
    V3  text     (terminal: whatever you type comes back)
  Rename them and add more in the app; then add nano.onWrite("yourKey", …) / nano.send("yourKey", …) here.
*/
#include <NanoCloud.h>

NanoCloud nano("custom");

void onV1(const NanoValue &v) { ledcWrite(2, map(v.asInt(), 0, 100, 0, 255)); nano.send("V1", v.asInt()); }
void onV2(const NanoValue &v) { digitalWrite(4, v.asBool()); nano.send("V2", v.asBool()); }
void onV3(const NanoValue &v) { nano.send("V3", String("Board heard: ") + v.asString()); }

void setup() {
  Serial.begin(115200);
  ledcAttach(2, 5000, 8);
  pinMode(4, OUTPUT);
  nano.setDebug(Serial);
  nano.onWrite("V1", onV1);
  nano.onWrite("V2", onV2);
  nano.onWrite("V3", onV3);
  nano.every(5000, [] { nano.send("V0", analogRead(34) * 100.0 / 4095, 1); });
  nano.begin();
}

void loop() {
  nano.run();
}
