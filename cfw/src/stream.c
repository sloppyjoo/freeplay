/* SD sample streaming (docs/STREAM_PLAN.md; after Tracker CE's "Hybrid SD Card Sample Streaming", MIT, see NOTICE).
 *
 * A sample whose 16-bit data is ST_MIN bytes or more keeps only its first ST_RES frames per channel in the pool. The
 * pool entry still says the full length (+0x0c), so Start / End, the length text and the slicer stay stock; the pool's
 * own size sums (insert FUN_600ca5fc, delete FUN_600c9f50: frames x channels x 2) run with the resident length
 * (view()). The rest is read from the sample's workspace copy (workspace/samples/NNN name.wav, written by stock or by
 * wswrite() here) through its cluster runs, straight from the card (disk_read: no FatFs seek, which has no fast seek).
 *
 * Pool side (load the start only, the size sums, the workspace copy, the cluster runs), the voices (a ring per sample
 * voice, the pump in the main loop), the screens (waveform peaks), stock's audition, exports and card remounts. */
#include "slice.h"
#include "ui.h"

#define cfw_st_insert ext_st_insert
#define cfw_st_delete ext_st_delete
#define cfw_st_hdr ext_st_hdr
#define cfw_st_load ext_st_load
#define cfw_st_wswrite ext_st_wswrite
#define cfw_st_preview ext_st_preview
#define cfw_st_update ext_st_update
extern int fw_pool_insert(void *pool, u32 slot, const char *path, u32 a4, void *progress);
extern void fw_pool_delete(void *pool, u32 slot);
extern int fw_wav_hdr(void *fsc, const char *path, u32 *frames, u32 *chans);
extern int fw_wav_load(void *fsc, const char *path, s16 *dest, u32 cap, u32 *rate, u32 *frames, u32 *chans, void *prog);
extern int fw_wav_info(u32 *info, void *fs, u32 h);
extern int fw_wav_ok(u32 *info);
extern void fw_wav_convert(void *vec, void *raw, u32 frames, u32 *info);
extern int fw_wav_write(void *fsc, const char *path, void *vec, u32 rate, u32 frames, void *prog);
extern char fw_app_obj[];
extern u8 fw_fatfs[];  /* FatFs FATFS of the card: +0 fs_type (0 = not mounted), +6 mount id */
extern int fw_disk_read(u32 pdrv, void *buf, u32 sector, u32 count);

#define ST_MIN (256u * 1024)  /* 16-bit data bytes from which a sample streams (Tracker CE's threshold) */
#define ST_RES 32768u         /* frames per channel kept in the pool (~0.74 s at 44.1 kHz, as Tracker CE) */
#define ST_RUNS 8192u         /* cluster runs of all the streamed samples, one table (a copy in more pieces than the room
                               * left: its start only plays, as a copy that is missing) */
#define ST_PATH 144            /* a workspace copy's path: "workspace/samples/", "NNN ", a name of up to 121 characters */
#define ST_SLOTS POOL_SLOTS   /* the table of streamed samples, by pool slot (as many as the pool has) */
#define ST_PK 256             /* waveform parts of a streamed sample (home.c mm_col past the pool's start) */
#define ST_MAGIC 0x5354524du
#define FS_OPEN 0x08          /* the loader's file system: open(out {h, ok}, fs, path, mode, 0), close, read, write */
#define FS_CLOSE 0x0c
#define FS_READ 0x10
#define FS_WRITE 0x14
typedef void fs_open_fn(u32 *out, void *fs, const char *path, u32 mode, u32 zero);
typedef void fs_close_fn(void *fs, u32 h);
typedef s32 fs_read_fn(void *fs, void *buf, u32 n, u32 h);
typedef s32 fs_write_fn(void *fs, const void *buf, u32 n, u32 h);
#define FS_FN(vt, slot, type) ((type *)PTR(vt, slot)) /* (vt: the file system's vtable, PTR(fs, 0)) */
#define FS_FSI 0x04           /* FATFS: fsi_flag (bit 0: FSInfo due at the next sync, bit 7: never written) */
#define FS_CSIZE 0x0a         /* FATFS: sectors per cluster (u16), data base sector +0x40 */
#define FS_DATABASE 0x40

struct st_run { u32 lba, n; };            /* n sectors from lba */
struct st_ent {
    u32 full, res;                         /* frames: the sample's, the pool's */
    const s16 *data0;                      /* channel 0 in the pool (moves with stock's repacking) */
    u32 data_off;                          /* byte offset of the data in the workspace copy */
    u8 nch, bound;                         /* channels; runs ready (1: 16 bits, nch channels: 2 x nch bytes a frame) */
    u16 nruns;                             /* its cluster runs: s->run[r0 ..] */
    u32 r0;
    char ws[ST_PATH];                      /* the workspace copy */
    u32 pk_done;                           /* frames folded into pk (the pump, when no voice needs the card) */
    s8 pk[ST_PK][2];                       /* the channels' lowest / highest (>> 8) in ST_PK equal parts: the waveform */
};
#define ST_VOICES 8              /* the sample tracks' voices (engine: app + APP_ENGINE + 4, instrument pointers) */
#define ST_RING 16384u           /* frames per channel per voice (~0.37 s) */
#define ST_CHUNK 4096u           /* frames per card read */
#define ST_WIN ((ST_MAXCH > 1 ? 88u : 95u) * AUDIO_BLOCK + 4) /* frames one block may read (128 x the pitch step +
                                                    * 3): up to 88 x the speed on the Play+ (the state's room; every
                                                    * pitch of a 44.1 / 48 kHz sample with an LFO's octave, 96 kHz to
                                                    * note 119), 95 x on the Play (mono: a block within the lead the pump
                                                    * keeps, ST_RING - ST_CHUNK, else its end always silent); wider:
                                                    * silent (stock takes any rate) */
#define ST_DENSE (16u * AUDIO_BLOCK + 4) /* a window up to this copied whole; wider, only the frames stock reads */
_Static_assert(ST_WIN <= ST_RING - ST_CHUNK, "a block wider than the pump's lead plays its end silent");
struct st_voice {
    void *rd;                              /* the sample reader (instrument + INST_READER) */
    const s16 *d0;                         /* the sample its last block played (reader data), its slot */
    volatile u32 slot;                     /* ST_SLOTS and up: none */
    volatile u32 pos;                      /* the reader's frame after its last block (audio interrupt) */
    volatile u32 lo, hi;                   /* frames in the ring (main loop; hi published after the data) */
    volatile u8 rev, gen;                  /* playing backwards; bumped by the interrupt on a new sample */
    u8 gen_seen, rd_ms;                    /* ms its last chunk took to read (the pump) */
    s16 (*d)[ST_RING];                     /* its ring, [ST_MAXCH] (after the voices; a power of two apart) */
};
#define ST_HEAD 2048u           /* frames a trig start keeps ready (~46 ms: the pump's time to catch up) */
#define ST_HEADS 48              /* trig starts past the pool's start kept ready (the pattern's, scanned) */
struct st_head {
    u16 slot;                              /* 0xffff = free */
    volatile u8 ready, want;               /* frames read; still wanted by the last scan */
    u32 f0;                                /* first frame */
    s16 d[ST_MAXCH][ST_HEAD];
};
/* The small fields first, then the table, then the big buffers, reached through pointers set once (computed from counts
 * read at run time: no offset or size past 64 KB becomes a literal, verify.py reads those as code addresses) */
