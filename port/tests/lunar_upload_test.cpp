// lunar_upload.h without a network: SHA-256, the stored zip, Lunar's answers, and the uploader's queue and record
// against a stand-in for Lunar's upload API.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "lunar_upload.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>

namespace fs = std::filesystem;

static int g_failed = 0;
#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) { std::fprintf(stderr, "%s:%d: CHECK(%s)\n", __FILE__, __LINE__, #cond); ++g_failed; } \
  } while (0)

static std::vector<uint8_t> bytes(const std::string& s) { return std::vector<uint8_t>(s.begin(), s.end()); }

// A finished .slp: the header with a raw length, then `fill` bytes.
static std::vector<uint8_t> fake_slp(uint8_t fill, size_t n = 64, bool finished = true) {
  std::vector<uint8_t> v = {'{', 'U', 3, 'r', 'a', 'w', '[', '$', 'U', '#', 'l', 0, 0, 0, 0};
  if (finished) v[14] = (uint8_t)n;
  v.insert(v.end(), n, fill);
  return v;
}
static void write_file(const fs::path& p, const std::vector<uint8_t>& data, bool old = true) {
  fs::create_directories(p.parent_path());
  std::ofstream(p, std::ios::binary).write((const char*)data.data(), (std::streamsize)data.size());
  if (old) fs::last_write_time(p, fs::file_time_type::clock::now() - std::chrono::hours(1));
}
static bool read_file(const std::string& path, std::vector<uint8_t>& out) {
  std::ifstream f(fs::u8path(path), std::ios::binary);
  if (!f) return false;
  out.assign(std::istreambuf_iterator<char>(f), {});
  return true;
}

// The stand-in: answers each request with what `respond` says, and keeps what it was sent.
struct FakeLunar {
  struct Sent { std::string filename, client_id; std::vector<uint8_t> body; };
  std::vector<Sent> sent;
  std::function<lunar::Reply(const lunar::Request&)> respond;
  lunar::Reply operator()(const lunar::Request& r) {
    sent.push_back({r.filename, r.client_id, *r.body});
    return respond(r);
  }
};
// The names stored in a zip, read from its central directory.
static std::vector<std::string> zip_names(const std::vector<uint8_t>& zip) {
  std::vector<std::string> names;
  for (size_t i = 0; i + 46 <= zip.size(); ++i) {
    if (zip[i] != 0x50 || zip[i + 1] != 0x4b || zip[i + 2] != 1 || zip[i + 3] != 2) continue;
    const size_t n = zip[i + 28] | zip[i + 29] << 8;
    names.emplace_back((const char*)&zip[i + 46], n);
    i += 45 + n;
  }
  return names;
}
// Answer every replay of a request with `status`/`reason`, as Lunar's 202 does.
static lunar::Reply accept_all(const lunar::Request& r, const std::string& status, const std::string& reason, bool sandbox) {
  nlohmann::json files = nlohmann::json::array();
  const bool zip = r.filename.size() > 4 && r.filename.compare(r.filename.size() - 4, 4, ".zip") == 0;
  auto one = [&](const std::string& name, const std::vector<uint8_t>& slp) {
    files.push_back({{"name", name}, {"sha256", lunar::sha256_hex(slp)}, {"status", status},
                     {"reason", reason.empty() ? nlohmann::json(nullptr) : nlohmann::json(reason)},
                     {"existingReplayId", status == "duplicate" ? nlohmann::json("6abd2df68fe2062a80e9c4a5") : nlohmann::json(nullptr)}});
  };
  if (!zip) one(r.filename, *r.body);
  else {
    // Walk the local headers of the stored zip.
    const auto& z = *r.body;
    for (size_t i = 0; i + 30 <= z.size();) {
      if (!(z[i] == 0x50 && z[i + 1] == 0x4b && z[i + 2] == 3 && z[i + 3] == 4)) break;
      const size_t size = z[i + 18] | z[i + 19] << 8 | z[i + 20] << 16 | (size_t)z[i + 21] << 24;
      const size_t n = z[i + 26] | z[i + 27] << 8;
      const std::string name((const char*)&z[i + 30], n);
      one(name, std::vector<uint8_t>(z.begin() + (long)(i + 30 + n), z.begin() + (long)(i + 30 + n + size)));
      i += 30 + n + size;
    }
  }
  nlohmann::json j{{"sandbox", sandbox}, {"batchId", "u-test"}, {"status", "received"}, {"files", files}};
  return lunar::Reply{202, j.dump(), {}};
}

