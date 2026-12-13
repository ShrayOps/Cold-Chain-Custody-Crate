// ============================================================================
// ESP32 DevKit V1 - ALL-IN-ONE TEST for the Cold-Chain Crate (manual pin map)
// Serial Monitor: 115200 baud, line ending = "Newline".
//
//   DS18B20 x1 (cargo)      GPIO4   (+ one 4.7k to 3.3V)
//   DHT22 (inside+humidity) GPIO27
//   DHT11 (outside temp)    GPIO26
//   Reed switch (door)      GPIO33  (other wire to GND)
//   MPU6050 + DS3231 (I2C)  SDA 25, SCL 14  (MPU AD0 to 3.3V = 0x69, clock = 0x68)
//   GPS                     GPS TX -> GPIO16, GPS RX <- GPIO17
//   microSD (VSPI)          CS 5, SCK 18, MISO 19, MOSI 23
//   Uno link                GPIO32 (TX) -> LV3 (converter channel 3),  GPIO13 (RX) <- LV2
//
// Libraries to install: OneWire, DallasTemperature, DHT sensor library (Adafruit) + Adafruit Unified Sensor.
// Everything else is built in.
//
// Menu (type the character and press Enter):
//   a  quick check of EVERYTHING, one PASS/FAIL line each
//   1  DS18B20 (cargo)   2  DHT22 + DHT11 + door   3  MPU6050 + shock   4  DS3231 clock (s = set to PC time, stored as UTC)
//   5  GPS            6  SD card         7  Uno link (type PING, FAN 1, FAN 0, SERVO 90, SWEEP, BEEP, STATUS)
//   x  back to menu   (in mode 7 type  x  as a line on its own)
// ============================================================================
#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <DHT.h>

const int PIN_ONEWIRE = 4, PIN_DHT = 27, PIN_DHT_OUT = 26, PIN_REED = 33;
const int PIN_SDA = 25, PIN_SCL = 14;
const int PIN_GPS_RX = 16, PIN_GPS_TX = 17;
const int PIN_SD_CS = 5;
const int PIN_LINK_RX = 13, PIN_LINK_TX = 32;
const uint8_t MPU_ADDR = 0x69;      // use 0x68 only if the MPU's AD0 pin is on GND
const uint8_t RTC_ADDR = 0x68;
const int LOCAL_UTC_OFFSET_H = 4;   // Dubai: the clock chip stores UTC, like the final firmware
const long GPS_BAUD = 9600;         // try 38400 if you only see junk
const float SHOCK_G = 0.8;          // change in total g that counts as a shock

OneWire oneWire(PIN_ONEWIRE);
DallasTemperature ds(&oneWire);
DHT dht(PIN_DHT, DHT22);
DHT dhtOut(PIN_DHT_OUT, DHT11);

int mode = 0;                       // 0 = menu
String linkLine;
bool sdReady = false;

// ---------- small helpers ----------
bool i2cPresent(uint8_t a) { Wire.beginTransmission(a); return Wire.endTransmission() == 0; }
void report(const char *name, bool ok, const String &detail) {
  Serial.print(ok ? "[PASS] " : "[FAIL] "); Serial.print(name); Serial.print("  "); Serial.println(detail);
}
void menu() {
  mode = 0;
  Serial.println();
  Serial.println("=== ESP32 test menu ===  a=check all  1=DS18B20  2=DHT22+DHT11+door  3=MPU6050  4=clock  5=GPS  6=SD  7=Uno link");
}

// ---------- DS18B20 ----------
int dsCount() { return ds.getDeviceCount(); }
void dsPrint(bool verbose) {
  ds.requestTemperatures();
  int n = ds.getDeviceCount();
  for (int i = 0; i < n; i++) {
    DeviceAddress a; if (!ds.getAddress(a, i)) continue;
    float t = ds.getTempC(a);
    Serial.print("  probe "); Serial.print(i); Serial.print(" ["); for (int k = 0; k < 8; k++) { if (a[k] < 16) Serial.print('0'); Serial.print(a[k], HEX); }
    Serial.print("] "); if (t == DEVICE_DISCONNECTED_C) Serial.println("NOT READING"); else { Serial.print(t, 2); Serial.println(t == 85.0 ? " C (85 = power-up value, check 3.3V)" : " C"); }
  }
}

