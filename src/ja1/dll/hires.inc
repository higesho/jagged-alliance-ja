/*
 * 東雲 12 を DOSBox の拡大後の画面に重ねる（jajp.c から #include）
 *
 * - ゲームの画面（320x200）には、日本語の 1 字ごとに 6x6 の目印（字ごとに違う 36 点の並び、点は 16 個）を字の色で描く
 * - DOSBox が 1 画面ぶんの行を拡大し終えたところ（画面に出す直前）で、写しておいた元の画面から目印を探し、
 *   目印の点を周りの地の色で消してから、拡大後の画面に東雲 12 を描く。拡大の倍率（2 倍・3 倍…）は出力を見て決める
 * - 毎画面、全部の行を DOSBox に描き直させ（render.scale.clearCache）、その画面の元の画面だけから作る。
 *   前の画面の状態を引きずらないので、字が 8 ドットに戻ってちらつくことがない。出来上がった画面を DOSBox がまとめて出す
 */

#define HI_ADV 6                          /* 目印 1 字の送り（拡大前の点） */
static const int g_hi_dy[3] = {0, 0, 3};  /* 字体ごとの目印の縦のずらし */
static int g_hi;                          /* 1 = 目印を描いて重ねる。0 = 美咲・k8x12 をそのまま描く */

/* DOSBox の番地（Steam 0.74-3 を基準に g_dbx をたす。描く行の呼び出しは .text から探す） */
#define A_RENDER_LINE (0x01ee3650u + g_dbx)   /* RENDER_DrawLine（関数ポインタ） */
#define A_LINES_DONE  (0x01d07504u + g_dbx)   /* vga.draw.lines_done（-8 が lines_total） */
#define A_SRC_W       (0x01ee3678u + g_dbx)   /* render.src.width, height, bpp */
#define A_SCALE_SIZE  (0x01ee36b4u + g_dbx)   /* render.scale.size, inMode, outMode, op, clearCache */
#define A_SCALE_OP    (0x01ee36c0u + g_dbx)
#define A_CLEARCACHE  (0x01ee36c4u + g_dbx)
#define A_OUT_PITCH   (0x01ee36dcu + g_dbx)
#define A_OUT_WRITE   (0x01ee36e0u + g_dbx)
#define A_PAL_LUT     (0x01ee3af8u + g_dbx)   /* render.pal.lut（色番号 → 出力の値） */

#define FW_MAX 640
#define FH_MAX 480
static uint8_t f_src[FH_MAX][FW_MAX];      /* この画面の元の行 */
static uint8_t f_prev[FH_MAX][FW_MAX];     /* 前に目印を探した画面 */
static uint8_t *f_out[FH_MAX];             /* 拡大後の行の先頭（この画面で描いた行だけ） */
static uint8_t f_rows[FH_MAX];             /* 元の 1 行が拡大後の何行になったか */
/* 裏の画面: DOSBox の拡大の書き出しを裏に向け、目印を東雲に替え終えてから表（本当の出力）へ写す。
   表には生の目印が一度も載らないので、描いている途中の画面が見えてもちらつかない */
static uint8_t *f_real[FH_MAX];            /* その行の表の先頭 */
static uint8_t *g_back, *g_surf0;          /* 裏の画面と、この画面の表の 0 行目 */
static size_t g_back_sz;
static int g_back_pitch;
static int f_W = 320, f_H = 200;
static int o_unit, o_kx, o_ky = 2, o_tries;          /* 出力の 1 点のバイト数（4/2）、横の倍率。o_unit -1 = 使えない */
static uint32_t hi_frames;
static int g_jp_drawn;                     /* 目印を描いたことがある */

/* 目印の照合表（36 ビット → 字の番号） */
#define HT_SIZE 8192
static uint64_t ht_key[HT_SIZE];
static int16_t ht_val[HT_SIZE];
static uint64_t code_key(int g)
{
    uint64_t k = 0; int r;
    for (r = 0; r < 6; r++) k |= (uint64_t)(g_code[g * 6 + r] & 63) << (6 * r);
    return k;
}
static uint32_t ht_hash(uint64_t k) { return (uint32_t)((k * 0x9E3779B97F4A7C15ull) >> 51) & (HT_SIZE - 1); }
static void ht_build(void)
{
    int g;
    memset(ht_val, 0xff, sizeof ht_val);
    for (g = 0; g < g_nglyph; g++) {
        uint64_t k = code_key(g);
        uint32_t h = ht_hash(k);
        while (ht_val[h] >= 0) h = (h + 1) & (HT_SIZE - 1);
        ht_key[h] = k; ht_val[h] = (int16_t)g;
    }
}
static int ht_find(uint64_t k)
{
    uint32_t h = ht_hash(k);
    while (ht_val[h] >= 0) { if (ht_key[h] == k) return ht_val[h]; h = (h + 1) & (HT_SIZE - 1); }
    return -1;
}

