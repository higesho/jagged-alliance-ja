/* 日本語の字形をゲームのフォント（STI の VObject）の後ろに足す。
   GetIndex を横取りして、日本語の字には 256 + 字の番号を返す。描画・幅の計算・折り返しの長さはゲームのまま動く。 */
#include "ja2jp.h"
#include <string.h>
#include <stdlib.h>

#define JP_BASE 256

typedef void *(__cdecl *malloc_t)(size_t);
typedef void (__cdecl *free_t)(void *);
static const malloc_t g_malloc = (malloc_t)0x5e57f5;   /* exe の CRT（VObject の削除で free される） */
static const free_t g_free = (free_t)0x5e5620;

uint16_t *g_glyph_slot;            /* [65536] → 1 始まりの字の番号 */
static int16_t *g_orig_index;      /* [65536] → 元の訳し表の番号（-1 = なし） */
static uint32_t g_nglyph;
static const uint16_t *g_codes;

typedef struct { int id, w, h, bpr; const uint8_t *bits; } GSet;
static GSet g_sets[8]; static int g_nsets;
static uint8_t *g_has_narrow;      /* [nglyph] 細い字（k8x12）があるか */
#define NARROW_BASE 0xE000         /* 細い字の仮の符号（私用領域） */

int is_jp(uint16_t c) { return g_glyph_slot && g_glyph_slot[c]; }

static void build_orig_index(void)
{
    uint8_t *mgr = *(uint8_t **)0x917e20;
    uint8_t *tt; uint16_t n, *arr; int i;
    if (!mgr) return;
    tt = *(uint8_t **)(mgr + 4);
    n = *(uint16_t *)tt; arr = *(uint16_t **)(tt + 4);
    g_orig_index = malloc(65536 * sizeof(int16_t));
    for (i = 0; i < 65536; i++) g_orig_index[i] = -1;
    for (i = n - 1; i >= 0; i--) g_orig_index[arr[i]] = (int16_t)i;   /* 先に出る方を残す */
}

static int16_t __cdecl h_GetIndex(uint32_t ch)
{
    uint16_t c = (uint16_t)ch;
    if (!g_orig_index) build_orig_index();
    if (g_orig_index && g_orig_index[c] >= 0) return g_orig_index[c];
    if (c >= NARROW_BASE && c < NARROW_BASE + g_nglyph) return (int16_t)(JP_BASE + g_nglyph + (c - NARROW_BASE));
    if (g_glyph_slot[c]) return (int16_t)(JP_BASE + g_glyph_slot[c] - 1);
    return 0;
}

/* ---- 字形を ETRLE に組む ---- */
typedef struct { uint8_t *p; int n, cap; } Buf;
static void put(Buf *b, uint8_t v)
{
    if (b->n == b->cap) { b->cap = b->cap ? b->cap * 2 : 65536; b->p = realloc(b->p, b->cap); }
    b->p[b->n++] = v;
}
static void enc_row(Buf *b, const uint8_t *px, int w)
{
    int x = 0;
    while (x < w) {
        int s = x;
        if (!px[x]) {
            while (x < w && !px[x] && x - s < 127) x++;
            put(b, (uint8_t)(0x80 | (x - s)));   /* 行末の透明も書く（1 行はちょうど幅のぶん） */
        } else {
            while (x < w && px[x] && x - s < 127) x++;
            put(b, (uint8_t)(x - s));
            for (; s < x; s++) put(b, px[s]);
        }
    }
    put(b, 0);
}

