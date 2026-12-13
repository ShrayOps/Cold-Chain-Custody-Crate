// ============================================================================
// COLD-CHAIN CRATE - ESP32 FINAL FIRMWARE (logger + hash chain + ThingsBoard + Uno link)
// Follows the build manual: record format B1, Uno message B2, thresholds B3, pin map B4.
//
// BEFORE UPLOADING fill in the 4 blocks marked "FILL IN" (same values as your working
// ThingsBoard sketch): Wi-Fi name, Wi-Fi password, device token, root certificate.
// Outside temperature = DHT11 on GPIO26; the single DS18B20 (cargo) stays on GPIO4. Optional: put its address in CARGO_ADDR.
//
// Libraries: OneWire, DallasTemperature, DHT sensor library (+ Adafruit Unified Sensor),
//            TinyGPSPlus, PubSubClient.  (SD, SPI, Wire, WiFi, mbedTLS are built in.)
// Serial Monitor: 115200 baud, "Newline".
// Serial commands:  s = status   V = hash test vector
//                   N then Y = archive the log (kept as old_01.csv, old_02.csv ...) and start a NEW one
//                   u = check the clock against the Wi-Fi time now (it also does this by itself before every record)
//                   f = fan button on/off   b = buzzer button on/off  (same as the two dashboard buttons)
//
// DASHBOARD BUTTONS (ThingsBoard RPC). Two switch widgets on the dashboard call these methods on device Crate-01:
//     setFan / getFan          params true = fan runs, false = back to automatic
//     setBuzzer / getBuzzer    params true = buzzer beeps every second, false = back to automatic
// Type the same method names into the widget settings. The state is also sent as telemetry fanCmd / buzzerCmd.
// Every press is kept on the SD card in /events.csv (time, text). Buttons reset to off whenever the ESP32 restarts.
// ============================================================================
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <DHT.h>
#include <TinyGPSPlus.h>
#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include "mbedtls/md.h"

