/* 絵の中の英字: CreateVideoObject が読んだ直後に、差（XOR を詰めたもの）を当てて ETRLE を作り直す */
#include "ja2jp.h"
#include <string.h>
#include <stdlib.h>

#define A_CREATEVOBJ  0x4554a0u   /* HVOBJECT CreateVideoObject(VOBJECT_DESC *) */
#define A_MALLOC      0x5e57f5u   /* ゲームの malloc */
#define A_FREE        0x5e5620u   /* ゲームの free */
#define VO_SIZE       0x04
#define VO_COUNT      0xf6

typedef struct { uint32_t hash; uint16_t sub, w, h, pad; uint32_t off, len; } ImgEnt;
static const ImgEnt *g_ents; static uint32_t g_n; static const uint8_t *g_data;
typedef void *(__cdecl *CreateVObj_t)(void *desc);
static CreateVObj_t o_create;
typedef void *(__cdecl *Malloc_t)(size_t);
typedef void (__cdecl *Free_t)(void *);

static uint32_t fnv_upper_base(const char *p)
{
    const char *b = p, *q; uint32_t h = 2166136261u;
    for (q = p; *q; q++) if (*q == '\\' || *q == '/') b = q + 1;
    for (q = b; *q; q++) { uint8_t c = (uint8_t)*q; if (c >= 'a' && c <= 'z') c -= 32; h = (h ^ c) * 16777619u; }
    return h;
}

static void decode(const uint8_t *s, uint32_t n, uint8_t *out, int w, int h)
{
    uint32_t i = 0; int x = 0, y = 0;
    memset(out, 0, (size_t)w * h);
    while (y < h && i < n) {
        uint8_t b = s[i++];
        if (b == 0) { y++; x = 0; continue; }
        if (b & 0x80) { x += b & 0x7f; continue; }
        if (x + b <= w && i + b <= n) memcpy(out + (size_t)y * w + x, s + i, b);
        i += b; x += b;
    }
}

static uint32_t encode(const uint8_t *px, int w, int h, uint8_t *o)
{
    uint32_t k = 0; int y, x;
    for (y = 0; y < h; y++) {
        const uint8_t *r = px + (size_t)y * w;
        x = 0;
        while (x < w) {
            int n = 0;
            if (r[x] == 0) {
                while (x + n < w && r[x + n] == 0 && n < 127) n++;
                o[k++] = (uint8_t)(0x80 | n);
            } else {
                while (x + n < w && r[x + n] != 0 && n < 127) n++;
                o[k++] = (uint8_t)n; memcpy(o + k, r + x, n); k += n;
            }
            x += n;
        }
        o[k++] = 0;
    }
    return k;
}

static void apply_diff(uint8_t *px, uint32_t total, const uint8_t *d, uint32_t n)
{
    uint32_t i = 0, pos = 0;
    while (i < n) {
        uint32_t skip = 0, lit = 0, sh = 0, j; uint8_t b;
        do { b = d[i++]; skip |= (uint32_t)(b & 0x7f) << sh; sh += 7; } while (b & 0x80 && i < n);
        sh = 0;
        do { b = d[i++]; lit |= (uint32_t)(b & 0x7f) << sh; sh += 7; } while (b & 0x80 && i < n);
        pos += skip;
        for (j = 0; j < lit && pos < total && i < n; j++) px[pos++] ^= d[i++];
    }
}

static void patch_vobj(uint8_t *vo, uint32_t hash)
{
    uint16_t cnt = *(uint16_t *)(vo + VO_COUNT), s;
    uint8_t *pix = *(uint8_t **)(vo + VO_PIXDATA);
    ETRLE *et = *(ETRLE **)(vo + VO_ETRLE);
    uint32_t i, need = 0, k = 0, any = 0;
    uint8_t *nb, *tmp = 0; size_t tmpcap = 0;
    const ImgEnt *hit[256];
    if (!pix || !et || cnt == 0 || cnt > 256) return;
    memset(hit, 0, sizeof hit);
    for (i = 0; i < g_n; i++)
        if (g_ents[i].hash == hash && g_ents[i].sub < cnt && et[g_ents[i].sub].w == g_ents[i].w && et[g_ents[i].sub].h == g_ents[i].h) {
            hit[g_ents[i].sub] = &g_ents[i]; any = 1;
        }
    if (!any) return;
    for (s = 0; s < cnt; s++)
        need += hit[s] ? (uint32_t)et[s].h * (et[s].w + et[s].w / 127 + 3) : et[s].len;
    nb = ((Malloc_t)A_MALLOC)(need + 16);
    if (!nb) return;
    for (s = 0; s < cnt; s++) {
        if (hit[s]) {
            size_t sz = (size_t)et[s].w * et[s].h;
            if (sz > tmpcap) { free(tmp); tmp = malloc(sz); tmpcap = tmp ? sz : 0; }
            if (!tmp) { memcpy(nb + k, pix + et[s].off, et[s].len); et[s].off = k; k += et[s].len; continue; }
            decode(pix + et[s].off, et[s].len, tmp, et[s].w, et[s].h);
            apply_diff(tmp, (uint32_t)sz, g_data + hit[s]->off, hit[s]->len);
            et[s].len = encode(tmp, et[s].w, et[s].h, nb + k);
            et[s].off = k; k += et[s].len;
        } else {
            memcpy(nb + k, pix + et[s].off, et[s].len); et[s].off = k; k += et[s].len;
        }
    }
    free(tmp);
    /* 元のバッファはゲームの malloc で取られたもの（GetETRLEImageData）。新しい方は DeleteVideoObject が解放する */
    *(uint8_t **)(vo + VO_PIXDATA) = nb;
    ((Free_t)A_FREE)(pix);
    *(uint32_t *)(vo + VO_SIZE) = k;
    logf_("img: %08x %u 枚", hash, cnt);
}

static void *__cdecl h_create(void *desc)
{
    uint8_t *vo = o_create(desc);
    if (vo && (*(uint32_t *)desc & 0x40)) patch_vobj(vo, fnv_upper_base((const char *)desc + 4));
    return vo;
}

void img_init(void)
{
    uint32_t len;
    const uint8_t *p = patch_section('IMGP', &len);
    if (!p || len < 4) return;
    g_n = *(const uint32_t *)p; g_ents = (const ImgEnt *)(p + 4); g_data = p + 4 + g_n * sizeof(ImgEnt);
    if (memcmp((void *)A_CREATEVOBJ, "\x83\xec\x10\x53\x56\x57", 6)) { logf_("img: CreateVideoObject が違う"); return; }
    o_create = (CreateVObj_t)make_tramp(A_CREATEVOBJ, 6);
    hook_jmp(A_CREATEVOBJ, h_create);
    logf_("img: %u 枚の差", g_n);
}