typedef struct { const char *name; int set; int oy; } FontRule;
/* 元の字の高さ 9 以下は美咲 8、16 ドットの大きな字は東雲 14、ほかは東雲 12 */
static const FontRule k_rules[] = {
    { "FONTS\\SMALLCOMPFONT.STI", 8, 0 }, { "FONTS\\TINYFONT1.STI", 8, 1 }, { "FONTS\\SMALLFONT1.STI", 8, 1 },
    { "FONTS\\FONT10ARIAL.STI", 8, 0 }, { "FONTS\\FONT10ARIALBOLD.STI", 8, 0 }, { "FONTS\\FONT10ROMAN.STI", 8, 0 },
    { "FONTS\\FONT12ROMAN.STI", 8, 0 }, { "FONTS\\BLOCKFONT.STI", 8, 0 }, { "FONTS\\BLOCKFONT2.STI", 8, 0 },
    { "FONTS\\BLOCKFONTNARROW.STI", 8, 0 }, { "FONTS\\COMPFONT.STI", 8, 0 },
    { 0, 12, 0 }
};

static void extend_font(int idx, const char *name)
{
    uint8_t *hv = ((uint8_t **)A_FONTOBJS)[idx];
    ETRLE *oe; uint8_t *opix; int n, i, H, ink = 254, outline = 0, set = 12, oyadj = 0;
    uint32_t pixlen = 0; int hist[256] = { 0 };
    const GSet *gs = 0; Buf b = { 0 };
    ETRLE *ne; uint8_t *npix;
    if (!hv || !g_nglyph) return;
    oe = *(ETRLE **)(hv + VO_ETRLE); opix = *(uint8_t **)(hv + VO_PIXDATA);
    n = *(uint16_t *)(hv + 0xf6);
    if (n <= 0 || n > JP_BASE) return;
    for (i = 0; k_rules[i].name; i++) if (!_stricmp(k_rules[i].name, name)) break;
    set = k_rules[i].set; oyadj = k_rules[i].oy;
    for (i = 0; i < g_nsets; i++) if (g_sets[i].id == set) gs = &g_sets[i];
    if (!gs) gs = &g_sets[0];
    H = oe[0].h;
    /* 字の色（0 と 1 以外で一番多い値）と、縁取りか右下の影かを元の字から調べる */
    for (i = 0; i < n; i++) {
        const uint8_t *p = opix + oe[i].off; int x = 0, y = 0, w = oe[i].w;
        uint32_t e = oe[i].off + oe[i].len; if (e > pixlen) pixlen = e;
        while (y < oe[i].h && p < opix + oe[i].off + oe[i].len) {
            uint8_t c = *p++;
            if (!c) { y++; x = 0; continue; }
            if (c & 0x80) { x += c & 0x7f; continue; }
            while (c--) { uint8_t v = *p++; hist[v]++;
                if (v == 1 && y + 1 < oe[i].h) { /* 縁取りなら影の下に字がある */ }
                x++; }
        }
        (void)w;
    }
    { int best = 0, v; for (v = 2; v < 256; v++) if (hist[v] > best) { best = hist[v]; ink = v; } }
    if (!_stricmp(name, "FONTS\\TINYFONT1.STI") || !_stricmp(name, "FONTS\\SMALLFONT1.STI")) outline = 1;

    ne = g_malloc(sizeof(ETRLE) * (JP_BASE + 2 * g_nglyph));
    if (!ne) return;
    memcpy(ne, oe, sizeof(ETRLE) * n);
    for (i = n; i < JP_BASE; i++) { ne[i] = oe[0]; }
    /* 元の画素はそのまま前に置き、日本語の字を後ろに足す */
    for (i = 0; i < (int)pixlen; i++) put(&b, opix[i]);
    {
      int pass;
      for (pass = 0; pass < 2; pass++) {
        /* pass 0: 普通の字、pass 1: 細い字（東雲 12 の字の組だけ。ほかは普通の字を写す） */
        const GSet *g2 = gs; int base = JP_BASE + pass * g_nglyph;
        if (pass) {
            const GSet *nn = 0;
            for (i = 0; i < g_nsets; i++) if (g_sets[i].id == 13) nn = &g_sets[i];
            if (gs->id != 12 || !nn || !g_has_narrow) { for (i = 0; i < (int)g_nglyph; i++) ne[base + i] = ne[JP_BASE + i]; break; }
            g2 = nn;
        }
      {
        int cw = g2->w, ch = g2->h, W = outline ? cw + 1 : cw, Hh = outline ? ch + 1 : ch, x, y, k;
        uint8_t *px = malloc(W * Hh);
        int oy = (H - ch) / 2 + oyadj;
        if (H >= ch) oy = (H - ch + 1) / 2 + oyadj;
        if (H < ch) oy = (H - ch) / 2 + oyadj;
        for (k = 0; k < (int)g_nglyph; k++) {
            const uint8_t *src = g2->bits + (size_t)k * ch * g2->bpr;
            if (pass && !g_has_narrow[k]) { ne[base + k] = ne[JP_BASE + k]; continue; }
            memset(px, 0, W * Hh);
            for (y = 0; y < ch; y++) {
                uint32_t row = 0; int j;
                for (j = 0; j < g2->bpr; j++) row = (row << 8) | src[y * g2->bpr + j];
                for (x = 0; x < cw; x++) if (row >> (g2->bpr * 8 - 1 - x) & 1 && x + outline < W && y + outline < Hh) px[(y + outline) * W + x + outline] = (uint8_t)ink;
            }
            if (outline) {
                /* 縁取り: 上下左右に 1 */
                for (y = 0; y < Hh; y++) for (x = 0; x < W; x++) {
                    if (px[y * W + x]) continue;
                    if ((x > 0 && px[y * W + x - 1] > 1) || (x + 1 < W && px[y * W + x + 1] > 1) ||
                        (y > 0 && px[(y - 1) * W + x] > 1) || (y + 1 < Hh && px[(y + 1) * W + x] > 1)) px[y * W + x] = 1;
                }
            } else {
                /* 右・下・右下に影 */
                for (y = Hh - 1; y >= 0; y--) for (x = W - 1; x >= 0; x--) {
                    if (px[y * W + x]) continue;
                    if ((x > 0 && px[y * W + x - 1] > 1) || (y > 0 && px[(y - 1) * W + x] > 1) ||
                        (x > 0 && y > 0 && px[(y - 1) * W + x - 1] > 1)) px[y * W + x] = 1;
                }
            }
            ne[base + k].off = b.n;
            for (y = 0; y < Hh; y++) enc_row(&b, px + y * W, W);
            ne[base + k].len = b.n - ne[base + k].off;
            ne[base + k].ox = 0; ne[base + k].oy = (int16_t)(oy - outline);
            ne[base + k].h = (uint16_t)Hh;
            ne[base + k].w = (uint16_t)W;    /* 送り = 字の幅（影は字の右下の空きに入る） */
        }
        free(px);
      }
      }
    }
    npix = g_malloc(b.n);
    if (!npix) { g_free(ne); free(b.p); return; }
    memcpy(npix, b.p, b.n); free(b.p);
    *(ETRLE **)(hv + VO_ETRLE) = ne; *(uint8_t **)(hv + VO_PIXDATA) = npix;
    *(uint32_t *)(hv + 4) = b.n;
    g_free(oe); g_free(opix);
    logf_("font %d %s: n=%d H=%d ink=%d set=%d glyphs=%u", idx, name, n, H, ink, gs->id, g_nglyph);
}

