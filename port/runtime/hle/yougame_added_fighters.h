// A mod's added fighters (ACE, Akaneia, Terminal: character ids past 25) in a YouGame Friends room.
//
// Rooms carries fighters 0-25 only (validMuFrame, kCharMax) and refuses a frame with any other key, so a seat
// whose player picked an added fighter sends the room a stand-in pick (kStandIn, costume 0, the player's team).
// The real fighter and costume then go from that player's game to every other game of the match over the match's
// own connection (NP_MSG_MU_FIGHTERS, slippi_net.h), once the room froze the match. Every game puts them into the
// match it builds from the frozen setup (apply), and the setup hash covers the block it writes, so two games that
// disagree refuse the match instead of playing two. A game that never sends the message (a build without
// MU_BUILD_CAPS5_ADDED_FIGHTERS) is refused whenever any seat plays an added fighter: never a silent stand-in.
//
// The message: 'M' 'U' 'F', version, the sender's port, the match key (inputs_hash of the frozen setup: its match
// id), a count, then per seat: the setup port, the real fighter, its costume, and the stand-in pick that seat holds
// in the frozen setup (fighter, colour, team). A game sends one for every match, with no seats when its players
// picked standard fighters, so every other game knows it has all of them before it builds the match.
// Plain checks, no host state: the same setup and messages give the same match on every machine.
#pragma once
#include "yougame_lobby_setup.h"
#include <cstddef>
#include <cstdint>
#include <string>

namespace yougame::added_fighters {

inline constexpr int kStandIn = 0;            // the stand-in fighter in the room's frame (any 0-25 would do)
inline constexpr uint8_t kVersion = 1;
inline constexpr int kSeatsMax = 2;           // a machine's own seats: its player and a second local seat
inline constexpr int kCostumeMax = 0x3F;
inline constexpr size_t kHeader = 3 + 1 + 1 + 8 + 1;
inline constexpr size_t kSeatBytes = 6;
inline constexpr size_t kWireMax = kHeader + kSeatsMax * kSeatBytes;

struct Seat {
  uint8_t port = 0, ch = 0, costume = 0;
  lobby::Pick stand_in;                       // what the frozen setup holds for this seat
};
struct Message {
  uint8_t sender = 0;
  uint64_t key = 0;
  int count = 0;
  Seat seat[kSeatsMax];
};

inline bool added(int ch) { return ch > lobby::kCharMax && ch <= 0xFE; }

// What goes to the room for a pick on the select: the pick itself for a standard fighter, the stand-in for an
// added one (its team kept).
inline lobby::Pick room_pick(int ch, int color, int team) {
  if (!added(ch)) return {ch, color, team};
  return {kStandIn, 0, team};
}

inline size_t encode(const Message& m, unsigned char* out, size_t capacity) {
  if (m.count < 0 || m.count > kSeatsMax) return 0;
  const size_t size = kHeader + (size_t)m.count * kSeatBytes;
  if (!out || capacity < size) return 0;
  out[0] = 'M'; out[1] = 'U'; out[2] = 'F'; out[3] = kVersion; out[4] = m.sender;
  for (int i = 0; i < 8; ++i) out[5 + i] = (unsigned char)(m.key >> (56 - 8 * i));
  out[13] = (unsigned char)m.count;
  for (int i = 0; i < m.count; ++i) {
    unsigned char* s = out + kHeader + (size_t)i * kSeatBytes;
    const Seat& x = m.seat[i];
    s[0] = x.port; s[1] = x.ch; s[2] = x.costume;
    s[3] = (unsigned char)x.stand_in.ch; s[4] = (unsigned char)x.stand_in.color; s[5] = (unsigned char)x.stand_in.team;
  }
  return size;
}

// Exactly one message of this version: anything shorter, longer, out of range or naming a seat twice is refused.
inline bool decode(const unsigned char* b, size_t size, Message* out) {
  if (!b || !out || size < kHeader || b[0] != 'M' || b[1] != 'U' || b[2] != 'F' || b[3] != kVersion) return false;
  const int count = b[13];
  if (count > kSeatsMax || size != kHeader + (size_t)count * kSeatBytes) return false;
  Message m;
  m.sender = b[4];
  for (int i = 0; i < 8; ++i) m.key = (m.key << 8) | b[5 + i];
  m.count = count;
  for (int i = 0; i < count; ++i) {
    const unsigned char* s = b + kHeader + (size_t)i * kSeatBytes;
    Seat& x = m.seat[i];
    x.port = s[0]; x.ch = s[1]; x.costume = s[2];
    x.stand_in = {s[3], s[4], s[5]};
    if (x.port >= lobby::kSeatsMax || !added(x.ch) || x.costume > kCostumeMax || x.stand_in.ch != kStandIn ||
        x.stand_in.color != 0 || x.stand_in.team < 0 || x.stand_in.team > lobby::kTeamMax) return false;
    for (int j = 0; j < i; ++j) if (m.seat[j].port == x.port) return false;
  }
  *out = m;
  return true;
}

// The match a message is for: the frozen setup's own key (its match id), as the setup hash's inputs.
inline uint64_t key(const lobby::Plan& p) { return lobby::inputs_hash(p); }

// Puts one game's message into `played` (a copy of the frozen setup). The message must be for this match, come
// from the port its sender plays (`sender_port`, bound to the connection it arrived on), and name only seats that
// machine plays, each holding exactly the stand-in it names. False (with *why for the log) refuses the match.
inline bool apply(const Message& m, int sender_port, lobby::Plan* played, std::string* why) {
  const auto fail = [&](const char* w) { if (why) *why = w; return false; };
  if (!played || !played->ok) return fail("no setup");
  if (m.key != key(*played)) return fail("another match");
  if (m.sender != sender_port || sender_port < 0 || sender_port >= played->ports) return fail("sender port");
  const lobby::PortSpec& owner = played->port[(size_t)sender_port];
  if (owner.kind != lobby::Kind::Human || owner.local_index != 0) return fail("sender seat");
  for (int i = 0; i < m.count; ++i) {
    const Seat& x = m.seat[i];
    if (x.port >= played->ports) return fail("seat port");
    lobby::PortSpec& seat = played->port[x.port];
    if (seat.kind != lobby::Kind::Human || seat.connection_id != owner.connection_id) return fail("not the sender's seat");
    if (seat.pick != x.stand_in) return fail("the room holds another pick");
    seat.pick.ch = x.ch;
    seat.pick.color = x.costume;
  }
  return true;
}

}  // namespace yougame::added_fighters
