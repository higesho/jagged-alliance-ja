/*
 * ジャグド・アライアンス（GOG 版 DOS/CD、DOSBox 0.74-2.1）日本語化パッチ: 実行時の部分。
 * DOSBox.exe に winmm.dll の代理として読み込まれる。
 *  - fopen("JA.EXE") を %LOCALAPPDATA%\JADG_JP の手を入れた写しへ向ける（データ部を広げ、入口で DLL を呼ぶ）。
 *  - 入口のコールバックで、訳文をデータ部の広げた所へ書き、英文を指す参照（LE の fixup の場所）を訳へ付け替える。
 *    文字の処理を置き換える: 0x358d0 文字列を描く、0x35880 文字列の幅、0x36184 折り返しの単語の切り出し、
 *    0x36530 単語の間に空白を入れるかの判定（日本語の続きには入れない）。
 *  - EDT（台詞・字幕・品物・経歴）は訳を入れた写しへ向ける。
 * 日本語は独自の 2 バイト: 1 バイト目 0xC0-0xFE、2 バイト目 0xA1-0xFE（字の番号 = (b1-0xC0)*94 + b2-0xA1）。
 * 表示の直前に、英語の名前（傭兵のあだ名・氏名、品物名など）を日本語に置き換える（辞書 'D' と語 'N'）。
 */
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "resource.h"

void proxy_init(void);

/* ---------------------------------------------------------------- 記録 */
static char g_dir[MAX_PATH];
static int g_logon;
#ifndef JAJP_TEST
#define dbg(...) ((void)0)
#else
static FILE *g_log;
static void dbg(const char *fmt, ...)
{
    va_list ap;
    if (!g_logon) return;
    if (!g_log) {
        char p[MAX_PATH];
        wsprintfA(p, "%s\\log.txt", g_dir);
        g_log = fopen(p, "a");
        if (!g_log) return;
    }
    va_start(ap, fmt);
    vfprintf(g_log, fmt, ap);
    va_end(ap);
    fflush(g_log);
}
#endif

/* ------------------------------------------------- DOSBox の内部 */
static uint32_t g_dbx, g_dbx_code;   /* Steam 0.74-3 = 0, GOG 0.74-2.1 = +0xe000 / -0x10, SVN = +0x3b000 / +0xbc0 */
#define A_CB_HANDLERS (0x74d460u + g_dbx)
#define A_CB_ILLEGAL (0x415e40u + g_dbx_code)
#define A_REGS (0x74d1e0u + g_dbx)
#define A_SEGPHYS (0x74d110u + g_dbx)
#define A_TLB_READ (0x74d6d0u + g_dbx)
#define A_TLB_WRITE (0xb4d6d0u + g_dbx)
#define A_TLB_RH (0xf4d6d0u + g_dbx)
#define A_TLB_WH (0x134d6d0u + g_dbx)

typedef uint32_t (__cdecl *ph_rb)(void *self, uint32_t a);
typedef void (__cdecl *ph_wb)(void *self, uint32_t a, uint32_t v);

static int verify_dosbox(void)
{
    static const struct { uint32_t s1, s2, s3, dbx, dcode; } builds[] = {
        {0x415e66u, 0x41897fu, 0x4351ccu, 0u, 0u},
        {0x415e56u, 0x41896fu, 0x4351bcu, 0xe000u, 0xfffffff0u},
        {0x416a26u, 0x41965fu, 0x431da2u, 0x3b000u, 0xbc0u},
    };
    HMODULE h = GetModuleHandleA(NULL);
    int i;
    if ((uintptr_t)h != 0x400000) return 0;
    for (i = 0; i < 3; i++) {
        uint32_t cb = 0x74d460u + builds[i].dbx, ill = 0x415e40u + builds[i].dcode;
        uint32_t tlb = 0x74d6d0u + builds[i].dbx, regs = 0x74d1e0u + builds[i].dbx;
        uint8_t s1[11] = {0x81, 0x3c, 0x85}, s2[7] = {0x8b, 0x04, 0x95}, s3[6] = {0x66, 0xa3};
        memcpy(s1 + 3, &cb, 4); memcpy(s1 + 7, &ill, 4);
        memcpy(s2 + 3, &tlb, 4);
        memcpy(s3 + 2, &regs, 4);
        if (IsBadReadPtr((void*)(uintptr_t)builds[i].s1, 11) || IsBadReadPtr((void*)(uintptr_t)builds[i].s2, 7) ||
            IsBadReadPtr((void*)(uintptr_t)builds[i].s3, 6)) continue;
        if (memcmp((void*)(uintptr_t)builds[i].s1, s1, 11) || memcmp((void*)(uintptr_t)builds[i].s2, s2, 7) ||
            memcmp((void*)(uintptr_t)builds[i].s3, s3, 6)) continue;
        g_dbx = builds[i].dbx; g_dbx_code = builds[i].dcode;
        return 1;
    }
    return 0;
}

static __inline uint8_t rb(uint32_t a)
{
    uint8_t *p = ((uint8_t**)A_TLB_READ)[a >> 12];
    void *h;
    if (p) return p[a];
    h = ((void**)A_TLB_RH)[a >> 12];
    return (uint8_t)((ph_rb)((*(void***)h)[2]))(h, a);
}
static __inline void wb(uint32_t a, uint8_t v)
{
    uint8_t *p = ((uint8_t**)A_TLB_WRITE)[a >> 12];
    void *h;
    if (p) { p[a] = v; return; }
    h = ((void**)A_TLB_WH)[a >> 12];
    ((ph_wb)((*(void***)h)[5]))(h, a, v);
}
static __inline uint16_t rw(uint32_t a) { return (uint16_t)(rb(a) | (rb(a + 1) << 8)); }
static __inline uint32_t rd(uint32_t a) { return rb(a) | (rb(a + 1) << 8) | (rb(a + 2) << 16) | ((uint32_t)rb(a + 3) << 24); }
static __inline void wd(uint32_t a, uint32_t v) { wb(a, (uint8_t)v); wb(a + 1, (uint8_t)(v >> 8)); wb(a + 2, (uint8_t)(v >> 16)); wb(a + 3, (uint8_t)(v >> 24)); }
#define REG32(i) (((uint32_t*)A_REGS)[i])
#define R_EAX REG32(0)
#define R_ECX REG32(1)
#define R_EDX REG32(2)
#define R_EBX REG32(3)
#define R_ESP REG32(4)
#define R_EBP REG32(5)
#define R_ESI REG32(6)
#define R_EDI REG32(7)
#define R_EIP REG32(8)
#define PHYS_CS (((uint32_t*)A_SEGPHYS)[1])
#define PHYS_SS (((uint32_t*)A_SEGPHYS)[2])
#define PHYS_DS (((uint32_t*)A_SEGPHYS)[3])
#define STK(off) (PHYS_SS + R_ESP + (off))
#define DSP(p) (PHYS_DS + (uint32_t)(p))       /* データのポインタの線形番地 */

