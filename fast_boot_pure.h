#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

static constexpr uint32_t FAST_BOOT_MAGIC = 0x50344642u; // "P4FB"
static constexpr uint16_t FAST_BOOT_FORMAT_VERSION = 1u;

struct FastBootHeaderPure {
  uint32_t magic;
  uint16_t formatVersion;
  uint16_t structSize;
  uint32_t fwHash;
  uint32_t crc32;
};

static inline uint32_t fastBootCrc32Pure(const uint8_t *data, size_t len) {
  if (!data && len > 0) return 0u;
  uint32_t crc = 0xFFFFFFFFu;
  for (size_t i = 0; i < len; ++i) {
    crc ^= data[i];
    for (uint8_t bit = 0; bit < 8; ++bit) {
      const uint32_t mask = (uint32_t)(-(int32_t)(crc & 1u));
      crc = (crc >> 1) ^ (0xEDB88320u & mask);
    }
  }
  return ~crc;
}

static inline uint32_t fastBootFwVersionHashPure(const char *fwVersion) {
  uint32_t hash = 2166136261u;
  if (!fwVersion) return hash;
  for (size_t i = 0; fwVersion[i] != '\0'; ++i) {
    hash ^= (uint8_t)fwVersion[i];
    hash *= 16777619u;
  }
  return hash;
}

static inline bool fastBootHeaderValidPure(const FastBootHeaderPure &hdr,
                                           size_t actualStructSize,
                                           uint32_t expectedFwHash,
                                           uint32_t actualPayloadCrc) {
  if (hdr.magic != FAST_BOOT_MAGIC) return false;
  if (hdr.formatVersion != FAST_BOOT_FORMAT_VERSION) return false;
  if ((size_t)hdr.structSize != actualStructSize) return false;
  if (hdr.fwHash != expectedFwHash) return false;
  if (hdr.crc32 != actualPayloadCrc) return false;
  return true;
}

static inline bool fastBootPayloadBoundsValidPure(
    uint8_t lightingBrakeMode,
    uint8_t ulcBlindMode,
    uint8_t ulcOffHighwayMode,
    uint8_t r79ApDelaySeconds,
    uint8_t r79ApMode) {
  if (lightingBrakeMode > 2u) return false;
  if (ulcBlindMode != 0xFFu && ulcBlindMode > 2u) return false;
  if (ulcOffHighwayMode != 0xFFu && ulcOffHighwayMode > 1u) return false;
  if (r79ApMode > 1u) return false;
  if (r79ApDelaySeconds < 2u || r79ApDelaySeconds > 10u) return false;
  return true;
}
