/* Custom stages online (this fork only), phase A: Slippi Direct 1v1, no download.
 *
 * On the online stage select the Custom stage tile works as offline, but a pick only says which stage this player
 * wants: the match is played on it only when both players have the very same .sbstage file. Slippi itself carries
 * just the host stage (Battlefield or Final Destination), so everything else falls back to that stage by itself.
 *
 * When the online match scene starts (before it loads the stage), the two games compare through Slippi's quick chat,
 * as Melee Maker exchanges builds (maker/platform/online_sync.c): 3 bits per message plus a sequence bit, strict
 * ping-pong, resends on a timeout. Only when the stage the match is on is Battlefield or Final Destination:
 *
 *   - the player who picked a custom stage on that host (the proposer) sends a tag and a 64-bit hash of the file
 *     (SHA-256 of StageBuilder/VERSION and the whole .sbstage);
 *   - the other game looks through its exports, imports and downloads for a file with that hash and makes its base
 *     stage (sb_base.c), then answers HAVE or MISSING;
 *   - the proposer ends with the decision, sent a few times; both then play the custom stage (sb_play_begin with
 *     each player's own copy of the file, sb_dvd_override online) or the plain host stage.
 *
 * Who proposes: the player in slot 0 if it picked one, else the player in slot 1. A game that proposes nothing only
 * listens for a short while, so a match on Battlefield or Final Destination with nobody's custom stage (or against
 * a game without this fork) starts at most SB_ON_LISTEN_MS later. Any failure plays the plain host stage on both.
 *
 * Called from: maker/platform/hooks.c (scene enter and exit), sb_play.c (the pick), sb_base.c (sb_dvd_override).
 * State: the pick until the next online match, the agreement during it. */
#include <mu_native.h>
#include <dolphin/os.h>
#include <string.h>
#if defined(_WIN32) && !defined(_SSIZE_T_DEFINED)
#define _SSIZE_T_DEFINED
#endif
#include "../stagebuilder/sb_editor.h"

int snprintf(char* buffer, __SIZE_TYPE__ size, const char* format, ...); /* the host's (as sb_base.c) */
void* sb_o_fopen(const char* path, const char* mode) __asm__("fopen");
size_t sb_o_fread(void* buf, size_t size, size_t n, void* f) __asm__("fread");
int sb_o_fclose(void* f) __asm__("fclose");
void* sb_o_malloc(size_t n) __asm__("malloc");
void sb_o_free(void* p) __asm__("free");

void sb_play_begin(const char* path); /* stagebuilder/mu_gr_stagebuilder.c */
void sb_play_end(void);
void sb_base_prepare(int stage);  /* sb_base.c */
int sb_base_ready(int stage);

#define SB_ON_DIRECT 2          /* mu_slippi_selected_mode(): Slippi Direct */
#define SB_ON_DOWNLOAD_DIR "Mods/StageBuilder/downloads" /* phase B writes here; already looked through */
#define SB_ON_MAX_FILE (2u * 1024u * 1024u) /* as the import reads */
#define SB_ON_FLUSH_MS 300      /* chat still coming in from before (Melee Maker's exchange) */
#define SB_ON_LISTEN_MS 1500    /* a game that proposes nothing */
#define SB_ON_SECOND_MS 600     /* a slot 1 proposer first listens for slot 0's proposal */
#define SB_ON_CONTACT_MS 3000   /* a proposer, for the first answer */
#define SB_ON_PROGRESS_MS 8000  /* any later message */
#define SB_ON_CHECK_MS 20000    /* the answer that may wait for the base stage to be made */
#define SB_ON_RESEND_MS 300
#define SB_ON_MAGIC0 7
#define SB_ON_MAGIC1 5
#define SB_ON_HASH_SYMS 22      /* 64 bits in 3-bit symbols */
#define SB_ON_P1_SYMS (2 + SB_ON_HASH_SYMS)
#define SB_ON_CHAT_DISABLED 0x10

static const unsigned char sb_on_chat_ids[16] = {
    0x81, 0x82, 0x84, 0x88, 0x11, 0x12, 0x14, 0x18, 0x21, 0x22, 0x24, 0x28, 0x41, 0x42, 0x44, 0x48,
};

static char s_pick_path[96];
static int s_pick_stage;
static int s_agreed;
static char s_play_copy[96];
static const char* s_notice = ""; /* the last online match's outcome, for the tile's hint (sb_play.c) */

static struct {
    int initiator;
    unsigned k;
    unsigned char last_reply;
    int have_reply;
} s_x;