struct Rig {
  fs::path dir;
  int64_t now = 1000000;
  FakeLunar lunar;
  std::unique_ptr<lunar::Uploader> up;
  explicit Rig(const std::string& name) {
    dir = fs::temp_directory_path() / ("lunar_upload_test_" + name + "_" + std::to_string(std::rand()));
    fs::remove_all(dir);
    fs::create_directories(dir / "Replays");
    make();
  }
  ~Rig() { up.reset(); std::error_code ec; fs::remove_all(dir, ec); }
  void make() {
    up.reset();
    lunar::Uploader::Config c;
    c.ledger_path = lunar::utf8(dir / "User" / "lunar-uploads.json");
    c.user_agent = "MeleeUnlocked/test";
    c.transport = [this](const lunar::Request& r) { return lunar(r); };
    c.reader = read_file;
    c.now_ms = [this] { return now; };
    up = std::make_unique<lunar::Uploader>(c);
    up->set_roots({dir / "Replays"});
  }
  std::string path(const std::string& name) { return lunar::utf8(dir / "Replays" / name); }
};

static void test_sha256() {
  CHECK(lunar::sha256_hex(bytes("")) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
  CHECK(lunar::sha256_hex(bytes("abc")) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  CHECK(lunar::sha256_hex(bytes("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq")) ==
        "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
  CHECK(lunar::sha256_hex(std::vector<uint8_t>(1000000, 'a')) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
}

static void test_zip_and_names() {
  const auto a = bytes("hello"), b = bytes("world!");
  const auto zip = lunar::store_zip({{"a.slp", &a}, {"dir/b.slp", &b}});
  CHECK(zip.size() > 0 && zip[0] == 0x50 && zip[1] == 0x4b);
  CHECK((zip_names(zip) == std::vector<std::string>{"a.slp", "dir/b.slp"}));
  CHECK(lunar::crc32(a.data(), a.size()) == 0x3610a686u);
  CHECK(lunar::safe_name("Game_20241201T101010.slpz") == "Game_20241201T101010.slp");
  CHECK(lunar::safe_name("Spiel ü 1.slp") == "Spiel____1.slp");
  CHECK(lunar::safe_name(".slp") == "replay.slp");
  CHECK(lunar::slp_finished(fake_slp(1)));
  CHECK(!lunar::slp_finished(fake_slp(1, 64, false)));
  CHECK(!lunar::slp_finished(bytes("notareplay-notareplay")));
  CHECK(lunar::make_uuid4().size() == 36 && lunar::make_uuid4()[14] == '4');
}

static void test_parse() {
  const auto a = lunar::parse_answer(202, R"({"sandbox":true,"batchId":"sbx-1","files":[
      {"name":"Slippi/Game_1.slp","sha256":"9f2b","status":"accepted","reason":null},
      {"name":"Slippi/Game_2.slpz","sha256":"1c3e","status":"duplicate","reason":"already_in_database","existingReplayId":"6abd"},
      {"name":"Slippi/Game_3.slp","sha256":null,"status":"rejected","reason":"invalid_replay","detail":"truncated"}]})", "");
  CHECK(a.http == 202 && a.sandbox && a.batch_id == "sbx-1" && a.files.size() == 3);
  CHECK(a.files[1].reason == "already_in_database" && a.files[1].replay_id == "6abd");
  CHECK(a.files[2].sha256.empty() && a.files[2].detail == "truncated");
  const auto closed = lunar::parse_answer(503, R"({"error":"The upload sandbox is switched off.","code":"uploads_closed"})", "");
  CHECK(closed.code == "uploads_closed" && closed.error == "The upload sandbox is switched off.");
  CHECK(lunar::parse_answer(429, R"({"code":"rate_limited"})", "12").retry_after == 12);
  CHECK(lunar::parse_answer(0, "", "").files.empty());
  CHECK(lunar::parse_answer(502, "<html>bad gateway</html>", "").code.empty());
}

// Earlier replays go in one zip; the record keeps them, so a new launcher sends nothing again.
static void test_backfill_zip_and_record() {
  Rig rig("backfill");
  for (int i = 0; i < 3; ++i) write_file(rig.path("Game_" + std::to_string(i) + ".slp"), fake_slp((uint8_t)(10 + i)));
  rig.lunar.respond = [](const lunar::Request& r) { return accept_all(r, "accepted", "", false); };
  rig.up->set_enabled(true);
  rig.up->scan();
  CHECK(rig.up->queue_snapshot().size() == 3);
  for (const auto& q : rig.up->queue_snapshot()) CHECK(q.second == lunar::Priority::Backfill);
  CHECK(rig.up->step());
  CHECK(rig.lunar.sent.size() == 1);
  CHECK(rig.lunar.sent[0].filename == "melee-unlocked-replays.zip");
  CHECK(zip_names(rig.lunar.sent[0].body).size() == 3);
  CHECK(rig.lunar.sent[0].client_id.size() == 36);
  CHECK(rig.up->state(rig.path("Game_1.slp")) == lunar::State::Sent);
  CHECK(!rig.up->busy());
  CHECK(fs::exists(rig.dir / "User" / "lunar-uploads.json"));
  const std::string id = rig.up->client_id();
  rig.make();   // the next launch
  CHECK(rig.up->client_id() == id);
  rig.up->set_enabled(true);
  rig.up->scan();
  CHECK(rig.up->queue_snapshot().empty());
  CHECK(rig.up->state(rig.path("Game_2.slp")) == lunar::State::Sent);
}

// A replay Lunar already has is marked in Lunar; a copy of it under another name is not sent again.
static void test_duplicate_and_copy() {
  Rig rig("dup");
  write_file(rig.path("Game_a.slp"), fake_slp(7));
  rig.lunar.respond = [](const lunar::Request& r) { return accept_all(r, "duplicate", "already_in_database", false); };
  rig.up->set_enabled(true);
  rig.up->scan();
  CHECK(rig.up->step());
  CHECK(rig.lunar.sent.size() == 1 && rig.lunar.sent[0].filename == "Game_a.slp");
  CHECK(rig.up->state(rig.path("Game_a.slp")) == lunar::State::InLunar);
  write_file(rig.path("sub/Copy of a.slp"), fake_slp(7));
  rig.up->scan();
  CHECK(rig.up->queue_snapshot().size() == 1);
  rig.now += 60000;
  rig.up->step();
  CHECK(rig.lunar.sent.size() == 1);   // read, known by its hash, not sent
  CHECK(rig.up->state(rig.path("sub/Copy of a.slp")) == lunar::State::InLunar);
}

// uploads_closed: everything stays queued, the next try is 15 minutes away; Upload to Lunar Melee asks again now.
static void test_closed() {
  Rig rig("closed");
  write_file(rig.path("Game_1.slp"), fake_slp(1));
  write_file(rig.path("Game_2.slp"), fake_slp(2));
  rig.lunar.respond = [](const lunar::Request&) {
    return lunar::Reply{503, R"({"error":"The upload sandbox is switched off while uploads are being made safer.","code":"uploads_closed"})", {}};
  };
  rig.up->set_enabled(true);
  rig.up->scan();
  CHECK(rig.up->step());
  const auto s = rig.up->status();
  CHECK(s.closed && s.queued == 2);
  CHECK(rig.up->next_at() == rig.now + lunar::kClosedRetryMs);
  CHECK(s.text.find("closed") != std::string::npos);
  CHECK(!rig.up->step());   // not yet
  CHECK(rig.lunar.sent.size() == 1);
  rig.now += lunar::kClosedRetryMs;
  rig.lunar.respond = [](const lunar::Request& r) { return accept_all(r, "accepted", "", false); };
  CHECK(rig.up->step());
  CHECK(rig.up->state(rig.path("Game_2.slp")) == lunar::State::Sent && !rig.up->status().closed);
}

// A zip refused as too large is halved until it goes; busy and network errors wait and keep the queue.
static void test_split_and_backoff() {
  Rig rig("split");
  for (int i = 0; i < 4; ++i) write_file(rig.path("Game_" + std::to_string(i) + ".slp"), fake_slp((uint8_t)(20 + i)));
  int calls = 0;
  rig.lunar.respond = [&](const lunar::Request& r) {
    ++calls;
    if (calls == 1) return lunar::Reply{413, R"({"error":"too big","code":"too_large","maxBytes":1})", {}};
    if (calls == 2) return lunar::Reply{429, R"({"error":"Too many uploads.","code":"rate_limited"})", "20"};
    if (calls == 3) return lunar::Reply{0, {}, {}};
    return accept_all(r, "accepted", "", false);
  };
  rig.up->set_enabled(true);
  rig.up->scan();
  CHECK(rig.up->step());
  CHECK(zip_names(rig.lunar.sent[0].body).size() == 4);
  rig.now = rig.up->next_at();
  CHECK(rig.up->step());   // 429: two in this zip
  CHECK(zip_names(rig.lunar.sent[1].body).size() == 2);
  CHECK(rig.up->next_at() == rig.now + 20000);
  CHECK(rig.up->status().queued == 4);
  rig.now = rig.up->next_at();
  CHECK(rig.up->step());   // no answer: 30 s
  CHECK(rig.up->next_at() == rig.now + 30000);
  rig.now = rig.up->next_at();
  CHECK(rig.up->step());
  CHECK(rig.up->status().queued == 2);
  rig.now = rig.up->next_at();
  CHECK(rig.up->step());
  CHECK(!rig.up->busy());
  for (int i = 0; i < 4; ++i) CHECK(rig.up->state(rig.path("Game_" + std::to_string(i) + ".slp")) == lunar::State::Sent);
}

// The sandbox stores nothing: those replays go again once Lunar answers for real.
static void test_sandbox_then_real() {
  Rig rig("sandbox");
  write_file(rig.path("Game_1.slp"), fake_slp(1));
  rig.lunar.respond = [](const lunar::Request& r) { return accept_all(r, "accepted", "", true); };
  rig.up->set_enabled(true);
  rig.up->scan();
  rig.up->step();
  CHECK(rig.up->state(rig.path("Game_1.slp")) == lunar::State::Sandbox);
  rig.up->scan();
  CHECK(rig.up->queue_snapshot().empty());
  write_file(rig.path("Game_2.slp"), fake_slp(2));
  rig.lunar.respond = [](const lunar::Request& r) { return accept_all(r, "accepted", "", false); };
  rig.up->scan();
  rig.now += 60000;
  rig.up->step();
  CHECK(rig.up->production_seen());
  rig.up->scan();
  CHECK(rig.up->queue_snapshot().size() == 1);   // Game_1 again
  rig.now += 60000;
  rig.up->step();
  CHECK(rig.up->state(rig.path("Game_1.slp")) == lunar::State::Sent);
}

// Off: nothing is queued by the scans, and turning it off drops what they queued; Upload to Lunar Melee still works.
static void test_off_and_manual() {
  Rig rig("off");
  write_file(rig.path("Game_1.slp"), fake_slp(1));
  write_file(rig.path("Game_2.slp"), fake_slp(2));
  rig.lunar.respond = [](const lunar::Request& r) { return accept_all(r, "accepted", "", false); };
  rig.up->scan();
  CHECK(rig.up->queue_snapshot().empty());
  rig.up->set_enabled(true);
  rig.up->scan();
  CHECK(rig.up->queue_snapshot().size() == 2);
  rig.up->set_enabled(false);
  CHECK(rig.up->queue_snapshot().empty());
  CHECK(rig.up->upload_now(rig.path("Game_2.slp")));
  CHECK(!rig.up->upload_now(rig.path("Game_2.slp")));   // already queued
  CHECK(rig.up->state(rig.path("Game_2.slp")) == lunar::State::Queued);
  CHECK(rig.up->step());
  CHECK(rig.lunar.sent.size() == 1 && rig.lunar.sent[0].filename == "Game_2.slp");
  CHECK(rig.up->state(rig.path("Game_2.slp")) == lunar::State::Sent);
  CHECK(rig.up->state(rig.path("Game_1.slp")) == lunar::State::None);
  CHECK(!rig.up->upload_now(rig.path("Game_2.slp")));   // already in Lunar
}

// A match played while the launcher is open goes before the backlog; a recording still being written waits.
static void test_new_match_first_and_unfinished() {
  Rig rig("fresh");
  write_file(rig.path("Game_old.slp"), fake_slp(1));
  rig.up->set_enabled(true);
  rig.up->scan();
  write_file(rig.path("Game_new.slp"), fake_slp(2));
  write_file(rig.path("Game_live.slp"), fake_slp(3, 64, false), false);
  fs::last_write_time(rig.path("Game_live.slp"), fs::file_time_type::clock::now() - std::chrono::seconds(10));
  rig.up->scan();
  const auto q = rig.up->queue_snapshot();
  CHECK(q.size() == 3);
  CHECK(q[0].second == lunar::Priority::NewMatch && q[1].second == lunar::Priority::NewMatch && q[2].second == lunar::Priority::Backfill);
  rig.lunar.respond = [](const lunar::Request& r) { return accept_all(r, "accepted", "", false); };
  CHECK(rig.up->step());
  CHECK(rig.lunar.sent.size() == 1);
  CHECK((zip_names(rig.lunar.sent[0].body).size() == 2));   // Game_new and Game_old; Game_live waits
  CHECK(rig.up->state(rig.path("Game_live.slp")) == lunar::State::Queued);
}

// A replay Lunar refuses keeps its reason and is not sent again; a file that cannot be read is not sent.
static void test_rejected_and_unreadable() {
  Rig rig("rejected");
  write_file(rig.path("Game_bad.slp"), fake_slp(9));
  write_file(rig.path("Game_junk.slp"), bytes("this is not a replay at all"));
  rig.lunar.respond = [](const lunar::Request& r) { return accept_all(r, "rejected", "unplayable", false); };
  rig.up->set_enabled(true);
  rig.up->scan();
  CHECK(rig.up->step());
  CHECK(rig.lunar.sent.size() == 1 && rig.lunar.sent[0].filename == "Game_bad.slp");
  CHECK(rig.up->state(rig.path("Game_bad.slp")) == lunar::State::Rejected);
  CHECK(rig.up->reason(rig.path("Game_bad.slp")) == "unplayable");
  CHECK(rig.up->state(rig.path("Game_junk.slp")) == lunar::State::Failed);
  rig.up->scan();
  CHECK(rig.up->queue_snapshot().empty());
}

// The status bar's lines go through the launcher's translator as templates.
static void test_bar_line() {
  using S = lunar::Uploader::Status;
  auto en = [](const char* t) { return std::string(t); };
  auto de = [](const char* t) {
    return std::string(t) == "Lunar Melee: {count} replays uploaded, {already} already there."
               ? std::string("Lunar Melee: {count} hochgeladen, {already} schon da.") : std::string(t);
  };
  S s;
  CHECK(lunar::bar_line(s, en).empty());
  s.closed = true;
  CHECK(lunar::bar_line(s, en) == "Lunar Melee uploads are closed for now.");
  s.queued = 1;
  CHECK(lunar::bar_line(s, en) == "Lunar Melee uploads are closed for now: 1 replay waiting.");
  s.sending = 2;
  CHECK(lunar::bar_line(s, en) == "Lunar Melee uploads are closed for now: 3 replays waiting.");
  s = S{};
  s.sent_session = 4; s.queued = 1;
  CHECK(lunar::bar_line(s, en).empty());   // still going: nothing until the run ends
  s.queued = 0;
  CHECK(lunar::bar_line(s, en) == "Lunar Melee: 4 replays uploaded.");
  s.sent_session = 1;
  CHECK(lunar::bar_line(s, en) == "Lunar Melee: 1 replay uploaded.");
  s.in_lunar_session = 2;
  CHECK(lunar::bar_line(s, en) == "Lunar Melee: 1 replays uploaded, 2 already there.");
  CHECK(lunar::bar_line(s, de) == "Lunar Melee: 1 hochgeladen, 2 schon da.");
}

int main() {
  std::srand((unsigned)std::time(nullptr));
  test_sha256();
  test_zip_and_names();
  test_parse();
  test_backfill_zip_and_record();
  test_duplicate_and_copy();
  test_closed();
  test_split_and_backoff();
  test_sandbox_then_real();
  test_off_and_manual();
  test_new_match_first_and_unfinished();
  test_rejected_and_unreadable();
  test_bar_line();
  if (g_failed) { std::fprintf(stderr, "%d check(s) failed\n", g_failed); return 1; }
  std::puts("lunar_upload_test: all passed");
  return 0;
}
