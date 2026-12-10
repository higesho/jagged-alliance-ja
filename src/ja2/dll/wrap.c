/* 折り返しの置き換え。元の関数は空白でしか行を分けないので、日本語の字の間でも分けられるようにする。
   英語の文は元と同じ動き（単語の後ろに空白、幅を超える単語は次の行へ）。
   置き換える関数: LineWrap / LineWrapForSingleCharWords / IanDisplayWrappedString / IanWrappedStringHeight */
#include "ja2jp.h"
#include <string.h>
#include <stdarg.h>
#include <stdio.h>
#include <wchar.h>

#define A_LINEWRAP       0x5200b0u
#define A_LINEWRAP1      0x51fee0u
#define A_IANDISPLAY     0x520790u
#define A_IANHEIGHT      0x5215c0u
#define A_DRAWTEXT       0x520600u
#define A_WFFONTHEIGHT   0x522af0u
#define A_WFPIXLEN       0x522b00u
#define A_SETFONTSHADOW  0x44ed70u
#define A_FONT10BOLD     0x794450u

typedef uint16_t (__cdecl *DrawText_t)(const wchar_t *, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t);
typedef uint16_t (__cdecl *FontH_t)(uint32_t);
typedef uint16_t (__cdecl *PixLen_t)(const wchar_t *, uint32_t);
typedef void (__cdecl *Shadow_t)(uint32_t);
typedef void *(__cdecl *malloc_t)(size_t);
#define DrawText ((DrawText_t)A_DRAWTEXT)
#define FontH ((FontH_t)A_WFFONTHEIGHT)
#define PixLen ((PixLen_t)A_WFPIXLEN)
#define SetShadow ((Shadow_t)A_SETFONTSHADOW)
#define GameMalloc ((malloc_t)0x5e57f5)

enum { C_NEWLINE = 0xb1, C_BOLD, C_CENTER, C_NEWCOLOR, C_DEFCOLOR };

static int jp_char(wchar_t c) { return c >= 0x2000 && !(c >= 0xff61 && c <= 0xff9f); }
static int no_start(wchar_t c)
{
    static const wchar_t s[] = L"、。，．・：；？！ー）」』】〕〉》’”ぁぃぅぇぉっゃゅょゎァィゥェォッャュョヮヵヶ々〜…‥",
                         a[] = L")]},.!?:;%";
    return (c >= 0x2000 && wcschr(s, c)) || (c < 0x80 && c && wcschr(a, c));
}
static int no_end(wchar_t c)
{
    static const wchar_t s[] = L"（「『【〔〈《‘“";
    return c >= 0x2000 && wcschr(s, c);
}

/* 字句: 英語の単語（空白で区切る）、日本語は 1 字ずつ（禁則でつなぐ）、符号 177〜181 */
typedef struct { const wchar_t *p; int n; int space; int code; } Tok;
static int next_tok(const wchar_t **ps, Tok *t)
{
    const wchar_t *s = *ps, *b;
    if (!*s) return 0;
    t->space = 0; t->code = 0;
    if (*s == L' ') {            /* 単語のない空白（元の関数でも空の単語＋空白になる） */
        t->p = s; t->n = 0; t->space = 1; *ps = s + 1; return 1;
    }
    b = s;
    if (*s >= C_NEWLINE && *s <= C_DEFCOLOR) {
        /* 符号は 1 字だけ（日本語は空白で区切らないので、後ろを捨てない） */
        t->code = *s; s++;
    } else if (jp_char(*s)) {
        s++;
        while (*s && (no_start(*s) || no_end(s[-1])) && !(*s >= C_NEWLINE && *s <= C_DEFCOLOR) && *s != L' ') s++;
    } else {
        while (*s && *s != L' ' && !jp_char(*s) && !(*s >= C_NEWLINE && *s <= C_DEFCOLOR)) s++;
        while (*s && jp_char(*s) && no_start(*s)) s++;
    }
    t->p = b; t->n = (int)(s - b);
    if (*s == L' ') { t->space = 1; s++; }
    *ps = s;
    return 1;
}

static uint16_t tok_width(const Tok *t, uint32_t font, int with_space)
{
    wchar_t w[256]; int n = t->n < 250 ? t->n : 250;
    memcpy(w, t->p, n * 2);
    if (with_space && t->space) w[n++] = L' ';
    w[n] = 0;
    return n ? PixLen(w, font) : 0;
}

/* ---------------- LineWrap ---------------- */
typedef struct WS { wchar_t *s; struct WS *next; } WS;

static WS *add_line(WS **tail, const wchar_t *s, int n)
{
    WS *w = GameMalloc(sizeof(WS));
    while (n > 0 && s[n - 1] == L' ') n--;   /* 行末の空白は落とす */
    w->s = GameMalloc((n + 1) * 2);
    memcpy(w->s, s, n * 2); w->s[n] = 0;
    w->next = 0;
    (*tail)->next = w; *tail = w;
    return w;
}