struct st {
    u32 magic;
    u32 miss, reads;                       /* frames played as silence (the card was late), chunks read (tests: +4, +8) */
    u32 fsid, pk_gen;                      /* the card's mount the runs were made on; bumped when a waveform is done */
    const s16 *last_x;                     /* cfw_st_minmax's last sample (its slot in last_i, ST_SLOTS none) */
    u32 last_i;
    u32 pend_full, pend_ok, pend_nch, pend_on; /* the load inside one pool insert */
    u32 scan_ms;
    u16 bind_ms, pk_ms;                    /* a scan that found nothing to bind / no waveform to read: again in 50 ms */
    const u8 *rdp;                         /* the first frame read */
    s16 *tmp;                              /* [ST_TMP]: the workspace copy's planar frames (ST_TMP / nch a channel) */
    u8 *rd;                                /* [0x4800], 32-aligned: card reads */
    struct st_voice *v;                    /* [ST_VOICES] */
    s16 (*win)[ST_WIN];                    /* [ST_MAXCH]: one block's frames for the voice being rendered (interrupt) */
    struct st_head *h;                     /* [ST_HEADS] */
    struct st_run *run;                    /* [ST_RUNS]: the bound samples' cluster runs (st_ent r0, nruns) */
    u32 nrun;                              /* runs in use (pack()) */
    char src[0x100];                       /* the last streamed import's source (its workspace copy is made from it) */
    struct st_ent e[ST_SLOTS];                  /* (tests: ENT0 = its offset) */
};
_Static_assert(__builtin_offsetof(struct st, e) == 340 && sizeof(struct st_ent) == 684 &&
                   __builtin_offsetof(struct st_ent, r0) == 20 && __builtin_offsetof(struct st_ent, ws) == 24 &&
                   __builtin_offsetof(struct st, run) == 76,
               "tests/vdev_stream.py: ENT0 340, ENT 684, sent()'s r0 20 / ws 24, the run table +76");
/* after the table, 32-aligned: tmp, rd, run, win, h, then v (placed from h at run time) */
#define ST_TMP 0x4800u /* s16s */
#define ST_BIG (ST_TMP * 2 + 0x4800 + ST_MAXCH * ST_WIN * 2 + ST_RUNS * sizeof(struct st_run) + \
                ST_HEADS * sizeof(struct st_head) + \
                ST_VOICES * sizeof(struct st_voice) + ST_VOICES * ST_MAXCH * ST_RING * 2)
_Static_assert(sizeof(struct st) + 32 + ST_BIG <= CFW_STREAM_RESERVE, "stream.c's state is bigger than its reserve");

#define ST_OFF 0x2d4f4646u /* magic of a state switched off (tests: the same image loading whole) */
#ifdef ST_STATE_AT /* the K66: its room at the sample pool's top (streamk.c), not hooks.c's arena */
#undef cfw_state_new
#define cfw_state_new(z) (cfw_res_take() ? (void *)ST_STATE_AT : 0)
#endif

static struct st *live(void) /* the state when it is set up, else 0 (the readers: none made) */
{
    struct st *s = cfw_ram.stream;
    return s && s->magic == ST_MAGIC ? s : 0;
}

static struct st *st(void) /* the state, made the first time (0: streaming off, or no room) */
{
    struct st *s = live();
    if (s)
        return s;
    s = cfw_ram.stream;
    if (s && s->magic == ST_OFF)
        return 0;
    if (!cfw_ext_ok() || !(s = cfw_state_new(0)))
        return 0;
    u32 ne = cfw_opaque(ST_SLOTS), nh = cfw_opaque(ST_HEADS); /* (no offset past 64 KB folds into a literal) */
    cfw_zero(s, (u32)((char *)&s->e[ne] - (char *)s));
    char *b = (char *)(((u32)&s->e[ne] + 31) & ~31u);
    s->tmp = (s16 *)b, b += ST_TMP * 2;
    s->rd = (u8 *)b, b += 0x4800;
    s->run = (struct st_run *)b, b += cfw_opaque(ST_RUNS) * sizeof(struct st_run);
    s->win = (s16(*)[ST_WIN])b, b += ST_MAXCH * ST_WIN * 2; /* (a silent block's reads past it: times 0) */
    s->h = (struct st_head *)b;
    s->v = (struct st_voice *)(s->h + nh);
    for (u32 i = 0; i < ST_HEADS; i++)
        s->h[i].slot = 0xffff;
    s16(*ring)[ST_RING] = (s16(*)[ST_RING])(s->v + ST_VOICES);
    for (u32 i = 0; i < ST_VOICES; i++) { /* (the rings need no zeroing) */
        cfw_zero(&s->v[i], sizeof s->v[0]);
        s->v[i].slot = 0xffffffffu; /* (none until the interrupt sees its sample) */
        s->v[i].d = ring + i * ST_MAXCH;
    }
    s->magic = ST_MAGIC;
    cfw_ram.stream = s;
    return s;
}

#define WAV_BUF 0x9000 /* stock's WAV read buffer (fsc + 4): bytes */
static u32 *entry(void *pool, u32 i) { return (u32 *)((char *)PTR(pool, POOL_ENTRIES) + i * POOL_ENTRY_SIZE); }
enum { EW_CH_BEGIN = ENT_CH_BEGIN / 4, EW_CH_END = ENT_CH_END / 4, EW_FRAMES = ENT_FRAMES / 4 }; /* entry() as words */

/* an entry still the sample it was streamed for (stock may clear the pool without telling: a new project) */
static int valid(void *pool, struct st_ent *e, u32 i, u32 frames)
{
    u32 *p = entry(pool, i);
    return e->full && p[EW_CH_BEGIN] != p[EW_CH_END] && (p[EW_CH_END] - p[EW_CH_BEGIN]) >> 2 == e->nch && p[EW_FRAMES] == frames &&
           *(const s16 **)p[EW_CH_BEGIN] == e->data0;
}

/* the pool's size sums see the resident length (res = 1) or the full one */
static void view(struct st *s, void *pool, int res)
{
    for (u32 i = 0; i < ST_SLOTS; i++) {
        struct st_ent *e = &s->e[i];
        if (!e->full)
            continue;
        if (!valid(pool, e, i, res ? e->full : e->res)) {
            e->full = 0;
            continue;
        }
        entry(pool, i)[EW_FRAMES] = res ? e->res : e->full;
    }
}

/* after stock moved the data: the new places */
static void rebase(struct st *s, void *pool)
{
    s->last_x = 0; /* (of_data looks again: a sample may now be at the address it last met) */
    for (u32 i = 0; i < ST_SLOTS; i++) {
        u32 *p = entry(pool, i);
        if (s->e[i].full)
            s->e[i].data0 = p[EW_CH_BEGIN] != p[EW_CH_END] ? *(const s16 **)p[EW_CH_BEGIN] : 0;
    }
}

/* ---- the pool's insert and delete (call sites in stock; target.json) -------------------------------------------- */

/* a slot's sample replaced or gone: its voices take the next as new (their rings emptied: another sample can start at
 * the same address, a project's first slot always does), its trig starts are read again; so do the voices on no
 * streamed sample (the data they last played may be a streamed one's now) */
