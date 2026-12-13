// ESP32 wiring diagnosis: I2C scan (MPU6050, DS3231) + DS18B20 line check. Serial Monitor 115200 baud.
// Expected: 0x68 = DS3231, 0x69 = MPU6050, 0x57 = memory chip on the DS3231 module (normal, ignore it).
#include <Wire.h>
#include <OneWire.h>

OneWire ow(4);                                        // DS18B20 data on GPIO4

void setup() {
  Serial.begin(115200);
  Wire.begin(25, 14);
}

void loop() {
  Serial.println("\n--- I2C scan (SDA 25, SCL 14) ---");
  int found = 0;
  for (uint8_t a = 1; a < 127; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) {
      Serial.printf("found 0x%02X", a);
      if (a == 0x68) Serial.print("  (DS3231, or an MPU6050 whose AD0 is NOT on 3.3V)");
      if (a == 0x69) Serial.print("  (MPU6050 with AD0 on 3.3V: correct)");
      if (a == 0x57) Serial.print("  (memory chip on the DS3231 module: normal)");
      Serial.println();
      found++;
    }
  }
  if (!found) Serial.println("nothing found: check SDA/SCL wires and 3.3V/GND");

  Serial.println("--- DS18B20 on GPIO4 ---");
  pinMode(4, INPUT_PULLDOWN);                         // weak pull-down: only a real 4.7k to 3.3V can beat it
  delay(20);
  Serial.println(digitalRead(4) ? "line HIGH against the pull-down: the 4.7k to 3.3V is there"
                                : "line LOW: the 4.7k to 3.3V is missing, loose, or on the wrong rail (or data is shorted to GND)");
  Serial.println(ow.reset() ? "probe answered: YES" : "probe answered: NO");
  delay(3000);
}
