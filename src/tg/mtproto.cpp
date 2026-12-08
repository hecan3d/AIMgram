/* mtproto.cpp - obfuscated TCP transport + DH authorization key handshake */
#include "mtproto.h"
#include <winsock2.h>
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>

/* ---------------------------------------------------------------- TL io */

void tw_u32(TlWriter* w, uint32_t v)
{
    if (w->n + 4 > (int)sizeof(w->buf)) return;
    w->buf[w->n++] = (uint8_t)v;
    w->buf[w->n++] = (uint8_t)(v >> 8);
    w->buf[w->n++] = (uint8_t)(v >> 16);
    w->buf[w->n++] = (uint8_t)(v >> 24);
}

void tw_i32(TlWriter* w, int32_t v) { tw_u32(w, (uint32_t)v); }

void tw_u64(TlWriter* w, uint64_t v)
{
    tw_u32(w, (uint32_t)v);
    tw_u32(w, (uint32_t)(v >> 32));
}

void tw_i64(TlWriter* w, int64_t v) { tw_u64(w, (uint64_t)v); }

void tw_raw(TlWriter* w, const void* p, int len)
{
    if (w->n + len > (int)sizeof(w->buf)) { w->n = (int)sizeof(w->buf) + 1; return; }
    memcpy(w->buf + w->n, p, len);
    w->n += len;
}

void tw_str(TlWriter* w, const void* p, int len)
{
    int prefix;
    if (len < 254) {
        uint8_t l = (uint8_t)len;
        tw_raw(w, &l, 1);
        prefix = 1;
    } else {
        uint8_t h[4];
        h[0] = 254;
        h[1] = (uint8_t)len;
        h[2] = (uint8_t)(len >> 8);
        h[3] = (uint8_t)(len >> 16);
        tw_raw(w, h, 4);
        prefix = 4;
    }
    tw_raw(w, p, len);
    {
        int pad = (4 - ((prefix + len) & 3)) & 3;
        while (pad-- > 0) { uint8_t z = 0; tw_raw(w, &z, 1); }
    }
}

uint32_t tr_u32(TlReader* r)
{
    uint32_t v;
    if (!r->ok || r->n < 4) { r->ok = 0; return 0; }
    v = (uint32_t)r->p[0] | ((uint32_t)r->p[1] << 8) |
        ((uint32_t)r->p[2] << 16) | ((uint32_t)r->p[3] << 24);
    r->p += 4;
    r->n -= 4;
    return v;
}

int32_t tr_i32(TlReader* r) { return (int32_t)tr_u32(r); }

uint64_t tr_u64(TlReader* r)
{
    uint64_t lo = tr_u32(r);
    uint64_t hi = tr_u32(r);
    return lo | (hi << 32);
}

int64_t tr_i64(TlReader* r) { return (int64_t)tr_u64(r); }

const uint8_t* tr_raw(TlReader* r, int len)
{
    const uint8_t* p;
    if (!r->ok || len < 0 || r->n < len) { r->ok = 0; return NULL; }
    p = r->p;
    r->p += len;
    r->n -= len;
    return p;
}

int tr_str(TlReader* r, const uint8_t** out, int* outlen)
{
    uint32_t l;
    int prefix = 1;
    if (!r->ok || r->n < 1) { r->ok = 0; return -1; }
    l = r->p[0];
    if (l < 254) {
        r->p++; r->n--;
    } else {
        if (r->n < 4) { r->ok = 0; return -1; }
        l = (uint32_t)r->p[1] | ((uint32_t)r->p[2] << 8) | ((uint32_t)r->p[3] << 16);
        r->p += 4; r->n -= 4;
        prefix = 4;
    }
    if ((int)l > r->n) { r->ok = 0; return -1; }
    *out = r->p;
    *outlen = (int)l;
    r->p += l;
    r->n -= l;
    {
        int pad = (4 - ((prefix + (int)l) & 3)) & 3;
        if (pad > r->n) { r->ok = 0; return -1; }
        r->p += pad;
        r->n -= pad;
    }
    return 0;
}

/* ---------------------------------------------------------------- transport */

struct Conn {
    SOCKET s;
    AesCtr enc;
    AesCtr dec;
    uint64_t last_msg_id;
    int dc;
    int obf;
    int padded;
    int32_t time_diff;
    char err[256];
};

static int send_all(SOCKET s, const uint8_t* p, int len)
{
    while (len > 0) {
        int r = send(s, (const char*)p, len, 0);
        if (r <= 0) return -1;
        p += r;
        len -= r;
    }
    return 0;
}

static int recv_all(SOCKET s, uint8_t* p, int len)
{
    while (len > 0) {
        int r = recv(s, (char*)p, len, 0);
        if (r <= 0) return -1;
        p += r;
        len -= r;
    }
    return 0;
}

static int conn_send_packet(Conn* c, const uint8_t* payload, int len)
{
    static uint8_t buf[1 << 20];
    if (len + 4 > (int)sizeof(buf)) return -1;
    buf[0] = (uint8_t)len;
    buf[1] = (uint8_t)(len >> 8);
    buf[2] = (uint8_t)(len >> 16);
    buf[3] = (uint8_t)(len >> 24);
    memcpy(buf + 4, payload, len);
    if (c->obf) aes_ctr_crypt(&c->enc, buf, len + 4);
    return send_all(c->s, buf, len + 4);
}

static int conn_recv_packet(Conn* c, uint8_t* out, int max, int* outlen)
{
    uint8_t hdr[4];
    uint32_t len;
    if (recv_all(c->s, hdr, 4) != 0) return -1;
    if (c->obf) aes_ctr_crypt(&c->dec, hdr, 4);
    len = (uint32_t)hdr[0] | ((uint32_t)hdr[1] << 8) |
          ((uint32_t)hdr[2] << 16) | ((uint32_t)hdr[3] << 24);
    if (len & 0x80000000u) return -2;   /* quick ack */
    if (len > (uint32_t)max) return -3;
    if (recv_all(c->s, out, (int)len) != 0) return -1;
    if (c->obf) aes_ctr_crypt(&c->dec, out, (int)len);
    *outlen = (int)len;
    return 0;
}

static uint64_t next_msg_id(Conn* c)
{
    uint64_t t = ((uint64_t)((int64_t)time(NULL) + c->time_diff)) << 32;
    uint64_t id;
    if (t <= c->last_msg_id + 4) id = c->last_msg_id + 4;
    else id = t & ~(uint64_t)3;
    c->last_msg_id = id;
    return id;
}