/* ------------------------------------------------------- 埋め込みのデータ */
#pragma pack(push, 1)
typedef struct { char magic[4]; uint32_t version; uint32_t nsect; } blob_hdr;
typedef struct { uint32_t type; uint32_t len; } sect_hdr;
#pragma pack(pop)

static const uint8_t *g_blob;
static uint32_t g_blob_len, g_blob_crc;
static const uint8_t *g_sect_s; static uint32_t g_sect_s_len;   /* 訳文 */
static const uint8_t *g_small, *g_big; static int g_nglyph;     /* 8x8（8 バイト）と 8x12（12 バイト） */
static const uint8_t *g_gflags;                                  /* 1 = 行頭に置かない, 2 = 行末に置かない */
static int g_cb_base = 0x70;
static int g_adv[3] = {8, 8, 9};                                 /* 日本語 1 字の送り（字体 0, 1, 2）。東雲を重ねるときは 6 */
static int g_lo_adv[3] = {8, 8, 9};
#define NIMGCOL 32
static uint8_t g_imgcol[NIMGCOL];         /* 絵の中の目印の色 */
static int g_nimgcol;
static const uint8_t *g_shino, *g_code;                          /* 東雲 12（n*24）と目印（n*6） */
static int g_gy[3] = {0, 0, 0};                                  /* 日本語の字の縦のずらし */
static uint32_t g_pool_off;                                      /* 訳文の置き場（データ部のオフセット） */
static const uint32_t *g_dict; static uint32_t g_ndict; static const uint8_t *g_dict_pool;   /* 文全体の置き換え */
static const uint32_t *g_word; static uint32_t g_nword; static const uint8_t *g_word_pool;   /* 語の置き換え */
static const uint8_t *g_lens; static uint32_t g_nlens;                                       /* 語の長さ（長い順） */
static int g_enabled;

static uint32_t crc32(const uint8_t *p, uint32_t n)
{
    uint32_t c = 0xffffffffu, k;
    while (n--) {
        c ^= *p++;
        for (k = 0; k < 8; k++) c = (c >> 1) ^ (0xedb88320u & (0u - (c & 1)));
    }
    return ~c;
}
static uint32_t fnv(const uint8_t *p, int n)
{
    uint32_t h = 2166136261u;
    while (n-- > 0) { h ^= *p++; h *= 16777619u; }
    return h;
}

static const uint8_t *g_raws;   /* 直に描く字の並び */
static uint32_t g_nraw;

static int load_blob(HMODULE self)
{
    HRSRC r = FindResourceA(self, MAKEINTRESOURCEA(IDR_PATCH), (LPCSTR)RT_RCDATA);
    HGLOBAL g;
    const blob_hdr *h;
    const uint8_t *p;
    uint32_t i;
    if (!r) return 0;
    g = LoadResource(self, r);
    g_blob = (const uint8_t*)LockResource(g);
    g_blob_len = SizeofResource(self, r);
    if (!g_blob || g_blob_len < sizeof(blob_hdr)) return 0;
    h = (const blob_hdr*)g_blob;
    if (memcmp(h->magic, "JAJP", 4)) return 0;
    g_blob_crc = crc32(g_blob, g_blob_len);
    p = g_blob + sizeof(blob_hdr);
    for (i = 0; i < h->nsect; i++) {
        const sect_hdr *s = (const sect_hdr*)p;
        const uint8_t *d = p + sizeof(sect_hdr);
        if (s->type == 'F') {         /* u32 n; n*8 美咲; n*24 k8x12（12 行 x 2 バイト）; n 旗 */
            g_nglyph = (int)*(const uint32_t*)d;
            g_small = d + 4;
            g_big = g_small + g_nglyph * 8;
            g_gflags = g_big + g_nglyph * 24;
            if (s->len >= 4 + (uint32_t)g_nglyph * (8 + 24 + 1 + 24 + 6)) { g_shino = g_gflags + g_nglyph; g_code = g_shino + g_nglyph * 24; }
        } else if (s->type == 'P') {
            const uint32_t *v = (const uint32_t*)d;
            g_cb_base = (int)v[0]; g_logon = (int)v[1];
            g_adv[0] = g_lo_adv[0] = (int)v[2]; g_adv[1] = g_lo_adv[1] = (int)v[3]; g_adv[2] = g_lo_adv[2] = (int)v[4];
            g_gy[0] = (int)v[5]; g_gy[1] = (int)v[6]; g_gy[2] = (int)v[7];
            g_pool_off = v[8];
        } else if (s->type == 'S') {
            g_sect_s = d; g_sect_s_len = s->len;
        } else if (s->type == 'C') {    /* u32 n; n 色（絵の中の目印の色。いつも探す） */
            uint32_t n = *(const uint32_t*)d, q;
            for (q = 0; q < n && q < NIMGCOL; q++) g_imgcol[g_nimgcol++] = d[4 + q];
        } else if (s->type == 'R') {   /* u32 n; n 個の NUL で終わる生の字の並び（点の字で直に描く） */
            g_nraw = *(const uint32_t*)d; g_raws = d + 4;
        } else if (s->type == 'L') {
            g_nlens = *(const uint32_t*)d; g_lens = d + 4;
        } else if (s->type == 'D' || s->type == 'N') {   /* u32 n; n*{u32 fnv, u32 off} (fnv の順); 訳の pool */
            uint32_t n = *(const uint32_t*)d;
            if (s->type == 'D') { g_ndict = n; g_dict = (const uint32_t*)(d + 4); g_dict_pool = d + 4 + n * 8; }
            else { g_nword = n; g_word = (const uint32_t*)(d + 4); g_word_pool = d + 4 + n * 8; }
        }
        p = d + s->len;
    }
    return g_small && g_sect_s;
}

static const uint8_t *find_sect(uint32_t type, const char *name, uint32_t *len)
{
    const blob_hdr *h = (const blob_hdr*)g_blob;
    const uint8_t *p = g_blob + sizeof(blob_hdr);
    uint32_t i;
    for (i = 0; i < h->nsect; i++) {
        const sect_hdr *s = (const sect_hdr*)p;
        const uint8_t *d = p + sizeof(sect_hdr);
        if (s->type == type && !_stricmp((const char*)d, name)) {
            *len = s->len - 16;
            return d + 16;
        }
        p = d + s->len;
    }
    return NULL;
}

