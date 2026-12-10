/* ムービー（Smacker）の字幕。SmackToBuffer で描き先を覚え、SmackDoFrame の後にその絵へ字を描く。
   ムービーはコマ数で見分ける。kind 0 = 画面下の台詞の字幕（白・黒縁）、
   kind 1 = 焼き込みの英語の見出しの置き換え（範囲を黒で消し、同じ明るさの緑で 2 倍の字を描く） */
#include "ja2jp.h"
#include <string.h>
#include <wchar.h>
#include <stdlib.h>
#include <stdio.h>
#include <windows.h>

typedef struct { uint32_t frames /* 見分けの値 */, f0, f1, kind, x, y, w, h, text; } Sub;   /* x..h は kind 1 の消す範囲 */
static const Sub *g_subs; static uint32_t g_nsubs; static const uint8_t *g_subpool;

typedef uint32_t (__stdcall *ToBuffer_t)(void *, uint32_t, uint32_t, uint32_t, uint32_t, void *, uint32_t);
typedef uint32_t (__stdcall *DoFrame_t)(void *);
static ToBuffer_t o_ToBuffer; static DoFrame_t o_DoFrame;
static uint8_t *g_buf; static uint32_t g_pitch, g_left, g_top, g_bufh;
static int g_565 = 1;
/* 字を描く前の絵（Smacker は前のコマに差分を描くので、描いた字を次のコマの前に消す） */
static uint8_t *g_save; static size_t g_savecap; static int g_saved; static uint8_t *g_savebuf; static int g_sw, g_sh;
static void save_frame(int vw, int vh)
{
    size_t need = (size_t)vw * vh * 2; int y;
    if (need > g_savecap) { free(g_save); g_save = malloc(need); g_savecap = g_save ? need : 0; }
    if (!g_save) { g_saved = 0; return; }
    for (y = 0; y < vh; y++) memcpy(g_save + (size_t)y * vw * 2, g_buf + (size_t)(y + g_top) * g_pitch + (size_t)g_left * 2, (size_t)vw * 2);
    g_saved = 1; g_savebuf = g_buf; g_sw = vw; g_sh = vh;
}
static void restore_frame(void)
{
    int y;
    if (!g_saved || g_savebuf != g_buf) return;
    for (y = 0; y < g_sh; y++) memcpy(g_buf + (size_t)(y + g_top) * g_pitch + (size_t)g_left * 2, g_save + (size_t)y * g_sw * 2, (size_t)g_sw * 2);
    g_saved = 0;
}

#define SMK_W(s)      (((uint32_t *)(s))[1])
#define SMK_H(s)      (((uint32_t *)(s))[2])
#define SMK_FRAMES(s) (((uint32_t *)(s))[3])
#define SMK_FRAME(s)  (*(uint32_t *)((uint8_t *)(s) + 0x374))
#define SMK_KEY(s)    (((uint32_t *)(s))[13])   /* TreesSize: ムービーの見分け */

static uint32_t __stdcall h_ToBuffer(void *s, uint32_t l, uint32_t t, uint32_t pitch, uint32_t h, void *buf, uint32_t fl)
{
    g_buf = buf; g_pitch = pitch; g_left = l; g_top = t; g_bufh = h;
    return o_ToBuffer(s, l, t, pitch, h, buf, fl);
}

static uint16_t rgb(int r, int g, int b)
{
    return g_565 ? (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3))
                 : (uint16_t)(((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3));
}
static void unrgb(uint16_t c, int *r, int *g, int *b)
{
    if (g_565) { *r = (c >> 11) << 3; *g = ((c >> 5) & 63) << 2; *b = (c & 31) << 3; }
    else { *r = ((c >> 10) & 31) << 3; *g = ((c >> 5) & 31) << 3; *b = (c & 31) << 3; }
}

static void px(int x, int y, uint16_t c, int vw, int vh)
{
    if (x < 0 || y < 0 || x >= vw || y >= vh) return;
    *(uint16_t *)(g_buf + (size_t)(y + g_top) * g_pitch + (size_t)(x + g_left) * 2) = c;
}

/* 1 行の幅（字数 × 12 × 倍率） */
static int line_len(const wchar_t *s) { int n = 0; while (s[n] && s[n] != L'\n') n++; return n; }

static void draw_text(const wchar_t *s, int cx, int y0, int scale, uint16_t ink, int outline, int vw, int vh)
{
    int nl = 1, i, ln = 0;
    const wchar_t *p;
    for (p = s; *p; p++) if (*p == L'\n') nl++;
    for (p = s; ln < nl; ln++) {
        int n = line_len(p), x0 = cx - n * 12 * scale / 2, y = y0 + ln * 14 * scale;
        for (i = 0; i < n; i++) {
            const uint8_t *bits; int w, h, bpr, gx, gy;
            if (!glyph_bits(p[i], 12, &bits, &w, &h, &bpr)) continue;
            for (gy = 0; gy < h; gy++) {
                uint32_t row = 0; int j;
                for (j = 0; j < bpr; j++) row = (row << 8) | bits[gy * bpr + j];
                for (gx = 0; gx < w; gx++) {
                    if (!(row >> (bpr * 8 - 1 - gx) & 1)) continue;
                    if (outline) {
                        int X = x0 + i * 12 * scale + gx * scale, Y = y + gy * scale, a, b;
                        for (a = -1; a <= scale; a++) for (b = -1; b <= scale; b++) px(X + a, Y + b, 0, vw, vh);
                    }
                }
            }
            for (gy = 0; gy < h; gy++) {
                uint32_t row = 0; int j;
                for (j = 0; j < bpr; j++) row = (row << 8) | bits[gy * bpr + j];
                for (gx = 0; gx < w; gx++) {
                    int a, b;
                    if (!(row >> (bpr * 8 - 1 - gx) & 1)) continue;
                    for (a = 0; a < scale + (scale > 1); a++) for (b = 0; b < scale; b++)
                        px(x0 + i * 12 * scale + gx * scale + a, y + gy * scale + b, ink, vw, vh);
                }
            }
        }
        p += n; if (*p == L'\n') p++;
    }
}