// ======================= FILL IN ============================================
const char* WIFI_SSID = "YOUR_WIFI_NAME";                 // phone hotspot name, 2.4 GHz. Empty = no Wi-Fi, SD logging only
const char* WIFI_PASS = "YOUR_WIFI_PASSWORD";             // hotspot password
const char* TB_TOKEN  = "YOUR_THINGSBOARD_DEVICE_TOKEN";  // ThingsBoard device Crate-01: Copy access token
const char* ROOT_CA = R"EOF(
-----BEGIN CERTIFICATE-----
MIIEMjCCAxqgAwIBAgIBATANBgkqhkiG9w0BAQUFADB7MQswCQYDVQQGEwJHQjEb
MBkGA1UECAwSR3JlYXRlciBNYW5jaGVzdGVyMRAwDgYDVQQHDAdTYWxmb3JkMRow
GAYDVQQKDBFDb21vZG8gQ0EgTGltaXRlZDEhMB8GA1UEAwwYQUFBIENlcnRpZmlj
YXRlIFNlcnZpY2VzMB4XDTA0MDEwMTAwMDAwMFoXDTI4MTIzMTIzNTk1OVowezEL
MAkGA1UEBhMCR0IxGzAZBgNVBAgMEkdyZWF0ZXIgTWFuY2hlc3RlcjEQMA4GA1UE
BwwHU2FsZm9yZDEaMBgGA1UECgwRQ29tb2RvIENBIExpbWl0ZWQxITAfBgNVBAMM
GEFBQSBDZXJ0aWZpY2F0ZSBTZXJ2aWNlczCCASIwDQYJKoZIhvcNAQEBBQADggEP
ADCCAQoCggEBAL5AnfRu4ep2hxxNRUSOvkbIgwadwSr+GB+O5AL686tdUIoWMQua
BtDFcCLNSS1UY8y2bmhGC1Pqy0wkwLxyTurxFa70VJoSCsN6sjNg4tqJVfMiWPPe
3M/vg4aijJRPn2jymJBGhCfHdr/jzDUsi14HZGWCwEiwqJH5YZ92IFCokcdmtet4
YgNW8IoaE+oxox6gmf049vYnMlhvB/VruPsUK6+3qszWY19zjNoFmag4qMsXeDZR
rOme9Hg6jc8P2ULimAyrL58OAd7vn5lJ8S3frHRNG5i1R8XlKdH5kBjHYpy+g8cm
ez6KJcfA3Z3mNWgQIJ2P2N7Sw4ScDV7oL8kCAwEAAaOBwDCBvTAdBgNVHQ4EFgQU
oBEKIz6W8Qfs4q8p74Klf9AwpLQwDgYDVR0PAQH/BAQDAgEGMA8GA1UdEwEB/wQF
MAMBAf8wewYDVR0fBHQwcjA4oDagNIYyaHR0cDovL2NybC5jb21vZG9jYS5jb20v
QUFBQ2VydGlmaWNhdGVTZXJ2aWNlcy5jcmwwNqA0oDKGMGh0dHA6Ly9jcmwuY29t
b2RvLm5ldC9BQUFDZXJ0aWZpY2F0ZVNlcnZpY2VzLmNybDANBgkqhkiG9w0BAQUF
AAOCAQEACFb8AvCb6P+k+tZ7xkSAzk/ExfYAWMymtrwUSWgEdujm7l3sAg9g1o1Q
GE8mTgHj5rCl7r+8dFRBv/38ErjHT1r0iWAFf2C3BUrz9vHCv8S5dIa2LX1rzNLz
Rt0vxuBqw8M0Ayx9lt1awg6nCpnBBYurDC/zXDrPbDdVCYfeU0BsWO/8tqtlbgT2
G9w84FoVxp7Z8VlIMCFlA2zs6SFz7JsDoeA3raAVGI/6ugLOpyypEBMs1OUIJqsi
l2D4kF501KKaU73yqWjgom7C12yxow+ev+to51byrvLjKzg6CYG1a4XXvi3tPxq3
smPi9WIsgtRqAEFQ8TmDn5XpNpaYbg==
-----END CERTIFICATE-----
-----BEGIN CERTIFICATE-----
MIICjzCCAhWgAwIBAgIQXIuZxVqUxdJxVt7NiYDMJjAKBggqhkjOPQQDAzCBiDEL
MAkGA1UEBhMCVVMxEzARBgNVBAgTCk5ldyBKZXJzZXkxFDASBgNVBAcTC0plcnNl
eSBDaXR5MR4wHAYDVQQKExVUaGUgVVNFUlRSVVNUIE5ldHdvcmsxLjAsBgNVBAMT
JVVTRVJUcnVzdCBFQ0MgQ2VydGlmaWNhdGlvbiBBdXRob3JpdHkwHhcNMTAwMjAx
MDAwMDAwWhcNMzgwMTE4MjM1OTU5WjCBiDELMAkGA1UEBhMCVVMxEzARBgNVBAgT
Ck5ldyBKZXJzZXkxFDASBgNVBAcTC0plcnNleSBDaXR5MR4wHAYDVQQKExVUaGUg
VVNFUlRSVVNUIE5ldHdvcmsxLjAsBgNVBAMTJVVTRVJUcnVzdCBFQ0MgQ2VydGlm
aWNhdGlvbiBBdXRob3JpdHkwdjAQBgcqhkjOPQIBBgUrgQQAIgNiAAQarFRaqflo
I+d61SRvU8Za2EurxtW20eZzca7dnNYMYf3boIkDuAUU7FfO7l0/4iGzzvfUinng
o4N+LZfQYcTxmdwlkWOrfzCjtHDix6EznPO/LlxTsV+zfTJ/ijTjeXmjQjBAMB0G
A1UdDgQWBBQ64QmG1M8ZwpZ2dEl23OA1xmNjmjAOBgNVHQ8BAf8EBAMCAQYwDwYD
VR0TAQH/BAUwAwEB/zAKBggqhkjOPQQDAwNoADBlAjA2Z6EWCNzklwBBHU6+4WMB
zzuqQhFkoJ2UOQIReVx7Hfpkue4WQrO/isIJxOzksU0CMQDpKmFHjFJKS04YcPbW
RNZu9YO6bVi9JNlWSOrvxKJGgYhqOkbRqZtNyWHa0V1Xahg=
-----END CERTIFICATE-----
-----BEGIN CERTIFICATE-----
MIICOjCCAcGgAwIBAgIQQvLM2htpN0RfFf51KBC49DAKBggqhkjOPQQDAzBfMQsw
CQYDVQQGEwJHQjEYMBYGA1UEChMPU2VjdGlnbyBMaW1pdGVkMTYwNAYDVQQDEy1T
ZWN0aWdvIFB1YmxpYyBTZXJ2ZXIgQXV0aGVudGljYXRpb24gUm9vdCBFNDYwHhcN
MjEwMzIyMDAwMDAwWhcNNDYwMzIxMjM1OTU5WjBfMQswCQYDVQQGEwJHQjEYMBYG
A1UEChMPU2VjdGlnbyBMaW1pdGVkMTYwNAYDVQQDEy1TZWN0aWdvIFB1YmxpYyBT
ZXJ2ZXIgQXV0aGVudGljYXRpb24gUm9vdCBFNDYwdjAQBgcqhkjOPQIBBgUrgQQA
IgNiAAR2+pmpbiDt+dd34wc7qNs9Xzjoq1WmVk/WSOrsfy2qw7LFeeyZYX8QeccC
WvkEN/U0NSt3zn8gj1KjAIns1aeibVvjS5KToID1AZTc8GgHHs3u/iVStSBDHBv+
6xnOQ6OjQjBAMB0GA1UdDgQWBBTRItpMWfFLXyY4qp3W7usNw/upYTAOBgNVHQ8B
Af8EBAMCAYYwDwYDVR0TAQH/BAUwAwEB/zAKBggqhkjOPQQDAwNnADBkAjAn7qRa
qCG76UeXlImldCBteU/IvZNeWBj7LRoAasm4PdCkT0RHlAFWovgzJQxC36oCMB3q
4S6ILuH5px0CMk7yn2xVdOOurvulGu7t0vzCAxHrRVxgED1cf5kDW21USAGKcw==
-----END CERTIFICATE-----
-----BEGIN CERTIFICATE-----
MIIFazCCA1OgAwIBAgIRAIIQz7DSQONZRGPgu2OCiwAwDQYJKoZIhvcNAQELBQAw
TzELMAkGA1UEBhMCVVMxKTAnBgNVBAoTIEludGVybmV0IFNlY3VyaXR5IFJlc2Vh
cmNoIEdyb3VwMRUwEwYDVQQDEwxJU1JHIFJvb3QgWDEwHhcNMTUwNjA0MTEwNDM4
WhcNMzUwNjA0MTEwNDM4WjBPMQswCQYDVQQGEwJVUzEpMCcGA1UEChMgSW50ZXJu
ZXQgU2VjdXJpdHkgUmVzZWFyY2ggR3JvdXAxFTATBgNVBAMTDElTUkcgUm9vdCBY
MTCCAiIwDQYJKoZIhvcNAQEBBQADggIPADCCAgoCggIBAK3oJHP0FDfzm54rVygc
h77ct984kIxuPOZXoHj3dcKi/vVqbvYATyjb3miGbESTtrFj/RQSa78f0uoxmyF+
0TM8ukj13Xnfs7j/EvEhmkvBioZxaUpmZmyPfjxwv60pIgbz5MDmgK7iS4+3mX6U
A5/TR5d8mUgjU+g4rk8Kb4Mu0UlXjIB0ttov0DiNewNwIRt18jA8+o+u3dpjq+sW
T8KOEUt+zwvo/7V3LvSye0rgTBIlDHCNAymg4VMk7BPZ7hm/ELNKjD+Jo2FR3qyH
B5T0Y3HsLuJvW5iB4YlcNHlsdu87kGJ55tukmi8mxdAQ4Q7e2RCOFvu396j3x+UC
B5iPNgiV5+I3lg02dZ77DnKxHZu8A/lJBdiB3QW0KtZB6awBdpUKD9jf1b0SHzUv
KBds0pjBqAlkd25HN7rOrFleaJ1/ctaJxQZBKT5ZPt0m9STJEadao0xAH0ahmbWn
OlFuhjuefXKnEgV4We0+UXgVCwOPjdAvBbI+e0ocS3MFEvzG6uBQE3xDk3SzynTn
jh8BCNAw1FtxNrQHusEwMFxIt4I7mKZ9YIqioymCzLq9gwQbooMDQaHWBfEbwrbw
qHyGO0aoSCqI3Haadr8faqU9GY/rOPNk3sgrDQoo//fb4hVC1CLQJ13hef4Y53CI
rU7m2Ys6xt0nUW7/vGT1M0NPAgMBAAGjQjBAMA4GA1UdDwEB/wQEAwIBBjAPBgNV
HRMBAf8EBTADAQH/MB0GA1UdDgQWBBR5tFnme7bl5AFzgAiIyBpY9umbbjANBgkq
hkiG9w0BAQsFAAOCAgEAVR9YqbyyqFDQDLHYGmkgJykIrGF1XIpu+ILlaS/V9lZL
ubhzEFnTIZd+50xx+7LSYK05qAvqFyFWhfFQDlnrzuBZ6brJFe+GnY+EgPbk6ZGQ
3BebYhtF8GaV0nxvwuo77x/Py9auJ/GpsMiu/X1+mvoiBOv/2X/qkSsisRcOj/KK
NFtY2PwByVS5uCbMiogziUwthDyC3+6WVwW6LLv3xLfHTjuCvjHIInNzktHCgKQ5
ORAzI4JMPJ+GslWYHb4phowim57iaztXOoJwTdwJx4nLCgdNbOhdjsnvzqvHu7Ur
TkXWStAmzOVyyghqpZXjFaH3pO3JLF+l+/+sKAIuvtd7u+Nxe5AW0wdeRlN8NwdC
jNPElpzVmbUq4JUagEiuTDkHzsxHpFKVK7q4+63SM1N95R1NbdWhscdCb+ZAJzVc
oyi3B43njTOQ5yOf+1CceWxG1bQVs5ZufpsMljq4Ui0/1lvh+wjChP4kqKOJ2qxq
4RgqsahDYVvTH9w7jXbyLeiNdd8XM2w9U/t7y0Ff/9yi0GE44Za4rF2LN9d11TPA
mRGunUHBcnWEvgJBQl9nJEiU0Zsnvgc/ubhPgXRR4Xq37Z0j4r7g1SgEEzwxA57d
emyPxgcYxn/eR44/KJ4EBs+lVDR3veyJm+kXQ99b21/+jh5Xos1AnX5iItreGCc=
-----END CERTIFICATE-----
-----BEGIN CERTIFICATE-----
MIICGzCCAaGgAwIBAgIQQdKd0XLq7qeAwSxs6S+HUjAKBggqhkjOPQQDAzBPMQsw
CQYDVQQGEwJVUzEpMCcGA1UEChMgSW50ZXJuZXQgU2VjdXJpdHkgUmVzZWFyY2gg
R3JvdXAxFTATBgNVBAMTDElTUkcgUm9vdCBYMjAeFw0yMDA5MDQwMDAwMDBaFw00
MDA5MTcxNjAwMDBaME8xCzAJBgNVBAYTAlVTMSkwJwYDVQQKEyBJbnRlcm5ldCBT
ZWN1cml0eSBSZXNlYXJjaCBHcm91cDEVMBMGA1UEAxMMSVNSRyBSb290IFgyMHYw
EAYHKoZIzj0CAQYFK4EEACIDYgAEzZvVn4CDCuwJSvMWSj5cz3es3mcFDR0HttwW
+1qLFNvicWDEukWVEYmO6gbf9yoWHKS5xcUy4APgHoIYOIvXRdgKam7mAHf7AlF9
ItgKbppbd9/w+kHsOdx1ymgHDB/qo0IwQDAOBgNVHQ8BAf8EBAMCAQYwDwYDVR0T
AQH/BAUwAwEB/zAdBgNVHQ4EFgQUfEKWrt5LSDv6kviejM9ti6lyN5UwCgYIKoZI
zj0EAwMDaAAwZQIwe3lORlCEwkSHRhtFcP9Ymd70/aTSVaYgLXTWNLxBo1BfASdW
tL4ndQavEi51mI38AjEAi/V3bNTIZargCyzuFJ0nN6T5U6VR5CmD1/iQMVtCnwr1
/q4AaOeMSQ+2b1tbFfLn
-----END CERTIFICATE-----
-----BEGIN CERTIFICATE-----
MIIFKTCCAxGgAwIBAgIRAOxGNJNgz0sP+KmC2Tqpyj0wDQYJKoZIhvcNAQELBQAw
LjELMAkGA1UEBhMCVVMxDTALBgNVBAoTBElTUkcxEDAOBgNVBAMTB1Jvb3QgWVIw
HhcNMjUwOTAzMDAwMDAwWhcNNDUwOTAyMjM1OTU5WjAuMQswCQYDVQQGEwJVUzEN
MAsGA1UEChMESVNSRzEQMA4GA1UEAxMHUm9vdCBZUjCCAiIwDQYJKoZIhvcNAQEB
BQADggIPADCCAgoCggIBANvGJnN78CTJdWL3+eGfsLN5TrNBJs+VH9hRXqRbwxu9
sGNiB0BD1fcOxbSUQCJIM1xE13Db+5Cw1w0s0EBYsvuIP/6joF0w8cuImbgR1OGg
YbSQ4OpzI+DG8SGuTlcE873OCS+kh3srlo6vl43M5OJg4Aeo1sfHp6kTJDoIiFBN
JAY+OKfX/FUvYKuhjT+no49lmqmupSBI5PkBQiqrEGtWU5uxU/cQWHGu8jSjFBzn
ZqvbNPLMXMLFxCb3WTfrJBXXjqvWG+v4bjzxjjeAtOlU7qarRDvNOyAuQYLln904
M+faKx8hnLCpJ15ZqaEgcNlY+9MMWcC5yvL2A2j3l9+2buggZX+dOE91zYmIdawT
vSZuVvlbRrAlLxIB6pwMBjneXCjYQ8+3BCCjssbSNpZU3hTcBDdhfAlEDlYr6pEa
tnMdmDT5BqnKC92bd0EhM1fbLHioLccLCuievT8ZkPhZrq7Mii7gNXAcUEAR8+lz
Yal+9zTg7C5DALyVOeG/CqfRAMn1KSHCR0NSA6P8tn/mGRlnCct5rtVCLnVySVpU
6H1qGg3DgTOuskf8eahTMiYbI5ezPJmO5ertalskQ1utp74+eDy92PI4ftHKTbq9
IWhH4YZKh3WnJEIt+oQvlYZbY8tpEroKrFB6PFGzrJIDRyts4HqvuH52RFj2zv/B
AgMBAAGjQjBAMA4GA1UdDwEB/wQEAwIBBjAPBgNVHRMBAf8EBTADAQH/MB0GA1Ud
DgQWBBTe51tg0CJtQCh9Pw0B/qS1UrRRlDANBgkqhkiG9w0BAQsFAAOCAgEAWHnf
713Bdkq7t5yN2dNIgQakUb94X9WuyhMEHHkgx4oDpSUlnG0w4g94MoqaEUE31ZjR
LU7L5LD1g9ujFHTQu8AD215AHMVQFbm6j8hQxdXHAzDajFNQnOlDJrLjzIx176oy
AjvUtejZx2NNmdb5fd0WGVGsCdoAJ3N8ozo7ajE8t6vfxStZb4BQ9WYJGHUDrv2N
i5tJF6CNiPnlzs3BUfECRbE4JSk+jvy8+VoGiFE8qsH/j78x2fjgQhAQFV7P7Zxy
dBTZ1wEkNpZNW2qnaK1SKBLa+xf6E06YRIq5uaI+HWH8SY1y5VbRgzq40EKg3yxP
06fz+uYAUIFJoLNfhwRCc3Q6pQVuMX3yAjHAes4gk4moGcLQ5p7HAh39yeylZc1J
41sx/jKwLIkPE6Rr1Nf4pxdsxf9SA4yOEiAkDgq04DVxn8hgYFdUtBCuiuVC2heA
EiqVEa+8QZjuw8Gj0EbHXcRd1nInvGqRS1o9Is7YBdQN57X1AYveGBNNqjICSb7c
awuw1EawTDrs13VUlJVEsbQ0/O/1aaV73mCdOQ8azqL2KTv1Ewu1xbquE2S+kdQU
To9TUwat3wUA6cwXh1EfpS/3fJ0aGah5hdpRyoCLDlsSn8tkrjMfFFX0viC+GxHc
sI1ANRYvqSFC2X1VRZfDg+wD6E21BccmifG4yWc=
-----END CERTIFICATE-----
-----BEGIN CERTIFICATE-----
MIIB2TCCAWCgAwIBAgIRAKQCa6LvbHwg1AR+XmWmk4AwCgYIKoZIzj0EAwMwLjEL
MAkGA1UEBhMCVVMxDTALBgNVBAoTBElTUkcxEDAOBgNVBAMTB1Jvb3QgWUUwHhcN
MjUwOTAzMDAwMDAwWhcNNDUwOTAyMjM1OTU5WjAuMQswCQYDVQQGEwJVUzENMAsG
A1UEChMESVNSRzEQMA4GA1UEAxMHUm9vdCBZRTB2MBAGByqGSM49AgEGBSuBBAAi
A2IABDwS/6vhrcVqcbBo+wgdI3fwn9x7DNJJOY/lTOti0vkwuRN87RhEhTH17E7X
yFjWsPYhIPt/wzOqxTd2b+4ZJNy9ID04YywF9U5zasDVyGSNErVNtz8uSGh5izW8
7j77GaNCMEAwDgYDVR0PAQH/BAQDAgEGMA8GA1UdEwEB/wQFMAMBAf8wHQYDVR0O
BBYEFKPIJlqOoUzQNWP8myPIOq5W809WMAoGCCqGSM49BAMDA2cAMGQCMHhMr8N9
LdL1VQKs9BdV81r76eXRB6mtjuNjzk6/lBsPNToWLTDzGYgtQKO1jl63uAIwGV7m
onyF377c+MM1oqVNs17sgu7F9YKZwgLmVbeOMDbKAXHtKMDLbiGllCcs8f47
-----END CERTIFICATE-----
)EOF";
// 32-byte secret key as 64 hex characters. This is a TEST key: change it before the demo,
// and use the same key in the Python verification script. Never post the real one in a group chat.
const char* HMAC_KEY_HEX = "000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f";
// Cargo probe address (optional): copy it from the Serial Monitor. All zeros = the first DS18B20 found.
// Outside temperature now comes from the DHT11 on GPIO26, so there is only ONE DS18B20 on GPIO4.
DeviceAddress CARGO_ADDR   = {0, 0, 0, 0, 0, 0, 0, 0};
// ============================================================================