static void forget(struct st *s, u32 slot)
{
    for (u32 i = 0; i < ST_VOICES; i++)
        if (s->v[i].slot == slot || s->v[i].slot >= ST_SLOTS)
            s->v[i].d0 = 0;
    for (u32 i = 0; i < ST_HEADS; i++)
        if (s->h[i].slot == slot)
            s->h[i].ready = 0;
}

/* a WAV file's bytes per frame (stock's info: channels x bytes per sample) */
static u32 wav_bpf(const u32 *info) { return AT(info, WAV_CHANS, u16) * (AT(info, WAV_BITS, u16) >> 3); }

int cfw_st_insert(void *pool, u32 slot, const char *path, u32 a4, void *progress)
{
    struct st *s = st();
    if (!s || slot >= ST_SLOTS)
        return fw_pool_insert(pool, slot, path, a4, progress);
    view(s, pool, 1);
    s->e[slot].full = 0;
    forget(s, slot);
    s->pend_ok = s->pend_full = 0;
    const char *b = path, *q; /* the file's name */
    for (q = path; *q; q++)
        if (*q == '/')
            b = q + 1;
    int own = cfw_str_is(path + (*path == '/'), "workspace/"); /* (stock's own copy; not a folder of that name elsewhere) */
    int proj = cfw_str_is(path, "/Projects/"); /* (a project's own samples; not any folder starting "/P") */
    /* the copy's path fits ws (an import's name gets "NNN " in front), the source's src; else whole, as stock (1.0.2 and
     * before: 62 characters in all, so a longer path, or a copy's name over 40 at the next boot or in a project opened,
     * loaded whole: "Not enough sample memory", samples missing) */
    s->pend_on = (u32)(q - b) < ST_PATH - (own || proj ? 18u : 22u) && (u32)(q - path) < (own ? ST_PATH : sizeof s->src);
    int r = fw_pool_insert(pool, slot, path, a4, progress);
    s->pend_on = 0;
    rebase(s, pool);
    if (!r && s->pend_ok) {
        struct st_ent *e = &s->e[slot];
        u32 *p = entry(pool, slot);
        e->full = s->pend_full, e->res = p[EW_FRAMES], e->nch = s->pend_nch, e->bound = 0;
        cfw_zero(e->pk, sizeof e->pk); /* (its waveform: the last sample's until read; a re-bind keeps them) */
        e->data0 = *(const s16 **)p[EW_CH_BEGIN];
        __asm__ volatile("dmb" ::: "memory");
        forget(s, slot); /* (a voice that met the new data during the insert took it for no streamed sample) */
        /* the workspace copy: this file when it is one, the project file's name under workspace/samples (stock copies
         * the project's samples there after loading them), or the import's (set by its copy, wswrite()) */
        if (own)
            cfw_put_strn(e->ws, path, ST_PATH);
        else if (proj)
            cfw_put_strn(cfw_put_str(e->ws, "workspace/samples/"), b, ST_PATH - 18);
        else
            e->ws[0] = 0, cfw_put_strn(s->src, path, sizeof s->src);
    }
    view(s, pool, 0);
    return r;
}

void cfw_st_delete(void *pool, u32 slot)
{
    struct st *s = st();
    if (!s) {
        fw_pool_delete(pool, slot);
        return;
    }
    view(s, pool, 1);
    if (slot < ST_SLOTS)
        s->e[slot].full = 0, forget(s, slot);
    fw_pool_delete(pool, slot);
    rebase(s, pool);
    forget(s, ST_SLOTS); /* (the samples after it moved down: the voices on no streamed sample look again) */
    view(s, pool, 0);
}

/* ---- the load inside an insert: the header's length, then the start only -------------------------------------- */

int cfw_st_hdr(void *fsc, const char *path, u32 *frames, u32 *chans)
{
    int r = fw_wav_hdr(fsc, path, frames, chans);   /* (channels clamped to 2 by stock) */
    struct st *s = st();
    if (r && s && s->pend_on && *frames > ST_RES && *frames * *chans * 2 >= ST_MIN)
        *frames = ST_RES;                            /* the room the insert makes: the start only (cfw_st_load) */
    return r;
}

/* The card's commands (stock's NXP driver, fsl_sd): a FatFs read or write of whole sectors goes straight between the
 * card and the buffer, one command per cluster at most (FatFs splits at cluster ends), if the buffer is 4-aligned; one
 * that is not, the driver copies through its own, one sector per command. A part sector goes through the FIL's buffer,
 * a command of its own. So the reads and writes below end at 32 KB of the file (whole clusters, or within one) from a
 * buffer 4-aligned against the file offset. */
#define BLK 0x8000u
_Static_assert(BLK / 2 <= ST_TMP && BLK <= WAV_BUF, "a write's frames fit tmp (a channel: ST_TMP / nch), and raw");
static u32 to_blk(u32 off) { return BLK - off % BLK; } /* bytes from a file offset to the next 32 KB */

/* a mono 16-bit file whose data is not 4-aligned against its place in the pool (2 mod 4 after a sample of an odd
 * length): stock's loader reads it straight into the pool, a sector per command; read here into stock's buffer at b
 * (4-aligned against the file offset, at), then copied. Stock's result: its rate, length and one channel, 1 when the
 * pool has no room */
static int mono16(void *fs, u32 h, u8 *b, u32 at, s16 *dest, u32 cap, const u32 *info, u32 *rate, u32 *frames,
                  u32 *chans, void *prog)
{
    u32 n = U32(info, WAV_DATA_LEN) / 2 * 2;
    *rate = U32(info, WAV_RATE), *frames = n / 2, *chans = 1;
    if (n / 2 > cap)
        return 1;
    fs_read_fn *rd = FS_FN(PTR(fs, 0), FS_READ, fs_read_fn);
    for (u32 done = 0, k, i = 1; done < n; done += k, i++) {
        k = to_blk(at + done) < n - done ? to_blk(at + done) : n - done;
        if (rd(fs, b, k, h) != (s32)k)
            return 2;
        cfw_copy((u8 *)dest + done, b, k);
        if (!(i & 3))
            cfw_progress(prog, (float)(done + k) / n);   /* (every 4 reads, as stock's) */
    }
    return 0;
}

/* n frames of the open file h read through raw (its size at a time) into vec's channels (fw_wav_convert advances
 * them): 0, 2 a short read */
static int convert(void *fs, u32 h, u8 *raw, u32 *vec, u32 n, u32 *info)
{
    u32 bpf = wav_bpf(info), step = WAV_BUF / bpf;
    for (u32 done = 0, k; done < n; done += k) {
        k = n - done < step ? n - done : step;
        if (FS_FN(PTR(fs, 0), FS_READ, fs_read_fn)(fs, raw, k * bpf, h) != (s32)(k * bpf))
            return 2;
        fw_wav_convert(vec, raw, k, info);
    }
    return 0;
}