/* 字の色の候補（日本語を描いた色。画面に残っている間は消せないので、最近使った順に 16 色まで） */
#define NCOL 16
static int16_t col_list[NCOL];
static int col_n;
static void col_use(uint8_t c)
{
    int i, j;
    for (i = 0; i < col_n; i++) if (col_list[i] == c) break;
    if (i == col_n) { if (col_n < NCOL) col_n++; i = col_n - 1; }
    for (j = i; j > 0; j--) col_list[j] = col_list[j - 1];
    col_list[0] = c;
}

/* ---- ゲーム側: 目印を描く ---- */
static void draw_marker(uint32_t buf, int pitch, int x, int y, int gn, int font, int clipw, uint8_t fg, uint8_t sh, int bg)
{
    int cellh = rw(L2(O2_FONTDIM) + font * 4 + 2), r, c;
    const uint8_t *cd = g_code + gn * 6;
    if (bg >= 0)
        for (r = 0; r < cellh; r++)
            for (c = 0; c < clipw; c++) wb(buf + (y + r) * pitch + x + c, (uint8_t)bg);
    y += g_hi_dy[font];
    for (r = 0; r < 6; r++)
        for (c = 0; c < 6 && c < clipw + 1 && x + c < pitch; c++) {   /* 7 列目の影は消す所で拾えないので描かない */
            int on = c < 6 && ((cd[r] >> c) & 1), lon = c > 0 && ((cd[r] >> (c - 1)) & 1);
            if (on) wb(buf + (y + r) * pitch + x + c, fg);
            else if (lon && sh && c < clipw) wb(buf + (y + r) * pitch + x + c, sh);
        }
    if (fg) col_use(fg);
    g_jp_drawn = 1;
    *(volatile uint8_t*)A_CLEARCACHE = 1;     /* 次の画面は全部の行を描き直させる */
}

/* ---- 拡大後の画面 ---- */
static uint32_t lut(uint8_t c) { return o_unit == 4 ? ((const uint32_t*)A_PAL_LUT)[c] : ((const uint16_t*)A_PAL_LUT)[c]; }
static void put_px(uint8_t *line, int px, uint32_t v) { if (o_unit == 4) ((uint32_t*)line)[px] = v; else ((uint16_t*)line)[px] = (uint16_t)v; }

/* 出力の 1 点の大きさと横の倍率を、元の行と出力を見比べて決める */
static int o_kxs;
/* 出力の 1 点のバイト数を、元の行と出力を見比べて決める。横の倍率は DOSBox の設定から決まる k（dblw と dblh が両方なら
   拡大の倍率、dblw だけなら 2、どちらもなければ 1）。見比べて合わなければ他の倍率も試す */
static int out_match(const uint8_t *src, const uint8_t *out, int sw, int unit, int k)
{
    int x, m = 0, tot = 0;
    for (x = 0; x < sw; x += 3) {
        uint32_t v = unit == 4 ? ((const uint32_t*)A_PAL_LUT)[src[x]] : ((const uint16_t*)A_PAL_LUT)[src[x]];
        int j, ok = 1;
        for (j = 0; j < k; j++) {
            uint32_t o = unit == 4 ? ((const uint32_t*)out)[x * k + j] : ((const uint16_t*)out)[x * k + j];
            if (o != v) { ok = 0; break; }
        }
        m += ok; tot++;
    }
    return tot && m * 100 >= tot * 97;
}
static void detect_out(const uint8_t *src, const uint8_t *out, int sw, int kexp)
{
    int x, edges = 0, u, k;
    for (x = 1; x < sw; x++) if (src[x] != src[x - 1]) edges++;
    if (edges < 8) return;                         /* 平らな行では倍率を見分けられない */
    for (u = 4; u >= 2; u -= 2)
        if (out_match(src, out, sw, u, kexp)) { o_unit = u; o_kxs = kexp; break; }
    if (!o_unit)
        for (k = 6; k >= 1 && !o_unit; k--)
            for (u = 4; u >= 2; u -= 2)
                if (out_match(src, out, sw, u, k)) { o_unit = u; o_kxs = k; break; }
    if (o_unit) dbg("hires: out %d bytes/px, x%d (expected x%d)\n", o_unit, o_kxs, kexp);
    else if (++o_tries > 2000) { o_unit = -1; dbg("hires: output format unknown\n"); }
}

/* 見つけた字 */
#define PL_MAX 4000
typedef struct { int16_t x, y, g; uint8_t c; int16_t sh; uint8_t held; uint64_t bad; uint8_t snap[42]; } Place;
/* snap: 字の枠（6 行 x 7 列）の点の色。矢印の近くでは、矢印が来る前の色を持ち続ける。
   bad: 矢印の近くで snap と違う点（矢印の点）。そこには東雲を描かない */
static Place pl[PL_MAX], pl_old[PL_MAX];
static int pl_n, pl_old_n;
static uint8_t clean[FH_MAX][FW_MAX];       /* 1 = 目印の点（地の色で塗る） */

static __inline int get6(const uint64_t *b, int x)
{
    int w = x >> 6, s = x & 63;
    uint64_t v = b[w] >> s;
    if (s > 58) v |= b[w + 1] << (64 - s);
    return (int)(v & 63);
}
static int popc64(uint64_t v) { int n = 0; while (v) { v &= v - 1; n++; } return n; }

