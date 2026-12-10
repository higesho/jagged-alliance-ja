/* JA2JP: Jagged Alliance 2 (GOG 1.12) 日本語化。ゲームのフォルダに winmm.dll として置く。消せば英語に戻る。 */
#pragma once
#include <windows.h>
#include <stdint.h>

/* ---- ja2.exe（GOG 1.12, TimeDateStamp 0x3DF9F904）の番地 ---- */
#define EXE_STAMP        1039791620u
#define A_GETINDEX       0x44f480u   /* INT16 GetIndex(UINT16 ch) */
#define A_GETWIDTH       0x44f0a0u   /* UINT32 GetWidth(HVOBJECT, INT16 idx) */
#define A_LOADFONT       0x44efd0u   /* INT32 LoadFontFile(char *name) */
#define A_UNLOADFONT     0x44f070u   /* void UnloadFont(UINT32 idx) */
#define A_FONTOBJS       0x9179a0u   /* HVOBJECT FontObjs[] */
#define A_FONTDEFAULT    0x607798u   /* INT32 FontDefault */
#define A_LOADEDT        0x521e30u   /* BOOLEAN LoadEncryptedDataFromFile(STR fn, STR16 dst, UINT32 from, UINT32 amount) */

/* HVOBJECT の中身 */
#define VO_PIXDATA   0x14
#define VO_ETRLE     0x18
typedef struct { uint32_t off, len; int16_t ox, oy; uint16_t h, w; } ETRLE;

/* main.c */
void patch_bytes(uint32_t at, const void *b, int n);
void hook_jmp(uint32_t at, void *to);
void *make_tramp(uint32_t at, int n);
void *iat_hook(const char *dll, const char *fn, void *nf);
void *api_hook(const char *dll, const char *fn, void *nf);
const uint8_t *patch_section(uint32_t tag, uint32_t *len);
#ifdef JA2JP_TEST
extern int g_test;
void logf_(const char *fmt, ...);
#else
#define logf_(...) ((void)0)
#endif

/* font.c */
void font_init(void);
extern uint16_t *g_glyph_slot;   /* [65536] 0 = なし、それ以外は 1 始まりの字の番号 */
int is_jp(uint16_t c);
int glyph_bits(uint16_t c, int set, const uint8_t **bits, int *w, int *h, int *bpr);

/* text.c */
void text_init(void);
void wrap_init(void);
void names_init(void);
void movie_init(void);
void img_init(void);

/* testio.c / fakedd.c（試験版だけ） */
void test_init(void);
void fakedd_init(void);
int fakedd_shot(const char *path);
