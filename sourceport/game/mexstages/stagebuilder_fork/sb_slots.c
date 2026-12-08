/* Stage Builder stages in any stage slot (this fork only). A file the Stage Builder baked carries a root symbol
 * "sb_stage_battlefield" or "sb_stage_finaldestination" (hsdtool Bake.cs, WriteStageMarker): it is Battlefield's or
 * Final Destination's file rebuilt, and only that stage's code can drive it. When such a file is installed as
 * another slot's (say Dream Land's GrOp.dat, mu_export.py --slot GrOp), the stage table hands that slot the host's
 * row with the slot's file name (gr/ground.c mu_stage_data, stagebuilder-native.patch), so it plays as built and the
 * editor attaches (sb_attach_runtime runs from the host's init).
 *
 * Offline only: online, opponents run the slot's own code on the clean file (Melee Unlocked's online forms), so a
 * swapped row would desync. Each slot is probed once per run, the first time a match asks for it offline; Melee
 * Unlocked applies installed mods at start-up, so a change needs a restart anyway. */
#include <mu_native.h>
#include <dolphin/dvd.h>
#include <melee/gr/forward.h>
#include <melee/gr/types.h>
#include <melee/gr/grbattle.h>
#include <melee/gr/grlast.h>
#include <melee/lb/lbfile.h>
#include <string.h>

enum { SB_SLOT_UNKNOWN = 0, SB_SLOT_NONE = -1, SB_SLOT_BATTLEFIELD = 1, SB_SLOT_FINALDESTINATION = 2 };

static signed char s_slot_host[MU_MEX_STAGE_RETAIL];
static StageData s_slot_rows[MU_MEX_STAGE_RETAIL];
static u8 s_probe_buf[0x10000] __attribute__((aligned(32)));
static volatile int s_probe_state;

static void sb_probe_done(s32 result, DVDFileInfo* info)
{
    (void) info;
    s_probe_state = result < 0 ? -1 : 1;
}

static int sb_probe_read(DVDFileInfo* info, s32 length, s32 offset)
{
    s_probe_state = 0;
    if (!DVDReadAsyncPrio(info, s_probe_buf, length, offset, sb_probe_done, 2)) {
        return 0;
    }
    while (s_probe_state == 0) {
        mu_poll();
    }
    return s_probe_state > 0;
}

static unsigned int sb_be32(const u8* p)
{
    return (unsigned int) p[0] << 24 | (unsigned int) p[1] << 16 | (unsigned int) p[2] << 8 | p[3];
}

/* Which host's marker the stage file `path` ("/GrOp.dat") carries among its public roots, or SB_SLOT_NONE. */
static int sb_probe_file(const char* path)
{
    static const char* const names[2] = { "sb_stage_battlefield", "sb_stage_finaldestination" };
    DVDFileInfo info;
    unsigned int file_size, data_size, relocs, publics, externs, tail, length, strings, i;
    int result = SB_SLOT_NONE;
    const char* base = path[0] == '/' ? path + 1 : path;
    const s32 entry = DVDConvertPathToEntrynum(lbFileGetFullName(base));
    if (entry < 0 || !DVDFastOpen(entry, &info)) {
        return SB_SLOT_NONE;
    }
    if (!sb_probe_read(&info, 0x20, 0)) {
        goto done;
    }
    file_size = sb_be32(s_probe_buf);
    data_size = sb_be32(s_probe_buf + 4);
    relocs = sb_be32(s_probe_buf + 8);
    publics = sb_be32(s_probe_buf + 12);
    externs = sb_be32(s_probe_buf + 16);
    if (file_size > info.length || data_size > file_size || relocs > file_size / 4 || publics > 0x1000 ||
        externs > 0x1000)
    {
        goto done;
    }
    tail = 0x20 + data_size + 4 * relocs;
    if (tail >= file_size || file_size - tail > sizeof s_probe_buf || 8 * (publics + externs) > file_size - tail) {
        goto done;
    }
    length = file_size - tail;
    if (!sb_probe_read(&info, (s32) length, (s32) tail)) {
        goto done;
    }
    strings = 8 * (publics + externs);
    for (i = 0; i < publics && result == SB_SLOT_NONE; i++) {
        const unsigned int at = strings + sb_be32(s_probe_buf + 8 * i + 4);
        int n;
        for (n = 0; n < 2; n++) {
            const unsigned int size = (unsigned int) strlen(names[n]) + 1;
            if (at < length && length - at >= size && memcmp(s_probe_buf + at, names[n], size) == 0) {
                result = n == 0 ? SB_SLOT_BATTLEFIELD : SB_SLOT_FINALDESTINATION;
            }
        }
    }
done:
    DVDClose(&info);
    return result;
}

StageData* sb_slot_stage_data(int grkind, StageData* retail)
{
    StageData* host;
    if (retail == NULL || grkind < 0 || grkind >= MU_MEX_STAGE_RETAIL || retail->data1 == NULL ||
        retail == &grNBa_StageData || retail == &grNLa_StageData)
    {
        return NULL;
    }
    if (mu_online_active() || mu_online_pending() || mu_console_rollback_active()) {
        return NULL;
    }
    if (s_slot_host[grkind] == SB_SLOT_UNKNOWN) {
        const size_t n = strlen(retail->data1);
        /* Stage files only (Corneria's name has no .dat; it is not offered as a slot). */
        s_slot_host[grkind] = n > 4 && strcmp(retail->data1 + n - 4, ".dat") == 0
                                  ? (signed char) sb_probe_file(retail->data1)
                                  : (signed char) SB_SLOT_NONE;
        if (s_slot_host[grkind] > 0) {
            OSReport("sb_slots: %s holds a Stage Builder stage (%s host): playing it with that host's code\n",
                     retail->data1, s_slot_host[grkind] == SB_SLOT_BATTLEFIELD ? "Battlefield" : "Final Destination");
        }
    }
    if (s_slot_host[grkind] <= 0) {
        return NULL;
    }
    host = s_slot_host[grkind] == SB_SLOT_BATTLEFIELD ? &grNBa_StageData : &grNLa_StageData;
    s_slot_rows[grkind] = *host;
    s_slot_rows[grkind].data1 = retail->data1;
    return &s_slot_rows[grkind];
}
