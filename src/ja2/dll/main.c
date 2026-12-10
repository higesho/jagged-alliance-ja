/* JA2JP: Jagged Alliance 2（GOG 1.12）日本語化パッチ。winmm.dll としてゲームのフォルダに置く。 */
#include "ja2jp.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <stdlib.h>

void proxy_init(void);
static HMODULE g_self;

#ifdef JA2JP_TEST
int g_test;
static FILE *g_log;
static CRITICAL_SECTION g_logcs;
void logf_(const char *fmt, ...)
{
    va_list a;
    if (!g_log) return;
    EnterCriticalSection(&g_logcs);
    va_start(a, fmt); vfprintf(g_log, fmt, a); va_end(a);
    fputc('\n', g_log); fflush(g_log);
    LeaveCriticalSection(&g_logcs);
}
#endif

void patch_bytes(uint32_t at, const void *b, int n)
{
    DWORD o;
    VirtualProtect((void *)at, n, PAGE_EXECUTE_READWRITE, &o);
    memcpy((void *)at, b, n);
    VirtualProtect((void *)at, n, o, &o);
    FlushInstructionCache(GetCurrentProcess(), (void *)at, n);
}

void hook_jmp(uint32_t at, void *to)
{
    uint8_t j[5]; j[0] = 0xE9; *(int32_t *)(j + 1) = (int32_t)((uint32_t)to - at - 5);
    patch_bytes(at, j, 5);
}

void *make_tramp(uint32_t at, int n)
{
    uint8_t *t = VirtualAlloc(0, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    memcpy(t, (void *)at, n);
    t[n] = 0xE9; *(int32_t *)(t + n + 1) = (int32_t)(at + n - ((uint32_t)t + n + 5));
    return t;
}

static void **iat_slot(HMODULE m, const char *dll, const char *fn)
{
    uint8_t *b = (uint8_t *)m;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew);
    IMAGE_DATA_DIRECTORY *dd = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    IMAGE_IMPORT_DESCRIPTOR *d = (IMAGE_IMPORT_DESCRIPTOR *)(b + dd->VirtualAddress);
    for (; d->Name; d++) {
        IMAGE_THUNK_DATA *o, *t;
        if (_stricmp((char *)(b + d->Name), dll)) continue;
        o = (IMAGE_THUNK_DATA *)(b + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
        t = (IMAGE_THUNK_DATA *)(b + d->FirstThunk);
        for (; o->u1.AddressOfData; o++, t++) {
            if (o->u1.Ordinal & IMAGE_ORDINAL_FLAG) continue;
            if (!strcmp((char *)((IMAGE_IMPORT_BY_NAME *)(b + o->u1.AddressOfData))->Name, fn)) return (void **)&t->u1.Function;
        }
    }
    return 0;
}

void *iat_hook(const char *dll, const char *fn, void *nf)
{
    void **s = iat_slot(GetModuleHandleA(0), dll, fn), *old;
    DWORD o;
    if (!s) { logf_("IAT %s!%s not found", dll, fn); return 0; }
    old = *s;
    VirtualProtect(s, 4, PAGE_READWRITE, &o); *s = nf; VirtualProtect(s, 4, o, &o);
    return old;
}

/* 書き出された API の先頭に飛び先を書く（IAT を通らない呼び出しにも効く） */
void *api_hook(const char *dll, const char *fn, void *nf)
{
    uint8_t *p = (uint8_t *)GetProcAddress(GetModuleHandleA(dll), fn);
    static const uint8_t pro[] = { 0x8B, 0xFF, 0x55, 0x8B, 0xEC };
    if (p && !memcmp(p, pro, 5)) {
        void *t = make_tramp((uint32_t)p, 5);
        hook_jmp((uint32_t)p, nf);
        return t;
    }
    if (p && p[0] == 0xFF && p[1] == 0x25) {
        void *orig = **(void ***)(p + 2);
        hook_jmp((uint32_t)p, nf);
        return orig;
    }
    logf_("api_hook %s!%s: not hooked, using IAT", dll, fn);
    return iat_hook(dll, fn, nf);
}

/* ---- 埋め込みデータ（build/patch.bin）: 'J2JP' の後に [tag 4][len 4][data] が並ぶ ---- */
static const uint8_t *g_patch; static DWORD g_patch_len;
const uint8_t *patch_section(uint32_t tag, uint32_t *len)
{
    DWORD o = 8;
    while (g_patch && o + 8 <= g_patch_len) {
        uint32_t t = *(uint32_t *)(g_patch + o), n = *(uint32_t *)(g_patch + o + 4);
        if (t == tag) { if (len) *len = n; return g_patch + o + 8; }
        o += 8 + ((n + 3) & ~3u);
    }
    if (len) *len = 0;
    return 0;
}

static int exe_ok(void)
{
    uint8_t *b = (uint8_t *)GetModuleHandleA(0);
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew);
    if ((uint32_t)b != 0x400000 || nt->FileHeader.TimeDateStamp != EXE_STAMP) return 0;
    /* GetIndex と LoadEncryptedDataFromFile の先頭を確かめる */
    if (memcmp((void *)A_GETINDEX, "\x8b\x0d\x20\x7e\x91\x00", 6)) return 0;
    if (memcmp((void *)A_LOADEDT, "\x8b\x44\x24\x04\x53\x56\x57", 7)) return 0;
    return 1;
}

static void init(void)
{
    HRSRC r;
#ifdef JA2JP_TEST
    {
        char v[MAX_PATH] = "";
        GetEnvironmentVariableA("JA2JP_TEST", v, sizeof v); g_test = atoi(v);
        GetEnvironmentVariableA("JA2JP_LOG", v, sizeof v);
        InitializeCriticalSection(&g_logcs);
        if (v[0]) g_log = fopen(v, "w");
    }
#endif
    if (!exe_ok()) { logf_("ja2.exe が想定と違うので何もしない"); return; }
    r = FindResourceA(g_self, MAKEINTRESOURCEA(101), MAKEINTRESOURCEA(10));
    if (r) { g_patch = LockResource(LoadResource(g_self, r)); g_patch_len = SizeofResource(g_self, r); }
    if (!g_patch || g_patch_len < 8 || memcmp(g_patch, "J2JP", 4)) { logf_("patch.bin がない"); g_patch = 0; return; }
    font_init();
    text_init();
    wrap_init();
    names_init();
    movie_init();
    img_init();
#ifdef JA2JP_TEST
    if (g_test) test_init();
#endif
    logf_("init done");
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID r)
{
    if (why == DLL_PROCESS_ATTACH) {
        g_self = h;
        DisableThreadLibraryCalls(h);
        proxy_init();
        {   /* ゲーム本体（ja2.exe）の中で読まれたときだけ手を入れる */
            char p[MAX_PATH]; const char *n;
            GetModuleFileNameA(0, p, MAX_PATH);
            n = strrchr(p, '\\'); n = n ? n + 1 : p;
            if (!_stricmp(n, "ja2.exe")) init();
        }
    }
    return TRUE;
}
