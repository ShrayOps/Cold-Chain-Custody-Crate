// ============================================================================
// DS3231 CLOCK - COMPLETE TEST   (ESP32 DevKit V1, Serial Monitor 115200 baud, line ending "Newline")
// Wiring: DS3231 VCC -> 3.3V, GND -> GND, SDA -> GPIO25, SCL -> GPIO14. Only built-in libraries are used.
//
//   a  run ALL checks and list what is missing or wrong (takes about 20 s)
//   b  battery test: the real proof that the backup battery works (explained below)
//   s  set the clock to the PC time this sketch was compiled at (stored as UTC, 24-hour mode)
//   n  set the clock from Wi-Fi time (fill in WIFI_SSID and WIFI_PASS below first)
//   l  live view, one line per second (type x to stop)
//   d  dump all 19 registers
//   c  repair: clear the "oscillator stopped" flag and write the default control byte
//
// Battery test: type b, then unplug BOTH USB cables (ESP32 and Uno) for 10 seconds or more, plug the ESP32 back in and
// open the Serial Monitor. The verdict prints by itself. If the clock kept running while everything was off, the battery works.
// (Check a writes a test date to the chip and then puts the real time back, correct to within 1 second.)
// ============================================================================
#include <Wire.h>
#include <WiFi.h>
#include <Preferences.h>
#include <stdarg.h>

const int PIN_SDA = 25, PIN_SCL = 14;
const uint8_t RTC_ADDR = 0x68;
const char* WIFI_SSID = "";                 // optional: your 2.4 GHz hotspot name (enables the Wi-Fi time comparison and the n command)
const char* WIFI_PASS = "";
const int LOCAL_UTC_OFFSET_H = 4;           // Dubai: only used to turn the compile time into UTC and to show local time

bool sdaLow = false, sclLow = false, sdaPull = false, sclPull = false;
int nFail = 0, nWarn = 0, nProb = 0;
char prob[8][260];
bool liveMode = false;
uint8_t liveLast = 255;
Preferences prefs;

// Type used by several functions. It must stay ABOVE the first function: the Arduino IDE adds function prototypes there.
struct Clk { uint8_t r[19]; bool ok, fields, h12, osf, eosc; int y, m, d, hh, mi, ss; uint32_t t; float temp; };

