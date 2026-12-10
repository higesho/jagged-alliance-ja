/* 'I'（DAT 書庫の絵）: 絵の中の英語の見出しを、日本語の目印（東雲 12 で描き直される）に替える。
   形: u32 元の大きさ, u32 元の crc, u32 n, n 個の {名前[16], u32 枠の数, 枠 {u16 x, y, w, h, u32 長さ, 0 の続きを縮めた XOR（4 に揃える）}}。
   絵は PCX（8 ビット 1 面）。読み解いてから枠の中を XOR し、また縮めて書く。書庫の位置の表も書き直す */

static uint8_t *pcx_decode(const uint8_t *d, uint32_t n, int *bpl, int *h, uint32_t *end)
{
    int w;
    uint32_t p = 128, k = 0, tot;
    uint8_t *pix;
    if (n < 128 || d[0] != 0x0a || d[2] != 1 || d[3] != 8 || d[65] != 1) return NULL;
    w = *(const uint16_t*)(d + 8) - *(const uint16_t*)(d + 4) + 1;
    *h = *(const uint16_t*)(d + 10) - *(const uint16_t*)(d + 6) + 1;
    *bpl = *(const uint16_t*)(d + 66);
    if (w <= 0 || *h <= 0 || *bpl < w || *bpl > 4096 || *h > 4096) return NULL;
    tot = (uint32_t)*bpl * *h;
    pix = (uint8_t*)malloc(tot);
    while (k < tot) {           /* 行をまたぐ続きもそのまま次の行へ */
        uint8_t b, c = 1;
        if (p >= n) { free(pix); return NULL; }
        b = d[p++];
        if ((b & 0xc0) == 0xc0) { c = b & 0x3f; if (p >= n) { free(pix); return NULL; } b = d[p++]; }
        while (c-- && k < tot) pix[k++] = b;
    }
    *end = p;
    return pix;
}

static uint32_t pcx_encode_line(const uint8_t *s, int bpl, uint8_t *o)
{
    uint32_t n = 0;
    int x = 0;
    while (x < bpl) {
        int c = 1;
        while (x + c < bpl && c < 63 && s[x + c] == s[x]) c++;
        if (c > 1 || (s[x] & 0xc0) == 0xc0) o[n++] = (uint8_t)(0xc0 | c);
        o[n++] = s[x];
        x += c;
    }
    return n;
}

/* 0 の続きを縮めたもの（0, 数 = 0 が数個。ほかはそのまま）を n バイトに戻す */
static void unzero(const uint8_t *s, uint32_t sl, uint8_t *o, uint32_t n)
{
    uint32_t i = 0, k = 0;
    while (i < sl && k < n) {
        if (s[i] == 0 && i + 1 < sl) { uint32_t c = s[i + 1]; while (c-- && k < n) o[k++] = 0; i += 2; }
        else o[k++] = s[i++];
    }
    while (k < n) o[k++] = 0;
}

/* 1 枚の絵に手を入れる。新しい PCX を返す */
static uint8_t *patch_pcx(const uint8_t *d, uint32_t n, const uint8_t *r, uint32_t nrect, uint32_t *outlen, const uint8_t **rend)
{
    int bpl, h, y;
    uint32_t end, k, o;
    uint8_t *pix = pcx_decode(d, n, &bpl, &h, &end), *out, *tmp = NULL;
    for (k = 0; k < nrect; k++) {
        const uint16_t *q = (const uint16_t*)r;
        int x0 = q[0], y0 = q[1], w = q[2], hh = q[3], yy, xx;
        uint32_t cl = *(const uint32_t*)(r + 8);
        if (pix && x0 + w <= bpl && y0 + hh <= h) {
            tmp = (uint8_t*)realloc(tmp, (size_t)w * hh);
            unzero(r + 12, cl, tmp, (uint32_t)(w * hh));
            for (yy = 0; yy < hh; yy++)
                for (xx = 0; xx < w; xx++) pix[(y0 + yy) * bpl + x0 + xx] ^= tmp[yy * w + xx];
        }
        r += 12 + ((cl + 3) & ~3u);
    }
    *rend = r;
    free(tmp);
    if (!pix) return NULL;
    out = (uint8_t*)malloc(128 + (size_t)h * bpl * 2 + (n - end) + 16);
    memcpy(out, d, 128);
    o = 128;
    for (y = 0; y < h; y++) o += pcx_encode_line(pix + y * bpl, bpl, out + o);
    memcpy(out + o, d + end, n - end);
    o += n - end;
    free(pix);
    *outlen = o;
    return out;
}

static uint8_t *build_dat(const uint8_t *orig, uint32_t olen, const uint8_t *sec, uint32_t slen, uint32_t *outlen)
{
    uint32_t osz = ((const uint32_t*)sec)[0], ocrc = ((const uint32_t*)sec)[1], n = ((const uint32_t*)sec)[2];
    uint32_t mx, cnt, i, k, pos, cap;
    const uint8_t *r = sec + 12, *e = sec + slen;
    uint8_t **nd;
    uint32_t *nl;
    uint8_t *out;
    if (osz != olen || crc32(orig, olen) != ocrc || olen < 32) { dbg("dat mismatch\n"); return NULL; }
    mx = *(const uint32_t*)(orig + 16); cnt = *(const uint32_t*)(orig + 20);
    if (cnt > mx || 32 + mx * 32 > olen) return NULL;
    nd = (uint8_t**)calloc(cnt, sizeof *nd);
    nl = (uint32_t*)calloc(cnt, sizeof *nl);
    for (k = 0; k < n && r + 20 <= e; k++) {
        const char *nm = (const char*)r;
        uint32_t nrect = *(const uint32_t*)(r + 16);
        const uint8_t *next = r + 20;
        int done = 0;
        for (i = 0; i < cnt; i++) {
            const uint8_t *ent = orig + 32 + i * 32;
            uint32_t off = *(const uint32_t*)(ent + 16), sz = *(const uint32_t*)(ent + 20);
            if (_strnicmp((const char*)ent, nm, 16) || off + sz > olen || nd[i]) continue;
            nd[i] = patch_pcx(orig + off, sz, r + 20, nrect, &nl[i], &next);
            done = nd[i] != NULL;
            break;
        }
        if (!done) {   /* 見つからなければ枠を読み飛ばす */
            uint32_t q;
            next = r + 20;
            for (q = 0; q < nrect; q++) next += 12 + ((*(const uint32_t*)(next + 8) + 3) & ~3u);
            dbg("dat: %.16s not patched\n", nm);
        }
        r = next;
    }
    cap = olen;
    for (i = 0; i < cnt; i++) if (nd[i]) cap += nl[i];
    out = (uint8_t*)malloc(cap);
    pos = 32 + mx * 32;
    memcpy(out, orig, pos);
    for (i = 0; i < cnt; i++) {
        uint8_t *ent = out + 32 + i * 32;
        uint32_t off = *(const uint32_t*)(ent + 16), sz = *(const uint32_t*)(ent + 20);
        if (!sz && !off) continue;
        if (nd[i]) { memcpy(out + pos, nd[i], nl[i]); sz = nl[i]; free(nd[i]); }
        else memcpy(out + pos, orig + off, sz);
        *(uint32_t*)(ent + 16) = pos; *(uint32_t*)(ent + 20) = sz;
        pos += sz;
    }
    free(nd); free(nl);
    *outlen = pos;
    return out;
}
