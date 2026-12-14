#include <Arduino.h>
#include <inttypes.h>
#include "LD6002Frame.h"

#if !CONFIG_IDF_TARGET_ESP32C3
#error "Select ESP32C3 Dev Module or an ESP32-C3 Super Mini board."
#endif
#if !ARDUINO_USB_CDC_ON_BOOT
#error "Enable USB CDC On Boot in the Tools menu."
#endif

constexpr int kRadarRxPin = 4;
constexpr int kRadarTxPin = 5;
constexpr uint32_t kDefaultRadarBaud = 1382400;
constexpr uint32_t kPartialFrameTimeoutMs = 100;
constexpr uint32_t kStatusIntervalMs = 5000;

void handleFrame(const ld6002::Frame &frame);
ld6002::FrameReader reader(handleFrame);
uint32_t radarBaud = kDefaultRadarBaud;
uint32_t receivedBytes = 0;
uint32_t droppedUsbRows = 0;
uint32_t lastRxMs = 0;
uint32_t lastStatusMs = 0;
uint32_t previousFrameCount = 0;
bool hexOutput = false;

void writeRow(const char *row, size_t size) {
  if (!Serial || Serial.availableForWrite() < static_cast<int>(size) ||
      Serial.write(row, size) != size) {
    ++droppedUsbRows;
  }
}

void printEvent(const ld6002::Frame &frame, const char *kind, const char *values) {
  char row[200];
  const int length = snprintf(row, sizeof(row), "%" PRIu32 ",%u,0x%04X,%s,%s\n",
                              lastRxMs, unsigned(frame.id), unsigned(frame.type), kind, values);
  if (length > 0 && length < int(sizeof(row))) {
    writeRow(row, static_cast<size_t>(length));
  }
}

void printHex(const ld6002::Frame &frame) {
  static constexpr char digits[] = "0123456789ABCDEF";
  static char row[48 + 2 * ld6002::kMaxFrameSize];
  size_t pos = snprintf(row, sizeof(row), "%" PRIu32 ",%u,0x%04X,%u,",
                        lastRxMs, unsigned(frame.id), unsigned(frame.type), unsigned(frame.length));
  for (size_t i = 0; i < frame.wireSize; ++i) {
    const uint8_t byte = frame.wire[i];
    row[pos++] = digits[byte >> 4];
    row[pos++] = digits[byte & 0x0F];
  }
  row[pos++] = '\n';
  writeRow(row, pos);
}

void handleFrame(const ld6002::Frame &frame) {
  using namespace ld6002;
  if (hexOutput) {
    printHex(frame);
    return;
  }

  const uint8_t *data = frame.payload();
  char values[140];
  switch (frame.type) {
    case Phase:
    case Track:
      if (frame.length != 12) break;
      snprintf(values, sizeof(values), "%.9g,%.9g,%.9g,,",
               readFloatLE(data), readFloatLE(data + 4), readFloatLE(data + 8));
      printEvent(frame, frame.type == Phase ? "phase" : "track_m", values);
      return;
    case BreathRate:
    case HeartRate:
      if (frame.length != 4) break;
      snprintf(values, sizeof(values), "%.9g,,,,", readFloatLE(data));
      printEvent(frame, frame.type == BreathRate ? "breaths_per_min" : "beats_per_min", values);
      return;
    case Range: {
      if (frame.length != 8) break;
      const uint32_t flag = readLE32(data);
      if (flag == 1) {
        snprintf(values, sizeof(values), "%" PRIu32 ",%.9g,,,", flag, readFloatLE(data + 4));
      } else {
        snprintf(values, sizeof(values), "%" PRIu32 ",,,,", flag);
      }
      printEvent(frame, "range", values);
      return;
    }
    case Presence:
      if (frame.length != 2 || data[1] != 0 || data[0] > 1) break;
      printEvent(frame, "presence", data[0] == 1 ? "1,,,," : "0,,,,");
      return;
    case Targets: {
      constexpr size_t kTargetSize = 20;
      if (frame.length < 4) break;
      const uint32_t count = readLE32(data);
      const size_t recordBytes = frame.length - 4;
      if (recordBytes % kTargetSize != 0 || count != recordBytes / kTargetSize) break;
      snprintf(values, sizeof(values), "%" PRIu32 ",,,,", count);
      printEvent(frame, "target_count", values);
      for (size_t i = 0; i < count; ++i) {
        const uint8_t *target = data + 4 + i * kTargetSize;
        snprintf(values, sizeof(values), "%.9g,%.9g,%.9g,%" PRId32 ",%" PRId32,
                 readFloatLE(target), readFloatLE(target + 4), readFloatLE(target + 8),
                 readSignedLE32(target + 12), readSignedLE32(target + 16));
        printEvent(frame, "target", values);
      }
      return;
    }
    default:
      snprintf(values, sizeof(values), "%u,,,,", unsigned(frame.length));
      printEvent(frame, "unknown_type", values);
      return;
  }

  snprintf(values, sizeof(values), "%u,,,,", unsigned(frame.length));
  printEvent(frame, "unexpected_payload", values);
}