/* 目印を探す。探す色: 日本語を描いた色（最近の 16 色）、絵の中の目印の色、それに画面にある色を毎回 4 色ずつ試す
   （ゲームが色を付け替えて写す画面＝クレジットのように、描いた色と画面の色が違うことがあるので）。
   全部の色の点の並びを 1 回で作る */
#define NPROBE 6
#define NSLOT (NCOL + NIMGCOL + NPROBE)
#define W64 (FW_MAX / 64 + 1)
static uint64_t slotbits[NSLOT][FH_MAX][W64];
static uint8_t slot_rowany[NSLOT][FH_MAX];
static int hist[256], hist_prev[256], hist_old[256], probe_at;
static void find_marks(void)
{
    int16_t slot_of[256];
    uint8_t slot_col[NSLOT], slot_probe[NSLOT];
    int ns = 0, ci, x, y, k, words = (f_W + 63) / 64;
    pl_n = 0;
    for (k = 0; k < 256; k++) slot_of[k] = -1;
    memcpy(hist_old, hist_prev, sizeof hist); memcpy(hist_prev, hist, sizeof hist);
    memset(hist, 0, sizeof hist);
    for (y = 0; y < f_H; y++) for (x = 0; x < f_W; x++) hist[f_src[y][x]]++;
    for (ci = 0; ci < col_n + g_nimgcol; ci++) {
        uint8_t c = ci < col_n ? (uint8_t)col_list[ci] : g_imgcol[ci - col_n];
        if (slot_of[c] >= 0 || ns >= NSLOT) continue;
        slot_of[c] = (int16_t)ns; slot_col[ns] = c; slot_probe[ns] = 0; ns++;
    }
    for (k = 0; k < 256 && ns < NSLOT; k++) {          /* まず前の画面で新しく現れた色 */
        if (slot_of[k] >= 0 || hist[k] < 16 || hist_prev[k] >= 16) continue;
        slot_of[k] = (int16_t)ns; slot_col[ns] = (uint8_t)k; slot_probe[ns] = 1; ns++;
    }
    for (k = 0; k < 256 && ns < NSLOT; k++) {          /* 試す色（前の画面に 16 点以上あった色を順に） */
        int c = (probe_at + k) & 255;
        if (slot_of[c] >= 0 || hist[c] < 16) continue;
        slot_of[c] = (int16_t)ns; slot_col[ns] = (uint8_t)c; slot_probe[ns] = 1; ns++;
        if (ns >= NSLOT || k >= 255) { probe_at = (c + 1) & 255; break; }
        { int np = 0, q; for (q = 0; q < ns; q++) np += slot_probe[q]; if (np >= NPROBE) { probe_at = (c + 1) & 255; break; } }
    }
    if (k >= 256) probe_at = 0;
    for (k = 0; k < ns; k++) memset(slot_rowany[k], 0, f_H);
    for (y = 0; y < f_H; y++) {
        for (k = 0; k < ns; k++) memset(slotbits[k][y], 0, words * 8 + 8);
        for (x = 0; x < f_W; x++) {
            uint8_t c = f_src[y][x];
            int sl = slot_of[c];
            if (sl >= 0) { slotbits[sl][y][x >> 6] |= 1ull << (x & 63); slot_rowany[sl][y] = 1; }
        }
    }
    for (k = 0; k < ns; k++) {
        uint8_t c = slot_col[k];
        int found = 0;
        for (y = 0; y + 6 <= f_H; y++) {
            int r;
            for (r = 0; r < 6; r++) if (!slot_rowany[k][y + r]) break;
            if (r < 6) continue;
            for (x = 0; x + 6 <= f_W; x++) {
                int r0 = get6(slotbits[k][y], x), g;
                uint64_t key;
                if (!r0) { if (!(x & 63) && !slotbits[k][y][x >> 6] && x + 64 <= f_W) x += 58; continue; }   /* 語が空なら 59 列先まで目印は始まらない（6 列の目印が次の語にまたがるので 63 までは飛ばさない） */
                key = (uint64_t)r0;
                {
                    int z = 0;
                    for (r = 1; r < 6; r++) { int v = get6(slotbits[k][y + r], x); if (!v) { z = 1; break; } key |= (uint64_t)v << (6 * r); }
                    if (z) continue;
                }
                if (popc64(key) != 16) continue;
                g = ht_find(key);
                if (g < 0 || pl_n >= PL_MAX) continue;
                pl[pl_n].x = (int16_t)x; pl[pl_n].y = (int16_t)y; pl[pl_n].g = (int16_t)g; pl[pl_n].c = c;
                pl[pl_n].held = 0; pl[pl_n].bad = 0; pl_n++; found++;
                x += 5;
            }
        }
        if (found && slot_probe[k]) col_use(c);
    }
}

