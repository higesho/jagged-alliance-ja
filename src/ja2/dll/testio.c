/* 試験版だけ（JA2JP_TEST=1）: 偽の DirectDraw で画面を出さずに動かし、窓は "JA2JP TEST <pid>" として画面の外に置く。
   入力はゲームのキーボード・マウスのフック関数を直に呼んで渡す（本物の入力は捨てる）。共有メモリ JA2JP_TESTIO で tools/win.py から操作する。 */
#include "ja2jp.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

typedef struct { LONG type, a, b, c; } Cmd;
typedef struct {
    volatile LONG magic, wr, rd;
    Cmd cmd[256];
    volatile LONG shot_req, shot_done;
    char shot_path[260];
    volatile LONG frame, busy;
    volatile LONG hwnd;
} Shm;
enum { C_KEYDOWN = 1, C_KEYUP, C_MOVE, C_BDOWN, C_BUP, C_WAIT, C_CHAR };

static Shm *g_shm;
static HWND g_hwnd;
static POINT g_mouse = { 320, 240 };
static uint8_t g_keys[256];
static DWORD g_wait_until;
static HOOKPROC g_kbproc, g_msproc;
static MSG g_q[64]; static int g_qh, g_qt;

static void qpush(UINT m, WPARAM w, LPARAM l)
{
    MSG *q = &g_q[g_qt & 63];
    if (g_qt - g_qh >= 64) return;
    memset(q, 0, sizeof *q);
    q->hwnd = g_hwnd; q->message = m; q->wParam = w; q->lParam = l; q->time = GetTickCount(); q->pt = g_mouse;
    g_qt++;
}

static void mouse(UINT msg)
{
    MOUSEHOOKSTRUCT m; memset(&m, 0, sizeof m);
    m.pt = g_mouse; m.hwnd = g_hwnd;
    if (g_msproc) g_msproc(HC_ACTION, msg, (LPARAM)&m);
}
static void key(UINT vk, int up)
{
    LPARAM l = 1 | (MapVirtualKeyA(vk, 0) << 16);
    if (up) l |= 0xC0000000;
    if (vk == VK_LEFT || vk == VK_RIGHT || vk == VK_UP || vk == VK_DOWN || vk == VK_HOME || vk == VK_END ||
        vk == VK_PRIOR || vk == VK_NEXT || vk == VK_INSERT || vk == VK_DELETE) l |= 1 << 24;
    if (g_kbproc) g_kbproc(HC_ACTION, vk, l);
}

static int g_inpump;
static void pump(void)
{
    if (!g_shm || g_inpump) return;
    g_inpump = 1;
    g_shm->frame++;
    {   static int act;
        if (!act && g_hwnd) { act = 1; qpush(WM_ACTIVATEAPP, 1, 0); qpush(WM_ACTIVATE, WA_ACTIVE, 0); qpush(WM_SETFOCUS, 0, 0); }
    }
    if (g_shm->shot_req != g_shm->shot_done) {
        fakedd_shot(g_shm->shot_path);
        g_shm->shot_done = g_shm->shot_req;
    }
    if (g_wait_until && (LONG)(GetTickCount() - g_wait_until) < 0) goto out;
    g_wait_until = 0;
    while (g_shm->rd != g_shm->wr) {
        Cmd c = g_shm->cmd[g_shm->rd & 255];
        g_shm->rd++;
        switch (c.type) {
        case C_KEYDOWN: g_keys[c.a & 255] = 0x80; key(c.a, 0); break;
        case C_KEYUP: g_keys[c.a & 255] = 0; key(c.a, 1); break;
        case C_CHAR: qpush(WM_CHAR, c.a, 1); break;
        case C_MOVE: g_mouse.x = c.a; g_mouse.y = c.b; mouse(WM_MOUSEMOVE); break;
        case C_BDOWN: g_keys[c.a ? VK_RBUTTON : VK_LBUTTON] = 0x80; mouse(c.a ? WM_RBUTTONDOWN : WM_LBUTTONDOWN); break;
        case C_BUP: g_keys[c.a ? VK_RBUTTON : VK_LBUTTON] = 0; mouse(c.a ? WM_RBUTTONUP : WM_LBUTTONUP); break;
        case C_WAIT: g_wait_until = GetTickCount() + c.a; goto out;
        }
    }
out:
    g_shm->busy = (g_shm->rd != g_shm->wr) || g_wait_until;
    g_inpump = 0;
}

