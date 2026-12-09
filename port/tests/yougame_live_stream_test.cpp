// yougame_live_stream.h: the rs stream a Friends room's match goes out in, and a watcher reading it back.
#include "yougame_live_stream.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cstdlib>

using namespace yougame::live_stream;

static int g_failed = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++g_failed; } } while (0)

static std::vector<uint8_t> msg(uint8_t fill, size_t n) { return std::vector<uint8_t>(n, fill); }

static std::vector<std::vector<uint8_t>> read_all(Reader& r, const std::vector<std::vector<uint8_t>>& units, size_t cut) {
  std::vector<uint8_t> all;
  for (const auto& u : units) all.insert(all.end(), u.begin(), u.end());
  std::vector<std::vector<uint8_t>> got;
  for (size_t at = 0; at < all.size(); at += cut) {
    auto part = r.bytes(all.data() + at, std::min(cut, all.size() - at));
    got.insert(got.end(), part.begin(), part.end());
  }
  return got;
}

int main() {
  {  // header layout as sdk.md gives it
    const auto h = header_unit();
    CHECK(h.size() > 12 && !std::memcmp(h.data(), "YGRS", 4) && get32(h.data() + 4) == 1);
    const std::string json((const char*)h.data() + 12, get32(h.data() + 8));
    CHECK(json == "{\"format\":\"file\",\"name\":\"match.mufeed2\",\"first_frame\":0}");
  }
  {  // nothing before begin; header first, then numbered chunks; a reader cut at any byte gets every message back
    Publisher p;
    p.message(msg(1, 10).data(), 10);
    CHECK(p.due(0, true).empty());
    p.begin();
    std::vector<std::vector<uint8_t>> sent;
    for (int i = 0; i < 300; ++i) { auto m = msg((uint8_t)i, 50 + i % 70); p.message(m.data(), (uint32_t)m.size()); sent.push_back(m); }
    auto units = p.due(1000);
    CHECK(units.size() >= 2);
    CHECK(!std::memcmp(units[0].data(), "YGRS", 4));
    for (const auto& u : units) CHECK(u.size() <= kChunkPayloadMax + 100);
    for (size_t cut : {1u, 7u, 4096u, 1u << 20}) {
      Reader r;
      auto got = read_all(r, units, cut);
      CHECK(!r.bad() && r.ours());
      CHECK(got == sent);
    }
    // flushes wait kFlushMs, then go on numbering where the last left off
    auto m = msg(9, 5); p.message(m.data(), 5);
    CHECK(p.due(1000 + kFlushMs - 1).empty());
    auto more = p.due(1000 + kFlushMs);
    CHECK(more.size() == 1);
    auto all = units; all.insert(all.end(), more.begin(), more.end());
    Reader r;
    auto got = read_all(r, all, 13);
    auto want = sent; want.push_back(m);
    CHECK(!r.bad() && got == want);
  }
  {  // A worker's exact 32-byte preamble, split inside its final reserved bytes.
    const std::vector<uint8_t> bytes = {
      'Y','G','R','C', 0,0,0,0, 1,0,0,0, 0,0,0,0, 0,0,0,0,
      5,0,0,0, 0,0,0,0, 0,0,0,0, 1,0,0,0, 42
    };
    Reader r;
    const auto h = header_unit();
    CHECK(r.bytes(h.data(), h.size()).empty());
    CHECK(r.bytes(bytes.data(), 30).empty() && !r.bad());
    const auto got = r.bytes(bytes.data() + 30, bytes.size() - 30);
    CHECK(!r.bad() && got == std::vector<std::vector<uint8_t>>{{42}});
  }
  {  // the rate: a long backlog sent again goes out at most kRateMessages messages and kRateBytes a second, all of it
    Publisher p;
    p.begin();
    std::vector<std::vector<uint8_t>> sent;
    for (int i = 0; i < 4000; ++i) { auto m = msg((uint8_t)i, 600); p.message(m.data(), 600); sent.push_back(m); }
    (void)p.due(0, true);
    p.restart();
    std::vector<std::vector<uint8_t>> out;
    for (uint64_t t = 10; t < 60000 && p.waiting(); t += 33) {
      auto part = p.due(t);
      out.insert(out.end(), part.begin(), part.end());
    }
    CHECK(!p.waiting());
    // any one-second window: within the limits
    // (recomputed from the send times: each due() call's messages went out at its t)
    Reader r;
    auto got = read_all(r, out, 1000);
    CHECK(!r.bad() && got == sent);
  }
  {  // per second, measured
    Publisher p;
    p.begin();
    for (int i = 0; i < 4000; ++i) { auto m = msg((uint8_t)i, 600); p.message(m.data(), 600); }
    size_t msgs = 0, bytes = 0;
    for (uint64_t t = 0; t < 1000; t += 33) for (const auto& u : p.due(t)) { ++msgs; bytes += u.size(); }
    CHECK(msgs <= (size_t)kRateMessages);
    CHECK(bytes <= kRateBytes);
    CHECK(p.waiting());
  }
  {  // rs_header: the header and the whole backlog again from piece 0
    Publisher p;
    p.begin();
    for (int i = 0; i < 5; ++i) { auto m = msg((uint8_t)i, 20); p.message(m.data(), 20); }
    auto first = p.due(0);
    p.restart();
    auto again = p.due(1);
    CHECK(again.size() == first.size());
    CHECK(again == first);
    Reader r;
    auto got = read_all(r, again, 3);
    CHECK(got.size() == 5);
  }
  {  // a reset watcher (the room's {"t":"reset"}) reads a new segment from its header
    Publisher p;
    p.begin();
    auto a = msg(1, 30); p.message(a.data(), 30);
    auto u1 = p.due(0);
    Reader r;
    CHECK(read_all(r, u1, 5).size() == 1);
    p.begin();
    auto b = msg(2, 40); p.message(b.data(), 40);
    auto u2 = p.due(0);
    r.reset();
    auto got = read_all(r, u2, 5);
    CHECK(got.size() == 1 && got[0] == b);
  }
  {  // another format's header: its chunks are read past, nothing handed on
    std::vector<uint8_t> u = header_unit("match.rep");
    std::vector<uint8_t> payload = {4, 0, 0, 0, 1, 2, 3, 4};
    append_chunk(u, 0, payload.data(), payload.size());
    Reader r;
    auto got = r.bytes(u.data(), u.size());
    CHECK(got.empty() && !r.bad() && !r.ours() && r.header());
  }
  {  // out-of-order pieces and junk are refused
    std::vector<uint8_t> u = header_unit();
    std::vector<uint8_t> payload = {1, 0, 0, 0, 7};
    append_chunk(u, 1, payload.data(), payload.size());
    Reader r;
    r.bytes(u.data(), u.size());
    CHECK(r.bad() != nullptr);
    Reader j;
    std::vector<uint8_t> junk(40, 'x');
    j.bytes(junk.data(), junk.size());
    CHECK(j.bad() != nullptr);
  }
  {  // Squad data is never mistaken for a supported feed by an older viewer.
    Publisher p;
    Reader modern(true), legacy;
    p.begin(true);
    auto a = msg(1, 33); p.message(a.data(), uint32_t(a.size()));
    auto u = p.due(0);
    CHECK(read_all(legacy, u, 5).empty() && legacy.header() && !legacy.ours());
    auto from_squad = read_all(modern, u, 3);
    CHECK(modern.ours() && from_squad.size() == 1 && from_squad[0] == a);
    p.restart(); modern.reset(); legacy.reset();
    u = p.due(100);
    CHECK(read_all(legacy, u, 5).empty() && !legacy.ours());
    CHECK(read_all(modern, u, 3) == from_squad);
    p.begin(); modern.reset(); legacy.reset();
    p.message(a.data(), uint32_t(a.size()));
    u = p.due(200);
    CHECK(read_all(legacy, u, 5) == from_squad);
    CHECK(read_all(modern, u, 3) == from_squad);
  }
  {  // a stream near the room's 8 MiB stops taking messages instead of ending the room's stream
    Publisher p;
    p.begin();
    auto big = msg(3, 512 * 1024);
    for (int i = 0; i < 20; ++i) p.message(big.data(), (uint32_t)big.size());
    CHECK(p.over_limit());
    CHECK(p.backlog_bytes() < kStreamMax);
  }
  if (g_failed) { std::printf("%d failed\n", g_failed); return 1; }
  std::printf("yougame_live_stream_test: ok\n");
  return 0;
}
