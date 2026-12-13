# Tamper-Evident Cold-Chain Custody Crate

An IoT cooler box for perishable cargo such as vaccines and medicines. It monitors the cargo and its surroundings, protects the cargo automatically, and keeps a log that cannot be changed without being caught.

Built by a team of five Middlesex University Dubai students for the CST2590 IoT module.

| Open crate | Inside | Electronics side |
|---|---|---|
| ![Crate with the lid open](docs/images/crate_open.jpg) | ![Inside the crate](docs/images/crate_inside.jpg) | ![Electronics side](docs/images/crate_electronics.jpg) |

## What it does

- **Monitors** the cargo temperature, inside and outside air temperature, humidity, shocks, lid opening and GPS position.
- **Protects the cargo.** When the cargo rises above 6 °C and the outside air is at least 1 °C colder, an Arduino Uno opens a servo-driven vent and runs a fan in bursts. If the Uno stops hearing from the ESP32 for 30 seconds, it closes the vent by itself.
- **Raises alarms.** A buzzer sounds when the lid is opened or when the cargo stays above 8 °C for 5 minutes (30 seconds in demo mode).
- **Keeps a tamper-evident record.** Every reading is one line on a microSD card. Each line ends with an HMAC-SHA256 code calculated from that line and the code of the line before it, so editing, deleting, adding or reordering a line breaks the chain.
- **Uploads to the cloud.** Records go to ThingsBoard Cloud over MQTT with TLS. Every 15 minutes (every minute in demo mode) the ESP32 also publishes an *anchor*: the latest record number and its hash. Anchors let the verifier catch records cut off the end of the log.
- **Keeps working without a signal.** The SD card is written first. Missed records are uploaded, oldest first, when the connection returns.

## Hardware

| Part | Role |
|---|---|
| ESP32 DevKit V1 | Main logger: sensors, clock, SD card, hash chain, Wi-Fi/MQTT, alarm decision |
| Arduino Uno | Vent servo, fan (via L293D) and buzzer; fail-safe controller |
| DS18B20 waterproof probe | Cargo temperature (placed inside the crate) |
| DHT22 | Inside air temperature and humidity |
| DHT11 | Outside air temperature |
| MC-38 reed switch and magnet | Lid open / closed |
| MPU6050 (GY-521) | Shock detection |
| NEO-6M GPS | Position |
| DS3231 real-time clock | UTC timestamps |
| microSD module | Master copy of the log |
| SG90 servo, DC motor with propeller, L293D, 1N4007 diode | Vent flap and fan |
| Active buzzer | Alarm |
| Logic level converter | 3.3 V ESP32 to 5 V Uno link |
| Cosmoplast Keep Cold 5 L cooler box, 3D-printed electronics box and vent-flap mount | Enclosure |

![Wiring diagram](docs/wiring_diagram.png)

### ESP32 pin map

| ESP32 pin | Connects to |
|---|---|
| GPIO4 | DS18B20 data (4.7 kΩ pull-up to 3.3 V) |
| GPIO27 | DHT22 data |
| GPIO26 | DHT11 data |
| GPIO33 | Reed switch (other wire to GND) |
| GPIO25 / GPIO14 | I²C SDA / SCL: MPU6050 at 0x69 (AD0 to 3.3 V) and DS3231 at 0x68 |
| GPIO16 / GPIO17 | GPS RX2 / TX2 (9600 baud) |
| GPIO5, 18, 19, 23 | microSD CS, SCK, MISO, MOSI |
| GPIO32 (TX), GPIO13 (RX) | Link to the Uno through the level converter (9600 baud) |

### Arduino Uno pin map

| Uno pin | Connects to |
|---|---|
| 10 (RX), 11 (TX) | Link to the ESP32 through the level converter |
| 9 | Servo signal (180° closes the vent, 0° opens it) |
| 7 | L293D input 1 (fan) |
| 8 | Buzzer |

## Repository layout

```
firmware/esp32_final/   ESP32 logger firmware (Arduino sketch)
firmware/uno_final/     Uno actuator firmware (Arduino sketch)
tools/verify_log.py     Log verification script (Python, standard library only)
tools/make_test_data.py Generates simulated logs for testing the verifier
data/                   SIMULATED sample logs and anchors (not real measurements)
tests/                  One-component test sketches used during the build
dashboard/              ThingsBoard custom widget "Crate Monitor" (HTML, CSS, JavaScript)
docs/                   Wiring diagram and photos
```

## Getting started

### 1. Libraries (Arduino IDE)

