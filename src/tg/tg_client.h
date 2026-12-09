#ifndef AIMTG_TG_CLIENT_H
#define AIMTG_TG_CLIENT_H

#include <stdint.h>
#include "mtproto.h"

#define TG_MAX_DIALOGS 300
#define TG_MAX_MSGS 200

struct TgDialog {
    int type;               /* 1 user, 2 basic group, 3 channel */
    int64_t id;
    int64_t access_hash;
    int64_t top_message;
    int unread;
    int pinned;
    int folder_id;
    int date;
    char title[160];
    char username[96];
    char preview[200];
};

struct TgMsg {
    int id;
    int date;
    int out;
    int from_type;
    int64_t from_id;
    char from[96];
    char text[2048];
    int media_kind;          /* 0 none, 1 photo, 2 video */
    int media_w, media_h;
    int64_t media_id;
    int64_t media_access;
    int media_dc;
    unsigned char mref[128];
    int mreflen;
    char thumb[8];
    long long media_size;
};

struct TgClient {
    MtpSession s;
    MtpAuth auth;
    int api_id;
    int inited;
    int64_t self_id;
    int64_t self_access;
    char sess_path[300];
    char self_name[128];
    char self_username[96];
};

struct TgSessionMeta {
    char file[64];
    char phone[32];
    char name[96];
    char username[64];
    int api_id;
};

void tg_sessions_dir(char* out, int cap);
void tg_session_path(const char* file, char* out, int cap);
int  tg_sessions_scan(TgSessionMeta* out, int max);
int  tg_session_save_meta(const char* file, const char* phone, const char* name,
                          const char* username, int api_id);
void tg_session_update_name(const char* file, const char* name, const char* username);
void tg_session_set_current(const char* file);
int  tg_session_get_current(char* out, int cap);
int  tg_session_delete(const char* file);

int tg_open(TgClient* c, const char* sessfile, int api_id, char* err, int errlen);
void tg_close(TgClient* c);

int tg_fetch_dialogs(TgClient* c, TgDialog* out, int max, int* total, int folder_id, char* err, int errlen);
int tg_cache_save(const char* path, const TgDialog* d, int n, int total);
int tg_cache_load(const char* path, TgDialog* d, int max, int* outn, int* outtotal);
int tg_fetch_history(TgClient* c, int peer_type, int64_t peer_id, int64_t access,
                     int limit, TgMsg* out, int max, char* err, int errlen);
int tg_send_text(TgClient* c, int peer_type, int64_t peer_id, int64_t access,
                 const char* text, char* err, int errlen);
int tg_download_preview(TgClient* c, const TgMsg* m, const char* path, char* err, int errlen);
int tg_download_full(TgClient* c, int kind, int64_t id, int64_t access, int dc,
                     const unsigned char* ref, int reflen,
                     const char* path, char* err, int errlen);
int tg_fetch_self(TgClient* c, char* err, int errlen);
int tg_login_send(TgClient* c, const char* sessfile, int api_id, const char* api_hash,
                  const char* phone, char* code_hash, int cap, char* err, int errlen);
int tg_login_code(TgClient* c, const char* sessfile, int api_id, const char* phone,
                  const char* code_hash, const char* code, int* need_password,
                  char* err, int errlen);
int tg_login_password(TgClient* c, const char* sessfile, int api_id, const char* password,
                      char* err, int errlen);

int tg_resolve_username(TgClient* c, const char* username,
                        int* out_type, int64_t* out_id, int64_t* out_access,
                        char* out_title, int titlecap, char* err, int errlen);

#endif
