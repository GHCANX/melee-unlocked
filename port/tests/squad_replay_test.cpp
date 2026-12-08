// Based on Squad Strike by Chris (x9x9x9x9x9), https://github.com/x9x9x9x9x9/squad-strike v1.0.0, used with the author's permission (11-03-2026)
#if MU_SQUAD
#include "mu_squad_wire.h"
#include "mu_squad_replay_wire.h"
#include <cassert>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <ctime>
#include <string>
#include <vector>

// Based on Squad Strike by Chris (x9x9x9x9x9), https://github.com/x9x9x9x9x9/squad-strike v1.0.0, used with the author's permission (11-03-2026)
static int writes, logs, squad_feed_events;
static bool g_replay;
static uint32_t g_online_games;
static int g_online_test_mode = -1;
static struct { uint64_t game_end_ms; bool reentry_asked; } g_ranked_harness;
static uint64_t GetTickCount64() { return 1; }
static bool g_retail_view;
static std::string g_view_alias, g_mod_fingerprint;
static const uint8_t native_online_recording_codes[] = {0};
static const uint8_t native_recording_codes[] = {0};
static unsigned te_words_mask1() { return 0; }
static unsigned h_game_options2() { return 0; }
static unsigned h_game_options3() { return 0; }
namespace gx { struct RenderOptions { static unsigned live_te_options() { return 0; } }; }
namespace host {
static struct { bool vanilla_game = true; } options;
namespace gameplay { static bool vanilla_only() { return true; } }
static void publish_lobby_result(int, int, int, const uint8_t*, int = 4) {}
namespace test_env { static const char* getenv(const char*) { return nullptr; } }
namespace voice::replay { static void record_begin(const std::string&) {} static void record_frame(int) {} }
template<class... T> void log(const char* line, T...) {
  if (std::strcmp(line, "replay: not kept: Squad Strike lineup is missing or invalid") == 0) ++logs;
}
}
namespace slippi::spectate {
static int starts, writes, ends;
static std::string order;
static void start_game() { ++starts; order += 'S'; }
static void write(const uint8_t*, uint32_t) { ++writes; order += 'W'; }
static void end_game() { ++ends; order += 'E'; }
}
namespace slippi::arena {
static void recording_event(const uint8_t*, uint32_t) {}
static void triples_ended(const uint8_t*, uint32_t) {}
}
static void friends_feed_event(const uint8_t*, uint32_t, bool squad = false) { if (squad) ++squad_feed_events; }
void write_replay_recording(bool in_background = false);
static struct {
  bool on = false, done = false, fail = false;
  void (*sink)(const uint8_t*, uint32_t) = nullptr;
  std::vector<uint8_t> start;
  bool active() const { return on; }
  bool ended() const { return done; }
  std::string error() const { return "fixture"; }
  void set_event_sink(void (*value)(const uint8_t*, uint32_t)) { sink = value; }
  void set_mod_profile(const std::string&) {}
  void set_feature_options(unsigned) {}
  void set_feature_options2(unsigned) {}
  void set_feature_options3(unsigned) {}
  int last_frame() const { return 0; }
  bool begin_slippi(const std::vector<uint8_t>& payload, const std::vector<uint8_t>&, int64_t) {
    start = payload;
    on = !fail; done = false;
    if (fail) return false;
    // Production begin_slippi sends the command table and Game Start through this sink.
    if (sink) { sink(nullptr, 1); sink(nullptr, 1); }
    return true;
  }
  bool append(uint8_t command, const uint8_t* payload, uint32_t size) {
    if (sink) sink(payload, size);
    if (command == 0x39) done = true;
    return true;
  }
} g_replay_stream;
static struct {
  int32_t (*slippi_command)(uint8_t, const uint8_t*, uint32_t, uint8_t*, uint32_t, uint32_t*);
} fixture_host{};
static const auto* mu_host = &fixture_host;
// Generated from the production interception, writer guard and FULL replay event handler.
#include "squad_replay_fixture.h"

