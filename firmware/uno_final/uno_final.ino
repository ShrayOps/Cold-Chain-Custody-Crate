// ============================================================================
// COLD-CHAIN CRATE - ARDUINO UNO FINAL FIRMWARE (vent flap, fan and alarm controller)
// Follows manual B2 (message), B3 (thresholds), B4 (pins) and the Stage 4 decision table.
//
// Pins: servo signal 9, fan = L293D pin 2 on pin 7, buzzer 8, link to ESP32 via the level converter:
//       Uno pin 10 = RX, pin 11 = TX (SoftwareSerial 9600).
// Message from the ESP32 every 5 s:   T,cargoT,outsideT,alarm*HH      (HH = XOR of every character before the star, 2 hex digits)
// Reply to the ESP32 after each good message:  S,vent,fan*HH           (vent 1 = open, fan 1 = running)
// Dashboard buttons:  M,fan,buzzer*HH   (1 = on) comes right after each T message and whenever a button is pressed.
//                  fan 1    -> the fan runs non-stop (the flap is not moved by the button)
//                  buzzer 1 -> short beep every second
//                  0 = back to automatic. A button only counts for 15 s after the last M message, so it switches itself
//                  off if the link dies. With no valid T message for 30 s everything goes off (fail-safe), buttons included.
//
// Decision table:  cargo < 6 C                             -> vent closed, fan off
//                  cargo > 6 C and outside >= 1 C colder   -> vent open, fan in bursts
//                  outside warmer than cargo               -> vent closed, fan off
//                  no valid message for 30 s               -> vent closed, fan off, one short beep
// The flap moves at most once every 30 s (except to close for safety). The flap always moves first and
// the fan starts after it. Servo: attach, move, wait 0.5 s, detach (stops twitching).
//
// Test without the ESP32: open the Serial Monitor (9600, Newline) and type   T,9.5,3.0,0   or   T,4.0,3.0,1
// Buttons: type   M,1,0   (fan on)   M,0,1   (buzzer on)   M,0,0   (both off). Repeat it within 15 s or it expires.
// Type STATUS to see the state. (Typed lines need no checksum; lines from the ESP32 must have a correct one.)
// DEMO_MODE must match the ESP32 sketch.
// ============================================================================
#include <Servo.h>
#include <SoftwareSerial.h>

const bool DEMO_MODE = true;

const int SERVO_PIN = 9, FAN_PIN = 7, BUZ_PIN = 8;
const int ANGLE_CLOSED = 180, ANGLE_OPEN = 0;         // your servo: 180 closes the vent, 0 opens it
const float OPEN_ABOVE = 6.0;                         // cargo temperature that wants cold air
const float OUTSIDE_MARGIN = 1.0;                     // outside must be at least this much colder
const unsigned long MIN_MOVE_GAP = 30000UL;           // minimum time between flap moves
const unsigned long FAIL_MS = 30000UL;                // no valid message for this long = fail-safe
const unsigned long BURST_MS = DEMO_MODE ? 20000UL : 120000UL;   // fan burst before re-checking
const unsigned long REST_MS = 6000UL;                 // fan off between bursts, so fresh temperatures arrive
const unsigned long BEEP_EVERY = 3000UL;              // alarm beep spacing
const unsigned long MANUAL_MS = 15000UL;              // a dashboard button counts this long after the last M message
const unsigned long MANUAL_BEEP_EVERY = 1000UL;       // buzzer button: beep spacing

SoftwareSerial link(10, 11);                          // RX, TX
Servo servo;

float cargo = -99, outside = -99;
bool alarmOn = false;
bool ventOpen = false, fanOn = false, moved = false;
unsigned long lastValid = 0, lastMove = 0, ventMovedAt = 0, fanUntil = 0, fanRestUntil = 0, lastBeep = 0;
bool wasBad = false;
bool manualFan = false, manualBuz = false;            // dashboard buttons
unsigned long lastManual = 0;
char linkBuf[48], usbBuf[48];
int linkLen = 0, usbLen = 0;

