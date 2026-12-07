/* Based on Squad Strike by Chris (x9x9x9x9x9), https://github.com/x9x9x9x9x9/squad-strike (src/melee/gr/grstageexp.c,
 * commit 58f338e7), used with the author's permission (11-03-2026). UnclePunch's "Stage Expansion" Gecko code, as he
 * ported it to C: Castle, Onett, Mute City, Garden (Jungle Japes' twin), Great Bay, Yoshi's Island, Green Greens,
 * Fourside, Mushroom Kingdom I and II and Flat Zone as hazard-free tournament layouts. Per-stage patches to the stage
 * file once it is loaded (mu_stageexp_tables.h), plus hazards switched off in each stage's code (the grStageExp_On()
 * checks in gr*.c, sourceport/patches/melee-native.patch).
 *
 * As in his standalone it is a Squad Strike feature, on by default: here it plays in Squad Strike matches only (every
 * machine of an online Squad Strike match plays the same squads, so all of them take it), never in Ranked, Unranked or
 * any other mode. MELEE_STAGE_EXPANSION=0 turns it off. Rainbow Cruise stays as Melee has it (its layout crashes). */
#include "mu_stageexp.h"
#include "mu_native.h"
#include "mu_disc.h"
#include "mu_squad.h"

#include <stdlib.h>

#include <melee/gr/grdatfiles.h>
#include <melee/gr/types.h>
#include <sysdolphin/baselib/archive.h>

#include "mu_stageexp_tables.h"

/* The setting as the stage in play was loaded with: taken once per stage load (grStageExp_Latch), so nothing can
 * leave a stage half expanded. */
static int s_on = -1;

static int setting_on(void)
{
    static int env = -2;
    if (env == -2) {
        const char* v = getenv("MELEE_STAGE_EXPANSION");
        env = v == NULL || *v == '\0' ? -1 : *v != '0';
    }
    return env != 0;
}

void grStageExp_Latch(void)
{
#if MU_SQUAD
    s_on = setting_on() && (gmSquad_Live() || gmSquad_Any()) ? 1 : 0;
#else
    s_on = 0;
#endif
    if (s_on) OSReport("stage expansion: on for this Squad Strike stage\n");
}

bool grStageExp_On(void)
{
    if (s_on < 0) grStageExp_Latch();
    return s_on != 0;
}

/* Rainbow Cruise's layout crashes (on Dolphin with the Gecko code too): his standalone keeps it out unless a test
 * switch asks, and this port leaves Rainbow Cruise as Melee has it. */
bool grStageExp_RCruiseOn(void) { return false; }

/* The file's data is big-endian, as on the GameCube. */
static void store_be32(u8* p, u32 v)
{
    p[0] = (u8) (v >> 24);
    p[1] = (u8) (v >> 16);
    p[2] = (u8) (v >> 8);
    p[3] = (u8) v;
}

void grStageExp_PatchStageFile(StKind stkind)
{
    const u32* e;
    UnkArchiveStruct* arc;
    u8* file; /* the .dat file's first byte: its 0x20-byte header */

    if (!grStageExp_On() || (unsigned) stkind > 32 || (e = grSe_Lists[stkind]) == NULL) return;
    if (stkind == St_Kind_RCruise && !grStageExp_RCruiseOn()) return;
    arc = grDatFiles_GetArchive();
    if (arc == NULL || arc->unk0 == NULL || arc->unk0->data == NULL) return;
    file = (u8*) arc->unk0->data - 0x20;

    /* As the Gecko code: a word whose low byte is 0xFF ends the list. */
    while ((e[0] & 0xFF) != 0xFF) {
        u32 tag = e[0] >> 24;
        u32 off = e[0] & 0x00FFFFFF;
        if (tag == 0xCD) {
            /* (offset, length, value): fill length bytes with value */
            u32 len = e[1];
            while (len != 0) {
                len -= 4;
                store_be32(file + off + len, e[2]);
            }
            e += 3;
        } else if (tag == 0xCC) {
            /* (offset, target): a pointer to the file's data + target, as the archive's own relocations write one */
            store_be32(file + off, mu_addr32(file + 0x20 + e[1]));
            e += 2;
        } else {
            store_be32(file + off, e[1]);
            e += 2;
        }
    }
    OSReport("stage expansion: stage %d's layout patched\n", (int) stkind);
}
