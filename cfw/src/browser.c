/* The file browser's lists, redrawn in the Menu's look (canvas 26 / 39; Load Files / Sample Pack, the folder lists).
 * Stock keeps the browser: its rows, cursor, marks, keys and soft keys; this file only draws what it has (the hooks
 * and the hidden stock widgets: sliceview.c cfw_browser_screen_update). One row per entry, the cursor row in the
 * Menu's blue, folders end in ">", ".." goes up; key tiles AUDITION / OPEN (stock's top key: a file plays from the
 * card, 0x600ecb80) and UP, marked rows (picked for loading) carry a blue tick; the folder's path
 * in the top bar (stock's), a scroll bar when the list is longer than the screen.
 * Browser screen offsets (Play+ 0x6008608c, RT and K66 the same layout, sigmatch): +0x50 mode (2 / 3 = a file list),
 * +0x5c cursor, +0x60 rows, +0x68 char *[rows] (a folder starts with '/', "/.." = up), +0x270 / +0x274 marks
 * (u8 per row, count), +0x294 a sub-list is up (folder picker: stock draws it), +0x295 the title ("SD/Samples"). */
#include "slice.h"
#include "ui.h"

extern char fw_app_obj[]; /* the app object (symbols.ld) */

#define X0 (UI_LKEY_W + 6) /* right of the key tiles */
#define X1 306

/* Load Wav's "Select Sample Folder" (the sub-list +0x294 up, title +0x295; the mode stays 2; hardware 2026-11-23: stock drew it over our file rows):
 * the pool's folders, then <Add New Folder>; cursor +0x54 */
static int picker(const char *scr)
{
    const char *t = scr + BR_TITLE;
    return U8(scr, BR_FOLDERS) && t[0] == 'S' && t[1] == 'e' && t[2] == 'l';
}

/* ---- favourites (user, 2026-11-24): Shift + top key marks the row (a folder or a sample) with a star; whenever a folder
 * is listed its favourites move up, right after "..", in their own order. Kept in /FreePlay/favorites (one full path a
 * line). Stock acts on its row array (+0x68) by index (FUN_601037b4) and builds it anew for every folder, so moving
 * the pointers is all it takes; the cursor stays on its row. */
#define FAV_MAX 40
#define FAV_LEN 72
#define FAV_MAGIC 0x46415631u
struct fav {
    u32 magic, hash; /* hash: the row array as last reordered (a new list differs) */
    u32 n;
    void *scr;           /* the browser these flags belong to */
    u8 frow, open, cur;  /* the top folder: the cursor on our Favourites row; its list open, its cursor (0 = "..") */
    u8 bad;              /* the file's last read failed (fav_read): no save until a read succeeds */
    u8 back, mode;       /* reopen in last[] (user, 2026-12-02: Back walks up on the way out, stock kept the folder); the
                          * browser's mode (Load Files / a pack) it was kept in */
    char last[FAV_LEN];  /* the folder and file of the last Load Wav ("Samples/Drums/kick.wav") */
    u32 pk;              /* Load Sample Pack: the pack scanned (its row's name hashed, 0 none), its folders, .wav files and KB */
    u16 pk_dirs, pk_wavs;
    u32 pk_kb;
    char p[FAV_MAX][FAV_LEN];
};

/* the list from /FreePlay/favorites (one path a line); a read error marks it unread (bad), so no save writes a partial
 * list over the file (the user's card can fail a read) */
static void fav_read(struct fav *f)
{
    u8 fo[FILE_OBJ_SIZE] __attribute__((aligned(4)));
    char buf[512];
    int r = 0;
    f->n = 0;
    if (cfw_fopen(fo, "/FreePlay/favorites", FA_READ)) {
        u32 k = 0;
        while ((r = fw_file_read(fo, buf, sizeof buf)) > 0)
            for (int i = 0; i < r && f->n < FAV_MAX; i++)
                if (buf[i] == '\n') {
                    f->p[f->n][k] = 0;
                    f->n += k > 0;
                    k = 0;
                } else if (k + 1 < FAV_LEN) {
                    f->p[f->n][k++] = buf[i];
                }
        fw_file_close(fo);
    }
    f->bad = r < 0;
}

static struct fav *fav(void)
{
    void **slot = cfw_pages_fav(1);
    struct fav *f = slot ? *slot : 0;
    if (f && f->magic == FAV_MAGIC)
        return f;
    if (!slot || !(f = cfw_state_make(slot, sizeof *f, FAV_MAGIC)))
        return 0;
    fav_read(f);
    return f;
}