#ifdef MU_NO_SLIPPI
static int sb_on_opp_chat(void) { return 0; }
static void sb_on_send(unsigned char id) { (void) id; }
#else
static int sb_on_opp_chat(void)
{
    MuMatchState m;
    if (mu_slippi_load_match_state(&m) != 0) {
        return 0;
    }
    return m.opp_chat_msg;
}
static void sb_on_send(unsigned char id) { mu_slippi_send_chat(id); }
#endif

/* ---- SHA-256 ------------------------------------------------------------------------------------------------- */

typedef struct SbSha {
    uint32_t h[8];
    uint64_t len;
    unsigned char buf[64];
    uint32_t used;
} SbSha;

static const uint32_t sb_sha_k[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98,
    0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786,
    0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8,
    0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13,
    0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819,
    0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a,
    0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7,
    0xc67178f2,
};

#define SB_ROR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))

static void sb_sha_block(SbSha* s, const unsigned char* p)
{
    uint32_t w[64], a, b, c, d, e, f, g, h;
    for (int i = 0; i < 16; i++) {
        w[i] = (uint32_t) p[4 * i] << 24 | (uint32_t) p[4 * i + 1] << 16 | (uint32_t) p[4 * i + 2] << 8 | p[4 * i + 3];
    }
    for (int i = 16; i < 64; i++) {
        const uint32_t s0 = SB_ROR(w[i - 15], 7) ^ SB_ROR(w[i - 15], 18) ^ (w[i - 15] >> 3);
        const uint32_t s1 = SB_ROR(w[i - 2], 17) ^ SB_ROR(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    a = s->h[0], b = s->h[1], c = s->h[2], d = s->h[3], e = s->h[4], f = s->h[5], g = s->h[6], h = s->h[7];
    for (int i = 0; i < 64; i++) {
        const uint32_t t1 = h + (SB_ROR(e, 6) ^ SB_ROR(e, 11) ^ SB_ROR(e, 25)) + ((e & f) ^ (~e & g)) + sb_sha_k[i] + w[i];
        const uint32_t t2 = (SB_ROR(a, 2) ^ SB_ROR(a, 13) ^ SB_ROR(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
        h = g, g = f, f = e, e = d + t1, d = c, c = b, b = a, a = t1 + t2;
    }
    s->h[0] += a, s->h[1] += b, s->h[2] += c, s->h[3] += d, s->h[4] += e, s->h[5] += f, s->h[6] += g, s->h[7] += h;
}

static void sb_sha_init(SbSha* s)
{
    static const uint32_t iv[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                                    0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
    memcpy(s->h, iv, sizeof(iv));
    s->len = 0;
    s->used = 0;
}

static void sb_sha_add(SbSha* s, const unsigned char* p, size_t n)
{
    s->len += n;
    while (n > 0) {
        size_t take = 64u - s->used;
        if (take > n) {
            take = n;
        }
        memcpy(s->buf + s->used, p, take);
        s->used += (uint32_t) take, p += take, n -= take;
        if (s->used == 64u) {
            sb_sha_block(s, s->buf);
            s->used = 0;
        }
    }
}

static void sb_sha_end(SbSha* s, unsigned char out[32])
{
    const uint64_t bits = s->len * 8u;
    unsigned char pad = 0x80, len[8];
    sb_sha_add(s, &pad, 1);
    pad = 0;
    while (s->used != 56u) {
        sb_sha_add(s, &pad, 1);
    }
    for (int i = 0; i < 8; i++) {
        len[i] = (unsigned char) (bits >> (56 - 8 * i));
    }
    sb_sha_add(s, len, 8);
    for (int i = 0; i < 8; i++) {
        out[4 * i] = (unsigned char) (s->h[i] >> 24), out[4 * i + 1] = (unsigned char) (s->h[i] >> 16);
        out[4 * i + 2] = (unsigned char) (s->h[i] >> 8), out[4 * i + 3] = (unsigned char) s->h[i];
    }
}

/* ---- the stage's identity ------------------------------------------------------------------------------------ */

/* The first 64 bits of SHA-256(StageBuilder/VERSION, the file): 0 if it cannot be read. The release's version goes
 * in too, as the base stage each game makes for itself comes from that release's plan. */
static uint64_t sb_on_file_hash(const char* path)
{
    unsigned char* buf = (unsigned char*) sb_o_malloc(SB_ON_MAX_FILE);
    if (buf == NULL) {
        return 0;
    }
    SbSha s;
    sb_sha_init(&s);
    void* f = sb_o_fopen("StageBuilder/VERSION", "rb");
    if (f != NULL) {
        const size_t n = sb_o_fread(buf, 1, 256, f);
        sb_o_fclose(f);
        sb_sha_add(&s, buf, n);
    }
    sb_sha_add(&s, (const unsigned char*) "\0sbstage\0", 9);
    f = sb_o_fopen(path, "rb");
    size_t n = 0;
    if (f != NULL) {
        n = sb_o_fread(buf, 1, SB_ON_MAX_FILE, f);
        sb_o_fclose(f);
    }
    uint64_t h = 0;
    if (n >= 22u && n < SB_ON_MAX_FILE) {
        unsigned char d[32];
        sb_sha_add(&s, buf, n);
        sb_sha_end(&s, d);
        for (int i = 0; i < 8; i++) {
            h = h << 8 | d[i];
        }
        if (h == 0) {
            h = 1;
        }
    }
    sb_o_free(buf);
    return h;
}

/* This player's copy of the stage with hash h, into s_play_copy: 1 if found. */
static int sb_on_find(uint64_t h)
{
    static const char* const dirs[3] = { SB_EXPORT_DIR, SB_IMPORT_DIR, SB_ON_DOWNLOAD_DIR };
    static char names[SB_IMPORT_MAX][SB_IMPORT_NAME];
    char path[96];
    for (int d = 0; d < 3; d++) {
        const uint32_t k = sb_list_sbstage(dirs[d], names, SB_IMPORT_MAX);
        for (uint32_t i = 0; i < k; i++) {
            snprintf(path, sizeof(path), "%s/%s", dirs[d], names[i]);
            if (sb_on_file_hash(path) == h) {
                snprintf(s_play_copy, sizeof(s_play_copy), "%s", path);
                return 1;
            }
        }
    }
    return 0;
}

/* ---- quick chat, as maker/platform/online_sync.c ---------------------------------------------------------------- */

static uint32_t sb_on_now_ms(void) { return (uint32_t) (OSGetTime() / (OS_TIMER_CLOCK / 1000)); }

static void sb_on_wait_ms(uint32_t ms)
{
    const uint32_t t = sb_on_now_ms();
    while (sb_on_now_ms() - t < ms) {
        mu_poll(); /* the network and the retrace go on while the game waits */
    }
}

/* A message 0..15, -1 none, -2 the opponent has quick chat off. */
static int sb_on_poll(void)
{
    const int id = sb_on_opp_chat();
    if (id == 0) {
        return -1;
    }
    if (id == SB_ON_CHAT_DISABLED) {
        return -2;
    }
    for (int i = 0; i < 16; i++) {
        if (sb_on_chat_ids[i] == id) {
            return i;
        }
    }
    return -1;
}

static unsigned char sb_on_msg(unsigned k, unsigned data) { return sb_on_chat_ids[((k & 1u) << 3) | (data & 7u)]; }

static void sb_on_flush(uint32_t ms)
{
    const uint32_t t = sb_on_now_ms();
    while (sb_on_now_ms() - t < ms) {
        sb_on_wait_ms(5);
        (void) sb_on_poll();
    }
}

/* Exchanges n symbols each way, the initiator first. A responder's first message must be the proposal's tag (other
 * chat is not answered). before_reply, if set, runs when the responder has symbol `at` and before it answers it (its
 * answer is then out[at]). Returns 1 on success. */
static int sb_on_phase(unsigned char* out, unsigned char* in, int n, uint32_t first_ms, int at,
                       void (*before_reply)(unsigned char* out, const unsigned char* in))
{
    uint32_t limit = first_ms;
    for (int i = 0; i < n; i++) {
        const unsigned k = s_x.k;
        uint32_t start = sb_on_now_ms(), sent = 0;
        if (s_x.initiator) {
            sb_on_send(sb_on_msg(k, out[i]));
            sent = sb_on_now_ms();
        }
        for (;;) {
            sb_on_wait_ms(2);
            const int m = sb_on_poll();
            if (m == -2) {
                OSReport("sb_online: the opponent has quick chat off\n");
                return 0;
            }
            if (m >= 0) {
                const unsigned char data = (unsigned char) (m & 7);
                if (!s_x.initiator && k == 0 && data != SB_ON_MAGIC0) {
                    /* not a proposal: older chat (Melee Maker's), not answered */
                } else if ((unsigned) ((m >> 3) & 1) == (k & 1u)) {
                    in[i] = data;
                    if (!s_x.initiator) {
                        if (before_reply != NULL && i == at) {
                            before_reply(out, in);
                        }
                        s_x.last_reply = sb_on_msg(k, out[i]);
                        s_x.have_reply = 1;
                        sb_on_send(s_x.last_reply);
                    }
                    break;
                } else if (!s_x.initiator && s_x.have_reply) {
                    sb_on_send(s_x.last_reply); /* our answer got lost: the previous message again */
                }
            }
            if (s_x.initiator && sb_on_now_ms() - sent >= SB_ON_RESEND_MS) {
                sb_on_send(sb_on_msg(k, out[i]));
                sent = sb_on_now_ms();
            }
            if (sb_on_now_ms() - start >= limit) {
                OSReport("sb_online: no answer to message %u\n", k);
                return 0;
            }
        }
        s_x.k = k + 1u;
        limit = SB_ON_PROGRESS_MS;
    }
    return 1;
}

/* The responder's check, between the proposal's last symbol and its answer to the question that follows. */
static uint64_t s_offer;
static int s_have;

static void sb_on_unpack(const unsigned char* syms, uint64_t* h)
{
    uint64_t v = 0;
    for (int i = 0; i < 64; i++) {
        v = v << 1 | ((syms[i / 3] >> (2 - i % 3)) & 1u);
    }
    *h = v;
}

static void sb_on_pack(unsigned char* syms, uint64_t h)
{
    memset(syms, 0, SB_ON_HASH_SYMS);
    for (int i = 0; i < 64; i++) {
        syms[i / 3] |= (unsigned char) (((h >> (63 - i)) & 1u) << (2 - i % 3));
    }
}

/* ---- the exchange ---------------------------------------------------------------------------------------------- */

/* Initiator: the proposal, the question, the decision. Returns 1 to play the custom stage. */
static int sb_on_propose(uint64_t h, uint32_t first_ms)
{
    unsigned char out[SB_ON_P1_SYMS], in[SB_ON_P1_SYMS];
    out[0] = SB_ON_MAGIC0;
    out[1] = SB_ON_MAGIC1;
    sb_on_pack(out + 2, h);
    s_x.initiator = 1;
    if (!sb_on_phase(out, in, SB_ON_P1_SYMS, first_ms, -1, NULL)) {
        s_notice = "no answer";
        return 0;
    }
    unsigned char q = 0, a = 0;
    if (!sb_on_phase(&q, &a, 1, SB_ON_CHECK_MS, -1, NULL)) {
        s_notice = "no answer";
        return 0;
    }
    const int play = a == 1;
    /* The decision, a few times: the responder plays only if one arrives. */
    for (int i = 0; i < 4; i++) {
        sb_on_send(sb_on_msg(s_x.k, play ? 1u : 2u));
        sb_on_wait_ms(40);
    }
    s_notice = play ? "" : "they lack it";
    return play;
}

static void sb_on_check(unsigned char* out, const unsigned char* in)
{
    (void) in;
    out[0] = (unsigned char) (s_have ? 1 : 0);
}

/* Responder: listens up to listen_ms for a proposal. Returns 1 to play the custom stage, 0 for the plain one, -1 if
 * no proposal came. */
static int sb_on_answer(uint32_t listen_ms, int stage)
{
    unsigned char out[SB_ON_P1_SYMS], in[SB_ON_P1_SYMS];
    memset(out, 0, sizeof(out));
    s_x.initiator = 0;
    s_x.have_reply = 0;
    if (!sb_on_phase(out, in, 1, listen_ms, -1, NULL)) {
        return -1;
    }
    if (!sb_on_phase(out + 1, in + 1, SB_ON_P1_SYMS - 1, SB_ON_PROGRESS_MS, -1, NULL) ||
        in[1] != SB_ON_MAGIC1)
    {
        s_notice = "no answer";
        return 0;
    }
    sb_on_unpack(in + 2, &s_offer);
    s_have = 0;
    if (sb_on_find(s_offer)) {
        sb_base_prepare(stage);
        s_have = sb_base_ready(stage);
    }
    OSReport("sb_online: offered %08x%08x: %s\n", (unsigned) (s_offer >> 32), (unsigned) s_offer,
             s_have ? s_play_copy : "not here");
    unsigned char q = 0, a = 0;
    if (!sb_on_phase(&a, &q, 1, SB_ON_CHECK_MS, 0, sb_on_check)) {
        s_notice = "no answer";
        return 0;
    }
    /* The decision. */
    const uint32_t t = sb_on_now_ms();
    while (sb_on_now_ms() - t < 2000u) {
        sb_on_wait_ms(2);
        const int m = sb_on_poll();
        if (m < 0) {
            continue;
        }
        if ((unsigned) ((m >> 3) & 1) == (s_x.k & 1u)) {
            const int play = (m & 7) == 1;
            s_notice = play ? "" : s_have ? "no answer" : "you lack theirs";
            return play && s_have;
        }
        if (s_x.have_reply) {
            sb_on_send(s_x.last_reply);
        }
    }
    s_notice = "no answer";
    return 0;
}

/* The stage the match is on (external id, from Slippi's game info), and the two players' slots. */
static int sb_on_stage(int* local, int* remote)
{
#ifdef MU_NO_SLIPPI
    (void) local, (void) remote;
    return -1;
#else
    MuMatchState m;
    if (mu_slippi_load_match_state(&m) != 0) {
        return -1;
    }
    *local = m.local_index;
    *remote = m.remote_index;
    return (int) ((unsigned) m.game_info[0xE] << 8 | m.game_info[0xF]);
#endif
}

/* ---- entry points ---------------------------------------------------------------------------------------------- */

/* sb_play.c: a custom stage picked on the online stage select, played only if the opponent has it too. */
void sb_online_pick(const char* path, int host_stage)
{
    snprintf(s_pick_path, sizeof(s_pick_path), "%s", path != NULL ? path : "");
    s_pick_stage = host_stage;
    s_notice = "";
}

/* sb_play.c: the stage select starts again: no pick. */
void sb_online_clear(void)
{
    s_pick_path[0] = '\0';
    s_pick_stage = 0;
}

/* sb_play.c: the tile's hint after an online match: why the custom stage did not play, or "". */
const char* sb_online_notice(void) { return s_notice; }

void sb_online_notice_clear(void) { s_notice = ""; }

/* sb_base.c: the players agreed to play a custom stage in this online match. */
int sb_online_agreed(void) { return s_agreed; }

/* The tile is offered on the online stage select in Slippi Direct only (1v1, players who know each other). */
int sb_online_offered(void) { return mu_slippi_selected_mode() == SB_ON_DIRECT; }

/* maker/platform/hooks.c: a scene starts, its stage not loaded yet. */
void sb_online_scene_enter(void)
{
    if (!mu_slippi_in_online_game()) {
        return;
    }
    s_agreed = 0;
    sb_play_end();
    char pick[96];
    const int pick_stage = s_pick_stage;
    snprintf(pick, sizeof(pick), "%s", s_pick_path);
    sb_online_clear();
    if (mu_slippi_selected_mode() != SB_ON_DIRECT) {
        return;
    }
    int local = -1, remote = -1;
    const int stage = sb_on_stage(&local, &remote);
    if ((stage != 31 && stage != 32) || local > 1 || remote > 1 || local == remote) {
        return;
    }
    uint64_t mine = 0;
    if (pick[0] && pick_stage == stage) {
        sb_base_prepare(stage);
        if (sb_base_ready(stage)) {
            mine = sb_on_file_hash(pick);
        }
    }
    s_x.k = 0;
    s_x.have_reply = 0;
    sb_on_flush(SB_ON_FLUSH_MS);
    const uint32_t t = sb_on_now_ms();
    int play = 0;
    if (mine != 0 && local == 0) {
        play = sb_on_propose(mine, SB_ON_CONTACT_MS);
        snprintf(s_play_copy, sizeof(s_play_copy), "%s", pick);
    } else if (mine != 0) {
        /* slot 1: slot 0's proposal goes first, if it has one */
        play = sb_on_answer(SB_ON_SECOND_MS, stage);
        if (play < 0) {
            s_x.k = 0;
            play = sb_on_propose(mine, SB_ON_CONTACT_MS - SB_ON_SECOND_MS);
            snprintf(s_play_copy, sizeof(s_play_copy), "%s", pick);
        }
    } else {
        play = sb_on_answer(SB_ON_LISTEN_MS, stage);
        if (play < 0) {
            play = 0; /* nobody proposed: the plain stage, nothing to tell */
        }
    }
    sb_on_flush(SB_ON_FLUSH_MS); /* the decision's repeats, before Melee Maker's second exchange */
    OSReport("sb_online: %s on stage %d after %u ms%s%s\n", play > 0 ? "custom stage" : "plain stage", stage,
             (unsigned) (sb_on_now_ms() - t), play > 0 ? ": " : "", play > 0 ? s_play_copy : "");
    if (play > 0) {
        s_agreed = 1;
        sb_play_begin(s_play_copy);
    }
}

/* maker/platform/hooks.c: a scene ends. After an online match on a custom stage, the stage goes. */
void sb_online_scene_exit(void)
{
    if (s_agreed) {
        s_agreed = 0;
        sb_play_end();
    }
}