// ---------------- helpers ----------------
uint8_t bcd2dec(uint8_t v) { return (v >> 4) * 10 + (v & 0x0F); }
uint8_t dec2bcd(uint8_t v) { return ((v / 10) << 4) | (v % 10); }
bool bcdOk(uint8_t v, int maxv) { return (v & 0x0F) <= 9 && (v >> 4) <= 9 && bcd2dec(v) <= maxv; }
const int DIM[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
int daysIn(int y, int m) { return (m == 2 && (y % 4 == 0 && (y % 100 != 0 || y % 400 == 0))) ? 29 : DIM[m - 1]; }

uint32_t toUnix(int y, int m, int d, int hh, int mi, int ss) {
  y -= (m <= 2);
  long era = (y >= 0 ? y : y - 399) / 400;
  unsigned yoe = (unsigned)(y - era * 400);
  unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  long days = era * 146097L + (long)doe - 719468L;
  return (uint32_t)(days * 86400L + hh * 3600L + mi * 60L + ss);
}
void fromUnix(uint32_t t, int &y, int &m, int &d, int &hh, int &mi, int &ss) {
  uint32_t days = t / 86400UL, rem = t % 86400UL;
  hh = rem / 3600; mi = (rem % 3600) / 60; ss = rem % 60;
  long z = (long)days + 719468L;
  long era = (z >= 0 ? z : z - 146096) / 146097;
  unsigned doe = (unsigned)(z - era * 146097);
  unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  long yy = (long)yoe + era * 400;
  unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  unsigned mp = (5 * doy + 2) / 153;
  d = doy - (153 * mp + 2) / 5 + 1;
  m = mp < 10 ? mp + 3 : mp - 9;
  y = (int)(yy + (m <= 2));
}
uint32_t compileTimeUtc() {
  const char* months = "JanFebMarAprMayJunJulAugSepOctNovDec";
  char mon[4] = {__DATE__[0], __DATE__[1], __DATE__[2], 0};
  const char* p = strstr(months, mon);
  int m = p ? (int)(p - months) / 3 + 1 : 1;
  int d = atoi(__DATE__ + 4), y = atoi(__DATE__ + 7);
  int hh = atoi(__TIME__), mi = atoi(__TIME__ + 3), ss = atoi(__TIME__ + 6);
  return toUnix(y, m, d, hh, mi, ss) - (uint32_t)LOCAL_UTC_OFFSET_H * 3600UL;
}
void fmtWhen(char* out, size_t n, uint32_t t) {
  int y, m, d, hh, mi, ss, y2, m2, d2, h2, mi2, s2;
  fromUnix(t, y, m, d, hh, mi, ss);
  fromUnix(t + (uint32_t)LOCAL_UTC_OFFSET_H * 3600UL, y2, m2, d2, h2, mi2, s2);
  snprintf(out, n, "%04d-%02d-%02d %02d:%02d:%02d UTC (local %02d:%02d)", y, m, d, hh, mi, ss, h2, mi2);
}

void say(char tag, const char* name, const char* fmt, ...) __attribute__((format(printf, 3, 4)));
void say(char tag, const char* name, const char* fmt, ...) {
  char d[220]; va_list a; va_start(a, fmt); vsnprintf(d, sizeof(d), fmt, a); va_end(a);
  const char* t = tag == 'P' ? "[PASS] " : tag == 'F' ? "[FAIL] " : tag == 'W' ? "[WARN] " : tag == 'I' ? "[info] " : "[SKIP] ";
  Serial.printf("%s%-20s %s\n", t, name, d);
  if (tag == 'F') nFail++; else if (tag == 'W') nWarn++;
}
void problem(const char* text) {
  if (nProb >= 8) return;
  strncpy(prob[nProb], text, sizeof(prob[0]) - 1); prob[nProb][sizeof(prob[0]) - 1] = 0; nProb++;
}

// ---------------- chip access ----------------
bool readRegs(uint8_t* r, int n) {
  Wire.beginTransmission(RTC_ADDR); Wire.write((uint8_t)0x00);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(RTC_ADDR, (uint8_t)n) != n) return false;
  for (int i = 0; i < n; i++) r[i] = Wire.read();
  return true;
}
bool writeReg(uint8_t reg, uint8_t v) {
  Wire.beginTransmission(RTC_ADDR); Wire.write(reg); Wire.write(v);
  return Wire.endTransmission() == 0;
}
bool readSeconds(uint8_t &s) { uint8_t r[1]; if (!readRegs(r, 1)) return false; s = bcd2dec(r[0] & 0x7F); return true; }
bool writeClk(uint32_t t, bool clearFlags) {       // time registers only (24-hour mode); flags are cleared only when asked
  int y, m, d, hh, mi, ss; fromUnix(t, y, m, d, hh, mi, ss);
  uint8_t dow = (uint8_t)(((t / 86400UL) + 3) % 7 + 1);
  Wire.beginTransmission(RTC_ADDR); Wire.write((uint8_t)0x00);
  Wire.write(dec2bcd(ss)); Wire.write(dec2bcd(mi)); Wire.write(dec2bcd(hh)); Wire.write(dow);
  Wire.write(dec2bcd(d)); Wire.write(dec2bcd(m)); Wire.write(dec2bcd(y % 100));
  if (Wire.endTransmission() != 0) return false;
  if (clearFlags) return writeReg(0x0E, 0x1C) && writeReg(0x0F, 0x00);
  return true;
}

bool getClk(Clk &c) {
  memset(&c, 0, sizeof(c));
  c.ok = readRegs(c.r, 19);
  if (!c.ok) return false;
  const uint8_t* r = c.r;
  c.h12 = r[2] & 0x40;
  bool hOk = c.h12 ? bcdOk(r[2] & 0x1F, 12) : bcdOk(r[2] & 0x3F, 23);
  c.fields = bcdOk(r[0] & 0x7F, 59) && bcdOk(r[1] & 0x7F, 59) && hOk && (r[3] & 7) >= 1 && (r[3] & 7) <= 7 &&
             r[4] >= 1 && bcdOk(r[4] & 0x3F, 31) && bcdOk(r[5] & 0x1F, 12) && (r[5] & 0x1F) >= 1 && bcdOk(r[6], 99);
  c.ss = bcd2dec(r[0] & 0x7F); c.mi = bcd2dec(r[1] & 0x7F); c.hh = bcd2dec(r[2] & (c.h12 ? 0x1F : 0x3F));
  c.d = bcd2dec(r[4] & 0x3F); c.m = bcd2dec(r[5] & 0x1F); c.y = 2000 + bcd2dec(r[6]);
  if (c.fields && !c.h12 && c.d <= daysIn(c.y, c.m)) c.t = toUnix(c.y, c.m, c.d, c.hh, c.mi, c.ss);
  c.osf = r[0x0F] & 0x80; c.eosc = r[0x0E] & 0x80;
  c.temp = (int8_t)r[0x11] + (r[0x12] >> 6) * 0.25f;
  return true;
}

