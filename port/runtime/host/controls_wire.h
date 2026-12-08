// Tap jump off and tilt stick in a network match: the messages and the one decision every machine
// takes from them. Pure, no host state: the same messages give the same bytes everywhere.
//
// Version 1 carries four player slots and remains the protocol for ordinary matches. Version 2 carries
// the same per-player offers and answers for all six Triples seats. It is selected only after every
// player advertises MU_BUILD_CAPS5_CONTROLS6; a v1 peer never receives a v2 message.
// Every person offers their own choices and answers each other person's latest offer. A requested
// option is used only when every other person says yes; until then, or after one no, all play defaults.
// Offers and answers are sent before the lock-in on the ordered channel. The version-specific decision
// is folded into the setup hash, so peers with different decisions cannot start the same match.
//
// offer:  'M' 'U' 'C' version, kind 0, sender port, offer sequence, bits
// answer: 'M' 'U' 'C' version, kind 1, sender port, about port, offer sequence, 1 yes / 0 no
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../abi/mu_controls.h"
#include "../abi/mu_movement_assists.h"
#include "../abi/mu_setup_hash.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace controls::wire {

constexpr uint8_t kVersion = 1;
constexpr uint8_t kVersion6 = 2;
constexpr uint8_t kRoomVersion = 3, kRoomVersion6 = 4;
inline bool personal(uint8_t version) { return version == kRoomVersion || version == kRoomVersion6; }
constexpr uint8_t kOffer = 0, kAnswer = 1;
constexpr size_t kOfferSize = 8, kAnswerSize = 9;
constexpr int kPorts = 4;       // version 1 ABI
constexpr int kPorts6 = 6;      // version 2 ABI

inline int ports(uint8_t version) { return version == kVersion6 || version == kRoomVersion6 ? kPorts6 : version == kVersion || version == kRoomVersion ? kPorts : 0; }

struct Message {
  uint8_t version = 0;
  uint8_t kind = 0xFF;
  uint8_t sender = 0;   // sender's player port
  uint8_t about = 0;    // answer: whose offer it answers
  uint8_t seq = 0;      // offer sequence (offer: its own; answer: the one answered)
  uint8_t bits = 0;     // offer: MU_CONTROL_* bits, normalized
  bool yes = false;     // answer
  uint8_t movement = 0; // personal offer, independent of match-wide consent
};

inline std::vector<uint8_t> encode_offer(uint8_t version, uint8_t sender, uint8_t seq, unsigned bits, unsigned movement = 0) {
  std::vector<uint8_t> result{'M', 'U', 'C', version, kOffer, sender, seq, (uint8_t)mu_controls_normalize(bits)};
  if (personal(version)) result.push_back((uint8_t)mu_assist_room_offer(movement, MU_ASSIST_MASK, 1));
  return result;
}
inline std::vector<uint8_t> encode_offer(uint8_t sender, uint8_t seq, unsigned bits) {
  return encode_offer(kVersion, sender, seq, bits);
}
inline std::vector<uint8_t> encode_answer(uint8_t version, uint8_t sender, uint8_t about, uint8_t seq, bool yes) {
  return {'M', 'U', 'C', version, kAnswer, sender, about, seq, (uint8_t)(yes ? 1 : 0)};
}
inline std::vector<uint8_t> encode_answer(uint8_t sender, uint8_t about, uint8_t seq, bool yes) {
  return encode_answer(kVersion, sender, about, seq, yes);
}

// Exactly one of the two layouts, a supported version, valid ports, an answer never about its sender,
// and only known bits (unnormalized bits are refused, not repaired). False: nothing is used.
inline bool decode(const uint8_t* data, size_t size, Message* out) {
  if (!data || !out || size < 6 || data[0] != 'M' || data[1] != 'U' || data[2] != 'C') return false;
  const int port_count = ports(data[3]);
  if (!port_count) return false;
  Message m;
  m.version = data[3];
  m.kind = data[4];
  m.sender = data[5];
  if (m.sender >= port_count) return false;
  if (m.kind == kOffer) {
    if (size != kOfferSize + (personal(m.version) ? 1u : 0u)) return false;
    if (personal(m.version)) {
      m.movement = data[8];
      if (!mu_assist_valid_offer(m.movement)) return false;
    }
    m.seq = data[6];
    m.bits = data[7];
    if (m.bits != mu_controls_normalize(m.bits)) return false;
  } else if (m.kind == kAnswer) {
    if (size != kAnswerSize) return false;
    m.about = data[6];
    m.seq = data[7];
    if (m.about >= port_count || m.about == m.sender || data[8] > 1) return false;
    m.yes = data[8] == 1;
  } else {
    return false;
  }
  *out = m;
  return true;
}

// Everything every machine has heard (its own messages included), by player port.
struct State {
  uint8_t version = kVersion;
  bool player[kPorts6] = {};
  bool have_offer[kPorts6] = {};
  uint8_t seq[kPorts6] = {}, bits[kPorts6] = {}, movement[kPorts6] = {};
  unsigned room = 0;
  bool variable_buffer = false;
  bool have_answer[kPorts6][kPorts6] = {};    // [who answered][whose offer]
  uint8_t answer_seq[kPorts6][kPorts6] = {};
  bool yes[kPorts6][kPorts6] = {};
};