/* a row's full path: the folder (+0x6c) and the row ("/name" for a folder) */
static int full(char *b, const char *scr, const char *nm) /* 0: too long (cut, it could match another path) */
{
    const char *d = PTR(scr, BR_PATH);
    char *q = b, *e = b + FAV_LEN - 1;
    for (; cfw_ptr_ok((void *)d) && *d && q < e; d++)
        *q++ = *d;
    if (nm[0] != '/' && q < e)
        *q++ = '/';
    for (; *nm && q < e; nm++)
        *q++ = *nm;
    *q = 0;
    return !*nm;
}

static int fav_at(const struct fav *f, const char *path) /* its index + 1, 0 = not a favourite */
{
    for (u32 i = 0; f && i < f->n; i++)
        if (cfw_str_eq(f->p[i], path))
            return (int)i + 1;
    return 0;
}

/* the ".." row (a hidden folder, "/.Trashes", is a folder like any other) */
static int is_up(const char *s) { return cfw_ptr_ok((void *)s) && cfw_str_eq(s, "/.."); }

static int is_fav(const char *scr, const char *nm)
{
    char b[FAV_LEN];
    struct fav *f = fav();
    if (!f || !f->n || !cfw_ptr_ok((void *)nm) || is_up(nm))
        return 0;
    return full(b, scr, nm) ? fav_at(f, b) : 0;
}

/* a list's identity: its length and first rows (a new list, or stock's order again, changes them; the whole list
 * hashed on every pass cost ~50 us at 4000 rows) */
static u32 list_hash(const char **nm, u32 n) { return ui_fnv(FNV_BASIS ^ n, nm, (n < FAV_MAX + 2 ? n : FAV_MAX + 2) * 4); }

/* a list stock has just built: its favourites up (stable), the cursor kept on its row */
static void fav_sort(char *scr)
{
    struct fav *f = fav();
    const char **nm = PTR(scr, BR_NAMES);
    u32 n = U32(scr, BR_ROWS), h = list_hash(nm, n);
    if (!f || h == f->hash)
        return;
    u32 cur = U32(scr, BR_CURSOR), k = n && is_up(nm[0]), moved = 0;
    const char *at = cur < n ? nm[cur] : 0;
    for (u32 i = k; f->n && i < n; i++)
        if (is_fav(scr, nm[i])) {
            const char *t = nm[i];
            moved |= i != k;
            for (u32 j = i; j > k; j--)
                nm[j] = nm[j - 1];
            nm[k++] = t;
        }
    for (u32 i = 0; moved && at && i < n; i++) /* the cursor (only: +0x2f4 is the list widget's own, not a copy) */
        if (nm[i] == at)
            U32(scr, BR_CURSOR) = i;
    f->hash = list_hash(nm, n);
}

static void star(int y, int on)
{
    const int cx = X0 + 9, cy = y + UI_ROW_H / 2 - 1;
    static const s8 st[10] = {0, -5, 4, 4, -5, -2, 5, -2, -4, 4};
    for (u32 j = 0; j < 5; j++)
        ui_line(on ? 0xffffff : UI_AMBER, cx + st[2 * j], cy + st[2 * j + 1], cx + st[(2 * j + 2) % 10],
                cy + st[(2 * j + 3) % 10], 20);
}

/* the browser's first list (no ".." row, no sub-list): where our Favourites row is */
static int top_list(const char *scr)
{
    const char *const *nm = PTR(scr, BR_NAMES);
    u32 n = U32(scr, BR_ROWS);
    return !U8(scr, BR_FOLDERS) && cfw_ptr_ok((void *)nm) && !(n && is_up(nm[0]));
}

/* the favourites under this folder (+0x6c): their indices into f->p */
static u32 favs(const char *scr, const struct fav *f, u8 *ix)
{
    const char *d = PTR(scr, BR_PATH);
    u32 dl = cfw_ptr_ok((void *)d) ? slen(d) : 0, k = 0;
    for (u32 i = 0; i < f->n; i++)
        if (!dl || (cfw_str_is(f->p[i], d) && f->p[i][dl] == '/')) /* (paths are relative: the top is "") */
            ix[k++] = (u8)i;
    return k;
}