/* 枠の幅に入らない文字列は、細い字に替えて描く */
#define A_DRAWTEXTS  0x520600u   /* UINT16 DrawTextToScreen(STR16, UINT16 x, UINT16 y, UINT16 w, UINT32 font, UINT8 color, UINT8 bg, BOOLEAN dirty, UINT32 flags) */
#define A_PIXLEN     0x522b00u   /* UINT16 WFStringPixLength(STR16, UINT32 font) */
typedef uint16_t (__cdecl *DrawTextS_t)(const wchar_t *, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t);
static DrawTextS_t o_DrawTextS;
static uint16_t __cdecl h_DrawTextS(const wchar_t *s, uint32_t x, uint32_t y, uint32_t w, uint32_t font, uint32_t col,
                                    uint32_t bg, uint32_t dirty, uint32_t flags)
{
    wchar_t buf[512];
    if (s && (uint16_t)w && !(flags & 0x20) &&
        ((uint16_t (__cdecl *)(const wchar_t *, uint32_t))A_PIXLEN)(s, font) > (uint16_t)w) {
        int i;
        for (i = 0; s[i] && i < 511; i++) {
            uint16_t c = s[i], k = g_glyph_slot[c];
            buf[i] = (k && g_has_narrow[k - 1]) ? (wchar_t)(NARROW_BASE + k - 1) : (wchar_t)c;
        }
        buf[i] = 0; s = buf;
    }
    return o_DrawTextS(s, x, y, w, font, col, bg, dirty, flags);
}

