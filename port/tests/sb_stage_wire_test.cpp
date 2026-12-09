// Stage Builder custom stage transfer: the wire format (port/runtime/hle/sb_stage_wire.h).
#include "sb_stage_wire.h"
#include <cstdio>
#include <cstdlib>

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

int main() {
  const uint8_t key[8] = {1, 2, 3, 4, 5, 6, 7, 8};
  sb_stage::Message m;

  // A request and a refusal carry just the key.
  auto req = sb_stage::encode(sb_stage::kRequest, key);
  CHECK(req.size() == sb_stage::kHeader);
  CHECK(sb_stage::decode(req.data(), req.size(), &m) && m.kind == sb_stage::kRequest && m.key[7] == 8 && m.bytes.empty());
  auto none = sb_stage::encode(sb_stage::kNone, key);
  CHECK(sb_stage::decode(none.data(), none.size(), &m) && m.kind == sb_stage::kNone);

  // The stage itself round-trips.
  std::vector<uint8_t> json(1000, 'x');
  auto data = sb_stage::encode(sb_stage::kData, key, json.data(), json.size());
  CHECK(sb_stage::decode(data.data(), data.size(), &m) && m.kind == sb_stage::kData && m.bytes == json);

  // Malformed: short, wrong magic or version, unknown kind, trailing bytes, length that lies, empty or too big.
  CHECK(!sb_stage::decode(data.data(), 3, &m));
  auto bad = data; bad[0] = 'X'; CHECK(!sb_stage::decode(bad.data(), bad.size(), &m));
  bad = data; bad[2] = 2; CHECK(!sb_stage::decode(bad.data(), bad.size(), &m));
  bad = req; bad[3] = 9; CHECK(!sb_stage::decode(bad.data(), bad.size(), &m));
  bad = req; bad.push_back(0); CHECK(!sb_stage::decode(bad.data(), bad.size(), &m));
  bad = data; bad.pop_back(); CHECK(!sb_stage::decode(bad.data(), bad.size(), &m));
  bad = data; bad[sb_stage::kHeader + 3] ^= 1; CHECK(!sb_stage::decode(bad.data(), bad.size(), &m));
  auto empty = sb_stage::encode(sb_stage::kData, key, json.data(), 0);
  CHECK(!sb_stage::decode(empty.data(), empty.size(), &m));
  std::vector<uint8_t> big(sb_stage::kMaxBytes + 1, 'y');
  auto huge = sb_stage::encode(sb_stage::kData, key, big.data(), big.size());
  CHECK(!sb_stage::decode(huge.data(), huge.size(), &m));
  big.pop_back();
  auto max = sb_stage::encode(sb_stage::kData, key, big.data(), big.size());
  CHECK(sb_stage::decode(max.data(), max.size(), &m) && m.bytes.size() == sb_stage::kMaxBytes);

  // Random bytes never crash and never decode as something too big.
  std::srand(1);
  for (int i = 0; i < 20000; ++i) {
    std::vector<uint8_t> r((size_t)(std::rand() % 64));
    for (auto& b : r) b = (uint8_t)std::rand();
    if (r.size() > 3 && std::rand() % 2) { r[0] = 'S'; r[1] = 'B'; r[2] = sb_stage::kVersion; }
    if (sb_stage::decode(r.data(), r.size(), &m)) CHECK(m.bytes.size() <= sb_stage::kMaxBytes);
  }

  if (failures) return 1;
  std::printf("sb stage wire: ok\n");
  return 0;
}