// ---------- MPU6050 ----------
bool mpuInit() {
  if (!i2cPresent(MPU_ADDR)) return false;
  Wire.beginTransmission(MPU_ADDR); Wire.write(0x6B); Wire.write(0x00); Wire.endTransmission();   // wake
  Wire.beginTransmission(MPU_ADDR); Wire.write(0x1C); Wire.write(0x10); Wire.endTransmission();   // +-8 g
  return true;
}
bool mpuRead(float &x, float &y, float &z, float &tc) {
  Wire.beginTransmission(MPU_ADDR); Wire.write(0x3B); if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(MPU_ADDR, (uint8_t)14) != 14) return false;
  int16_t ax = (Wire.read() << 8) | Wire.read(), ay = (Wire.read() << 8) | Wire.read(), az = (Wire.read() << 8) | Wire.read();
  int16_t t = (Wire.read() << 8) | Wire.read();
  for (int i = 0; i < 6; i++) Wire.read();
  x = ax / 4096.0; y = ay / 4096.0; z = az / 4096.0; tc = t / 340.0 + 36.53;
  return true;
}

// ---------- DS3231 ----------
uint8_t bcd2dec(uint8_t v) { return (v >> 4) * 10 + (v & 0x0F); }
uint8_t dec2bcd(uint8_t v) { return ((v / 10) << 4) | (v % 10); }
bool rtcRead(char *buf, size_t n, float &temp, bool &lostPower) {
  if (!i2cPresent(RTC_ADDR)) return false;
  Wire.beginTransmission(RTC_ADDR); Wire.write(0x00); Wire.endTransmission(false);
  Wire.requestFrom(RTC_ADDR, (uint8_t)7);
  uint8_t ss = bcd2dec(Wire.read() & 0x7F), mi = bcd2dec(Wire.read()), hh = bcd2dec(Wire.read() & 0x3F);
  Wire.read();
  uint8_t dd = bcd2dec(Wire.read()), mo = bcd2dec(Wire.read() & 0x1F), yy = bcd2dec(Wire.read());
  Wire.beginTransmission(RTC_ADDR); Wire.write(0x0F); Wire.endTransmission(false);
  Wire.requestFrom(RTC_ADDR, (uint8_t)1); lostPower = Wire.read() & 0x80;
  Wire.beginTransmission(RTC_ADDR); Wire.write(0x11); Wire.endTransmission(false);
  Wire.requestFrom(RTC_ADDR, (uint8_t)2);
  int8_t tm = Wire.read(); uint8_t tl = Wire.read(); temp = tm + (tl >> 6) * 0.25;
  snprintf(buf, n, "20%02u-%02u-%02u %02u:%02u:%02u UTC", yy, mo, dd, hh, mi, ss);
  return true;
}
long daysFromCivil(int y, int m, int d) {
  y -= m <= 2; long era = (y >= 0 ? y : y - 399) / 400; unsigned yoe = y - era * 400;
  unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1; unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + (long)doe - 719468;
}
void civilFromUnix(long t, int &y, int &m, int &d, int &hh, int &mi, int &ss) {
  long days = t / 86400, rem = t % 86400; hh = rem / 3600; mi = (rem % 3600) / 60; ss = rem % 60;
  long z = days + 719468; long era = (z >= 0 ? z : z - 146096) / 146097; unsigned doe = (unsigned)(z - era * 146097);
  unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365; long yy = (long)yoe + era * 400;
  unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100); unsigned mp = (5 * doy + 2) / 153;
  d = doy - (153 * mp + 2) / 5 + 1; m = mp < 10 ? mp + 3 : mp - 9; y = (int)(yy + (m <= 2));
}
void rtcSetCompileTime() {                       // PC time when this sketch was compiled, converted to UTC
  const char *months = "JanFebMarAprMayJunJulAugSepOctNovDec";
  char mon[4] = {__DATE__[0], __DATE__[1], __DATE__[2], 0};
  const char *p = strstr(months, mon);
  int m = p ? (int)(p - months) / 3 + 1 : 1, d = atoi(__DATE__ + 4), y = atoi(__DATE__ + 7);
  int hh = atoi(__TIME__), mm = atoi(__TIME__ + 3), ss = atoi(__TIME__ + 6);
  long t = daysFromCivil(y, m, d) * 86400L + hh * 3600L + mm * 60L + ss - (long)LOCAL_UTC_OFFSET_H * 3600L;
  civilFromUnix(t, y, m, d, hh, mm, ss);
  Wire.beginTransmission(RTC_ADDR); Wire.write(0x00);
  Wire.write(dec2bcd(ss)); Wire.write(dec2bcd(mm)); Wire.write(dec2bcd(hh)); Wire.write(1);
  Wire.write(dec2bcd(d)); Wire.write(dec2bcd(m)); Wire.write(dec2bcd(y % 100)); Wire.endTransmission();
  Wire.beginTransmission(RTC_ADDR); Wire.write(0x0F); Wire.write(0x00); Wire.endTransmission();
  Serial.println("Clock set to the time this sketch was compiled, stored as UTC (upload right before for a fresh time).");
}

