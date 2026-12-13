// DHT11 simple test - Arduino Uno
// Wiring: S (signal) -> pin 4,  + -> 5V,  - -> GND.   Serial Monitor: 9600 baud.
// Needs the library "DHT sensor library" by Adafruit (Tools > Manage Libraries).
#include <DHT.h>

DHT dht(4, DHT11);

void setup() {
  Serial.begin(9600);
  dht.begin();
}

void loop() {
  delay(2000);
  float t = dht.readTemperature();
  float h = dht.readHumidity();
  if (isnan(t) || isnan(h)) {
    Serial.println("No reading: check the wiring");
  } else {
    Serial.print("Temperature: "); Serial.print(t, 0); Serial.print(" C   Humidity: "); Serial.print(h, 0); Serial.println(" %");
  }
}
