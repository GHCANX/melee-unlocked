/* Custom stage on stage select (this fork only). A "Custom stage" tile in the top-left corner of VS stage select
 * opens a list of the .sbstage files in Mods/StageBuilder/exports (then imports); D-Pad Up/Down picks one, A plays
 * it, B closes the list. The match then runs on the stage's host (Battlefield or Final Destination) with the VS
 * rules the players chose: the editor's base stage is served for the host's file (sb_base.c, sb_dvd_override) and
 * the module draws the stage's shapes with its live pool, with the editor shut (mu_gr_stagebuilder.c, sb_play_*).
 *
 * Offline only for now: online, both machines would need the same stage (a hash check and a download from the host
 * come later), so the tile is not offered there (mnstagesel.c only calls in here off the online screen). */
#include <mu_native.h>
#include <sysdolphin/baselib/sislib.h>
#include <sysdolphin/baselib/jobj.h>
#include <string.h>
#if defined(_WIN32) && !defined(_SSIZE_T_DEFINED)
#define _SSIZE_T_DEFINED
#endif
#include "../stagebuilder/sb_editor.h"

int snprintf(char* buffer, __SIZE_TYPE__ size, const char* format, ...); /* the host's (as sb_base.c) */

/* The tile: a stage icon of its own (mnstagesel.c builds it like the special row's icons and hands it over with
 * sb_sss_tile), in the empty strip left of the stage icons, with its name and hint under it and the list below.
 * Stage select's world coordinates, measured in game: 1 unit = 1.19% of the width, 2.13% of the height, 0,0 at the
 * centre; the cursor, normally clamped to x -27..27, may go left to SB_SSS_LEFT on this screen (mnstagesel.c). */
#define SB_SSS_LEFT (-39.5f) /* the cursor ring stays on screen */
#define SB_SSS_ICON_X (-35.0f)
#define SB_SSS_ICON_Y (15.5f)
#define SB_SSS_ICON_SCALE (1.6f) /* of a special-row icon; their hover frame is 0.8 */
#define SB_SSS_X0 (-39.8f)
#define SB_SSS_X1 (-30.2f)
#define SB_SSS_Y0 (11.8f)
#define SB_SSS_Y1 (19.2f)
#define SB_SSS_ART 2 /* the icon's picture: Battlefield's, the editor's home stage */
/* Text positions on the canvas: font_size 0.1, so 10 text units per world unit; text y grows downwards, and a
 * line's position is the top of its letters. */
#define SB_SSS_TX(x) ((x) * 10.0f)
#define SB_SSS_TY(y) (-(y) * 10.0f)
#define SB_SSS_NAME_Y (11.0f)
#define SB_SSS_HINT_Y (8.6f)
#define SB_SSS_LIST_Y (6.0f) /* the list's first row */
#define SB_SSS_ROW_H (2.0f)
#define SB_SSS_LABEL 16 /* characters of a stage name that fit the strip at the list's size */
#define SB_SSS_ROWS 8 /* list rows shown at once */
#define SB_SSS_MAX (2 * SB_IMPORT_MAX)

#define SB_PAD_DUP 0x0008u
#define SB_PAD_DDOWN 0x0004u
#define SB_PAD_A 0x0100u
#define SB_PAD_B 0x0200u

static char s_names[SB_SSS_MAX][SB_IMPORT_NAME];
static char s_paths[SB_SSS_MAX][96];
static int s_count;
static int s_open;
static int s_row;
static int s_top;
static int s_hover;
static HSD_Text* s_text; /* line 0 the tile's name, 1 its hint, 2.. the list, then "more" */
/* Stage select has no text canvas of its own (HSD_SisLib_803A5ACC faults on an empty camera list), so the list
 * gets one on stage select's camera, made the first time it draws: offline only, as the tile. */
static HSD_GObj* s_cam;
static int s_ctx = -1;
static HSD_JObj* s_icon; /* the tile's stage icon, NULL off the offline screen */
void mnStageSel_SbTileArt(HSD_JObj* jobj, int frame); /* mnstagesel.c: an icon's picture */
static char s_shown[SB_SSS_ROWS + 3][64];
/* A picked file is read once into a scratch editor first, for its host and to refuse a broken one. On the heap: the
 * game's image must stay inside the console's address window. */
