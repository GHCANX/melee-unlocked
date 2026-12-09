// SPDX-License-Identifier: GPL-2.0-or-later
#include "launcher_watch_directory.h"
#include <cassert>
int main() {
  using launcher::watch_directory::parse;
  assert(!parse("not a response").valid);
  assert(!parse(R"({"matches":null})").valid);
  assert(parse(R"({"matches":[]})").valid && parse(R"({"matches":[]})").matches.empty());
  const auto listing = parse(R"({"matches":[
    {"room":"bad room","friend":{"name":"not usable"}},
    {"room":123,"friend":{"name":"not a code"}},
    {"room":"mfr01abcde29","friend":null},
    {"room":"mfr01abcde29","friend":{"name":false}},
    {"room":"mfr01abcde29","friend":{"name":"Player One"},"mode":"squad"},
    {"room":"mfr01abcde29","friend":{"username":"duplicate"},"mode":"teams"},
    {"room":"mfr02abcde29","friend":{"username":"PLAYER#123"},"mode":"doubles"},
    {"room":"mfr03abcde29","friend":{"name":"Unknown"},"mode":null}
  ]})");
  assert(listing.valid && listing.matches.size() == 3);
  assert(listing.matches[0].room == "mfr01abcde29" && listing.matches[0].name == "Player One");
  assert(listing.matches[0].mode == "Squad Strike");
  assert(listing.matches[1].name == "PLAYER#123" && listing.matches[1].mode == "Teams");
  assert(listing.matches[2].mode == "Friends match");
}