int cfw_st_load(void *fsc, const char *path, s16 *dest, u32 cap, u32 *rate, u32 *frames, u32 *chans, void *prog)
{
    struct st *s = st();
    if (!s || !s->pend_on)                  /* (inside an insert: cfw_st_insert) */
        return fw_wav_load(fsc, path, dest, cap, rate, frames, chans, prog);
    void *fs = PTR(fsc, 0);
    u8 *raw = PTR(fsc, 4);                  /* stock's read buffer (WAV_BUF bytes, 4-aligned) */
    u32 h[2] = {0, 0}, info[11];
    FS_FN(PTR(fs, 0), FS_OPEN, fs_open_fn)(h, fs, path, 0, 0);
    if (!(u8)h[1])
        return 2;
    int r = 2;
    if (fw_wav_info(info, fs, h[0]) && fw_wav_ok(info)) {
        u32 nch = AT(info, WAV_CHANS, u16) > ST_MAXCH ? ST_MAXCH : AT(info, WAV_CHANS, u16), bpf = wav_bpf(info);
        u32 all = U32(info, WAV_DATA_LEN) / bpf, n = ST_RES;
        u32 at = U32(PTR((void *)h[0], FILE_FIL), FIL_FPTR); /* the data's offset in the file */
        if (all <= ST_RES || all * nch * 2 < ST_MIN)         /* loads whole: stock's own loader */
            r = AT(info, WAV_FORMAT, u16) == 1 && AT(info, WAV_CHANS, u16) == 1 && AT(info, WAV_BITS, u16) == 16 &&
                        ((u32)dest - at) & 3 ? mono16(fs, h[0], raw + (at & 3), at, dest, cap, info, rate, frames, chans,
                                                      prog) : 3;
        else if (n * nch > cap)
            r = 1;
        else {
            s->pend_full = all, s->pend_nch = nch;
            s16 *ch[2] = {dest, dest + n};      /* (the converter mixes a file down to nch, as stock's load) */
            u32 vec[3] = {(u32)ch, (u32)(ch + nch), (u32)(ch + nch)};
            *rate = U32(info, WAV_RATE), *frames = n, *chans = nch;
            r = convert(fs, h[0], raw, vec, n, info);
            s->pend_ok = !r;
        }
    }
    FS_FN(PTR(fs, 0), FS_CLOSE, fs_close_fn)(fs, h[0]);
    if (r == 3)
        return fw_wav_load(fsc, path, dest, cap, rate, frames, chans, prog);
    if (!r)
        cfw_progress(prog, 1.0f);
    return r;
}

/* ---- the import's workspace copy: stock writes it from the pool, which holds only the start of a streamed sample --- */

/* the streamed slot whose sample starts at d0 (its first channel's data), ST_SLOTS if none */
static u32 slot_of(const struct st *s, const void *d0)
{
    u32 i = 0;
    while (i < ST_SLOTS && !(s->e[i].full && s->e[i].data0 == d0))
        i++;
    return i;
}

/* a copy closed without FatFs's FSInfo write (sector 1, the free-cluster count: at every close that took clusters),
 * left due for the next close of a written file: the batch's workspace save after its copies (FUN_600cce38) */
static void ws_close(void *fs, u32 h)
{
    u8 *fsi = (u8 *)PTR(PTR((void *)h, FILE_FIL), FIL_FS) + FS_FSI, never = *fsi & 0x80;
    *fsi |= 0x80;
    FS_FN(PTR(fs, 0), FS_CLOSE, fs_close_fn)(fs, h);
    *fsi = (*fsi & 0x7f) | never;
}

/* a workspace copy's header, as stock's writer (FUN_600cb27c) makes it: PCM, 16 bits; riff: its RIFF size */
static int ws_hdr(void *fs, u32 h, u32 nch, u32 rate, u32 len, u32 riff)
{
    u32 hd[11] = {WAV_RIFF, riff, WAV_WAVE, WAV_FMT, 16, 1 | nch << 16, rate, rate * nch * 2, nch * 2 | 16 << 16,
                  WAV_DATA, len};
    return FS_FN(PTR(fs, 0), FS_WRITE, fs_write_fn)(fs, hd, 44, h) == 44 ? 0 : 2;
}

/* a copy's next write from frame done of all (bpf bytes a frame: 2 or 4): to its next 32 KB (44, 32 KB: whole frames) */
static u32 ws_frames(u32 done, u32 bpf, u32 all)
{
    u32 k = to_blk(44 + done * bpf) / bpf;
    return k < all - done ? k : all - done;
}

/* frames at..at + k of nch planar channels interleaved into o (4-aligned), written */
static int ws_put(void *fs, u32 h, s16 *o, s16 *const *ch, u32 nch, u32 at, u32 k)
{
    s16 *p = o;
    for (u32 f = at; f < at + k; f++)
        for (u32 c = 0; c < nch; c++)
            *p++ = ch[c][f];
    return FS_FN(PTR(fs, 0), FS_WRITE, fs_write_fn)(fs, o, k * nch * 2, h) == (s32)(k * nch * 2) ? 0 : 2;
}

/* the copy of a sample in the pool, as stock's writer makes it (the RIFF size 8 more than the file's), written through
 * stock's buffer, every write ending at 32 KB of the file (stock's 5 KB writes after the header took two commands per
 * 5 KB, a mono sample 2 mod 4 in the pool one per sector) */
static int ws_pool(void *fsc, const char *path, void *vec, u32 rate, u32 frames, void *prog)
{
    void *fs = PTR(fsc, 0);
    s16 *const *ch = PTR(vec, 0);
    u32 nch = (u32)((s16 *const *)PTR(vec, 4) - ch), len = frames * nch * 2, h[2] = {0, 0};
    if (nch - 1 > 1)                         /* (every pool sample has 1 or 2 channels) */
        return fw_wav_write(fsc, path, vec, rate, frames, prog);
    FS_FN(PTR(fs, 0), FS_OPEN, fs_open_fn)(h, fs, path, 1, 0);
    if (!(u8)h[1])
        return 2;
    int r = ws_hdr(fs, h[0], nch, rate, len, len + 44);
    for (u32 done = 0, k, i = 1; done < frames && !r; done += k, i++) {
        k = ws_frames(done, nch * 2, frames);
        r = ws_put(fs, h[0], PTR(fsc, 4), ch, nch, done, k); /* (stock's read buffer: free while it copies) */
        if (!(i % 3) || done + k == frames)  /* (each a display frame: every 96 KB, near stock's 100 KB mono writes) */
            cfw_progress(prog, (float)(done + k) / frames);
    }
    ws_close(fs, h[0]);
    return r;
}