extern void fw_in_button(void *l, u32 a, u32 b, u32 c);
extern void fw_in_encoder(void *l, u32 a, u32 b, u32 c);
/* to a favourite: from this folder down, a folder at a time (stock's own moves: the cursor, the top key = open), the
 * cursor on the last row (a folder: opened) */
static void jump(void *l, char *scr, const char *path)
{
    const char *d = PTR(scr, BR_PATH);
    u32 dl = cfw_ptr_ok((void *)d) ? slen(d) : 0;
    const char *p = path + dl + (dl != 0); /* past "<this folder>/" ("Samples/Drums/kick.wav"; the top is "") */
    p += *p == '/'; /* a row of the top folder: "/kick.wav" */
    while (*p) {
        const char *c = p, *const *nm = PTR(scr, BR_NAMES);
        u32 cl = 0, n = U32(scr, BR_ROWS), i = 0;
        while (c[cl] && c[cl] != '/')
            cl++;
        for (; cfw_ptr_ok((void *)nm) && i < n && i < 4096; i++) {
            const char *r = nm[i];
            if (!cfw_ptr_ok((void *)r))
                continue;
            r += r[0] == '/';
            u32 j = 0;
            while (j < cl && r[j] == c[j])
                j++;
            if (j == cl && !r[cl])
                break;
        }
        if (i >= n)
            return; /* gone from the card: the cursor stays */
        fw_in_encoder(l, 0, i - U32(scr, BR_CURSOR), 0);
        if (nm[i][0] == '/') { /* a folder: in */
            fw_in_button(l, BTN_TOP, IN_PRESS, 0);
            fw_in_button(l, BTN_TOP, IN_RELEASE, 0);
        }
        p = c + cl + (c[cl] == '/');
    }
}

/* the browser's keys and encoder (sliceview.c): IN_KEY a key, IN_ENC the encoder (val = the turn), FAV_CLOSE the
 * browser goes (our row and list close), FAV_STAR Shift + top key (the cursor row in / out of the favourites, saved at once).
 * The top folder: turning up past the first row reaches our Favourites row; a click or the top key opens its list;
 * there the encoder moves, a click / top key on a row goes to it (on ".." or Back / bottom key: closed). */
