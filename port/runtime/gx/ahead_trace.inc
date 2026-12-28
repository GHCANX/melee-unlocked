// Test builds only (MU_AHEAD_TRACE): a renderer that draws nothing. Every tick is posed at three fixed moments, as 1.1.18
// does and with the look ahead, and the last one is compared with where the game went (SubFrameSolver::truth_trace).
namespace {
class TraceBackend final : public Backend {
  FrameQueue queue;
  std::thread worker;
  void loop() {
    const std::string path = std::getenv("MELEE_TRUTH_TRACE");
    SubFrameSolver with, without; with.truth = std::fopen((path + ".new").c_str(), "w"); without.truth = std::fopen((path + ".old").c_str(), "w");
    std::vector<DrawMatrices> out;
    Frame frames[2], ahead; int cur = -1; bool have_prev = false, due = false; double cost[3] = {}; uint64_t runs = 0, taken = 0;
    const auto late = [&](std::shared_ptr<const CorrectedScene> next) {
      const double b0 = host::now_seconds();
      static uint64_t told = 0; if (++told < 40) host::log("look ahead test: frame %llu late, scene %d (of %llu), joints %zu", (unsigned long long)frames[cur].sequence, next ? 1 : 0, next ? (unsigned long long)next->shown_sequence : 0ull, next ? next->joints.size() : 0);
      if (next && rebase_ahead(&frames[cur ^ 1], frames[cur], std::move(next), ahead)) { with.set_ahead(&ahead); ++taken; }
      const double b1 = host::now_seconds();
      for (double at : {0.49, 0.92}) { with.build(at, false, out, true); with.present_shown(); }
      cost[1] += b1 - b0; cost[2] += host::now_seconds() - b1;
      if (++runs % 600 == 0) host::log("look ahead test: a pose %.3f ms without, %.3f with; the next frame taken in %.3f ms, %llu of %llu ticks", cost[0] * 500 / runs, cost[2] * 500 / runs, cost[1] * 1000 / std::max<uint64_t>(1, taken), (unsigned long long)taken, (unsigned long long)runs);
      due = false;
    };
    set_subframes_active(true); set_authored_capture_wanted(true); set_predict_owners(true);
    for (;;) {
      if (cur >= 0) prepare_rebase(frames[cur]);
      if (due) if (auto next = take_ahead(frames[cur].sequence)) late(std::move(next));
      if (!queue.wait_available(std::chrono::microseconds(300))) { if (queue.drained()) break; continue; }
      if (due) late(take_ahead(frames[cur].sequence));
      Frame incoming; if (!queue.try_pop(incoming)) continue;
      const int next = cur < 0 ? 0 : cur ^ 1;
      queue.recycle(std::move(frames[next])); frames[next] = std::move(incoming);
      have_prev = cur >= 0 && !frames[next].hard_cut;
      if (have_prev && frames[next].correction) rebase_previous(frames[cur], frames[next]);
      cur = next;
      const bool match = frame_in_match(frames[cur]);
      set_look_ahead_wanted(match);
      with.set_menu_mode(!match); without.set_menu_mode(!match);
      for (SubFrameSolver* s : {&with, &without}) s->set_frames(have_prev ? &frames[cur ^ 1] : nullptr, &frames[cur]);
      if (!have_prev || !match) continue;
      for (SubFrameSolver* s : {&with, &without}) { s->build(0.06, false, out, true); s->present_shown(); }
      const double b0 = host::now_seconds();
      for (double at : {0.49, 0.92}) { without.build(at, false, out, true); without.present_shown(); }
      cost[0] += host::now_seconds() - b0; due = true;
    }
    std::fclose(with.truth); std::fclose(without.truth);
  }
 public:
  TraceBackend() : worker([this] { loop(); }) {}
  ~TraceBackend() override { queue.finish(); worker.join(); }
  void submit_frame(const Frame& frame) override { queue.push(frame); }
  void submit_and_recycle(Frame& frame) override { queue.push_and_recycle(frame); }
};
}  // namespace
Backend* trace_backend() { static TraceBackend b; return &b; }
