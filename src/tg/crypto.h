#ifndef AIMTG_CRYPTO_H
#define AIMTG_CRYPTO_H

#include <stdint.h>

/* ---------- hash ---------- */
void sha1(const uint8_t* data, int len, uint8_t out[20]);
void sha256(const uint8_t* data, int len, uint8_t out[32]);

void sha512(const uint8_t* data, int len, uint8_t out[64]);
void hmac_sha512(const uint8_t* key, int keylen, const uint8_t* data, int len, uint8_t out[64]);
void pbkdf2_sha512(const uint8_t* pw, int plen, const uint8_t* salt, int slen,
                   int iterations, uint8_t* out, int outlen);

/* ---------- AES ---------- */
#define AES_MAXROUNDS 14
struct AesKey {
    uint8_t rk[16 * (AES_MAXROUNDS + 1)];
    int nr;
};
void aes_setkey(AesKey* k, const uint8_t* key, int keylen);
void aes_encrypt(const AesKey* k, const uint8_t in[16], uint8_t out[16]);
void aes_decrypt(const AesKey* k, const uint8_t in[16], uint8_t out[16]);

void aes_ige_encrypt(const uint8_t* key, const uint8_t* iv, uint8_t* data, int len);
void aes_ige_decrypt(const uint8_t* key, const uint8_t* iv, uint8_t* data, int len);

struct AesCtr {
    AesKey k;
    uint8_t ctr[16];
    uint8_t ks[16];
    int pos;
};
void aes_ctr_init(AesCtr* c, const uint8_t* key, const uint8_t* iv);
void aes_ctr_crypt(AesCtr* c, uint8_t* data, int len);

/* ---------- big numbers (fixed size, 2304 bits) ---------- */
#define BN_LIMBS 72
struct BN {
    uint32_t d[BN_LIMBS];
    int n;              /* used limbs */
};

void bn_zero(BN* a);
void bn_from_bytes(BN* a, const uint8_t* be, int len);
void bn_to_bytes(const BN* a, uint8_t* be, int len);
int  bn_bits(const BN* a);

void bn_add(const BN* a, const BN* b, BN* out);
void bn_mul(const BN* a, const BN* b, BN* out);
void bn_modsub(const BN* a, const BN* b, const BN* mod, BN* out);
void bn_modmul(const BN* a, const BN* b, const BN* mod, BN* out);
void bn_from_u64(BN* a, uint64_t v);
int  bn_cmp_bn(const BN* a, const BN* b);

/* out = base^exp mod mod (all non-negative) */
void bn_modpow(const BN* base, const BN* exp, const BN* mod, BN* out);

/* ---------- RSA ---------- */
struct RsaPub {
    BN n, e;
};
int der_rsa_pubkey(const uint8_t* der, int len, RsaPub* out);
void rsa_encrypt(const RsaPub* key, const uint8_t* in, int inlen, uint8_t* out, int outlen);

/* ---------- misc ---------- */
void rnd_bytes(uint8_t* buf, int len);
uint64_t gcd64(uint64_t a, uint64_t b);
uint64_t factor_pq(uint64_t pq, uint64_t* p, uint64_t* q);
uint64_t mulmod64(uint64_t a, uint64_t b, uint64_t m);

#endif