#ifdef JA2JP_TEST
/* 試験版: 字幕の行の中ほどのコマを capture/mv_<見分け>_<コマ>.bmp に書く */
static void dump_bmp(uint32_t key, uint32_t fr, int vw, int vh)
{
    char path[MAX_PATH]; FILE *f; int y, x;
    uint8_t hdr[54] = { 'B', 'M' };
    uint32_t rowb = (uint32_t)vw * 3, sz = 54 + rowb * vh;
    sprintf(path, "%s\\mv_%u_%04u.bmp", getenv("JA2JP_MOVSHOT"), key, fr);
    f = fopen(path, "wb"); if (!f) return;
    *(uint32_t *)(hdr + 2) = sz; *(uint32_t *)(hdr + 10) = 54; *(uint32_t *)(hdr + 14) = 40;
    *(int32_t *)(hdr + 18) = vw; *(int32_t *)(hdr + 22) = -vh; *(uint16_t *)(hdr + 26) = 1; *(uint16_t *)(hdr + 28) = 24;
    fwrite(hdr, 1, 54, f);
    for (y = 0; y < vh; y++) for (x = 0; x < vw; x++) {
        uint16_t c = *(uint16_t *)(g_buf + (size_t)(y + g_top) * g_pitch + (size_t)(x + g_left) * 2);
        int r, g, b; uint8_t px3[3];
        unrgb(c, &r, &g, &b); px3[0] = (uint8_t)b; px3[1] = (uint8_t)g; px3[2] = (uint8_t)r;
        fwrite(px3, 1, 3, f);
    }
    fclose(f);
}
#endif

static uint32_t __stdcall h_DoFrame(void *s)
{
    uint32_t r, i, fr, frames;
    int vw, vh, any = 0, dump = 0;
    if (g_buf) restore_frame();
    r = o_DoFrame(s);
    if (!g_buf || !g_nsubs) return r;
    frames = SMK_KEY(s); fr = SMK_FRAME(s);
    if (fr == 0) logf_("movie: frames %u key %u %ux%u buf %p pitch %u at %u,%u", SMK_FRAMES(s), frames, SMK_W(s), SMK_H(s), g_buf, g_pitch, g_left, g_top);
    vw = (int)SMK_W(s); vh = (int)SMK_H(s);
    for (i = 0; i < g_nsubs; i++) {
        const Sub *u = &g_subs[i];
        const wchar_t *t;
        if (u->frames != frames || fr < u->f0 || fr >= u->f1) continue;
        t = (const wchar_t *)(g_subpool + u->text);
        if (!any) { save_frame(vw, vh); any = 1; }
        if (u->kind == 1) {
            /* 範囲の中でいちばん明るい色を拾ってから黒で消す */
            int x, y, best = 0, br = 0, bg = 0, bb = 0;
            for (y = (int)u->y; y < (int)(u->y + u->h) && y < vh; y++)
                for (x = (int)u->x; x < (int)(u->x + u->w) && x < vw; x++) {
                    uint16_t *q = (uint16_t *)(g_buf + (size_t)(y + g_top) * g_pitch + (size_t)(x + g_left) * 2);
                    int R, G, B; unrgb(*q, &R, &G, &B);
                    if (R + G + B > best) { best = R + G + B; br = R; bg = G; bb = B; }
                    *q = 0;
                }
            if (best > 30) draw_text(t, (int)(u->x + u->w / 2), (int)u->y + 4, 2, rgb(br, bg, bb), 0, vw, vh);
        } else {
            int nl = 1; const wchar_t *p;
            for (p = t; *p; p++) if (*p == L'\n') nl++;
            draw_text(t, vw / 2, vh - 16 - nl * 14, 1, rgb(255, 255, 255), 1, vw, vh);
        }
#ifdef JA2JP_TEST
        if (fr == (u->f0 + u->f1) / 2) dump = 1;
#endif
    }
#ifdef JA2JP_TEST
    if (dump && getenv("JA2JP_MOVSHOT")) dump_bmp(frames, fr, vw, vh);
#endif
    return r;
}

void movie_init(void)
{
    uint32_t len; const uint8_t *p = patch_section('SUBT', &len);
    if (!p) return;
    g_nsubs = *(const uint32_t *)p; g_subs = (const Sub *)(p + 4); g_subpool = (const uint8_t *)(g_subs + g_nsubs);
    o_ToBuffer = (ToBuffer_t)iat_hook("smackw32.dll", "_SmackToBuffer@28", h_ToBuffer);
    o_DoFrame = (DoFrame_t)iat_hook("smackw32.dll", "_SmackDoFrame@4", h_DoFrame);
    logf_("movie: %u subs, hooks %p %p", g_nsubs, o_ToBuffer, o_DoFrame);
}