int cfw_browser_fav(void *l, void *scr_, u32 kind, u32 id, u32 val)
{
    char *scr = scr_;
    struct fav *f = fav();
    if (!f)
        return 0;
    if (kind == FAV_CLOSE) {
        f->frow = f->open = 0;
        ui_state()->favs = 0;
        f->back = f->last[0] != 0;
        return 0;
    }
    if (kind == FAV_LOADED) { /* Load Wav on a file: where it is, to open there next time */
        const char *const *nm = PTR(scr, BR_NAMES);
        u32 c = U32(scr, BR_CURSOR);
        const char *r = cfw_ptr_ok((void *)nm) && c < U32(scr, BR_ROWS) && cfw_ptr_ok((void *)nm[c]) ? nm[c] : 0;
        f->last[0] = 0;
        if (!r || r[0] == '/' || !cfw_ptr_ok(PTR(scr, BR_PATH)))
            return 0;
        if (!full(f->last, scr, r)) /* too long to keep whole: none */
            f->last[0] = 0;
        f->mode = U8(scr, BR_MODE);
        return 0;
    }
    if (kind == FAV_TICK) { /* the first listing after it opened: at the top folder, back to the last Load Wav's file */
        if (!f->back || !U32(scr, BR_ROWS))
            return 0;
        if (U8(scr, BR_MODE) == f->mode && top_list(scr) && !f->frow && !f->open)
            jump(l, scr, f->last);
        f->back = 0;
        return 0;
    }
    if (kind != FAV_STAR) {
        struct cfw_view *v = &cfw_ram.view;
        s32 dv = (s32)val;
        int key = kind == IN_KEY && (id == BTN_TOP || id == BTN_CLICK), back = kind == IN_KEY && (id == BTN_BOT || id == BTN_BACK);
        if (!top_list(scr))
            return 0;
        if (f->open) {
            u8 ix[FAV_MAX];
            u32 k = favs(scr, f, ix);
            if (kind == IN_ENC) {
                s32 c = (s32)f->cur + dv;
                f->cur = (u8)(c < 0 ? 0 : c > (s32)k ? k : (u32)c);
            } else if (!key && !back) {
                return 0;
            } else if (val == IN_PRESS) {
                f->open = 0;
                if (key && f->cur && f->cur <= k) {
                    f->frow = 0;
                    jump(l, scr, f->p[ix[f->cur - 1]]);
                }
            }
        } else if (f->frow) {
            if (kind == IN_ENC && dv > 0)
                f->frow = 0;
            else if (key && val == IN_PRESS)
                f->open = 1, f->cur = 0;
            else if (kind != IN_ENC && !key)
                return 0; /* Back: stock's (leaves) */
        } else if (kind == IN_ENC && dv < 0 && (s32)U32(scr, BR_CURSOR) + dv < 0) { /* past the first row (a fast turn too) */
            if (U32(scr, BR_CURSOR))
                fw_in_encoder(l, 0, (u32)-(s32)U32(scr, BR_CURSOR), 0);
            f->frow = 1;
        } else {
            return 0;
        }
        VFN(v->disp, DISP_REFRESH, void, u32)(v->disp, (u32)v->slot);
        return 1;
    }
    if (f->frow || f->open) /* our row / list: nothing to star */
        return 1;
    const char *const *nm = PTR(scr, BR_NAMES);
    u32 cur = U32(scr, BR_CURSOR);
    char b[FAV_LEN];
    if (!cfw_ptr_ok((void *)nm) || cur >= U32(scr, BR_ROWS) || !cfw_ptr_ok((void *)nm[cur]) || is_up(nm[cur]))
        return 0;
    if (f->bad) /* the last read failed: read again before changing the file */
        fav_read(f);
    if (f->bad)
        return 1;
    if (!full(b, scr, nm[cur])) /* (a path past 71 characters can't be starred: cut, two would be one) */
        return 1;
    int i = fav_at(f, b);
    if (i) { /* out: the rest close up (cfw_copy goes forward) */
        cfw_copy(f->p[i - 1], f->p[i], (f->n - (u32)i) * FAV_LEN);
        f->n--;
    } else if (f->n < FAV_MAX) {
        cfw_copy(f->p[f->n], b, FAV_LEN);
        f->n++;
    }
    u8 fo[FILE_OBJ_SIZE] __attribute__((aligned(4)));
    int ok = cfw_fopen(fo, "/FreePlay/favorites", FA_WRITE_NEW);
    if (ok) {
        for (u32 j = 0; j < f->n && ok; j++) {
            u32 l = slen(f->p[j]);
            ok = fw_file_write(fo, f->p[j], l) == (int)l && fw_file_write(fo, "\n", 1) == 1;
        }
        ok = fw_file_close(fo) && ok;
    }
    if (!ok)
        cfw_menu_toast(fw_app_obj + APP_MENU_CTX, "Card error: not saved");
    return 1;
}

/* ---- Load Sample Pack (canvas 38): under the packs, what the highlighted one holds and adds to the memory ---- */
extern int fw_f_opendir(void *dir, const char *path);
extern int fw_f_readdir(void *dir, void *fno);
extern int fw_f_closedir(void *dir);
static int is_wav(const char *n)
{
    u32 l = slen(n);
    return l > 4 && n[l - 4] == '.' && (n[l - 3] | 32) == 'w' && (n[l - 2] | 32) == 'a' && (n[l - 1] | 32) == 'v';
}
/* the pack's folders, the .wav files in them (stock loads only pack/folder/x.wav, none loose in the pack) and their KB */
/* a pack's entry no one loads: hidden, "._x.wav" (a Mac's resource files) or a Mac zip's "__MACOSX" folder */
static int pk_skip(const u8 *fno)
{
    const char *nm = (const char *)fno + FNO_NAME;
    return nm[0] == '.' || (fno[FNO_ATTR] & AM_HID) || cfw_str_eq(nm, "__MACOSX");
}

