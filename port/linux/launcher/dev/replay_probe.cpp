// Drives the core replay functions headless, as the Replays and Stats pages do, on a real replay folder.
//   replay_probe <game folder> <replay folder>
// Lists, searches, sorts, reads stats, compresses and uncompresses one replay, queues two, and starts one in the game.
#include "launcher_core.h"
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>

static void sleep_ms(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  using namespace core::replays;
  core::settings::set_dir(argv[1]);
  core::settings::load_ini();
  refresh();
  for (int i = 0; i < 600 && scanning(); ++i) sleep_ms(50);
  std::printf("folder %s: %zu replays\n", replay_dir().c_str(), total());
  auto rows = snapshot("", false);
  int known = 0;
  for (const auto& r : rows) known += r.sides.size() >= 2 && !r.stage.empty() && r.frames != -123;
  std::printf("listed %zu, with players, stage and length read: %d\n", rows.size(), known);
  if (rows.empty()) return 1;
  for (size_t i = 0; i < rows.size() && i < 3; ++i)
    std::printf("  %s | %s | %s | %s | %s\n", rows[i].date.c_str(), rows[i].players.c_str(), rows[i].stage.c_str(),
                rows[i].duration.c_str(), rows[i].file_name.c_str());
  const auto longest = snapshot("", false, Sort::Longest), shortest = snapshot("", false, Sort::Shortest);
  std::printf("longest %s (%s), shortest %s (%s), hide short: %zu left\n", longest[0].file_name.c_str(), longest[0].duration.c_str(),
              shortest[0].file_name.c_str(), shortest[0].duration.c_str(), snapshot("", true).size());
  const std::string search = rows[0].stage;
  std::printf("search \"%s\": %zu\n", search.c_str(), snapshot(search, false).size());
  load_stats(rows[0].path);
  for (int i = 0; i < 400 && stats().loading; ++i) sleep_ms(50);
  const auto s = stats();
  std::printf("stats %s: valid %d, stats %d, %s on %s, %zu players, winner %d\n", s.info.path.filename().c_str(), s.info.valid,
              s.info.stats_loaded, s.info.version.c_str(), s.info.stage.c_str(), s.info.players.size(), s.info.winner);
  for (const auto& p : s.info.players)
    std::printf("  %s (%s): %d kills, %.0f%% done, %d openings, %zu punishes, L-cancel %d/%d, %d inputs\n", p.name.c_str(),
                launcher::replay::character_name(p.character), p.kills, p.damage_done, p.openings, p.conversions.size(),
                p.l_success, p.l_success + p.l_fail, p.inputs);
  start_batch(true);
  for (int i = 0; i < 1200 && batch().running; ++i) sleep_ms(50);
  auto b = batch();
  std::printf("compress all: %d of %d, %d failed\n", b.done, b.total, b.failed);
  refresh();
  for (int i = 0; i < 600 && scanning(); ++i) sleep_ms(50);
  int slpz = 0;
  for (const auto& r : snapshot("", false)) slpz += r.compressed;
  std::printf("listed as .slpz: %d\n", slpz);
  start_batch(false);
  for (int i = 0; i < 1200 && batch().running; ++i) sleep_ms(50);
  b = batch();
  std::printf("uncompress all: %d of %d, %d failed\n", b.done, b.total, b.failed);
  refresh();
  for (int i = 0; i < 600 && scanning(); ++i) sleep_ms(50);
  rows = snapshot("", false);
  toggle_queue(rows[0].path);
  toggle_queue(rows[1].path);
  std::printf("queue: %zu (first queued %d)\n", queue().size(), queued(rows[0].path));
  clear_queue();
  const Start st = start(rows[0].path);
  std::printf("watch %s: %s\n", rows[0].file_name.c_str(), st == Start::Started ? "started" : st == Start::Skipped ? "skipped" : "failed");
  for (int i = 0; i < 100; ++i) { sleep_ms(100); if (core::game::playing()) break; }
  std::printf("game playing: %d\n", core::game::playing());
  sleep_ms(15000);
  std::printf("game still playing after 15 s: %d\n", core::game::playing());
  core::shutdown();
  return st == Start::Started ? 0 : 1;
}
