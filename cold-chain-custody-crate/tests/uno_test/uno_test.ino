// ARDUINO UNO - test for servo, fan (via L293D), buzzer and the ESP32 link.
// Pins (from the manual): servo signal 9, fan = L293D IN1 on pin 7, buzzer 8,
// link to ESP32 through the level converter: Uno pin 10 = RX, pin 11 = TX.
//
// On reset it runs a self-test by itself: beep, servo, then fan (never together).
// Then it takes commands, one per line, from the Serial Monitor (9600 baud,
// "Newline" selected) OR from the ESP32 over the level converter:
//   PING        -> PONG
//   FAN 1 / FAN 0
//   SERVO 0..180
//   SWEEP       -> servo goes 0 -> 90 -> 0 (the flap's range)
//   BEEP
//   STATUS
#include <Servo.h>
#include <SoftwareSerial.h>

const int SERVO_PIN = 9;
const int FAN_PIN   = 7;
const int BUZ_PIN   = 8;
SoftwareSerial link(10, 11);   // RX, TX
Servo servo;
bool fanOn = false;
int  angle = 0;

String usbBuf, linkBuf;

void setFan(bool on) { fanOn = on; digitalWrite(FAN_PIN, on ? HIGH : LOW); }
void setServo(int a) { angle = constrain(a, 0, 180); servo.write(angle); }
void beep(int ms = 200) { tone(BUZ_PIN, 2000, ms); delay(ms + 30); }

void sweep() {
  setFan(false);                       // never run the fan and servo together
  for (int a = 0; a <= 90; a += 3) { setServo(a); delay(15); }
  for (int a = 90; a >= 0; a -= 3) { setServo(a); delay(15); }
}

void handleLine(String s, Stream &out) {
  s.trim(); s.toUpperCase();
  if (s.length() == 0) return;
  if (s == "PING")        { out.println(F("PONG")); }
  else if (s == "BEEP")   { beep(); out.println(F("OK BEEP")); }
  else if (s == "SWEEP")  { sweep(); out.println(F("OK SWEEP")); }
  else if (s == "FAN 1")  { setServo(angle); setFan(true);  out.println(F("OK FAN ON")); }
  else if (s == "FAN 0")  { setFan(false);                   out.println(F("OK FAN OFF")); }
  else if (s.startsWith("SERVO ")) {
    setFan(false);
    setServo(s.substring(6).toInt());
    out.print(F("OK SERVO ")); out.println(angle);
  }
  else if (s == "STATUS") {
    out.print(F("STATUS fan=")); out.print(fanOn ? F("on") : F("off"));
    out.print(F(" servo=")); out.println(angle);
  }
  else { out.print(F("?? ")); out.println(s); }
}

void setup() {
  Serial.begin(9600);
  link.begin(9600);
  pinMode(FAN_PIN, OUTPUT);
  setFan(false);
  servo.attach(SERVO_PIN);
  setServo(0);
  Serial.println(F("Uno test starting: self-test..."));

  Serial.println(F("1) buzzer"));      beep(300);
  Serial.println(F("2) servo 0-90-0")); setServo(90); delay(800); setServo(0); delay(800);
  Serial.println(F("3) fan 2 s"));     setFan(true); delay(2000); setFan(false);
  Serial.println(F("Self-test done. Type PING, FAN 1, FAN 0, SERVO 90, SWEEP, BEEP, STATUS"));
  link.listen();
}

void loop() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n') { handleLine(usbBuf, Serial); usbBuf = ""; }
    else if (c != '\r') usbBuf += c;
  }
  while (link.available()) {
    char c = link.read();
    if (c == '\n') { Serial.print(F("[from ESP32] ")); Serial.println(linkBuf); handleLine(linkBuf, link); linkBuf = ""; }
    else if (c != '\r') linkBuf += c;
  }
}