/* マウスの矢印のあたり（ゲームの点の座標）。DOSBox のマウスの位置（float）と範囲（int16）から */
#define A_MOUSE (0x023ff698u + g_dbx)
static int m_x0, m_y0, m_x1, m_y1;
static void mouse_rect(void)
{
    /* DOSBox の mouse: min_x, max_x, min_y, max_y（int16）, mickey_x, mickey_y, x, y（float）。位置は x, y（+8, +12） */
    float fx = *(float*)(A_MOUSE + 8), fy = *(float*)(A_MOUSE + 12);
    int maxx = *(int16_t*)(A_MOUSE - 6), maxy = *(int16_t*)(A_MOUSE - 2), dx, dy, mx, my;
    m_x0 = m_y0 = m_x1 = m_y1 = 0;
    if (maxx < 8 || maxx > 4000 || maxy < 8 || maxy > 4000 || !(fx >= 0 && fx <= maxx + 2) || !(fy >= 0 && fy <= maxy + 2)) return;
    dx = (maxx + f_W / 2) / f_W; if (dx < 1) dx = 1;
    dy = (maxy + f_H / 2) / f_H; if (dy < 1) dy = 1;
    mx = (int)fx / dx; my = (int)fy / dy;
    m_x0 = mx - 12; m_x1 = mx + 17; m_y0 = my - 12; m_y1 = my + 17;
}
static __inline int in_r(int x, int y) { return x >= m_x0 && x < m_x1 && y >= m_y0 && y < m_y1; }
static int box_in_r(const Place *p) { return p->x + 7 > m_x0 && p->x < m_x1 && p->y + 6 > m_y0 && p->y < m_y1; }

static const Place *find_old(const Place *p)
{
    int i;
    for (i = 0; i < pl_old_n; i++)
        if (pl_old[i].x == p->x && pl_old[i].y == p->y && pl_old[i].g == p->g && pl_old[i].c == p->c) return &pl_old[i];
    return NULL;
}
/* 枠の色を覚える（矢印の近くの点は前の画面の色のまま）。矢印の近くで覚えた色と違う点を bad にする */
static void take_snap(Place *p, const Place *o)
{
    int r, cc;
    p->bad = 0;
    for (r = 0; r < 6; r++)
        for (cc = 0; cc < 7; cc++) {
            int x = p->x + cc, y = p->y + r, i = r * 7 + cc;
            uint8_t cur = x < f_W ? f_src[y][x] : 0;
            if (o && in_r(x, y)) {
                p->snap[i] = o->snap[i];
                if (cur != p->snap[i]) p->bad |= 1ull << i;
            } else p->snap[i] = cur;
        }
}

/* 前の画面にあった字が見つからなかったとき、矢印に隠れているだけなら続けて描く。
   条件: 枠が矢印のあたりにかかる・矢印から離れた点は前と同じ・（目印の点が 3 つ以上見えている か 同じ行の隣の字が見つかっている） */
static void hold_old(void)
{
    int i, j, n0 = pl_n;
    for (i = 0; i < pl_old_n && pl_n < PL_MAX; i++) {
        const Place *o = &pl_old[i];
        const uint8_t *cd = g_code + o->g * 6;
        int r, cc, vis = 0, ok = 1, nb = 0;
        for (j = 0; j < n0; j++) if (pl[j].x == o->x && pl[j].y == o->y) break;
        if (j < n0) continue;
        if (o->x + 6 > f_W || o->y + 6 > f_H || !box_in_r(o)) continue;
        for (r = 0; r < 6 && ok; r++)
            for (cc = 0; cc < 6; cc++) {
                int x = o->x + cc, y = o->y + r, on = (cd[r] >> cc) & 1, px = f_src[y][x];
                if (in_r(x, y)) { if (on && px == o->c) vis++; continue; }
                if (px != o->snap[r * 7 + cc]) { ok = 0; break; }
            }
        if (!ok) continue;
        for (j = 0; j < n0 && !nb; j++)
            if (pl[j].y == o->y && pl[j].c == o->c && pl[j].x != o->x && abs(pl[j].x - o->x) <= 12) nb = 1;
        if (vis < 3 && !nb) continue;
        pl[pl_n] = *o; pl[pl_n].held = 1;
        take_snap(&pl[pl_n], o);
        pl_n++;
    }
}

/* 前の画面が無いまま矢印が目印に重なったとき（画面が変わった時にもう矢印が字の上にある）、
   同じ行で見つかった字から 6 点おきの位置を試し、矢印の外の点がすべて合い、
   字の色の点が目印の点の外に無い字を当てる（いちばんよく合う字が 1 つに決まるときだけ） */
