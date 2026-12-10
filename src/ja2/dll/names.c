/* 人物の名前（MERCPROFILESTRUCT の zName[30] と zNickname[10]）を日本語にする。
   Prof.dat とセーブから読んだ直後に日本語へ、セーブに書くときは英語に戻した写しを書く
   （DLL を消してもセーブがそのまま使えるように）。 */
#include "ja2jp.h"
#include <string.h>
#include <wchar.h>

#define PROF_BASE   0x794820u
#define PROF_SIZE   0x2ccu
#define PROF_COUNT  170u

typedef struct { uint32_t id; wchar_t en_name[30], en_nick[10], jp_name[30], jp_nick[10]; } NameEnt;
static const NameEnt *g_names; static uint32_t g_nnames;

typedef uint8_t (__cdecl *RW_t)(uint32_t h, void *buf, uint32_t n, uint32_t *got);
#define RD1 ((RW_t)0x4819b0u)
#define RD2 ((RW_t)0x481850u)
#define WR1 ((RW_t)0x481a30u)
#define WR2 ((RW_t)0x4818d0u)

static int prof_id(const void *p)
{
    uint32_t a = (uint32_t)p;
    if (a < PROF_BASE || a >= PROF_BASE + PROF_SIZE * PROF_COUNT || (a - PROF_BASE) % PROF_SIZE) return -1;
    return (int)((a - PROF_BASE) / PROF_SIZE);
}

static void swap(uint8_t *p, int id, int to_jp)
{
    uint32_t i;
    wchar_t *name = (wchar_t *)p, *nick = (wchar_t *)(p + 60);
    for (i = 0; i < g_nnames; i++) {
        const NameEnt *e = &g_names[i];
        if ((int)e->id != id) continue;
        if (to_jp) {
            if (!wcsncmp(name, e->en_name, 30) && e->jp_name[0]) wcsncpy(name, e->jp_name, 30);
            if (!wcsncmp(nick, e->en_nick, 10) && e->jp_nick[0]) wcsncpy(nick, e->jp_nick, 10);
        } else {
            if (!wcsncmp(name, e->jp_name, 30)) wcsncpy(name, e->en_name, 30);
            if (!wcsncmp(nick, e->jp_nick, 10)) wcsncpy(nick, e->en_nick, 10);
        }
        name[29] = 0; nick[9] = 0;
        return;
    }
}

static uint8_t rd(RW_t f, uint32_t h, void *buf, uint32_t n, uint32_t *got)
{
    uint8_t r = f(h, buf, n, got);
    int id = prof_id(buf);
    if (r && n == PROF_SIZE && id >= 0) swap(buf, id, 1);
    return r;
}
static uint8_t wr(RW_t f, uint32_t h, void *buf, uint32_t n, uint32_t *got)
{
    int id = prof_id(buf);
    if (n == PROF_SIZE && id >= 0) {
        uint8_t tmp[PROF_SIZE];
        memcpy(tmp, buf, PROF_SIZE);
        swap(tmp, id, 0);
        return f(h, tmp, n, got);
    }
    return f(h, buf, n, got);
}
static uint8_t __cdecl rd1(uint32_t h, void *b, uint32_t n, uint32_t *g) { return rd(RD1, h, b, n, g); }
static uint8_t __cdecl rd2(uint32_t h, void *b, uint32_t n, uint32_t *g) { return rd(RD2, h, b, n, g); }
static uint8_t __cdecl wr1(uint32_t h, void *b, uint32_t n, uint32_t *g) { return wr(WR1, h, b, n, g); }
static uint8_t __cdecl wr2(uint32_t h, void *b, uint32_t n, uint32_t *g) { return wr(WR2, h, b, n, g); }

static int patch_call(uint32_t site, uint32_t want, void *to)
{
    uint8_t *p = (uint8_t *)site; int32_t rel;
    if (p[0] != 0xe8 || site + 5 + *(int32_t *)(p + 1) != want) { logf_("names: 呼び出しが違う %08x", site); return 0; }
    rel = (int32_t)((uint32_t)to - (site + 5));
    patch_bytes(site + 1, &rel, 4);
    return 1;
}

void names_init(void)
{
    uint32_t len; const uint8_t *p = patch_section('NAME', &len);
    if (!p) return;
    g_nnames = *(const uint32_t *)p; g_names = (const NameEnt *)(p + 4);
    patch_call(0x4e611fu, (uint32_t)RD1, rd1);   /* Prof.dat */
    patch_call(0x40fd68u, (uint32_t)RD1, rd1);   /* セーブの読み込み */
    patch_call(0x40fd94u, (uint32_t)RD2, rd2);
    patch_call(0x40f443u, (uint32_t)WR1, wr1);   /* セーブの書き込み */
    patch_call(0x40f456u, (uint32_t)WR2, wr2);
    logf_("names: %u", g_nnames);
}