static void pk_scan(struct fav *f, const char *row)
{
    char p[2][96];
    u8 d[2][DIR_SIZE] __attribute__((aligned(4))), fno[FNO_SIZE] __attribute__((aligned(4))); /* (fno: both levels') */
    f->pk_dirs = f->pk_wavs = 0, f->pk_kb = 0;
    char *q = cfw_put_str(p[0], "Sample Packs/");
    for (u32 i = 1; row[i] && q < p[0] + 90; i++)
        *q++ = row[i]; /* the row is "/<pack>" */
    *q = 0;
    cfw_zero(d, sizeof d);
    if (fw_f_opendir(d[0], p[0]))
        return;
    while (!fw_f_readdir(d[0], fno) && fno[FNO_NAME]) {
        const char *nm = (const char *)fno + FNO_NAME;
        if (pk_skip(fno) || !(fno[FNO_ATTR] & AM_DIR))
            continue;
        f->pk_dirs++;
        char *r = cfw_put_str(cfw_put_str(p[1], p[0]), "/");
        for (u32 i = 0; nm[i] && r < p[1] + 94; i++)
            *r++ = nm[i];
        *r = 0;
        cfw_zero(d[1], DIR_SIZE);
        if (fw_f_opendir(d[1], p[1]))
            continue;
        while (!fw_f_readdir(d[1], fno) && fno[FNO_NAME])
            if (!(fno[FNO_ATTR] & AM_DIR) && !pk_skip(fno) && is_wav(nm))
                f->pk_wavs++, f->pk_kb += U32(fno, 0) >> 10;
        fw_f_closedir(d[1]);
    }
    fw_f_closedir(d[0]);
}
static void pack_info(struct fav *f, const char *row)
{
    if (row[0] != '/') { /* a file, not a pack: no pack figures (the last pack's stayed) */
        f->pk = 0;
        return;
    }
    u32 h = ui_fnv(FNV_BASIS, row, slen(row)) | 1; /* (by name: a rebuilt list can put another pack at the same address) */
    if (f->pk != h) /* (scanned once per highlighted pack) */
        pk_scan(f, row), f->pk = h;
    void *pool = cfw_app_pool(fw_app_obj);
    u32 cap = pool ? U32(pool, POOL_CAP) >> 9 : 0, used = pool ? (U32(pool, POOL_USED) - U32(pool, POOL_DATA)) >> 10 : 0; /* KB */
    const int y = UI_LIST_Y + 5 * UI_ROW_H + 6, bw = X1 - X0;
    char b[64], *p = cfw_put_uint(b, f->pk_dirs);
    p = cfw_put_uint(cfw_put_str(p, f->pk_dirs == 1 ? " folder, " : " folders, "), f->pk_wavs);
    *cfw_put_str(cfw_put_mb(cfw_put_str(p, f->pk_wavs == 1 ? " sample, " : " samples, "), f->pk_kb), " MB") = 0;
    ui_text(X0 + 4, y, ui_text_w(UI_M, b) > bw - 4 ? UI_S : UI_M, UI_TEXT, 0, b); /* (a big pack's figures: smaller) */
    if (!cap)
        return;
    u32 over = used + f->pk_kb > cap, ux = used * (u32)bw / cap, ax = (used + f->pk_kb) * (u32)bw / cap;
    ax = ax > (u32)bw ? (u32)bw : ax;
    ui_rect(UI_CELL, X0, y + 26, X1, y + 34, 2);
    ui_rect(UI_BLUE, X0, y + 26, X0 + (int)ux, y + 34, 2);
    for (u32 x = ux; x + 2 < ax; x += 6) /* what the pack would add: dashed (red when it doesn't fit) */
        ui_rect(over ? 0xff4040 : 0x9fc4ff, X0 + (int)x + 1, y + 27, X0 + (int)(x + 4 < ax ? x + 4 : ax), y + 33, 0);
    p = cfw_put_mb(cfw_put_str(b, "MEMORY "), used);
    p = cfw_put_mb(cfw_put_str(cfw_put_mb(cfw_put_str(p, " + "), f->pk_kb), " of "), cap);
    *cfw_put_str(p, over ? " MB: too much" : " MB") = 0;
    ui_text(X0 + 4, y + 40, UI_S, over ? 0xff4040 : UI_SUB, 0, b);
}

int cfw_browser_ours(void *scr)
{
    u32 m = U8(scr, BR_MODE);
    int list = (m == 2 || m == 3) && !U8(scr, BR_FOLDERS) && cfw_ptr_ok(PTR(scr, BR_NAMES)) && U32(scr, BR_ROWS) < 4096;
    if (list)
        fav_sort(scr);
    return picker(scr) || list;
}

/* a list's first row shown so the highlighted one is visible, scrolling a row at a time (browser.c, menu.c, pool.c);
 * cur >= n: no row highlighted, the list from its top */