static void guess_hidden(void)
{
    int i, n0 = pl_n, k;
    if (m_x1 <= m_x0 || !g_code) return;
    for (i = 0; i < n0 && pl_n < PL_MAX; i++) {
        const Place *p = &pl[i];
        if (p->held) continue;
        for (k = -6; k <= 6 && pl_n < PL_MAX; k++) {
            int x = p->x + 6 * k, y = p->y, j, g, best = -1, bs = -1000, tie = 0, any = 0, r, cc;
            Place q;
            if (!k || x < 0 || x + 7 > f_W || y + 6 > f_H) continue;
            q.x = (int16_t)x; q.y = (int16_t)y;
            if (!box_in_r(&q)) continue;
            for (j = 0; j < pl_n; j++) if (pl[j].y == y && abs(pl[j].x - x) < 6) break;
            if (j < pl_n) continue;
            for (r = 0; r < 6; r++) for (cc = 0; cc < 6; cc++) if (f_src[y + r][x + cc] == p->c) any++;
            if (any < 3) continue;
            for (g = 0; g < g_nglyph; g++) {
                const uint8_t *cd = g_code + g * 6;
                int ok = 1, m = 0, u = 0, s;
                for (r = 0; r < 6 && ok; r++)
                    for (cc = 0; cc < 6; cc++) {
                        int on = (cd[r] >> cc) & 1, px = f_src[y + r][x + cc];
                        if (on) { if (px == p->c) m++; else if (in_r(x + cc, y + r)) u++; else { ok = 0; break; } }
                        else if (px == p->c) { ok = 0; break; }
                    }
                if (!ok || m < 3) continue;
                s = 2 * m - u;
                if (s > bs) { bs = s; best = g; tie = 0; } else if (s == bs) tie = 1;
            }
            if (best < 0 || tie) continue;
            q = *p; q.x = (int16_t)x; q.g = (int16_t)best; q.held = 1;
            take_snap(&q, NULL);
            {   /* 目印の点なのに字の色でない所は矢印の点: そこには描かない */
                const uint8_t *cd = g_code + best * 6;
                for (r = 0; r < 6; r++)
                    for (cc = 0; cc < 6; cc++)
                        if (((cd[r] >> cc) & 1) && f_src[y + r][x + cc] != p->c) q.bad |= 1ull << (r * 7 + cc);
            }
            pl[pl_n++] = q;
        }
    }
}

/* 影の色: 点の右隣（点でない所）で、いちばん多い字の色以外の色 */
static void find_shadow(Place *p)
{
    const uint8_t *cd = g_code + p->g * 6;
    int cnt[256], r, cc, best = -1, bn = 0, tot = 0;
    memset(cnt, 0, sizeof cnt);
    for (r = 0; r < 6; r++)
        for (cc = 1; cc < 6; cc++) {
            int on = (cd[r] >> cc) & 1, lon = (cd[r] >> (cc - 1)) & 1, px;
            if (on || !lon || p->x + cc >= f_W) continue;
            px = f_src[p->y + r][p->x + cc];
            tot++;
            if (px != p->c) cnt[px]++;
        }
    for (r = 0; r < 256; r++) if (cnt[r] > bn) { bn = cnt[r]; best = r; }
    p->sh = (int16_t)(tot && bn * 10 >= tot * 6 ? best : -1);
}

static void mark_clean(const Place *p, int set)
{
    const uint8_t *cd = g_code + p->g * 6;
    int r, cc;
    for (r = 0; r < 6; r++)
        for (cc = 0; cc < 7 && p->x + cc < f_W; cc++) {
            int on = cc < 6 && ((cd[r] >> cc) & 1), lon = cc > 0 && ((cd[r] >> (cc - 1)) & 1);
            int px = f_src[p->y + r][p->x + cc];
            if ((on && px == p->c) || (cc < 6 && !on && lon && p->sh >= 0 && px == p->sh)) clean[p->y + r][p->x + cc] = (uint8_t)set;
        }
}

/* 拡大後の 1 点（元の画面の x, y の点の中の k 列目・j 行目） */
static void out_block(int x, int y, uint32_t v)
{
    int j, k;
    uint8_t *o = f_out[y];
    int pitch = *(int*)A_OUT_PITCH;
    if (!o) return;
    for (j = 0; j < f_rows[y]; j++)
        for (k = 0; k < o_kx; k++) put_px(o + j * pitch, x * o_kx + k, v);
}

/* 目印の点を、同じ行の近くの目印でない点の色で塗る */
static void erase_marks(const Place *p)
{
    int r, cc;
    for (r = 0; r < 6; r++)
        for (cc = 0; cc < 7 && p->x + cc < f_W; cc++) {
            int y = p->y + r, x = p->x + cc, d, col = -1;
            if (!clean[y][x]) continue;
            /* 隣の英字（字や影と同じ色）は地の色ではないので飛ばす。見つからなければ何色でも */
#define HI_GROUND(v) ((v) != p->c && (v) != p->sh)
            for (d = 1; d <= 12 && col < 0; d++) {
                if (x - d >= 0 && !clean[y][x - d] && HI_GROUND(f_src[y][x - d])) col = f_src[y][x - d];
                else if (x + d < f_W && !clean[y][x + d] && HI_GROUND(f_src[y][x + d])) col = f_src[y][x + d];
            }
            for (d = 1; d <= 8 && col < 0; d++) {
                if (y - d >= 0 && !clean[y - d][x] && HI_GROUND(f_src[y - d][x])) col = f_src[y - d][x];
                else if (y + d < f_H && !clean[y + d][x] && HI_GROUND(f_src[y + d][x])) col = f_src[y + d][x];
            }
            for (d = 1; d <= 12 && col < 0; d++) {
                if (x - d >= 0 && !clean[y][x - d]) col = f_src[y][x - d];
                else if (x + d < f_W && !clean[y][x + d]) col = f_src[y][x + d];
            }
#undef HI_GROUND
            out_block(x, y, lut((uint8_t)(col < 0 ? 0 : col)));
        }
}