void* sb_p_malloc(__SIZE_TYPE__ n) __asm__("malloc");
void sb_p_free(void* p) __asm__("free");

static void sb_sss_list(void)
{
    static const char* const dirs[2] = { SB_EXPORT_DIR, SB_IMPORT_DIR };
    s_count = 0;
    for (int d = 0; d < 2 && s_count < SB_SSS_MAX; d++) {
        uint32_t room = (uint32_t) (SB_SSS_MAX - s_count);
        uint32_t k = sb_list_sbstage(dirs[d], &s_names[s_count], room < SB_IMPORT_MAX ? room : SB_IMPORT_MAX);
        for (uint32_t i = 0; i < k; i++) {
            snprintf(s_paths[s_count + i], sizeof(s_paths[0]), "%s/%s", dirs[d], s_names[s_count + i]);
        }
        s_count += (int) k;
    }
}

/* Plain letters for the menu font: anything else becomes a space; the .sbstage ending goes. */
static void sb_sss_label(char* out, size_t cap, const char* name)
{
    size_t n = 0;
    if (cap > SB_SSS_LABEL + 1) {
        cap = SB_SSS_LABEL + 1;
    }
    for (; *name && n + 1 < cap; name++) {
        if (strcmp(name, ".sbstage") == 0 || strcmp(name, ".SBSTAGE") == 0) {
            break;
        }
        const char c = *name;
        out[n++] = ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) ? c : ' ';
    }
    out[n] = '\0';
}

static void sb_sss_line(int line, const char* str, int lit)
{
    static GXColor white = { 255, 255, 255, 255 };
    static GXColor yellow = { 255, 220, 64, 255 };
    if (s_text == NULL || line > SB_SSS_ROWS + 2) {
        return;
    }
    if (strcmp(s_shown[line], str) != 0) {
        snprintf(s_shown[line], sizeof(s_shown[0]), "%s", str);
        HSD_SisLib_803A70A0(s_text, line, "%s", str[0] ? str : " ");
    }
    HSD_SisLib_803A74F0(s_text, line, lit ? &yellow : &white);
}

static void sb_sss_draw(void)
{
    char buf[64], label[48];
    if (s_text == NULL) {
        if (s_cam == NULL) {
            return;
        }
        if (s_ctx < 0) {
            /* As the character select's canvas (class 7, link 8), drawn on the camera's object layer (4) last. */
            s_ctx = HSD_SisLib_803A611C(0, s_cam, 7, 8, 0x80, 4, 0xFF, 0);
        }
        s_text = HSD_SisLib_803A6754(0, s_ctx);
        if (s_text == NULL) {
            return;
        }
        s_text->default_kerning = 1;
        s_text->default_alignment = 0;
        s_text->font_size.x = 0.1f;
        s_text->font_size.y = 0.1f;
        s_text->pos_z = 1.0f; /* in front of the menu's art */
        for (int i = 0; i < SB_SSS_ROWS + 3; i++) {
            float y, size;
            if (i == 0) {
                y = SB_SSS_NAME_Y, size = 0.38f;
            } else if (i == 1) {
                y = SB_SSS_HINT_Y, size = 0.3f;
            } else {
                y = SB_SSS_LIST_Y - SB_SSS_ROW_H * (float) (i - 2), size = 0.3f;
            }
            const int line = HSD_SisLib_803A6B98(s_text, SB_SSS_TX(SB_SSS_X0), SB_SSS_TY(y), " ");
            HSD_SisLib_803A7548(s_text, line, size, size);
            s_shown[i][0] = '\0';
        }
    }
    sb_sss_line(0, "Custom stage", s_hover || s_open);
    sb_sss_line(1, s_open ? "B  close" : (s_hover ? "A  pick a stage" : "your exports"), 0);
    for (int i = 0; i < SB_SSS_ROWS; i++) {
        const int at = s_top + i;
        if (!s_open) {
            buf[0] = '\0';
        } else if (s_count == 0 && i == 0) {
            snprintf(buf, sizeof(buf), "%s", "No stages yet");
        } else if (at < s_count) {
            sb_sss_label(label, sizeof(label), s_names[at]);
            snprintf(buf, sizeof(buf), "%s %s", at == s_row ? ">" : " ", label);
        } else {
            buf[0] = '\0';
        }
        sb_sss_line(2 + i, buf, s_open && at == s_row && at < s_count);
    }
    /* more below */
    sb_sss_line(SB_SSS_ROWS + 2, s_open && s_top + SB_SSS_ROWS < s_count ? "  more" : "", 0);
}