static int send_plain(Conn* c, const TlWriter* body)
{
    uint8_t msg[4096];
    int n = 0;
    uint64_t id = next_msg_id(c);
    int i;

    for (i = 0; i < 8; i++) msg[n++] = 0;           /* auth_key_id */
    for (i = 0; i < 8; i++) msg[n++] = (uint8_t)(id >> (8 * i));
    for (i = 0; i < 4; i++) msg[n++] = (uint8_t)(body->n >> (8 * i));
    memcpy(msg + n, body->buf, body->n);
    n += body->n;
    while (n & 3) msg[n++] = 0;
    return conn_send_packet(c, msg, n);
}

/* reads one unencrypted packet and returns body in r */
static int recv_plain(Conn* c, uint8_t* buf, int bufsz, TlReader* r, char* err, int errlen)
{
    int len = 0;
    int rc = conn_recv_packet(c, buf, bufsz, &len);
    if (rc != 0) { wsprintfA(err, "recv failed (%d, wsa=%d)", rc, WSAGetLastError()); return -1; }
    if (len < 20) {
        int code = 0;
        if (len >= 4) code = (int)((uint32_t)buf[0] | ((uint32_t)buf[1] << 8) |
                                   ((uint32_t)buf[2] << 16) | ((uint32_t)buf[3] << 24));
        wsprintfA(err, "short packet len=%d code=%d", len, code);
        return -1;
    }
    if (getenv("MTP_DEBUG")) {
        int k;
        fprintf(stderr, "resp %d bytes:", len);
        for (k = 0; k < len && k < 120; k++) fprintf(stderr, " %02x", buf[k]);
        fprintf(stderr, "\n");
    }
    r->p = buf + 20;
    r->n = len - 20;
    r->ok = 1;
    return 0;
}

static int tcp_connect(const char* host, int port, SOCKET* out, char* err, int errlen)
{
    SOCKADDR_IN sa;
    SOCKET s;
    unsigned long addr = inet_addr(host);

    if (addr == INADDR_NONE) { lstrcpyA(err, "bad ip"); return -1; }
    s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) { lstrcpyA(err, "socket() failed"); return -1; }

    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_port = htons((u_short)port);
    sa.sin_addr.s_addr = addr;

    {
        int timeout = 15000;
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&timeout, sizeof(timeout));
        setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char*)&timeout, sizeof(timeout));
    }
    if (connect(s, (SOCKADDR*)&sa, sizeof(sa)) != 0) {
        wsprintfA(err, "connect %s:%d failed (wsa=%d)", host, port, WSAGetLastError());
        closesocket(s);
        return -1;
    }
    *out = s;
    return 0;
}

extern "C" int puff(unsigned char *dest, unsigned long *destlen, const unsigned char *source, unsigned long *sourcelen);

static int gz_unpack(const uint8_t* src, int len, uint8_t* dst, int dstcap, int* outlen)
{
    const uint8_t* p = src;
    int n = len;
    int off = 0;

    if (n >= 2 && p[0] == 0x1f && p[1] == 0x8b) {
        int flg = (n > 3) ? p[3] : 0;
        off = 10;
        if (flg & 4) { int xlen; if (off + 2 > n) return -1; xlen = p[off] | (p[off + 1] << 8); off += 2 + xlen; }
        if (flg & 8) { while (off < n && p[off]) off++; off++; }
        if (flg & 16) { while (off < n && p[off]) off++; off++; }
        if (flg & 2) off += 2;
        if (off + 8 > n) return -1;
        p += off; n -= off + 8;
    } else if (n >= 6 && (p[0] & 0x0f) == 8 && (((p[0] << 8) | p[1]) % 31) == 0) {
        p += 2; n -= 6;
    }

    {
        unsigned long dl = (unsigned long)dstcap;
        unsigned long sl = (unsigned long)n;
        int r = puff(dst, &dl, p, &sl);
        if (r != 0) {
            /* try treating the whole input as raw deflate */
            dl = (unsigned long)dstcap;
            sl = (unsigned long)len;
            r = puff(dst, &dl, src, &sl);
            if (r != 0) return -1;
        }
        *outlen = (int)dl;
        return 0;
    }
}

/* ---------------------------------------------------------------- helpers */

static uint64_t be64(const uint8_t* p)
{
    uint64_t v = 0;
    int i;
    for (i = 0; i < 8; i++) v = (v << 8) | p[i];
    return v;
}

static uint64_t le64(const uint8_t* p)
{
    uint64_t v = 0;
    int i;
    for (i = 7; i >= 0; i--) v = (v << 8) | p[i];
    return v;
}

/* Current Telegram server RSA moduli (PKCS#1). Fingerprints are derived. */
static int bn_to_min(const BN* a, uint8_t* out);
static void tl_string_hashable(uint8_t* out, int* n, const uint8_t* s, int len);

