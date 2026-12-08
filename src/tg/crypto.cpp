/* crypto.cpp - SHA1/SHA256/AES-IGE/AES-CTR/bignum Montgomery/RSA for MTProto */
#include "crypto.h"
#include <string.h>
#include <windows.h>
#include <wincrypt.h>

/* ================================================================== SHA1 */

static uint32_t rotl32(uint32_t x, int n) { return (x << n) | (x >> (32 - n)); }

static void sha1_block(uint32_t h[5], const uint8_t* p)
{
    uint32_t w[80];
    uint32_t a, b, c, d, e, t;
    int i;

    for (i = 0; i < 16; i++)
        w[i] = ((uint32_t)p[4 * i] << 24) | ((uint32_t)p[4 * i + 1] << 16) |
               ((uint32_t)p[4 * i + 2] << 8) | p[4 * i + 3];
    for (i = 16; i < 80; i++)
        w[i] = rotl32(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);

    a = h[0]; b = h[1]; c = h[2]; d = h[3]; e = h[4];

    for (i = 0; i < 80; i++) {
        uint32_t f, k;
        if (i < 20)      { f = (b & c) | ((~b) & d);        k = 0x5A827999; }
        else if (i < 40) { f = b ^ c ^ d;                    k = 0x6ED9EBA1; }
        else if (i < 60) { f = (b & c) | (b & d) | (c & d);  k = 0x8F1BBCDC; }
        else             { f = b ^ c ^ d;                    k = 0xCA62C1D6; }
        t = rotl32(a, 5) + f + e + k + w[i];
        e = d; d = c; c = rotl32(b, 30); b = a; a = t;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
}

void sha1(const uint8_t* data, int len, uint8_t out[20])
{
    uint32_t h[5] = { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0 };
    uint8_t tail[128];
    uint64_t total = (uint64_t)len * 8;
    int off = 0, rem, padlen, i;

    while (off + 64 <= len) { sha1_block(h, data + off); off += 64; }
    rem = len - off;
    memcpy(tail, data + off, rem);
    tail[rem++] = 0x80;
    padlen = (rem <= 56) ? 64 : 128;
    memset(tail + rem, 0, padlen - rem);
    for (i = 0; i < 8; i++) tail[padlen - 1 - i] = (uint8_t)(total >> (8 * i));
    sha1_block(h, tail);
    if (padlen == 128) sha1_block(h, tail + 64);

    for (i = 0; i < 5; i++) {
        out[4 * i]     = (uint8_t)(h[i] >> 24);
        out[4 * i + 1] = (uint8_t)(h[i] >> 16);
        out[4 * i + 2] = (uint8_t)(h[i] >> 8);
        out[4 * i + 3] = (uint8_t)(h[i]);
    }
}

/* ================================================================== SHA256 */

static const uint32_t k256[64] = {
    0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
    0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
    0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
    0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
    0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
    0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
    0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
    0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
};

static uint32_t rotr32(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

static void sha256_block(uint32_t h[8], const uint8_t* p)
{
    uint32_t w[64], a, b, c, d, e, f, g, hh, t1, t2;
    int i;

    for (i = 0; i < 16; i++)
        w[i] = ((uint32_t)p[4 * i] << 24) | ((uint32_t)p[4 * i + 1] << 16) |
               ((uint32_t)p[4 * i + 2] << 8) | p[4 * i + 3];
    for (i = 16; i < 64; i++) {
        uint32_t s0 = rotr32(w[i - 15], 7) ^ rotr32(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = rotr32(w[i - 2], 17) ^ rotr32(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    a = h[0]; b = h[1]; c = h[2]; d = h[3];
    e = h[4]; f = h[5]; g = h[6]; hh = h[7];

    for (i = 0; i < 64; i++) {
        uint32_t S1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t S0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        t1 = hh + S1 + ch + k256[i] + w[i];
        t2 = S0 + maj;
        hh = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d;
    h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
}

void sha256(const uint8_t* data, int len, uint8_t out[32])
{
    uint32_t h[8] = {
        0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,
        0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19
    };
    uint8_t tail[128];
    uint64_t total = (uint64_t)len * 8;
    int off = 0, rem, padlen, i;

    while (off + 64 <= len) { sha256_block(h, data + off); off += 64; }
    rem = len - off;
    memcpy(tail, data + off, rem);
    tail[rem++] = 0x80;
    padlen = (rem <= 56) ? 64 : 128;
    memset(tail + rem, 0, padlen - rem);
    for (i = 0; i < 8; i++) tail[padlen - 1 - i] = (uint8_t)(total >> (8 * i));
    sha256_block(h, tail);
    if (padlen == 128) sha256_block(h, tail + 64);

    for (i = 0; i < 8; i++) {
        out[4 * i]     = (uint8_t)(h[i] >> 24);
        out[4 * i + 1] = (uint8_t)(h[i] >> 16);
        out[4 * i + 2] = (uint8_t)(h[i] >> 8);
        out[4 * i + 3] = (uint8_t)(h[i]);
    }
}

/* ================================================================== AES */

static uint8_t sbox[256], isbox[256];
static int aes_tables_ready = 0;

static uint8_t gf_mul(uint8_t a, uint8_t b)
{
    uint8_t r = 0;
    while (b) {
        if (b & 1) r ^= a;
        a = (uint8_t)((a << 1) ^ ((a & 0x80) ? 0x1b : 0));
        b >>= 1;
    }
    return r;
}

static void aes_tables(void)
{
    int i, j;
    if (aes_tables_ready) return;
    sbox[0] = 0x63;
    isbox[0x63] = 0;
    for (i = 1; i < 256; i++) {
        uint8_t inv = 0;
        for (j = 1; j < 256; j++) {
            if (gf_mul((uint8_t)i, (uint8_t)j) == 1) { inv = (uint8_t)j; break; }
        }
        {
            uint8_t s = inv;
            uint8_t r = s ^
                (uint8_t)(((s << 1) | (s >> 7)) & 0xff) ^
                (uint8_t)(((s << 2) | (s >> 6)) & 0xff) ^
                (uint8_t)(((s << 3) | (s >> 5)) & 0xff) ^
                (uint8_t)(((s << 4) | (s >> 4)) & 0xff) ^ 0x63;
            sbox[i] = r;
            isbox[r] = (uint8_t)i;
        }
    }
    aes_tables_ready = 1;
}

static uint32_t sub_word(uint32_t w)
{
    return ((uint32_t)sbox[(w >> 24) & 0xff] << 24) |
           ((uint32_t)sbox[(w >> 16) & 0xff] << 16) |
           ((uint32_t)sbox[(w >> 8) & 0xff] << 8) |
           (uint32_t)sbox[w & 0xff];
}

void aes_setkey(AesKey* k, const uint8_t* key, int keylen)
{
    static const uint8_t rcon[11] = { 0,1,2,4,8,16,32,64,128,27,54 };
    uint32_t w[60];
    int nk = keylen / 4;
    int nr = nk + 6;
    int total = 4 * (nr + 1);
    int i;

    aes_tables();
    for (i = 0; i < nk; i++)
        w[i] = ((uint32_t)key[4 * i] << 24) | ((uint32_t)key[4 * i + 1] << 16) |
               ((uint32_t)key[4 * i + 2] << 8) | key[4 * i + 3];
    for (i = nk; i < total; i++) {
        uint32_t t = w[i - 1];
        if (i % nk == 0) {
            t = (t << 8) | (t >> 24);
            t = sub_word(t) ^ ((uint32_t)rcon[i / nk] << 24);
        } else if (nk > 6 && i % nk == 4) {
            t = sub_word(t);
        }
        w[i] = w[i - nk] ^ t;
    }
    k->nr = nr;
    for (i = 0; i < total; i++) {
        k->rk[4 * i]     = (uint8_t)(w[i] >> 24);
        k->rk[4 * i + 1] = (uint8_t)(w[i] >> 16);
        k->rk[4 * i + 2] = (uint8_t)(w[i] >> 8);
        k->rk[4 * i + 3] = (uint8_t)w[i];
    }
}

static void add_round_key(uint8_t* s, const uint8_t* rk)
{
    int i;
    for (i = 0; i < 16; i++) s[i] ^= rk[i];
}

static void sub_bytes(uint8_t* s)
{
    int i;
    for (i = 0; i < 16; i++) s[i] = sbox[s[i]];
}

static void inv_sub_bytes(uint8_t* s)
{
    int i;
    for (i = 0; i < 16; i++) s[i] = isbox[s[i]];
}

static void shift_rows(uint8_t* s)
{
    uint8_t t[16];
    int r, c;
    for (r = 0; r < 4; r++)
        for (c = 0; c < 4; c++)
            t[r + 4 * c] = s[r + 4 * ((c + r) & 3)];
    memcpy(s, t, 16);
}

static void inv_shift_rows(uint8_t* s)
{
    uint8_t t[16];
    int r, c;
    for (r = 0; r < 4; r++)
        for (c = 0; c < 4; c++)
            t[r + 4 * c] = s[r + 4 * ((c - r + 4) & 3)];
    memcpy(s, t, 16);
}

static void mix_columns(uint8_t* s)
{
    int c;
    for (c = 0; c < 4; c++) {
        uint8_t* p = s + 4 * c;
        uint8_t a0 = p[0], a1 = p[1], a2 = p[2], a3 = p[3];
        p[0] = (uint8_t)(gf_mul(a0, 2) ^ gf_mul(a1, 3) ^ a2 ^ a3);
        p[1] = (uint8_t)(a0 ^ gf_mul(a1, 2) ^ gf_mul(a2, 3) ^ a3);
        p[2] = (uint8_t)(a0 ^ a1 ^ gf_mul(a2, 2) ^ gf_mul(a3, 3));
        p[3] = (uint8_t)(gf_mul(a0, 3) ^ a1 ^ a2 ^ gf_mul(a3, 2));
    }
}

static void inv_mix_columns(uint8_t* s)
{
    int c;
    for (c = 0; c < 4; c++) {
        uint8_t* p = s + 4 * c;
        uint8_t a0 = p[0], a1 = p[1], a2 = p[2], a3 = p[3];
        p[0] = (uint8_t)(gf_mul(a0, 14) ^ gf_mul(a1, 11) ^ gf_mul(a2, 13) ^ gf_mul(a3, 9));
        p[1] = (uint8_t)(gf_mul(a0, 9) ^ gf_mul(a1, 14) ^ gf_mul(a2, 11) ^ gf_mul(a3, 13));
        p[2] = (uint8_t)(gf_mul(a0, 13) ^ gf_mul(a1, 9) ^ gf_mul(a2, 14) ^ gf_mul(a3, 11));
        p[3] = (uint8_t)(gf_mul(a0, 11) ^ gf_mul(a1, 13) ^ gf_mul(a2, 9) ^ gf_mul(a3, 14));
    }
}

void aes_encrypt(const AesKey* k, const uint8_t in[16], uint8_t out[16])
{
    uint8_t s[16];
    int r;
    memcpy(s, in, 16);
    add_round_key(s, k->rk);
    for (r = 1; r < k->nr; r++) {
        sub_bytes(s);
        shift_rows(s);
        mix_columns(s);
        add_round_key(s, k->rk + 16 * r);
    }
    sub_bytes(s);
    shift_rows(s);
    add_round_key(s, k->rk + 16 * k->nr);
    memcpy(out, s, 16);
}

void aes_decrypt(const AesKey* k, const uint8_t in[16], uint8_t out[16])
{
    uint8_t s[16];
    int r;
    memcpy(s, in, 16);
    add_round_key(s, k->rk + 16 * k->nr);
    for (r = k->nr - 1; r >= 1; r--) {
        inv_shift_rows(s);
        inv_sub_bytes(s);
        add_round_key(s, k->rk + 16 * r);
        inv_mix_columns(s);
    }
    inv_shift_rows(s);
    inv_sub_bytes(s);
    add_round_key(s, k->rk);
    memcpy(out, s, 16);
}

void aes_ige_encrypt(const uint8_t* key, const uint8_t* iv, uint8_t* data, int len)
{
    AesKey k;
    uint8_t c[16], p[16];
    int i;

    aes_setkey(&k, key, 32);
    memcpy(c, iv, 16);
    memcpy(p, iv + 16, 16);

    for (i = 0; i + 16 <= len; i += 16) {
        uint8_t block[16], out[16], plain[16];
        int j;
        memcpy(block, data + i, 16);
        memcpy(plain, data + i, 16);
        for (j = 0; j < 16; j++) block[j] ^= c[j];
        aes_encrypt(&k, block, out);
        for (j = 0; j < 16; j++) out[j] ^= p[j];
        memcpy(data + i, out, 16);
        memcpy(p, plain, 16);
        memcpy(c, out, 16);
    }
}

void aes_ige_decrypt(const uint8_t* key, const uint8_t* iv, uint8_t* data, int len)
{
    AesKey k;
    uint8_t c[16], p[16];
    int i;

    aes_setkey(&k, key, 32);
    memcpy(c, iv, 16);
    memcpy(p, iv + 16, 16);

    for (i = 0; i + 16 <= len; i += 16) {
        uint8_t block[16], out[16];
        int j;
        memcpy(block, data + i, 16);
        memcpy(out, block, 16);   /* ciphertext block saved as next prev c */
        for (j = 0; j < 16; j++) block[j] ^= p[j];
        aes_decrypt(&k, block, block);
        for (j = 0; j < 16; j++) block[j] ^= c[j];
        memcpy(data + i, block, 16);
        memcpy(p, data + i, 16);
        memcpy(c, out, 16);
    }
}

void aes_ctr_init(AesCtr* c, const uint8_t* key, const uint8_t* iv)
{
    aes_setkey(&c->k, key, 32);
    memcpy(c->ctr, iv, 16);
    c->pos = 16;
}

static void ctr_inc(uint8_t* c)
{
    int i;
    for (i = 15; i >= 0; i--) {
        if (++c[i]) break;
    }
}

void aes_ctr_crypt(AesCtr* c, uint8_t* data, int len)
{
    int i;
    for (i = 0; i < len; i++) {
        if (c->pos >= 16) {
            aes_encrypt(&c->k, c->ctr, c->ks);
            ctr_inc(c->ctr);
            c->pos = 0;
        }
        data[i] ^= c->ks[c->pos++];
    }
}

/* ================================================================== bignum */

static void bn_trim(BN* a)
{
    while (a->n > 0 && a->d[a->n - 1] == 0) a->n--;
}

void bn_zero(BN* a)
{
    memset(a->d, 0, sizeof(a->d));
    a->n = 0;
}

void bn_from_bytes(BN* a, const uint8_t* be, int len)
{
    int i;
    bn_zero(a);
    for (i = 0; i < len; i++) {
        int bitpos = (len - 1 - i) * 8;
        int limb = bitpos / 32;
        int off = bitpos % 32;
        if (limb < BN_LIMBS) a->d[limb] |= (uint32_t)be[i] << off;
    }
    a->n = (len + 3) / 4;
    if (a->n > BN_LIMBS) a->n = BN_LIMBS;
    bn_trim(a);
}

void bn_to_bytes(const BN* a, uint8_t* be, int len)
{
    int i;
    for (i = 0; i < len; i++) {
        int bitpos = (len - 1 - i) * 8;
        int limb = bitpos / 32;
        int off = bitpos % 32;
        be[i] = (limb < BN_LIMBS) ? (uint8_t)(a->d[limb] >> off) : 0;
    }
}

int bn_bits(const BN* a)
{
    uint32_t v;
    int b = 0;
    if (a->n <= 0) return 0;
    v = a->d[a->n - 1];
    while (v) { b++; v >>= 1; }
    return (a->n - 1) * 32 + b;
}

static int cmp_arr(const uint32_t* a, const uint32_t* b, int n)
{
    int i;
    for (i = n - 1; i >= 0; i--) {
        if (a[i] != b[i]) return (a[i] > b[i]) ? 1 : -1;
    }
    return 0;
}

struct MontCtx {
    const BN* N;
    uint32_t n0inv;
    BN R2;
    int n;
};

static void mont_init(MontCtx* c, const BN* N)
{
    uint32_t x = 1;
    BN r;
    int i, j;

    c->N = N;
    c->n = N->n;

    for (i = 0; i < 5; i++) x = x * (2 - N->d[0] * x);
    c->n0inv = (uint32_t)(0 - x);

    bn_zero(&r);
    r.d[0] = 1;
    r.n = 1;
    for (i = 0; i < 64 * c->n; i++) {
        uint32_t carry = 0;
        for (j = 0; j < c->n; j++) {
            uint32_t nv = (r.d[j] << 1) | carry;
            carry = r.d[j] >> 31;
            r.d[j] = nv;
        }
        if (carry || cmp_arr(r.d, N->d, c->n) >= 0) {
            uint32_t borrow = 0;
            for (j = 0; j < c->n; j++) {
                uint64_t sub = (uint64_t)N->d[j] + borrow;
                uint32_t cur = r.d[j];
                r.d[j] = cur - (uint32_t)sub;
                borrow = ((uint64_t)cur < sub) ? 1 : 0;
            }
        }
    }
    c->R2 = r;
}

static void mont_mul(const MontCtx* c, const BN* a, const BN* b, BN* out)
{
    int n = c->n;
    uint32_t t[2 * BN_LIMBS + 4];
    int i, j;

    memset(t, 0, sizeof(uint32_t) * (2 * n + 2));

    for (i = 0; i < n; i++) {
        uint64_t carry = 0;
        uint32_t ai = a->d[i];
        if (ai) {
            for (j = 0; j < n; j++) {
                uint64_t uv = (uint64_t)ai * b->d[j] + t[i + j] + carry;
                t[i + j] = (uint32_t)uv;
                carry = uv >> 32;
            }
        }
        t[i + n] = (uint32_t)carry;
    }

    for (i = 0; i < n; i++) {
        uint32_t m = t[i] * c->n0inv;
        uint64_t carry = 0;
        if (m) {
            for (j = 0; j < n; j++) {
                uint64_t uv = (uint64_t)m * c->N->d[j] + t[i + j] + carry;
                t[i + j] = (uint32_t)uv;
                carry = uv >> 32;
            }
        }
        {
            int k = i + n;
            while (carry && k < 2 * n + 2) {
                uint64_t uv = (uint64_t)t[k] + carry;
                t[k] = (uint32_t)uv;
                carry = uv >> 32;
                k++;
            }
        }
    }

    {
        int ge;
        if (t[2 * n] != 0) ge = 1;
        else ge = (cmp_arr(t + n, c->N->d, n) >= 0);
        for (j = 0; j < n; j++) out->d[j] = t[n + j];
        if (ge) {
            uint32_t borrow = 0;
            for (j = 0; j < n; j++) {
                uint64_t sub = (uint64_t)c->N->d[j] + borrow;
                uint32_t cur = out->d[j];
                out->d[j] = cur - (uint32_t)sub;
                borrow = ((uint64_t)cur < sub) ? 1 : 0;
            }
        }
        out->n = n;
        bn_trim(out);
    }
}

void bn_modpow(const BN* base, const BN* exp, const BN* mod, BN* out)
{
    MontCtx c;
    BN one, R, bm, res, tmp;
    int bits, i;

    mont_init(&c, mod);
    bn_zero(&one);
    one.d[0] = 1;
    one.n = 1;

    mont_mul(&c, &c.R2, &one, &R);
    mont_mul(&c, base, &c.R2, &bm);

    res = R;
    bits = bn_bits(exp);
    for (i = bits - 1; i >= 0; i--) {
        mont_mul(&c, &res, &res, &tmp);
        res = tmp;
        if ((exp->d[i / 32] >> (i % 32)) & 1) {
            mont_mul(&c, &res, &bm, &tmp);
            res = tmp;
        }
    }
    mont_mul(&c, &res, &one, out);
}

/* ================================================================== RSA / DER */

static int der_tlv(const uint8_t* p, int len, uint8_t* tag, int* vlen, const uint8_t** val, int* total)
{
    int l, hdr, i;
    if (len < 2) return -1;
    *tag = p[0];
    l = p[1];
    hdr = 2;
    if (l & 0x80) {
        int k = l & 0x7f;
        if (k < 1 || k > 3 || len < 2 + k) return -1;
        l = 0;
        for (i = 0; i < k; i++) l = (l << 8) | p[2 + i];
        hdr = 2 + k;
    }
    if (l < 0 || hdr + l > len) return -1;
    *vlen = l;
    *val = p + hdr;
    *total = hdr + l;
    return 0;
}

int der_rsa_pubkey(const uint8_t* der, int len, RsaPub* out)
{
    uint8_t tag;
    int vlen, total, vlen2, total2;
    const uint8_t* val;
    const uint8_t* val2;

    if (der_tlv(der, len, &tag, &vlen, &val, &total) != 0 || tag != 0x30) return -1;
    if (der_tlv(val, vlen, &tag, &vlen2, &val2, &total2) != 0 || tag != 0x02) return -1;
    bn_from_bytes(&out->n, val2, vlen2);
    val += total2;
    vlen -= total2;
    if (der_tlv(val, vlen, &tag, &vlen2, &val2, &total2) != 0 || tag != 0x02) return -1;
    bn_from_bytes(&out->e, val2, vlen2);
    return 0;
}

void rsa_encrypt(const RsaPub* key, const uint8_t* in, int inlen, uint8_t* out, int outlen)
{
    BN m, c;
    bn_from_bytes(&m, in, inlen);
    bn_modpow(&m, &key->e, &key->n, &c);
    bn_to_bytes(&c, out, outlen);
}

/* ================================================================== random + factoring */

void rnd_bytes(uint8_t* buf, int len)
{
    HCRYPTPROV prov = 0;
    static int warned = 0;
    if (CryptAcquireContextW(&prov, NULL, NULL, PROV_RSA_FULL,
                             CRYPT_VERIFYCONTEXT | CRYPT_SILENT)) {
        CryptGenRandom(prov, (DWORD)len, buf);
        CryptReleaseContext(prov, 0);
        return;
    }
    if (!warned) { warned = 1; }
    {
        int i;
        for (i = 0; i < len; i++) buf[i] = (uint8_t)(rand() ^ (rand() >> 7) ^ (GetTickCount() >> (i & 7)));
    }
}

uint64_t gcd64(uint64_t a, uint64_t b)
{
    while (b) { uint64_t t = a % b; a = b; b = t; }
    return a;
}

uint64_t mulmod64(uint64_t a, uint64_t b, uint64_t m)
{
    uint64_t r = 0;
    a %= m;
    while (b) {
        if (b & 1) {
            r += a;
            if (r >= m || r < a) r -= m;
        }
        a <<= 1;
        if (a >= m) a -= m;
        b >>= 1;
    }
    return r;
}

static uint64_t pollard_rho(uint64_t n)
{
    uint64_t c;
    if (!(n & 1)) return 2;
    for (c = 1; c < 200; c++) {
        uint64_t x = 2, y = 2, d = 1;
        int guard = 0;
        while (d == 1 && guard++ < 4000000) {
            x = (mulmod64(x, x, n) + c) % n;
            y = (mulmod64(y, y, n) + c) % n;
            y = (mulmod64(y, y, n) + c) % n;
            d = gcd64(x > y ? x - y : y - x, n);
        }
        if (d != 1 && d != n) return d;
    }
    return 0;
}

uint64_t factor_pq(uint64_t pq, uint64_t* p, uint64_t* q)
{    static const uint32_t primes[] = {
        2,3,5,7,11,13,17,19,23,29,31,37,41,43,47,53,59,61,67,71,73,79,83,89,97
    };
    uint64_t f = 0;
    int i;

    for (i = 0; i < (int)(sizeof(primes) / sizeof(primes[0])); i++) {
        if (pq % primes[i] == 0) { f = primes[i]; break; }
    }
    if (!f) f = pollard_rho(pq);
    if (!f || f == pq) return 0;

    *p = f;
    *q = pq / f;
    if (*p > *q) { uint64_t t = *p; *p = *q; *q = t; }
    return 1;
}

/* debug helpers (used by local tests) */
void dbg_r2(const BN* mod, BN* out) { MontCtx c; mont_init(&c, mod); *out = c.R2; }
void dbg_montmul(const BN* mod, const BN* a, const BN* b, BN* out) { MontCtx c; mont_init(&c, mod); mont_mul(&c, a, b, out); }
/* ================================================================== SHA512 */

#include "sha512_k.h"

static uint64_t rotr64(uint64_t x, int n) { return (x >> n) | (x << (64 - n)); }

static void sha512_block(uint64_t h[8], const uint8_t* p)
{
    uint64_t w[80], a, b, c, d, e, f, g, hh, t1, t2;
    int i;
    for (i = 0; i < 16; i++) {
        w[i] = ((uint64_t)p[8 * i] << 56) | ((uint64_t)p[8 * i + 1] << 48) |
               ((uint64_t)p[8 * i + 2] << 40) | ((uint64_t)p[8 * i + 3] << 32) |
               ((uint64_t)p[8 * i + 4] << 24) | ((uint64_t)p[8 * i + 5] << 16) |
               ((uint64_t)p[8 * i + 6] << 8) | (uint64_t)p[8 * i + 7];
    }
    for (i = 16; i < 80; i++) {
        uint64_t s0 = rotr64(w[i - 15], 1) ^ rotr64(w[i - 15], 8) ^ (w[i - 15] >> 7);
        uint64_t s1 = rotr64(w[i - 2], 19) ^ rotr64(w[i - 2], 61) ^ (w[i - 2] >> 6);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    a = h[0]; b = h[1]; c = h[2]; d = h[3]; e = h[4]; f = h[5]; g = h[6]; hh = h[7];
    for (i = 0; i < 80; i++) {
        uint64_t S1 = rotr64(e, 14) ^ rotr64(e, 18) ^ rotr64(e, 41);
        uint64_t ch = (e & f) ^ (~e & g);
        uint64_t S0 = rotr64(a, 28) ^ rotr64(a, 34) ^ rotr64(a, 39);
        uint64_t maj = (a & b) ^ (a & c) ^ (b & c);
        t1 = hh + S1 + ch + K512[i] + w[i];
        t2 = S0 + maj;
        hh = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d;
    h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
}

void sha512(const uint8_t* data, int len, uint8_t out[64])
{
    uint64_t h[8];
    uint8_t tail[256];
    uint64_t total = (uint64_t)len * 8;
    int off = 0, rem, padlen, i;

    memcpy(h, H512, sizeof(h));
    while (off + 128 <= len) { sha512_block(h, data + off); off += 128; }
    rem = len - off;
    memcpy(tail, data + off, rem);
    tail[rem++] = 0x80;
    padlen = (rem <= 112) ? 128 : 256;
    memset(tail + rem, 0, padlen - rem);
    for (i = 0; i < 8; i++) tail[padlen - 1 - i] = (uint8_t)(total >> (8 * i));
    sha512_block(h, tail);
    if (padlen == 256) sha512_block(h, tail + 128);
    for (i = 0; i < 8; i++) {
        out[8 * i]     = (uint8_t)(h[i] >> 56);
        out[8 * i + 1] = (uint8_t)(h[i] >> 48);
        out[8 * i + 2] = (uint8_t)(h[i] >> 40);
        out[8 * i + 3] = (uint8_t)(h[i] >> 32);
        out[8 * i + 4] = (uint8_t)(h[i] >> 24);
        out[8 * i + 5] = (uint8_t)(h[i] >> 16);
        out[8 * i + 6] = (uint8_t)(h[i] >> 8);
        out[8 * i + 7] = (uint8_t)(h[i]);
    }
}

void hmac_sha512(const uint8_t* key, int keylen, const uint8_t* data, int len, uint8_t out[64])
{
    uint8_t k[128], ipad[128], opad[128], inner[64];
    uint8_t* buf;
    int i;

    memset(k, 0, sizeof(k));
    if (keylen > 128) sha512(key, keylen, k);
    else memcpy(k, key, keylen);

    for (i = 0; i < 128; i++) {
        ipad[i] = (uint8_t)(k[i] ^ 0x36);
        opad[i] = (uint8_t)(k[i] ^ 0x5c);
    }
    buf = (uint8_t*)malloc(128 + len);
    if (!buf) { memset(out, 0, 64); return; }
    memcpy(buf, ipad, 128);
    memcpy(buf + 128, data, len);
    sha512(buf, 128 + len, inner);
    free(buf);

    buf = (uint8_t*)malloc(128 + 64);
    if (!buf) { memset(out, 0, 64); return; }
    memcpy(buf, opad, 128);
    memcpy(buf + 128, inner, 64);
    sha512(buf, 192, out);
    free(buf);
}

void pbkdf2_sha512(const uint8_t* pw, int plen, const uint8_t* salt, int slen,
                   int iterations, uint8_t* out, int outlen)
{
    uint8_t u[64], t[64], sb[1024];
    int block = 1, done = 0, i, j;

    while (done < outlen) {
        int use = outlen - done;
        if (use > 64) use = 64;
        memcpy(sb, salt, slen);
        sb[slen]     = (uint8_t)(block >> 24);
        sb[slen + 1] = (uint8_t)(block >> 16);
        sb[slen + 2] = (uint8_t)(block >> 8);
        sb[slen + 3] = (uint8_t)(block);
        hmac_sha512(pw, plen, sb, slen + 4, u);
        memcpy(t, u, 64);
        for (j = 1; j < iterations; j++) {
            hmac_sha512(pw, plen, u, 64, u);
            for (i = 0; i < 64; i++) t[i] ^= u[i];
        }
        memcpy(out + done, t, use);
        done += use;
        block++;
    }
}

/* ================================================================== BN extras */

int bn_cmp_bn(const BN* a, const BN* b)
{
    int n = a->n > b->n ? a->n : b->n;
    int i;
    for (i = n - 1; i >= 0; i--) {
        uint32_t x = (i < a->n) ? a->d[i] : 0;
        uint32_t y = (i < b->n) ? b->d[i] : 0;
        if (x != y) return x > y ? 1 : -1;
    }
    return 0;
}

void bn_from_u64(BN* a, uint64_t v)
{
    bn_zero(a);
    a->d[0] = (uint32_t)v;
    a->d[1] = (uint32_t)(v >> 32);
    a->n = 2;
    bn_trim(a);
}

void bn_add(const BN* a, const BN* b, BN* out)
{
    int n = a->n > b->n ? a->n : b->n;
    uint64_t carry = 0;
    int i;
    for (i = 0; i < n; i++) {
        uint64_t v = carry;
        if (i < a->n) v += a->d[i];
        if (i < b->n) v += b->d[i];
        out->d[i] = (uint32_t)v;
        carry = v >> 32;
    }
    out->d[n] = (uint32_t)carry;
    out->n = n + 1;
    bn_trim(out);
}

void bn_modsub(const BN* a, const BN* b, const BN* mod, BN* out)
{
    int n = mod->n;
    int i;
    if (bn_cmp_bn(a, b) >= 0) {
        uint32_t borrow = 0;
        for (i = 0; i < n; i++) {
            uint64_t sub = (uint64_t)b->d[i] + borrow;
            uint32_t cur = (i < a->n) ? a->d[i] : 0;
            out->d[i] = cur - (uint32_t)sub;
            borrow = ((uint64_t)cur < sub) ? 1 : 0;
        }
    } else {
        /* a + mod - b */
        uint64_t carry = 0;
        uint32_t borrow = 0;
        BN tmp;
        for (i = 0; i < n; i++) {
            uint64_t v = (uint64_t)((i < a->n) ? a->d[i] : 0) + mod->d[i] + carry;
            tmp.d[i] = (uint32_t)v;
            carry = v >> 32;
        }
        for (i = 0; i < n; i++) {
            uint64_t sub = (uint64_t)b->d[i] + borrow;
            uint32_t cur = tmp.d[i];
            out->d[i] = cur - (uint32_t)sub;
            borrow = ((uint64_t)cur < sub) ? 1 : 0;
        }
    }
    out->n = n;
    bn_trim(out);
}

void bn_modmul(const BN* a, const BN* b, const BN* mod, BN* out)
{
    MontCtx c;
    BN one, am, bm, prod;
    mont_init(&c, mod);
    bn_zero(&one);
    one.d[0] = 1;
    one.n = 1;
    mont_mul(&c, a, &c.R2, &am);
    mont_mul(&c, b, &c.R2, &bm);
    mont_mul(&c, &am, &bm, &prod);
    mont_mul(&c, &prod, &one, out);
}
void bn_mul(const BN* a, const BN* b, BN* out)
{
    int i, j;
    bn_zero(out);
    for (i = 0; i < a->n; i++) {
        uint64_t carry = 0;
        uint32_t ai = a->d[i];
        if (!ai) continue;
        for (j = 0; j < b->n; j++) {
            uint64_t uv = (uint64_t)ai * b->d[j] + out->d[i + j] + carry;
            out->d[i + j] = (uint32_t)uv;
            carry = uv >> 32;
        }
        out->d[i + b->n] = (uint32_t)carry;
    }
    out->n = a->n + b->n;
    bn_trim(out);
}