const unsigned int BUZ_HZ = 3000;                     // loudest pitch for most small piezo buzzers (try 2700 to 4000)
const int BUZ_MIN_MS = 500;                           // every beep lasts at least this long: longer = louder
void beep(int ms) { tone(BUZ_PIN, BUZ_HZ, ms < BUZ_MIN_MS ? BUZ_MIN_MS : ms); }

void sendStatus() {
  char body[16];
  snprintf(body, sizeof(body), "S,%d,%d", ventOpen ? 1 : 0, fanOn ? 1 : 0);
  uint8_t x = 0; for (char* p = body; *p; p++) x ^= (uint8_t)*p;
  link.print(body); link.print('*');
  if (x < 16) link.print('0');
  link.println(x, HEX);
}

void setFan(bool on) {
  if (on == fanOn) return;
  fanOn = on;
  digitalWrite(FAN_PIN, on ? HIGH : LOW);
  Serial.println(on ? F("fan ON") : F("fan off"));
  sendStatus();
}

void moveVent(bool open) {
  setFan(false);                                      // flap first, fan after
  servo.attach(SERVO_PIN);
  servo.write(open ? ANGLE_OPEN : ANGLE_CLOSED);
  delay(500);
  servo.detach();
  ventOpen = open; moved = true;
  lastMove = millis(); ventMovedAt = lastMove;
  Serial.println(open ? F("vent OPEN") : F("vent closed"));
  sendStatus();
}

bool tempsOk() { return cargo > -90 && cargo < 100 && outside > -90 && outside < 100; }

void decide() {
  unsigned long now = millis();
  bool linkBad = (now - lastValid) > FAIL_MS;
  bool valid = !linkBad && tempsOk();

  if (linkBad && !wasBad) { beep(150); Serial.println(F("FAIL-SAFE: no valid message for 30 s")); }
  wasBad = linkBad;

  bool manual = !linkBad && (now - lastManual) < MANUAL_MS;     // dashboard buttons only count while the ESP32 keeps repeating them
  bool fanForced = manual && manualFan, buzForced = manual && manualBuz;
  static bool wasManual = false;
  if (manual != wasManual) {
    wasManual = manual;
    if (!manual && (manualFan || manualBuz)) { manualFan = manualBuz = false; Serial.println(F("buttons expired (no message from the ESP32): back to automatic")); }
  }

  static bool wasForced = false;
  bool wantOpen = (valid && cargo > OPEN_ABOVE && (cargo - outside) >= OUTSIDE_MARGIN) || fanForced;   // fan button also opens the vent

  if (wantOpen != ventOpen) {
    bool allowed = !valid || !moved || (now - lastMove) >= MIN_MOVE_GAP || fanForced != wasForced;   // the fan button on/off moves the vent at once
    if (allowed) { moveVent(wantOpen); now = millis(); }                   // moving takes 0.5 s: read the clock again
  }

  wasForced = fanForced;
  if (fanForced) {
    setFan(true);                                     // fan button: runs non-stop until switched off
  } else if (valid && ventOpen && wantOpen) {         // automatic: fan in bursts, only after the flap has had time to open
    if (fanOn) {
      if ((long)(now - fanUntil) >= 0) { setFan(false); fanRestUntil = now + REST_MS; }
    } else if ((long)(now - fanRestUntil) >= 0 && (now - ventMovedAt) >= 1500) {
      setFan(true); fanUntil = now + BURST_MS;
    }
  } else {
    setFan(false);
  }

  if (buzForced) {
    if ((now - lastBeep) >= MANUAL_BEEP_EVERY) { lastBeep = now; beep(150); }
  } else if (!linkBad && alarmOn && (now - lastBeep) >= BEEP_EVERY) { lastBeep = now; beep(100); }
}

