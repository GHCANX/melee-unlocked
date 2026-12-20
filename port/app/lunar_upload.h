// Lunar Melee (lunarmelee.com) replay uploads, shared by the Windows launcher and the Linux launcher's core.
//
// The launcher finds the replays this game recorded, keeps a record of which ones Lunar already has
// (User/lunar-uploads.json, by the SHA-256 of the .slp bytes, so a renamed, moved or compressed replay is still
// known) and sends the rest to Lunar's public upload API:
//
//   POST https://api.lunarmelee.com/api/uploads
//   body: the raw .slp, or a .zip of up to 100 of them (stored, not compressed); never multipart
//   headers: X-Client-Id (a UUID made once, kept in the record), X-Filename, Content-Type: application/octet-stream
//   202: { batchId, sandbox, files: [ { name, sha256, status: accepted|duplicate|rejected, reason, existingReplayId } ] }
//
// Limits (Lunar's, 2026-12): 10 uploads a minute per client id, 50 MB a replay, 200 MB a request, 100 replays a
// zip, 512 MB unpacked. This sends at most 8 a minute, one at a time, zips of up to 100 replays or 180 MB.
// 429 and 503 storage_busy/maintenance: wait Retry-After. 503 uploads_closed: Lunar has uploads switched off;
// the queue is kept and tried again later.
//
// Header-only. Plain C++17 and nlohmann::json; the HTTPS request is given in by the caller (lunar_upload_http.h
// sends it with WinHTTP), and so is the replay reader (slpz::read_replay), so the tests need neither.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <mutex>
#include <random>
#include <set>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>
#include <nlohmann/json.hpp>