// ---------- GPS ----------
unsigned long gpsChars = 0, gpsSentences = 0;
bool gpsFix = false; String gpsLat, gpsLon, gpsLine;
String nmeaField(const String &s, int n) {
  int st = 0; for (int i = 0; i < n; i++) { st = s.indexOf(',', st); if (st < 0) return ""; st++; }
  int en = s.indexOf(',', st); return en < 0 ? s.substring(st) : s.substring(st, en);
}
String nmeaDeg(const String &v, const String &h) {
  if (v.length() < 4) return ""; int dot = v.indexOf('.'); int dl = dot - 2;
  float d = v.substring(0, dl).toFloat() + v.substring(dl).toFloat() / 60.0; if (h == "S" || h == "W") d = -d; return String(d, 6);
}
void gpsPump(bool echo) {
  while (Serial2.available()) {
    char c = Serial2.read(); gpsChars++; if (echo) Serial.write(c);
    if (c == '\n') {
      gpsLine.trim();
      if (gpsLine.startsWith("$")) { gpsSentences++;
        if (gpsLine.indexOf("RMC") == 3) { gpsFix = nmeaField(gpsLine, 2) == "A";
          if (gpsFix) { gpsLat = nmeaDeg(nmeaField(gpsLine, 3), nmeaField(gpsLine, 4)); gpsLon = nmeaDeg(nmeaField(gpsLine, 5), nmeaField(gpsLine, 6)); } } }
      gpsLine = "";
    } else if (gpsLine.length() < 120) gpsLine += c;
  }
}

// ---------- SD ----------
bool sdTest(bool verbose, String &detail) {
  if (!sdReady) { sdReady = SD.begin(PIN_SD_CS); }
  if (!sdReady) { detail = "SD.begin failed: card in? FAT32? 5V on VCC? CS=5 SCK=18 MISO=19 MOSI=23"; return false; }
  File f = SD.open("/coldchain_test.txt", FILE_WRITE);
  if (!f) { detail = "cannot create file (card write-protected / not FAT32?)"; return false; }
  f.println("Cold-Chain Crate SD test line 1"); f.close();
  f = SD.open("/coldchain_test.txt", FILE_APPEND); f.println("line 2 appended"); f.close();
  f = SD.open("/coldchain_test.txt"); String body; while (f.available()) body += (char)f.read(); f.close();
  bool ok = body.indexOf("line 2 appended") >= 0;
  detail = String("card ") + (uint32_t)(SD.cardSize() / (1024 * 1024)) + " MB, wrote and read back " + (ok ? "OK" : "WRONG DATA");
  if (verbose) { Serial.println("--- file contents ---"); Serial.print(body); Serial.println("--- files on card ---");
    File root = SD.open("/"); File e = root.openNextFile();
    while (e) { Serial.print("  "); Serial.print(e.name()); if (!e.isDirectory()) { Serial.print("  "); Serial.print(e.size()); Serial.print(" bytes"); } Serial.println(); e = root.openNextFile(); } }
  return ok;
}

// ---------- Uno link ----------
bool linkPing() {
  while (Serial1.available()) Serial1.read();
  Serial1.println("PING");
  unsigned long t = millis(); String r;
  while (millis() - t < 1500) { while (Serial1.available()) { char c = Serial1.read(); if (c != '\r') r += c; } if (r.indexOf("PONG") >= 0) return true; }
  return false;
}

