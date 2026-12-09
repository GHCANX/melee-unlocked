// Stage Builder custom stage transfer between two Melee Unlocked games (NP_MSG_MU_SB_STAGE, slippi_net.h).
// SPDX-License-Identifier: GPL-3.0-or-later
//
// A game that picked a custom stage for an online match gives its host the stage's stage.json (the game's
// sb_online.c, through MU_SB_STAGE_COMMAND). A game that does not have that stage asks its peers for it by the first
// 8 bytes of the stage's hash; a peer's host answers from what its game offered, or with "none". Only stage.json
// travels (at most kMaxBytes): no file names, no paths, no other files. The receiving game checks the hash and
// parses the stage before it writes anything, always to a path it makes itself.
//
// Wire (after the message id): 'S' 'B' version kind key[8], then for kData: u32 length (big-endian) and the bytes.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace sb_stage {

constexpr uint8_t kVersion = 1;
constexpr uint8_t kRequest = 1;   // "send me the stage with this key"
constexpr uint8_t kData = 2;      // the stage
constexpr uint8_t kNone = 3;      // "I have no stage with this key"
constexpr size_t kKeyBytes = 8;
constexpr size_t kMaxBytes = 32000;   // the game's SB_IMPORT_MAX_JSON
constexpr size_t kHeader = 4 + kKeyBytes;

// The game's side (slippi_command, private to Melee Unlocked; D0-D8 are Slippi's, D9 the lobby's). First payload
// byte: kOp*. A host without it answers "unknown command", which the game reads as "no transfer here".
constexpr uint8_t kCommand = 0xDA;
constexpr uint8_t kOpProbe = 0;       // reply: kVersion
constexpr uint8_t kOpOfferBegin = 1;  // key[8] total u32 (0: offer nothing)
constexpr uint8_t kOpOfferPart = 2;   // offset u32, bytes (at most kChunk); the offer stands once all arrived
constexpr uint8_t kOpFetch = 3;       // key[8]; reply: 0 asked, 3 no peer takes them
constexpr uint8_t kOpStatus = 4;      // reply: state (0 waiting, 1 here, 2 refused, 3 nobody), total u32
constexpr uint8_t kOpRead = 5;        // offset u32; reply: up to kChunk bytes
constexpr size_t kChunk = 1024;

struct Message {
  uint8_t kind = 0;
  uint8_t key[kKeyBytes] = {};
  std::vector<uint8_t> bytes;   // kData only
};

inline std::vector<uint8_t> encode(uint8_t kind, const uint8_t key[kKeyBytes], const uint8_t* bytes = nullptr,
                                   size_t size = 0) {
  std::vector<uint8_t> out = {'S', 'B', kVersion, kind};
  out.insert(out.end(), key, key + kKeyBytes);
  if (kind == kData) {
    out.push_back((uint8_t)(size >> 24));
    out.push_back((uint8_t)(size >> 16));
    out.push_back((uint8_t)(size >> 8));
    out.push_back((uint8_t)size);
    out.insert(out.end(), bytes, bytes + size);
  }
  return out;
}

// False for anything malformed: another version, an unknown kind, a length that does not match, too big.
inline bool decode(const uint8_t* p, size_t n, Message* m) {
  if (!p || !m || n < kHeader || p[0] != 'S' || p[1] != 'B' || p[2] != kVersion) return false;
  m->kind = p[3];
  std::memcpy(m->key, p + 4, kKeyBytes);
  m->bytes.clear();
  if (m->kind == kRequest || m->kind == kNone) return n == kHeader;
  if (m->kind != kData || n < kHeader + 4) return false;
  const size_t len = (size_t)p[kHeader] << 24 | (size_t)p[kHeader + 1] << 16 | (size_t)p[kHeader + 2] << 8 |
                     p[kHeader + 3];
  if (len == 0 || len > kMaxBytes || n != kHeader + 4 + len) return false;
  m->bytes.assign(p + kHeader + 4, p + n);
  return true;
}

}  // namespace sb_stage
