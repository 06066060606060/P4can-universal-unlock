#include <cassert>
#include <cstdint>
#include <cstring>
#include <cstdio>

#include "../fast_boot_pure.h"

struct TestFastBootBlob {
  FastBootHeaderPure header;
  uint8_t profile;
  uint8_t topology;
  uint8_t turn;
  uint8_t brakeMode;
  uint8_t ulcBlind;
  uint8_t ulcOff;
  uint8_t r79Delay;
  uint8_t r79Mode;
  uint32_t extraValue;
};

static uint32_t computePayloadCrc(const TestFastBootBlob &blob) {
  const uint8_t *base = reinterpret_cast<const uint8_t *>(&blob);
  const size_t off = sizeof(FastBootHeaderPure);
  return fastBootCrc32Pure(base + off, sizeof(TestFastBootBlob) - off);
}

int main() {
  const uint32_t fwHash = fastBootFwVersionHashPure("v3.35.3");
  assert(fwHash != fastBootFwVersionHashPure("v3.35.2"));
  assert(fwHash == fastBootFwVersionHashPure("v3.35.3"));

  // Valid round-trip
  TestFastBootBlob blob = {};
  blob.profile = 1;
  blob.topology = 1;
  blob.turn = 1;
  blob.brakeMode = 2;
  blob.ulcBlind = 1;
  blob.ulcOff = 0;
  blob.r79Delay = 5;
  blob.r79Mode = 1;
  blob.extraValue = 0x12345678u;

  blob.header.magic = FAST_BOOT_MAGIC;
  blob.header.formatVersion = FAST_BOOT_FORMAT_VERSION;
  blob.header.structSize = (uint16_t)sizeof(TestFastBootBlob);
  blob.header.fwHash = fwHash;
  blob.header.crc32 = computePayloadCrc(blob);

  assert(fastBootHeaderValidPure(blob.header, sizeof(TestFastBootBlob), fwHash,
                                 computePayloadCrc(blob)));
  assert(fastBootPayloadBoundsValidPure(blob.brakeMode, blob.ulcBlind,
                                        blob.ulcOff, blob.r79Delay,
                                        blob.r79Mode));

  // Single-bit payload corruption must fail CRC
  TestFastBootBlob corrupted = blob;
  corrupted.extraValue ^= 1u;
  assert(!fastBootHeaderValidPure(corrupted.header, sizeof(TestFastBootBlob),
                                  fwHash, computePayloadCrc(corrupted)));

  // Magic mismatch must fail
  TestFastBootBlob badMagic = blob;
  badMagic.header.magic ^= 0x10u;
  assert(!fastBootHeaderValidPure(badMagic.header, sizeof(TestFastBootBlob),
                                  fwHash, computePayloadCrc(badMagic)));

  // Format version mismatch must fail
  TestFastBootBlob badVer = blob;
  badVer.header.formatVersion = FAST_BOOT_FORMAT_VERSION + 1u;
  assert(!fastBootHeaderValidPure(badVer.header, sizeof(TestFastBootBlob),
                                  fwHash, computePayloadCrc(badVer)));

  // Struct size mismatch must fail
  assert(!fastBootHeaderValidPure(blob.header, sizeof(TestFastBootBlob) + 4u,
                                  fwHash, computePayloadCrc(blob)));

  // Firmware version upgrade must invalidate snapshot
  assert(!fastBootHeaderValidPure(blob.header, sizeof(TestFastBootBlob),
                                  fastBootFwVersionHashPure("v3.35.4"),
                                  computePayloadCrc(blob)));

  // Bounds validation checks
  assert(fastBootPayloadBoundsValidPure(0u, 0xFFu, 0xFFu, 2u, 0u));
  assert(!fastBootPayloadBoundsValidPure(3u, 0u, 0u, 2u, 0u));
  assert(!fastBootPayloadBoundsValidPure(0u, 3u, 0u, 2u, 0u));
  assert(!fastBootPayloadBoundsValidPure(0u, 0u, 2u, 2u, 0u));
  assert(!fastBootPayloadBoundsValidPure(0u, 0u, 0u, 1u, 0u));
  assert(!fastBootPayloadBoundsValidPure(0u, 0u, 0u, 11u, 0u));
  assert(!fastBootPayloadBoundsValidPure(0u, 0u, 0u, 2u, 2u));

  std::printf("PASS: fast_boot_pure unit tests\n");
  return 0;
}