int cfw_st_wswrite(void *fsc, const char *path, void *vec, u32 rate, u32 frames, void *prog)
{
    struct st *s = st();
    u32 ix = s ? slot_of(s, *(const void **)PTR(vec, 0)) : ST_SLOTS;
    struct st_ent *e = ix < ST_SLOTS ? &s->e[ix] : 0;
    if (!e || !s->src[0])
        return ws_pool(fsc, path, vec, rate, frames, prog);
    void *fs = PTR(fsc, 0), *vt = PTR(fs, 0);
    u8 *raw = PTR(fsc, 4);
    u32 hi[2] = {0, 0}, ho[2] = {0, 0}, info[11];
    int r = 2;
    FS_FN(vt, FS_OPEN, fs_open_fn)(hi, fs, s->src, 0, 0);
    if ((u8)hi[1]) /* (no copy made of a source gone) */
        FS_FN(vt, FS_OPEN, fs_open_fn)(ho, fs, path, 1, 0);
    if ((u8)hi[1] && (u8)ho[1] && fw_wav_info(info, fs, hi[0]) && fw_wav_ok(info)) {
        u32 nch = e->nch, bpf = wav_bpf(info), all = U32(info, WAV_DATA_LEN) / bpf, len = all * nch * 2;
        s16 *t[2] = {s->tmp, s->tmp + ST_TMP / nch};
        /* the copy's clusters taken first (seeking to its length, then back): FatFs's window on the FAT then moves
         * between the two files' FAT sectors to read only, where taking each cluster while reading the source wrote
         * the copy's FAT sector back (both FATs) at every cluster */
        void *fil = PTR((void *)ho[0], FILE_FIL);
        r = all == e->full && !fw_f_lseek(fil, 44 + len) && !fw_f_lseek(fil, 0) ? ws_hdr(fs, ho[0], nch, rate, len, len + 36)
                                                                                : 2;
        u32 done = 0;
        for (u32 k; done < all && !r;) {
            k = ws_frames(done, nch * 2, all);
            s16 *ch[2] = {t[0], t[1]};
            u32 v[3] = {(u32)ch, (u32)(ch + nch), (u32)(ch + nch)};
            if (!(r = convert(fs, hi[0], raw, v, k, info)) && !(r = ws_put(fs, ho[0], (s16 *)raw, t, nch, 0, k)))
                done += k, cfw_progress(prog, (float)done / (float)all);
        }
        if (r && all == e->full && !fw_f_lseek(fil, 0)) /* failed: the header says the frames written (the clusters
                                                         * taken ahead hold the card's old data) */
            ws_hdr(fs, ho[0], nch, rate, done * nch * 2, done * nch * 2 + 36);
    }
    if ((u8)hi[1])
        FS_FN(vt, FS_CLOSE, fs_close_fn)(fs, hi[0]);
    if ((u8)ho[1])
        ws_close(fs, ho[0]);
    if (!r) {
        cfw_put_strn(e->ws, path, ST_PATH);
        e->bound = 0;
    }
    s->src[0] = 0;
    return r;
}

/* ---- the cluster runs of a workspace copy (main loop) ------------------------------------------------------------ */

/* the runs of the bound samples packed at the table's start, in their order (bind's slot is not bound yet: its runs
 * dropped, made anew) */
static void pack(struct st *s)
{
    u32 w = 0;
    for (u32 from = 0;;) {
        struct st_ent *n = 0;
        for (u32 i = 0; i < ST_SLOTS; i++) {
            struct st_ent *e = &s->e[i];
            if (e->full && e->bound == 1 && e->nruns && e->r0 >= from && (!n || e->r0 < n->r0))
                n = e;
        }
        if (!n)
            break;
        from = n->r0 + n->nruns;
        for (u32 k = 0; k < n->nruns; k++)
            s->run[w + k] = s->run[n->r0 + k]; /* (w <= r0: down) */
        n->r0 = w, w += n->nruns;
    }
    s->nrun = w;
}

static void bind(struct st *s, struct st_ent *e) /* e: not bound yet (bound 0), its workspace path set */
{
    u32 f[FILE_OBJ_SIZE / 4], hd[3], off = 12, bits = 0, fmt = 0, nch = 0, size = 0;
    if (!cfw_fopen(f, e->ws, FA_READ)) {
        e->bound = 2; /* (failed: not tried on every pass, which kept the later slots unbound; a remount retries) */
        return;
    }
    int ok = fw_file_read(f, hd, 12) == 12 && hd[0] == WAV_RIFF && hd[2] == WAV_WAVE;
    for (int i = 0; ok && i < 12; i++) {           /* the chunks, as stock walks them (FUN_600cb454) */
        u32 c[2], fm[4];
        if (fw_file_read(f, c, 8) != 8) {
            ok = 0;
            break;
        }
        off += 8;
        if (c[0] == WAV_FMT) {
            if (c[1] < 16 || fw_file_read(f, fm, 16) != 16) {
                ok = 0;
                break;
            }
            fmt = fm[0] & 0xffff, nch = fm[0] >> 16, bits = fm[3] >> 16;
            c[1] -= 16, off += 16;
        } else if (c[0] == WAV_DATA) {
            size = c[1];
            break;
        }
        c[1] += c[1] & 1 && c[0] != WAV_FMT;
        off += c[1];
        void *fil = PTR(f, FILE_FIL);
        ok = !fw_f_lseek(fil, off);
    }
    u32 bpf = nch * (bits >> 3);
    ok = ok && size && fmt == 1 && bits == 16 && nch == e->nch /* (e->nch <= ST_MAXCH) */ &&
         size / bpf >= e->full; /* (a 16-bit file as stock writes it: the voices read it as the pool holds it) */
    u32 nr = 0;
    pack(s);
    struct st_run *run = s->run + s->nrun;
    if (ok) {
        void *fil = PTR(f, FILE_FIL), *fs = PTR(fil, FIL_FS);
        u32 cs = AT(fs, FS_CSIZE, u16), bcs = cs * 512, base = U32(fs, FS_DATABASE), end = off + e->full * bpf;
        /* every cluster the data touches: seeking to a cluster's end leaves FIL.clust on it, without reading data */
        for (u32 o = off - off % bcs; o < end && ok; o += bcs) {
            ok = !fw_f_lseek(fil, o + bcs) && U32(fil, FIL_CLUST) >= 2;
            u32 lba = base + (U32(fil, FIL_CLUST) - 2) * cs;
            if (!ok)
                break;
            if (nr && run[nr - 1].lba + run[nr - 1].n == lba)
                run[nr - 1].n += cs;
            else if (nr < ST_RUNS - s->nrun)
                run[nr].lba = lba, run[nr++].n = cs;
            else
                ok = 0;
        }
        e->data_off = off % bcs;            /* the data's offset into its first run (runs start at its cluster) */
    }
    fw_file_close(f);
    e->nruns = (u16)(ok ? nr : 0), e->r0 = s->nrun, e->pk_done = 0;
    s->nrun += e->nruns;
    e->bound = ok ? 1 : 2;
}

static int pump(struct st *s);

/* main loop, every pass */
void cfw_st_tick(void)
{
    struct st *s = st();
    if (!s || !fw_fatfs[0])                  /* the card not mounted (USB storage, removed): no reads */
        return;
    u32 id = AT(fw_fatfs, 6, u16);
    if (id != s->fsid) {                     /* mounted again: the files may have moved, runs made anew */
        s->fsid = id;
        for (u32 i = 0; i < ST_SLOTS; i++)
            s->e[i].bound = 0;
    }
    if (pump(s))                             /* (a voice short of frames: a slow pass, cfw_catch_up's, would leave the */
        pump(s);                             /* card idle; the sound before the screen) */
    if ((u16)(fw_millis - s->bind_ms) < 50)  /* (the table is 255 entries of 684 bytes: not scanned on every pass) */
        return;
    for (u32 i = 0; i < ST_SLOTS; i++)
        if (s->e[i].full && !s->e[i].bound && s->e[i].ws[0]) {
            bind(s, &s->e[i]);
            return;                              /* one a pass */
        }
    s->bind_ms = (u16)fw_millis;
}

/* ---- the voices: a block past the pool's start plays from the voice's ring (audio interrupt) ------------------- */

extern void fw_reader_update(void *rd);

