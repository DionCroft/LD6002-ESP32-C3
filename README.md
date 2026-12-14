# HLK-LD6002 on an ESP32-C3 Super Mini

This Arduino sketch receives the LD6002 vital-sign firmware's UART0 reports and streams decoded CSV to the computer over the C3's USB port. A second mode prints the original bytes of checksum-valid TinyFrame packets, including message types the sketch does not decode. The original Arduino library is not required.

## Wire the bare radar module

Keep power off while wiring. The pin numbers below refer to the LD6002's **eight-pin connector**. Identify the pins by their labels if you have a carrier or breakout.

| LD6002 | Connect to |
| --- | --- |
| Pin 1, 3V3 | External regulated **3.3 V** supply rated for **at least 1 A** |
| Pin 2, GND | Supply GND and Super Mini GND |
| Pin 3, P19 / BOOT1 | GND through a **2 kΩ pull-down**, in place before powering the radar |
| Pin 7, TX0 | Super Mini **GPIO4** (UART1 RX) |
| Pin 8, RX0 | Leave open for this receive-only sketch. GPIO5 is assigned as UART1 TX if you later need a return connection. |

Use 3.3 V UART logic and short wires. Leave the Super Mini powered by USB and use the separate 3.3 V rail for the bare radar. Hi-Link specifies 3.2–3.4 V at the module with at most 50 mV ripple and shows 100 nF plus 4.7 µF local decoupling. Use the carrier's own power input specification if you have the Hi-Link kit. The original Arduino example's suggestion that 5 V may be an option does not apply to the bare module. [Hi-Link hardware specifications](https://r0.hlktech.com/download/HLK-LD6002/1/HLK-LD6002-%E5%91%BC%E5%90%B8%E5%BF%83%E7%8E%87%E6%A3%80%E6%B5%8B%E9%9B%B7%E8%BE%BE%E6%A8%A1%E7%BB%84%E8%A7%84%E6%A0%BC%E4%B9%A6V1.1%20.pdf#page=6)

## Upload and check for data

1. Install **esp32 by Espressif Systems** in Arduino IDE Boards Manager. Add the [Espressif board package index](https://espressif.github.io/arduino-esp32/package_esp32_index.json) to **Additional Boards Manager URLs** if the package is missing. [Espressif installation guide](https://docs.espressif.com/projects/arduino-esp32/en/latest/installing.html)
2. Open `LD6002_C3.ino` from the extracted `LD6002_C3` folder. Select **ESP32C3 Dev Module**, set **USB CDC On Boot → Enabled**, select the C3's COM port, and upload.
3. Open Serial Monitor at **115200** and send `?` for the command list and CSV header. The radar UART uses **1,382,400 baud, 8N1** after reset. Send `2` to listen at **115200, 8N1** if `valid_frames` stays at zero. Both speeds are listed in Hi-Link's published materials. [Hi-Link product page](https://www.hlktech.com/Goods-337.html) · [Hi-Link specifications v1.1](https://r0.hlktech.com/download/HLK-LD6002/1/HLK-LD6002-%E5%91%BC%E5%90%B8%E5%BF%83%E7%8E%87%E6%A3%80%E6%B5%8B%E9%9B%B7%E8%BE%BE%E6%A8%A1%E7%BB%84%E8%A7%84%E6%A0%BC%E4%B9%A6V1.1%20.pdf#page=6)
4. For a vital-sign check, keep one person still with their chest facing the module at about **0.4–1.5 m**. Allow about a minute for rate estimates. [Hi-Link product page](https://www.hlktech.com/Goods-337.html)

| Send to the C3 | Action |
| --- | --- |
| `d` | Decoded CSV, the default |
| `x` | Frame ID, type, payload length and full UART frame in hex |
| `s` | UART byte and valid-frame counts, rejected frame candidates and dropped USB rows |
| `1` / `2` | Switch the C3 receiver to 1,382,400 / 115,200 baud and clear counters |
| `?` | Commands and CSV header |

The commands go to the C3 over USB. They leave the radar's firmware and settings untouched. The C3 prints a status line about every five seconds when no valid frames arrive. If `rx_bytes` stays at zero, check power, the BOOT1 pull-down, common ground and TX0 → GPIO4. If bytes arrive without valid frames, try the other radar baud. To make 115200 persistent, change `kDefaultRadarBaud` and re-upload.

## What comes out of UART

In decoded mode, rows use `rx_ms,frame_id,type,event,v1,v2,v3,v4,v5`. The receive time is the C3's `millis()` when it reads that batch of UART bytes. Use the frame ID and event name to associate records and ignore lines starting with `#` when importing the CSV. The radar may emit only a subset of these packet types.

| Frame | Event | Values in order |
| --- | --- | --- |
| `0x0A13` | `phase` | Total phase, breathing phase, heart phase as three little-endian floats. The protocol does not specify the phase unit or calibration. |
| `0x0A14` | `breaths_per_min` | Module's breathing-rate estimate |
| `0x0A15` | `beats_per_min` | Module's heart-rate estimate |
| `0x0A16` | `range` | Validity flag, then distance in cm when the flag is 1. A zero flag leaves distance blank. |
| `0x0A17` | `track_m` | Tracked target X, Y, Z in metres, if emitted |
| `0x0F09` | `presence` | 0 or 1, if emitted |
| `0x0A04` | `target_count`, then `target` per record | Target count. Each target row carries X, Y, Z in metres, a Doppler index, and a cluster ID. Hi-Link specifies Z is zero for this report. The index has no documented conversion to m/s here. |
| Other types | `unknown_type` | Payload length in bytes. Use `x` to see the original bytes. Hi-Link v1.3 mentions `0x0A08` as point-cloud output without defining its layout in the LD6002 table. |

The attached English protocol defines phase, rates and distance. Hi-Link's later v1.3 protocol adds presence and position messages. Both manuals contain example length fields that disagree with their payload tables. The sketch uses the on-wire length and checks it against the documented field sizes. Hi-Link's decoding examples corroborate the field order and the eight-byte range payload. [Hi-Link v1.3 protocol, §§4–5](https://h.hlktech.com/download/HLK-LD6002/1/HLK-LD6002-%E5%91%BC%E5%90%B8%E5%BF%83%E7%8E%87%E6%A3%80%E6%B5%8B%E9%9B%B7%E8%BE%BE%E6%A8%A1%E7%BB%84%E9%80%9A%E4%BF%A1%E5%8D%8F%E8%AE%AEV1.3.pdf#page=13) · [Hi-Link decoding examples](https://h.hlktech.com/download/HLK-LD6002/1/6002%E8%A7%A3%E6%9E%90%E5%8F%82%E8%80%83.pdf)

The phase streams are processed waveforms from the radar and are the lowest-level vital-sign measurements documented here. The public protocol exposes no raw RF ADC/IQ samples, per-chirp samples, FFT bins, calibrated return amplitude, RSSI or SNR. It also exposes no measured path loss, supply voltage or supply current. The hardware specification lists nominal TX power, which is a fixed specification. Any free-space loss computed from distance and frequency would be a model, with the target's reflection still unknown. [Hi-Link product page](https://www.hlktech.com/Goods-337.html) · [Hi-Link v1.3 protocol](https://h.hlktech.com/download/HLK-LD6002/1/HLK-LD6002-%E5%91%BC%E5%90%B8%E5%BF%83%E7%8E%87%E6%A3%80%E6%B5%8B%E9%9B%B7%E8%BE%BE%E6%A8%A1%E7%BB%84%E9%80%9A%E4%BF%A1%E5%8D%8F%E8%AE%AEV1.3.pdf)

Hex mode logs complete, checksum-valid packets up to 1,024 bytes. It filters invalid frames and can drop rows if the USB host falls behind. For a continuous byte-for-byte capture including malformed frames, use a logic analyzer or a 3.3 V USB-UART adapter that supports the radar's baud.

## Verification

The sketch compiled for ESP32C3 Dev Module with USB CDC enabled using Arduino-ESP32 3.3.7. Frame replay checked Hi-Link's sample payloads, invalid checksums, truncated frames and hex output. Physical radar and USB wiring still need a bench test.

The original Arduino ZIP is [phuongnamzz/HLK-LD6002](https://github.com/phuongnamzz/HLK-LD6002). Its MIT license is included.