const char* TB_HOST = "mqtt.thingsboard.cloud";      // US server
const int   TB_PORT = 8883;                          // TLS
const bool  USE_CERT = true;                         // false = skip certificate check (testing only)

// ---------------- configuration (manual B3). DEMO_MODE must match the Uno sketch ----------------
const bool     DEMO_MODE    = true;
const uint32_t READ_MS      = DEMO_MODE ? 10000UL   : 60000UL;     // reading interval
const float    CARGO_LIMIT  = 8.0;                                 // temperature limit, deg C
const uint32_t BREACH_MS    = DEMO_MODE ? 30000UL   : 300000UL;    // breach raised after this long above the limit
const float    SHOCK_G      = 2.5;                                 // shock threshold (tune during testing)
const float    TAMPER_DELTA = 8.0;                                 // cargo this much colder than inside air ...
const uint32_t TAMPER_MS    = DEMO_MODE ? 60000UL   : 1800000UL;   // ... for this long = probe tamper suspected
const uint32_t ANCHOR_MS    = DEMO_MODE ? 60000UL   : 900000UL;    // cloud anchor interval
const uint32_t UNO_MS       = 5000UL;                              // message to the Uno every 5 s
const int      LOCAL_UTC_OFFSET_H = 4;                             // Dubai: only used if there is no valid clock AND no Wi-Fi time

// ---------------- pins (manual B4) ----------------
const int PIN_PROBES = 4, PIN_DHT = 27, PIN_DHT_OUT = 26, PIN_REED = 33;
const int PIN_SDA = 25, PIN_SCL = 14;
const int PIN_GPS_RX = 16, PIN_GPS_TX = 17;
const int PIN_SD_CS = 5;                          // SD uses the default SPI pins: SCK 18, MISO 19, MOSI 23
const int PIN_LINK_RX = 13, PIN_LINK_TX = 32;
const uint8_t MPU_ADDR = 0x69;                    // MPU6050 AD0 to 3.3 V
const uint8_t RTC_ADDR = 0x68;                    // DS3231