static WS *__cdecl h_LineWrap(uint32_t font, uint16_t width, uint16_t *pw, const wchar_t *fmt, ...)
{
    static wchar_t buf[2048], line[2048];
    WS head = { 0 }, *tail = &head;
    const wchar_t *s = buf; Tok t;
    int ln = 0, lw = 0;
    va_list a;
    va_start(a, fmt); _vsnwprintf(buf, 2047, fmt, a); va_end(a); buf[2047] = 0;
    if (pw) *pw = width;
    while (next_tok(&s, &t)) {
        int w;
        if (t.code == C_NEWLINE) { add_line(&tail, line, ln); ln = 0; lw = 0; continue; }
        if (t.code) continue;
        w = tok_width(&t, font, 0);
        if (w > width && pw && w > *pw) *pw = (uint16_t)w;
        if (ln && lw + w > width) { add_line(&tail, line, ln); ln = 0; lw = 0; }
        if (ln + t.n + 2 >= 2047) break;
        memcpy(line + ln, t.p, t.n * 2); ln += t.n; line[ln] = 0;
        lw += w;
        if (t.space) { line[ln++] = L' '; line[ln] = 0; lw = PixLen(line, font); }
    }
    if (ln || !head.next) add_line(&tail, line, ln);
    return head.next;
}

/* ---------------- IanDisplayWrappedString / IanWrappedStringHeight ---------------- */
static uint16_t ian(int draw, uint32_t x, uint32_t y, uint32_t width, uint32_t gap, uint32_t font, uint32_t color,
                    const wchar_t *str, uint32_t bg, uint32_t dirty, uint32_t flags)
{
    wchar_t line[1024]; int ln = 0;
    uint32_t lineLen = 0, localX = x & 0xffff, localW = width & 0xffff, curFont = font, curColor = color & 0xff, just = 1;
    int lines = 1, bold = 0;
    const wchar_t *s = str; Tok t;
    width &= 0xffff; gap &= 0xff; y &= 0xffff;
    line[0] = 0;
    if (!str) return 0;
#define FLUSH(J) do { if (draw) { if (flags & 0x20) SetShadow(0); \
        DrawText(line, localX, y, localW, curFont, curColor, bg, dirty, (J)); \
        if (flags & 0x20) SetShadow(2); } } while (0)
#define NEXTLINE() do { y += FontH(curFont) + gap; lines++; localX = x & 0xffff; localW = width; ln = 0; line[0] = 0; lineLen = 0; } while (0)
#define SEGMENT() do { uint32_t pl = PixLen(line, curFont); localX += pl; localW -= pl; ln = 0; line[0] = 0; } while (0)
    while (next_tok(&s, &t)) {
        if (t.code) {
            switch (t.code) {
            case C_CENTER:
                if (just != 2) { just = 2; ln = 0; line[0] = 0; lineLen = 0; }
                else { FLUSH(2); NEXTLINE(); just = 1; }
                break;
            case C_NEWLINE:
                FLUSH(just); NEXTLINE();
                break;
            case C_BOLD:
                FLUSH(just); SEGMENT();
                if (!bold) { curFont = *(uint32_t *)A_FONT10BOLD; if (draw) SetShadow(0); bold = 1; }
                else { curFont = font; bold = 0; }
                break;
            case C_NEWCOLOR:
                FLUSH(just); SEGMENT(); curColor = 0xb8;
                break;
            case C_DEFCOLOR:
                FLUSH(just); SEGMENT(); curColor = color & 0xff;
                break;
            }
            continue;
        }
        {
            uint32_t w = tok_width(&t, curFont, 0);
            if (ln && lineLen + w >= width) {
                FLUSH(just); NEXTLINE();
            } else if (!ln && lineLen && lineLen + w >= width) {
                /* 太字などの区切りの直後で入らないとき */
                NEXTLINE();
            }
            if (ln + t.n + 2 < 1023) {
                memcpy(line + ln, t.p, t.n * 2); ln += t.n;
                if (t.space) line[ln++] = L' ';
                line[ln] = 0;
                lineLen += tok_width(&t, curFont, 1);
            }
        }
    }
    FLUSH(just);
    if (draw && (flags & 0x20)) {}   /* 影の扱いは FLUSH の中で済ませた */
    return (uint16_t)(lines * (FontH(font) + gap));
#undef FLUSH
#undef NEXTLINE
#undef SEGMENT
}

static uint16_t __cdecl h_IanDisplay(uint32_t x, uint32_t y, uint32_t w, uint32_t gap, uint32_t font, uint32_t color,
                                     const wchar_t *s, uint32_t bg, uint32_t dirty, uint32_t flags)
{
    return ian(1, x, y, w, gap, font, color, s, bg, dirty, flags);
}
static uint16_t __cdecl h_IanHeight(uint32_t x, uint32_t y, uint32_t w, uint32_t gap, uint32_t font, uint32_t color,
                                    const wchar_t *s, uint32_t bg, uint32_t dirty, uint32_t flags)
{
    return ian(0, x, y, w, gap, font, color, s, bg, dirty, flags);
}

void wrap_init(void)
{
    if (*(uint8_t *)A_IANDISPLAY != 0x81 || *(uint8_t *)A_IANHEIGHT != 0x81) { logf_("wrap: 先頭が違う"); return; }
    hook_jmp(A_LINEWRAP, h_LineWrap);
    hook_jmp(A_LINEWRAP1, h_LineWrap);
    hook_jmp(A_IANDISPLAY, h_IanDisplay);
    hook_jmp(A_IANHEIGHT, h_IanHeight);
    logf_("wrap_init");
}