/* Stage select made the tile's icon (offline, retail layout): place it and give it its picture. */
void sb_sss_tile(void* icon_jobj)
{
    s_icon = (HSD_JObj*) icon_jobj;
    if (s_icon == NULL) {
        return;
    }
    mnStageSel_SbTileArt(s_icon, SB_SSS_ART);
    HSD_JObjSetTranslateX(s_icon, SB_SSS_ICON_X);
    HSD_JObjSetTranslateY(s_icon, SB_SSS_ICON_Y);
    HSD_JObjSetScaleX(s_icon, SB_SSS_ICON_SCALE);
    HSD_JObjSetScaleY(s_icon, SB_SSS_ICON_SCALE);
}

/* The hover frame's place while the cursor is on the tile (or its list is open): 1 with x, y and scale set. */
int sb_sss_frame(float* x, float* y, float* scale)
{
    if (s_icon == NULL || !(s_hover || s_open)) {
        return 0;
    }
    *x = SB_SSS_ICON_X;
    *y = SB_SSS_ICON_Y;
    *scale = 0.8f * SB_SSS_ICON_SCALE;
    return 1;
}

/* How far left the stage select cursor may go: past the stage icons to the tile, offline (mnstagesel.c). */
float sb_sss_left(void)
{
    return SB_SSS_LEFT;
}

/* Stage select is being built, its camera made: nothing picked, nothing drawn yet (the scene freed the old text
 * and text canvases with the text heap). */
void sb_sss_enter(void* camera_gobj)
{
    sb_play_end();
    s_cam = (HSD_GObj*) camera_gobj;
    s_ctx = -1;
    s_icon = NULL;
    s_text = NULL;
    s_open = 0;
    s_hover = 0;
    s_row = 0;
    s_top = 0;
}

/* The cursor think, with the cursor's position: whether it is on the tile. */
void sb_sss_cursor(float x, float y)
{
    s_hover = x > SB_SSS_X0 && x < SB_SSS_X1 && y > SB_SSS_Y0 && y < SB_SSS_Y1;
}

int sb_sss_hovered(void)
{
    return s_hover || s_open;
}

/* Each frame stage select takes input. pressed: the buttons pressed this frame. */
int sb_sss_input(unsigned int pressed)
{
    int result = -1;
    if (!s_open) {
        if (s_hover && (pressed & SB_PAD_A)) {
            sb_sss_list();
            s_open = 1;
            s_row = 0;
            s_top = 0;
            result = -2;
        }
    } else {
        result = -2; /* the list has the buttons while it is open */
        if (pressed & SB_PAD_B) {
            s_open = 0;
        } else if ((pressed & SB_PAD_DDOWN) && s_row + 1 < s_count) {
            s_row++;
        } else if ((pressed & SB_PAD_DUP) && s_row > 0) {
            s_row--;
        } else if ((pressed & SB_PAD_A) && s_row < s_count) {
            char err[48] = "out of memory";
            SbEditor* probe = (SbEditor*) sb_p_malloc(sizeof(SbEditor));
            int host_stage = 0;
            if (probe != NULL) {
                sb_editor_init(probe, "Custom stage");
                if (sb_editor_import_sbstage(probe, s_paths[s_row], err, sizeof(err)) == 0) {
                    host_stage = probe->doc.host % 2u ? 32 : 31; /* Final Destination, Battlefield */
                }
                sb_p_free(probe);
            }
            if (host_stage != 0) {
                sb_base_prepare(host_stage);
                sb_play_begin(s_paths[s_row]);
                s_open = 0;
                OSReport("sb_play: %s on stage %d\n", s_paths[s_row], host_stage);
                result = host_stage == 32 ? 25 : 24; /* their rows in the stage select table */
            } else {
                OSReport("sb_play: %s refused: %s\n", s_paths[s_row], err);
            }
        }
        if (s_row < s_top) {
            s_top = s_row;
        } else if (s_row >= s_top + SB_SSS_ROWS) {
            s_top = s_row - SB_SSS_ROWS + 1;
        }
    }
    sb_sss_draw();
    return result;
}