/* 東雲 12 を、目印の 6x6 の枠を拡大した所に描く。dx, dy は右・下へのずらし（影） */
static void draw_shino(const Place *p, uint8_t color, int dx, int dy)
{
    static uint8_t *rows[FH_MAX * 8];
    static uint8_t rowy[FH_MAX * 8];
    const uint8_t *s = g_shino + p->g * 24;
    int pitch = *(int*)A_OUT_PITCH, T = 0, r, j, R, C, W = 6 * o_kx;
    uint32_t v = lut(color);
    for (r = 0; r < 6; r++) {
        uint8_t *o = f_out[p->y + r];
        int n = o ? f_rows[p->y + r] : o_ky;
        for (j = 0; j < n; j++) { rows[T] = o ? o + j * pitch : NULL; rowy[T] = (uint8_t)r; T++; }
    }
    if (!T) return;
    for (R = 0; R < T; R++) {
        int sr = R * 12 / T, TR = R + dy;
        unsigned bits = ((unsigned)s[sr * 2] << 8) | s[sr * 2 + 1];
        if (!bits || TR >= T || !rows[TR]) continue;
        for (C = 0; C < W; C++) {
            int sc = C * 12 / W, ox = p->x * o_kx + C + dx, gx;
            if (!((bits >> (15 - sc)) & 1)) continue;
            gx = ox / o_kx - p->x;
            if (ox >= f_W * o_kx) continue;
            if (gx >= 0 && gx < 7 && ((p->bad >> (rowy[TR] * 7 + gx)) & 1)) continue;   /* 矢印の点の上には描かない */
            put_px(rows[TR], ox, v);
        }
    }
}

static void hi_frame_end(void)
{
    int i, y, same;
    hi_frames++;
    if (o_unit <= 0 || o_kx < 2) return;
    for (y = 0; y < f_H; y++) if (f_out[y]) break;
    if (y == f_H) return;                                  /* 何も描かなかった画面（飛ばした画面） */
    same = !memcmp(f_src, f_prev, sizeof f_src[0] * f_H);
    if (!same) {
        memcpy(pl_old, pl, sizeof(Place) * pl_n); pl_old_n = pl_n;
        mouse_rect();
        find_marks();
        for (i = 0; i < pl_n; i++) {
            const Place *o = find_old(&pl[i]);
            take_snap(&pl[i], o);
            find_shadow(&pl[i]);
            if (o && box_in_r(&pl[i])) pl[i].sh = o->sh;     /* 矢印の近くでは影の色を引き継ぐ */
        }
        hold_old();
        guess_hidden();
        memcpy(f_prev, f_src, sizeof f_src[0] * f_H);
    }
    for (i = 0; i < pl_n; i++) mark_clean(&pl[i], 1);
    for (i = 0; i < pl_n; i++) erase_marks(&pl[i]);
    {
        int d = o_kx / 2 > 0 ? o_kx / 2 : 1;     /* 影は右・下・右下に（2 倍のとき 1 点） */
        for (i = 0; i < pl_n; i++)
            if (pl[i].sh >= 0) { draw_shino(&pl[i], (uint8_t)pl[i].sh, d, 0); draw_shino(&pl[i], (uint8_t)pl[i].sh, 0, d); draw_shino(&pl[i], (uint8_t)pl[i].sh, d, d); }
    }
    for (i = 0; i < pl_n; i++) draw_shino(&pl[i], pl[i].c, 0, 0);
    for (i = 0; i < pl_n; i++) mark_clean(&pl[i], 0);
#ifdef JAJP_TEST
    if ((hi_frames & 255) == 0) dbg("hires: frame %u, %d glyphs, colors %d\n", hi_frames, pl_n, col_n);
    if ((hi_frames & 15) == 0) {
        /* 試験版: dump.req があれば、元の画面・色・見つけた字・矢印のあたりを dump.bin に書く */
        char rq[MAX_PATH], dp[MAX_PATH];
        FILE *f;
        wsprintfA(rq, "%s\\dump.req", g_dir); wsprintfA(dp, "%s\\dump.bin", g_dir);
        if (GetFileAttributesA(rq) != INVALID_FILE_ATTRIBUTES && (f = fopen(dp, "wb")) != NULL) {
            int hdr[8] = {f_W, f_H, pl_n, m_x0, m_y0, m_x1, m_y1, col_n};
            fwrite(hdr, 4, 8, f);
            for (y = 0; y < f_H; y++) fwrite(f_src[y], 1, f_W, f);
            fwrite((const void*)(A_PAL_LUT - 1024), 1, 1024, f);
            for (i = 0; i < pl_n; i++) { int v[6] = {pl[i].x, pl[i].y, pl[i].g, pl[i].c, pl[i].sh, pl[i].held}; fwrite(v, 4, 6, f); }
            for (i = 0; i < col_n; i++) { int v = col_list[i]; fwrite(&v, 4, 1, f); }
            fclose(f);
            DeleteFileA(rq);
        }
    }
#endif
}

