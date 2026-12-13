// ============================================================================
// SERVO TEST - Arduino Uno
//
// Wiring (servo wire colours: red / brown or black / orange or yellow):
//   servo red            -> Uno 5V
//   servo brown/black    -> Uno GND
//   servo orange/yellow  -> Uno pin 9   (signal)
// No resistor needed. Powered from the laptop USB it can be weak or make the Uno reset
// when it moves: if that happens, put a 470 uF capacitor across 5V and GND (long leg to 5V).
//
// Serial Monitor: 9600 baud, line ending "Newline". Type one of:
//   o        open the vent flap      (angle 90)
//   c        close the vent flap     (angle 0)
//   s        slow sweep 0 -> 90 -> 0
//   t        quick test: close, open, close, open, close
//   0..180   go to that exact angle  (for finding the right open/closed angles)
// After every move the servo is released (detach) so it does not buzz or twitch.
// The crate sketch (uno_final.ino) uses ANGLE_CLOSED = 0 and ANGLE_OPEN = 90:
// if the flap does not shut or open fully, find the right numbers here and change them there.
// A test sequence runs once at power-up.
// ============================================================================
#include <Servo.h>

const int SERVO_PIN = 9;
const int ANGLE_CLOSED = 0, ANGLE_OPEN = 90;

Servo servo;
int currentAngle = -1;
char buf[16];
int len = 0;

void goTo(int angle) {
  angle = constrain(angle, 0, 180);
  servo.attach(SERVO_PIN);
  servo.write(angle);
  delay(600);                       // time to arrive
  servo.detach();
  currentAngle = angle;
  Serial.print(F("servo -> ")); Serial.print(angle); Serial.println(F(" deg"));
}

void sweep() {
  Serial.println(F("sweep 0 -> 90 -> 0 (slow)"));
  servo.attach(SERVO_PIN);
  for (int a = ANGLE_CLOSED; a <= ANGLE_OPEN; a += 2) { servo.write(a); delay(30); }
  delay(300);
  for (int a = ANGLE_OPEN; a >= ANGLE_CLOSED; a -= 2) { servo.write(a); delay(30); }
  delay(300);
  servo.detach();
  currentAngle = ANGLE_CLOSED;
  Serial.println(F("sweep done"));
}

void quickTest() {
  Serial.println(F("quick test: close, open, close, open, close"));
  goTo(ANGLE_CLOSED); delay(400);
  goTo(ANGLE_OPEN);   delay(400);
  goTo(ANGLE_CLOSED); delay(400);
  goTo(ANGLE_OPEN);   delay(400);
  goTo(ANGLE_CLOSED);
  Serial.println(F("quick test done. Did the flap move both ways each time? Then the servo works."));
}

void handle(char* s) {
  while (*s == ' ') s++;
  if (!*s) return;
  if (!strcmp(s, "o")) goTo(ANGLE_OPEN);
  else if (!strcmp(s, "c")) goTo(ANGLE_CLOSED);
  else if (!strcmp(s, "s")) sweep();
  else if (!strcmp(s, "t")) quickTest();
  else if (s[0] >= '0' && s[0] <= '9') {
    int a = atoi(s);
    if (a > 180) Serial.println(F("angle must be 0 to 180"));
    else goTo(a);
  } else Serial.println(F("type o, c, s, t or an angle 0-180"));
}

void setup() {
  Serial.begin(9600);
  delay(300);
  Serial.println(F("\n=== Servo test (Uno, signal on pin 9) ==="));
  Serial.println(F("o = open (90)   c = close (0)   s = sweep   t = quick test   0-180 = angle"));
  quickTest();
}

void loop() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n') { buf[len] = 0; if (len) handle(buf); len = 0; }
    else if (c != '\r') { if (len < (int)sizeof(buf) - 1) buf[len++] = c; else len = 0; }
  }
}