static const uint8_t *lookup(const uint32_t *tab, uint32_t n, const uint8_t *pool, uint32_t h)
{
    uint32_t lo = 0, hi = n;
    while (lo < hi) {
        uint32_t mid = (lo + hi) / 2;
        if (tab[mid * 2] < h) lo = mid + 1; else hi = mid;
    }
    if (lo < n && tab[lo * 2] == h) return pool + tab[lo * 2 + 1];
    return NULL;
}

/* ------------------------------------------------------------ ゲームの番地（オブジェクト内のオフセット） */
#define O1_ENTRY      0x80910u     /* VA 0x90910  sti; and esp,-4（写しでは入口のコールバック） */
#define O1_DRAW       0x34520u     /* VA 0x44520  文字列を描く（eax 文字列, edx 画面, ebx 幅, ecx x; y, 揃え(0左 1中 2右), 色, 影, 字体, 地 ; ret 18h） */
#define O1_WIDTH      0x344d4u     /* VA 0x444d4  文字列の幅（eax 文字列, dl 字体） */
#define O1_WORD       0x34b68u     /* VA 0x44b68  折り返しの単語（eax &位置, edx 文字列, ebx 出力, cl 字体; 復号の旗, 空白を飛ばす旗 ; ret 8） */
#define O1_WORD_RET   0x34f3du     /* VA 0x44f3d  単語の呼び出しの戻り先（折り返し 0x44cf8 の中） */
#define O1_SPACE      0x3508eu     /* VA 0x4508e  cmp byte [esp+1D0h],0 / je 45108h（単語の前に空白を足す） */
#define O1_SPACE_SKIP 0x35108u
#define O1_SPACE_ADD  0x35098u
#define O1_WRAP       0x34cf8u     /* VA 0x44cf8  折り返して描く（eax 文字列）。入口で文全体を訳に替える */
#define O1_WRAP_BODY  0x34d01u
#define O1_REF        0x37ba5u     /* VA 0x47ba5  mov ecx, offset "JA_small.fnt"（データ 0x8018） */
#define O2_REF_TARGET 0x8018u
#define O2_FONTPTR    0x22988cu    /* 字体ごとの絵の帯のポインタ（u32 x3） */
#define O2_FONTTAB    0x8040u      /* 字体ごとに 131 字 x {u16 位置, u8 幅, u8}、字体の間は 0x20c */
#define FT_STRIDE     0x20c
#define FT_ENT        4
#define O2_FONTDIM    0x8664u      /* 字体ごとに {u16 帯の幅, u16 高さ} */
#define O2_SCREEN     0x5644u      /* 画面のバッファのポインタ（描く関数が y をはみ出させない相手） */

static uint32_t g_o1, g_o2;        /* コードとデータのオブジェクトの線形番地 */
static uint32_t g_o2ptr;           /* プログラムのポインタから見たデータ部の先頭 */
#define L1(o) (g_o1 + (o))
#define L2(o) (g_o2 + (o))

static int cbno(int i) { return g_cb_base + i; }
static int patch_code(uint32_t off, const uint8_t *orig, int n, const uint8_t *rep, int m)
{
    int k;
    for (k = 0; k < n; k++) if (rb(L1(off) + k) != orig[k]) { dbg("code mismatch at %x\n", off); return 0; }
    for (k = 0; k < m; k++) wb(L1(off) + k, rep[k]);
    return 1;
}
static void cbop(uint8_t *b, int i) { b[0] = 0xfe; b[1] = 0x38; b[2] = (uint8_t)cbno(i); b[3] = (uint8_t)(cbno(i) >> 8); }

/* ------------------------------------------------------------ 文字 */
#define IS_LEAD(c) ((c) >= 0xc0 && (c) <= 0xfe)
#define IS_TRAIL(c) ((c) >= 0xa1 && (c) <= 0xfe)
static int gnum(uint8_t l, uint8_t t)
{
    int g;
    if (!IS_LEAD(l) || !IS_TRAIL(t)) return -1;
    g = (l - 0xc0) * 94 + (t - 0xa1);
    return g < g_nglyph ? g : -1;
}
static int font_aw(int font, uint8_t c)          /* ゲームの字の幅 */
{
    if (c < 0x20 || c >= 0xa3 || font < 0 || font > 2) return 0;
    return rb(L2(O2_FONTTAB) + font * FT_STRIDE + (c - 0x20) * FT_ENT + 2);
}

#define TXT_MAX 1024
/* 表示の直前の置き換え: 文全体（末尾の空白は除いて照合）→ 辞書 'D'。英字の語 → 'N'（名前など） */
static int is_wordch(uint8_t c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '\'' || c == '-'; }
static int xform(const uint8_t *in, int n, uint8_t *out)
{
    int i = 0, o = 0, e = n;
    const uint8_t *r;
    while (e > 0 && in[e - 1] == ' ') e--;
    if (g_ndict && e > 0 && (r = lookup(g_dict, g_ndict, g_dict_pool, fnv(in, e))) != NULL) {
        int k = (int)strlen((const char*)r);
        if (k > TXT_MAX - 1) k = TXT_MAX - 1;
        memcpy(out, r, k); out[k] = 0;
        return k;
    }
    while (i < n && o < TXT_MAX - 1) {
        uint8_t c = in[i];
        if (g_nword && ((c >= 'A' && c <= 'Z') || c == '"') && (i == 0 || !is_wordch(in[i - 1]))) {
            uint32_t k;
            const uint8_t *br = NULL;
            int best = 0;
            for (k = 0; k < g_nlens; k++) {          /* 長い順 */
                int L = g_lens[k], e = i + L;
                if (e > n) continue;
                if (e < n && is_wordch(in[e]) && is_wordch(in[e - 1])) continue;
                if ((r = lookup(g_word, g_nword, g_word_pool, fnv(in + i, L))) != NULL) { br = r; best = L; break; }
            }
            if (br) {
                int m = (int)strlen((const char*)br);
                if (o + m > TXT_MAX - 1) m = TXT_MAX - 1 - o;
                memcpy(out + o, br, m); o += m; i += best;
                continue;
            }
            if (c != '"') { while (i < n && is_wordch(in[i]) && o < TXT_MAX - 1) out[o++] = in[i++]; continue; }
        }
        out[o++] = c; i++;
    }
    out[o] = 0;
    return o;
}
static int read_str(uint32_t a, uint8_t *buf)
{
    int n = 0;
    while (n < TXT_MAX - 1) { uint8_t c = rb(a + n); if (!c) break; buf[n++] = c; }
    buf[n] = 0;
    return n;
}