static const char* kRsaHex[5] = {
    "C150023E2F70DB7985DED064759CFECF0AF328E69A41DAF4D6F01B538135A6F9"
    "1F8F8B2A0EC9BA9720CE352EFCF6C5680FFC424BD634864902DE0B4BD6D49F4E"
    "580230E3AE97D95C8B19442B3C0A10D8F5633FECEDD6926A7F6DAB0DDB7D457F"
    "9EA81B8465FCD6FFFEED114011DF91C059CAEDAF97625F6C96ECC74725556934"
    "EF781D866B34F011FCE4D835A090196E9A5F0E4449AF7EB697DDB9076494CA5F"
    "81104A305B6DD27665722C46B60E5DF680FB16B210607EF217652E60236C255F"
    "6A28315F4083A96791D7214BF64C1DF4FD0DB1944FB26A2A57031B32EEE64AD1"
    "5A8BA68885CDE74A5BFC920F6ABF59BA5C75506373E7130F9042DA922179251F",

    "AEEC36C8FFC109CB099624685B97815415657BD76D8C9C3E398103D7AD16C9BB"
    "A6F525ED0412D7AE2C2DE2B44E77D72CBF4B7438709A4E646A05C43427C7F184"
    "DEBF72947519680E651500890C6832796DD11F772C25FF8F576755AFE055B0A3"
    "752C696EB7D8DA0D8BE1FAF38C9BDD97CE0A77D3916230C4032167100EDD0F9E"
    "7A3A9B602D04367B689536AF0D64B613CCBA7962939D3B57682BEB6DAE5B6081"
    "30B2E52ACA78BA023CF6CE806B1DC49C72CF928A7199D22E3D7AC84E47BC9427"
    "D0236945D10DBD15177BAB413FBF0EDFDA09F014C7A7DA088DDE9759702CA760"
    "AF2B8E4E97CC055C617BD74C3D97008635B98DC4D621B4891DA9FB0473047927",

    "BDF2C77D81F6AFD47BD30F29AC76E55ADFE70E487E5E48297E5A9055C9C07D2B"
    "93B4ED3994D3ECA5098BF18D978D54F8B7C713EB10247607E69AF9EF44F38E28"
    "F8B439F257A11572945CC0406FE3F37BB92B79112DB69EEDF2DC71584A661638"
    "EA5BECB9E23585074B80D57D9F5710DD30D2DA940E0ADA2F1B878397DC1A72B5"
    "CE2531B6F7DD158E09C828D03450CA0FF8A174DEACEBCAA22DDE84EF66AD370F"
    "259D18AF806638012DA0CA4A70BAA83D9C158F3552BC9158E69BF332A45809E1"
    "C36905A5CAA12348DD57941A482131BE7B2355A5F4635374F3BD3DDF5FF925BF"
    "4809EE27C1E67D9120C5FE08A9DE458B1B4A3C5D0A428437F2BECA81F4E2D5FF",

    "B3F762B739BE98F343EB1921CF0148CFA27FF7AF02B6471213FED9DAA0098976"
    "E667750324F1ABCEA4C31E43B7D11F1579133F2B3D9FE27474E462058884E5E1"
    "B123BE9CBBC6A443B2925C08520E7325E6F1A6D50E117EB61EA49D2534C8BB4D"
    "2AE4153FABE832B9EDF4C5755FDD8B19940B81D1D96CF433D19E6A22968A85DC"
    "80F0312F596BD2530C1CFB28B5FE019AC9BC25CD9C2A5D8A0F3A1C0C79BCCA52"
    "4D315B5E21B5C26B46BABE3D75D06D1CD33329EC782A0F22891ED1DB42A1D6C0"
    "DEA431428BC4D7AABDCF3E0EB6FDA4E23EB7733E7727E9A1915580796C55188D"
    "2596D2665AD1182BA7ABF15AAA5A8B779EA996317A20AE044B820BFF35B6E8A1",

    "BE6A71558EE577FF03023CFA17AAB4E6C86383CFF8A7AD38EDB9FAFE6F323F2D"
    "5106CBC8CAFB83B869CFFD1CCF121CD743D509E589E68765C96601E813DC5B9D"
    "FC4BE415C7A6526132D0035CA33D6D6075D4F535122A1CDFE017041F1088D141"
    "9F65C8E5490EE613E16DBF662698C0F54870F0475FA893FC41EB55B08FF1AC21"
    "1BC045DED31BE27D12C96D8D3CFC6A7AE8AA50BF2EE0F30ED507CC2581E3DEC5"
    "6DE94F5DC0A7ABEE0BE990B893F2887BD2C6310A1E0A9E3E38BD34FDED254150"
    "8DC102A9C9B4C95EFFD9DD2DFE96C29BE647D6C69D66CA500843CFAED6E44019"
    "6F1DBE0E2E22163C61CA48C79116FA77216726749A976A1C4B0944B5121E8C01"
};

static BN g_rsa_n[5];
static int g_rsa_ready = 0;

static void hex_to_bin(const char* h, uint8_t* out, int* outlen)
{
    int i, n = (int)strlen(h) / 2;
    for (i = 0; i < n; i++) {
        unsigned v = 0;
        char a = h[2 * i], b = h[2 * i + 1];
        v = (a <= '9') ? (unsigned)(a - '0') : (unsigned)((a | 32) - 'a' + 10);
        v = (v << 4) | ((b <= '9') ? (unsigned)(b - '0') : (unsigned)((b | 32) - 'a' + 10));
        out[i] = (uint8_t)v;
    }
    *outlen = n;
}

static void rsa_keys_init(void)
{
    int k;
    if (g_rsa_ready) return;
    for (k = 0; k < 5; k++) {
        uint8_t b[256];
        int n = 0;
        hex_to_bin(kRsaHex[k], b, &n);
        bn_from_bytes(&g_rsa_n[k], b, n);
    }
    g_rsa_ready = 1;
}

static uint64_t rsa_key_fp(const BN* n)
{
    uint8_t nb[300], eb[3] = { 1, 0, 1 }, buf[400], h[20];
    int nl = bn_to_min(n, nb), tn = 0;
    tl_string_hashable(buf, &tn, nb, nl);
    tl_string_hashable(buf, &tn, eb, 3);
    sha1(buf, tn, h);
    return le64(h + 12);
}

static int pick_rsa_key(const uint64_t* fps, int nfp, BN* n, uint64_t* fp)
{
    int k, i;
    rsa_keys_init();
    for (k = 0; k < 5; k++) {
        uint64_t f = rsa_key_fp(&g_rsa_n[k]);
        for (i = 0; i < nfp; i++) {
            if (fps[i] == f) {
                *n = g_rsa_n[k];
                *fp = f;
                return 1;
            }
        }
    }
    return 0;
}

static int bn_to_min(const BN* a, uint8_t* out)
{
    int bytes = (bn_bits(a) + 7) / 8;
    uint8_t tmp[300];
    int i, skip = 0;
    if (bytes <= 0) { out[0] = 0; return 1; }
    bn_to_bytes(a, tmp, bytes);
    while (skip < bytes - 1 && tmp[skip] == 0) skip++;
    for (i = skip; i < bytes; i++) out[i - skip] = tmp[i];
    return bytes - skip;
}

static int u64_to_min(uint64_t v, uint8_t* out)
{
    uint8_t tmp[8];
    int i, skip = 0;
    for (i = 0; i < 8; i++) tmp[i] = (uint8_t)(v >> (8 * (7 - i)));
    while (skip < 7 && tmp[skip] == 0) skip++;
    for (i = skip; i < 8; i++) out[i - skip] = tmp[i];
    return 8 - skip;
}

