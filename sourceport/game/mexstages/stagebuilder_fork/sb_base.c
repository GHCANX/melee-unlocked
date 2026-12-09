/* The in-game editor's base stage (this fork only). The editor draws every stage with its live pool, a set of
 * joints and collision lines the Stage Builder bakes into Battlefield's (or Final Destination's) file. So that
 * nobody has to bake anything or run a command, a Stage Builder session plays on a base stage: the host's file
 * from the player's own disc with only the live pool added. The game makes it itself, once:
 *
 *   1. read the retail GrNBa.dat (GrNLa.dat) from the disc and write it to Mods/StageBuilder/base/;
 *   2. run the self-contained hsdtool that ships in the release's StageBuilder/ folder on it, with the plan from the
 *      same folder (melee-stagebuilder stagebuilder/base_plan.py; no game data in either);
 *   3. keep the result as Mods/StageBuilder/base/GrNBa.dat, stamped with StageBuilder/VERSION, so a new release
 *      makes it again.
 *
 * During a session the disc layer serves that file in place of the host's (shim/mu_dvd.c, sb_dvd_override), from
 * memory: no Mods/Files overlay, no restart, normal matches and online play keep the retail file, and Melee
 * Unlocked's mod fingerprint does not change. A Stage Builder stage the player installed in the host's own slot
 * (it carries the sb_stage_<host> marker) is played as it is instead.
 *
 * Shared stages are then loaded in the editor (stage menu, Load stage) and drawn by the pool: no bake. */
#include <mu_native.h>
#include <dolphin/dvd.h>
#include <dolphin/os.h>
#include <string.h>
/* After the decomp headers (as sb_slots.c): MinGW's C runtime would typedef ssize_t again. */
#if defined(_WIN32) && !defined(_SSIZE_T_DEFINED)
#define _SSIZE_T_DEFINED
#endif
#include <mu_shim.h>

int snprintf(char* buffer, __SIZE_TYPE__ size, const char* format, ...); /* the host's (as shim/mu_controls.c) */

#define SB_BASE_DIR "Mods/StageBuilder/base"
#define SB_KIT_DIR "StageBuilder" /* beside the game: hsdtool, the plans and VERSION, from the release zip */
#define SB_BASE_MAX (8u * 1024u * 1024u)

/* The host C runtime, by symbol name: the decomp's MSL has none of these (sb_editor.c does the same). */
void* sb_b_fopen(const char* path, const char* mode) __asm__("fopen");
size_t sb_b_fread(void* buf, size_t size, size_t n, void* f) __asm__("fread");
size_t sb_b_fwrite(const void* buf, size_t size, size_t n, void* f) __asm__("fwrite");
int sb_b_fclose(void* f) __asm__("fclose");
int sb_b_remove(const char* path) __asm__("remove");
int sb_b_rename(const char* from, const char* to) __asm__("rename");
void* sb_b_malloc(size_t n) __asm__("malloc");
void sb_b_free(void* p) __asm__("free");
#ifdef _WIN32
int sb_b_mkdir(const char* path) __asm__("_mkdir");
/* kernel32, by name (windows.h does not mix with the decomp headers). x64 layouts: STARTUPINFOA 104 bytes,
 * PROCESS_INFORMATION 24. CreateProcess (not _spawnv) so the helper gets no console window of its own and the game
 * window keeps answering while it works. */
typedef struct SbStartupInfo {
    unsigned int cb;
    char* reserved;
    char* desktop;
    char* title;
    unsigned int x, y, x_size, y_size, x_chars, y_chars, fill, flags;
    unsigned short show_window, reserved2_size;
    unsigned char* reserved2;
    void* std_in;
    void* std_out;
    void* std_err;
} SbStartupInfo;
typedef struct SbProcessInfo {
    void* process;
    void* thread;
    unsigned int process_id, thread_id;
} SbProcessInfo;
_Static_assert(sizeof(void*) != 8 || sizeof(SbStartupInfo) == 104, "STARTUPINFOA layout");
_Static_assert(sizeof(void*) != 8 || sizeof(SbProcessInfo) == 24, "PROCESS_INFORMATION layout");
int sb_w_create_process(const char* app, char* cmd, void* pa, void* ta, int inherit, unsigned int flags, void* env,
                        const char* dir, SbStartupInfo* si, SbProcessInfo* pi) __asm__("CreateProcessA");