static int text_width(const uint8_t *s, int font)
{
    int w = 0;
    while (*s) {
        if (IS_LEAD(s[0]) && gnum(s[0], s[1]) >= 0) { w += g_adv[font > 2 ? 2 : font]; s += 2; continue; }
        w += font_aw(font, *s);
        s++;
    }
    return w;
}

#ifdef JAJP_TEST
/* 試験版: 描いた文字列を drawn.txt に書く（JAJP_DRAWN=1） */
static FILE *g_drawn;
static void log_drawn(const uint8_t *s0, int font, int x, int y, int fg, int sh, int bg)
{
    static char last[TXT_MAX];
    char s[TXT_MAX + 64];
    wsprintfA(s, "%d,%d fg%d sh%d bg%d	%s", x, y, fg, sh, bg, s0);
    if (!g_drawn) {
        char p[MAX_PATH];
        if (!GetEnvironmentVariableA("JAJP_DRAWN", p, 4)) return;
        wsprintfA(p, "%s\\drawn.txt", g_dir);
        g_drawn = fopen(p, "ab");
        if (!g_drawn) return;
    }
    if (!strcmp(last, (const char*)s)) return;
    strncpy(last, (const char*)s, TXT_MAX - 1);
    fprintf(g_drawn, "%d\t%s\n", font, s);
    fflush(g_drawn);
}
#else
#define log_drawn(s, f, x, y, fg, sh, bg) ((void)0)
#endif

#include "hires.inc"

/* 日本語の字を 1 つ描く（右に 1 ドットの影）。big = k8x12 */
static void draw_jp(uint32_t buf, int pitch, int x, int y, int gn, int font, int clipw, uint8_t fg, uint8_t sh, int bg)
{
    int big = font == 2, rows = big ? 12 : 8, cols = 8, r, c;
    int cellh = rw(L2(O2_FONTDIM) + font * 4 + 2);
    if (bg >= 0) {
        for (r = 0; r < cellh; r++)
            for (c = 0; c < clipw; c++) wb(buf + (y + r) * pitch + x + c, (uint8_t)bg);
    }
    y += g_gy[font];
    for (r = 0; r < rows; r++) {
        uint32_t bits;
        if (big) bits = (g_big[gn * 24 + r * 2] << 8) | g_big[gn * 24 + r * 2 + 1];
        else bits = g_small[gn * 8 + r] << 8;
        for (c = 0; c < cols + 1 && c < clipw; c++) {
            int on = c < cols && ((bits >> (15 - c)) & 1);
            int lon = c > 0 && ((bits >> (16 - c)) & 1);
            if (on) { if (fg) wb(buf + (y + r) * pitch + x + c, fg); }
            else if (lon && sh) wb(buf + (y + r) * pitch + x + c, sh);
        }
    }
}

static int g_direct, g_adv_save;   /* 直に点の字で描く文字列か・その間の送りの控え */

/* CB 1: 文字列を描く（関数ごと置き換え） */
static uint32_t __cdecl cb_draw(void)
{
    static uint8_t raw[TXT_MAX], s[TXT_MAX];
    uint32_t ret = rd(STK(0));
    uint32_t str = R_EAX, buf = DSP(R_EDX), R_EDX_SAVED = R_EDX;
    int pitch = (int)R_EBX, x = (int)R_ECX;
    int y = (int)rd(STK(4));
    int align = rb(STK(8));
    uint8_t fg = rb(STK(12)), sh = rb(STK(16));
    int font = rb(STK(20));
    int bgv = (int)rd(STK(24)), bg = bgv == 300 ? -1 : (bgv & 0xff);
    int n, i;
    uint32_t fptr;
    int stride, h;
    R_EIP = ret; R_ESP += 4 + 0x18;
    if (font > 2) return 0;
    n = read_str(DSP(str), raw);
    {   /* 網目で暗くなるボタンの字（戦場の上の帯・エディタの右の列）: 目印でなく点の字で直に描く */
        const uint8_t *q = g_raws;
        uint32_t k;
        g_direct = 0;
        if (g_hi && q) for (k = 0; k < g_nraw; k++) {
            if (!strcmp((const char*)raw, (const char*)q)) { g_direct = 1; break; }
            q += strlen((const char*)q) + 1;
        }
    }
    if (g_direct) { g_adv_save = g_adv[font]; g_adv[font] = g_lo_adv[font]; }
    n = xform(raw, n, s);
    stride = rw(L2(O2_FONTDIM) + font * 4);
    h = rw(L2(O2_FONTDIM) + font * 4 + 2);
    {   /* 元の関数と同じ: 揃え、x を画面の中に、字体 0 は 1 つ上、画面なら下にはみ出さない */
        int w = text_width(s, font);
        if (align == 1) x -= w / 2;
        else if (align == 2) x -= w;
        if (x < 0) x = 0;
        else if ((unsigned)(x + w) >= (unsigned)(pitch - 1)) x = pitch - 1 - w;
        if (x < 0) x = 0;
        if (font == 0) y--;
        if (R_EDX_SAVED == rd(L2(O2_SCREEN)) && y + h >= 0xc7) y = 0xc7 - h;
        else if (y < 0) y = 0;
    }
    log_drawn(s, font, x, y, fg, sh, bg);
    fptr = DSP(rd(L2(O2_FONTPTR) + font * 4));
    buf += y * pitch;
    for (i = 0; i < n && s[i]; ) {
        uint8_t c = s[i];
        int g = IS_LEAD(c) ? gnum(c, s[i + 1]) : -1;
        int w;
        if (g >= 0) {
            w = g_adv[font];
            if (x + w > pitch) w = pitch - x;
            if (w > 0) {
                if (g_hi && !g_direct) draw_marker(buf, pitch, x, 0, g, font, w, fg, sh, bg >= 0 ? bg : -1);
                else draw_jp(buf, pitch, x, 0, g, font, w, fg, g_direct ? 0 : sh, bg >= 0 ? bg : -1);
            }
            i += 2;
        } else {
            int off, r, cc;
            if (c < 0x20 || c >= 0xa3) break;     /* 元の関数もここで止まる */
            off = rw(L2(O2_FONTTAB) + font * FT_STRIDE + (c - 0x20) * FT_ENT);
            w = rb(L2(O2_FONTTAB) + font * FT_STRIDE + (c - 0x20) * FT_ENT + 2);
            if (x + w > pitch) w = pitch - x;
            for (r = 0; r < h; r++)
                for (cc = 0; cc < w; cc++) {
                    uint8_t p = rb(fptr + r * stride + off + cc), v;
                    /* 地の色（bg が 300 でなければ）は影の有無にかかわらず塗る（入力欄の字送りの印は bg 付きの空白） */
                    if (p == 0) { if (bg < 0) continue; v = (uint8_t)bg; }
                    else if (p == 0xff) v = fg;
                    else if (p == 0xfe) { if (sh) v = sh; else if (bg >= 0) v = (uint8_t)bg; else continue; }
                    else v = p;
                    wb(buf + r * pitch + x + cc, v);
                }
            i++;
        }
        if (w < 0) w = 0;
        x += w;
        if (x > pitch - 1) break;
    }
    if (g_direct) { g_adv[font] = g_adv_save; g_direct = 0; }
    return 0;
}