static void tl_string_hashable(uint8_t* out, int* n, const uint8_t* s, int len)
{
    int prefix;
    if (len < 254) {
        out[(*n)++] = (uint8_t)len;
        prefix = 1;
    } else {
        out[(*n)++] = 254;
        out[(*n)++] = (uint8_t)len;
        out[(*n)++] = (uint8_t)(len >> 8);
        out[(*n)++] = (uint8_t)(len >> 16);
        prefix = 4;
    }
    memcpy(out + *n, s, len);
    *n += len;
    {
        int pad = (4 - ((prefix + len) & 3)) & 3;
        while (pad-- > 0) out[(*n)++] = 0;
    }
}

static uint64_t rsa_fingerprint(const uint8_t* der, int len)
{
    RsaPub k;
    uint8_t nb[300], eb[16], buf[400], h[20];
    int nl, el, n = 0;

    if (der_rsa_pubkey(der, len, &k) != 0) return 0;
    nl = bn_to_min(&k.n, nb);
    el = bn_to_min(&k.e, eb);
    tl_string_hashable(buf, &n, nb, nl);
    tl_string_hashable(buf, &n, eb, el);
    sha1(buf, n, h);
    return be64(h + 12);
}

static int cmp_bytes_mod(const BN* n, const uint8_t* val, int len)
{
    uint8_t nb[300];
    int nl = 256;
    int i;
    bn_to_bytes(n, nb, nl);
    for (i = 0; i < len && i < nl; i++) {
        if (val[i] != nb[i]) return (val[i] > nb[i]) ? 1 : -1;
    }
    return 0;
}

/* ---------------------------------------------------------------- tmp KDF */

static void tmp_kdf(const uint8_t server_nonce[16], const uint8_t new_nonce[32],
                    uint8_t key[32], uint8_t iv[32])
{
    uint8_t buf[64], h1[20], h2[20];
    memcpy(buf, new_nonce, 32);
    memcpy(buf + 32, server_nonce, 16);
    sha1(buf, 48, h1);                       /* SHA1(new_nonce + server_nonce) */
    memcpy(key, h1, 20);

    memcpy(buf, server_nonce, 16);
    memcpy(buf + 16, new_nonce, 32);
    sha1(buf, 48, h2);                       /* SHA1(server_nonce + new_nonce) */
    memcpy(key + 20, h2, 12);

    memcpy(iv, h2 + 12, 8);
    memcpy(buf, new_nonce, 32);
    memcpy(buf + 32, new_nonce, 32);
    sha1(buf, 64, iv + 8);                   /* SHA1(new_nonce + new_nonce) */
    memcpy(iv + 28, new_nonce, 4);
}

/* ---------------------------------------------------------------- handshake */

int mtp_handshake(const char* host, int port, int dc, MtpAuth* out,
                  char* err, int errlen)
{
    return mtp_handshake_mode(host, port, dc, 0, out, err, errlen);
}

/* mode: 0 = obfuscated intermediate, 1 = plain intermediate,
         2 = obfuscated padded intermediate */