static int fill(struct st *s, struct st_ent *e, struct st_voice *v, u32 f, u32 k);
static int heads(struct st *s);
static int in_isr(void)
{
    u32 x;
    __asm__ volatile("mrs %0, ipsr" : "=r"(x));
    return (x & 0x1ff) != 0;
}

/* the ring emptied, to start at frame f: hi first (the audio interrupt reads [lo, hi) between any two stores: empty) */
static void ring_at(struct st_voice *v, u32 f)
{
    v->hi = 0;
    v->lo = f;
    v->hi = f;
}

/* frames [lo, hi) of e into v's ring, read at once (outside the interrupt: no pump runs meanwhile) */
static void cover(struct st *s, struct st_ent *e, struct st_voice *v, u32 lo, u32 hi)
{
    lo = lo < e->res ? e->res : lo;
    hi = hi > e->full ? e->full : hi;
    if (e->bound != 1 || hi <= lo || (v->gen == v->gen_seen && lo >= v->lo && hi <= v->hi))
        return;
    v->gen_seen = v->gen;
    u32 f = hi - lo > ST_CHUNK || lo < ST_CHUNK / 2 + e->res ? lo : lo - ST_CHUNK / 2; /* (room behind for reverse) */
    ring_at(v, f);
    while (v->hi < hi && v->hi - v->lo + ST_CHUNK <= ST_RING) {
        u32 k = e->full - v->hi < ST_CHUNK ? e->full - v->hi : ST_CHUNK;
        if (!fill(s, e, v, v->hi, k))
            return;
        v->hi += k;
    }
}

/* the ready trig start of slot that holds frame f, or 0 */
static const struct st_head *head_at(const struct st *s, u32 slot, u32 f)
{
    for (u32 i = 0; i < ST_HEADS; i++) {
        const struct st_head *h = &s->h[i];
        if (h->slot == slot && h->ready && f - h->f0 < ST_HEAD)
            return h;
    }
    return 0;
}

/* k frames from x to d (x 0: zeros); the audio interrupt's copies (cfw_copy goes byte by byte) */
static void put(s16 *d, const s16 *x, u32 k)
{
    if (x)
        while (k--)
            *d++ = *x++;
    else
        while (k--)
            *d++ = 0;
}

/* frame f of the data at d0 is in the pool (below its end: the reserved room above, then the memory's end) */
static int in_pool(const s16 *d0, u32 f)
{
    void *pool = cfw_app_pool(fw_app_obj);
    u32 a = (u32)d0, end = pool ? U32(pool, POOL_DATA) + U32(pool, POOL_CAP) * 2 : 0;
    return a <= end && f <= (end - a) / 2;
}

/* reader vtable slot 0 (the audio graph's update) */
void cfw_st_update(void *rd)
{
    struct st *s = live();
    if (!s || !U8(rd, RD_ACTIVE)) {
        fw_reader_update(rd);
        return;
    }
    struct st_voice *v = 0;
    for (u32 i = 0; i < ST_VOICES && !v; i++)
        if (s->v[i].rd == rd)
            v = &s->v[i];
    const s16 *d0 = PTR(rd, RD_DATA);
    if (v && v->d0 != d0) {                /* a new sample on this voice */
        v->d0 = d0, v->slot = slot_of(s, d0), v->hi = v->lo = 0;
        v->gen++;
    }
    u32 sl = v ? v->slot : slot_of(s, d0); /* (before the pump's first pass: no voice table yet) */
    struct st_ent *e = sl < ST_SLOTS ? &s->e[sl] : 0;
    u32 pos = U32(rd, RD_POS), rev = U8(rd, RD_REVERSE);
    float step = AT(rd, RD_STEP, float);
    u32 span = (u32)(step * (float)AUDIO_BLOCK) + 3, lo = rev ? (pos > span ? pos - span : 0) : pos,
        hi = rev ? pos + 2 : pos + span;
    if (e && hi > e->full + 2)
        hi = e->full + 2;                  /* (past the sample's end: up to its last frames) */
    /* stock's own update: not a streamed sample (any more: an entry reset by a delete or a new view has full 0 while a
     * voice still plays it), or nothing past the pool's start; a voice already past the pool's end (its streamed sample
     * deleted or replaced as it played: stock's delete leaves the voice on, FUN_600ccd14) plays a silent block */
    int own = e && e->data0 == d0 && e->full && hi > e->res;
    if (!own && (!v || in_pool(d0, pos))) {
        fw_reader_update(rd);
        if (v)
            v->pos = U32(rd, RD_POS), v->rev = (u8)rev;
        return;
    }
    if (own && v && !in_isr())             /* rendered outside the audio interrupt (an export): read now */
        cover(s, e, v, lo, hi);
    /* the block's frames (stock never reads the pool past the start: data it does not hold, or past the memory) */
    u32 n = own && hi > lo ? hi - lo : 0, ok = n && v && e->bound == 1 && v->gen == v->gen_seen, rlo = ok ? v->lo : 0,
        rhi = ok ? v->hi : 0;
    __asm__ volatile("dmb" ::: "memory");
    const s16 *w[ST_MAXCH];
    for (u32 c = 0; c < ST_MAXCH; c++)
        w[c] = s->win[c] - lo;
    if (n && n <= ST_WIN && lo >= rlo && hi <= rhi && lo / ST_RING == (hi - 1) / ST_RING) { /* in the ring in one piece:
                                                                                                  * read there */
        for (u32 c = 0; c < e->nch; c++)
            w[c] = v->d[c] - (lo - lo % ST_RING);
    } else if (!n || n > ST_WIN) { /* gone, past the end, or wider than the window: a silent block, from its first frame
                                    * (the level it ramps from 0, its gain 0: hooks.c cfw_reader_gain), its reads in this
                                    * state */
        AT(rd, RD_LEVEL, s16) = 0;
        cfw_ram.st_mute = rd;
        s->miss += n ? hi - (lo > e->res ? lo : e->res) : 0;
    } else { /* the frames stock reads (by each of the block's samples p and p + 1, in reverse p and p - 1: it steps by
              * whole frames and a 16-bit fraction): a narrow window whole; a wide one (a high pitch: the audio
              * interrupt's time) only by each sample's position a (stock's: a - 2 .. a + 2); run by run: the pool's
              * start, the ring, a ready trig start; what none has plays silent */
        const struct st_head *h = head_at(s, sl, lo > e->res ? lo : e->res);
        u32 h0 = h ? h->f0 : 0xffffffffu, k, all = n <= ST_DENSE;
        for (u32 i = 0; i < (all ? 1u : AUDIO_BLOCK); i++) {
            u32 q = (u32)((float)i * step), a = rev ? (pos > q ? pos - q : 0) : pos + q,
                f0 = all || a < lo + 2 ? lo : a - 2, f1 = all || a + 3 > hi ? hi : a + 3;
            for (u32 f = f0; f < f1; f += k) {
                u32 to = f1, at = 0, src = 0; /* [f, to) from one: 1 the pool, 2 the ring, 3 the trig start, 0 none */
                if (f < e->res)
                    to = e->res < to ? e->res : to, src = 1, at = f;
                else if (f >= rlo && f < rhi)
                    to = rhi < to ? rhi : to, at = f % ST_RING, src = 2,
                    to = ST_RING - at < to - f ? f + ST_RING - at : to;
                else if (h && f - h0 < ST_HEAD && f < e->full)
                    to = h0 + ST_HEAD < to ? h0 + ST_HEAD : to, to = e->full < to ? e->full : to, src = 3, at = f - h0;
                if (src != 1 && src != 2 && rlo > f && rlo < to) /* (the ring before a trig start or nothing) */
                    to = rlo;
                if (!src && h0 > f && h0 < to)
                    to = h0;
                if (!src && f < e->full)
                    s->miss += (to < e->full ? to : e->full) - f;
                k = to - f;
                for (u32 c = 0; c < e->nch; c++)
                    put(s->win[c] + (f - lo), src == 1 ? (c ? (const s16 *)PTR(rd, RD_DATA + 4) : d0) + at :
                                              src == 2 ? v->d[c] + at : src == 3 ? h->d[c] + at : 0, k);
            }
        }
    }
    void *p0 = PTR(rd, RD_DATA);
    PTR(rd, RD_DATA) = (void *)w[0];
#if ST_MAXCH > 1
    void *p1 = PTR(rd, RD_DATA + 4);       /* (the Play's reader has no second channel there) */
    if (!own || e->nch > 1)
        PTR(rd, RD_DATA + 4) = (void *)w[1];
#endif
    fw_reader_update(rd);
    cfw_ram.st_mute = 0;
    PTR(rd, RD_DATA) = p0;
#if ST_MAXCH > 1
    PTR(rd, RD_DATA + 4) = p1;
#endif
    if (v)
        v->pos = U32(rd, RD_POS), v->rev = (u8)rev;
}