static void announce(uint8_t squad) {
  const uint8_t payload[] = {MU_SQUAD_OP_REPLAY_MATCH, squad};
  uint32_t size = 99;
  assert(mu_slippi_command(MU_SQUAD_COMMAND, payload, 2, nullptr, 0, &size) == 0);
  assert(size == 0);
}
static void event(uint8_t command) {
  uint8_t payload[0x2F8]{};
  h_replay_event(command, payload, sizeof payload);
}
// Based on Squad Strike by Chris (x9x9x9x9x9), https://github.com/x9x9x9x9x9/squad-strike v1.0.0, used with the author's permission (11-03-2026)
int main() {
  using namespace slippi::spectate;
  fixture_host.slippi_command = h_slippi_command;
  MuSquadReplay desc{};
  desc.stocks = 1; desc.ports[0].count = desc.ports[3].count = 1;
  desc.ports[0].members[0].kind = 4;
  desc.ports[3].members[0].kind = 19;
  // V1 is byte-compatible. V2 may enable the variant only on a port with Falcon.
  {
    MuSquadReplay variant = desc, read{};
    uint8_t bytes[MU_SQUAD_REPLAY_SIZE]{};
    assert(mu_squad_replay_encode(&variant, bytes, sizeof bytes) == sizeof bytes);
    assert(bytes[4] == 1 && bytes[7] == 0 && mu_squad_replay_decode(bytes, sizeof bytes, &read));
    assert(read.falcon_mask == 0);
    variant.ports[3].members[0].kind = MU_SQUAD_REPLAY_FALCON_KIND;
    variant.falcon_mask = 8;
    assert(mu_squad_replay_encode(&variant, bytes, sizeof bytes) == sizeof bytes);
    assert(bytes[4] == 2 && bytes[7] == 8 && mu_squad_replay_decode(bytes, sizeof bytes, &read));
    assert(read.falcon_mask == 8 && read.ports[3].members[0].kind == MU_SQUAD_REPLAY_FALCON_KIND);
    for (uint8_t bad_mask : {0, 1, 2, 16, 255}) {
      bytes[7] = bad_mask;
      assert(!mu_squad_replay_decode(bytes, sizeof bytes, &read));
    }
    bytes[4] = 1; bytes[7] = 8;
    assert(!mu_squad_replay_decode(bytes, sizeof bytes, &read));
    variant.falcon_mask = 1;
    assert(!mu_squad_replay_encode(&variant, bytes, sizeof bytes));
  }
  uint8_t descriptor[1 + MU_SQUAD_REPLAY_SIZE] = {MU_SQUAD_OP_REPLAY_DESC};
  assert(mu_squad_replay_encode(&desc, descriptor + 1, sizeof descriptor - 1) == MU_SQUAD_REPLAY_SIZE);
  assert(mu_slippi_command(MU_SQUAD_COMMAND, descriptor, sizeof descriptor, nullptr, 0, nullptr) < 0);
  announce(1);
  assert(mu_slippi_command(MU_SQUAD_COMMAND, descriptor, sizeof descriptor - 1, nullptr, 0, nullptr) < 0);
  assert(mu_slippi_command(MU_SQUAD_COMMAND, descriptor, sizeof descriptor, nullptr, 0, nullptr) == 0);
  event(0x36); event(0x38); event(0x39);
  assert(g_replay_stream.start.size() == 0x2F8 + MU_SQUAD_REPLAY_SIZE);
  assert(std::memcmp(g_replay_stream.start.data() + 0x2F8, descriptor + 1, MU_SQUAD_REPLAY_SIZE) == 0);
  assert(g_replay_squad && !g_squad_replay_pending && g_replay_stream.sink);
  assert(starts == 0 && slippi::spectate::writes == 0 && ends == 0 && squad_feed_events == 4);
  write_replay_recording(); write_replay_recording();
  assert(::writes == 1 && logs == 0);

  // A normal match after a squad streams, and writes at ITS OWN Game End.
  event(0x36); event(0x38);
  assert(g_replay_stream.start.size() == 0x2F8); // no previous Squad metadata in an ordinary match
  assert(starts == 1 && slippi::spectate::writes > 0 && ends == 0 && ::writes == 1);
  event(0x39);
  assert(::writes == 2); // Explicitly before any subsequent Game Start.
  assert(ends == 1 && order.front() == 'S' && order.back() == 'E');
  const auto previous = order;
  announce(1); event(0x36); event(0x38); event(0x39);
  assert(order == previous && ends == 1 && squad_feed_events == 4 && logs == 1 && ::writes == 2);

  // Existing interrupted-match behavior: next start flushes the recording but sends no synthetic end.
  event(0x36); event(0x38);
  assert(starts == 2 && ends == 1);
  const auto disconnected = order;
  announce(1); event(0x36); event(0x38); event(0x39);
  assert(order == disconnected && ends == 1 && !g_replay_stream.sink);
  assert(::writes == 3 && squad_feed_events == 4 && logs == 2);
  event(0x36); event(0x39);
  assert(starts == 3 && ends == 2 && ::writes == 4);

  // Begin failure must not send an end for a squad, even after a normal sink existed.
  g_replay_stream.fail = true;
  announce(1); event(0x36);
  assert(starts == 3 && ends == 2 && !g_replay_stream.sink && squad_feed_events == 4);
  event(0x36);
  assert(starts == 4 && ends == 3); // normal failure retains today's closing meta-event
}
#endif