int mtp_handshake_mode(const char* host, int port, int dc, int mode, MtpAuth* out,
                       char* err, int errlen)
{
    WSADATA wsa;
    Conn c;
    uint8_t nonce[16], server_nonce[16], new_nonce[32];
    uint8_t buf[1 << 16];
    TlWriter w;
    TlReader r;
    uint64_t pq64 = 0;
    uint64_t p64 = 0, q64 = 0;
    uint8_t pqbytes[16];
    int pqlen = 0;
    RsaPub rsakey;
    uint64_t fp = 0;
    uint64_t pkt_fp = 0;

    int i, rc = -1;
    int32_t srv_time = 0;

    memset(&c, 0, sizeof(c));
    memset(out, 0, sizeof(*out));
    c.obf = (mode == 0 || mode == 2);
    c.padded = (mode == 2);
    WSAStartup(MAKEWORD(2, 2), &wsa);

    if (tcp_connect(host, port, &c.s, err, errlen) != 0) goto done;

    /* --- transport header --- */
    if (c.obf) {
        uint8_t init[64], rev[64];
        memset(init, 0, 64);
        for (;;) {
            uint32_t first, second;
            rnd_bytes(init, 56);
            init[56] = init[57] = init[58] = init[59] = c.padded ? 0xdd : 0xee;
            rnd_bytes(init + 60, 4);
            first = (uint32_t)init[0] | ((uint32_t)init[1] << 8) |
                    ((uint32_t)init[2] << 16) | ((uint32_t)init[3] << 24);
            second = (uint32_t)init[4] | ((uint32_t)init[5] << 8) |
                     ((uint32_t)init[6] << 16) | ((uint32_t)init[7] << 24);
            if (init[0] == 0xef) continue;
            if (first == 0x44414548 || first == 0x54534f50 || first == 0x20544547 ||
                first == 0x4954504f || first == 0x02010316 || first == 0xdddddddd ||
                first == 0xeeeeeeee) continue;
            if (second == 0) continue;
            break;
        }
        for (i = 0; i < 64; i++) rev[i] = init[63 - i];

        aes_ctr_init(&c.enc, init + 8, init + 40);
        aes_ctr_init(&c.dec, rev + 8, rev + 40);

        memcpy(buf, init, 64);
        aes_ctr_crypt(&c.enc, buf, 64);
        if (send_all(c.s, buf, 64) != 0) { lstrcpyA(err, "send init failed"); goto done; }
    } else {
        uint8_t tag[4] = { 0xee, 0xee, 0xee, 0xee };
        if (send_all(c.s, tag, 4) != 0) { lstrcpyA(err, "send tag failed"); goto done; }
    }

    rnd_bytes(nonce, 16);
    w.n = 0;
    tw_u32(&w, 0xbe7e8ef1);           /* req_pq_multi */
    tw_raw(&w, nonce, 16);
    if (send_plain(&c, &w) != 0) { lstrcpyA(err, "send req_pq failed"); goto done; }

    if (recv_plain(&c, buf, sizeof(buf), &r, err, errlen) != 0) goto done;
    {
        uint32_t id = tr_u32(&r);
        const uint8_t* rn = tr_raw(&r, 16);
        const uint8_t* sn = tr_raw(&r, 16);
        const uint8_t* pq = NULL;
        int l = 0;
        uint32_t nfp, nkey;
        uint64_t fps[16];

        if (id != 0x05162463) { wsprintfA(err, "unexpected resPQ id %08x", id); goto done; }
        if (!rn || memcmp(rn, nonce, 16)) { lstrcpyA(err, "nonce mismatch"); goto done; }
        memcpy(server_nonce, sn, 16);

        if (tr_str(&r, &pq, &l) != 0 || !pq) { lstrcpyA(err, "pq parse"); goto done; }
        pqlen = l;
        for (i = 0; i < l && i < 8; i++) pq64 = (pq64 << 8) | pq[i];
        memcpy(pqbytes, pq, l > 16 ? 16 : l);
        if (l > 0 && l < 8) {
            /* left-pad shorter pq */
            uint64_t v = 0;
            int j;
            for (j = 0; j < l; j++) v = (v << 8) | pq[j];
            pq64 = v;
        }

        {
            uint32_t vc = tr_u32(&r);
            if (vc != 0x1cb5c415) { wsprintfA(err, "bad fingerprints vector %08x", vc); goto done; }
            nfp = tr_u32(&r);
        }
        if (nfp > 16) { lstrcpyA(err, "too many fingerprints"); goto done; }
        for (i = 0; i < (int)nfp; i++) fps[i] = tr_u64(&r);
        if (!r.ok) { lstrcpyA(err, "fingerprint parse"); goto done; }

        if (!pick_rsa_key(fps, (int)nfp, &rsakey.n, &fp)) {
            wsprintfA(err, "no matching telegram rsa key (nfp=%u)", nfp);
            goto done;
        }
        rsakey.e.d[0] = 65537;
        rsakey.e.n = 1;
        pkt_fp = fp;
        (void)nkey;

        if (!factor_pq(pq64, &p64, &q64)) {
            wsprintfA(err, "cannot factor pq=%I64u", pq64);
            goto done;
        }
    }

    /* --- new_nonce + RSA_PAD(p_q_inner_data_dc) --- */
    rnd_bytes(new_nonce, 32);
    {
        uint8_t data[200];
        uint8_t pbytes[12], qbytes[12];
        int dlen = 0, pl, ql;
        uint8_t padded[192], tmp[224], enc[224], dwh[224];
        uint8_t aeskey[32], hash[32], out256[256];

        pl = u64_to_min(p64, pbytes);
        ql = u64_to_min(q64, qbytes);

        w.n = 0;
        tw_u32(&w, 0xa9f55f95);            /* p_q_inner_data_dc */
        tw_str(&w, pqbytes, pqlen);
        tw_str(&w, pbytes, pl);
        tw_str(&w, qbytes, ql);
        tw_raw(&w, nonce, 16);
        tw_raw(&w, server_nonce, 16);
        tw_raw(&w, new_nonce, 32);
        tw_i32(&w, dc);
        dlen = w.n;
        if (dlen > 144) { lstrcpyA(err, "p_q data too big"); goto done; }
        memcpy(data, w.buf, dlen);

        /* legacy RSA_PAD: SHA1(data) + data + random padding to 255 bytes */
        {
            uint8_t to_enc[256];
            sha1(data, dlen, to_enc);
            memcpy(to_enc + 20, data, dlen);
            rnd_bytes(to_enc + 20 + dlen, 255 - 20 - dlen);
            rsa_encrypt(&rsakey, to_enc, 255, out256, 256);
        }

        w.n = 0;
        tw_u32(&w, 0xd712e4be);            /* req_DH_params */
        tw_raw(&w, nonce, 16);
        tw_raw(&w, server_nonce, 16);
        tw_str(&w, pbytes, pl);
        tw_str(&w, qbytes, ql);
        tw_u64(&w, pkt_fp);
        tw_str(&w, out256, 256);
        if (send_plain(&c, &w) != 0) { lstrcpyA(err, "send req_DH_params failed"); goto done; }
    }

    /* --- server_DH_params --- */
    if (recv_plain(&c, buf, sizeof(buf), &r, err, errlen) != 0) goto done;
    {
        uint32_t id = tr_u32(&r);
        const uint8_t* e = NULL;
        int elen = 0;
        uint8_t key[32], iv[32];
        uint8_t* answer;

        if (id == 0x79cb045d) { lstrcpyA(err, "server_DH_params_fail"); goto done; }
        if (id != 0xd0e8075c) { wsprintfA(err, "unexpected DH params id %08x", id); goto done; }
        {
            const uint8_t* rn2 = tr_raw(&r, 16);
            const uint8_t* sn2 = tr_raw(&r, 16);
            if (!rn2 || memcmp(rn2, nonce, 16)) { lstrcpyA(err, "nonce mismatch (DH)"); goto done; }
            if (!sn2 || memcmp(sn2, server_nonce, 16)) { lstrcpyA(err, "server nonce mismatch"); goto done; }
        }
        if (tr_str(&r, &e, &elen) != 0 || (elen & 15)) { lstrcpyA(err, "bad encrypted answer"); goto done; }

        answer = (uint8_t*)malloc(elen);
        if (!answer) { lstrcpyA(err, "oom"); goto done; }
        memcpy(answer, e, elen);
        tmp_kdf(server_nonce, new_nonce, key, iv);
        aes_ige_decrypt(key, iv, answer, elen);

        {
            uint8_t h[20];
            int pad, bodylen;
            TlReader rr;
            uint32_t sid;
            int32_t g;
            const uint8_t* dhp = NULL;
            int dhplen = 0;
            const uint8_t* ga = NULL;
            int galen = 0;
            BN prime, base, exp, gb, gav, authkey;
            uint8_t bbytes[256], gbbytes[256], ak[256];

            sha1(answer + 20, elen - 20, h);
            bodylen = elen - 20;
            /* strip padding: parse to find consumed size */
            rr.p = answer + 20;
            rr.n = bodylen;
            rr.ok = 1;
            sid = tr_u32(&rr);
            if (sid != 0xb5890dba) { free(answer); wsprintfA(err, "bad inner id %08x", sid); goto done; }
            tr_raw(&rr, 16);
            tr_raw(&rr, 16);
            g = tr_i32(&rr);
            tr_str(&rr, &dhp, &dhplen);
            tr_str(&rr, &ga, &galen);
            srv_time = tr_i32(&rr);
            if (!rr.ok || dhplen != 256 || galen < 1) { free(answer); lstrcpyA(err, "bad server_DH_inner_data"); goto done; }
            if (rr.n >= 16) { free(answer); lstrcpyA(err, "too much padding"); goto done; }
            pad = rr.n;
            sha1(answer + 20, elen - 20 - pad, h);
            if (memcmp(h, answer, 20)) { free(answer); lstrcpyA(err, "DH answer sha1 mismatch"); goto done; }
            if (g < 2 || g > 7) { free(answer); lstrcpyA(err, "bad g"); goto done; }

            bn_from_bytes(&prime, dhp, dhplen);
            bn_from_bytes(&gav, ga, galen);

            rnd_bytes(bbytes, 256);
            bn_from_bytes(&exp, bbytes, 256);
            {
                uint8_t gb1[1];
                gb1[0] = (uint8_t)g;
                bn_from_bytes(&base, gb1, 1);
            }
            bn_modpow(&base, &exp, &prime, &gb);
            bn_modpow(&gav, &exp, &prime, &authkey);
            bn_to_bytes(&gb, gbbytes, 256);
            bn_to_bytes(&authkey, ak, 256);
            memcpy(out->key, ak, 256);

            {
                uint8_t data[400], dwh[400], enc[400];
                int dlen = 0;
                int gbl = bn_to_min(&gb, gbbytes);
                int pad;

                w.n = 0;
                tw_u32(&w, 0x6643b654);    /* client_DH_inner_data */
                tw_raw(&w, nonce, 16);
                tw_raw(&w, server_nonce, 16);
                tw_u64(&w, 0);
                tw_str(&w, gbbytes, gbl);
                dlen = w.n;

                memcpy(dwh, w.buf, dlen);
                /* data_with_hash = sha1(data) + data */
                {
                    uint8_t dh[20];
                    sha1(w.buf, dlen, dh);
                    memcpy(dwh, dh, 20);
                    memcpy(dwh + 20, w.buf, dlen);
                    dlen += 20;
                }
                pad = (16 - (dlen & 15)) & 15;
                rnd_bytes(dwh + dlen, pad);
                dlen += pad;
                tmp_kdf(server_nonce, new_nonce, key, iv);
                enc[0] = 0;
                memcpy(enc, dwh, dlen);
                aes_ige_encrypt(key, iv, enc, dlen);

                w.n = 0;
                tw_u32(&w, 0xf5045f1f);    /* set_client_DH_params */
                tw_raw(&w, nonce, 16);
                tw_raw(&w, server_nonce, 16);
                tw_str(&w, enc, dlen);
                if (send_plain(&c, &w) != 0) { free(answer); lstrcpyA(err, "send set_client failed"); goto done; }
            }
            free(answer);
        }
    }

    /* --- dh_gen_ok --- */
    if (recv_plain(&c, buf, sizeof(buf), &r, err, errlen) != 0) goto done;
    {
        uint32_t id = tr_u32(&r);
        const uint8_t* h1 = NULL;
        uint8_t h[20], chk[64];
        int64_t salt;
        if (id != 0x3bcbf734) {
            if (id == 0x46dc1fb9) lstrcpyA(err, "dh_gen_retry");
            else if (id == 0xa69dae02) lstrcpyA(err, "dh_gen_fail");
            else wsprintfA(err, "unexpected gen id %08x", id);
            goto done;
        }
        {
            const uint8_t* rn3 = tr_raw(&r, 16);
            const uint8_t* sn3 = tr_raw(&r, 16);
            const uint8_t* hn = tr_raw(&r, 16);
            if (!rn3 || memcmp(rn3, nonce, 16)) { lstrcpyA(err, "gen nonce mismatch"); goto done; }
            if (!sn3 || memcmp(sn3, server_nonce, 16)) { lstrcpyA(err, "gen server nonce mismatch"); goto done; }
            h1 = hn;
        }
        /* new_nonce_hash1 = SHA1(new_nonce + 1 + auth_key[0..8])[4..20] */
        memcpy(chk, new_nonce, 32);
        chk[32] = 1;
        {
            uint8_t akh[20];
            sha1(out->key, 256, akh);
            memcpy(chk + 33, akh, 8);
        }
        sha1(chk, 41, h);
        if (getenv("MTP_DEBUG")) {
            int k;
            fprintf(stderr, "gen calc:");
            for (k = 4; k < 20; k++) fprintf(stderr, " %02x", h[k]);
            fprintf(stderr, "\n    recv:");
            if (h1) for (k = 0; k < 16; k++) fprintf(stderr, " %02x", h1[k]);
            fprintf(stderr, "\n");
        }
        if (!h1 || memcmp(h + 4, h1, 16)) { lstrcpyA(err, "new_nonce_hash mismatch"); goto done; }
    }

    {
        uint8_t akh[20];
        sha1(out->key, 256, akh);
        out->key_id = (int64_t)le64(akh + 12);
        out->dc = dc;
        {
            int64_t a = 0, b = 0;
            memcpy(&a, new_nonce, 8);
            memcpy(&b, server_nonce, 8);
            out->server_salt = a ^ b;
        }
        out->server_time_diff = (srv_time > 0) ? (srv_time - (int32_t)time(NULL)) : 0;
        rc = 0;
    }

done:

    if (c.s) closesocket(c.s);
    if (rc != 0 && err && errlen) err[errlen - 1] = 0;
    return rc;
}