ESP32 sketch: OneWire, DallasTemperature, DHT sensor library (with Adafruit Unified Sensor), TinyGPSPlus, PubSubClient. The SD, SPI, Wire, WiFi and mbedTLS libraries are built into the ESP32 core. The Uno sketch uses the built-in Servo and SoftwareSerial libraries.

### 2. Fill in your own settings

Open `firmware/esp32_final/esp32_final.ino` and replace the placeholders in the block marked `FILL IN`:

```cpp
const char* WIFI_SSID = "YOUR_WIFI_NAME";                    // 2.4 GHz hotspot
const char* WIFI_PASS = "YOUR_WIFI_PASSWORD";
const char* TB_TOKEN  = "YOUR_THINGSBOARD_DEVICE_TOKEN";     // device access token
```

Then set your own secret key:

```cpp
const char* HMAC_KEY_HEX = "...";   // exactly 64 hex characters
```

The key in the repository is the **public test key**. Anyone who knows the key can rewrite a log with a valid chain, so change it before any real use, keep it out of version control, and use the same key with `verify_log.py`. Do not commit your real Wi-Fi password, device token or key.

`DEMO_MODE` is `true` in both sketches. It takes a reading every 10 seconds and shortens the alarm delays. Set it to `false` in **both** sketches for normal use (one reading per minute).

### 3. ThingsBoard

1. Create a device called `Crate-01` and copy its access token into the sketch.
2. The ESP32 publishes telemetry to `v1/devices/me/telemetry` with the keys `seq`, `time`, `cargoT`, `outsideT`, `insideT`, `humidity`, `shock`, `lid`, `lat`, `lon`, `flags`, `hmac`, plus `anchorSeq` and `anchorHash` for the anchors.
3. The dashboard buttons call the RPC methods `setFan` / `getFan` and `setBuzzer` / `getBuzzer`.
4. Create a custom widget and paste `dashboard/widget.html`, `widget.css` and `widget.js` into its HTML, CSS and JavaScript tabs. Check the RPC settings at the top of `widget.js` against the method names above.

### 4. Upload and watch

Upload `esp32_final.ino` to the ESP32 and `uno_final.ino` to the Uno. Open the ESP32 Serial Monitor at 115200 baud (line ending "Newline"). The command `s` prints the status and `V` prints the hash test vector.

## Verifying a log

```bash
python tools/verify_log.py log.csv --key <your 64 hex characters>
python tools/verify_log.py log.csv --key <key> --anchors anchors.json
```

The script checks that every line has 12 fields, that each HMAC matches, that record numbers rise by exactly one, and that time never goes backwards. With `--anchors` it also checks the end of the log against the anchors exported from ThingsBoard. Exit code 0 means everything verified.

Try it on the simulated data (the key for the demo logs is listed in `data/README_data.txt`):

```bash
python tools/verify_log.py data/log_demo_SIMULATED.csv --key 544553542d4b45592d4f4e4c592d4e4f542d5448452d5245414c2d534543524554
```

Everything in `data/` is simulated and is not a real measurement.

## Record format

`seq,time,cargoT,outsideT,insideT,humidity,shock,lid,lat,lon,flags,hmac`

`hmac = HMAC-SHA256(key, previous hmac text + this line's text)`

| Flag | Meaning |
|---|---|
| 1 | Temperature breach |
| 2 | Lid open |
| 4 | Shock |
| 8 | Probe tamper suspected |
| 16 | No GPS fix |
| 32 | Power gap |

## Security notes and known limitations

The records are **tamper-evident**, not tamper-proof. The cloud does not check them; the verification script does.

- TLS protects the data in transit. The SD log and the secrets in the ESP32 flash are not encrypted. Flash encryption and secure boot are future work.
- The chain is only as strong as the secrecy of the key.
- The time source (Wi-Fi/NTP) is not authenticated, so a controlled network could push the clock backwards and force the log to be archived.
- The dashboard fan button opens the vent even when the outside air is warmer, and button presses are written to `/events.csv`, outside the hash chain.
- The Uno link uses an XOR checksum, which is not authentication.
- In the prototype the GPS module works, but its antenna never obtained a satellite lock, so position fields stay empty and records carry flag 16.
- The prototype is powered from a laptop USB port and connects through a phone hotspot. The final design would use a battery and a 4G modem.

## Team

Shreyash Agarwal, Inesa Avagyan, Ali Layan Thohir, Syed Abdullah Bin Zarrar Naqvi, Asher Atubra. Middlesex University Dubai, CST2590.

## Licence

MIT. See `LICENSE`.
