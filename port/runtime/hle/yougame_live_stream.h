// Watching a Friends room's match through YouGame's live match stream ("Watch a live match (native and
// browser)" in sdk.md). The room's slot-0 player publishes the match on its room socket as
// {"t":"rs","b":"<base64>"} messages: a YGRS `file` header, then numbered YGRC chunks. A friend who holds no
// seat in the match asks for a watch ticket for the room's code and opens the room's watch socket, which
// hands over the whole stream so far and then the live bytes.
//
// What the chunks carry is the arena's live feed (arena_feed.h): each chunk payload is one or more feed
// messages, each a u32 little-endian length and the message. The watcher hands every message to the
// arena's watching side (slippi::arena::watch_feed), which writes the live recording and opens the viewer
// window with its picture in picture and warm-up buttons.
//
// No sockets and no locks here: yougame_link.cpp owns both. Tested by tests/yougame_live_stream_test.cpp.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
#include <cstring>
#include <deque>
#include <utility>
#include <string>
#include <vector>

namespace yougame::live_stream {

inline constexpr size_t kChunkHeaderSize = 32;
inline constexpr size_t kChunkPayloadLengthOffset = 20;

// The header's name: its extension is how a watcher tells the format (an arena feed, version 2).
inline constexpr const char* kName = "match.mufeed2";
inline constexpr const char* kSquadName = "match.musquad1";  // never play this as a vanilla match in older viewers
inline constexpr size_t kChunkPayloadMax = 11000;   // the app's netSend is 16 KB a message; base64 grows a third
inline constexpr size_t kStreamMax = 8u << 20;      // the room keeps 8 MiB of a stream
inline constexpr uint64_t kFlushMs = 33;            // two frames: YouGame's own batching (about 250 ms) is the rest of the delay
// sdk.md: at most 60 rs messages and 256 KiB a second, or the room ends the stream. Kept well under.
inline constexpr int kRateMessages = 40;
inline constexpr size_t kRateBytes = 200 * 1024;
inline constexpr uint32_t kMessageMax = 1u << 20;   // one feed message, sanity bound

inline void put32(std::vector<uint8_t>& out, uint32_t v) {
  for (int i = 0; i < 4; ++i) out.push_back((uint8_t)(v >> (8 * i)));
}
inline uint32_t get32(const uint8_t* p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

// YGRS, u32 1, u32 JSON length, the JSON.
inline std::vector<uint8_t> header_unit(const char* name = kName) {
  const std::string json = std::string("{\"format\":\"file\",\"name\":\"") + name + "\",\"first_frame\":0}";
  std::vector<uint8_t> out = {'Y', 'G', 'R', 'S'};
  put32(out, 1);
  put32(out, (uint32_t)json.size());
  out.insert(out.end(), json.begin(), json.end());
  return out;
}
// YGRC, u32 piece, u32 1, u32 0, u32 0, u32 payload length, 8 zero bytes, the payload.
inline void append_chunk(std::vector<uint8_t>& out, uint32_t piece, const uint8_t* payload, size_t size) {
  out.insert(out.end(), {'Y', 'G', 'R', 'C'});
  put32(out, piece); put32(out, 1); put32(out, 0); put32(out, 0); put32(out, (uint32_t)size);
  for (int i = 0; i < 8; ++i) out.push_back(0);
  out.insert(out.end(), payload, payload + size);
}

// ---- publishing ----
// Feed messages in, rs payloads out. The whole game's feed is kept (a header asked again by the room means
// it lost what it had: the header and every chunk go out again from piece 0).
class Publisher {
 public:
  // A new game: a fresh header and the backlog starts empty.
  void begin(bool squad = false) { squad_ = squad; finishing_ = false; backlog_.clear(); pending_.clear(); ready_.clear(); pending_msgs_ = 0; piece_ = 0; need_header_ = true; on_ = true; over_ = false; }
  void stop() { on_ = false; backlog_.clear(); pending_.clear(); ready_.clear(); pending_msgs_ = 0; }
  bool on() const { return on_; }
  // The game ended (its feed's end went in): once everything is out, the publisher goes quiet until the next begin.
  void finish() { finishing_ = true; }
  bool over_limit() const { return over_; }
  // One feed message (arena_feed::Sender's out).
  void message(const uint8_t* data, uint32_t size) {
    if (!on_ || !data || !size || size > kMessageMax) return;
    if (backlog_bytes() + size + 4 > kStreamMax - 64 * 1024) { over_ = true; return; }   // the room would end the stream
    std::vector<uint8_t> m;
    put32(m, size);
    m.insert(m.end(), data, data + size);
    backlog_.push_back(m);
    pending_.insert(pending_.end(), m.begin(), m.end());
    ++pending_msgs_;
  }
  // The room has no header from this player ({"t":"rs_header"}): the header, then everything again.
  void restart() {
    if (!on_) return;
    need_header_ = true;
    piece_ = 0;
    pending_.clear();
    ready_.clear();
    for (const auto& m : backlog_) pending_.insert(pending_.end(), m.begin(), m.end());
    pending_msgs_ = backlog_.size();
  }
  // The rs payloads due now, each one or more whole units (at most about kChunkPayloadMax): the header when one is
  // owed, then the pending messages as numbered chunks of whole messages. Nothing within kFlushMs of the last flush
  // unless `force`; never more than kRateMessages messages or kRateBytes bytes in any second (the rest waits, in order).
  std::vector<std::vector<uint8_t>> due(uint64_t now_ms, bool force = false) {
    std::vector<std::vector<uint8_t>> out;
    if (!on_) return out;
    if (force || need_header_ || now_ms >= last_flush_ + kFlushMs) {
      if (need_header_ || !pending_.empty()) last_flush_ = now_ms;
      if (need_header_) { ready_.push_back(header_unit(squad_ ? kSquadName : kName)); need_header_ = false; }
      size_t at = 0;
      while (at < pending_.size()) {
        size_t end = at;
        while (end + 4 <= pending_.size()) {
          const size_t next = end + 4 + get32(&pending_[end]);
          if (next > pending_.size()) break;
          if (next - at > kChunkPayloadMax && end > at) break;
          end = next;
          if (end - at >= kChunkPayloadMax) break;
        }
        if (end == at) break;   // cannot happen: message() writes whole messages
        std::vector<uint8_t> unit;
        append_chunk(unit, piece_++, pending_.data() + at, end - at);
        ready_.push_back(std::move(unit));
        at = end;
      }
      pending_.clear();
      pending_msgs_ = 0;
    }
    while (!sent_.empty() && sent_.front().first + 1000 <= now_ms) { sent_bytes_ -= sent_.front().second; sent_.pop_front(); }
    while (!ready_.empty()) {
      // units that fit one message together (a header and a small chunk, a backlog's chunks)
      std::vector<uint8_t> msg;
      while (!ready_.empty() && (msg.empty() || msg.size() + ready_.front().size() <= kChunkPayloadMax + 64)) {
        msg.insert(msg.end(), ready_.front().begin(), ready_.front().end());
        ready_.pop_front();
      }
      if ((int)sent_.size() >= kRateMessages || sent_bytes_ + msg.size() > kRateBytes) {
        // over this second's share: back to the front of the line, whole units as they were
        ready_.push_front(std::move(msg));
        regroup_front();
        break;
      }
      sent_.push_back({now_ms, msg.size()});
      sent_bytes_ += msg.size();
      out.push_back(std::move(msg));
    }
    if (finishing_ && ready_.empty() && pending_.empty() && !need_header_) { on_ = false; finishing_ = false; }
    return out;
  }
  bool waiting() const { return !ready_.empty() || !pending_.empty() || need_header_; }
  size_t backlog_bytes() const { size_t n = 0; for (const auto& m : backlog_) n += m.size(); return n; }
  uint32_t pieces() const { return piece_; }

 private:
  // a message put back whole: split it into its units again (units start YGRS or YGRC and carry their lengths)
  void regroup_front() {
    std::vector<uint8_t> m = std::move(ready_.front());
    ready_.pop_front();
    std::deque<std::vector<uint8_t>> units;
    size_t at = 0;
    while (at + 12 <= m.size()) {
      const bool header = !std::memcmp(&m[at], "YGRS", 4);
      if (!header && m.size() - at < kChunkHeaderSize) break;
      const size_t n = header ? 12 + get32(&m[at + 8]) :
          kChunkHeaderSize + get32(&m[at + kChunkPayloadLengthOffset]);
      if (at + n > m.size()) break;
      units.emplace_back(m.begin() + (std::ptrdiff_t)at, m.begin() + (std::ptrdiff_t)(at + n));
      at += n;
    }
    for (auto it = units.rbegin(); it != units.rend(); ++it) ready_.push_front(std::move(*it));
  }
  std::vector<std::vector<uint8_t>> backlog_;
  std::deque<std::vector<uint8_t>> ready_;               // numbered units waiting for the rate
  std::deque<std::pair<uint64_t, size_t>> sent_;         // the last second's messages: when, how big
  size_t sent_bytes_ = 0;
  std::vector<uint8_t> pending_;
  size_t pending_msgs_ = 0;
  uint32_t piece_ = 0;
  uint64_t last_flush_ = 0;
  bool need_header_ = true, on_ = false, over_ = false, finishing_ = false, squad_ = false;
};

// ---- watching ----
// The watch socket's bytes (cut anywhere) in, feed messages out.
class Reader {
 public:
  explicit Reader(bool supports_squad = false) : supports_squad_(supports_squad) {}
  void reset() { buf_.clear(); header_ = false; next_piece_ = 0; ours_ = false; bad_ = nullptr; }
  // Appends stream bytes; returns the feed messages that are now whole, in order.
  std::vector<std::vector<uint8_t>> bytes(const uint8_t* data, size_t size) {
    std::vector<std::vector<uint8_t>> out;
    if (bad_) return out;
    buf_.insert(buf_.end(), data, data + size);
    size_t at = 0;
    for (;;) {
      if (buf_.size() - at < 12) break;
      const uint8_t* p = buf_.data() + at;
      if (!std::memcmp(p, "YGRS", 4)) {
        const uint32_t n = get32(p + 8);
        if (n > 16 * 1024) { bad_ = "header too long"; break; }
        if (buf_.size() - at < 12 + (size_t)n) break;
        const std::string json((const char*)p + 12, n);
        const auto named = [&](const char* name) { return json.find(std::string("\"name\":\"") + name + "\"") != std::string::npos; };
        ours_ = named(kName) || (supports_squad_ && named(kSquadName));
        header_ = true;
        next_piece_ = 0;
        at += 12 + n;
        continue;
      }
      if (!std::memcmp(p, "YGRC", 4)) {
        if (buf_.size() - at < kChunkHeaderSize) break;
        const uint32_t piece = get32(p + 4), n = get32(p + kChunkPayloadLengthOffset);
        if (n > 1024 * 1024) { bad_ = "chunk too long"; break; }
        if (buf_.size() - at < kChunkHeaderSize + (size_t)n) break;
        if (!header_) { bad_ = "chunk before a header"; break; }
        if (piece != next_piece_) { bad_ = "chunk out of order"; break; }
        ++next_piece_;
        if (ours_) {
          const uint8_t* q = p + kChunkHeaderSize;
          size_t k = 0;
          while (k + 4 <= n) {
            const uint32_t len = get32(q + k);
            if (len == 0 || len > kMessageMax || k + 4 + len > n) { bad_ = "feed message cut"; break; }
            out.emplace_back(q + k + 4, q + k + 4 + len);
            k += 4 + len;
          }
        }
        at += kChunkHeaderSize + n;
        if (bad_) break;
        continue;
      }
      bad_ = "not a stream unit";
      break;
    }
    buf_.erase(buf_.begin(), buf_.begin() + (std::ptrdiff_t)at);
    return out;
  }
  bool header() const { return header_; }
  bool ours() const { return ours_; }   // the header names this build's feed format
  const char* bad() const { return bad_; }

 private:
  std::vector<uint8_t> buf_;
  bool header_ = false, ours_ = false;
  bool supports_squad_ = false;
  uint32_t next_piece_ = 0;
  const char* bad_ = nullptr;
};

}  // namespace yougame::live_stream
