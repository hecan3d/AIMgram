/* srp.cpp - Telegram cloud password SRP (SHA256/SHA512/PBKDF2 + 2048-bit modpow) */
#include "srp.h"
#include "crypto.h"
#include <string.h>
#include <stdlib.h>

static void cat_sha256(const uint8_t* a, int alen, const uint8_t* b, int blen,
                       const uint8_t* c, int clen, uint8_t out[32])
{
    uint8_t* buf = (uint8_t*)malloc(alen + blen + clen + 1);
    int n = 0;
    if (!buf) { memset(out, 0, 32); return; }
    if (alen) { memcpy(buf + n, a, alen); n += alen; }
    if (blen) { memcpy(buf + n, b, blen); n += blen; }
    if (clen) { memcpy(buf + n, c, clen); n += clen; }
    sha256(buf, n, out);
    free(buf);
}

static void pad256(const uint8_t* src, int len, uint8_t out[256])
{
    int pad = 256 - len;
    if (pad < 0) pad = 0;
    if (pad) memset(out, 0, pad);
    memcpy(out + pad, src + (len > 256 ? len - 256 : 0), len > 256 ? 256 : len);
}

int tg_srp_check(const uint8_t* p, int plen, int g,
                 const uint8_t* salt1, int s1len,
                 const uint8_t* salt2, int s2len,
                 const uint8_t* Braw, int Blen,
                 const char* password,
                 uint8_t A_out[256], uint8_t M1_out[32])
{
    uint8_t h1[32], h2[32], h3[64], xb[32];
    uint8_t ppad[256], gpad[256], bpad[256], apad[256], spad[256];
    uint8_t kb[32], K[32], sha_p[32], sha_g[32], sha_s1[32], sha_s2[32];
    uint8_t m1buf[32 * 3 + 256 + 256 + 32];
    uint8_t ab[256], sraw[256];
    uint8_t uraw[32];
    int i, tries, m1n = 0;
    int pwlen = (int)strlen(password);
    BN P, G, B, X, gx, kk, kgx, base, a, A, U, Ux, Exp, S;

    if (plen > 256 || Blen > 256) return -1;

    /* x = SHA256(salt2 || PBKDF2( SHA256(salt2 || SHA256(salt1||pw||salt1) || salt2), salt1, 100000) || salt2) */
    cat_sha256(salt1, s1len, (const uint8_t*)password, pwlen, salt1, s1len, h1);
    cat_sha256(salt2, s2len, h1, 32, salt2, s2len, h2);
    pbkdf2_sha512(h2, 32, salt1, s1len, 100000, h3, 64);
    cat_sha256(salt2, s2len, h3, 64, salt2, s2len, xb);

    bn_from_bytes(&P, p, plen);
    bn_from_u64(&G, (uint64_t)g);
    bn_from_bytes(&B, Braw, Blen);
    bn_from_bytes(&X, xb, 32);

    pad256(p, plen, ppad);
    {
        uint8_t gb[8];
        int gl = 0;
        uint32_t v = (uint32_t)g;
        for (i = 3; i >= 0; i--) gb[i] = (uint8_t)(v >> (8 * (3 - i)));
        gl = 4;
        pad256(gb, gl, gpad);
    }
    pad256(Braw, Blen, bpad);

    sha256(ppad, 256, sha_p);
    sha256(gpad, 256, sha_g);
    sha256(salt1, s1len, sha_s1);
    sha256(salt2, s2len, sha_s2);

    bn_modpow(&G, &X, &P, &gx);

    {
        uint8_t kbuf[512];
        memcpy(kbuf, ppad, 256);
        memcpy(kbuf + 256, gpad, 256);
        sha256(kbuf, 512, kb);
    }
    bn_from_bytes(&kk, kb, 32);
    bn_modmul(&kk, &gx, &P, &kgx);
    bn_modsub(&B, &kgx, &P, &base);

    for (tries = 0; tries < 8; tries++) {
        uint8_t rnd[256];
        BN diff;
        rnd_bytes(rnd, 256);
        bn_from_bytes(&a, rnd, 256);
        bn_modpow(&G, &a, &P, &A);
        if (bn_bits(&A) < 1985) continue;
        bn_modsub(&P, &A, &P, &diff);
        if (bn_bits(&diff) < 1985) continue;
        break;
    }
    if (bn_bits(&A) < 1985) return -1;

    bn_to_bytes(&A, apad, 256);

    {
        uint8_t ubuf[512];
        memcpy(ubuf, apad, 256);
        memcpy(ubuf + 256, bpad, 256);
        sha256(ubuf, 512, uraw);
    }
    bn_from_bytes(&U, uraw, 32);
    bn_mul(&U, &X, &Ux);
    bn_add(&a, &Ux, &Exp);
    bn_modpow(&base, &Exp, &P, &S);

    bn_to_bytes(&S, spad, 256);
    sha256(spad, 256, K);

    for (i = 0; i < 32; i++) {
        m1buf[m1n++] = (uint8_t)(sha_p[i] ^ sha_g[i]);
    }
    memcpy(m1buf + m1n, sha_s1, 32); m1n += 32;
    memcpy(m1buf + m1n, sha_s2, 32); m1n += 32;
    memcpy(m1buf + m1n, apad, 256);  m1n += 256;
    memcpy(m1buf + m1n, bpad, 256);  m1n += 256;
    memcpy(m1buf + m1n, K, 32);      m1n += 32;
    sha256(m1buf, m1n, M1_out);

    memcpy(A_out, apad, 256);
    (void)ab; (void)sraw;
    return 0;
}