const float BAD_T = -99.9;                        // marked value written when a sensor fails

// ---------------- objects ----------------
OneWire oneWire(PIN_PROBES);
DallasTemperature ds(&oneWire);
DHT dht(PIN_DHT, DHT22);              // inside air + humidity
DHT dhtOut(PIN_DHT_OUT, DHT11);       // OUTSIDE air temperature (DHT11, whole degrees, +-2 C)
TinyGPSPlus gps;
WiFiClientSecure net;
PubSubClient mqtt(net);

// ---------------- state ----------------
const bool WIFI_ON = strlen(WIFI_SSID) > 0;
uint8_t hmacKey[32];
char lastHash[65];                 // hash text of the last record (64 zeros before the first)
uint32_t seq = 0, lastTime = 0;    // last record number and time
bool sdReady = false, needNl = false;
uint32_t lastSdTry = 0;

float cargoT = BAD_T, outsideT = BAD_T, insideT = BAD_T, humidity = -1;
bool dsWaiting = false;
uint32_t dsReqAt = 0, lastDsTick = 0;
bool mpuOk = false;
float shockMax = 0;
bool shockTrig = false;
uint32_t lastMpu = 0, lastMpuTry = 0, shockQuiet = 0;
bool lidOpen = false, lidOpenedSince = false;
double lastLat = 0, lastLon = 0;

bool breachNow = false, alarmNow = false;
bool overActive = false, tamperActive = false;
uint32_t overStart = 0, tamperStart = 0;
bool powerGapPending = false, triggerRecord = false;
uint32_t lastRecordAt = 0;

uint32_t upSeq = 0, upOffset = 0, lastUpload = 0;
uint32_t lastAnchor = 0, lastAnchorSeq = 0;
uint32_t lastWifi = 0, lastMqtt = 0;
bool sntpStarted = false, rtcFromNtpDone = false;
int ventState = -1, fanState = -1;
uint32_t lastUnoStatus = 0; bool unoWarned = false;
uint32_t clockCheckedAt = 0; bool clockChecked = false;   // last time the DS3231 was compared with Wi-Fi time
uint32_t confirmNewLogUntil = 0;
char linkBuf[64]; int linkLen = 0;
bool fanCmd = false, buzCmd = false;       // dashboard buttons: manual fan / buzzer (false = automatic)

// forward declarations
void sendToUno();
void updateAlarm();
void startNewLog();

// ============================ small helpers ============================
uint8_t bcd2dec(uint8_t v) { return (v >> 4) * 10 + (v & 0x0F); }
uint8_t dec2bcd(uint8_t v) { return ((v / 10) << 4) | (v % 10); }
bool i2cPresent(uint8_t a) { Wire.beginTransmission(a); return Wire.endTransmission() == 0; }

uint32_t toUnix(int y, int m, int d, int hh, int mi, int ss) {      // UTC calendar -> Unix seconds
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
uint8_t xorSum(const char* s) { uint8_t x = 0; while (*s) x ^= (uint8_t)*s++; return x; }

int splitCsv(char* s, char** f, int maxf) {                          // in-place split on commas
  int n = 0; if (maxf < 1) return 0; f[n++] = s;
  for (char* p = s; *p; p++) if (*p == ',' && n < maxf) { *p = 0; f[n++] = p + 1; }
  return n;
}

// ============================ DS3231 clock ============================
bool rtcRead(uint32_t &t, bool &lostPower) {
  if (!i2cPresent(RTC_ADDR)) return false;
  Wire.beginTransmission(RTC_ADDR); Wire.write(0x00);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(RTC_ADDR, (uint8_t)7) != 7) return false;
  uint8_t ss = bcd2dec(Wire.read() & 0x7F), mi = bcd2dec(Wire.read()), hh = bcd2dec(Wire.read() & 0x3F);
  Wire.read();
  uint8_t dd = bcd2dec(Wire.read()), mo = bcd2dec(Wire.read() & 0x1F), yy = bcd2dec(Wire.read());
  Wire.beginTransmission(RTC_ADDR); Wire.write(0x0F); Wire.endTransmission(false);
  Wire.requestFrom(RTC_ADDR, (uint8_t)1);
  lostPower = Wire.read() & 0x80;
  if (2000 + yy < 2024 || 2000 + yy > 2040 || mo < 1 || mo > 12 || dd < 1 || dd > 31 || hh > 23 || mi > 59 || ss > 59) { lostPower = true; return false; }
  t = toUnix(2000 + yy, mo, dd, hh, mi, ss);
  return true;
}
void rtcWrite(uint32_t t) {
  int y, m, d, hh, mi, ss; fromUnix(t, y, m, d, hh, mi, ss);
  Wire.beginTransmission(RTC_ADDR); Wire.write(0x00);
  Wire.write(dec2bcd(ss)); Wire.write(dec2bcd(mi)); Wire.write(dec2bcd(hh)); Wire.write(1);
  Wire.write(dec2bcd(d)); Wire.write(dec2bcd(m)); Wire.write(dec2bcd(y % 100));
  Wire.endTransmission();
  Wire.beginTransmission(RTC_ADDR); Wire.write(0x0F); Wire.write(0x00); Wire.endTransmission();   // clear lost-power flag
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
uint32_t nowUnix() {                                   // UTC seconds from the DS3231 (fallback: Wi-Fi time)
  uint32_t t; bool lost;
  if (rtcRead(t, lost)) return t;
  time_t st = time(nullptr);
  return st > 1700000000 ? (uint32_t)st : 0;
}


// Sets the DS3231 to real UTC (Wi-Fi time) when it is more than 2 s off, in either direction.
// If the clock was AHEAD and the log already holds later times, that log can no longer pass the
// "time never goes backwards" check, so it is archived (old_01.csv ...) and a new log is started.
void applyRealTime(time_t st) {
  if ((int64_t)st < 1704067200LL || (int64_t)st > 2208988800LL) return;   // only trust 2024..2040
  uint32_t cur = 0; bool lost = false;
  bool ok = rtcRead(cur, lost);
  bool same = ok && cur <= (uint32_t)st + 2 && (uint32_t)st <= cur + 2;
  clockChecked = true; clockCheckedAt = millis();
  if (!same) {
    long diff = ok ? (long)cur - (long)st : 0;
    rtcWrite((uint32_t)st);
    uint32_t back = 0;
    if (!rtcRead(back, lost) || back > (uint32_t)st + 5 || (uint32_t)st > back + 5)
      Serial.println("WARNING: the DS3231 did not keep the new time. Check its SDA/SCL/3.3V/GND wires.");
    if (ok) Serial.printf("Clock corrected to real UTC (it was %ld s %s).\n", diff < 0 ? -diff : diff, diff > 0 ? "ahead" : "behind");
    else Serial.println("Clock set from Wi-Fi time (UTC)");
  }
  if (seq > 0 && lastTime > (uint32_t)st + 5) {            // the log already holds times from the future
    Serial.println("The log holds later times than real UTC: archiving it and starting a new log.");
    startNewLog();
  }
}

// ============================ hash chain (mbedTLS HMAC-SHA256) ============================
int hexVal(char c) { if (c >= '0' && c <= '9') return c - '0'; if (c >= 'a' && c <= 'f') return c - 'a' + 10; if (c >= 'A' && c <= 'F') return c - 'A' + 10; return -1; }
void loadKey() {
  bool ok = strlen(HMAC_KEY_HEX) == 64;
  for (int i = 0; ok && i < 32; i++) {
    int h = hexVal(HMAC_KEY_HEX[2 * i]), l = hexVal(HMAC_KEY_HEX[2 * i + 1]);
    if (h < 0 || l < 0) ok = false; else hmacKey[i] = (uint8_t)(h * 16 + l);
  }
  if (!ok) {
    Serial.println("ERROR: HMAC_KEY_HEX must be exactly 64 hex characters. Using the test key.");
    for (int i = 0; i < 32; i++) hmacKey[i] = (uint8_t)i;
  } else if (strcmp(HMAC_KEY_HEX, "000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f") == 0) {
    Serial.println("WARNING: the TEST secret key is in use. Change HMAC_KEY_HEX before the demo.");
  }
}
// hmac = HMAC-SHA256(key, previousHashText + lineText), written as 64 lowercase hex characters.
// lineText = the record WITHOUT the final hmac field and without a line ending.
void hmacHex(const char* prevHex, const char* line, char* out65) {
  uint8_t d[32];
  mbedtls_md_context_t ctx;
  mbedtls_md_init(&ctx);
  mbedtls_md_setup(&ctx, mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), 1);
  mbedtls_md_hmac_starts(&ctx, hmacKey, 32);
  mbedtls_md_hmac_update(&ctx, (const unsigned char*)prevHex, strlen(prevHex));
  mbedtls_md_hmac_update(&ctx, (const unsigned char*)line, strlen(line));
  mbedtls_md_hmac_finish(&ctx, d);
  mbedtls_md_free(&ctx);
  static const char* hx = "0123456789abcdef";
  for (int i = 0; i < 32; i++) { out65[2 * i] = hx[d[i] >> 4]; out65[2 * i + 1] = hx[d[i] & 15]; }
  out65[64] = 0;
}
void resetChain() { memset(lastHash, '0', 64); lastHash[64] = 0; seq = 0; lastTime = 0; }

