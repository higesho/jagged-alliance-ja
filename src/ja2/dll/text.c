/* 訳文の差し替え
   - EDT: LoadEncryptedDataFromFile の後で、(ファイル名, 位置) から訳を引いて書き込む
   - exe の文字列: 英文を指すポインタ（表と命令の即値）を訳文に向け替える */
#include "ja2jp.h"
#include <string.h>
#include <stdlib.h>
#include <wchar.h>

static uint32_t fnv1a(const void *p, size_t n)
{
    const uint8_t *b = p; uint32_t h = 2166136261u;
    while (n--) { h ^= *b++; h *= 16777619u; }
    return h;
}

/* ---- EDT ---- */
typedef struct { uint32_t hash, off, str; } EdtEnt;
static const EdtEnt *g_edt; static uint32_t g_nedt; static const uint8_t *g_edtpool;

static uint32_t name_hash(const char *fn)
{
    char b[260]; int i;
    for (i = 0; fn[i] && i < 259; i++) { char c = fn[i]; if (c == '/') c = '\\'; if (c >= 'a' && c <= 'z') c -= 32; b[i] = c; }
    b[i] = 0;
    return fnv1a(b, i);
}

static const wchar_t *edt_find(uint32_t h, uint32_t off)
{
    int lo = 0, hi = (int)g_nedt - 1;
    while (lo <= hi) {
        int m = (lo + hi) / 2; const EdtEnt *e = &g_edt[m];
        if (e->hash == h && e->off == off) return (const wchar_t *)(g_edtpool + e->str);
        if (e->hash < h || (e->hash == h && e->off < off)) lo = m + 1; else hi = m - 1;
    }
    return 0;
}

static uint8_t (__cdecl *o_LoadEDT)(const char *, wchar_t *, uint32_t, uint32_t);
static uint8_t __cdecl h_LoadEDT(const char *fn, wchar_t *dst, uint32_t from, uint32_t amount)
{
    uint8_t r = o_LoadEDT(fn, dst, from, amount);
    if (r && fn && dst && amount >= 4) {
        const wchar_t *t = edt_find(name_hash(fn), from);
        if (t) {
            size_t n = wcslen(t), cap = amount / 2 - 1;
            if (n > cap) { logf_("EDT 長すぎ %s @%u (%u > %u)", fn, from, (unsigned)n, (unsigned)cap); n = cap; }
            memcpy(dst, t, n * 2); dst[n] = 0;
        }
#ifdef JA2JP_TEST
        else if (g_test > 1) logf_("EDT 訳なし %s @%u", fn, from);
#endif
    }
    return r;
}

/* ---- 手作りの読み込み（品名・A.I.M. の紹介など）: FileOpen/FileSeek/FileRead を見張り、
   EDT の欄の先頭から読まれたら、訳を暗号化（33 以上を +1）して渡す ---- */
#define A_FILEOPEN  0x469ff0u   /* HWFILE FileOpen(STR name, UINT32 access, BOOLEAN del) */
#define A_FILECLOSE 0x46a150u   /* void FileClose(HWFILE) */
#define A_FILEREAD  0x46a1e0u   /* BOOLEAN FileRead(HWFILE, PTR, UINT32, UINT32 *) */
#define A_FILESEEK  0x46a440u   /* BOOLEAN FileSeek(HWFILE, UINT32, UINT8 how) */
typedef struct { uint32_t h, hash, pos, ok; } Track;
static Track g_tr[32];
static uint32_t (__cdecl *o_FileOpen)(const char *, uint32_t, uint8_t);
static void (__cdecl *o_FileClose)(uint32_t);
static uint8_t (__cdecl *o_FileRead)(uint32_t, void *, uint32_t, uint32_t *);
static uint8_t (__cdecl *o_FileSeek)(uint32_t, uint32_t, uint8_t);

static int edt_has(uint32_t h)
{
    int lo = 0, hi = (int)g_nedt - 1;
    while (lo <= hi) {
        int m = (lo + hi) / 2;
        if (g_edt[m].hash == h) return 1;
        if (g_edt[m].hash < h) lo = m + 1; else hi = m - 1;
    }
    return 0;
}
static Track *tr_get(uint32_t h) { int i; for (i = 0; i < 32; i++) if (g_tr[i].h == h && h) return &g_tr[i]; return 0; }