unsigned int sb_w_wait(void* handle, unsigned int ms) __asm__("WaitForSingleObject");
int sb_w_exit_code(void* process, unsigned int* code) __asm__("GetExitCodeProcess");
int sb_w_close(void* handle) __asm__("CloseHandle");
#define SB_CREATE_NO_WINDOW 0x08000000u
#define SB_WAIT_TIMEOUT 0x102u
#define SB_HELPER SB_KIT_DIR "\\hsdtool.exe"
#else
int sb_b_mkdir_m(const char* path, unsigned int mode) __asm__("mkdir");
#define sb_b_mkdir(p) sb_b_mkdir_m((p), 0755u)
int sb_b_chmod(const char* path, unsigned int mode) __asm__("chmod");
int sb_b_posix_spawn(int* pid, const char* path, const void* file_actions, const void* attr, char* const argv[],
                     char* const envp[]) __asm__("posix_spawn");
int sb_b_waitpid(int pid, int* status, int options) __asm__("waitpid");
unsigned int sb_b_usleep(unsigned int us) __asm__("usleep");
extern char** sb_b_environ __asm__("environ");
#define SB_HELPER SB_KIT_DIR "/hsdtool"
#endif

typedef struct SbBase {
    const char* file;   /* the host's file name on the disc */
    const char* plan;   /* the release's plan for it */
    const char* marker; /* the public root every Stage Builder file of this host has */
    u8* data;
    uint32_t size;
    int state;          /* 0 not tried, 1 ready, -1 failed this run */
} SbBase;

static SbBase s_base[2] = {
    { "GrNBa.dat", SB_KIT_DIR "/base_battlefield.plan.json", "sb_stage_battlefield", NULL, 0, 0 },
    { "GrNLa.dat", SB_KIT_DIR "/base_finaldestination.plan.json", "sb_stage_finaldestination", NULL, 0, 0 },
};

static volatile int s_read_state;

static void sb_base_read_done(int32_t result, void* user)
{
    (void) user;
    s_read_state = result < 0 ? -1 : 1;
}

/* The disc's (or the active overlay's) copy of name, read straight from the host, as sb_slots.c does. */
static u8* sb_base_read_disc(const char* name, uint32_t* size)
{
    uint32_t start, length;
    char path[32];
    snprintf(path, sizeof(path), "/%s", name);
    const int32_t entry = mu_host->disc_entrynum(path);
    if (entry < 0 || !mu_host->disc_file(entry, &start, &length) || length == 0 || length > SB_BASE_MAX) {
        return NULL;
    }
    u8* buf = (u8*) sb_b_malloc(length);
    if (buf == NULL) {
        return NULL;
    }
    s_read_state = 0;
    mu_host->disc_read(start, buf, length, sb_base_read_done, NULL);
    while (s_read_state == 0) {
        mu_host->poll();
    }
    if (s_read_state < 0) {
        sb_b_free(buf);
        return NULL;
    }
    *size = length;
    return buf;
}

static unsigned int sb_base_be32(const u8* p)
{
    return (unsigned int) p[0] << 24 | (unsigned int) p[1] << 16 | (unsigned int) p[2] << 8 | p[3];
}

/* Whether the HSD archive in buf has a public root called name. */
static int sb_base_has_root(const u8* buf, uint32_t size, const char* name)
{
    if (size < 0x20) {
        return 0;
    }
    const unsigned int file_size = sb_base_be32(buf), data_size = sb_base_be32(buf + 4);
    const unsigned int relocs = sb_base_be32(buf + 8), publics = sb_base_be32(buf + 12);
    const unsigned int externs = sb_base_be32(buf + 16);
    if (file_size > size || data_size > file_size || relocs > file_size / 4 || publics > 0x1000 || externs > 0x1000) {
        return 0;
    }
    const unsigned int tail = 0x20 + data_size + 4 * relocs;
    if (tail >= file_size || 8 * (publics + externs) > file_size - tail) {
        return 0;
    }
    const unsigned int strings = tail + 8 * (publics + externs), len = (unsigned int) strlen(name) + 1;
    for (unsigned int i = 0; i < publics; i++) {
        const unsigned int at = strings + sb_base_be32(buf + tail + 8 * i + 4);
        if (at < file_size && file_size - at >= len && memcmp(buf + at, name, len) == 0) {
            return 1;
        }
    }
    return 0;
}