// ---------------- Wi-Fi time (optional) ----------------
bool getNtp(uint32_t &t) {
  if (!WIFI_SSID[0]) return false;
  if (WiFi.status() != WL_CONNECTED) {
    WiFi.mode(WIFI_STA); WiFi.begin(WIFI_SSID, WIFI_PASS);
    uint32_t t0 = millis(); while (WiFi.status() != WL_CONNECTED && millis() - t0 < 12000) delay(200);
  }
  if (WiFi.status() != WL_CONNECTED) return false;
  configTime(0, 0, "pool.ntp.org", "time.google.com");
  uint32_t t0 = millis(); while (time(nullptr) < 1700000000 && millis() - t0 < 8000) delay(200);
  time_t n = time(nullptr);
  if (n < 1700000000) return false;
  t = (uint32_t)n; return true;
}

// ---------------- the individual checks ----------------
bool accuracyTest(long &devMs, int &ticks) {       // 10 seconds of the DS3231 against the ESP32's own crystal
  uint8_t s0, s1;
  if (!readSeconds(s0)) return false;
  uint32_t t0 = millis();
  for (;;) { if (!readSeconds(s1)) return false; if (s1 != s0) break; if (millis() - t0 > 2500) return false; delay(2); }
  uint32_t startUs = micros(), startMs = millis(); uint8_t last = s1; ticks = 0;
  while (ticks < 10 && millis() - startMs < 12500) {
    uint8_t s; if (!readSeconds(s)) return false;
    if (s != last) { ticks += (s - last + 60) % 60; last = s; }
    delay(2);
  }
  uint32_t elapsedUs = micros() - startUs;
  devMs = ((long)elapsedUs - (long)ticks * 1000000L) / 1000L;
  return true;
}
void writeReadTest(const Clk &orig, uint32_t origReadMs) {   // writes a test date, reads it back, then puts the real time back (within 1 s)
  uint32_t testT = toUnix(2030, 6, 15, 12, 34, 56);
  bool origGood = orig.t != 0;
  if (!writeClk(testT, false)) { say('F', "write test", "could not write to the time registers"); problem("Writing to the DS3231 fails: the chip reads but will not accept data (bad SDA/SCL contact, or a faulty chip)."); return; }
  delay(1100);
  Clk b;
  if (!getClk(b) || b.t == 0) { say('F', "write test", "wrote 2030-06-15 12:34:56 but the read-back is not a valid time"); problem("The DS3231 does not store what is written to it (faulty chip or a bad connection)."); }
  else if (b.t >= testT && b.t <= testT + 3) say('P', "write test", "wrote 2030-06-15 12:34:56, read back %02d:%02d:%02d, all fields match", b.hh, b.mi, b.ss);
  else { say('F', "write test", "wrote 2030-06-15 12:34:56 but read back %04d-%02d-%02d %02d:%02d:%02d", b.y, b.m, b.d, b.hh, b.mi, b.ss); problem("The DS3231 stores a different time than the one written (faulty chip or noisy bus)."); }
  uint32_t back = origGood ? orig.t + (millis() - origReadMs + 500) / 1000 : compileTimeUtc();
  if (!writeClk(back, false)) { say('F', "restore", "could not put the time back: run s or n"); problem("The time could not be restored after the write test: run s or n."); }
}

void menu() { Serial.println("\nType: a = all checks   b = battery test   s = set clock   n = set from Wi-Fi   l = live   d = dump   c = repair"); }