// "T,cargo,outside,alarm" (checksum already removed). Returns true if it was understood.
bool parseTemps(char* s) {
  if (s[0] != 'T' || s[1] != ',') return false;
  char* a = s + 2;
  char* b = strchr(a, ','); if (!b) return false; *b++ = 0;
  char* c = strchr(b, ','); if (!c) return false; *c++ = 0;
  cargo = atof(a); outside = atof(b); alarmOn = atoi(c) != 0;
  lastValid = millis();
  Serial.print(F("got: cargo ")); Serial.print(cargo, 1); Serial.print(F(" outside ")); Serial.print(outside, 1);
  Serial.print(F(" alarm ")); Serial.println(alarmOn ? 1 : 0);
  return true;
}

// "M,fan,buzzer" (checksum already removed): the two dashboard buttons, 1 = on. Returns true if it was understood.
bool parseManual(char* s) {
  if (s[0] != 'M' || s[1] != ',') return false;
  char* b = strchr(s + 2, ','); if (!b) return false; *b++ = 0;
  if (millis() - lastValid > FAIL_MS) return true;    // fail-safe: buttons are ignored until the temperature messages are back
  bool f = atoi(s + 2) != 0, z = atoi(b) != 0;
  lastManual = millis();
  if (f != manualFan || z != manualBuz) {
    manualFan = f; manualBuz = z;
    Serial.print(F("buttons: fan ")); Serial.print(f ? F("ON") : F("auto")); Serial.print(F("  buzzer ")); Serial.println(z ? F("ON") : F("auto"));
  }
  return true;
}

void handleLine(char* s, bool fromUsb) {
  while (*s == ' ') s++;
  if (!*s) return;
  char* star = strrchr(s, '*');
  if (star) {                                         // verify the checksum
    uint8_t x = 0; for (char* p = s; p < star; p++) x ^= (uint8_t)*p;
    if (strlen(star + 1) != 2 || x != (uint8_t)strtol(star + 1, NULL, 16)) { Serial.println(F("bad checksum, ignored")); return; }
    *star = 0;
  } else if (!fromUsb) {
    Serial.println(F("no checksum, ignored")); return;
  }
  if (fromUsb && (strcmp(s, "STATUS") == 0 || strcmp(s, "status") == 0)) {
    Serial.print(F("cargo ")); Serial.print(cargo, 1); Serial.print(F("  outside ")); Serial.print(outside, 1);
    Serial.print(F("  alarm ")); Serial.print(alarmOn); Serial.print(F("  vent ")); Serial.print(ventOpen ? F("OPEN") : F("closed"));
    Serial.print(F("  fan ")); Serial.print(fanOn ? F("ON") : F("off"));
    Serial.print(F("  buttons: fan ")); Serial.print(manualFan ? F("ON") : F("auto")); Serial.print(F(" buzzer ")); Serial.print(manualBuz ? F("ON") : F("auto"));
    Serial.print(F("  last message ")); Serial.print((millis() - lastValid) / 1000); Serial.println(F(" s ago"));
    return;
  }
  if (parseManual(s)) { decide(); return; }
  if (parseTemps(s)) { decide(); sendStatus(); }
}

void readLines() {
  while (link.available()) {
    char c = link.read();
    if (c == '\n') { linkBuf[linkLen] = 0; if (linkLen) handleLine(linkBuf, false); linkLen = 0; }
    else if (c != '\r') { if (linkLen < (int)sizeof(linkBuf) - 1) linkBuf[linkLen++] = c; else linkLen = 0; }
  }
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n') { usbBuf[usbLen] = 0; if (usbLen) handleLine(usbBuf, true); usbLen = 0; }
    else if (c != '\r') { if (usbLen < (int)sizeof(usbBuf) - 1) usbBuf[usbLen++] = c; else usbLen = 0; }
  }
}

void setup() {
  pinMode(FAN_PIN, OUTPUT);
  digitalWrite(FAN_PIN, LOW);
  pinMode(BUZ_PIN, OUTPUT);
  Serial.begin(9600);
  link.begin(9600);
  lastValid = millis();
  servo.attach(SERVO_PIN); servo.write(ANGLE_CLOSED); delay(500); servo.detach();   // start with the vent closed
  Serial.println(F("Uno vent controller ready. Type  T,9.5,3.0,0  to test, or STATUS."));
  beep(80);
}

void loop() {
  readLines();
  decide();
}