// ---------- quick check of everything ----------
void checkAll() {
  Serial.println("\n===== QUICK CHECK =====");
  ds.begin(); int n = dsCount(); ds.requestTemperatures();
  { String d = String(n) + " probe(s) found"; for (int i = 0; i < n; i++) { float t = ds.getTempByIndex(i); d += String("  #") + i + "=" + String(t, 1) + "C"; }
    report("DS18B20 x1   (GPIO4)", n == 1, d + (n == 1 ? "" : "  (expected exactly 1 probe: the cargo one)")); }
  { delay(2200); float h = dht.readHumidity(), t = dht.readTemperature(); bool ok = !isnan(h) && !isnan(t);
    report("DHT22        (GPIO27)", ok, ok ? String(t, 1) + " C  " + String(h, 1) + " %RH" : "no reading"); }
  { float t = dhtOut.readTemperature(); bool ok = !isnan(t);
    report("DHT11 outside(GPIO26)", ok, ok ? String(t, 0) + " C  (whole degrees, +-2 C)" : "no reading: check GPIO26, 3.3V (or 5V), GND, 10k pull-up on a bare sensor"); }
  { bool open = digitalRead(PIN_REED); report("Reed switch  (GPIO33)", true, String("door reads ") + (open ? "OPEN (magnet away)" : "SHUT (magnet near)") + "  - move the magnet and run again to see it change"); }
  { bool ok = mpuInit(); float x = 0, y = 0, z = 0, tc = 0; String d = "not found at 0x69 (check SDA25 SCL14 3.3V GND AD0->3.3V)";
    if (ok && mpuRead(x, y, z, tc)) { float mag = sqrt(x * x + y * y + z * z); ok = mag > 0.8 && mag < 1.2; d = String("total ") + String(mag, 2) + " g (about 1.00 when still)  chip " + String(tc, 1) + " C"; } else ok = false;
    report("MPU6050      (21/22)", ok, d); }
  { char b[32]; float t; bool lost; bool ok = rtcRead(b, sizeof(b), t, lost);
    report("DS3231 clock (21/22)", ok, ok ? String(b) + (lost ? "  (clock lost power: use mode 4 then s)" : "") : "not found at 0x68"); }
  { gpsChars = 0; gpsSentences = 0; unsigned long t = millis(); while (millis() - t < 3000) gpsPump(false);
    bool ok = gpsChars > 0; report("GPS          (16/17)", ok, ok ? String(gpsSentences) + " sentences, " + (gpsFix ? "FIX " + gpsLat + "," + gpsLon : "no satellite fix yet (needs window/outdoors)") : "nothing received: swap 16/17 wires, check 5V/GND"); }
  { String d; bool ok = sdTest(false, d); report("SD card      (5/18/19/23)", ok, d); }
  { bool ok = linkPing(); report("Uno link     (32/13)", ok, ok ? "Uno answered PONG" : "no answer: check 32/13, LV=3.3V HV=5V, common GND, Uno sketch running"); }
  Serial.println("=======================");
  menu();
}