// ============================ SD card log ============================
bool sdStart() {
  sdReady = SD.begin(PIN_SD_CS);
  return sdReady;
}
bool parseRecord(char* line, uint32_t &s, uint32_t &t, double &la, double &lo, char* hash65) {
  char* f[12];
  int n = splitCsv(line, f, 12);
  if (n != 12 || strlen(f[11]) != 64) return false;
  s = strtoul(f[0], NULL, 10); t = strtoul(f[1], NULL, 10);
  la = atof(f[8]); lo = atof(f[9]);
  memcpy(hash65, f[11], 64); hash65[64] = 0;
  return s > 0;
}
// Read the end of log.csv to continue numbering and the chain after a restart.
void recoverFromLog() {
  resetChain();
  File f = SD.open("/log.csv");
  if (!f) return;
  uint32_t sz = f.size();
  if (sz == 0) { f.close(); return; }
  uint32_t start = sz > 1500 ? sz - 1500 : 0;
  f.seek(start);
  static char buf[1501];
  int n = f.read((uint8_t*)buf, 1500);
  f.close();
  if (n <= 0) return;
  buf[n] = 0;
  bool endsNl = buf[n - 1] == '\n';
  if (!endsNl) needNl = true;                                  // power cut in the middle of a line: close it first
  int end = endsNl ? n - 1 : n;                                // buf[end] is the end of the line being examined
  while (end > 0) {
    int s = end - 1;
    while (s >= 0 && buf[s] != '\n') s--;
    if (s < 0 && start > 0) break;                             // line starts before our window: give up
    s++;
    char tmp[200];
    int len = end - s; if (len <= 0 || len >= (int)sizeof(tmp)) { end = s - 1; continue; }
    memcpy(tmp, buf + s, len); tmp[len] = 0;
    uint32_t rs, rt; double la, lo; char h[65];
    if (parseRecord(tmp, rs, rt, la, lo, h)) {
      seq = rs; lastTime = rt; memcpy(lastHash, h, 65);
      if (la != 0 || lo != 0) { lastLat = la; lastLon = lo; }
      return;
    }
    end = s - 1;
  }
}
bool appendLine(const char* line) {
  if (!sdReady) return false;
  File f = SD.open("/log.csv", FILE_APPEND);
  if (!f) { sdReady = false; return false; }
  if (needNl) { f.print("\n"); needNl = false; }
  size_t n = f.print(line);
  f.print("\n");
  f.close();                                                    // close = flushed to the card
  return n == strlen(line);
}
void saveUploaded() {
  if (!sdReady) return;
  File f = SD.open("/uploaded.txt", FILE_WRITE);
  if (!f) return;
  f.print(upSeq); f.print("\n");
  f.close();
}
void loadUploaded() {
  upSeq = 0;
  File f = SD.open("/uploaded.txt");
  if (!f) return;
  char b[16]; int n = f.readBytes(b, sizeof(b) - 1); f.close();
  if (n > 0) { b[n] = 0; upSeq = strtoul(b, NULL, 10); }
  if (upSeq > seq) upSeq = seq;
}
uint32_t findOffsetAfter(uint32_t target) {                     // file offset of the first record with seq > target
  File f = SD.open("/log.csv");
  if (!f) return 0;
  f.setTimeout(50);
  char b[220];
  while (f.available()) {
    uint32_t pos = f.position();
    int n = f.readBytesUntil('\n', b, sizeof(b) - 1); b[n] = 0;
    if (strtoul(b, NULL, 10) > target) { f.close(); return pos; }
  }
  uint32_t end = f.size(); f.close(); return end;
}

// ============================ sensors ============================
bool validT(float c) { return c > -100 && c < 125 && c != 85.0; }
float readProbe(const uint8_t* addr, int idx) {
  bool set = false; for (int i = 0; i < 8; i++) if (addr[i]) set = true;
  return set ? ds.getTempC(addr) : ds.getTempCByIndex(idx);
}
void printProbeAddresses() {
  for (int i = 0; i < ds.getDeviceCount(); i++) {
    DeviceAddress a; if (!ds.getAddress(a, i)) continue;
    Serial.printf("  probe %d: {", i);
    for (int k = 0; k < 8; k++) Serial.printf("0x%02X%s", a[k], k < 7 ? ", " : "");
    Serial.println("}");
  }
}
bool mpuInit() {
  if (!i2cPresent(MPU_ADDR)) return false;
  Wire.beginTransmission(MPU_ADDR); Wire.write(0x6B); Wire.write(0x00); Wire.endTransmission();   // wake
  Wire.beginTransmission(MPU_ADDR); Wire.write(0x1C); Wire.write(0x10); Wire.endTransmission();   // +-8 g
  return true;
}
void mpuSample() {                      // ~100 times a second; keeps the largest total acceleration since the last record
  uint32_t now = millis();
  if (!mpuOk) { if (now - lastMpuTry > 10000) { lastMpuTry = now; mpuOk = mpuInit(); } return; }
  if (now - lastMpu < 10) return;
  lastMpu = now;
  if ((int32_t)(now - shockQuiet) < 0) return;            // ignore the tail of a shock that was just recorded
  Wire.beginTransmission(MPU_ADDR); Wire.write(0x3B);
  if (Wire.endTransmission(false) != 0) return;
  if (Wire.requestFrom(MPU_ADDR, (uint8_t)6) != 6) return;
  int16_t ax = (Wire.read() << 8) | Wire.read(), ay = (Wire.read() << 8) | Wire.read(), az = (Wire.read() << 8) | Wire.read();
  float x = ax / 4096.0, y = ay / 4096.0, z = az / 4096.0;
  float g = sqrt(x * x + y * y + z * z);
  if (g > shockMax) shockMax = g;
  if (g >= SHOCK_G && !shockTrig) { shockTrig = true; triggerRecord = true; }
}
void dsTick() {                          // DS18B20 every 5 s, without waiting
  uint32_t now = millis();
  if (!dsWaiting) {
    if (now - lastDsTick >= UNO_MS) { lastDsTick = now; ds.requestTemperatures(); dsReqAt = now; dsWaiting = true; }
  } else if (now - dsReqAt >= 800) {
    dsWaiting = false;
    float c = readProbe(CARGO_ADDR, 0), o = dhtOut.readTemperature();   // NaN if the DHT11 fails
    cargoT = validT(c) ? c : BAD_T;
    outsideT = validT(o) ? o : BAD_T;
    sendToUno();
  }
}