void startRadar(uint32_t baud) {
  Serial1.end();
  Serial1.setRxBufferSize(4096);
  Serial1.begin(baud, SERIAL_8N1, kRadarRxPin, kRadarTxPin);
  radarBaud = baud;
  reader.reset();
  receivedBytes = 0;
  droppedUsbRows = 0;
  previousFrameCount = 0;
  lastStatusMs = lastRxMs = millis();
}

void printStatus() {
  char row[170];
  const int length = snprintf(row, sizeof(row),
                              "# radar_baud=%" PRIu32 " rx_bytes=%" PRIu32
                              " valid_frames=%" PRIu32 " rejected_candidates=%" PRIu32
                              " dropped_usb_rows=%" PRIu32 "\n",
                              radarBaud, receivedBytes, reader.accepted(), reader.errors(),
                              droppedUsbRows);
  if (length > 0 && length < int(sizeof(row))) {
    writeRow(row, static_cast<size_t>(length));
  }
}

void printHeader() {
  const char *row = hexOutput ? "rx_ms,frame_id,type,payload_bytes,uart_frame_hex\n"
                              : "rx_ms,frame_id,type,event,v1,v2,v3,v4,v5\n";
  writeRow(row, strlen(row));
}

void readUsbCommands() {
  for (int command = Serial.read(); command >= 0; command = Serial.read()) {
    switch (command) {
      case '1': startRadar(1382400); printStatus(); break;
      case '2': startRadar(115200); printStatus(); break;
      case 'd': hexOutput = false; printHeader(); break;
      case 'x': hexOutput = true; printHeader(); break;
      case 's': printStatus(); break;
      case '?':
        Serial.println("# d decoded CSV | x UART frame hex | s status | 1 1382400 | 2 115200");
        printHeader();
        break;
    }
  }
}

void setup() {
  Serial.setTxBufferSize(4096);
  Serial.setTxTimeoutMs(5);
  Serial.begin(115200);
  startRadar(kDefaultRadarBaud);
  if (Serial) {
    printHeader();
  }
}

void loop() {
  readUsbCommands();
  uint8_t input[512];
  const size_t count = Serial1.read(input, sizeof(input));
  const uint32_t now = millis();
  if (now - lastRxMs >= kPartialFrameTimeoutMs) {
    reader.expirePartialFrame();
  }
  if (count != 0) {
    lastRxMs = now;
    receivedBytes += count;
    for (size_t i = 0; i < count; ++i) {
      reader.push(input[i]);
    }
  }
  if (now - lastStatusMs >= kStatusIntervalMs) {
    if (reader.accepted() == previousFrameCount) {
      printStatus();
    }
    previousFrameCount = reader.accepted();
    lastStatusMs = now;
  }
  if (count == 0) {
    delay(1);
  }
}
