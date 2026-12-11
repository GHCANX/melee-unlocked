// The Online page of the ImGui launcher: the public peer lobby that Linux and Windows players share (the logic is in
// core/lobby_core.cpp). Included from launcher_imgui.cpp.
// SPDX-License-Identifier: GPL-2.0-or-later
namespace {
char g_chat_line[256] = "";

void page_online() {
  ImGui::TextWrapped("The Melee Unlocked lobby: players on Windows and Linux, on the same version, can chat and play Slippi Direct matches with each other.");
  const core::lobby::State state = core::lobby::state();
  if (!state.online) {
    if (!state.problem.empty()) ImGui::TextColored(ImVec4(1, 0.6f, 0.5f, 1), "%s", state.problem.c_str());
    if (ImGui::Button("Go online", ImVec2(200, 40))) core::lobby::go_online();
    return;
  }
  if (ImGui::Button("Leave the lobby")) { core::lobby::leave(); return; }
  ImGui::SameLine();
  ImGui::TextDisabled("%s", state.invite.c_str());
  ImGui::Columns(2, nullptr, true);
  ImGui::Text("Players");
  ImGui::BeginChild("players", ImVec2(0, -4), true);
  for (const auto& p : state.players) {
    ImGui::PushID(p.id.c_str());
    ImGui::Text("%s  %s", p.name.c_str(), p.code.c_str());
    ImGui::SameLine();
    const std::string ping = p.ping_ms >= 0 ? std::to_string(p.ping_ms) + " ms" : std::string();
    ImGui::TextDisabled("%s %s", p.build.c_str(), ping.c_str());
    ImGui::SameLine(ImGui::GetContentRegionAvail().x - 80);
    if (ImGui::SmallButton("Challenge")) core::lobby::challenge(p.id);
    ImGui::PopID();
  }
  ImGui::EndChild();
  ImGui::NextColumn();
  ImGui::Text("Requests");
  for (const auto& r : state.requests) {
    ImGui::PushID(r.id.c_str());
    ImGui::Text("%s %s (%s)", r.incoming ? "From" : "To", r.other.c_str(), r.state.c_str());
    if (r.state == "pending") {
      ImGui::SameLine();
      if (r.incoming && ImGui::SmallButton("Accept")) core::lobby::accept(r.id);
      ImGui::SameLine();
      if (ImGui::SmallButton(r.incoming ? "Decline" : "Cancel")) core::lobby::cancel(r.id);
    }
    ImGui::PopID();
  }
  ImGui::Separator();
  ImGui::Text("Chat");
  ImGui::BeginChild("chat", ImVec2(0, -40), true);
  for (const auto& m : state.chat) ImGui::TextWrapped("%s: %s", m.name.c_str(), m.text.c_str());
  if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) ImGui::SetScrollHereY(1.0f);
  ImGui::EndChild();
  ImGui::SetNextItemWidth(-70);
  const bool send = ImGui::InputText("##chat", g_chat_line, sizeof g_chat_line, ImGuiInputTextFlags_EnterReturnsTrue);
  ImGui::SameLine();
  if ((ImGui::Button("Send") || send) && g_chat_line[0]) {
    core::lobby::send_chat(g_chat_line);
    g_chat_line[0] = 0;
  }
  ImGui::Columns(1);
}
}  // namespace