void summary() {
  Serial.println("---------------------------------------------");
  Serial.printf("%d FAIL, %d WARN\n", nFail, nWarn);
  if (nProb == 0) Serial.println("Nothing missing or wrong. A program cannot see the backup battery, so type b to prove it.");
  else {
    Serial.println("WHAT IS MISSING OR WRONG:");
    for (int i = 0; i < nProb; i++) Serial.printf("  %d. %s\n", i + 1, prob[i]);
  }
  Serial.println("=============================================");
  menu();
}

void runAll() {
  nFail = nWarn = nProb = 0;
  Serial.println("\n===== DS3231 FULL CHECK (about 20 s) =====");

  // 1. the two wires
  if (sdaLow || sclLow) {
    say('F', "I2C lines", "%s is stuck LOW even with the pull-up on", sdaLow ? "SDA (GPIO25)" : "SCL (GPIO14)");
    problem("SDA or SCL is stuck low: look for a short to GND or a wire on the wrong pin.");
  } else if (!sdaPull || !sclPull) {
    say('W', "I2C lines", "no pull-up resistor seen on %s: nothing powered is connected to that wire", !sdaPull ? "SDA (GPIO25)" : "SCL (GPIO14)");
    problem("No pull-up on SDA/SCL: the module is not powered or its SDA/SCL wire is loose (a DS3231 module has pull-ups on board).");
  } else say('P', "I2C lines", "SDA and SCL idle high, pull-up resistors present");

  // 2. is the chip there
  char list[110] = ""; bool has68 = false, has57 = false; int found = 0;
  for (uint8_t a = 1; a < 127; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) {
      found++; char t[8]; snprintf(t, sizeof(t), " 0x%02X", a); strncat(list, t, sizeof(list) - strlen(list) - 1);
      if (a == RTC_ADDR) has68 = true;
      if (a == 0x57) has57 = true;
    }
  }
  if (!has68) {
    say('F', "DS3231 at 0x68", "NOT FOUND. Devices seen:%s", found ? list : " none");
    problem("The DS3231 does not answer at 0x68: check 3.3V, GND, SDA -> GPIO25, SCL -> GPIO14 (all four wires and the module's solder joints).");
    summary(); return;
  }
  say('P', "DS3231 at 0x68", "answers. Devices seen:%s%s", list, has57 ? "  (0x57 = memory chip on the module, normal)" : "");

  // 3. read everything
  Clk c;
  if (!getClk(c)) {
    say('F', "register read", "the chip answers but reading its 19 registers failed");
    problem("The DS3231 answers but cannot be read: bad SDA/SCL contact or a faulty chip.");
    summary(); return;
  }
  uint32_t cReadMs = millis();
  say('P', "register read", "19 registers read in one go");
  if (c.fields) say('P', "register values", "time and date fields are valid");
  else {
    say('F', "register values", "impossible values: %02X %02X %02X %02X %02X %02X %02X", c.r[0], c.r[1], c.r[2], c.r[3], c.r[4], c.r[5], c.r[6]);
    problem("The time/date registers hold impossible values: noisy bus or a faulty chip. Set the clock with s and test again.");
  }
  if (c.h12) { say('F', "24-hour mode", "chip is in 12-hour mode: the logger would read the hours wrongly"); problem("The chip is in 12-hour mode. Use s or n: they switch it to 24-hour mode."); }
  else say('P', "24-hour mode", "24-hour mode");

  // 4. temperature sensor (proves it is a real DS3231: a DS1307 or a fake has none)
  bool tOk = !(c.temp < -20 || c.temp > 80 || (c.r[0x11] == 0xFF && c.r[0x12] == 0xFF) || (c.r[0x11] == 0 && c.r[0x12] == 0));
  if (tOk) say('P', "temperature sensor", "%.2f C (the chip's own sensor, about the module's temperature)", c.temp);
  else { say('F', "temperature sensor", "registers 0x11/0x12 = %02X %02X: no valid temperature", c.r[0x11], c.r[0x12]); problem("No temperature reading: this chip may be a DS1307 or a fake, not a real DS3231."); }

  // 5. flags
  say('I', "flags", "control 0x%02X (EOSC=%d BBSQW=%d INTCN=%d)  status 0x%02X (OSF=%d BSY=%d A1F=%d A2F=%d EN32k=%d)  aging %d",
      c.r[0x0E], (c.r[0x0E] >> 7) & 1, (c.r[0x0E] >> 6) & 1, (c.r[0x0E] >> 2) & 1,
      c.r[0x0F], (c.r[0x0F] >> 7) & 1, (c.r[0x0F] >> 2) & 1, c.r[0x0F] & 1, (c.r[0x0F] >> 1) & 1, (c.r[0x0F] >> 3) & 1, (int8_t)c.r[0x10]);
  if (!tOk) say('S', "EOSC / OSF bits", "not judged: this chip does not behave like a DS3231, so its flag bytes mean nothing");
  else if (c.eosc) { say('F', "EOSC bit", "EOSC=1: the oscillator is switched off whenever the main power is off"); problem("EOSC is set, so the clock cannot run on the battery. Type c to repair it."); }
  else say('P', "EOSC bit", "EOSC=0: the oscillator keeps running on battery power");
  bool lost = tOk && c.osf;
  if (!tOk) { }
  else if (c.osf) say('F', "oscillator-stop flag", "OSF=1: the clock lost power at some point (or was never set) and its time cannot be trusted");
  else say('P', "oscillator-stop flag", "OSF=0: no power loss recorded since the flag was last cleared");

  // 6. the date itself
  uint32_t build = compileTimeUtc();
  char w[100];
  if (c.h12) say('S', "date and time", "not judged: the chip is in 12-hour mode (fix that first)");
  else if (c.t == 0) say('F', "date and time", "not a real date: %04d-%02d-%02d %02d:%02d:%02d", c.y, c.m, c.d, c.hh, c.mi, c.ss);
  else {
    fmtWhen(w, sizeof(w), c.t);
    if (c.y < 2024) { say('F', "date and time", "%s: this is the power-up default, the clock was never set again", w); if (tOk) lost = true; }
    else if (c.t + 5 < build) say('F', "date and time", "%s is EARLIER than the moment this sketch was compiled: the clock is behind", w);
    else say('P', "date and time", "%s", w);
  }
  if (c.t != 0 && c.y >= 2024 && c.t + 5 < build) problem("The clock is behind real time. Set it with s (PC time) or n (Wi-Fi time).");
  if (lost) problem("BACKUP BATTERY: missing, dead, upside-down or not touching (the clock lost power or was never set). Fit a CR2032 or LIR2032 that measures 2.8 V or more, set the clock with s or n, then prove it with b.");

  // 7. is it ticking
  uint8_t s0 = c.ss, s1;
  bool ticking = false;
  delay(2200);
  if (!readSeconds(s1)) say('F', "oscillator ticking", "could not read the seconds");
  else {
    int diff = (s1 - s0 + 60) % 60;
    ticking = diff >= 1 && diff <= 3;
    if (ticking) say('P', "oscillator ticking", "seconds went %02d -> %02d in 2.2 s", s0, s1);
    else { say('F', "oscillator ticking", "seconds went %02d -> %02d in 2.2 s", s0, s1); problem("The clock is not counting: the oscillator is stopped or the chip is faulty."); }
  }

  // 8. accuracy over 10 s
  long dev = 0; int ticks = 0;
  if (!ticking) say('S', "10 s accuracy", "skipped: the clock is not counting");
  else if (!accuracyTest(dev, ticks)) { say('F', "10 s accuracy", "the seconds stopped advancing during the test"); problem("The seconds register stopped advancing during the test: faulty chip or bad connection."); }
  else if (ticks < 10) say('F', "10 s accuracy", "only %d one-second ticks in 12 s", ticks);
  else if (labs(dev) <= 25) say('P', "10 s accuracy", "10 DS3231 seconds = 10 s %+ld ms on the ESP32 crystal (limit +-25 ms)", dev);
  else { say('W', "10 s accuracy", "10 DS3231 seconds = 10 s %+ld ms on the ESP32 crystal", dev); problem("The clock rate looks off by more than 25 ms in 10 s: retry once; if it repeats the crystal or chip is faulty."); }

  // 9. write and read back
  writeReadTest(c, cReadMs);

  // 10. Wi-Fi time
  if (!WIFI_SSID[0]) say('S', "Wi-Fi time", "not tested: fill in WIFI_SSID and WIFI_PASS at the top to compare with real time");
  else {
    uint32_t ntp;
    if (!getNtp(ntp)) say('W', "Wi-Fi time", "could not get Wi-Fi time (hotspot on? 2.4 GHz?)");
    else {
      Clk d;
      if (getClk(d) && d.t) {
        long diffS = (long)d.t - (long)ntp;
        long hours = (diffS + (diffS >= 0 ? 1800 : -1800)) / 3600;
        if (labs(diffS) <= 2) say('P', "Wi-Fi time", "the clock agrees with Wi-Fi time (%+ld s)", diffS);
        else if (hours != 0 && labs(diffS - hours * 3600) <= 120) { say('F', "Wi-Fi time", "the clock is exactly %+ld h away from real UTC", hours); problem("The clock holds local time or the wrong zone, not UTC. Set it with n (it stores UTC)."); }
        else { say('F', "Wi-Fi time", "the clock is %+ld s away from real UTC", diffS); problem("The clock disagrees with real time. Set it with n."); }
      } else say('F', "Wi-Fi time", "could not read the clock for the comparison");
    }
  }
  summary();
}