static int32_t (__cdecl *o_LoadFontFile)(const char *);
static int32_t __cdecl h_LoadFontFile(const char *name)
{
    int32_t r = o_LoadFontFile(name);
    if (r >= 0 && name) extend_font(r, name);
    return r;
}

void font_init(void)
{
    uint32_t len; const uint8_t *p = patch_section('GLYF', &len), *q;
    uint32_t i, ns;
    if (!p) return;
    g_nglyph = *(uint32_t *)p; g_codes = (const uint16_t *)(p + 4);
    q = p + 4 + ((g_nglyph * 2 + 3) & ~3u);
    ns = *(uint32_t *)q; q += 4;
    for (i = 0; i < ns && i < 8; i++) {
        GSet *g = &g_sets[g_nsets++];
        g->id = q[0]; g->w = q[1]; g->h = q[2]; g->bpr = q[3]; g->bits = q + 4;
        q += 4 + (((size_t)g_nglyph * g->h * g->bpr + 3) & ~3u);
    }
    for (i = 0; i < (uint32_t)g_nsets; i++) if (g_sets[i].id == 13) {
        const GSet *g = &g_sets[i]; uint32_t k, j;
        g_has_narrow = calloc(g_nglyph, 1);
        for (k = 0; k < g_nglyph; k++) for (j = 0; j < (uint32_t)(g->h * g->bpr); j++) if (g->bits[k * g->h * g->bpr + j]) { g_has_narrow[k] = 1; break; }
    }
    g_glyph_slot = calloc(65536, sizeof(uint16_t));
    for (i = 0; i < g_nglyph; i++) g_glyph_slot[g_codes[i]] = (uint16_t)(i + 1);
    hook_jmp(A_GETINDEX, h_GetIndex);
    o_LoadFontFile = make_tramp(A_LOADFONT, 5);   /* 83 ec 6c 53 55 */
    hook_jmp(A_LOADFONT, h_LoadFontFile);
    if (g_has_narrow && !memcmp((void *)A_DRAWTEXTS, "\x53\x8b\x5c\x24\x28", 5)) {
        o_DrawTextS = make_tramp(A_DRAWTEXTS, 5);
        hook_jmp(A_DRAWTEXTS, h_DrawTextS);
    }
    logf_("font_init: %u glyphs, %d sets", g_nglyph, g_nsets);
}

/* 字幕などで字形を直接使う */
int glyph_bits(uint16_t c, int set, const uint8_t **bits, int *w, int *h, int *bpr)
{
    int i, k;
    if (!g_glyph_slot || !g_glyph_slot[c]) return 0;
    k = g_glyph_slot[c] - 1;
    for (i = 0; i < g_nsets; i++) if (g_sets[i].id == set) {
        *w = g_sets[i].w; *h = g_sets[i].h; *bpr = g_sets[i].bpr;
        *bits = g_sets[i].bits + (size_t)k * g_sets[i].h * g_sets[i].bpr;
        return 1;
    }
    return 0;
}