/* ---- DOSBox の描く行の呼び出しを横取りする ---- */
typedef void (__cdecl *DrawLine_t)(const void *);
static void hi_off(void) { g_hi = 0; g_adv[0] = g_lo_adv[0]; g_adv[1] = g_lo_adv[1]; g_adv[2] = g_lo_adv[2]; }
static void force_normal_scaler(void)
{
    volatile uint32_t *size = (volatile uint32_t*)A_SCALE_SIZE, *op = (volatile uint32_t*)A_SCALE_OP;
    if (*op >= 1 && *op <= 6 && *size >= 2 && *size <= 3) { dbg("hires: scaler op %u -> normal (x%u)\n", *op, *size); *op = 0; }
}

/* 元の行（DOSBox の行）とゲームの点の関係: ゲームの 1 点 = 元の行の sx 点、ゲームの 1 行 = 元の sy 行。
   出力は元の 1 点が kx 点。ゲームの 1 点は出力の sx*kx 点（o_kx） */
static int g_sx = 1, g_sy = 1;
static uint32_t g_mode_key;
/* 裏の画面の中の、表の p にあたる所（裏が使えなければ NULL） */
static uint8_t *back_of(uint8_t *p, int pitch)
{
    size_t off;
    if (!g_back || !g_surf0 || p < g_surf0 || pitch != g_back_pitch) return NULL;
    off = (size_t)(p - g_surf0);
    if (off + (size_t)pitch * 8 > g_back_sz) return NULL;
    return g_back + off;
}
/* 目印を探さない行は、書いたらすぐ表へ写す */
static void flush_line(const uint8_t *b, uint8_t *real, const uint8_t *bafter)
{
    if (bafter > b) memcpy(real, b, (size_t)(bafter - b));
}
/* この画面で書いた行を裏から表へ写す */
static void flush_back(void)
{
    int y, j, pitch = g_back_pitch;
    for (y = 0; y < FH_MAX; y++) {
        if (!f_real[y] || !f_out[y]) continue;
        for (j = 0; j < f_rows[y]; j++) memcpy(f_real[y] + j * pitch, f_out[y] + j * pitch, (size_t)pitch);
        f_real[y] = NULL;
    }
}