/* CB 2: 文字列の幅 */
static uint32_t __cdecl cb_width(void)
{
    static uint8_t raw[TXT_MAX], s[TXT_MAX];
    int n = read_str(DSP(R_EAX), raw);
    int font = (int)(R_EDX & 0xff);
    n = xform(raw, n, s);
    R_EAX = (uint32_t)text_width(s, font > 2 ? 2 : font);
    R_EDX = (uint32_t)n;
    R_EIP = rd(STK(0)); R_ESP += 4;
    return 0;
}

/* CB 3: 折り返しの単語を 1 つ切り出す（関数ごと置き換え）。
   日本語は 1 字ずつ（行頭禁則の字と、行末禁則の字の次の字はくっつける）。英字は空白か日本語まで。
   前の単語との間に空白がない（日本語の続き）ときは g_glued を立て、CB 4 が空白を入れないようにする */
static int g_glued;
static uint8_t g_wsrc[TXT_MAX + 4];
static int g_wsrc_n;
static uint32_t g_wsrc_a;
static uint32_t __cdecl cb_word(void)
{
    uint32_t ret = rd(STK(0));
    int flag = rb(STK(4)), skip = rb(STK(8));
    uint32_t pa = DSP(R_EAX), str = DSP(R_EDX), out = DSP(R_EBX);
    int font = (int)(R_ECX & 0xff);
    int pos = (int)rd(pa), start, i, o = 0, w = 0;
    uint8_t dec[TXT_MAX + 4];
    int n;
    R_EIP = ret; R_ESP += 12;
    if (font > 2) font = 2;
    /* 文字列を読んで復号（0x20 と 0 はそのまま、ほかは -1） */
    n = 0;
    while (n < TXT_MAX) {
        uint8_t c = rb(str + n);
        dec[n] = c;
        if (!c) break;
        if (flag && c != 0x20) dec[n] = (uint8_t)(c - 1);
        n++;
    }
    dec[n] = 0; dec[n + 1] = 0;
    if (pos > n) pos = n;
    if (skip) while (pos < n && dec[pos] == 0x20) pos++;
    else {                                                  /* 空白を飛ばさないとき: 前の空白も単語に含める（元の関数と同じ） */
        while (pos < n && dec[pos] == 0x20 && o < 170) { wb(out + o++, 0x20); w += font_aw(font, 0x20); pos++; }
    }
    start = pos;
    g_glued = start > 0 && dec[start - 1] != 0x20 && dec[start] != 0;
    i = start;
    if (dec[i] == 0xb1) {                                   /* 段落の区切り: 単独の単語（前の空白は捨てる） */
        o = 0; wb(out + o++, 0xb1); i++; w = 1;
    } else if (dec[i] == 0xb3) {                            /* 色の指定: 0xB3 + 色 */
        o = 0; wb(out + o++, 0xb3); i++; w = 1;
        if (dec[i]) { wb(out + o++, dec[i]); i++; }
    } else if (IS_LEAD(dec[i]) && gnum(dec[i], dec[i + 1]) >= 0) {
        /* 日本語: 1 字 + 続く行頭禁則の字。行末禁則（開き括弧）なら次の字も */
        int more = 1;
        while (more && IS_LEAD(dec[i]) && gnum(dec[i], dec[i + 1]) >= 0) {
            int g = gnum(dec[i], dec[i + 1]);
            wb(out + o++, dec[i]); wb(out + o++, dec[i + 1]); i += 2; w += g_adv[font];
            more = (g_gflags[g] & 2) != 0;                  /* 開き括弧: 次の字までくっつける */
            if (!more && IS_LEAD(dec[i])) {
                int g2 = gnum(dec[i], dec[i + 1]);
                if (g2 >= 0 && (g_gflags[g2] & 1)) more = 1; /* 次が行頭禁則: くっつける */
            }
            if (!more && dec[i] && dec[i] != 0x20 && dec[i] < 0x80 && strchr("!?.,)':;", dec[i])) {
                while (dec[i] && dec[i] != 0x20 && dec[i] < 0x80 && strchr("!?.,)':;\"", dec[i])) { /* 英字の句読点も */
                    wb(out + o++, dec[i]); w += font_aw(font, dec[i]); i++;
                }
            }
        }
    } else {
        /* 英字など: 空白・終わり・日本語・区切り記号まで（元の関数と同じく制御の字で幅を 1 にする） */
        while (dec[i] && dec[i] != 0x20 && o < 170) {
            uint8_t c = dec[i];
            if (IS_LEAD(c) && gnum(c, dec[i + 1]) >= 0) {
                int g = gnum(c, dec[i + 1]);
                if (!(g_gflags[g] & 1)) break;               /* 行頭に置けない字（句読点）は英字にくっつける */
                wb(out + o++, c); wb(out + o++, dec[i + 1]); i += 2; w += g_adv[font];
                continue;
            }
            if (c == 0xb1 || c == 0xb3) { if (i > start) break; }
            wb(out + o++, c);
            if (c == 0xb1 || c == 0xb3 || c < 0x20) w = 1;
            else w += font_aw(font, c);
            i++;
        }
        /* 英語の名前を日本語に（表示の直前の置き換えと同じ辞書） */
        if (g_nword && o > 0) {
            uint8_t tmp[200], x2[TXT_MAX];
            int k, m;
            for (k = 0; k < o && k < 199; k++) tmp[k] = rb(out + k);
            m = xform(tmp, k, x2);
            if (m != k || memcmp(tmp, x2, k)) {
                if (m > 170) m = 170;
                for (k = 0; k < m; k++) wb(out + k, x2[k]);
                o = m;
                x2[m] = 0;
                w = text_width(x2, font);
            }
        }
    }
    wb(out + o, 0);
    wd(pa, (uint32_t)i);
    R_EAX = (uint32_t)w;
    R_ECX = (uint32_t)w;
    /* 呼んだのが折り返しの関数でなければ旗は使わない */
    if (ret != L1(O1_WORD_RET) - PHYS_CS && ret != L1(O1_WORD_RET)) g_glued = 0;
    return 0;
}

