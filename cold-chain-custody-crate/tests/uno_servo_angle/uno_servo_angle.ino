// ============================================================================
// SERVO ANGLE TEST - Arduino Uno
// Type an angle (0-180) in the Serial Monitor: the servo goes there, stays for 3 seconds,
// then returns to the default angle (90 = vent CLOSED in the crate sketch; lower numbers swing it away from the box).
//
// Wiring: servo red -> 5V, brown/black -> GND, orange/yellow (signal) -> pin 9.
// Serial Monitor: 9600 baud, line ending "Newline".
//
// To change the default (rest) angle, change DEFAULT_ANGLE below.
// To change the hold time, change HOLD_MS.
// ============================================================================
#include <Servo.h>

const int SERVO_PIN = 9;
const int DEFAULT_ANGLE = 90;              // rest position = flap SHUT (mounted at 90); typing 0 swings it away
const unsigned long HOLD_MS = 3000;        // how long it stays at the typed angle
const unsigned long MOVE_MS = 600;         // time for the servo to arrive

Servo servo;
char buf[16];
int len = 0;

void moveTo(int angle) {
  servo.attach(SERVO_PIN);
  servo.write(angle);
  delay(MOVE_MS);
}

void run(int angle) {
  Serial.print(F("-> ")); Serial.print(angle); Serial.println(F(" deg"));
  moveTo(angle);
  for (int s = HOLD_MS / 1000; s > 0; s--) {          // hold with a countdown
    Serial.print(F("   back to ")); Serial.print(DEFAULT_ANGLE); Serial.print(F(" in ")); Serial.print(s); Serial.println(F(" s"));
    delay(1000);
  }
  servo.write(DEFAULT_ANGLE);
  delay(MOVE_MS);
  servo.detach();                                     // release so it does not buzz
  Serial.print(F("<- back at ")); Serial.print(DEFAULT_ANGLE); Serial.println(F(" deg. Type another angle."));
}

void handle(char* s) {
  while (*s == ' ') s++;
  if (!*s) return;
  for (char* p = s; *p; p++) if (*p < '0' || *p > '9') { Serial.println(F("type a whole number from 0 to 180")); return; }
  int a = atoi(s);
  if (a > 180) { Serial.println(F("angle must be 0 to 180")); return; }
  run(a);
}

void setup() {
  Serial.begin(9600);
  delay(300);
  Serial.println(F("\n=== Servo angle test (pin 9) ==="));
  Serial.print(F("Type an angle 0-180 + Enter. It holds ")); Serial.print(HOLD_MS / 1000);
  Serial.print(F(" s, then returns to ")); Serial.print(DEFAULT_ANGLE); Serial.println(F(" deg."));
  servo.attach(SERVO_PIN); servo.write(DEFAULT_ANGLE); delay(MOVE_MS); servo.detach();   // start at the default
}

void loop() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n') { buf[len] = 0; if (len) handle(buf); len = 0; }
    else if (c != '\r') { if (len < (int)sizeof(buf) - 1) buf[len++] = c; else len = 0; }
  }
}