inline void apply(State& s, const Message& m) {
  const int port_count = ports(s.version);
  if (!port_count || m.version != s.version || m.sender >= port_count || !s.player[m.sender]) return;
  if (m.kind == kOffer) {
    s.have_offer[m.sender] = true;
    s.seq[m.sender] = m.seq;
    s.bits[m.sender] = m.bits;
    s.movement[m.sender] = m.movement;
  } else if (m.kind == kAnswer && m.about < port_count && s.player[m.about]) {
    s.have_answer[m.sender][m.about] = true;
    s.answer_seq[m.sender][m.about] = m.seq;
    s.yes[m.sender][m.about] = m.yes;
  }
}

inline unsigned consent_bits(const State& s, int port) {
  const unsigned bits = s.bits[port] &
      (MU_CONTROL_TAPJUMP_OFF | MU_CONTROL_TILT_STICK | MU_CONTROL_AUTO_LCANCEL | MU_CONTROL_20XX103);
  return personal(s.version) ? (s.room & MU_ROOM_ALLOW_20XX ? bits & MU_CONTROL_20XX103 : 0u) : bits;
}

inline uint64_t decide_personal(const State& s) {
  const int n = ports(s.version);
  bool requested = false, all_yes = true;
  for (int t = 0; t < n; ++t) {
    if (!s.player[t]) continue;
    if (!s.have_offer[t]) return 0;
    if (!consent_bits(s, t)) continue;
    requested = true;
    for (int p = 0; p < n; ++p)
      if (p != t && s.player[p] &&
          (!s.have_answer[p][t] || s.answer_seq[p][t] != s.seq[t] || !s.yes[p][t])) all_yes = false;
  }
  uint64_t word = 0;
  for (int p = 0; p < n; ++p) {
    if (!s.player[p]) continue;
    unsigned bits = s.bits[p] & ~(MU_CONTROL_20XX103 | MU_CONTROL_AUTO_LCANCEL);
    if (s.room & MU_ROOM_DENY_TILT)
      bits &= ~(MU_CONTROL_TILT_STICK | MU_CONTROL_TILT_DASH_ATTACK | MU_CONTROL_TILT_ITEM_TILT_THROW);
    if (s.room & MU_ROOM_DENY_TAP) bits |= MU_CONTROL_TAPJUMP_OFF | MU_CONTROL_TAPJUMP_LOCKED;
    if (requested && all_yes) bits |= MU_CONTROL_20XX103;
    word = mu_controls_with_slot64(word, p, bits);
  }
  return word;
}

inline unsigned movement_word(const State& s) {
  if (!personal(s.version)) return 0;
  unsigned word = 0;
  for (int p = 0; p < ports(s.version); ++p) {
    if (!s.player[p]) continue;
    if (!s.have_offer[p]) return 0;
    word |= mu_assist_port_bits(mu_assist_room_offer(s.movement[p], s.room, s.variable_buffer), p);
  }
  return word;
}

// The match word (one byte per port): every player's offer when all is agreed, else 0.
inline uint64_t decide(const State& s) {
  if (personal(s.version)) return decide_personal(s);
  const int port_count = ports(s.version);
  if (!port_count) return 0;
  int players = 0;
  bool anything = false;
  for (int p = 0; p < port_count; ++p) {
    if (!s.player[p]) continue;
    ++players;
    if (!s.have_offer[p]) return 0;
    if (s.bits[p]) anything = true;
  }
  if (players < 2 || !anything) return 0;
  for (int t = 0; t < port_count; ++t) {
    if (!s.player[t] || !consent_bits(s, t)) continue;
    for (int p = 0; p < port_count; ++p) {
      if (p == t || !s.player[p]) continue;
      if (!s.have_answer[p][t] || s.answer_seq[p][t] != s.seq[t] || !s.yes[p][t]) return 0;
    }
  }
  uint64_t word = 0;
  for (int p = 0; p < port_count; ++p)
    if (s.player[p]) word = mu_controls_with_slot64(word, p, s.bits[p]);
  return word;
}

inline bool settled(const State& s) {
  const int port_count = ports(s.version);
  if (!port_count) return false;
  for (int p = 0; p < port_count; ++p)
    if (s.player[p] && !s.have_offer[p]) return false;
  for (int t = 0; t < port_count; ++t) {
    if (!s.player[t] || !consent_bits(s, t)) continue;
    for (int p = 0; p < port_count; ++p)
      if (p != t && s.player[p] && (!s.have_answer[p][t] || s.answer_seq[p][t] != s.seq[t])) return false;
  }
  return true;
}

// Version 1 deliberately preserves the old hash byte-for-byte. Version 2 has a distinct tag and folds
// all six slots, so four-port and six-port peers can never silently agree on different layouts.
inline uint64_t fold_inputs(uint64_t inputs, bool exchanging, uint8_t version, uint64_t word) {
  if (!exchanging) return inputs;
  if (version == kVersion) return mu_fnv64_u32(mu_fnv64_bytes(inputs, "mu-controls-1", 13), (uint32_t)word);
  if (version == kVersion6) return mu_fnv64_u64(mu_fnv64_bytes(inputs, "mu-controls-2", 13), word);
  if (personal(version)) return mu_fnv64_u64(mu_fnv64_u32(mu_fnv64_bytes(inputs, "mu-room-controls", 16), version), word);
  return inputs;
}
inline uint64_t fold_inputs(uint64_t inputs, bool exchanging, uint32_t word) {
  return fold_inputs(inputs, exchanging, kVersion, word);
}

}  // namespace controls::wire