/* CB 4: 単語の前に空白を足すか（cmp byte [esp+1D0h],0 / je の置き換え）。日本語の続きには足さない */
static uint32_t __cdecl cb_space(void)
{
    int add = rb(STK(0x1d0));
    if (!add || g_glued) R_EIP = L1(O1_SPACE_SKIP) - PHYS_CS;
    else R_EIP = L1(O1_SPACE_ADD) - PHYS_CS;
    g_glued = 0;
    return 0;
}

/* CB 5: 折り返して描く関数の入口（push esi/edi/ebp; sub esp,1B0h の代わり）。
   文全体が辞書 'D' にあれば、訳を置き場に書いて eax をそこへ向ける（キャンペーンの任務の文など、ファイルから読む文） */
static uint32_t g_scratch;                 /* データ部のオフセット（訳文の置き場の後ろ） */
#define SCRATCH_N 4
#define SCRATCH_SZ 1024
static uint32_t __cdecl cb_wrap(void)
{
    static uint8_t raw[TXT_MAX], out[TXT_MAX];
    static int ring;
    int crypt = rb(STK(0x20));
    if (!crypt && g_ndict && g_scratch && R_EAX) {
        int n = read_str(DSP(R_EAX), raw), e = n;
        const uint8_t *r;
        while (e > 0 && raw[e - 1] == ' ') e--;
        if (e > 0 && (r = lookup(g_dict, g_ndict, g_dict_pool, fnv(raw, e))) != NULL) {
            int k = (int)strlen((const char*)r), j;
            uint32_t off = g_scratch + (uint32_t)(ring++ % SCRATCH_N) * SCRATCH_SZ;
            if (k > SCRATCH_SZ - 1) k = SCRATCH_SZ - 1;
            memcpy(out, r, k);
            for (j = 0; j < k; j++) wb(L2(off) + j, out[j]);
            wb(L2(off) + k, 0);
            R_EAX = g_o2ptr + off;
        }
    }
    R_ESP -= 4; wd(STK(0), R_ESI);
    R_ESP -= 4; wd(STK(0), R_EDI);
    R_ESP -= 4; wd(STK(0), R_EBP);
    R_ESP -= 0x1b0;
    R_EIP = L1(O1_WRAP_BODY) - PHYS_CS;
    return 0;
}

/* ------------------------------------------------------------ 訳文 */
/* 'S': u32 nstr, u32 pool_len, pool[pool_len], then nstr records {u32 pool_off, u32 orig_off, u32 nsite, nsite * u32 site}
        (site: bit 31 = データ部, else コード部; 下位 = オブジェクト内のオフセット), then u32 ninplace, records {u32 off, u32 len, bytes} */
static int apply_strings(void)
{
    const uint8_t *p = g_sect_s, *e = g_sect_s + g_sect_s_len;
    uint32_t nstr = ((const uint32_t*)p)[0], plen = ((const uint32_t*)p)[1], i, k, done = 0, sites = 0, bad = 0;
    const uint8_t *pool = p + 8;
    for (i = 0; i < plen; i++) wb(L2(g_pool_off) + i, pool[i]);
    g_scratch = g_pool_off + ((plen + 15) & ~15u);
    p = pool + ((plen + 3) & ~3u);
    for (i = 0; i < nstr && p + 12 <= e; i++) {
        uint32_t po = ((const uint32_t*)p)[0], oo = ((const uint32_t*)p)[1], ns = ((const uint32_t*)p)[2];
        p += 12;
        for (k = 0; k < ns; k++) {
            uint32_t s = ((const uint32_t*)p)[k];
            uint32_t a = (s & 0x80000000u) ? L2(s & 0x7fffffffu) : L1(s);
            if (rd(a) == g_o2ptr + oo) { wd(a, g_o2ptr + g_pool_off + po); sites++; }
            else { bad++; dbg("site %x: %x != %x\n", s, rd(a), g_o2ptr + oo); }
        }
        p += ns * 4;
        done++;
    }
    if (p + 4 <= e) {
        uint32_t n = *(const uint32_t*)p; p += 4;
        for (i = 0; i < n && p + 8 <= e; i++) {
            uint32_t off = ((const uint32_t*)p)[0], len = ((const uint32_t*)p)[1];
            p += 8;
            for (k = 0; k < len; k++) wb(L2(off) + k, p[k]);
            p += (len + 3) & ~3u;
        }
    }
    dbg("strings: %u relocated (%u sites, %u mismatch)\n", done, sites, bad);
    return 1;
}

/* CB 0: プログラムの開始（sti; and esp,-4 の代わり） */
static uint32_t __cdecl cb_entry(void)
{
    uint32_t entry = PHYS_CS + R_EIP - 4;
    uint8_t b[12];
    g_o1 = entry - O1_ENTRY;
    g_o2ptr = rd(L1(O1_REF)) - O2_REF_TARGET;
    g_o2 = PHYS_DS + g_o2ptr;
    dbg("entry: code at %x, data at %x (ptr %x), cs %x ds %x\n", g_o1, g_o2, g_o2ptr, PHYS_CS, PHYS_DS);
#ifdef JAJP_TEST
    if (!GetEnvironmentVariableA("JAJP_NOENGINE", NULL, 0))
#endif
    {
        static const uint8_t d_orig[] = {0x56, 0x57, 0x55, 0x83, 0xec, 0x24};
        static const uint8_t w_orig[] = {0x53, 0x51, 0x56, 0x57, 0x83, 0xec, 0x04};
        static const uint8_t k_orig[] = {0x56, 0x57, 0x55, 0x83, 0xec, 0x14};
        static const uint8_t s_orig[] = {0x80, 0xbc, 0x24, 0xd0, 0x01, 0x00, 0x00, 0x00, 0x74, 0x70};
        static const uint8_t r_orig[] = {0x56, 0x57, 0x55, 0x81, 0xec, 0xb0, 0x01, 0x00, 0x00};
        cbop(b, 1); patch_code(O1_DRAW, d_orig, 6, b, 4);
        cbop(b, 2); patch_code(O1_WIDTH, w_orig, 7, b, 4);
        cbop(b, 3); patch_code(O1_WORD, k_orig, 6, b, 4);
        cbop(b, 4); memset(b + 4, 0x90, 6); patch_code(O1_SPACE, s_orig, 10, b, 10);
        cbop(b, 5); memset(b + 4, 0x90, 5); patch_code(O1_WRAP, r_orig, 9, b, 9);
    }
#ifdef JAJP_TEST
    if (!GetEnvironmentVariableA("JAJP_NOSTR", NULL, 0))
#endif
        apply_strings();
    REG32(9) |= 0x200;      /* sti */
    R_ESP &= ~3u;
    return 0;
}

