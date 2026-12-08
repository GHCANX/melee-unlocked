// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <string>
namespace chat::commands {
enum class Kind { Plain, Unknown, All, Team, Party, Public, Reply, Direct, Mute, Unmute, Help };
struct Line { Kind kind; std::string args, user; };
inline Line parse(const std::string& text) {
  if (text.empty() || text.front() != '/') return {Kind::Plain,text,{}};
  if (text.size() > 1 && text[1] == '/') return {Kind::Plain,text.substr(1),{}};
  const auto end=text.find(' ');
  auto verb=text.substr(1,end==std::string::npos ? end : end-1);
  for (auto& c:verb) if (c>='A' && c<='Z') c=char(c-'A'+'a');
  auto tail=end==std::string::npos ? end : text.find_first_not_of(' ',end);
  auto args=tail==std::string::npos ? std::string() : text.substr(tail);
  if (verb=="a" || verb=="all") return {Kind::All,args,{}};
  if (verb=="t" || verb=="team") return {Kind::Team,args,{}};
  if (verb=="pt" || verb=="party") return {Kind::Party,args,{}};
  if (verb=="p" || verb=="public" || verb=="g" || verb=="global") return {Kind::Public,args,{}};
  if (verb=="r" || verb=="reply") return {Kind::Reply,args,{}};
  if (verb=="mute") return {Kind::Mute,args,{}};
  if (verb=="unmute") return {Kind::Unmute,args,{}};
  if (verb=="help" || verb=="?") return {Kind::Help,{},{}};
  if (verb=="msg" || verb=="message" || verb=="dm" || verb=="tell" || verb=="w" || verb=="whisper") {
    const auto space=args.find(' ');
    auto user=args.substr(0,space);
    if (!user.empty() && user.front()=='@') user.erase(0,1);
    if (user.size()>64 || user.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-")!=std::string::npos) user.clear();
    tail=space==std::string::npos ? space : args.find_first_not_of(' ',space);
    return {Kind::Direct,tail==std::string::npos ? std::string() : args.substr(tail),user};
  }
  return {Kind::Unknown,{},{}};
}
}