// ---------------- setting, battery test, repair ----------------
void verifySet(uint32_t expect) {
  delay(1100);
  Clk c;
  char w[100];
  if (!getClk(c) || c.t == 0) { Serial.println("Read-back FAILED: the chip did not keep the time. Type a to see why."); return; }
  fmtWhen(w, sizeof(w), c.t);
  long err = (long)c.t - (long)expect;
  if (err >= 0 && err <= 4 && !c.osf && !c.h12) Serial.printf("Clock set and verified: %s (OSF cleared)\n", w);
  else Serial.printf("WARNING: read back %s, expected about %lu: type a to see why\n", w, (unsigned long)expect);
}
void setFromCompile() {
  uint32_t t = compileTimeUtc();
  if (writeClk(t, true)) { Serial.println("Clock set to the compile time (UTC). It is as old as the time since you pressed Upload: use n for exact time."); verifySet(t); }
  else Serial.println("Could not write to the DS3231: type a.");
}
void setFromNtp() {
  if (!WIFI_SSID[0]) { Serial.println("Fill in WIFI_SSID and WIFI_PASS at the top of the sketch first."); return; }
  Serial.println("Getting Wi-Fi time...");
  uint32_t t;
  if (!getNtp(t)) { Serial.println("No Wi-Fi time: is the hotspot on (2.4 GHz)?"); return; }
  if (writeClk(t, true)) { Serial.println("Clock set from Wi-Fi time (UTC)."); verifySet(t); }
  else Serial.println("Could not write to the DS3231: type a.");
}
void repair() {
  Clk c;
  if (!getClk(c)) { Serial.println("DS3231 not found: type a."); return; }
  Serial.printf("Before: control 0x%02X status 0x%02X\n", c.r[0x0E], c.r[0x0F]);
  bool ok = writeReg(0x0E, 0x1C) && writeReg(0x0F, 0x00);
  if (getClk(c)) Serial.printf("After:  control 0x%02X status 0x%02X  %s\n", c.r[0x0E], c.r[0x0F], ok ? "(flags cleared. The time may still be wrong: use s or n)" : "WRITE FAILED");
}
void batteryArm() {
  Clk c;
  if (!getClk(c)) { Serial.println("DS3231 not found: fix the wiring first (type a)."); return; }
  if (c.osf || c.t == 0 || c.y < 2024 || c.h12 || c.eosc) {
    Serial.println("The clock is not set properly yet: setting it first.");
    uint32_t t = 0;
    if (!getNtp(t)) t = compileTimeUtc();
    if (!writeClk(t, true)) { Serial.println("Could not write to the DS3231: type a."); return; }
    delay(1200);
    if (!getClk(c) || c.t == 0) { Serial.println("The clock still reads wrong after setting it: type a."); return; }
  }
  prefs.begin("rtctest", false); prefs.putUInt("t", c.t); prefs.putBool("pend", true); prefs.end();
  char w[100]; fmtWhen(w, sizeof(w), c.t);
  Serial.printf("\nBattery test armed. The clock reads %s.\n", w);
  Serial.println("NOW: unplug BOTH USB cables (ESP32 and Uno) for 10 seconds or more.");
  Serial.println("     Plug the ESP32 back in and open the Serial Monitor. The result prints by itself.");
}
void batteryResult() {
  prefs.begin("rtctest", false);
  bool pend = prefs.getBool("pend", false); uint32_t t0 = prefs.getUInt("t", 0);
  if (pend) prefs.putBool("pend", false);
  prefs.end();
  if (!pend) return;
  Serial.println("\n===== BATTERY TEST RESULT =====");
  Clk c;
  if (!getClk(c)) { Serial.println("[FAIL] The DS3231 does not answer: fix the wiring first (type a)."); menu(); return; }
  char w[100];
  if (c.t) fmtWhen(w, sizeof(w), c.t); else snprintf(w, sizeof(w), "%04d-%02d-%02d %02d:%02d:%02d", c.y, c.m, c.d, c.hh, c.mi, c.ss);
  long delta = c.t ? (long)c.t - (long)t0 : -1;
  Serial.printf("Clock now reads %s, flag OSF=%d\n", w, c.osf ? 1 : 0);
  if (c.osf || c.t == 0 || c.y < 2024 || delta < 0)
    Serial.println("[FAIL] The clock LOST its time while the power was off. The backup battery is missing, dead, upside-down or not touching.\n"
                   "       Check: a CR2032/LIR2032 is in the holder, + side up, and measures 2.8 V or more. Then set the clock (s or n) and run b again.");
  else if (delta >= 8)
    Serial.printf("[PASS] The clock kept running for %ld s while the ESP32 was unplugged. The backup battery works.\n", delta);
  else
    Serial.printf("[INCONCLUSIVE] Only %ld s passed, so the power was not really off. Unplug BOTH USB cables for 10 s or more and run b again.\n", delta);
  menu();
}