// ============================ Uno link ============================
void sendToUno() {
  char body[48], out[64];
  snprintf(body, sizeof(body), "T,%.1f,%.1f,%d", cargoT, outsideT, alarmNow ? 1 : 0);
  snprintf(out, sizeof(out), "%s*%02X", body, xorSum(body));
  Serial1.println(out);
  snprintf(body, sizeof(body), "M,%d,%d", fanCmd ? 1 : 0, buzCmd ? 1 : 0);      // dashboard buttons, repeated every 5 s
  snprintf(out, sizeof(out), "%s*%02X", body, xorSum(body));
  Serial1.println(out);
}
void updateAlarm() {
  bool a = breachNow || lidOpen;
  if (a != alarmNow) { alarmNow = a; sendToUno(); }
}
bool checkStar(char* s) {               // checks "*HH" and cuts it off. false = bad or missing checksum
  char* star = strrchr(s, '*');
  if (!star || strlen(star + 1) != 2) return false;
  int h = hexVal(star[1]), l = hexVal(star[2]);
  if (h < 0 || l < 0) return false;
  uint8_t x = 0; for (char* p = s; p < star; p++) x ^= (uint8_t)*p;
  if (x != (uint8_t)(h * 16 + l)) return false;
  *star = 0; return true;
}
void handleUnoLine(char* s) {            // "S,vent,fan*HH"
  if (!checkStar(s)) return;
  if (s[0] != 'S' || s[1] != ',') return;
  int v = atoi(s + 2); const char* c = strchr(s + 2, ','); if (!c) return;
  int fn = atoi(c + 1);
  lastUnoStatus = millis();
  if (v != ventState || fn != fanState) {
    ventState = v; fanState = fn;
    Serial.printf("Uno: vent %s, fan %s\n", v ? "OPEN" : "closed", fn ? "ON" : "off");
    if (mqtt.connected()) { char j[48]; snprintf(j, sizeof(j), "{\"vent\":%d,\"fan\":%d}", v, fn); mqtt.publish("v1/devices/me/telemetry", j); }
  }
}
void unoLinkTick() {                       // tells you when the Uno stops answering (level converter / wires)
  uint32_t now = millis();
  bool silent = now > 30000UL && now - lastUnoStatus > 30000UL;
  if (silent && !unoWarned) { unoWarned = true; ventState = fanState = -1; Serial.println("WARNING: no reply from the Uno for 30 s. Check the level converter, GND and the two link wires."); }
  if (!silent && unoWarned) { unoWarned = false; Serial.println("Uno link OK again."); }
}
void linkRx() {
  while (Serial1.available()) {
    char c = Serial1.read();
    if (c == '\n') { linkBuf[linkLen] = 0; if (linkLen) handleUnoLine(linkBuf); linkLen = 0; }
    else if (c != '\r') { if (linkLen < (int)sizeof(linkBuf) - 1) linkBuf[linkLen++] = c; else linkLen = 0; }
  }
}

// ============================ lid (reed switch) ============================
void lidTick() {
  static uint32_t last = 0; static int prev = -1; static uint8_t same = 0;
  uint32_t now = millis();
  if (now - last < 20) return;
  last = now;
  int raw = digitalRead(PIN_REED);                 // HIGH = magnet away = lid open
  if (raw == prev) { if (same < 250) same++; } else { prev = raw; same = 1; }
  if (same >= 3) {                                 // three matching readings in a row
    bool open = (raw == HIGH);
    if (open != lidOpen) {
      lidOpen = open;
      if (open) lidOpenedSince = true;
      triggerRecord = true;                        // log the change straight away
      Serial.println(open ? "LID OPEN" : "Lid closed");
      updateAlarm();
    }
  }
}

// ============================ dashboard buttons (ThingsBoard RPC) ============================
void logEvent(const char* text) {                      // every manual action is kept on the card, outside the hash chain
  if (!sdReady) return;
  File f = SD.open("/events.csv", FILE_APPEND);
  if (!f) return;
  char b[96]; snprintf(b, sizeof(b), "%lu,%s\n", (unsigned long)nowUnix(), text);
  f.print(b);
  f.close();
}
void publishCmdState() {
  if (!mqtt.connected()) return;
  char j[48]; snprintf(j, sizeof(j), "{\"fanCmd\":%d,\"buzzerCmd\":%d}", fanCmd ? 1 : 0, buzCmd ? 1 : 0);
  mqtt.publish("v1/devices/me/telemetry", j);
}
void cmdStateTick() {                                  // repeat the button state every 30 s so the dashboard never shows it as stale
  static uint32_t last = 0;
  uint32_t now = millis();
  if (!mqtt.connected() || now - last < 30000UL) return;
  last = now;
  publishCmdState();
}
void setManual(bool isFan, bool v, const char* src) {
  bool &cmd = isFan ? fanCmd : buzCmd;
  if (cmd == v) return;
  cmd = v;
  char what[40]; snprintf(what, sizeof(what), "%s %s (%s)", isFan ? "fan" : "buzzer", v ? "ON" : "off", src);
  Serial.printf("MANUAL: %s%s\n", what, unoWarned ? "   WARNING: the Uno is not answering" : "");
  logEvent(what);
  sendToUno();                                          // the Uno reacts at once, it does not wait for the next 5 s message
  publishCmdState();
}
bool rpcMethod(const char* msg, char* out, size_t n) {          // "method":"setFan"
  const char* p = strstr(msg, "\"method\""); if (!p) return false;
  p = strchr(p + 8, ':'); if (!p) return false;
  p++; while (*p == ' ') p++;
  if (*p != '"') return false;
  p++; size_t i = 0;
  while (*p && *p != '"' && i < n - 1) out[i++] = *p++;
  out[i] = 0;
  return *p == '"';
}
bool rpcBool(const char* msg, bool &v) {                        // "params": true / false / 1 / 0 / "on" / "off" / {"value": true}
  const char* p = strstr(msg, "\"params\""); if (!p) return false;
  p = strchr(p + 8, ':'); if (!p) return false;
  p++; while (*p == ' ') p++;
  if (*p == '{') {
    const char* q = strstr(p, "\"value\""); if (!q) return false;
    q = strchr(q + 7, ':'); if (!q) return false;
    p = q + 1; while (*p == ' ') p++;
  }
  if (*p == '"') p++;
  if (strncasecmp(p, "true", 4) == 0 || *p == '1' || strncasecmp(p, "on", 2) == 0) { v = true; return true; }
  if (strncasecmp(p, "false", 5) == 0 || *p == '0' || strncasecmp(p, "off", 3) == 0) { v = false; return true; }
  return false;
}
void rpcReply(const char* id, const char* json) {               // two-way RPC: the widget waits for this answer
  char topic[64]; snprintf(topic, sizeof(topic), "v1/devices/me/rpc/response/%s", id);
  mqtt.publish(topic, json);
}
void onMqttMessage(char* topic, uint8_t* payload, unsigned int len) {
  static const char PRE[] = "v1/devices/me/rpc/request/";
  if (strncmp(topic, PRE, sizeof(PRE) - 1) != 0) return;
  char id[32]; strncpy(id, topic + sizeof(PRE) - 1, sizeof(id) - 1); id[sizeof(id) - 1] = 0;   // copy first: publishing reuses the library's buffer
  if (!id[0]) return;
  char msg[200];
  if (len >= sizeof(msg)) { Serial.println("RPC: message too long, ignored"); rpcReply(id, "{\"error\":\"too long\"}"); return; }
  memcpy(msg, payload, len); msg[len] = 0;
  char method[24];
  if (!rpcMethod(msg, method, sizeof(method))) { Serial.println("RPC: no method name, ignored"); rpcReply(id, "{\"error\":\"no method\"}"); return; }
  bool isFan = strcmp(method, "setFan") == 0 || strcmp(method, "getFan") == 0;
  bool isBuz = strcmp(method, "setBuzzer") == 0 || strcmp(method, "getBuzzer") == 0;
  if (!isFan && !isBuz) {
    Serial.printf("RPC: unknown method '%s'. In the widget settings use setFan/getFan or setBuzzer/getBuzzer.\n", method);
    rpcReply(id, "{\"error\":\"unknown method\"}"); return;
  }
  if (method[0] == 's') {
    bool v;
    if (!rpcBool(msg, v)) { Serial.printf("RPC: %s needs true or false\n", method); rpcReply(id, "{\"error\":\"params must be true or false\"}"); return; }
    setManual(isFan, v, "dashboard");
  }
  rpcReply(id, (isFan ? fanCmd : buzCmd) ? "true" : "false");   // set and get both answer with the current state
}