static u8* sb_base_read_file(const char* path, uint32_t* size)
{
    void* f = sb_b_fopen(path, "rb");
    if (f == NULL) {
        return NULL;
    }
    u8* buf = (u8*) sb_b_malloc(SB_BASE_MAX);
    if (buf == NULL) {
        sb_b_fclose(f);
        return NULL;
    }
    const size_t n = sb_b_fread(buf, 1, SB_BASE_MAX, f);
    sb_b_fclose(f);
    if (n == 0 || n >= SB_BASE_MAX) {
        sb_b_free(buf);
        return NULL;
    }
    *size = (uint32_t) n;
    return buf;
}

static int sb_base_write_file(const char* path, const void* data, uint32_t size)
{
    void* f = sb_b_fopen(path, "wb");
    if (f == NULL) {
        return 0;
    }
    const size_t n = sb_b_fwrite(data, 1, size, f);
    return sb_b_fclose(f) == 0 && n == size;
}

/* The release's VERSION (one line), "" when the kit is missing. */
static void sb_base_kit_version(char* out, size_t cap)
{
    uint32_t n = 0;
    out[0] = '\0';
    u8* v = sb_base_read_file(SB_KIT_DIR "/VERSION", &n);
    if (v == NULL) {
        return;
    }
    size_t k = 0;
    for (uint32_t i = 0; i < n && k + 1 < cap && v[i] != '\n' && v[i] != '\r'; i++) {
        out[k++] = (char) v[i];
    }
    out[k] = '\0';
    sb_b_free(v);
}

static void sb_base_status(const char* text)
{
    sb_base_write_file(SB_BASE_DIR "/status.txt", text, (uint32_t) strlen(text));
    OSReport("sb_base: %s", text);
}