/* ---- the pump: keeps each streaming voice's ring ahead of it, the one that runs dry first (main loop) ------------- */

/* frames [f, f + k) of e from the card into s->rd (s->rdp: the first), run by run; 0 = the card failed */
static int rd_frames(struct st *s, struct st_ent *e, u32 f, u32 k)
{
    u32 bpf = e->nch * 2u, b = e->data_off + f * bpf, sec = b / 512, skip = b % 512;
    u32 nsec = (skip + k * bpf + 511) / 512, got = 0;
    while (got < nsec) {
        u32 r = 0, at = sec + got;
        const struct st_run *run = s->run + e->r0;
        while (r < e->nruns && at >= run[r].n)
            at -= run[r++].n;
        u32 cnt = r < e->nruns ? (run[r].n - at < nsec - got ? run[r].n - at : nsec - got) : 0;
        if (!cnt || fw_disk_read(SD_DRIVE, s->rd + got * 512, run[r].lba + at, cnt))
            return 0;
        got += cnt;
    }
    s->reads++;
    s->rdp = s->rd + skip;
    return 1;
}

/* frames [f, f + k) of e into the ring at their places; 0 = the card failed */
static int fill(struct st *s, struct st_ent *e, struct st_voice *v, u32 f, u32 k)
{
    u32 t = fw_millis;
    if (!rd_frames(s, e, f, k))
        return 0;
    const s16 *x = (const s16 *)s->rdp;
    for (u32 i = 0; i < k; i++)
        for (u32 c = 0; c < e->nch; c++)
            v->d[c][(f + i) % ST_RING] = *x++;
    t = fw_millis - t;
    v->rd_ms = t < 255 ? (u8)t : 255;
    return 1;
}

/* the trig starts of the pattern past their samples' pool start (every 200 ms), and the next one read; 1 = read */
static int heads(struct st *s)
{
    if (fw_millis - s->scan_ms >= 200) {
        s->scan_ms = fw_millis;
        for (u32 i = 0; i < ST_HEADS; i++)
            s->h[i].want = 0;
        for (u32 t = 0; t < MOD_TRACKS; t++) {
            u32 len;
            void *trk = cfw_app_track(fw_app_obj, (int)t, &len);
            for (u32 st = 0; st < len && st < NUM_STEPS; st++) {
                void *o = VFN(trk, TRACK_VT_STEP, void *, int)(trk, (int)st);
                s16 sl = -1, a = 0;
                if (!cfw_step_on(o))
                    continue;
                if (!cfw_param(o, SP_SAMPLE, &sl)) /* (a trig without its own: its track's, as it plays) */
                    cfw_param(trk, SP_SAMPLE, &sl);
                if (sl < 0 || sl >= (s32)ST_SLOTS || !s->e[sl].full || s->e[sl].bound != 1)
                    continue;
                if (!cfw_param(o, SP_START, &a))
                    cfw_param(trk, SP_START, &a);
                struct st_ent *e = &s->e[sl];
                u64 x = (u64)(u16)a * e->full; /* stock's frame: Start x frames / 32767 (x / 32768 started it early, long samples) */
                u32 f = (u32)((x + (x >> 15)) >> 15), f0 = f > e->res + 64 ? f - 64 : e->res;
                if (f < e->res || f >= e->full)
                    continue;
                u32 i, fr = ST_HEADS;
                for (i = 0; i < ST_HEADS; i++) {
                    if (s->h[i].slot == (u32)sl && f - s->h[i].f0 < ST_HEAD / 2)
                        break;
                    if (s->h[i].slot == 0xffff && fr == ST_HEADS)
                        fr = i;
                }
                if (i < ST_HEADS)
                    s->h[i].want = 1;
                else if (fr < ST_HEADS)
                    s->h[fr].slot = (u16)sl, s->h[fr].f0 = f0, s->h[fr].ready = 0, s->h[fr].want = 1;
            }
        }
        for (u32 i = 0; i < ST_HEADS; i++)
            if (!s->h[i].want && s->h[i].slot != 0xffff) {
                s->h[i].ready = 0;
                __asm__ volatile("dmb" ::: "memory");
                s->h[i].slot = 0xffff;
            }
    }
    for (u32 i = 0; i < ST_HEADS; i++) {
        struct st_head *h = &s->h[i];
        struct st_ent *e = h->slot < ST_SLOTS ? &s->e[h->slot] : 0;
        if (!e || h->ready || !e->full || e->bound != 1)
            continue;
        u32 k = e->full - h->f0 < ST_HEAD ? e->full - h->f0 : ST_HEAD;
        if (!rd_frames(s, e, h->f0, k))
            h->slot = 0xffff;
        else {
            const s16 *x = (const s16 *)s->rdp;
            for (u32 j = 0; j < k; j++)
                for (u32 c = 0; c < e->nch; c++)
                    h->d[c][j] = *x++;
            __asm__ volatile("dmb" ::: "memory");
            h->ready = 1;
        }
        return 1;
    }
    return 0;
}

/* the next part of a waveform (no voice needed the card this pass) */
static void peaks(struct st *s)
{
    if ((u16)(fw_millis - s->pk_ms) < 50)
        return;
    for (u32 i = 0; i < ST_SLOTS; i++) {
        struct st_ent *e = &s->e[i];
        if (!e->full || e->bound != 1 || e->pk_done >= e->full)
            continue;
        u32 f = e->pk_done, k = e->full - f < ST_CHUNK ? e->full - f : ST_CHUNK;
        if (!rd_frames(s, e, f, k)) {
            e->pk_done = e->full;          /* (gives up on this one) */
            return;
        }
        const s16 *x = (const s16 *)s->rdp;
        u32 bk = (e->full + ST_PK - 1) / ST_PK;     /* frames a part */
        for (u32 j = 0; j < k; j++) {
            s8 *p = e->pk[(f + j) / bk];
            for (u32 c = 0; c < e->nch; c++) {
                s32 y = *x++ >> 8; /* (-128..127) */
                p[0] = (s8)(y < p[0] ? y : p[0]);
                p[1] = (s8)(y > p[1] ? y : p[1]);
            }
        }
        if ((e->pk_done = f + k) >= e->full)
            s->pk_gen++;
        return;
    }
    s->pk_ms = (u16)fw_millis;
}

