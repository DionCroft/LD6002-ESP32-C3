#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace ld6002 {

constexpr size_t kHeaderSize = 8;
constexpr size_t kMaxFrameSize = 1024;
constexpr uint8_t kStartByte = 0x01;

enum FrameType : uint16_t {
  Targets = 0x0A04,
  Phase = 0x0A13,
  BreathRate = 0x0A14,
  HeartRate = 0x0A15,
  Range = 0x0A16,
  Track = 0x0A17,
  Presence = 0x0F09,
};

inline uint16_t readBE16(const uint8_t *bytes) {
  return (static_cast<uint16_t>(bytes[0]) << 8) | bytes[1];
}

inline uint32_t readLE32(const uint8_t *bytes) {
  return static_cast<uint32_t>(bytes[0]) |
         (static_cast<uint32_t>(bytes[1]) << 8) |
         (static_cast<uint32_t>(bytes[2]) << 16) |
         (static_cast<uint32_t>(bytes[3]) << 24);
}

inline int32_t readSignedLE32(const uint8_t *bytes) {
  const uint32_t bits = readLE32(bytes);
  int32_t value;
  memcpy(&value, &bits, sizeof(value));
  return value;
}

inline float readFloatLE(const uint8_t *bytes) {
  static_assert(sizeof(float) == sizeof(uint32_t), "LD6002 uses binary32 floats");
  const uint32_t bits = readLE32(bytes);
  float value;
  memcpy(&value, &bits, sizeof(value));
  return value;
}

struct Frame {
  uint16_t id;
  uint16_t type;
  uint16_t length;
  const uint8_t *wire;
  size_t wireSize;

  const uint8_t *payload() const { return wire + kHeaderSize; }
};

class FrameReader {
 public:
  using Handler = void (*)(const Frame &);

  explicit FrameReader(Handler handler) : handler_(handler) {}

  void push(uint8_t byte) {
    if (used_ == 0 && byte != kStartByte) {
      return;
    }
    buffer_[used_++] = byte;
    parse();
  }

  void expirePartialFrame() {
    // A truncated frame can hide later frames already in the buffer.
    while (used_ > 0) {
      ++errors_;
      discard(1);
      parse();
    }
  }

  void reset() {
    used_ = 0;
    accepted_ = 0;
    errors_ = 0;
  }

  uint32_t accepted() const { return accepted_; }
  uint32_t errors() const { return errors_; }

 private:
  static uint8_t checksum(const uint8_t *bytes, size_t length) {
    uint8_t result = 0xFF;
    for (size_t i = 0; i < length; ++i) {
      result ^= bytes[i];
    }
    return result;
  }

  void discard(size_t length) {
    used_ -= length;
    if (used_ > 0) {
      memmove(buffer_, buffer_ + length, used_);
    }
  }

  void parse() {
    while (used_ > 0) {
      const auto *start = static_cast<const uint8_t *>(memchr(buffer_, kStartByte, used_));
      if (start == nullptr) {
        used_ = 0;
        return;
      }
      discard(static_cast<size_t>(start - buffer_));
      if (used_ < kHeaderSize) {
        return;
      }

      const uint16_t length = readBE16(buffer_ + 3);
      // TinyFrame omits the payload checksum for an empty payload.
      const size_t wireSize = kHeaderSize + length + (length != 0);
      if (wireSize > kMaxFrameSize ||
          checksum(buffer_, kHeaderSize - 1) != buffer_[kHeaderSize - 1]) {
        ++errors_;
        discard(1);
        continue;
      }
      if (used_ < wireSize) {
        return;
      }
      if (length != 0 && checksum(buffer_ + kHeaderSize, length) != buffer_[wireSize - 1]) {
        ++errors_;
        discard(1);
        continue;
      }

      ++accepted_;
      // The frame bytes remain valid for the duration of this call.
      handler_({readBE16(buffer_ + 1), readBE16(buffer_ + 5), length, buffer_, wireSize});
      discard(wireSize);
    }
  }

  Handler handler_;
  uint8_t buffer_[kMaxFrameSize];
  size_t used_ = 0;
  uint32_t accepted_ = 0;
  uint32_t errors_ = 0;
};

}  // namespace ld6002
