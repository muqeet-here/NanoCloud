/*
  RGB light: an RGB LED (or a strip through MOSFETs) on three PWM pins.
  Board: any ESP32. Template in the app: "RGB light".
*/
#include <NanoCloud.h>

const int PIN_R = 25, PIN_G = 26, PIN_B = 27;

NanoCloud nano("rgb-light");
bool power = true;
uint8_t r = 255, g = 136, b = 0;
int brightness = 80;          // %
String effect = "still";

void show(uint8_t rr, uint8_t gg, uint8_t bb) {
  float k = power ? brightness / 100.0 : 0;
  ledcWrite(PIN_R, rr * k); ledcWrite(PIN_G, gg * k); ledcWrite(PIN_B, bb * k);
}

void onPower(const NanoValue &v) { power = v.asBool(); nano.send("power", power); show(r, g, b); }
void onColor(const NanoValue &v) { if (v.asColor(r, g, b)) { nano.sendColor("color", r, g, b); show(r, g, b); } }
void onBrightness(const NanoValue &v) { brightness = constrain(v.asInt(), 0, 100); nano.send("brightness", brightness); show(r, g, b); }
void onEffect(const NanoValue &v) { effect = v.asString(); nano.send("effect", effect); }

void animate() {                     // a little bit of life for "breathe" and "rainbow"
  unsigned long t = millis();
  if (!power || effect == "still") return;
  if (effect == "breathe") { float k = (sin(t / 600.0) + 1) / 2; show(r * k, g * k, b * k); }
  if (effect == "rainbow") { float h = (t % 6000) / 1000.0; show(255 * max(0.0f, 1 - fabsf(h - 1)), 255 * max(0.0f, 1 - fabsf(h - 3)), 255 * max(0.0f, 1 - fabsf(h - 5))); }
}

void setup() {
  Serial.begin(115200);
  ledcAttach(PIN_R, 5000, 8); ledcAttach(PIN_G, 5000, 8); ledcAttach(PIN_B, 5000, 8);
  show(r, g, b);
  nano.setDebug(Serial);
  nano.onWrite("power", onPower);
  nano.onWrite("color", onColor);
  nano.onWrite("brightness", onBrightness);
  nano.onWrite("effect", onEffect);
  nano.every(30, animate);
  nano.begin();
}

void loop() {
  nano.run();
}