u32 cfw_first_row(u32 n, u32 cur, u32 rows)
{
    return n <= rows || cur < rows / 2 || cur >= n ? 0 : cur + (rows + 1) / 2 >= n ? n - rows : cur - rows / 2 + 1;
}
/* the rows of a file list (the browser's, File > Open Project's): the cursor row in the Menu's blue, folders in grey
 * with ">", ".." up, marked rows (picked for loading) with a tick, a scroll bar past 8 rows; returns the first row shown */
static u32 list_rows(const char *scr, const char *const *names, u32 n, u32 cur, const u8 *marks, u32 nm, int top, u32 rows)
{
    char b[40];
    u32 first = cfw_first_row(n, cur, rows);
    if (!n)
        ui_text(160, top + 2 * UI_ROW_H, UI_M, UI_DIM, OPT_CENTERX, "Empty folder");
    for (u32 i = first; i < n && i < first + rows; i++) {
        const char *s = names[i];
        if (!cfw_ptr_ok((void *)s))
            continue;
        int y = top + (int)(i - first) * UI_ROW_H, on = i == cur, dir = s[0] == '/', up = is_up(s);
        int mk = !dir && cfw_ptr_ok((void *)marks) && i < nm && marks[i]; /* (a file: stock marks the cursor's
                                                                                   * folder too) */
        u32 fg = on ? 0xffffff : UI_TEXT;
        if (on)
            ui_rect(UI_BLUE, X0, y, X1 - (n > rows ? 6 : 0), y + UI_ROW_H - 2, 3);
        if (mk) /* picked for loading: a tick in the row's lead */
            ui_rect(on ? 0xffffff : UI_BLUE, X0 + 6, y + 8, X0 + 12, y + UI_ROW_H - 10, 1);
        if (scr && is_fav(scr, s)) /* a favourite: a small star in the row's lead */
            star(y, on);
        ui_fit(b, sizeof b, up ? ".." : s + dir, UI_M, X1 - X0 - 48);
        ui_text(X0 + 18, y + 2, UI_M, dir && !on ? UI_SUB : fg, 0, b);
        if (dir && !up)
            ui_text(X1 - (n > rows ? 14 : 8), y + 2, UI_M, on ? 0xffffff : UI_DIM, OPT_RIGHTX, ">");
    }
    if (n > rows) { /* the scroll bar */
        int h = (int)rows * UI_ROW_H - 2, th = h * (int)rows / (int)n, ty = top + (h - th) * (int)first / (int)(n - rows);
        ui_rect(UI_CELL, X1 - 3, top, X1, top + h, 1);
        ui_rect(UI_SUB, X1 - 3, ty, X1, ty + (th < 8 ? 8 : th), 1);
    }
    return first;
}