// ---------------- dump and live view ----------------
void dump() {
  static const char* N[19] = {"seconds", "minutes", "hours", "day of week", "date", "month/century", "year", "alarm1 seconds", "alarm1 minutes", "alarm1 hours",
                              "alarm1 day/date", "alarm2 minutes", "alarm2 hours", "alarm2 day/date", "control", "status", "aging offset", "temp MSB", "temp LSB"};
  Clk c;
  if (!getClk(c)) { Serial.println("DS3231 not found: type a."); return; }
  Serial.println("register  name              value");
  for (int i = 0; i < 19; i++) Serial.printf("  0x%02X    %-16s  0x%02X\n", i, N[i], c.r[i]);
}
void liveTick() {
  uint8_t s; if (!readSeconds(s) || s == liveLast) return;
  liveLast = s;
  Clk c; if (!getClk(c)) { Serial.println("DS3231 not answering"); return; }
  Serial.printf("%04d-%02d-%02d %02d:%02d:%02d  OSF=%d  %.2f C\n", c.y, c.m, c.d, c.hh, c.mi, c.ss, c.osf ? 1 : 0, c.temp);
}

void setup() {
  Serial.begin(115200);
  delay(1200);
  Serial.println("\nDS3231 clock test");
  pinMode(PIN_SDA, INPUT_PULLUP); pinMode(PIN_SCL, INPUT_PULLUP); delay(5);        // wire check before the I2C driver starts
  sdaLow = !digitalRead(PIN_SDA); sclLow = !digitalRead(PIN_SCL);
  pinMode(PIN_SDA, INPUT_PULLDOWN); pinMode(PIN_SCL, INPUT_PULLDOWN); delay(5);    // only a real external pull-up can win against this
  sdaPull = digitalRead(PIN_SDA); sclPull = digitalRead(PIN_SCL);
  Wire.begin(PIN_SDA, PIN_SCL); Wire.setClock(100000);
  batteryResult();
  menu();
}

void loop() {
  while (Serial.available()) {
    char ch = Serial.read();
    if (ch == '\n' || ch == '\r' || ch == ' ') continue;
    if (ch == 'x') { liveMode = false; menu(); continue; }
    liveMode = false;
    if (ch == 'a') runAll();
    else if (ch == 'b') batteryArm();
    else if (ch == 's') setFromCompile();
    else if (ch == 'n') setFromNtp();
    else if (ch == 'l') { liveMode = true; liveLast = 255; Serial.println("Live view (x to stop):"); }
    else if (ch == 'd') dump();
    else if (ch == 'c') repair();
  }
  if (liveMode) liveTick();
}
