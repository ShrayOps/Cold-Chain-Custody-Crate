// ============================================================================
// REED SWITCH TEST - Arduino Uno
//
// Wiring (no resistor needed, the Uno's internal pull-up is used):
//   reed switch wire 1  ->  Uno pin 2
//   reed switch wire 2  ->  Uno GND
//   (either wire can go to either place)
//
// Serial Monitor: 9600 baud.
// Behaviour (same as the real crate):
//   magnet touching the switch  = pin reads LOW  = "CLOSED"  (lid shut)
//   magnet moved away           = pin reads HIGH = "OPEN"    (lid open)
// The Uno's own LED (pin 13) is ON while the lid is OPEN.
// Move the magnet to and from the switch a few times. When the test has seen
// both states it prints PASS.
//
// Pin 2 is free in the crate: the Uno already uses 7 (fan), 8 (buzzer),
// 9 (servo) and 10/11 (link to the ESP32).
// ============================================================================

const int  REED_PIN    = 2;
const unsigned long DEBOUNCE_MS = 50;      // a state must hold this long to count
const unsigned long REPORT_MS   = 3000;    // "still ..." line every 3 s

bool rawOpen;                              // latest raw reading (true = HIGH = open)
bool stableOpen;                           // debounced state
unsigned long lastRawChange = 0;
unsigned long stableSince   = 0;
unsigned long lastReport    = 0;
unsigned int  changes       = 0;
bool seenOpen = false, seenClosed = false, passed = false;

void printState(bool open) {
  Serial.print(open ? F("LID OPEN    (magnet away)") : F("LID CLOSED  (magnet near)"));
}

void setup() {
  Serial.begin(9600);
  pinMode(REED_PIN, INPUT_PULLUP);
  pinMode(LED_BUILTIN, OUTPUT);
  delay(300);

  rawOpen = stableOpen = (digitalRead(REED_PIN) == HIGH);
  stableSince = lastRawChange = lastReport = millis();
  (stableOpen ? seenOpen : seenClosed) = true;
  digitalWrite(LED_BUILTIN, stableOpen ? HIGH : LOW);

  Serial.println(F("\n=== Reed switch test (Uno, pin 2) ==="));
  Serial.println(F("Move the magnet to the switch and away again, several times."));
  Serial.print(F("Start state: ")); printState(stableOpen); Serial.println();
}

void loop() {
  unsigned long now = millis();
  bool raw = (digitalRead(REED_PIN) == HIGH);

  if (raw != rawOpen) { rawOpen = raw; lastRawChange = now; }          // contact is still moving

  if (rawOpen != stableOpen && now - lastRawChange >= DEBOUNCE_MS) {   // held long enough: real change
    unsigned long heldMs = now - stableSince;
    stableOpen  = rawOpen;
    stableSince = now;
    changes++;
    (stableOpen ? seenOpen : seenClosed) = true;
    digitalWrite(LED_BUILTIN, stableOpen ? HIGH : LOW);

    Serial.print(F("#")); Serial.print(changes); Serial.print(F("  "));
    printState(stableOpen);
    Serial.print(F("   (previous state lasted ")); Serial.print(heldMs); Serial.println(F(" ms)"));
    lastReport = now;

    if (seenOpen && seenClosed && changes >= 2 && !passed) {
      passed = true;
      Serial.println(F("PASS: the switch was seen both OPEN and CLOSED."));
    }
  }

  if (now - lastReport >= REPORT_MS) {
    lastReport = now;
    Serial.print(F("  still ")); printState(stableOpen);
    Serial.print(F(" for ")); Serial.print((now - stableSince) / 1000UL); Serial.println(F(" s"));
    if (!passed && now > 15000UL) {
      Serial.println(F("  No change seen yet. Check: both wires seated (pin 2 and GND), magnet within ~1 cm,"));
      Serial.println(F("  magnet pointing along the switch. Always CLOSED = wire short to GND; always OPEN = no contact."));
    }
  }
}