// ---------- continuous modes ----------
unsigned long lastTick = 0;
bool reedLast = false;
void tick() {
  unsigned long now = millis();
  switch (mode) {
    case 1: if (now - lastTick > 2000) { lastTick = now; Serial.println("DS18B20 cargo probe (pinch it to see the value move):"); dsPrint(true); } break;
    case 2: {
      bool open = digitalRead(PIN_REED);
      if (open != reedLast) { delay(50); open = digitalRead(PIN_REED); if (open != reedLast) { reedLast = open; Serial.println(open ? "Door OPEN" : "Door SHUT"); } }
      if (now - lastTick > 2500) { lastTick = now; float h = dht.readHumidity(), t = dht.readTemperature();
        if (isnan(h) || isnan(t)) Serial.println("DHT22: no reading (check GPIO27, 3.3V, GND)"); else { Serial.print("DHT22: "); Serial.print(t, 1); Serial.print(" C  "); Serial.print(h, 1); Serial.println(" %RH"); }
        float to = dhtOut.readTemperature();
        if (isnan(to)) Serial.println("DHT11: no reading (check GPIO26, power, GND)"); else { Serial.print("DHT11 outside: "); Serial.print(to, 0); Serial.println(" C"); } }
      break; }
    case 3: {
      float x, y, z, tc;
      if (!mpuRead(x, y, z, tc)) { if (now - lastTick > 1000) { lastTick = now; Serial.println("MPU6050 not answering at 0x69"); } break; }
      float mag = sqrt(x * x + y * y + z * z);
      if (now - lastTick > 300) { lastTick = now; Serial.print("x="); Serial.print(x, 2); Serial.print(" y="); Serial.print(y, 2); Serial.print(" z="); Serial.print(z, 2); Serial.print("  total="); Serial.print(mag, 2); Serial.print(" g  chip "); Serial.print(tc, 1); Serial.println(" C"); }
      if (fabs(mag - 1.0) > SHOCK_G) { Serial.print("*** SHOCK *** "); Serial.print(mag, 2); Serial.println(" g"); delay(300); }
      break; }
    case 4: if (now - lastTick > 1000) { lastTick = now; char b[32]; float t; bool lost; if (rtcRead(b, sizeof(b), t, lost)) { Serial.print(b); Serial.print("  chip "); Serial.print(t, 1); Serial.println(" C"); } else Serial.println("DS3231 not found at 0x68"); } break;
    case 5: gpsPump(true);
      if (now - lastTick > 5000) { lastTick = now; Serial.println(); Serial.print(">>> chars="); Serial.print(gpsChars); Serial.print(" sentences="); Serial.print(gpsSentences);
        if (gpsChars == 0) Serial.println("  NOTHING: swap GPIO16/17 wires, check 5V/GND"); else if (gpsFix) { Serial.print("  FIX "); Serial.print(gpsLat); Serial.print(","); Serial.println(gpsLon); } else Serial.println("  talking, no fix yet (window/outdoors)"); }
      break;
    case 7: while (Serial1.available()) Serial.write(Serial1.read()); break;
  }
}

void startMode(int m) {
  mode = m; lastTick = 0;
  switch (m) {
    case 1: ds.begin(); Serial.print("DS18B20 mode. Probes found: "); Serial.print(dsCount()); Serial.println("  (expected 1)"); break;
    case 2: reedLast = digitalRead(PIN_REED); Serial.print("Door now: "); Serial.println(reedLast ? "OPEN" : "SHUT"); break;
    case 3: if (!mpuInit()) Serial.println("MPU6050 NOT FOUND at 0x69. Check SDA25 SCL14 3.3V GND AD0->3.3V (or set MPU_ADDR to 0x68 if AD0 is on GND)."); else Serial.println("MPU6050 mode. Tap or shake it."); break;
    case 4: { char b[32]; float t; bool lost; if (rtcRead(b, sizeof(b), t, lost) && lost) { Serial.println("Clock lost power / never set."); rtcSetCompileTime(); } else Serial.println("Clock mode. Type s to set it to the PC compile time."); break; }
    case 5: gpsChars = 0; gpsSentences = 0; Serial.println("GPS mode (raw NMEA below)..."); break;
    case 6: { String d; bool ok = sdTest(true, d); report("SD card", ok, d); menu(); break; }
    case 7: Serial.println("Uno link mode. Pinging..."); Serial.println(linkPing() ? "LINK OK (PONG)." : "NO ANSWER from the Uno."); Serial.println("Type commands; type x alone to leave."); linkLine = ""; break;
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_REED, INPUT_PULLUP);
  Wire.begin(PIN_SDA, PIN_SCL); Wire.setClock(100000);
  ds.begin(); dht.begin(); dhtOut.begin();
  Serial2.begin(GPS_BAUD, SERIAL_8N1, PIN_GPS_RX, PIN_GPS_TX);
  Serial1.begin(9600, SERIAL_8N1, PIN_LINK_RX, PIN_LINK_TX);
  delay(1000);
  menu();
}

void loop() {
  while (Serial.available()) {
    char c = Serial.read();
    if (mode == 7) {                                   // line based: forward to the Uno
      if (c == '\n') { linkLine.trim(); if (linkLine == "x" || linkLine == "X") { menu(); } else if (linkLine.length()) Serial1.println(linkLine); linkLine = ""; }
      else if (c != '\r') linkLine += c;
      continue;
    }
    if (c == '\n' || c == '\r' || c == ' ') continue;
    if (c == 'x' || c == 'X') { menu(); continue; }
    if (mode == 4 && (c == 's' || c == 'S')) { rtcSetCompileTime(); continue; }
    if (c == 'a' || c == 'A') { checkAll(); continue; }
    if (c >= '1' && c <= '7') startMode(c - '0');
  }
  tick();
}