#define NCB 6
static int g_cb_installed;
static int install_callbacks(void)
{
    uint32_t *tab = (uint32_t*)A_CB_HANDLERS;
    int b = g_cb_base, i;
    if (g_cb_installed) return 1;
    for (i = 0; i < NCB; i++)
        if (tab[b + i] != A_CB_ILLEGAL) { dbg("callback slot %x busy (%x)\n", b + i, tab[b + i]); return 0; }
    tab[b + 0] = (uint32_t)cb_entry;
    tab[b + 1] = (uint32_t)cb_draw;
    tab[b + 2] = (uint32_t)cb_width;
    tab[b + 3] = (uint32_t)cb_word;
    tab[b + 4] = (uint32_t)cb_space;
    tab[b + 5] = (uint32_t)cb_wrap;
    g_cb_installed = 1;
    dbg("callbacks installed at %x\n", b);
    return 1;
}

/* ----------------------------------------------------- ファイルの組み立て */
typedef FILE *(__cdecl *fopen_t)(const char *, const char *);
static fopen_t real_fopen;

static uint8_t *read_all(const char *path, uint32_t *len)
{
    FILE *f = fopen(path, "rb");      /* 自前の CRT（msvcrt の FILE* を混ぜない） */
    uint8_t *b;
    long n;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
    b = (uint8_t*)malloc(n ? n : 1);
    if (fread(b, 1, n, f) != (size_t)n) { fclose(f); free(b); return NULL; }
    fclose(f);
    *len = (uint32_t)n;
    return b;
}
static int write_all(const char *path, const uint8_t *b, uint32_t n)
{
    char tmp[MAX_PATH];
    FILE *f;
    wsprintfA(tmp, "%s.tmp", path);
    f = fopen(tmp, "wb");
    if (!f) return 0;
    if (fwrite(b, 1, n, f) != n) { fclose(f); return 0; }
    fclose(f);
    DeleteFileA(path);
    return MoveFileA(tmp, path);
}

/* 'X'（プログラム）: u32 元の大きさ, u32 元の crc, 以下 {u32 位置, u32 長さ, バイト列}。
   4 バイトの FE 38 FF FF は入口のコールバック番号にする */
static uint8_t *build_exe(const uint8_t *orig, uint32_t olen, const uint8_t *sec, uint32_t slen, uint32_t *outlen)
{
    uint32_t osz = ((const uint32_t*)sec)[0], ocrc = ((const uint32_t*)sec)[1];
    const uint8_t *p = sec + 8, *e = sec + slen;
    uint8_t *out;
    if (osz != olen || crc32(orig, olen) != ocrc) { dbg("exe mismatch\n"); return NULL; }
    out = (uint8_t*)malloc(olen);
    memcpy(out, orig, olen);
    while (p < e) {
        uint32_t off = ((const uint32_t*)p)[0], n = ((const uint32_t*)p)[1];
        p += 8;
        if (off + n > olen) { free(out); return NULL; }
        memcpy(out + off, p, n);
        if (n == 4 && p[0] == 0xfe && p[1] == 0x38 && p[2] == 0xff && p[3] == 0xff) {
            out[off + 2] = (uint8_t)cbno(0); out[off + 3] = (uint8_t)(cbno(0) >> 8);
        }
        p += (n + 3) & ~3u;
    }
    *outlen = olen;
    return out;
}

/* 'E'（EDT）: u32 元の大きさ, u32 元の crc, u32 区切りの長さ, u32 n, n 個の {u32 位置, u32 欄の長さ, u32 長さ, バイト列（4 に揃える）}。
   欄を 0 で埋めてから訳（暗号化済み）を書く */
static uint8_t *build_edt(const uint8_t *orig, uint32_t olen, const uint8_t *sec, uint32_t slen, uint32_t *outlen)
{
    uint32_t osz = ((const uint32_t*)sec)[0], ocrc = ((const uint32_t*)sec)[1], n = ((const uint32_t*)sec)[3], k;
    const uint8_t *r = sec + 16, *e = sec + slen;
    uint8_t *out;
    if (osz != olen || crc32(orig, olen) != ocrc) { dbg("edt mismatch\n"); return NULL; }
    out = (uint8_t*)malloc(olen);
    memcpy(out, orig, olen);
    for (k = 0; k < n && r + 12 <= e; k++) {
        uint32_t a = ((const uint32_t*)r)[0], fl = ((const uint32_t*)r)[1], m = ((const uint32_t*)r)[2];
        if (a + fl <= olen && m <= fl) { memset(out + a, 0, fl); memcpy(out + a, r + 12, m); }
        r += 12 + ((m + 3) & ~3u);
    }
    *outlen = olen;
    return out;
}

#include "dat.inc"

static const char *base_name(const char *p)
{
    const char *b = p, *q;
    for (q = p; *q; q++) if (*q == '\\' || *q == '/' || *q == ':') b = q + 1;
    return b;
}

static CRITICAL_SECTION g_cs;

static void clean_old(const char *bn)
{
    char pat[MAX_PATH], old[MAX_PATH], cur[16];
    WIN32_FIND_DATAA fd;
    HANDLE fh;
    wsprintfA(pat, "%s\\????????_%s", g_dir, bn);
    wsprintfA(cur, "%08X_", g_blob_crc);
    fh = FindFirstFileA(pat, &fd);
    if (fh == INVALID_HANDLE_VALUE) return;
    do {
        if (_strnicmp(fd.cFileName, cur, 9)) {
            wsprintfA(old, "%s\\%s", g_dir, fd.cFileName);
            DeleteFileA(old);
        }
    } while (FindNextFileA(fh, &fd));
    FindClose(fh);
}