namespace lunar {

constexpr const char* kHost = "api.lunarmelee.com";
constexpr const char* kUploadPath = "/api/uploads";
constexpr size_t kMaxReplayBytes = 50u << 20;      // Lunar rejects a bigger .slp
constexpr size_t kZipMaxFiles = 100;               // Lunar: 100 replays an upload
constexpr size_t kZipMaxBytes = 180u << 20;        // under Lunar's 200 MB request limit
constexpr int64_t kRequestGapMs = 7500;            // 8 a minute, under Lunar's 10
constexpr int64_t kClosedRetryMs = 15 * 60 * 1000; // uploads_closed: try again in 15 minutes
constexpr int64_t kIncompleteGraceMs = 2 * 60 * 1000;   // a recording with no length yet, younger than this, waits

// ---------------------------------------------------------------------------- SHA-256
inline std::string sha256_hex(const uint8_t* data, size_t size) {
  static const uint32_t k[64] = {
      0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01,
      0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc,
      0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147,
      0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
      0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08,
      0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
      0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
  uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
  auto rotr = [](uint32_t x, int n) { return (x >> n) | (x << (32 - n)); };
  auto block = [&](const uint8_t* p) {
    uint32_t w[64];
    for (int i = 0; i < 16; ++i) w[i] = (uint32_t)p[i * 4] << 24 | (uint32_t)p[i * 4 + 1] << 16 | (uint32_t)p[i * 4 + 2] << 8 | p[i * 4 + 3];
    for (int i = 16; i < 64; ++i) {
      const uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
      const uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
      w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
    for (int i = 0; i < 64; ++i) {
      const uint32_t t1 = hh + (rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25)) + ((e & f) ^ (~e & g)) + k[i] + w[i];
      const uint32_t t2 = (rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
      hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
  };
  size_t i = 0;
  for (; i + 64 <= size; i += 64) block(data + i);
  uint8_t tail[128] = {};
  const size_t rest = size - i;
  if (rest) std::memcpy(tail, data + i, rest);
  tail[rest] = 0x80;
  const size_t len = rest < 56 ? 64 : 128;
  const uint64_t bits = (uint64_t)size * 8;
  for (int b = 0; b < 8; ++b) tail[len - 1 - b] = (uint8_t)(bits >> (8 * b));
  block(tail);
  if (len == 128) block(tail + 64);
  static const char* hex = "0123456789abcdef";
  std::string out;
  for (uint32_t v : h)
    for (int s = 28; s >= 0; s -= 4) out += hex[(v >> s) & 15];
  return out;
}
inline std::string sha256_hex(const std::vector<uint8_t>& v) { return sha256_hex(v.data(), v.size()); }

// ---------------------------------------------------------------------------- zip (stored)
inline uint32_t crc32(const uint8_t* p, size_t n) {
  static uint32_t table[256];
  static bool ready = [] {
    for (uint32_t i = 0; i < 256; ++i) {
      uint32_t c = i;
      for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
      table[i] = c;
    }
    return true;
  }();
  (void)ready;
  uint32_t c = 0xFFFFFFFFu;
  for (size_t i = 0; i < n; ++i) c = table[(c ^ p[i]) & 0xFF] ^ (c >> 8);
  return c ^ 0xFFFFFFFFu;
}
struct ZipEntry {
  std::string name;                 // ASCII, '/' separated
  const std::vector<uint8_t>* data = nullptr;
};
// One stored (method 0) zip of the entries, no compression: a .slp barely shrinks with deflate's window anyway,
// and a stored zip's size is the sum of its files, so it stays under Lunar's request limit by the same count.
inline std::vector<uint8_t> store_zip(const std::vector<ZipEntry>& entries) {
  std::vector<uint8_t> out, central;
  auto u16 = [](std::vector<uint8_t>& v, uint32_t x) { v.push_back((uint8_t)x); v.push_back((uint8_t)(x >> 8)); };
  auto u32 = [&](std::vector<uint8_t>& v, uint32_t x) { u16(v, x & 0xFFFF); u16(v, x >> 16); };
  for (const ZipEntry& e : entries) {
    const uint32_t offset = (uint32_t)out.size(), size = (uint32_t)e.data->size(), crc = crc32(e.data->data(), e.data->size());
    u32(out, 0x04034b50); u16(out, 20); u16(out, 0); u16(out, 0); u16(out, 0); u16(out, 0x21);
    u32(out, crc); u32(out, size); u32(out, size); u16(out, (uint32_t)e.name.size()); u16(out, 0);
    out.insert(out.end(), e.name.begin(), e.name.end());
    out.insert(out.end(), e.data->begin(), e.data->end());
    u32(central, 0x02014b50); u16(central, 20); u16(central, 20); u16(central, 0); u16(central, 0); u16(central, 0); u16(central, 0x21);
    u32(central, crc); u32(central, size); u32(central, size); u16(central, (uint32_t)e.name.size());
    u16(central, 0); u16(central, 0); u16(central, 0); u16(central, 0); u32(central, 0); u32(central, offset);
    central.insert(central.end(), e.name.begin(), e.name.end());
  }
  const uint32_t central_at = (uint32_t)out.size();
  out.insert(out.end(), central.begin(), central.end());
  u32(out, 0x06054b50); u16(out, 0); u16(out, 0); u16(out, (uint32_t)entries.size()); u16(out, (uint32_t)entries.size());
  u32(out, (uint32_t)central.size()); u32(out, central_at); u16(out, 0);
  return out;
}

// A path as UTF-8, the same in C++17 and C++20 (where u8string() is std::u8string).
inline std::string utf8(const std::filesystem::path& p) {
  const auto s = p.u8string();
  return std::string(s.begin(), s.end());
}

// ---------------------------------------------------------------------------- replay checks
// A .slp's first 15 bytes are {U\x03raw[$U#l and the raw length; a recording still being written has length 0.
inline bool slp_header(const uint8_t* p, size_t n) {
  static const uint8_t magic[11] = {'{', 'U', 3, 'r', 'a', 'w', '[', '$', 'U', '#', 'l'};
  return n >= 15 && std::memcmp(p, magic, 11) == 0;
}
inline bool slp_finished(const std::vector<uint8_t>& slp) {
  return slp_header(slp.data(), slp.size()) && (slp[11] | slp[12] | slp[13] | slp[14]) != 0;
}
// A file name for X-Filename or a zip entry: printable ASCII without path separators, ending in .slp.
inline std::string safe_name(const std::string& file_name) {
  std::string stem = file_name;
  for (const char* ext : {".slpz", ".slp"}) {
    const size_t n = std::strlen(ext);
    if (stem.size() >= n && stem.compare(stem.size() - n, n, ext) == 0) { stem.resize(stem.size() - n); break; }
  }
  std::string out;
  for (unsigned char c : stem) out += (std::isalnum(c) || c == '-' || c == '_' || c == '.') ? (char)c : '_';
  if (out.empty()) out = "replay";
  if (out.size() > 80) out.resize(80);
  return out + ".slp";
}

// ---------------------------------------------------------------------------- Lunar's answer
struct FileResult {
  std::string name, sha256, status, reason, detail, replay_id;
};
struct Answer {
  int http = 0;                 // 0: no answer (network)
  std::string code, error;      // the error JSON's code and text
  std::string batch_id;
  bool sandbox = false;         // nothing was stored
  int retry_after = 0;          // seconds, from Retry-After
  std::vector<FileResult> files;
};
inline Answer parse_answer(int http, const std::string& body, const std::string& retry_after) {
  Answer a;
  a.http = http;
  a.retry_after = std::max(0, std::atoi(retry_after.c_str()));
  const auto j = nlohmann::json::parse(body, nullptr, false);
  if (!j.is_object()) return a;
  auto str = [](const nlohmann::json& o, const char* key) {
    const auto it = o.find(key);
    return it != o.end() && it->is_string() ? it->get<std::string>() : std::string();
  };
  a.code = str(j, "code");
  a.error = str(j, "error");
  a.batch_id = str(j, "batchId");
  if (const auto it = j.find("sandbox"); it != j.end() && it->is_boolean()) a.sandbox = it->get<bool>();
  if (const auto it = j.find("files"); it != j.end() && it->is_array())
    for (const auto& f : *it) {
      if (!f.is_object()) continue;
      FileResult r;
      r.name = str(f, "name"); r.sha256 = str(f, "sha256"); r.status = str(f, "status");
      r.reason = str(f, "reason"); r.detail = str(f, "detail"); r.replay_id = str(f, "existingReplayId");
      a.files.push_back(std::move(r));
    }
  return a;
}

// ---------------------------------------------------------------------------- the request, given in by the caller
struct Request {
  std::string filename;                 // X-Filename
  const std::vector<uint8_t>* body = nullptr;
  std::string client_id, user_agent;
};
struct Reply {
  int status = 0;                       // 0: no answer
  std::string body, retry_after;
};
using Transport = std::function<Reply(const Request&)>;
using Reader = std::function<bool(const std::string& utf8_path, std::vector<uint8_t>& slp)>;

// ---------------------------------------------------------------------------- states
enum class State {
  None,        // not seen yet
  Queued,      // waiting to be sent
  Uploading,   // in the request being sent now
  Sent,        // Lunar accepted it (queued for Lunar's review)
  InLunar,     // Lunar already had these exact bytes
  Rejected,    // Lunar refused this file (reason kept); not sent again
  Failed,      // could not be read here; tried again next scan
  Sandbox,     // Lunar's sandbox checked it but stored nothing: sent again once uploads are real
};
inline const char* state_name(State s) {
  switch (s) {
    case State::Queued: return "queued";
    case State::Uploading: return "uploading";
    case State::Sent: return "sent";
    case State::InLunar: return "in_lunar";
    case State::Rejected: return "rejected";
    case State::Failed: return "failed";
    case State::Sandbox: return "sandbox";
    default: return "none";
  }
}
inline State state_from(const std::string& s) {
  for (State v : {State::Sent, State::InLunar, State::Rejected, State::Sandbox})
    if (s == state_name(v)) return v;
  return State::None;
}
// Settled: the scan does not queue it again.
inline bool settled(State s, bool production_seen) {
  return s == State::Sent || s == State::InLunar || s == State::Rejected || (s == State::Sandbox && !production_seen);
}

enum class Priority { Manual = 0, NewMatch = 1, Backfill = 2 };

inline std::string make_uuid4() {
  std::random_device rd;
  std::mt19937_64 gen(((uint64_t)rd() << 32) ^ rd() ^ (uint64_t)std::chrono::steady_clock::now().time_since_epoch().count());
  uint8_t b[16];
  for (auto& x : b) x = (uint8_t)gen();
  b[6] = (b[6] & 0x0F) | 0x40;
  b[8] = (b[8] & 0x3F) | 0x80;
  char out[37];
  std::snprintf(out, sizeof out, "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x", b[0], b[1], b[2], b[3], b[4],
                b[5], b[6], b[7], b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15]);
  return out;
}

// ---------------------------------------------------------------------------- the uploader
class Uploader {
 public:
  struct Config {
    std::string ledger_path;     // <dir>/User/lunar-uploads.json
    std::string user_agent;      // MeleeUnlocked/<version> (+https://github.com/Hero88go/melee-unlocked)
    Transport transport;
    Reader reader;
    std::function<void()> wake;  // something a front end shows changed (any thread)
    std::function<int64_t()> now_ms;   // tests; default: steady clock
  };
  struct Status {
    bool enabled = false;
    size_t queued = 0, sending = 0, sent_session = 0, in_lunar_session = 0, rejected_session = 0;
    bool closed = false;         // Lunar answered uploads_closed; waiting
    int64_t retry_in_ms = 0;     // when the next try is, while waiting
    std::string last_error;
    std::string text;            // one line for the status bar
  };

  explicit Uploader(Config c) : cfg_(std::move(c)) {
    if (!cfg_.now_ms)
      cfg_.now_ms = [] { return (int64_t)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); };
    load_ledger();
  }
  ~Uploader() { stop(); }
  Uploader(const Uploader&) = delete;
  Uploader& operator=(const Uploader&) = delete;

  // ------------------------------------------------------------ the launcher's calls (any thread)
  void start() {
    std::lock_guard<std::mutex> lock(m_);
    if (worker_.joinable()) return;
    stop_ = false;
    worker_ = std::thread([this] { run(); });
  }
  void stop() {
    { std::lock_guard<std::mutex> lock(m_); stop_ = true; }
    cv_.notify_all();
    if (worker_.joinable()) worker_.join();
  }
  // The launcher is closing: the worker ends at its next turn, without waiting for a request that is on its way
  // (a zip of 100 replays can take minutes). The caller then leaves this object alive until the process exits.
  void request_stop() {
    { std::lock_guard<std::mutex> lock(m_); stop_ = true; }
    cv_.notify_all();
  }
  // Auto-upload on: the scans queue new and earlier replays. Off: what the scans queued is dropped, uploads the
  // player asked for (Upload to Lunar Melee) stay.
  void set_enabled(bool on) {
    {
      std::lock_guard<std::mutex> lock(m_);
      if (enabled_ == on) return;
      enabled_ = on;
      if (!on) queue_.erase(std::remove_if(queue_.begin(), queue_.end(), [](const Item& i) { return i.priority != Priority::Manual; }), queue_.end());
      scan_due_ = on;
    }
    cv_.notify_all();
    notify();
  }
  bool enabled() const { std::lock_guard<std::mutex> lock(m_); return enabled_; }
  // The folders this game's replays are saved in (never the Slippi Launcher's or the unsaved-replays scratch folder).
  void set_roots(std::vector<std::filesystem::path> roots) {
    std::lock_guard<std::mutex> lock(m_);
    roots_ = std::move(roots);
    scan_due_ = true;
  }
  // The game is running: look for finished matches every few seconds instead of every minute.
  void set_game_running(bool running) {
    {
      std::lock_guard<std::mutex> lock(m_);
      game_running_ = running;
      scan_due_ = true;   // also once more when it closes, for the last match
    }
    cv_.notify_all();
  }
  void request_scan() {
    { std::lock_guard<std::mutex> lock(m_); scan_due_ = true; }
    cv_.notify_all();
  }
  // Upload to Lunar Melee on one replay: goes first. False when it is already in Lunar (or queued).
  bool upload_now(const std::string& path) {
    {
      std::lock_guard<std::mutex> lock(m_);
      const State s = state_locked(path);
      if (s == State::Sent || s == State::InLunar || s == State::Queued || s == State::Uploading) return false;
      queue_.erase(std::remove_if(queue_.begin(), queue_.end(), [&](const Item& i) { return i.path == path; }), queue_.end());
      queue_.push_front(Item{path, Priority::Manual, 0});
      // The player asked: a wait for a busy server stays, but a closed service is asked again now.
      if (closed_) { closed_ = false; next_at_ = 0; }
    }
    cv_.notify_all();
    notify();
    return true;
  }
  State state(const std::string& path) const { std::lock_guard<std::mutex> lock(m_); return state_locked(path); }
  std::string reason(const std::string& path) const {
    std::lock_guard<std::mutex> lock(m_);
    const auto p = paths_.find(path);
    if (p == paths_.end()) return {};
    const auto r = replays_.find(p->second.sha);
    return r == replays_.end() ? std::string() : r->second.reason;
  }
  Status status() const {
    std::lock_guard<std::mutex> lock(m_);
    Status s;
    s.enabled = enabled_;
    s.queued = queue_.size();
    s.sending = sending_.size();
    s.sent_session = sent_session_; s.in_lunar_session = in_lunar_session_; s.rejected_session = rejected_session_;
    s.closed = closed_;
    const int64_t now = cfg_.now_ms();
    s.retry_in_ms = next_at_ > now && (closed_ || !last_error_.empty()) ? next_at_ - now : 0;
    s.last_error = last_error_;
    s.text = status_text_locked(s);
    return s;
  }
  bool busy() const { std::lock_guard<std::mutex> lock(m_); return !queue_.empty() || !sending_.empty(); }

  // ------------------------------------------------------------ the worker's steps (public for the tests)
  // One scan of the roots: replays not in the record are queued (when auto-upload is on). `now_file` is the file
  // clock's now, for the young-file check.
  void scan() {
    std::vector<std::filesystem::path> roots;
    {
      std::lock_guard<std::mutex> lock(m_);
      scan_due_ = false;
      if (!enabled_) return;
      roots = roots_;
    }
    struct Found { std::string path; int64_t mtime; uint64_t size; };
    std::vector<Found> found;
    std::set<std::string> seen;
    for (const auto& root : roots) {
      std::error_code ec;
      if (!std::filesystem::is_directory(root, ec)) continue;
      for (std::filesystem::recursive_directory_iterator it(root, std::filesystem::directory_options::skip_permission_denied, ec), end;
           !ec && it != end; it.increment(ec)) {
        if (it.depth() > 3) { it.disable_recursion_pending(); continue; }
        std::error_code fe;
        if (!it->is_regular_file(fe)) continue;
        const auto ext = it->path().extension();
        if (ext != ".slp" && ext != ".slpz") continue;
        const std::string p = utf8(it->path());
        if (!seen.insert(p).second) continue;
        const auto t = it->last_write_time(fe);
        const uint64_t size = it->file_size(fe);
        if (fe) continue;
        // Still being written (the game saves a finished match in one go, on a thread): next scan.
        if (std::filesystem::file_time_type::clock::now() - t < std::chrono::seconds(3)) continue;
        found.push_back({p, (int64_t)t.time_since_epoch().count(), size});
      }
    }
    // Oldest first: the earlier replays go up in the order they were played.
    std::sort(found.begin(), found.end(), [](const Found& a, const Found& b) { return a.mtime < b.mtime; });
    bool added = false;
    {
      std::lock_guard<std::mutex> lock(m_);
      if (!enabled_) return;
      for (const Found& f : found) {
        const auto p = paths_.find(f.path);
        if (p != paths_.end() && p->second.size == f.size && p->second.mtime == f.mtime) {
          const auto r = replays_.find(p->second.sha);
          if (r != replays_.end() && settled(r->second.state, production_seen_)) continue;
        }
        if (in_queue_locked(f.path) || sending_.count(f.path)) continue;
        if (const auto bad = failed_paths_.find(f.path); bad != failed_paths_.end() && bad->second == f.mtime) continue;
        // Replays made since the launcher started are this session's matches: they go before the backlog.
        const bool fresh = first_scan_done_ && !known_at_start_.count(f.path);
        queue_.push_back(Item{f.path, fresh ? Priority::NewMatch : Priority::Backfill, f.mtime});
        added = true;
      }
      if (!first_scan_done_) {
        for (const Found& f : found) known_at_start_.insert(f.path);
        first_scan_done_ = true;
      }
      std::stable_sort(queue_.begin(), queue_.end(), [](const Item& a, const Item& b) { return (int)a.priority < (int)b.priority; });
    }
    if (added) notify();
  }

  // One request: the next replay alone, or a zip of the next ones. False when there was nothing to send or it is
  // not time yet.
  bool step() {
    std::vector<Item> take;
    std::string client_id;
    {
      std::lock_guard<std::mutex> lock(m_);
      if (queue_.empty() || cfg_.now_ms() < next_at_) return false;
      // A replay the player asked for, or a new match, goes alone when it is the only one waiting at its level;
      // the backlog goes in zips.
      size_t cap = std::min(batch_cap_, kZipMaxFiles);
      while (!queue_.empty() && take.size() < cap) {
        take.push_back(queue_.front());
        queue_.pop_front();
      }
      for (const Item& i : take) sending_.insert(i.path);
      client_id = client_id_;
    }
    notify();

    // Read each one; the ones the record already settles (a copy under another name, or compressed since) are
    // marked without sending.
    struct Ready { Item item; std::string sha, name; std::vector<uint8_t> slp; int64_t mtime = 0; uint64_t size = 0; };
    std::vector<Ready> ready;
    std::vector<Item> later;     // did not fit this request: first in the queue again
    std::vector<Item> waiting;   // a recording still being written: behind the rest
    size_t bytes = 0;
    for (size_t idx = 0; idx < take.size(); ++idx) {
      Item& item = take[idx];
      Ready r;
      r.item = item;
      std::error_code ec;
      const std::filesystem::path fp = std::filesystem::u8path(item.path);
      r.size = std::filesystem::file_size(fp, ec);
      r.mtime = ec ? 0 : (int64_t)std::filesystem::last_write_time(fp, ec).time_since_epoch().count();
      if (ec || !cfg_.reader || !cfg_.reader(item.path, r.slp) || !slp_header(r.slp.data(), r.slp.size())) {
        std::lock_guard<std::mutex> lock(m_);
        sending_.erase(item.path);
        failed_paths_[item.path] = r.mtime;   // read again once the file changes
        continue;
      }
      if (!slp_finished(r.slp)) {
        const auto age = std::filesystem::file_time_type::clock::now() - std::filesystem::last_write_time(fp, ec);
        if (ec || age < std::chrono::milliseconds(kIncompleteGraceMs)) { waiting.push_back(item); continue; }
      }
      r.sha = sha256_hex(r.slp);
      {
        std::lock_guard<std::mutex> lock(m_);
        paths_[item.path] = PathEntry{r.sha, r.size, r.mtime};
        failed_paths_.erase(item.path);
        const auto known = replays_.find(r.sha);
        if (known != replays_.end() && settled(known->second.state, production_seen_) && item.priority != Priority::Manual) {
          sending_.erase(item.path);
          dirty_ = true;
          continue;
        }
        if (known != replays_.end() && (known->second.state == State::Sent || known->second.state == State::InLunar)) {
          sending_.erase(item.path);
          dirty_ = true;
          continue;
        }
      }
      if (r.slp.size() > kMaxReplayBytes) {
        settle(item.path, r.sha, State::Rejected, "too_large", {});
        continue;
      }
      // The zip's byte limit: what does not fit waits for the next request.
      if (!ready.empty() && bytes + r.slp.size() > kZipMaxBytes) {
        later.push_back(item);
        for (size_t rest = idx + 1; rest < take.size(); ++rest) later.push_back(take[rest]);
        break;
      }
      // The same bytes twice in one request: Lunar would call the second a duplicate of the first.
      if (std::any_of(ready.begin(), ready.end(), [&](const Ready& o) { return o.sha == r.sha; })) {
        std::lock_guard<std::mutex> lock(m_);
        sending_.erase(item.path);
        later.push_back(item);
        continue;
      }
      bytes += r.slp.size();
      ready.push_back(std::move(r));
    }
    {
      std::lock_guard<std::mutex> lock(m_);
      for (auto it = later.rbegin(); it != later.rend(); ++it) { sending_.erase(it->path); queue_.push_front(*it); }
      for (const Item& i : waiting) { sending_.erase(i.path); queue_.push_back(i); }
      // Only recordings still being written were left: look again in a few seconds, not in a tight loop.
      if (ready.empty() && !waiting.empty()) next_at_ = cfg_.now_ms() + 3000;
    }
    if (ready.empty()) { save_ledger_if_dirty(); notify(); return !take.empty(); }

    // The request.
    std::vector<uint8_t> zip;
    Request req;
    req.client_id = client_id;
    req.user_agent = cfg_.user_agent;
    if (ready.size() == 1) {
      ready[0].name = safe_name(utf8(std::filesystem::u8path(ready[0].item.path).filename()));
      req.filename = ready[0].name;
      req.body = &ready[0].slp;
    } else {
      std::vector<ZipEntry> entries;
      for (Ready& r : ready) {
        r.name = r.sha.substr(0, 16) + "_" + safe_name(utf8(std::filesystem::u8path(r.item.path).filename()));
        entries.push_back(ZipEntry{r.name, &r.slp});
      }
      zip = store_zip(entries);
      req.filename = "melee-unlocked-replays.zip";
      req.body = &zip;
    }
    const Reply reply = cfg_.transport ? cfg_.transport(req) : Reply{};
    const Answer a = parse_answer(reply.status, reply.body, reply.retry_after);

    std::lock_guard<std::mutex> lock(m_);
    const int64_t now = cfg_.now_ms();
    for (const Ready& r : ready) sending_.erase(r.item.path);
    auto requeue_all = [&] {
      for (auto it = ready.rbegin(); it != ready.rend(); ++it) queue_.push_front(it->item);
    };
    if (a.http == 202) {
      closed_ = false;
      last_error_.clear();
      backoff_ms_ = 0;
      batch_cap_ = kZipMaxFiles;
      if (!a.sandbox && !production_seen_) {
        // Uploads are real now: what the sandbox only checked goes again.
        production_seen_ = true;
        dirty_ = true;
      }
      for (const Ready& r : ready) {
        const FileResult* fr = nullptr;
        for (const FileResult& f : a.files)
          if ((!f.sha256.empty() && f.sha256 == r.sha) || f.name == r.name) { fr = &f; break; }
        if (!fr && ready.size() == 1 && a.files.size() == 1) fr = &a.files[0];
        if (!fr) { queue_.push_back(r.item); continue; }   // no answer for it: again later
        if (fr->status == "accepted") settle_locked(r.item.path, r.sha, a.sandbox ? State::Sandbox : State::Sent, {}, a.batch_id);
        else if (fr->status == "duplicate" && fr->reason == "already_in_database") settle_locked(r.item.path, r.sha, State::InLunar, {}, fr->replay_id);
        else if (fr->status == "duplicate") queue_.push_back(r.item);   // same as another file of this request: settled with it next time
        else if (fr->status == "rejected") settle_locked(r.item.path, r.sha, State::Rejected, fr->reason.empty() ? "rejected" : fr->reason, {});
        else queue_.push_back(r.item);
      }
      next_at_ = now + kRequestGapMs;
    } else if ((a.http == 413 || (a.http == 400 && a.code == "invalid_replay") || a.http == 415) && ready.size() > 1) {
      // The whole zip was refused: halve the batches until the one that cannot go is found alone.
      batch_cap_ = std::max<size_t>(1, ready.size() / 2);
      requeue_all();
      next_at_ = now + kRequestGapMs;
    } else if (a.http == 413 || a.http == 415 || (a.http == 400 && a.code == "invalid_replay")) {
      settle_locked(ready[0].item.path, ready[0].sha, State::Rejected, a.code.empty() ? "refused" : a.code, {});
      next_at_ = now + kRequestGapMs;
    } else if (a.http == 503 && a.code == "uploads_closed") {
      closed_ = true;
      last_error_ = a.error.empty() ? "Lunar Melee uploads are closed for now." : a.error;
      requeue_all();
      next_at_ = now + kClosedRetryMs;
    } else if (a.http == 400 && a.code == "invalid_client") {
      client_id_ = make_uuid4();   // never expected: the id is made here as a UUID
      dirty_ = true;
      last_error_ = a.error;
      requeue_all();
      next_at_ = now + kRequestGapMs;
    } else {
      // 429, 503 busy or maintenance, 5xx, no answer: wait (Retry-After when given), longer each time.
      // Lunar's Retry-After is followed as given; without one, each wait is twice the last (30 s up to 10 min).
      if (a.retry_after <= 0) backoff_ms_ = backoff_ms_ ? std::min<int64_t>(backoff_ms_ * 2, 10 * 60 * 1000) : 30 * 1000;
      const int64_t wait = a.retry_after > 0 ? (int64_t)a.retry_after * 1000 : backoff_ms_;
      last_error_ = a.http == 0 ? "Lunar Melee could not be reached." : a.error.empty() ? "Lunar Melee answered " + std::to_string(a.http) + "." : a.error;
      requeue_all();
      next_at_ = now + std::max<int64_t>(wait, kRequestGapMs);
    }
    std::stable_sort(queue_.begin(), queue_.end(), [](const Item& x, const Item& y) { return (int)x.priority < (int)y.priority; });
    save_ledger_locked();
    if (cfg_.wake) cfg_.wake();
    return true;
  }

  // Tests.
  std::string client_id() const { std::lock_guard<std::mutex> lock(m_); return client_id_; }
  bool production_seen() const { std::lock_guard<std::mutex> lock(m_); return production_seen_; }
  std::vector<std::pair<std::string, Priority>> queue_snapshot() const {
    std::lock_guard<std::mutex> lock(m_);
    std::vector<std::pair<std::string, Priority>> out;
    for (const Item& i : queue_) out.emplace_back(i.path, i.priority);
    return out;
  }
  int64_t next_at() const { std::lock_guard<std::mutex> lock(m_); return next_at_; }

 private:
  struct Item { std::string path; Priority priority; int64_t mtime; };
  struct ReplayEntry { State state = State::None; std::string reason, id; int64_t time = 0; };
  struct PathEntry { std::string sha; uint64_t size = 0; int64_t mtime = 0; };

  void notify() { if (cfg_.wake) cfg_.wake(); }
  bool in_queue_locked(const std::string& path) const {
    return std::any_of(queue_.begin(), queue_.end(), [&](const Item& i) { return i.path == path; });
  }
  State state_locked(const std::string& path) const {
    if (sending_.count(path)) return State::Uploading;
    if (in_queue_locked(path)) return State::Queued;
    const auto p = paths_.find(path);
    if (p != paths_.end()) {
      const auto r = replays_.find(p->second.sha);
      if (r != replays_.end()) return r->second.state;
    }
    if (failed_paths_.count(path)) return State::Failed;
    return State::None;
  }
  void settle(const std::string& path, const std::string& sha, State s, const std::string& reason, const std::string& id) {
    std::lock_guard<std::mutex> lock(m_);
    sending_.erase(path);
    settle_locked(path, sha, s, reason, id);
  }
  void settle_locked(const std::string& path, const std::string& sha, State s, const std::string& reason, const std::string& id) {
    ReplayEntry& e = replays_[sha];
    e.state = s;
    e.reason = reason;
    if (!id.empty()) e.id = id;
    e.time = (int64_t)std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    if (s == State::Sent || s == State::Sandbox) ++sent_session_;
    else if (s == State::InLunar) ++in_lunar_session_;
    else if (s == State::Rejected) ++rejected_session_;
    (void)path;
    dirty_ = true;
  }
  std::string status_text_locked(const Status& s) const {
    auto plural = [](size_t n, const char* one) { return std::to_string(n) + " " + one + (n == 1 ? "" : "s"); };
    const size_t waiting = s.queued + s.sending;
    if (s.closed)
      return "Lunar Melee uploads are closed for now" + (waiting ? ": " + plural(waiting, "replay") + " waiting" : std::string()) +
             ". Trying again in " + std::to_string((s.retry_in_ms + 59999) / 60000) + " min.";
    if (!s.last_error.empty() && s.retry_in_ms > 0)
      return s.last_error + " Trying again in " + std::to_string((s.retry_in_ms + 999) / 1000) + " s.";
    if (s.sending) return "Uploading " + plural(s.sending, "replay") + " to Lunar Melee" + (s.queued ? " (" + std::to_string(s.queued) + " more waiting)." : std::string("."));
    if (s.queued) return "Lunar Melee: " + plural(s.queued, "replay") + " waiting to upload.";
    if (s.sent_session || s.in_lunar_session)
      return "Lunar Melee: " + plural(s.sent_session, "replay") + " uploaded" +
             (s.in_lunar_session ? ", " + std::to_string(s.in_lunar_session) + " already there" : std::string()) + ".";
    return s.enabled ? "Lunar Melee: every replay is uploaded." : std::string();
  }

  void run() {
    std::unique_lock<std::mutex> lock(m_);
    int64_t last_scan = -1;
    while (!stop_) {
      const int64_t now = cfg_.now_ms();
      const int64_t scan_every = game_running_ ? 4000 : 60000;
      if (enabled_ && (scan_due_ || last_scan < 0 || now - last_scan >= scan_every)) {
        lock.unlock();
        scan();
        lock.lock();
        last_scan = cfg_.now_ms();
        continue;
      }
      if (!queue_.empty() && now >= next_at_) {
        lock.unlock();
        step();
        lock.lock();
        continue;
      }
      int64_t wait = enabled_ ? std::max<int64_t>(50, last_scan + scan_every - now) : 60000;
      if (!queue_.empty()) wait = std::min(wait, std::max<int64_t>(50, next_at_ - now));
      cv_.wait_for(lock, std::chrono::milliseconds(wait));
    }
  }

  // ------------------------------------------------------------ the record (User/lunar-uploads.json)
  void load_ledger() {
    std::ifstream f(std::filesystem::u8path(cfg_.ledger_path), std::ios::binary);
    if (f) {
      const auto j = nlohmann::json::parse(f, nullptr, false);
      if (j.is_object()) {
        if (const auto it = j.find("clientId"); it != j.end() && it->is_string()) client_id_ = it->get<std::string>();
        if (const auto it = j.find("productionSeen"); it != j.end() && it->is_boolean()) production_seen_ = it->get<bool>();
        if (const auto it = j.find("replays"); it != j.end() && it->is_object())
          for (auto r = it->begin(); r != it->end(); ++r) {
            if (!r.value().is_object()) continue;
            ReplayEntry e;
            e.state = state_from(r.value().value("state", std::string()));
            if (e.state == State::None) continue;
            e.reason = r.value().value("reason", std::string());
            e.id = r.value().value("id", std::string());
            e.time = r.value().value("time", (int64_t)0);
            replays_[r.key()] = e;
          }
        if (const auto it = j.find("paths"); it != j.end() && it->is_object())
          for (auto p = it->begin(); p != it->end(); ++p) {
            if (!p.value().is_object()) continue;
            paths_[p.key()] = PathEntry{p.value().value("sha256", std::string()), p.value().value("size", (uint64_t)0), p.value().value("mtime", (int64_t)0)};
          }
      }
    }
    if (client_id_.size() != 36) { client_id_ = make_uuid4(); dirty_ = true; }
  }
  void save_ledger_if_dirty() { std::lock_guard<std::mutex> lock(m_); save_ledger_locked(); }
  void save_ledger_locked() {
    if (!dirty_ || cfg_.ledger_path.empty()) return;
    nlohmann::json j;
    j["version"] = 1;
    j["clientId"] = client_id_;
    j["productionSeen"] = production_seen_;
    nlohmann::json& reps = j["replays"] = nlohmann::json::object();
    for (const auto& [sha, e] : replays_) {
      nlohmann::json o{{"state", state_name(e.state)}, {"time", e.time}};
      if (!e.reason.empty()) o["reason"] = e.reason;
      if (!e.id.empty()) o["id"] = e.id;
      reps[sha] = o;
    }
    nlohmann::json& ps = j["paths"] = nlohmann::json::object();
    for (const auto& [path, e] : paths_) ps[path] = {{"sha256", e.sha}, {"size", e.size}, {"mtime", e.mtime}};
    const std::filesystem::path target = std::filesystem::u8path(cfg_.ledger_path);
    std::error_code ec;
    std::filesystem::create_directories(target.parent_path(), ec);
    const std::filesystem::path tmp = target.string() + ".tmp";
    {
      std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
      if (!out) return;
      out << j.dump(1);
      if (!out) return;
    }
    std::filesystem::rename(tmp, target, ec);
    if (ec) { std::filesystem::remove(target, ec); std::filesystem::rename(tmp, target, ec); }
    if (!ec) dirty_ = false;
  }

  Config cfg_;
  mutable std::mutex m_;
  std::condition_variable cv_;
  std::thread worker_;
  bool stop_ = false;
  bool enabled_ = false;
  bool game_running_ = false;
  bool scan_due_ = true;
  bool first_scan_done_ = false;
  std::set<std::string> known_at_start_;
  std::vector<std::filesystem::path> roots_;
  std::deque<Item> queue_;
  std::set<std::string> sending_;
  std::map<std::string, int64_t> failed_paths_;   // could not be read, at this file time
  std::map<std::string, ReplayEntry> replays_;   // by SHA-256 of the .slp bytes
  std::map<std::string, PathEntry> paths_;       // path -> its hash, size and time when it was read
  std::string client_id_;
  bool production_seen_ = false;
  bool dirty_ = false;
  bool closed_ = false;
  std::string last_error_;
  int64_t next_at_ = 0;
  int64_t backoff_ms_ = 0;
  size_t batch_cap_ = kZipMaxFiles;
  size_t sent_session_ = 0, in_lunar_session_ = 0, rejected_session_ = 0;
};

// The launchers' status bar hears two things: Lunar is closed, and a run of uploads has ended. The lines are English
// templates ({count}, {already}) handed to `tx`, the launcher's translator, so lang/<code>.txt can carry them.
// Empty when there is nothing to say.
template <class Tx>
std::string bar_line(const Uploader::Status& s, Tx&& tx) {
  auto put = [](std::string text, const char* name, size_t n) {
    const std::string key = std::string("{") + name + "}";
    for (size_t at; (at = text.find(key)) != std::string::npos;) text.replace(at, key.size(), std::to_string(n));
    return text;
  };
  const size_t waiting = s.queued + s.sending;
  if (s.closed) {
    if (!waiting) return tx("Lunar Melee uploads are closed for now.");
    return put(tx(waiting == 1 ? "Lunar Melee uploads are closed for now: 1 replay waiting."
                               : "Lunar Melee uploads are closed for now: {count} replays waiting."), "count", waiting);
  }
  if (waiting || (!s.sent_session && !s.in_lunar_session)) return std::string();
  if (!s.in_lunar_session)
    return put(tx(s.sent_session == 1 ? "Lunar Melee: 1 replay uploaded." : "Lunar Melee: {count} replays uploaded."), "count",
               s.sent_session);
  return put(put(tx("Lunar Melee: {count} replays uploaded, {already} already there."), "count", s.sent_session), "already",
             s.in_lunar_session);
}

}  // namespace lunar