static uint32_t __cdecl h_FileOpen(const char *name, uint32_t acc, uint8_t del)
{
    uint32_t f = o_FileOpen(name, acc, del);
    size_t n = name ? strlen(name) : 0;
    if (f && n > 4 && !_stricmp(name + n - 4, ".edt")) {
        uint32_t hh = name_hash(name); int i;
        if (edt_has(hh)) for (i = 0; i < 32; i++) if (!g_tr[i].h) { g_tr[i].h = f; g_tr[i].hash = hh; g_tr[i].pos = 0; g_tr[i].ok = 1; break; }
    }
    return f;
}
static void __cdecl h_FileClose(uint32_t f)
{
    Track *t = tr_get(f);
    if (t) t->h = 0;
    o_FileClose(f);
}
static uint8_t __cdecl h_FileSeek(uint32_t f, uint32_t d, uint8_t how)
{
    uint8_t r = o_FileSeek(f, d, how);
    Track *t = tr_get(f);
    if (t) {
        if (!r) t->ok = 0;
        else if (how == 1) { t->pos = d; t->ok = 1; }
        else if (how == 4) t->pos += d;
        else t->ok = 0;
    }
    return r;
}
static uint8_t __cdecl h_FileRead(uint32_t f, void *buf, uint32_t n, uint32_t *got)
{
    uint8_t r = o_FileRead(f, buf, n, got);
    Track *t = tr_get(f);
    if (t) {
        if (r && t->ok && n >= 4) {
            const wchar_t *s = edt_find(t->hash, t->pos);
            if (s) {
                uint16_t *d = buf; uint32_t cap = n / 2 - 1, k;
                for (k = 0; k < cap && s[k]; k++) d[k] = (uint16_t)(s[k] >= 33 ? s[k] + 1 : s[k]);
                for (; k < n / 2; k++) d[k] = 0;
            }
        }
        t->pos += n;
    }
    return r;
}

/* ---- exe の文字列 ---- */
typedef struct { uint32_t va, enhash, jp, ref0, nref; } ExeEnt;

static void exe_strings(void)
{
    uint32_t len, n, i, j, done = 0, bad = 0, nrefs;
    const uint8_t *p = patch_section('EXES', &len);
    const ExeEnt *e; const uint32_t *refs; const uint8_t *pool; uint8_t *mem;
    uint32_t poollen;
    if (!p) return;
    n = ((const uint32_t *)p)[0]; nrefs = ((const uint32_t *)p)[1]; poollen = ((const uint32_t *)p)[2];
    e = (const ExeEnt *)(p + 12);
    refs = (const uint32_t *)(e + n);
    pool = (const uint8_t *)(refs + nrefs);
    /* ゲームが書き込むこともあるので、訳文は書ける場所に写す */
    mem = VirtualAlloc(0, poollen, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!mem) return;
    memcpy(mem, pool, poollen);
    for (i = 0; i < n; i++) {
        const wchar_t *en = (const wchar_t *)e[i].va;
        uint32_t to = (uint32_t)(mem + e[i].jp);
        if (fnv1a(en, wcslen(en) * 2) != e[i].enhash) { bad++; continue; }
        if (e[i].nref == 0 && e[i].ref0 > 1) {
            /* 参照の見つからない二次元配列の要素: その場に書く（ref0 = 枠の字数） */
            const wchar_t *jp = (const wchar_t *)(mem + e[i].jp);
            uint32_t k = (uint32_t)wcslen(jp);
            if (k > e[i].ref0 - 1) k = e[i].ref0 - 1;
            patch_bytes(e[i].va, jp, k * 2);
            patch_bytes(e[i].va + k * 2, L"", 2);
            done++;
            continue;
        }
        for (j = 0; j < e[i].nref; j++) {
            uint32_t at = refs[e[i].ref0 + j];
            if (*(uint32_t *)at == e[i].va) { patch_bytes(at, &to, 4); done++; }
        }
    }
    logf_("exe strings: %u entries, %u refs patched, %u mismatched", n, done, bad);
}

void text_init(void)
{
    uint32_t len; const uint8_t *p = patch_section('EDTT', &len);
    if (p) {
        g_nedt = *(const uint32_t *)p; g_edt = (const EdtEnt *)(p + 4); g_edtpool = (const uint8_t *)(g_edt + g_nedt);
        o_LoadEDT = make_tramp(A_LOADEDT, 5);   /* 8b 44 24 04 53 */
        hook_jmp(A_LOADEDT, h_LoadEDT);
        if (!memcmp((void *)A_FILEOPEN, "\x81\xec\x08\x04\x00\x00", 6) && !memcmp((void *)A_FILEREAD, "\x81\xec\x0c\x04\x00\x00", 6)
            && !memcmp((void *)A_FILESEEK, "\x51\x8b\x54\x24\x08", 5) && !memcmp((void *)A_FILECLOSE, "\x51\x8b\x54\x24\x08", 5)) {
            o_FileOpen = make_tramp(A_FILEOPEN, 6);  hook_jmp(A_FILEOPEN, h_FileOpen);
            o_FileRead = make_tramp(A_FILEREAD, 6);  hook_jmp(A_FILEREAD, h_FileRead);
            o_FileSeek = make_tramp(A_FILESEEK, 5);  hook_jmp(A_FILESEEK, h_FileSeek);
            o_FileClose = make_tramp(A_FILECLOSE, 5); hook_jmp(A_FILECLOSE, h_FileClose);
        } else logf_("FileOpen などが違う");
    }
    exe_strings();
}
