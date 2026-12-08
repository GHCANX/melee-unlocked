"""Source and controller-route regression checks for the in-game main-menu lobby beta."""

from pathlib import Path
import os
import re
import shutil
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]
SHIM = (ROOT / 'sourceport/game/shim/mu_yg_panel.inc').read_text(encoding='utf-8')


def function(source, name):
    match = re.search(r'^(?:static )?(?:int|void) ' + name + r'\([^\n]+\)\n\{', source, re.M)
    if not match:
        raise AssertionError(f'{name} definition missing')
    end = source.index('\n}', match.end()) + 2
    return source[match.start():end]


class MainMenuLobbyTest(unittest.TestCase):
    def test_root_scene_calls_the_shared_panel_on_the_current_root_only(self):
        menu = (ROOT / 'sourceport/game/shim/mu_slippi_menu.c').read_text(encoding='utf-8')
        frame = function(menu, 'mu_slippi_menu_soon')
        self.assertIn('yg_forget();', frame)
        self.assertIn('yg_root_frame(HSD_GObj_CurrentInvokedProcGObj, idle);', frame)
        root = function(SHIM, 'yg_root_frame')
        self.assertIn('data->menu_kind == MENU_KIND_MAIN && mn_804A04F0.cur_menu == MENU_KIND_MAIN', root)
        self.assertIn('mu_slippi_menus_enabled()', root)
        self.assertIn('yg_beta_frame(data, idle);', root)
        panel = function(SHIM, 'yg_beta_frame')
        self.assertIn('idle && (root || online)', panel)
        self.assertIn('yg_ask(0x70, root ? 1 : -1, poll, sizeof poll)', panel)

    def test_native_menu_and_rebuild_patch_have_the_same_hook(self):
        patch = (ROOT / 'sourceport/patches/melee-native.patch').read_text(encoding='utf-8')
        self.assertIn('+    if (mu_yg_root_panel_input(buttons))', patch)
        path = ROOT / 'sourceport/extern/melee/src/melee/mn/mnmain.c'
        if not path.is_file():
            return  # source-only checkout, before the pinned decomp is prepared
        native = function(path.read_text(encoding='utf-8'), 'mn_8022DB10')
        self.assertLess(native.index('buttons = mn_80229624(4);'), native.index('mu_yg_root_panel_input(buttons)'))
        self.assertLess(native.index('mu_yg_root_panel_input(buttons)'), native.index('if (buttons & MenuInput_Confirm)'))

    def test_closing_panel_releases_focus_and_only_its_own_capture(self):
        page = (ROOT / 'port/runtime/hle/yg_page.cpp').read_text(encoding='utf-8')
        start = page.index('void closed() {')
        end = page.index('\n}', start)
        close = page[start:end]
        self.assertIn('if (g_model.area == 5) chat::capture_close();', close)
        self.assertIn('\n  g_model.area = 0;', close)
        self.assertIn('\n  g_model.focus = -1;', close)
        self.assertNotIn('else if (chat::capture_active()) chat::capture_close()', page)

    def test_main_menu_has_more_space_without_changing_online_geometry(self):
        renderer = function(SHIM, 'yg_beta_frame')
        self.assertIn('mu_yg_menu_layout(root, yg_layout)', renderer)
        self.assertIn('yg_place(0, placed.panel);', renderer)
        self.assertIn('yg_place(3, placed.carousel);', renderer)
        self.assertIn('yg_place(5, placed.join);', renderer)
        page = (ROOT / 'port/runtime/hle/yg_page.cpp').read_text(encoding='utf-8')
        self.assertIn('mu_yg_menu_layout(main_menu, m.layout)', page)
        self.assertIn('mu_yg_menu_pointer_x(main_menu, cx)', page)
        code = r'''
#include "mu_yg_menu_layout.h"
#define CHECK(e) do { if (!(e)) return __LINE__; } while (0)
int main(void) {
    MuYgMenuLayout original = mu_yg_menu_layout(0, 0), online_oj = mu_yg_menu_layout(0, 1);
    MuYgMenuLayout root = mu_yg_menu_layout(1, 0), root_oj = mu_yg_menu_layout(1, 1);
    CHECK(original.panel.x == 946 && original.panel.y == 373 && original.panel.w == 312);
    CHECK(original.panel.h == 510.0f * 290.0f / 360.0f * 1.075f);
    CHECK(online_oj.panel.h == 436.0f * 290.0f / 360.0f * 1.075f);
    CHECK(online_oj.carousel.y == original.carousel.y && online_oj.carousel.h == original.carousel.h);
    CHECK(original.join.h == 312.0f * 112.0f / 492.0f && original.panel.y - original.join.y - original.join.h > 3.9f);
    CHECK(root.panel.x == original.panel.x && root.panel.y == original.panel.y);
    CHECK(root.panel.w == 332 && root_oj.panel.w == root.panel.w);
    CHECK(root.panel.h > 459 && root.panel.y + root.panel.h < 850);
    CHECK(root.join.x == root.panel.x && root.join.w == root.panel.w);
    CHECK(root.panel.y - root.join.y - root.join.h > 3.9f && root.panel.y - root.join.y - root.join.h < 4.1f);
    CHECK(root.carousel.x == root.panel.x && root.carousel.w == root.panel.w);
    CHECK(root.carousel.y == root.panel.y + 39 * root.panel.h / 700);
    CHECK(root.carousel.h == 116 * root.panel.h / 700);
    CHECK(mu_yg_menu_pointer_x(0, 1265) == 1265);
    /* A screen cursor at physical 876 x 280 in the reference 960 x 720 window hits the
       new edge, not the old Online Play panel. Far enough right still misses. */
    CHECK(mu_yg_menu_contains(root.panel, mu_yg_menu_pointer_x(1, 876 * 1.5f), 280 * 1.5f));
    CHECK(mu_yg_menu_contains(root.join, mu_yg_menu_pointer_x(1, 876 * 1.5f), 225 * 1.5f));
    CHECK(!mu_yg_menu_contains(original.panel, mu_yg_menu_pointer_x(0, 876 * 1.5f), 280 * 1.5f));
    CHECK(!mu_yg_menu_contains(root.panel, mu_yg_menu_pointer_x(1, 900 * 1.5f), 280 * 1.5f));
    return 0;
}
'''
        self.compile_and_run(code, '-I' + str(ROOT / 'port/runtime/abi'))

    def test_controller_hands_stock_inputs_back_and_focuses_panel_explicitly(self):
        code = r'''
#include <stddef.h>
#include <stdint.h>
typedef uint32_t u32;
enum { MENU_KIND_MAIN, MENU_KIND_8 = 8, MU_SLP_MODE_UNRANKED = 1 };
enum { MenuInput_Up=1, MenuInput_Down=2, MenuInput_Left=4, MenuInput_Right=8, MenuInput_Confirm=16,
       MenuInput_AButton=32, MenuInput_Back=64, MenuInput_XButton=128, MenuInput_LTrigger=256, MenuInput_RTrigger=512 };
static struct { uint8_t cur_menu; uint16_t hovered_selection; } mn_804A04F0;
static struct { unsigned cooldown; } mn_804D6BC8;
static struct { int ok; } yg_img[1];
static int yg_active, yg_root, yg_area, yg_focus, yg_mouse_hover, yg_mouse_sound, yg_mouse_joined, yg_typed_sound;
static int request, arg, mouse_polls;
static void sfxMove(void) {} static void sfxBack(void) {} static void sfxForward(void) {}
static void pages_notice_show(const char* s) {(void)s;}
static int pages_ranked_row(void) {return -1;}
static int mu_slippi_menu_option(int r) {(void)r; return MU_SLP_MODE_UNRANKED;}
static u32 yg_mouse_buttons(void) {++mouse_polls; return MenuInput_Confirm;}
static int yg_ask(int op, int value, void* output, unsigned cap) {
    unsigned char* back = output;
    (void)cap;
    request = op; arg = value;
    if (op == 0x73) { back[0]=255; back[1] = value == 3 ? 1 : value == 0 ? 0 : yg_area; return 2; }
    if (op == 0x74) { back[0]=1; return 1; }
    return 0;
}
#define CHECK(e) do { if (!(e)) return __LINE__; } while (0)
'''
        code += function(SHIM, 'yg_beta_think') + '\n' + function(SHIM, 'mu_yg_root_panel_input')
        code += r'''
int main(void) {
    CHECK(!mu_yg_root_panel_input(MenuInput_XButton));
    CHECK(!mouse_polls);
    yg_active = 1; yg_root = 1; yg_img[0].ok = 1;
    CHECK(!mu_yg_root_panel_input(MenuInput_Confirm));
    CHECK(!request);  // stock A, not an off-panel mouse click
    CHECK(!mu_yg_root_panel_input(MenuInput_Back));
    CHECK(!mu_yg_root_panel_input(MenuInput_Down));
    CHECK(mu_yg_root_panel_input(MenuInput_RTrigger) && request == 0x72 && arg == 1);
    CHECK(mu_yg_root_panel_input(MenuInput_LTrigger) && request == 0x72 && arg == 0);
    CHECK(mu_yg_root_panel_input(MenuInput_XButton) && request == 0x73 && arg == 3 && yg_area == 1);
    CHECK(mu_yg_root_panel_input(MenuInput_Right) && request == 0x73 && arg == 5 && yg_area == 1);
    CHECK(mu_yg_root_panel_input(MenuInput_Confirm) && request == 0x74 && mn_804D6BC8.cooldown == 20);
    CHECK(mu_yg_root_panel_input(MenuInput_Back) && request == 0x73 && arg == 0 && yg_area == 0);
    CHECK(!mu_yg_root_panel_input(MenuInput_Back));
    CHECK(mu_yg_root_panel_input(MenuInput_Right) && request == 0x73 && arg == 3);
    mn_804A04F0.cur_menu = MENU_KIND_8;
    CHECK(!mu_yg_root_panel_input(MenuInput_Back));
    return 0;
}
'''
        self.compile_and_run(code)

    def compile_and_run(self, code, *flags):
        cc = os.environ.get('CC') or shutil.which('gcc') or shutil.which('clang')
        if not cc:
            self.skipTest('GNU-style C compiler not on PATH (set CC)')
        with tempfile.TemporaryDirectory() as temp:
            c, exe = Path(temp) / 'menu.c', Path(temp) / ('menu.exe' if os.name == 'nt' else 'menu')
            c.write_text(code, encoding='utf-8')
            built = subprocess.run([cc, '-std=c11', '-Wall', '-Wextra', '-Werror', *flags, str(c), '-o', str(exe)],
                                   capture_output=True, text=True)
            self.assertEqual(built.returncode, 0, built.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, f'C assertion at line {run.returncode}')


if __name__ == '__main__':
    unittest.main(verbosity=2)