// ============================ cloud ============================
bool publishLine(const char* line) {              // one CSV record -> one JSON message with its own timestamp
  if (!mqtt.connected()) return false;
  char buf[220]; strncpy(buf, line, sizeof(buf) - 1); buf[sizeof(buf) - 1] = 0;
  char* f[12];
  if (splitCsv(buf, f, 12) != 12) return false;
  static const char* K[12] = {"seq", "time", "cargoT", "outsideT", "insideT", "humidity", "shock", "lid", "lat", "lon", "flags", "hmac"};
  char j[560]; int n = 0;
  n += snprintf(j + n, sizeof(j) - n, "{");
  uint32_t t = strtoul(f[1], NULL, 10);
  bool wrap = (t > 1704067200UL && t < 2208988800UL);          // with a good record time: {"ts":..,"values":{..}}; without: plain keys (server time)
  if (wrap) n += snprintf(j + n, sizeof(j) - n, "\"ts\":%lu000,\"values\":{", (unsigned long)t);
  bool first = true;
  bool noPos = strcmp(f[8], "0.00000") == 0 && strcmp(f[9], "0.00000") == 0;
  for (int i = 0; i < 12; i++) {
    if (i >= 2 && i <= 4 && strcmp(f[i], "-99.9") == 0) continue;     // failed sensor: leave the chart empty
    if (i == 5 && strcmp(f[i], "-1") == 0) continue;
    if ((i == 8 || i == 9) && noPos) continue;
    if (i == 11) n += snprintf(j + n, sizeof(j) - n, "%s\"%s\":\"%s\"", first ? "" : ",", K[i], f[i]);
    else         n += snprintf(j + n, sizeof(j) - n, "%s\"%s\":%s", first ? "" : ",", K[i], f[i]);
    first = false;
    if (n >= (int)sizeof(j) - 8) return false;
  }
  snprintf(j + n, sizeof(j) - n, wrap ? "}}" : "}");
  return mqtt.publish("v1/devices/me/telemetry", j);
}
void uploadTick() {                                // send records not yet uploaded, oldest first, 10 at a time
  uint32_t now = millis();
  if (!sdReady || !mqtt.connected() || upSeq >= seq) return;
  if (now - lastUpload < 600) return;
  lastUpload = now;
  File f = SD.open("/log.csv");
  if (!f) return;
  f.setTimeout(50);
  if (!f.seek(upOffset)) { f.close(); return; }
  char b[220]; int sent = 0; bool changed = false;
  while (sent < 10 && f.available()) {
    int n = f.readBytesUntil('\n', b, sizeof(b) - 1); b[n] = 0;
    uint32_t after = f.position();
    uint32_t s = strtoul(b, NULL, 10);
    if (s == 0) { upOffset = after; continue; }               // skip damaged line
    if (s <= upSeq) { upOffset = after; continue; }
    if (!publishLine(b)) break;                                // not sent: try again later
    upSeq = s; upOffset = after; sent++; changed = true;
    mqtt.loop();
  }
  f.close();
  if (changed) saveUploaded();
}
void anchorTick() {
  uint32_t now = millis();
  if (!mqtt.connected() || seq == 0 || now - lastAnchor < ANCHOR_MS) return;
  if (seq == lastAnchorSeq) { lastAnchor = now; return; }
  char j[160];
  snprintf(j, sizeof(j), "{\"anchorSeq\":%lu,\"anchorHash\":\"%s\"}", (unsigned long)seq, lastHash);
  if (mqtt.publish("v1/devices/me/telemetry", j)) { lastAnchor = now; lastAnchorSeq = seq; Serial.println("Anchor sent"); }
}
void onMqttConnected() {
  Serial.println("MQTT: connected");
  upSeq = upSeq > 3 ? upSeq - 3 : 0;               // re-send the last few records (same timestamp = overwritten, no duplicates)
  if (sdReady) upOffset = findOffsetAfter(upSeq); else upOffset = 0;
  ventState = fanState = -1;
  if (mqtt.subscribe("v1/devices/me/rpc/request/+")) Serial.println("Dashboard buttons ready (RPC: setFan, setBuzzer)");
  else Serial.println("WARNING: could not subscribe to RPC, the dashboard buttons will not work");
  publishCmdState();
}
void netLoop() {
  if (!WIFI_ON) return;
  uint32_t now = millis();
  if (WiFi.status() != WL_CONNECTED) {
    if (!lastWifi || now - lastWifi >= 15000) { lastWifi = now; Serial.println("WiFi: connecting..."); WiFi.mode(WIFI_STA); WiFi.begin(WIFI_SSID, WIFI_PASS); }
    return;
  }
  if (!sntpStarted) { sntpStarted = true; configTime(0, 0, "pool.ntp.org", "time.google.com"); }
  time_t st = time(nullptr);
  if (st < 1700000000) return;                      // TLS needs the right date: wait for the Wi-Fi time
  if (!rtcFromNtpDone) { rtcFromNtpDone = true; applyRealTime(st); }
  if (mqtt.connected()) { mqtt.loop(); return; }
  if (lastMqtt && now - lastMqtt < 30000) return;   // retry every 30 s
  lastMqtt = now;
  Serial.printf("MQTT: connecting to %s:%d ...\n", TB_HOST, TB_PORT);
  if (mqtt.connect("crate01-esp32", TB_TOKEN, NULL)) onMqttConnected();
  else {
    char err[100] = ""; net.lastError(err, sizeof(err));
    Serial.printf("MQTT: failed, state=%d, TLS: %s\n", mqtt.state(), err);
  }
}

// ============================ one record ============================
void makeRecord() {
  uint32_t now = millis();
  if (WIFI_ON && WiFi.status() == WL_CONNECTED) {      // never stamp a record with a clock that disagrees with Wi-Fi time
    time_t st = time(nullptr);
    if (st > 1700000000) applyRealTime(st);
  }
  float t = dht.readTemperature(), h = dht.readHumidity();
  insideT = isnan(t) ? BAD_T : t;
  humidity = isnan(h) ? -1 : h;

  bool fix = gps.location.isValid() && gps.location.age() < 120000;
  if (fix) { lastLat = gps.location.lat(); lastLon = gps.location.lng(); }

  int flags = 0;
  bool cargoOk = cargoT > -90;
  if (cargoOk && cargoT > CARGO_LIMIT) { if (!overActive) { overActive = true; overStart = now; } } else overActive = false;
  breachNow = overActive && (now - overStart >= BREACH_MS);
  if (breachNow) flags |= 1;
  if (lidOpen || lidOpenedSince) flags |= 2;
  if (shockMax >= SHOCK_G) flags |= 4;
  if (cargoOk && insideT > -90 && (insideT - cargoT) >= TAMPER_DELTA) { if (!tamperActive) { tamperActive = true; tamperStart = now; } } else tamperActive = false;
  if (tamperActive && now - tamperStart >= TAMPER_MS) flags |= 8;
  if (!fix) flags |= 16;
  if (powerGapPending) { flags |= 32; powerGapPending = false; }

  uint32_t tUnix = nowUnix();
  if (tUnix < lastTime) tUnix = lastTime;               // the log never goes back in time (a 1-5 s clock correction)
  char body[170], hash[65], line[250];
  snprintf(body, sizeof(body), "%lu,%lu,%.1f,%.1f,%.1f,%.0f,%.1f,%d,%.5f,%.5f,%d",
           (unsigned long)(seq + 1), (unsigned long)tUnix, cargoT, outsideT, insideT, humidity, shockMax,
           lidOpen ? 1 : 0, lastLat, lastLon, flags);
  hmacHex(lastHash, body, hash);
  snprintf(line, sizeof(line), "%s,%s", body, hash);

  bool saved = appendLine(line);
  seq++; lastTime = tUnix; memcpy(lastHash, hash, 65);       // the chain moves on even if the card failed
  lastRecordAt = now;
  int ry, rm, rd, rh, rmi, rs; fromUnix(tUnix, ry, rm, rd, rh, rmi, rs);
  Serial.printf("REC %04d-%02d-%02d %02d:%02d:%02d UTC | %s%s\n", ry, rm, rd, rh, rmi, rs, line, saved ? "" : "   (NOT saved: SD problem)");
  if (!saved && mqtt.connected() && publishLine(line)) upSeq = seq;   // no card: at least send it live

  if (flags & 4) shockQuiet = now + 300;
  shockMax = 0; shockTrig = false; lidOpenedSince = false; triggerRecord = false;
  updateAlarm();
}
void recordTick() {
  uint32_t now = millis();
  bool due = (now - lastRecordAt >= READ_MS);
  bool early = triggerRecord && (now - lastRecordAt >= 2000);       // lid change or shock: record at once
  if (due || early) makeRecord();
}