int cfw_browser_render(void *w)
{
    void *scr = cfw_ram.view.ctx;
    (void)w;
    ui_state()->favs = 0;
    ui_begin(UI_PANEL | UI_BG);
    if (cfw_ram.view.wmode == WMODE_DIALOG) { /* stock's question screen as a file list (File > Open Project; menu.c) */
        if (cfw_ptr_ok(scr) && cfw_ptr_ok(PTR(scr, QS_LNAMES)))
            list_rows(0, PTR(scr, QS_LNAMES), U32(scr, QS_LCOUNT), U32(scr, QS_LCUR), 0, 0, UI_LIST_Y, UI_ROWS);
        ui_end();
        return 0;
    }
    if (!scr || !cfw_browser_ours(scr)) {
        ui_end();
        return 0;
    }
    char b[40]; /* (the path: the top bar shows it) */
    if (picker(scr)) { /* the pool's folders, each with its colour chip, then <Add New Folder> (Enter picks, Back cancels) */
        void *pool = cfw_app_pool(fw_app_obj);
        const char *meta = pool ? PTR(pool, POOL_META) : 0;
        u32 nf = cfw_ptr_ok((void *)meta) ? U32(meta, POOL_FOLDERS) : 0, sel = U32(scr, BR_LIST_CUR), rows = (nf > POOL_FOLDER_MAX ? POOL_FOLDER_MAX : nf) + 1;
        u32 first = cfw_first_row(rows, sel, UI_ROWS);
        for (u32 i = first; i < rows && i < first + UI_ROWS; i++) {
            int y = UI_LIST_Y + (int)(i - first) * UI_ROW_H, on = i == sel, add = i + 1 == rows;
            const char *nm = add ? "+ New Folder" : meta + POOL_NAMES + i * POOL_NAME_LEN;
            if (on)
                ui_rect(UI_BLUE, X0, y, X1, y + UI_ROW_H - 2, 3);
            if (!add)
                ui_rect(cfw_colors_folder_rgb(nm), X0 + 6, y + 5, X0 + 12, y + UI_ROW_H - 7, 1);
            ui_fit(b, sizeof b, nm, UI_M, X1 - X0 - 30);
            ui_text(X0 + 18, y + 2, UI_M, on ? 0xffffff : add ? UI_SUB : UI_TEXT, 0, b);
        }
        ui_end();
        return 0;
    }
    u32 n = U32(scr, BR_ROWS), cur = U32(scr, BR_CURSOR);
    const char *const *names = PTR(scr, BR_NAMES);
    struct fav *f = fav();
    if (f && f->scr != scr) /* another browser: our row and list start closed */
        f->scr = scr, f->frow = f->open = 0;
    if (f && !top_list(scr))
        f->frow = f->open = 0;
    ui_state()->favs = f && f->open;
    if (f && f->open) { /* the Favourites list: "..", then each starred row under this folder (where it lives, right) */
        u8 ix[FAV_MAX];
        const char *rn[FAV_MAX + 1];
        u32 k = favs(scr, f, ix), fi = cfw_first_row(k + 1, f->cur, UI_ROWS);
        rn[0] = "/..";
        for (u32 i = 0; i < k; i++) { /* a folder (no '.' in its name) as "/name": grey with ">" */
            const char *p = f->p[ix[i]], *lf = p;
            for (const char *q = p; *q; q++)
                if (*q == '/' && q[1])
                    lf = q;
            u32 dot = 0;
            for (const char *q = lf; *q; q++)
                dot |= *q == '.';
            rn[i + 1] = *lf != '/' ? lf : dot ? lf + 1 : lf; /* (no '/': a row of the top folder) */
        }
        list_rows(0, rn, k + 1, f->cur, 0, 0, UI_LIST_Y, UI_ROWS);
        for (u32 i = fi ? fi : 1; i <= k && i < fi + UI_ROWS; i++) /* (row 0: "..") */
            star(UI_LIST_Y + (int)(i - fi) * UI_ROW_H, i == f->cur);
        if (!k)
            ui_text(160, UI_LIST_Y + 2 * UI_ROW_H, UI_M, UI_DIM, OPT_CENTERX, "Shift + top key stars a row");
        ui_leftkeys(f->cur ? "OPEN" : "BACK", "BACK", 2, UI_BLUE);
        ui_end();
        return 0;
    }
    if (f && U8(scr, BR_MODE) == 3 && !U8(scr, BR_FOLDERS) && cfw_str_eq(PTR(scr, BR_PATH), "Sample Packs") &&
        n && cur < n) { /* the packs: what the highlighted one adds (canvas 38) */
        list_rows(scr, names, n, cur, 0, 0, UI_LIST_Y, 5);
        pack_info(f, names[cur]);
        ui_leftkeys(0, 0, 2, UI_BLUE);
        ui_end();
        return 0;
    }
    if (f && top_list(scr)) { /* the top folder: our Favourites row first */
        u8 ix[FAV_MAX];
        if (f->frow)
            ui_rect(UI_BLUE, X0, UI_LIST_Y, X1, UI_LIST_Y + UI_ROW_H - 2, 3);
        star(UI_LIST_Y, f->frow);
        ui_text(X0 + 18, UI_LIST_Y + 2, UI_M, f->frow ? 0xffffff : UI_TEXT, 0, "Favourites");
        char c[12];
        *cfw_put_uint(c, favs(scr, f, ix)) = 0;
        ui_text(X1 - 8, UI_LIST_Y + 2, UI_M, f->frow ? 0xffffff : UI_DIM, OPT_RIGHTX, c);
        list_rows(scr, names, n, f->frow ? n : cur, PTR(scr, BR_MARKS), U32(scr, BR_NMARKS), UI_LIST_Y + UI_ROW_H, UI_ROWS - 1);
    } else {
        list_rows(scr, names, n, cur, PTR(scr, BR_MARKS), U32(scr, BR_NMARKS), UI_LIST_Y, UI_ROWS);
    }
    /* top: stock's (a file: audition, a folder: open); bottom: up a folder (sliceview.c cfw_browser_input) */
    ui_leftkeys(cfw_ram.view.shift & 1 ? (cur < n && is_fav(scr, names[cur]) ? "UNFAVE" : "FAVOURITE")
                : cur < n && cfw_ptr_ok((void *)names[cur]) && names[cur][0] == '/' ? "OPEN" : "AUDITION",
                n && is_up(names[0]) ? "UP" : 0, 2, UI_BLUE);
    ui_end();
    return 0;
}