/* ================================================================ encrypted session */

struct MtpSessionImpl {
    Conn c;
    MtpAuth auth;
    uint64_t session_id;
    int seq;
};

static void kdf2(const uint8_t authkey[256], const uint8_t msgkey[16], int x,
                 uint8_t key[32], uint8_t iv[32])
{
    uint8_t buf[52], a[32], b[32];
    memcpy(buf, msgkey, 16);
    memcpy(buf + 16, authkey + x, 36);
    sha256(buf, 52, a);

    memcpy(buf, authkey + 40 + x, 36);
    memcpy(buf + 36, msgkey, 16);
    sha256(buf, 52, b);

    memcpy(key, a, 8);
    memcpy(key + 8, b + 8, 16);
    memcpy(key + 24, a + 24, 8);

    memcpy(iv, b, 8);
    memcpy(iv + 8, a + 8, 16);
    memcpy(iv + 24, b + 24, 8);
}

static int conn_open(Conn* c, const char* host, int port, int mode, char* err, int errlen)
{
    memset(c, 0, sizeof(*c));
    c->obf = (mode == 0 || mode == 2);
    c->padded = (mode == 2);
    if (tcp_connect(host, port, &c->s, err, errlen) != 0) return -1;

    if (c->obf) {
        uint8_t init[64], rev[64], tmp[64];
        int i;
        for (;;) {
            uint32_t first, second;
            rnd_bytes(init, 56);
            init[56] = init[57] = init[58] = init[59] = c->padded ? 0xdd : 0xee;
            rnd_bytes(init + 60, 4);
            first = (uint32_t)init[0] | ((uint32_t)init[1] << 8) |
                    ((uint32_t)init[2] << 16) | ((uint32_t)init[3] << 24);
            second = (uint32_t)init[4] | ((uint32_t)init[5] << 8) |
                     ((uint32_t)init[6] << 16) | ((uint32_t)init[7] << 24);
            if (init[0] == 0xef) continue;
            if (first == 0x44414548 || first == 0x54534f50 || first == 0x20544547 ||
                first == 0x4954504f || first == 0x02010316 || first == 0xdddddddd ||
                first == 0xeeeeeeee) continue;
            if (second == 0) continue;
            break;
        }
        for (i = 0; i < 64; i++) rev[i] = init[63 - i];
        aes_ctr_init(&c->enc, init + 8, init + 40);
        aes_ctr_init(&c->dec, rev + 8, rev + 40);
        memcpy(tmp, init, 64);
        aes_ctr_crypt(&c->enc, tmp, 64);
        if (send_all(c->s, tmp, 64) != 0) { lstrcpyA(err, "send init failed"); return -1; }
    } else {
        uint8_t tag[4] = { 0xee, 0xee, 0xee, 0xee };
        if (send_all(c->s, tag, 4) != 0) { lstrcpyA(err, "send tag failed"); return -1; }
    }
    return 0;
}