// ============================ serial commands ============================
void printStatus() {
  uint32_t t = nowUnix(); int y, m, d, hh, mi, ss; fromUnix(t, y, m, d, hh, mi, ss);
  Serial.printf("\nSTATUS %04d-%02d-%02d %02d:%02d:%02d UTC | seq %lu | uploaded %lu | SD %s | Wi-Fi %s | MQTT %s\n",
                y, m, d, hh, mi, ss, (unsigned long)seq, (unsigned long)upSeq, sdReady ? "ok" : "MISSING",
                WIFI_ON ? (WiFi.status() == WL_CONNECTED ? "up" : "down") : "off", mqtt.connected() ? "up" : "down");
  if (clockChecked) Serial.printf("  Clock: checked against Wi-Fi time %lu s ago\n", (unsigned long)((millis() - clockCheckedAt) / 1000UL));
  else Serial.println("  Clock: NOT checked against Wi-Fi time (DS3231 only; connect the hotspot to verify it)");
  Serial.printf("  cargo %.1f  outside %.1f  inside %.1f  hum %.0f  lid %s  shockMax %.2f  GPS %s  Uno: vent %d fan %d\n",
                cargoT, outsideT, insideT, humidity, lidOpen ? "OPEN" : "shut", shockMax,
                (gps.location.isValid() ? "fix" : "no fix"), ventState, fanState);
  Serial.printf("  Dashboard buttons: fan %s, buzzer %s (off = automatic)\n", fanCmd ? "ON" : "off", buzCmd ? "ON" : "off");
}
void startNewLog() {                                   // the old log is KEPT as /old_01.csv, /old_02.csv ... never overwritten
  if (!sdReady) { Serial.println("No SD card."); return; }
  char name[16] = "";
  if (SD.exists("/log.csv")) {
    for (int i = 1; i <= 99; i++) { snprintf(name, sizeof(name), "/old_%02d.csv", i); if (!SD.exists(name)) break; }
    if (SD.exists(name)) SD.remove(name);                // all 99 used: reuse the last slot
    SD.rename("/log.csv", name);
  }
  SD.remove("/uploaded.txt");
  resetChain(); upSeq = 0; upOffset = 0; needNl = false; lastAnchorSeq = 0; powerGapPending = false;
  Serial.printf("New log started (old one kept as %s). Next record is number 1.\n", name[0] ? name + 1 : "-");
}
void serialCmds() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == 's') printStatus();
    else if (c == 'N') { confirmNewLogUntil = millis() + 10000UL; Serial.println("Archive the current log and start a new one? Type Y within 10 s."); }
    else if (c == 'Y') { if ((int32_t)(confirmNewLogUntil - millis()) > 0 && confirmNewLogUntil) { confirmNewLogUntil = 0; startNewLog(); } }
    else if (c == 'u') { time_t st = time(nullptr); if (st > 1700000000) { applyRealTime(st); Serial.println("Clock checked against Wi-Fi time."); } else Serial.println("No Wi-Fi time yet: wait until the hotspot is connected."); }
    else if (c == 'f') setManual(true, !fanCmd, "serial");
    else if (c == 'b') setManual(false, !buzCmd, "serial");
    else if (c == 'V') {      // test vector: compare with Python (see the end of this file)
      char h[65], z[65]; memset(z, '0', 64); z[64] = 0;
      hmacHex(z, "1,1794830400,4.2,3.1,4.8,88,1.1,0,25.20480,55.27080,0", h);
      Serial.printf("HMAC test vector (key from HMAC_KEY_HEX, previous hash = 64 zeros):\n  %s\n", h);
    }
  }
}

// ============================ setup / loop ============================
void bootNetworkAndClock() {                        // runs once, every wait has a time limit
  uint32_t r = 0; bool lost = false;
  bool rtcOk = rtcRead(r, lost);
  bool rtcThere = rtcOk || i2cPresent(RTC_ADDR);
  if (!rtcThere) Serial.println("DS3231 NOT FOUND at 0x68: check SDA 25, SCL 14, 3.3V, GND (times will be 0 until it works)");
  bool gotWifiTime = false;
  if (WIFI_ON) {
    WiFi.mode(WIFI_STA); WiFi.begin(WIFI_SSID, WIFI_PASS); lastWifi = millis();
    uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 10000) delay(200);
    if (WiFi.status() != WL_CONNECTED) Serial.println("Wi-Fi not connected yet (will keep trying in the background)");
    else {
      sntpStarted = true; configTime(0, 0, "pool.ntp.org", "time.google.com");
      t0 = millis();
      while (time(nullptr) < 1700000000 && millis() - t0 < 8000) delay(200);
      time_t st = time(nullptr);
      if (st >= 1700000000) { rtcFromNtpDone = true; applyRealTime(st); gotWifiTime = true; }
    }
  }
  if (!rtcOk && rtcThere && !gotWifiTime) {         // no valid clock and no Wi-Fi time: compile time, fixed later by Wi-Fi time
    Serial.println("Clock lost power or not set: using compile time (UTC) until Wi-Fi time arrives");
    rtcWrite(compileTimeUtc());
  }
}

void setup() {
  Serial.begin(115200);
  delay(1200);
  Serial.println("\n=== Cold-Chain Crate ESP32 firmware ===");
  Serial.println(DEMO_MODE ? "DEMO MODE: short timers" : "NORMAL MODE");
  pinMode(PIN_REED, INPUT_PULLUP);
  Wire.begin(PIN_SDA, PIN_SCL); Wire.setClock(100000);
  loadKey();
  resetChain();

  if (sdStart()) { recoverFromLog(); loadUploaded(); Serial.printf("SD ok. Continuing after record %lu\n", (unsigned long)seq); }
  else Serial.println("SD NOT FOUND: check the card (FAT32) and wiring. Records will not be saved until it works.");

  if (seq > 0 && lastTime > 2208988800UL) { Serial.println("The log ends with an impossible date (after 2040): archiving it and starting a new log."); startNewLog(); }

  ds.begin(); ds.setWaitForConversion(false);
  Serial.printf("DS18B20 probes found: %d\n", ds.getDeviceCount()); printProbeAddresses();
  dht.begin(); dhtOut.begin();
  mpuOk = mpuInit(); Serial.println(mpuOk ? "MPU6050 ok" : "MPU6050 NOT found at 0x69");
  Serial2.setRxBufferSize(1024);
  Serial2.begin(9600, SERIAL_8N1, PIN_GPS_RX, PIN_GPS_TX);
  Serial1.begin(9600, SERIAL_8N1, PIN_LINK_RX, PIN_LINK_TX);
  lidOpen = digitalRead(PIN_REED) == HIGH;

  if (USE_CERT) net.setCACert(ROOT_CA); else net.setInsecure();
  mqtt.setServer(TB_HOST, TB_PORT);
  mqtt.setBufferSize(1024);
  mqtt.setSocketTimeout(5);
  mqtt.setCallback(onMqttMessage);

  bootNetworkAndClock();

  uint32_t now = nowUnix();                          // power-gap check against the last record
  if (seq > 0 && lastTime > 0 && now > lastTime + 3UL * (READ_MS / 1000UL)) {
    powerGapPending = true;
    Serial.printf("Power gap of %lu s since the last record: flag 32 goes on the next record\n", (unsigned long)(now - lastTime));
  }
  lastRecordAt = millis() + 7000UL - READ_MS;        // first record about 7 s after start
  lastDsTick = millis() - UNO_MS + 500;
  updateAlarm();
  Serial.println("Running. Commands: s status, V hash test, N then Y new log, u check clock, f fan button, b buzzer button");
}

void loop() {
  while (Serial2.available()) gps.encode(Serial2.read());
  mpuSample();
  lidTick();
  dsTick();
  linkRx();
  unoLinkTick();
  netLoop();
  recordTick();
  uploadTick();
  anchorTick();
  cmdStateTick();
  serialCmds();
  if (!sdReady && millis() - lastSdTry > 30000) { lastSdTry = millis(); if (sdStart()) { Serial.println("SD is back"); needNl = true; loadUploaded(); } }
}

// ---- Cross-check with Python (run on your laptop; the two results must be identical) ----
//   import hmac, hashlib
//   key  = bytes.fromhex("000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f")
//   line = "1,1794830400,4.2,3.1,4.8,88,1.1,0,25.20480,55.27080,0"
//   print(hmac.new(key, ("0"*64 + line).encode(), hashlib.sha256).hexdigest())
