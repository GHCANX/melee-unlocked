"""Fresh Squad sends immutable RulesX, then Start waits for a real guest acknowledgement."""
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
source = (root / 'sourceport/game/include/mu_friends4_css.inc').read_text(encoding='utf-8')
start = source.index('static void mu_f4_rules_x(void)')
stop = source.index('\n}\n', start) + 2
body = source[start:stop]

native = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "mu_lobby_wire.h"

typedef uint8_t u8;
typedef uint64_t u64;
struct GamePrefs { unsigned char item_freq; u64 item_mask; };
typedef struct { int damage_ratio; } GameRules;
static struct GamePrefs prefs;
static GameRules rules;
static struct { struct { unsigned mode, flags; } view;
                int mode_pending, rules_x_sent_ok;
                unsigned char rules_x_sent[MU_LOBBY_RULES_X_SIZE]; } mu_f4;
static int host = 1, sent = 0, test_reads = 0;
static unsigned char packet[1+MU_LOBBY_RULES_X_SIZE];
static int mu_f4_host(void) { return host; }
static int mu_f4_doubles(void) { return 0; }
static struct GamePrefs* gmMainLib_GetGamePrefs(void) { return &prefs; }
static GameRules* gmMainLib_GetGameRules(void) { return &rules; }
static int mu_f4_send(const unsigned char* b, unsigned sz) {
    assert(sz == sizeof packet && b[0] == MU_LOBBY_OP_RULES_X);
    memcpy(packet, b, sz);
    ++sent;
    return 1;
}
const char* mu_test_getenv(const char* name) {
    assert(strcmp(name, "MELEE_TEST_LOBBY_ITEMS") == 0);
    ++test_reads;
    return "3:15:0123456789abcdef";
}
static void fn_801640B0(u64* mask) { *mask = prefs.item_mask; }
static int mu_assist_room_options(void) { return 0x7F; } /* every standard allowance test bit */
#define OSReport(...) ((void)0)
''' + body + r'''
int main(void) {
    unsigned i;
    mu_f4.view.flags = MU_LOBBY_F_BETA;
    mu_f4_rules_x();
    assert(sent == 1 && test_reads == 1 && packet[1] == 3 && packet[10] == 15 && packet[11] == 0x7F);
    assert(packet[2] == 0x01 && packet[9] == 0xEF);
    mu_f4.view.mode = MU_LOBBY_M_SQUAD;
    mu_f4_rules_x(); /* replace any stale FFA data; a brand-new host sends the same */
    assert(sent == 2 && test_reads == 1 && packet[1] == 0xFF && packet[10] == 10 && packet[11] == 0);
    for (i = 2; i <= 9; ++i) assert(packet[i] == 0);
    assert(prefs.item_freq == 3 && rules.damage_ratio == 15);
    mu_f4_rules_x();
    assert(sent == 2);
    mu_f4.rules_x_sent_ok = 0;
    mu_f4_rules_x();
    assert(sent == 3);
    host = 0;
    mu_f4_rules_x();
    assert(sent == 3 && !mu_f4.rules_x_sent_ok);
    for (i = 1; i < sizeof packet; ++i) printf("%s%u", i == 1 ? "" : ",", packet[i]);
    return 0;
}
'''

model = r'''
#include "yougame_lobby.h"
#include <cassert>
#include <cstdio>

using namespace yougame::lobby;
int main() {
    Session::Options opt;
    opt.me = "host";
    opt.party_home = true;
    Session room(opt);
    room.squad_admission(std::string(64, 'e'));
    json seats = json::array();
    for (int i = 0; i < 2; ++i) {
        const int first = i * 4;
        seats.push_back({{"seat",i},{"id",i?"guest":"host"},{"kind","human"},
                         {"lineup",lineup_json({{first,0,0},{first+1,0,0},{first+2,0,0},{first+3,0,0}})}});
    }
    for (int i = 2; i < kSeatsMax; ++i) seats.push_back({{"seat",i},{"kind","open"}});
    json state = {{"t",kType},{"v",1},{"op","state"},{"rev",3},{"host",0},{"mode","squad"},
                  {"friends",friends_declaration_json()},{"squadProtocol",1},{"seats",seats},
                  {"rules",{{"teams",false},{"friendlyFire",false},{"mode","stock"},
                            {"stocks",4},{"minutes",8},{"pause",false},{"squad",true}}},
                  {"setup",nullptr}};
    assert(room.receive(state) && room.is_host() && room.state().rules.squad);
    assert(room.squad_available() && !room.search_fits());
    assert(room.state().seats[0].picked && room.state().seats[1].picked);
    assert(room.can_start() == StartBlock::RulesSync && !room.start(3));
    room.set_host_connection("h");
    room.set_room_participants(json::array({{{"id","host"},{"connectionId","h"},{"localIndex",0}},
                                           {{"id","guest"},{"connectionId","g"},{"localIndex",0}}}));
    const Session::RulesX canonical{{WIRE_VALUES}};
    assert(room.set_rules_x(canonical));
    assert(room.can_start() == StartBlock::RulesSync);
    const auto ack = [](const char* con, int rev) {
        return json{{"t","msg"},{"from",con},{"d",{{"kind","mu-rules-x-ack"},{"v",1},{"id","guest"},{"rev",rev}}}};
    };
    assert(room.receive(ack("not-the-guest",1)) && room.can_start() == StartBlock::RulesSync);
    assert(room.receive(ack("g",2)) && room.can_start() == StartBlock::RulesSync);
    assert(room.receive(ack("g",1)) && room.can_start() == StartBlock::None && room.start(3));
    Session::RulesX frozen;
    int64_t rev = 0;
    assert(room.rules_x_for_setup(&frozen,&rev) && frozen == canonical && rev == 1);
    std::puts("PASS: fresh Squad publishes clean rules and only the authenticated current guest ACK starts play");
}
'''

cc = os.environ.get('CC', 'gcc')
cxx = os.environ.get('CXX', 'g++')
abi = '-I' + str(root / 'port/runtime/abi')
static = ['-static'] if os.name == 'nt' else []
with tempfile.TemporaryDirectory(prefix='squad-rules-x-') as tmp:
    d = Path(tmp)
    one, two = d/'native.c', d/'model.cpp'
    one.write_text(native)
    subprocess.run([cc, '-std=c11', abi, *static, str(one), '-o', str(d/'native.exe')], check=True)
    values = subprocess.check_output([str(d/'native.exe')], text=True)
    assert values == '255,0,0,0,0,0,0,0,0,10,0', values
    two.write_text(model.replace('WIRE_VALUES', values))
    subprocess.run([cxx, '-std=c++17', '-DMU_SQUAD=1', abi, '-I'+str(root/'port/runtime/hle'),
                    '-I'+str(root/'port/third_party'), *static, str(two), '-o', str(d/'model.exe')], check=True)
    subprocess.run([str(d/'model.exe')], check=True)