/* Run the release's hsdtool: bake retail plan out. 0 when it exits 0. */
static int sb_base_run_helper(const char* retail, const char* plan, const char* out)
{
#ifdef _WIN32
    char cmd[512];
    SbStartupInfo si;
    SbProcessInfo pi;
    unsigned int code = 1;
    snprintf(cmd, sizeof(cmd), "\"%s\" bake \"%s\" \"%s\" \"%s\"", SB_HELPER, retail, plan, out);
    memset(&si, 0, sizeof(si));
    memset(&pi, 0, sizeof(pi));
    si.cb = sizeof(si);
    if (!sb_w_create_process(SB_HELPER, cmd, NULL, NULL, 0, SB_CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        return -1;
    }
    while (sb_w_wait(pi.process, 10u) == SB_WAIT_TIMEOUT) { /* keep the window answering (a second or two, once) */
        mu_host->poll();
    }
    const int got = sb_w_exit_code(pi.process, &code);
    sb_w_close(pi.thread);
    sb_w_close(pi.process);
    return got && code == 0 ? 0 : -1;
#else
    char* argv[] = { (char*) SB_HELPER, (char*) "bake", (char*) retail, (char*) plan, (char*) out, NULL };
    int pid = 0, status = 0;
    sb_b_chmod(SB_HELPER, 0755u); /* zip tools do not always keep the executable bit */
    if (sb_b_posix_spawn(&pid, SB_HELPER, NULL, NULL, argv, sb_b_environ) != 0) {
        return -1;
    }
    for (;;) { /* keep the window answering while it works (a second or two, once) */
        const int r = sb_b_waitpid(pid, &status, 1 /* WNOHANG */);
        if (r == pid) {
            break;
        }
        if (r < 0) {
            return -1;
        }
        mu_host->poll();
        sb_b_usleep(10000u);
    }
    return (status & 0x7f) == 0 && ((status >> 8) & 0xff) == 0 ? 0 : -1; /* exited, code 0 */
#endif
}

/* Make (or load) the base stage for host 0 (Battlefield) or 1 (Final Destination). */
static void sb_base_make(SbBase* b)
{
    char version[64], stamp_path[96], stamp[64], out[96], tmp[112], retail[112];
    uint32_t n = 0;
    snprintf(out, sizeof(out), SB_BASE_DIR "/%s", b->file);
    snprintf(stamp_path, sizeof(stamp_path), "%s.version", out);
    sb_base_kit_version(version, sizeof(version));

    /* Made before by this release: use it. */
    u8* have = sb_base_read_file(out, &b->size);
    stamp[0] = '\0';
    u8* st = sb_base_read_file(stamp_path, &n);
    if (st != NULL) {
        size_t k = 0;
        for (uint32_t i = 0; i < n && k + 1 < sizeof(stamp) && st[i] != '\n' && st[i] != '\r'; i++) {
            stamp[k++] = (char) st[i];
        }
        stamp[k] = '\0';
        sb_b_free(st);
    }
    if (have != NULL && sb_base_has_root(have, b->size, "sb_behaviours") &&
        (version[0] == '\0' || strcmp(stamp, version) == 0))
    {
        b->data = have;
        b->state = 1;
        return;
    }
    if (have != NULL) {
        sb_b_free(have);
    }
    if (version[0] == '\0') {
        sb_base_status("the StageBuilder folder from the release is missing beside the game\n");
        b->state = -1;
        return;
    }

    /* Make it from the disc. The copy of the retail file is the player's own disc's, and goes again at once. */
    sb_b_mkdir("Mods");
    sb_b_mkdir("Mods/StageBuilder");
    sb_b_mkdir(SB_BASE_DIR);
    u8* disc = sb_base_read_disc(b->file, &n);
    if (disc == NULL) {
        sb_base_status("cannot read the host stage from the disc\n");
        b->state = -1;
        return;
    }
    snprintf(retail, sizeof(retail), SB_BASE_DIR "/retail_%s", b->file);
    snprintf(tmp, sizeof(tmp), "%s.tmp", out);
    const int wrote = sb_base_write_file(retail, disc, n);
    sb_b_free(disc);
    if (!wrote) {
        sb_base_status("cannot write Mods/StageBuilder/base\n");
        b->state = -1;
        return;
    }
    const int ok = sb_base_run_helper(retail, b->plan, tmp) == 0;
    sb_b_remove(retail);
    if (!ok) {
        sb_b_remove(tmp);
        sb_base_status("StageBuilder/hsdtool could not make the base stage\n");
        b->state = -1;
        return;
    }
    sb_b_remove(out); /* Windows rename does not replace */
    if (sb_b_rename(tmp, out) != 0 || (b->data = sb_base_read_file(out, &b->size)) == NULL ||
        !sb_base_has_root(b->data, b->size, "sb_behaviours"))
    {
        sb_base_status("the base stage hsdtool made is unusable\n");
        b->state = -1;
        return;
    }
    sb_base_write_file(stamp_path, version, (uint32_t) strlen(version));
    sb_base_status("ok\n");
    b->state = 1;
}

/* A session is starting on external stage `stage` (mu_test_vs_stage): have its base stage ready. */
void sb_base_prepare(int stage)
{
    SbBase* b = stage == 31 ? &s_base[0] : stage == 32 ? &s_base[1] : NULL;
    if (b == NULL || b->state != 0) {
        return;
    }
    /* A Stage Builder stage installed in the host's own slot (Mods/Files) is played as installed. */
    uint32_t n = 0;
    u8* disc = sb_base_read_disc(b->file, &n);
    if (disc != NULL) {
        const int installed = sb_base_has_root(disc, n, b->marker);
        sb_b_free(disc);
        if (installed) {
            OSReport("sb_base: %s is a Stage Builder stage already: no base stage\n", b->file);
            b->state = -1;
            return;
        }
    }
    sb_base_make(b);
}

/* sb_online.c: whether the base stage for external stage `stage` is ready to serve. */
int sb_base_ready(int stage)
{
    const SbBase* b = stage == 31 ? &s_base[0] : stage == 32 ? &s_base[1] : NULL;
    return b != NULL && b->state == 1 && b->data != NULL;
}

int sb_online_agreed(void); /* sb_online.c */

/* shim/mu_dvd.c: the bytes to serve for disc path `path` now, or NULL for the disc's own. Only while a Stage Builder
 * session is on or a custom stage is being played (sb_play.c): offline, or online once both players agreed on the
 * stage (sb_online.c). */
const void* sb_dvd_override(const char* path, unsigned int* size)
{
    const int online = mu_online_active() || mu_online_pending();
    if (path == NULL || (!sb_session_active() && !sb_play_active()) || (online && !sb_online_agreed()) ||
        mu_console_rollback_active())
    {
        return NULL;
    }
    while (*path == '/') {
        path++;
    }
    for (int i = 0; i < 2; i++) {
        SbBase* b = &s_base[i];
        if (b->state == 1 && b->data != NULL) {
            const char* f = b->file;
            const char* p = path;
            while (*f && *p && (*f | 0x20) == (*p | 0x20)) {
                f++, p++;
            }
            if (*f == '\0' && *p == '\0') {
                *size = b->size;
                return b->data;
            }
        }
    }
    return NULL;
}