static int is_input(UINT m)
{
    return (m >= WM_KEYFIRST && m <= WM_KEYLAST) || (m >= WM_MOUSEFIRST && m <= WM_MOUSELAST) ||
           m == WM_NCMOUSEMOVE || (m >= WM_NCLBUTTONDOWN && m <= WM_NCMBUTTONDBLCLK);
}

static BOOL (WINAPI *o_PeekMessageA)(LPMSG, HWND, UINT, UINT, UINT);
static BOOL WINAPI h_PeekMessageA(LPMSG m, HWND h, UINT a, UINT b, UINT r)
{
    pump();
    *(volatile uint8_t *)0x912784 = 1;   /* gfApplicationActive: 直接送られた非活性の知らせで WaitMessage に入らないように */
    if (g_qh != g_qt && ((!a && !b) || (g_q[g_qh & 63].message >= a && g_q[g_qh & 63].message <= b))) {
        *m = g_q[g_qh & 63];
        if (r & PM_REMOVE) g_qh++;
        return TRUE;
    }
    for (;;) {
        BOOL ok = o_PeekMessageA(m, h, a, b, r);
        if (!ok) return FALSE;
        if (is_input(m->message) || (m->message == WM_ACTIVATEAPP && !m->wParam) || m->message == WM_KILLFOCUS ||
            (m->message == WM_ACTIVATE && LOWORD(m->wParam) == WA_INACTIVE)) {
            if (!(r & PM_REMOVE)) o_PeekMessageA(m, h, m->message, m->message, PM_REMOVE);
            continue;   /* 本物の入力と、非活性の知らせは捨てる */
        }
        return TRUE;
    }
}
static BOOL WINAPI h_GetMessageA(LPMSG m, HWND h, UINT a, UINT b)
{
    for (;;) {
        if (h_PeekMessageA(m, h, a, b, PM_REMOVE)) return m->message != WM_QUIT;
        MsgWaitForMultipleObjects(0, 0, FALSE, 10, QS_ALLINPUT);
    }
}
static BOOL WINAPI h_GetCursorPos(LPPOINT p) { *p = g_mouse; return TRUE; }
static SHORT WINAPI h_GetKeyState(int vk) { return g_keys[vk & 255] ? (SHORT)0xff80 : 0; }
static SHORT WINAPI h_GetAsyncKeyState(int vk) { return g_keys[vk & 255] ? (SHORT)0x8000 : 0; }

static HHOOK (WINAPI *o_SetWindowsHookExA)(int, HOOKPROC, HINSTANCE, DWORD);
static HHOOK WINAPI h_SetWindowsHookExA(int id, HOOKPROC fn, HINSTANCE in, DWORD tid)
{
    logf_("SetWindowsHookEx %d %p", id, fn);
    if (id == WH_KEYBOARD) { g_kbproc = fn; return (HHOOK)0x1234; }
    if (id == WH_MOUSE) { g_msproc = fn; return (HHOOK)0x1235; }
    return o_SetWindowsHookExA(id, fn, in, tid);
}
static BOOL WINAPI h_UnhookWindowsHookEx(HHOOK h) { return TRUE; }
static LRESULT WINAPI h_CallNextHookEx(HHOOK h, int c, WPARAM w, LPARAM l) { return 0; }