static const char *patched_path(const char *orig_path, char *buf, int *is_exe)
{
    const char *bn = base_name(orig_path);
    uint32_t slen, olen, nlen;
    const uint8_t *sx, *se, *si;
    uint8_t *orig, *out;
    *is_exe = 0;
    if (!g_enabled) return NULL;
    sx = !_stricmp(bn, "DG.EXE") ? find_sect('X', bn, &slen) : NULL;
    se = sx ? NULL : find_sect('E', bn, &slen);
    si = sx || se ? NULL : find_sect('I', bn, &slen);
    /* 絵の目印は拡大して描き直すときだけ（1 倍なら英語の絵のまま） */
    if (si && (!g_hi || *(volatile int*)A_SCALE_SIZE < 2)) si = NULL;
    if (!sx && !se && !si) return NULL;
    if (si) g_jp_drawn = 1;
    *is_exe = sx != NULL;
    wsprintfA(buf, "%s\\%08X_%s", g_dir, g_blob_crc, bn);
    if (GetFileAttributesA(buf) != INVALID_FILE_ATTRIBUTES) return buf;
    clean_old(bn);
    orig = read_all(orig_path, &olen);
    if (!orig) return NULL;
    out = sx ? build_exe(orig, olen, sx, slen, &nlen) : se ? build_edt(orig, olen, se, slen, &nlen) : build_dat(orig, olen, si, slen, &nlen);
    free(orig);
    if (!out) return NULL;
    if (!write_all(buf, out, nlen)) { free(out); return NULL; }
    free(out);
    dbg("built %s\n", buf);
    return buf;
}

static FILE *__cdecl hook_fopen(const char *name, const char *mode)
{
    char buf[MAX_PATH];
    const char *pp;
    FILE *f;
    int ex;
    if (name && g_logon > 1) dbg("fopen %s %s\n", name, mode ? mode : "");
    if (g_hi) force_normal_scaler();
    if (!name || !g_enabled || (mode && strchr(mode, 'w'))) return real_fopen(name, mode);
    EnterCriticalSection(&g_cs);
    pp = patched_path(name, buf, &ex);
    if (pp && ex && !install_callbacks()) pp = NULL;
    LeaveCriticalSection(&g_cs);
    if (pp) {
        f = real_fopen(pp, (mode && strchr(mode, '+')) ? "rb" : mode);
        if (f) { dbg("redirect %s -> %s (%s)\n", name, pp, mode); return f; }
    }
    return real_fopen(name, mode);
}

static int hook_iat(void)
{
    uint8_t *base = (uint8_t*)GetModuleHandleA(NULL);
    IMAGE_DOS_HEADER *dh = (IMAGE_DOS_HEADER*)base;
    IMAGE_NT_HEADERS *nh = (IMAGE_NT_HEADERS*)(base + dh->e_lfanew);
    IMAGE_DATA_DIRECTORY *dd = &nh->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    IMAGE_IMPORT_DESCRIPTOR *id = (IMAGE_IMPORT_DESCRIPTOR*)(base + dd->VirtualAddress);
    int done = 0;
    for (; id->Name; id++) {
        const char *dll = (const char*)(base + id->Name);
        IMAGE_THUNK_DATA *ot, *ft;
        if (_stricmp(dll, "msvcrt.dll")) continue;
        ot = (IMAGE_THUNK_DATA*)(base + (id->OriginalFirstThunk ? id->OriginalFirstThunk : id->FirstThunk));
        ft = (IMAGE_THUNK_DATA*)(base + id->FirstThunk);
        for (; ot->u1.AddressOfData; ot++, ft++) {
            IMAGE_IMPORT_BY_NAME *ibn;
            DWORD old;
            if (ot->u1.Ordinal & IMAGE_ORDINAL_FLAG) continue;
            ibn = (IMAGE_IMPORT_BY_NAME*)(base + ot->u1.AddressOfData);
            if (strcmp((const char*)ibn->Name, "fopen")) continue;
            VirtualProtect(&ft->u1.Function, 4, PAGE_READWRITE, &old);
            ft->u1.Function = (DWORD)(uintptr_t)hook_fopen;
            VirtualProtect(&ft->u1.Function, 4, old, &old);
            done = 1;
        }
    }
    return done;
}

#ifdef JAJP_TEST
/* 試験版: JAJP_TRACE で、ゲームが今どこを動いているかを 1 秒ごとに記録する */
static DWORD WINAPI eip_thread(LPVOID p)
{
    (void)p;
    for (;;) {
        Sleep(1000);
        if (g_o1) dbg("eip %x (obj1 %x) cs %x esp %x\n", R_EIP, PHYS_CS + R_EIP - g_o1, PHYS_CS, R_ESP);
    }
}
#endif

static void init(HMODULE self)
{
    char la[MAX_PATH];
    HMODULE crt;
    InitializeCriticalSection(&g_cs);
#ifdef JAJP_TEST
    if (GetEnvironmentVariableA("JAJP_OFF", la, MAX_PATH)) return;   /* 試験版: 日本語化を止められる */
#endif
    if (!GetEnvironmentVariableA("LOCALAPPDATA", la, MAX_PATH)) return;
    wsprintfA(g_dir, "%s\\JADG_JP", la);
    CreateDirectoryA(g_dir, NULL);
    if (!verify_dosbox()) return;
    if (!load_blob(self)) return;
#ifdef JAJP_TEST
    if (GetEnvironmentVariableA("JAJP_LOG", la, 8)) g_logon = la[0] - '0';
#endif
    crt = GetModuleHandleA("msvcrt.dll");
    if (!crt) return;
    real_fopen = (fopen_t)GetProcAddress(crt, "fopen");
    if (!real_fopen) return;
    if (!hook_iat()) return;
    g_enabled = 1;
#ifdef JAJP_TEST
    if (!GetEnvironmentVariableA("JAJP_NOHI", NULL, 0))
#endif
    if (hi_install()) { g_hi = 1; g_adv[0] = g_adv[1] = g_adv[2] = HI_ADV; }
#ifdef JAJP_TEST
    if (GetEnvironmentVariableA("JAJP_TRACE", NULL, 0)) CreateThread(NULL, 0, eip_thread, NULL, 0, NULL);
#endif
    dbg("Jagged Alliance DG JP patch active, blob %08X, DOSBox +%x\n", g_blob_crc, g_dbx);
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r)
{
    (void)r;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        proxy_init();
        init(h);
    }
    return TRUE;
}