int mtp_session_open(MtpSession* out, const char* host, int port, int dc, int mode,
                     const MtpAuth* auth, char* err, int errlen)
{
    MtpSessionImpl* s;
    int i;
    WSADATA wsa;
    (void)dc;
    WSAStartup(MAKEWORD(2, 2), &wsa);
    s = (MtpSessionImpl*)calloc(1, sizeof(MtpSessionImpl));
    if (!s) { lstrcpyA(err, "oom"); return -1; }
    if (conn_open(&s->c, host, port, mode, err, errlen) != 0) { free(s); return -1; }
    s->auth = *auth;
    rnd_bytes((uint8_t*)&s->session_id, 8);
    s->seq = 0;
    for (i = 0; i < 8; i++) if (((uint8_t*)&s->session_id)[i]) break;
    out->impl = s;
    return 0;
}

void mtp_session_close(MtpSession* s)
{
    MtpSessionImpl* impl = (MtpSessionImpl*)s->impl;
    if (!impl) return;
    if (impl->c.s) closesocket(impl->c.s);
    free(impl);
    s->impl = NULL;
}

static int session_send(MtpSessionImpl* s, const TlWriter* body, uint64_t* out_id, char* err, int errlen)
{
    static uint8_t plain[1 << 18];
    uint8_t msgkey[16], key[32], iv[32], h[32];
    uint64_t msg_id = next_msg_id(&s->c);
    if (out_id) *out_id = msg_id;
    int len, total, pad, i, n;
    int seq_no = (s->seq << 1) | 1;
    s->seq++;

    len = body->n;
    pad = 12 + ((16 - ((len + 12) & 15)) & 15);
    total = 32 + len + pad;
    if (total > (int)sizeof(plain)) { lstrcpyA(err, "packet too big"); return -1; }

    memcpy(plain, &s->auth.server_salt, 8);
    memcpy(plain + 8, &s->session_id, 8);
    {
        uint64_t mid = msg_id;
        memcpy(plain + 16, &mid, 8);
    }
    memcpy(plain + 24, &seq_no, 4);
    memcpy(plain + 28, &len, 4);
    memcpy(plain + 32, body->buf, len);
    rnd_bytes(plain + 32 + len, pad);

    {
        static uint8_t hb[32 + (1 << 18)];
        memcpy(hb, s->auth.key + 88, 32);
        memcpy(hb + 32, plain, total);
        sha256(hb, 32 + total, h);
    }
    memcpy(msgkey, h + 8, 16);
    kdf2(s->auth.key, msgkey, 0, key, iv);
    aes_ige_encrypt(key, iv, plain, total);

    {
        static uint8_t out[1 << 18];
        uint64_t kid = s->auth.key_id;
        n = 0;
        for (i = 0; i < 8; i++) out[n++] = (uint8_t)(kid >> (8 * i));
        memcpy(out + n, msgkey, 16);
        n += 16;
        memcpy(out + n, plain, total);
        n += total;
        if (conn_send_packet(&s->c, out, n) != 0) { lstrcpyA(err, "send failed"); return -1; }
    }
    return 0;
}

