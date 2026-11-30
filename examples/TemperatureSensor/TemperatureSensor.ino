/*
  Temperature sensor. Board: any ESP32. Template in the app: "Temperature sensor".

  Works out of the box with the chip's own temperature sensor (reads warmer than the room).
  For real readings, wire a DHT22 to GPIO 4, install the "DHT sensor library" by Adafruit and
  uncomment USE_DHT below.
*/
#include <NanoCloud.h>
// #define USE_DHT
#ifdef USE_DHT
#include <DHT.h>
DHT dht(4, DHT22);
#endif

NanoCloud nano("temperature-sensor");

void sendReadings() {
#ifdef USE_DHT
  float t = dht.readTemperature(), h = dht.readHumidity();
  if (!isnan(t)) nano.send("temp", t, 1);
  if (!isnan(h)) nano.send("hum", h, 0);
#else
  nano.send("temp", temperatureRead(), 1);
#endif
  nano.send("battery", 100);    // replace with your battery measurement
}

void setup() {
  Serial.begin(115200);
#ifdef USE_DHT
  dht.begin();
#endif
  nano.setDebug(Serial);
  nano.setLed(2);
  nano.every(10000, sendReadings);   // every 10 seconds
  nano.begin();
}

void loop() {
  nano.run();
}