static int pump(struct st *s) /* 1: read, for a voice with less than half its ring left */
{
    void **inst = (void **)(fw_app_obj + APP_ENGINE + 4);
    struct st_voice *best = 0;
    struct st_ent *best_e = 0;
    float t_best = 3e38f;
    for (u32 i = 0; i < ST_VOICES; i++) {
        struct st_voice *v = &s->v[i];
        v->rd = inst[i] ? (char *)inst[i] + INST_READER : 0;
        u8 g = v->gen; /* (the generation before the slot: a new sample between the two reads is not marked seen) */
        __asm__ volatile("dmb" ::: "memory");
        u32 sl = v->slot; /* (read once: the audio interrupt may set it to none meanwhile) */
        if (!v->rd || !U8(v->rd, RD_ACTIVE) || sl >= ST_SLOTS)
            continue;
        struct st_ent *e = &s->e[sl];
        if (!e->full || e->bound != 1)
            continue;
        if (g != v->gen_seen) {           /* a new sample: an empty ring */
            ring_at(v, 0);
            __asm__ volatile("dmb" ::: "memory");
            v->gen_seen = g;
        }
        /* a ring started over begins where the voice will be once the chunk is read (as long as the voice's last one
         * took), not where it is: a voice faster than the card then plays the chunks it can, between gaps, rather than
         * passing each one while it is read */
        float sp = AT(v->rd, RD_STEP, float);
        u32 pos = v->pos, lead, ahead = (u32)(sp * v->rd_ms * 44.1f); /* (44.1 frames a ms at step 1) */
        if (!v->rev) {
            u32 at = pos > e->res ? pos : e->res;
            if (at >= e->full)
                continue;
            const struct st_head *h = head_at(s, sl, at);
            if (h && h->f0 + ST_HEAD < e->full)
                at = h->f0 + ST_HEAD;          /* (a ready trig start covers it: the ring goes on after it) */
            if (at + ahead < v->lo || at > v->hi) { /* jumped: start over there */
                u32 to = pos + ahead;
                ring_at(v, to <= at ? at : to < e->full ? to : e->full);
                __asm__ volatile("dmb" ::: "memory");
            }
            lead = v->hi - (pos > e->res ? pos : e->res);
            if (v->hi >= e->full || lead + ST_CHUNK > ST_RING)
                continue;
        } else {
            if (pos < e->res)
                continue;
            if (pos >= v->hi + ahead || pos + 1 < v->lo || v->hi - v->lo == 0) {
                u32 to = pos + 2 > ahead ? pos + 2 - ahead : 0;
                ring_at(v, to < e->full ? to : e->full);
                __asm__ volatile("dmb" ::: "memory");
            }
            lead = pos >= v->lo ? pos - v->lo : 0; /* (just reset above pos: nothing buffered, the most urgent) */
            if (v->lo <= e->res || lead + ST_CHUNK > ST_RING)
                continue;
        }
        float t = (float)lead / (sp > 0.0625f ? sp : 0.0625f); /* (the time it lasts) */
        if (t < t_best)
            t_best = t, best = v, best_e = e;
    }
    if (!best) {
        if (!heads(s))
            peaks(s);
        return 0;
    }
    struct st_voice *v = best;
    struct st_ent *e = best_e;
    if (!v->rev) {
        u32 f = v->hi, k = e->full - f < ST_CHUNK ? e->full - f : ST_CHUNK;
        if (v->hi - v->lo + k > ST_RING) { /* the oldest frames go first */
            v->lo = v->hi + k - ST_RING;
            __asm__ volatile("dmb" ::: "memory");
        }
        if (!fill(s, e, v, f, k))
            return 0; /* (the card failed: not tried twice a pass) */
        __asm__ volatile("dmb" ::: "memory");
        v->hi = f + k;
    } else {
        u32 k = v->lo - e->res < ST_CHUNK ? v->lo - e->res : ST_CHUNK, f = v->lo - k;
        if (v->hi - v->lo + k > ST_RING) {
            v->hi = v->lo + ST_RING - k;
            __asm__ volatile("dmb" ::: "memory");
        }
        if (!fill(s, e, v, f, k))
            return 0; /* (the card failed: not tried twice a pass) */
        __asm__ volatile("dmb" ::: "memory");
        v->lo = f;
    }
    return t_best < ST_RING / 2;
}

/* ---- the screens and stock's audition ---------------------------------------------------------------------------- */

static struct st_ent *of_data(const s16 *x) /* the streamed sample whose channel 1 is x, 0 none */
{
    struct st *s = live();
    if (!s)
        return 0;
    if (s->last_x != x)
        s->last_x = x, s->last_i = slot_of(s, x);
    u32 i = s->last_i;
    return i < ST_SLOTS && s->e[i].full && s->e[i].data0 == x ? &s->e[i] : 0;
}

/* a waveform column of frames [a, b) of the sample whose channel 1 is x: 1 when it is streamed and reaches past the
 * pool's start (o = lowest, highest >> 8), 0 = read the pool */
int cfw_st_minmax(const s16 *x, u32 a, u32 b, s8 *o)
{
    struct st_ent *e = of_data(x);
    if (!e || b <= e->res)
        return 0;
    s32 lo = 0, hi = 0;
    for (u32 i = a; i < e->res; i += 64) {
        s32 y = x[i] >> 8;
        lo = y < lo ? y : lo, hi = y > hi ? y : hi;
    }
    u32 bk = (e->full + ST_PK - 1) / ST_PK, p0 = a / bk, p1 = (b - 1) / bk;
    for (u32 p = p0; p <= p1 && p < ST_PK; p++)
        lo = e->pk[p][0] < lo ? e->pk[p][0] : lo, hi = e->pk[p][1] > hi ? e->pk[p][1] : hi;
    o[0] = (s8)(lo < -127 ? -127 : lo), o[1] = (s8)hi;
    return 1;
}

/* waveform cache key: changes when a streamed sample's waveform is complete */
u32 cfw_st_gen(void)
{
    struct st *s = live();
    return s ? s->pk_gen : 0;
}

/* frames of a sample kept in the pool (memory figures) */
u32 cfw_st_in_ram(const s16 *x, u32 frames)
{
    struct st_ent *e = of_data(x);
    return e ? e->res : frames;
}

/* stock's audition of a pool sample (call site 0x60104be8): a streamed one plays its workspace file (stock's file
 * preview reads it as it goes) */
extern void fw_preview_pool(void *eng, u32 slot);
extern void fw_preview_file(void *eng, const char *path);
void cfw_st_preview(void *eng, u32 slot)
{
    struct st *s = live();
    struct st_ent *e = s && slot < ST_SLOTS && s->e[slot].full ? &s->e[slot] : 0;
    if (e && e->bound == 1)
        fw_preview_file(eng, e->ws);
    else
        fw_preview_pool(eng, slot);
}