static void __cdecl my_drawline(const uint8_t *src)
{
    uint8_t *before = *(uint8_t**)A_OUT_WRITE, *after, *bb = NULL;
    uint32_t line = *(uint32_t*)A_LINES_DONE, total = *(uint32_t*)(A_LINES_DONE - 8);
    int pitch = *(int*)A_OUT_PITCH;
    if (g_hi && src && line < FH_MAX) {
        __try {
            if (line == 0) {
                size_t need;
                flush_back();                              /* 前の画面が途中で終わっていたら、その分を先に写す */
                memset(f_real, 0, sizeof f_real);
                g_surf0 = before;
                need = pitch > 0 ? (size_t)pitch * (total ? total : 200) * 4 + (size_t)pitch * 16 : 0;
                if (pitch > 0 && (need > g_back_sz || pitch != g_back_pitch)) {
                    if (g_back) VirtualFree(g_back, 0, MEM_RELEASE);
                    g_back = (uint8_t*)VirtualAlloc(NULL, need, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
                    g_back_sz = g_back ? need : 0; g_back_pitch = pitch;
                    dbg("hires: back buffer %u bytes (pitch %d)\n", (unsigned)g_back_sz, pitch);
                }
            }
            if (before) bb = back_of(before, pitch);
        } __except (EXCEPTION_EXECUTE_HANDLER) { bb = NULL; }
    }
    if (bb) {
        *(uint8_t**)A_OUT_WRITE = bb;
        (*(DrawLine_t*)A_RENDER_LINE)(src);
        after = *(uint8_t**)A_OUT_WRITE;
        *(uint8_t**)A_OUT_WRITE = before + (after - bb);   /* 表の書き出し位置も同じだけ進める */
        after = bb + (after - bb);
    } else {
        (*(DrawLine_t*)A_RENDER_LINE)(src);
        after = *(uint8_t**)A_OUT_WRITE;
    }
    if (!g_hi || !src || line >= FH_MAX) { if (bb) flush_line(bb, before, after); return; }
    __try {
        int gy, sw = *(int*)(A_SRC_W - 8), x;
        uint8_t *wbefore = bb ? bb : before;               /* 書いた所（裏があれば裏） */
        if (line == 0) {
            int sh = *(int*)A_SRC_W, bpp = *(int*)(A_SRC_W + 4);
            uint32_t key = (uint32_t)sw * 7919u ^ (uint32_t)sh * 31u ^ total * 131u ^ (uint32_t)bpp ^ ((uint32_t)*(uint16_t*)(A_SRC_W + 8) << 20);
            memset(f_out, 0, sizeof f_out); memset(f_rows, 0, sizeof f_rows);
            if (key != g_mode_key) {
                g_mode_key = key;
                g_sx = sw % 320 == 0 && sw / 320 >= 1 && sw / 320 <= 2 ? sw / 320 : 1;
                g_sy = total % 200 == 0 && total / 200 >= 1 && total / 200 <= 2 ? total / 200 : 1;
                f_W = sw / g_sx; f_H = (int)total / g_sy;
                if (f_W > FW_MAX) f_W = FW_MAX;
                if (f_H > FH_MAX || f_H < 1) f_H = 200;
                o_unit = 0; o_tries = 0; pl_n = 0;
                dbg("hires: mode src %dx%d bpp %d dbl %04x lines %u -> game %dx%d (x%d y%d)\n", sw, sh, bpp, *(uint16_t*)(A_SRC_W + 8), total, f_W, f_H, g_sx, g_sy);
            }
        }
        if (total < 64 || total > FH_MAX) { if (bb) flush_line(bb, before, after); return; }
        gy = (int)line / g_sy;
        if (gy >= f_H) { if (bb) flush_line(bb, before, after); return; }
        if ((int)line % g_sy == 0) {
            if (g_sx == 1) memcpy(f_src[gy], src, f_W);
            else for (x = 0; x < f_W; x++) f_src[gy][x] = src[x * g_sx];
        }
        if (bb && !(pitch > 0 && after > wbefore)) flush_line(bb, before, after);
        if (pitch > 0 && after > wbefore && wbefore) {
            int n = (int)((after - wbefore) / pitch);
            if (n < 1 || n > 8) { if (bb) flush_line(bb, before, after); }
            else {
                if (!f_out[gy]) { f_out[gy] = wbefore; f_real[gy] = bb ? before : NULL; }
                else if (bb && f_real[gy] && before != f_real[gy] + (wbefore - f_out[gy])) flush_line(bb, before, after);
                f_rows[gy] = (uint8_t)(f_rows[gy] + n);
                o_ky = n * g_sy;
                if (!o_unit && sw <= FW_MAX * 2) {
                    {
                        int size = *(int*)A_SCALE_SIZE, dw = *(uint8_t*)(A_SRC_W + 8), dh = *(uint8_t*)(A_SRC_W + 9);
                        detect_out(src, wbefore, sw, dw && dh ? (size >= 1 && size <= 4 ? size : 1) : dw ? 2 : 1);
                    }
                    if (o_unit > 0) {
                        o_kx = o_kxs * g_sx;
                        dbg("hires: output %d bytes/px, game pixel = %dx%d\n", o_unit, o_kx, o_ky);
                        if (o_kx < 2) { hi_off(); dbg("hires: x1, use 8-dot glyphs\n"); }
                    }
                }
            }
        }
        if (line + 1 >= total && !g_jp_drawn) flush_back();
        if (line + 1 >= total && g_jp_drawn) {
#ifdef JAJP_TEST
            static LARGE_INTEGER fq; static double tsum, tmax; static int tn;
            LARGE_INTEGER t0, t1; double dt;
            QueryPerformanceCounter(&t0);
#endif
            hi_frame_end();
            flush_back();                                  /* 替え終えた画面を表へ */
            *(volatile uint8_t*)A_CLEARCACHE = 1;
#ifdef JAJP_TEST
            QueryPerformanceCounter(&t1);
            if (!fq.QuadPart) QueryPerformanceFrequency(&fq);
            dt = (double)(t1.QuadPart - t0.QuadPart) * 1000.0 / fq.QuadPart; tsum += dt; if (dt > tmax) tmax = dt;
            if (++tn == 512) { dbg("hires: time avg %.3f ms max %.3f ms (%d glyphs, %d colors)\n", tsum / tn, tmax, pl_n, col_n); tsum = tmax = 0; tn = 0; }
#endif
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { flush_back(); hi_off(); dbg("hires: exception, disabled\n"); }
}

/* .text の call [RENDER_DrawLine] を全部 my_drawline の呼び出しにする */
static int hi_install(void)
{
    uint8_t *base = (uint8_t*)GetModuleHandleA(NULL);
    IMAGE_NT_HEADERS *nh = (IMAGE_NT_HEADERS*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
    IMAGE_SECTION_HEADER *sh = IMAGE_FIRST_SECTION(nh);
    uint8_t pat[6] = {0xff, 0x15};
    int i, n = 0;
    uint32_t a = A_RENDER_LINE;
    if (!g_shino || !g_code) return 0;
    memcpy(pat + 2, &a, 4);
    uint8_t *hit[8];
    for (i = 0; i < nh->FileHeader.NumberOfSections; i++, sh++) {
        uint8_t *p, *e;
        if (!(sh->Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        p = base + sh->VirtualAddress; e = p + sh->Misc.VirtualSize - 6;
        for (; p < e; p++)
            if (p[0] == 0xff && p[1] == 0x15 && !memcmp(p, pat, 6)) { if (n < 8) hit[n] = p; n++; }
    }
    dbg("hires: found %d draw-line calls\n", n);
    if (n < 1 || n > 4) return 0;
    for (i = 0; i < n; i++) {
            uint8_t *p = hit[i];
            {
                DWORD old;
                VirtualProtect(p, 6, PAGE_EXECUTE_READWRITE, &old);
                p[0] = 0xe8; *(uint32_t*)(p + 1) = (uint32_t)(uintptr_t)my_drawline - ((uint32_t)(uintptr_t)p + 5); p[5] = 0x90;
                VirtualProtect(p, 6, old, &old);
                FlushInstructionCache(GetCurrentProcess(), p, 6);
            }
    }
    ht_build();
    return 1;
}
