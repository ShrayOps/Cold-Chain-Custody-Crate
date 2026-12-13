// ============================================================================
// DHT11 TEST - Arduino Uno   (no library needed)
//
// Wiring, 3-pin DHT11 module (S / middle / -):
//   S (signal)  -> Uno pin 4
//   middle (+)  -> Uno 5V       (3.3V also works)
//   -           -> Uno GND
// Bare 4-pin DHT11 (pins 1-4 from the front): pin 1 -> 5V, pin 2 -> Uno pin 4,
//   pin 3 not connected, pin 4 -> GND, and a 10k resistor between pin 1 and pin 2.
//   (The 3-pin module already has that resistor.)
//
// Serial Monitor: 9600 baud. A reading is taken every 2 seconds.
// After 10 readings it prints a summary and PASS if at least 8 were good.
// Warm the sensor with your fingers or breathe on it: the numbers should rise.
//
// The DHT11 reads whole degrees, +-2 C, and humidity +-5 %. That is normal.
// ============================================================================

const int DHT_PIN = 4;
const unsigned long EVERY_MS = 2000;
const int TOTAL = 10;

enum { R_OK = 0, R_NO_RESPONSE = 1, R_TIMEOUT = 2, R_CHECKSUM = 3 };

uint8_t data[5];
int good = 0, noResp = 0, timeouts = 0, badSum = 0, count = 0;
unsigned long lastRead = 0;

bool checksumOk(const uint8_t d[5]) { return d[4] == (uint8_t)(d[0] + d[1] + d[2] + d[3]); }

int readDht11() {
  for (int i = 0; i < 5; i++) data[i] = 0;
  pinMode(DHT_PIN, OUTPUT);
  digitalWrite(DHT_PIN, LOW);
  delay(20);                                   // start signal: pull low 18 ms or more
  pinMode(DHT_PIN, INPUT_PULLUP);              // let go: the sensor answers
  noInterrupts();
  int rc = R_OK;
  if (pulseIn(DHT_PIN, LOW, 1000) == 0) rc = R_NO_RESPONSE;          // sensor pulls low ~80 us
  else if (pulseIn(DHT_PIN, HIGH, 1000) == 0) rc = R_NO_RESPONSE;    // then high ~80 us
  else {
    for (int i = 0; i < 40; i++) {
      unsigned long w = pulseIn(DHT_PIN, HIGH, 1000);                // short = 0 (~27 us), long = 1 (~70 us)
      if (w == 0) { rc = R_TIMEOUT; break; }
      data[i / 8] <<= 1;
      if (w > 48) data[i / 8] |= 1;
    }
  }
  interrupts();
  if (rc == R_OK && !checksumOk(data)) rc = R_CHECKSUM;
  return rc;
}

void setup() {
  Serial.begin(9600);
  pinMode(LED_BUILTIN, OUTPUT);
  delay(1200);                                 // DHT11 needs about 1 s after power-up
  Serial.println(F("\n=== DHT11 test (Uno, signal on pin 4) ==="));
  Serial.println(F("10 readings, one every 2 s. Warm the sensor to see the numbers rise."));
  lastRead = millis() - EVERY_MS;
}

void loop() {
  if (count >= TOTAL) return;
  if (millis() - lastRead < EVERY_MS) return;
  lastRead = millis();
  count++;

  int rc = readDht11();
  Serial.print(F("#")); Serial.print(count); Serial.print(F("  "));
  if (rc == R_OK) {
    good++;
    int hum = data[0], temp = data[2];
    Serial.print(F("temperature ")); Serial.print(temp); Serial.print(F(" C   humidity ")); Serial.print(hum); Serial.println(F(" %"));
    if (temp < 0 || temp > 50 || hum < 20 || hum > 90) Serial.println(F("   (outside the DHT11 range: 0-50 C, 20-90 %, treat with care)"));
    digitalWrite(LED_BUILTIN, !digitalRead(LED_BUILTIN));
  } else if (rc == R_NO_RESPONSE) {
    noResp++;
    Serial.println(F("NO RESPONSE: check S -> pin 4, + -> 5V, - -> GND, and the 10k resistor on a bare 4-pin sensor"));
  } else if (rc == R_TIMEOUT) {
    timeouts++;
    Serial.println(F("timed out in the middle of a reading (loose wire or long wire?)"));
  } else {
    badSum++;
    Serial.println(F("checksum error (noise: try shorter wires or retry)"));
  }

  if (count == TOTAL) {
    Serial.println(F("--- summary ---"));
    Serial.print(F("good ")); Serial.print(good); Serial.print(F("/")); Serial.print(TOTAL);
    Serial.print(F("   no response ")); Serial.print(noResp);
    Serial.print(F("   timeouts ")); Serial.print(timeouts);
    Serial.print(F("   checksum errors ")); Serial.println(badSum);
    if (good >= 8) Serial.println(F("PASS: the DHT11 works."));
    else if (noResp == TOTAL) Serial.println(F("FAIL: the sensor never answered. It is wiring or power."));
    else Serial.println(F("FAIL: too many bad readings. Check the wires and try again."));
  }
}
