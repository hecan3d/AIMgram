#ifndef AIMTG_MTPROTO_H
#define AIMTG_MTPROTO_H

#include <stdint.h>
#include "crypto.h"

struct MtpAuth {
    uint8_t  key[256];
    int64_t  key_id;
    int64_t  server_salt;
    int32_t  server_time_diff;
    int      dc;
};

/* blocking handshake against a specific DC ip:port; returns 0 on success */
int mtp_handshake(const char* host, int port, int dc, MtpAuth* out,
                  char* err, int errlen);
int mtp_handshake_mode(const char* host, int port, int dc, int mode, MtpAuth* out,
                       char* err, int errlen);

/* helpers used by the rest of the client */
struct TlWriter {
    uint8_t buf[4096];
    int n;
};
void tw_u32(TlWriter* w, uint32_t v);
void tw_i32(TlWriter* w, int32_t v);
void tw_u64(TlWriter* w, uint64_t v);
void tw_i64(TlWriter* w, int64_t v);
void tw_raw(TlWriter* w, const void* p, int len);
void tw_str(TlWriter* w, const void* p, int len);

struct TlReader {
    const uint8_t* p;
    int n;
    int ok;
};
uint32_t tr_u32(TlReader* r);
int32_t  tr_i32(TlReader* r);
uint64_t tr_u64(TlReader* r);
int64_t  tr_i64(TlReader* r);
const uint8_t* tr_raw(TlReader* r, int len);
int tr_str(TlReader* r, const uint8_t** out, int* outlen);

int mtp_auth_save(const MtpAuth* a, const char* path);
int mtp_auth_load(MtpAuth* a, const char* path);

/* encrypted session */
struct MtpSession { void* impl; };
int mtp_session_open(MtpSession* out, const char* host, int port, int dc, int mode,
                     const MtpAuth* auth, char* err, int errlen);
void mtp_session_close(MtpSession* s);
void mtp_session_get_auth(MtpSession* s, MtpAuth* out);
int mtp_session_call(MtpSession* s, const TlWriter* body, uint8_t* resp, int max,
                     int* resplen, char* err, int errlen);

#endif