static HWND (WINAPI *o_CreateWindowExA)(DWORD, LPCSTR, LPCSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, LPVOID);
static BOOL (WINAPI *o_SetWindowPos)(HWND, HWND, int, int, int, int, UINT) = SetWindowPos;
static HWND WINAPI h_CreateWindowExA(DWORD ex, LPCSTR cls, LPCSTR title, DWORD st, int x, int y, int w, int h,
                                     HWND par, HMENU menu, HINSTANCE in, LPVOID p)
{
    HWND r;
    ex &= ~WS_EX_TOPMOST;
    r = o_CreateWindowExA(ex, cls, title, st, x, y, w, h, par, menu, in, p);
    if (r && !par && !g_hwnd) {
        char t[64];
        g_hwnd = r;
        sprintf(t, "JA2JP TEST %u", GetCurrentProcessId());
        SetWindowTextA(r, t);
        o_SetWindowPos(r, HWND_BOTTOM, -3000, 100, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
        if (g_shm) g_shm->hwnd = (LONG)(LONG_PTR)r;
        logf_("window %p %s", r, title ? title : "");
    }
    return r;
}
static BOOL WINAPI h_SetForegroundWindow(HWND h) { return TRUE; }
static HWND WINAPI h_SetFocus(HWND h) { return h; }
static BOOL WINAPI h_ClipCursor(const RECT *r) { return TRUE; }
static BOOL (WINAPI *o_ShowWindow)(HWND, int);
static BOOL WINAPI h_ShowWindow(HWND h, int c)
{
    if (h == g_hwnd && c != SW_HIDE) { o_SetWindowPos(h, HWND_BOTTOM, -3000, 100, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE); c = SW_SHOWNOACTIVATE; }
    return o_ShowWindow(h, c);
}
static int WINAPI h_ShowCursor(BOOL b) { return 0; }
static void WINAPI h_mouse_event(DWORD f, DWORD x, DWORD y, DWORD d, ULONG_PTR e) { }

/* 試験の間は音を出さない */
static int __stdcall h_AIL_waveOutOpen(void *a, void *b, void *c, void *d) { logf_("AIL_waveOutOpen: 音なし"); return -1; }

void test_init(void)
{
    HANDLE m;
    fakedd_init();
    o_SetWindowsHookExA = iat_hook("USER32.dll", "SetWindowsHookExA", h_SetWindowsHookExA);
    iat_hook("USER32.dll", "UnhookWindowsHookEx", h_UnhookWindowsHookEx);
    iat_hook("USER32.dll", "CallNextHookEx", h_CallNextHookEx);
    o_PeekMessageA = iat_hook("USER32.dll", "PeekMessageA", h_PeekMessageA);
    iat_hook("USER32.dll", "GetMessageA", h_GetMessageA);
    iat_hook("USER32.dll", "GetCursorPos", h_GetCursorPos);
    o_CreateWindowExA = iat_hook("USER32.dll", "CreateWindowExA", h_CreateWindowExA);
    iat_hook("USER32.dll", "SetForegroundWindow", h_SetForegroundWindow);
    iat_hook("USER32.dll", "SetFocus", h_SetFocus);
    iat_hook("USER32.dll", "ClipCursor", h_ClipCursor);
    o_ShowWindow = iat_hook("USER32.dll", "ShowWindow", h_ShowWindow);
    iat_hook("USER32.dll", "ShowCursor", h_ShowCursor);
    iat_hook("USER32.dll", "mouse_event", h_mouse_event);
    if (!getenv("JA2JP_SOUND")) iat_hook("mss32.dll", "_AIL_waveOutOpen@16", h_AIL_waveOutOpen);
    m = CreateFileMappingA(INVALID_HANDLE_VALUE, 0, PAGE_READWRITE, 0, sizeof(Shm), "JA2JP_TESTIO");
    if (m) g_shm = MapViewOfFile(m, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Shm));
    if (g_shm) { memset(g_shm, 0, sizeof *g_shm); g_shm->magic = 0x504a3241; }
    (void)h_GetKeyState; (void)h_GetAsyncKeyState;
}