int mtp_session_call(MtpSession* so, const TlWriter* body, uint8_t* resp, int max,
                     int* resplen, char* err, int errlen)
{
    MtpSessionImpl* s = (MtpSessionImpl*)so->impl;
    static uint8_t pkt[1 << 18];
    int len = 0, rc, tries, ctor, k, pos, count, found, mlen, c2, off;
    int from_rpc = 0;
    int resynced = 0;
    DWORD deadline;
    uint64_t sent_id = 0;

    if (!s) { lstrcpyA(err, "no session"); return -1; }
    if (session_send(s, body, &sent_id, err, errlen) != 0) return -1;
    deadline = GetTickCount() + 25000;

    for (tries = 0; tries < 512; tries++) {
        if ((int)(GetTickCount() - deadline) >= 0) break;
        uint8_t key[32], iv[32];
        uint64_t kid;
        if (conn_recv_packet(&s->c, pkt, sizeof(pkt), &len) != 0) {
            wsprintfA(err, "recv failed wsa=%d", WSAGetLastError());
            return -1;
        }
        if (len < 24) {
            int code = 0;
            if (len >= 4) code = (int)((uint32_t)pkt[0] | ((uint32_t)pkt[1] << 8) | ((uint32_t)pkt[2] << 16) | ((uint32_t)pkt[3] << 24));
            wsprintfA(err, "short encrypted packet len=%d code=%d", len, code);
            return -1;
        }
        kid = 0;
        for (rc = 7; rc >= 0; rc--) kid = (kid << 8) | pkt[rc];
        if (kid != (uint64_t)s->auth.key_id) { lstrcpyA(err, "bad auth key id"); return -1; }
        if (len - 24 < 32) { lstrcpyA(err, "short decrypted"); return -1; }
        if (len - 24 > max) { lstrcpyA(err, "response too big"); return -1; }
        kdf2(s->auth.key, pkt + 8, 8, key, iv);
        memcpy(resp, pkt + 24, len - 24);
        aes_ige_decrypt(key, iv, resp, len - 24);

        {
            uint64_t env_mid = 0;
            int32_t st, df;
            memcpy(&env_mid, resp + 16, 8);
            st = (int32_t)(env_mid >> 32);
            df = st - (int32_t)time(NULL);
            if (df > -31536000 && df < 31536000) {
                s->c.time_diff = df;
                s->auth.server_time_diff = df;
            }
        }

        memcpy(&mlen, resp + 28, 4);
        if (mlen < 0 || mlen > (len - 24) - 32) { lstrcpyA(err, "bad inner length"); return -1; }
        memcpy(resp, resp + 32, mlen);
        *resplen = mlen;
        if (*resplen < 4) { lstrcpyA(err, "empty body"); return -1; }
        memcpy(&ctor, resp, 4);
        from_rpc = 0;
        if (ctor == 0xa7eff811) {
            int bcode = 0;
            if (*resplen >= 20) memcpy(&bcode, resp + 16, 4);
            if (!resynced) {
                resynced = 1;
                s->seq = 0;
                s->c.last_msg_id = 0;
                if (session_send(s, body, &sent_id, err, errlen) == 0) continue;
            }
            wsprintfA(err, "bad_msg_notification (code %d)", bcode);
            return -1;
        }
        if (getenv("MTP_DEBUG")) { fprintf(stderr, "pkt ctor=%08x len=%d\n", ctor, *resplen); fflush(stderr); }

        if (ctor == 0xedab447b) {
            int64_t newsalt = 0;
            memcpy(&newsalt, resp + 20, 8);
            s->auth.server_salt = newsalt;
            if (session_send(s, body, &sent_id, err, errlen) != 0) return -1;
            continue;
        }

process:
        if (ctor == 0x3072cfa1) {  /* gzip_packed */
            static uint8_t gzbuf[1 << 18];
            int off = 4, l, glen;
            if (off >= *resplen) goto next_packet;
            l = resp[off++];
            if (l == 254) {
                if (off + 3 > *resplen) goto next_packet;
                l = resp[off] | (resp[off + 1] << 8) | (resp[off + 2] << 16);
                off += 3;
            }
            if (off + l > *resplen) goto next_packet;
            if (gz_unpack(resp + off, l, gzbuf, sizeof(gzbuf), &glen) != 0) {
                lstrcpyA(err, "gzip decode failed");
                return -1;
            }
            memcpy(resp, gzbuf, glen);
            *resplen = glen;
            if (*resplen < 4) goto next_packet;
            memcpy(&ctor, resp, 4);
            goto process;
        }
        if (ctor == 0x73f1f8dc) {  /* msg_container */
            off = 4;
            if (*resplen >= 8) {
                uint32_t vc;
                memcpy(&vc, resp + 4, 4);
                if (vc == 0x1cb5c415) off = 8;
            }
            if (*resplen < off + 4) goto next_packet;
            memcpy(&count, resp + off, 4);
            pos = off + 4;
            found = 0;
            for (k = 0; k < count; k++) {
                if (pos + 16 > *resplen) break;
                memcpy(&mlen, resp + pos + 12, 4);
                if (mlen < 4 || pos + 16 + mlen > *resplen) break;
                memcpy(&c2, resp + pos + 16, 4);
                if (c2 == 0xf35c6d01) {
                    uint64_t rid = 0;
                    memcpy(&rid, resp + pos + 16 + 4, 8);
                    if (rid == sent_id) {
                        memmove(resp, resp + pos + 16 + 12, mlen - 12);
                        *resplen = mlen - 12;
                        found = 1;
                        from_rpc = 1;
                        break;
                    }
                }
                pos += 16 + mlen;
            }
            if (!found) goto next_packet;
            memcpy(&ctor, resp, 4);
            goto process;
        }
        if (ctor == 0xf35c6d01) {  /* rpc_result */
            uint64_t rid = 0;
            if (*resplen < 16) goto next_packet;
            memcpy(&rid, resp + 4, 8);
            if (rid != sent_id) goto next_packet;
            memmove(resp, resp + 12, *resplen - 12);
            *resplen -= 12;
            memcpy(&ctor, resp, 4);
            from_rpc = 1;
            goto process;
        }
        if (!from_rpc && (ctor == 0x74ae4240 || ctor == 0x725b04c3 || ctor == 0x78d4dec1 ||
            ctor == 0xe317af7e || ctor == 0x313bc7f8 || ctor == 0x4d6deea5 ||
            ctor == 0x9015f25c))
            goto next_packet;   /* async updates, not our answer */
        if (ctor == 0x3072cfa1) {
            if (getenv("MTP_DEBUG")) {
                int k;
                fprintf(stderr, "gzip header:");
                for (k = 0; k < 16 && k + 4 < *resplen; k++) fprintf(stderr, " %02x", resp[4 + k]);
                fprintf(stderr, "\n");
            }
            lstrcpyA(err, "gzip response not supported");
            return -1;
        }
        if (ctor == 0x9ec20908 || ctor == 0x62d6b459 || ctor == 0x347773c5)
            goto next_packet;
        return 0;

next_packet:
        ;
    }
    lstrcpyA(err, "timeout waiting for response");
    return -1;
}
int mtp_auth_save(const MtpAuth* a, const char* path)
{
    FILE* f = fopen(path, "wb");
    uint32_t magic = 0x41494d54;
    if (!f) return -1;
    fwrite(&magic, 4, 1, f);
    fwrite(a, sizeof(*a), 1, f);
    fclose(f);
    return 0;
}

int mtp_auth_load(MtpAuth* a, const char* path)
{
    FILE* f = fopen(path, "rb");
    uint32_t magic = 0;
    if (!f) return -1;
    if (fread(&magic, 4, 1, f) != 1 || magic != 0x41494d54) { fclose(f); return -1; }
    if (fread(a, sizeof(*a), 1, f) != 1) { fclose(f); return -1; }
    fclose(f);
    return 0;
}
void mtp_session_get_auth(MtpSession* so, MtpAuth* out)
{
    MtpSessionImpl* s = (MtpSessionImpl*)so->impl;
    if (s) *out = s->auth;
}