/* ---- the name keyboard (canvas 26, user 2026-11-23: keep stock's keys, function and pad colours, new look): the name
 * big on top with its cursor, under it the 52 keys in the pads' grid (5 rows of 12: two-pad Backspace and Caps,
 * a six-pad Space); the key under the cursor in the pads' orange, Backspace / Caps in their green. Stock does the rest.
 * Keyboard screen offsets (Play+ 0x6007baac; RT / K66 the same layout): +0x50 the name, +0x58 its room, +0x6c the
 * text cursor, +0x60 the key under the cursor, +0x64 Caps Lock, +0x4a the next letter is a capital. */
static const char kb_chars[54] = "1234567890\0qwertyuiop-+asdfghjkl@\1zxcvbnm-;()_., '^=$";
static const u8 kb_pads[60] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 10,              /* the pad grid (stock's table) */
                               11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22,
                               23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 33,
                               34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45,
                               46, 47, 48, 48, 48, 48, 48, 48, 49, 50, 51, 52};

int cfw_kb_render(void *w)
{
    char *kb = cfw_ram.view.ctx;
    (void)w;
    ui_begin(UI_PANEL | UI_BG);
    const char *name = kb ? PTR(kb, KB_NAME) : 0;
    if (!cfw_ptr_ok((void *)name)) {
        ui_end();
        return 0;
    }
    /* the keys in the pads' grid, column for column as stock draws them (a tester, 2026-12-17: the grid is what the
     * hands learn; rows staggered like a computer keyboard broke that), 12 x 5 cells of 24 px under the name, as wide
     * as it; f / j carry the home-row marks */
    const int x0 = UI_LKEY_W + 5, cw = 24, x1 = x0 + 12 * cw - 2;
    char b[40];
    u32 tc = U32(kb, KB_TCUR), key = U32(kb, KB_KEY), caps = U8(kb, KB_CAPS) || U8(kb, KB_NEXTCAP);
    ui_rect(UI_CARD, x0, 28, x1, 56, 5); /* the name */
    ui_fit(b, sizeof b, name, UI_M, x1 - x0 - 16);
    ui_text(x0 + 8, 34, UI_M, UI_TEXT, 0, b);
    if (tc <= 40) { /* its text cursor */
        b[tc < sizeof b ? tc : sizeof b - 1] = 0;
        int cx = x0 + 9 + ui_text_w(UI_M, b);
        ui_rect(UI_AMBER, cx, 32, cx + 2, 52, 0);
    }
    for (u32 r = 0; r < 5; r++)
        for (u32 c = 0; c < 12;) {
            u32 k = kb_pads[r * 12 + c], span = 1;
            while (c + span < 12 && kb_pads[r * 12 + c + span] == k)
                span++;
            int bx = x0 + (int)c * cw, by = 62 + (int)r * 30, bw = (int)span * cw - 2, on = k == key,
                spec = k == 10 || k == 33 || k == 48;
            ui_rect(on ? 0xff641e : spec ? 0x2e4a2e : UI_CELL, bx, by, bx + bw, by + 26, 3);
            if (k == 26 || k == 29) /* f, j */
                ui_rect(on ? 0 : UI_SUB, bx + bw / 2 - 3, by + 24, bx + bw / 2 + 3, by + 25, 0); /* (below j's tail) */
            char ch = kb_chars[k], lab[2] = {ch >= 'a' && ch <= 'z' && caps ? (char)(ch - 32) : ch, 0};
            ui_text(bx + bw / 2, spec ? by + 7 : by + 4, spec ? UI_S : UI_M, on ? 0 : spec ? 0x9fe09f : UI_TEXT, OPT_CENTERX,
                    k == 10 ? "DEL" : k == 33 ? (U8(kb, KB_CAPS) ? "CAPS" : "caps") : k == 48 ? "space" : lab);
            c += span;
        }
    ui_leftkeys("CONFIRM", "CAPS", U8(kb, KB_CAPS) ? 1 : 2, 0xff641e); /* stock's keys: confirm, Caps Lock */
    ui_end();
    return 0;
}
