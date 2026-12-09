/* tg_client.cpp - high level Telegram calls used by the UI */
#include "tg_client.h"
#include "tl.h"
#include "crypto.h"
#include "srp.h"
#include "emoji.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <windows.h>

struct Ent {
    int type;
    int64_t id;
    int64_t ah;
    char title[160];
    char uname[96];
};

struct Maps {
    Ent u[400]; int nu;
    Ent c[400]; int nc;
};

static void write_input_peer(TlWriter* w, int type, int64_t id, int64_t access);


static void media_label(const uint8_t* p, int n, uint32_t ctor, char* out, int cap)
{
    const char* nm = tl_ctor_name(ctor);
    out[0] = 0;
    if (!strcmp(nm, "messageMediaPhoto")) { strcpy(out, "[photo]"); return; }
    if (!strcmp(nm, "messageMediaWebPage")) { strcpy(out, "[link]"); return; }
    if (!strcmp(nm, "messageMediaGeo") || !strcmp(nm, "messageMediaGeoLive")) { strcpy(out, "[location]"); return; }
    if (!strcmp(nm, "messageMediaContact")) { strcpy(out, "[contact]"); return; }
    if (!strcmp(nm, "messageMediaPoll")) { strcpy(out, "[poll]"); return; }
    if (!strcmp(nm, "messageMediaDice")) { strcpy(out, "[dice]"); return; }
    if (!strcmp(nm, "messageMediaGame")) { strcpy(out, "[game]"); return; }
    if (!strcmp(nm, "messageMediaInvoice")) { strcpy(out, "[invoice]"); return; }
    if (!strcmp(nm, "messageMediaStory")) { strcpy(out, "[story]"); return; }
    if (!strcmp(nm, "messageMediaEmpty") || !strcmp(nm, "messageMediaUnsupported")) return;

    if (!strcmp(nm, "messageMediaDocument")) {
        TlVal doc, attrs;
        if (tl_get(p, n, ctor, "document", &doc) == 0 && doc.kind == 4) {
            char mime[96];
            memset(mime, 0, sizeof(mime));
            if (tl_get(doc.p, doc.len, doc.ctor, "mime_type", &attrs) == 0 && attrs.kind == 3) {
                int l = attrs.len < 95 ? attrs.len : 95;
                memcpy(mime, attrs.p, l);
                mime[l] = 0;
            }
            if (tl_get(doc.p, doc.len, doc.ctor, "attributes", &attrs) == 0 && attrs.kind == 5) {
                int idx = 0;
                uint32_t ac;
                const uint8_t* ap;
                int al;
                while (tl_vec_next(&attrs, &idx, &ac, &ap, &al)) {
                    const char* an = tl_ctor_name(ac);
                    if (!strcmp(an, "documentAttributeSticker")) {
                        TlVal alt;
                        char emo[64];
                        emo[0] = 0;
                        if (tl_get(ap, al, ac, "alt", &alt) == 0 && alt.kind == 3 && alt.len > 0) {
                            int l = alt.len < 63 ? alt.len : 63;
                            memcpy(emo, alt.p, l);
                            emo[l] = 0;
                            EmojiToText(emo, sizeof(emo));
                            {
                                int q;
                                for (q = 0; emo[q]; q++)
                                    if ((unsigned char)emo[q] >= 0x80) { emo[0] = 0; break; }
                            }
                        }
                        if (emo[0]) _snprintf(out, cap - 1, "[sticker %s]", emo);
                        else strcpy(out, "[sticker]");
                        return;
                    }
                    if (!strcmp(an, "documentAttributeAnimated")) {
                        char alt2[64];
                        alt2[0] = 0;
                        (void)alt2;
                        /* check for stickers in other attributes first */
                        continue;
                    }
                    if (!strcmp(an, "documentAttributeVideo")) { strcpy(out, "[video]"); return; }
                    if (!strcmp(an, "documentAttributeAudio")) {
                        TlVal voice;
                        if (tl_get(ap, al, ac, "voice", &voice) == 0) strcpy(out, "[voice]");
                        else strcpy(out, "[audio]");
                        return;
                    }
                    if (!strcmp(an, "documentAttributeFilename")) {
                        TlVal fn;
                        char nm2[96];
                        nm2[0] = 0;
                        if (tl_get(ap, al, ac, "file_name", &fn) == 0 && fn.kind == 3 && fn.len > 0) {
                            int l = fn.len < 95 ? fn.len : 95;
                            memcpy(nm2, fn.p, l);
                            nm2[l] = 0;
                        }
                        _snprintf(out, cap - 1, "[file %s]", nm2[0] ? nm2 : "?");
                        return;
                    }
                }
            }
            if (!strcmp(mime, "application/x-tgsticker") || !strcmp(mime, "image/webp")) {
                strcpy(out, "[sticker]");
                return;
            }
            strcpy(out, "[file]");
            return;
        }
        strcpy(out, "[file]");
        return;
    }
    strcpy(out, "[media]");
}static int pick_thumb(const uint8_t* p, int n, uint32_t ctor, const char* field,
                      char* type, int tcap, int* w, int* h, long long* size)
{
    TlVal vec;
    int idx = 0;
    uint32_t c;
    const uint8_t* q;
    int qn;
    char best[8];
    int bw = 0, bh = 0, found = 0;
    long long bs = 0;

    best[0] = 0;
    if (tl_get(p, n, ctor, field, &vec) != 0 || vec.kind != 5) return -1;
    while (tl_vec_next(&vec, &idx, &c, &q, &qn)) {
        const char* nm = tl_ctor_name(c);
        TlVal tv;
        char t[8];
        int tw = 0, th = 0, l;
        long long sz = 0;

        if (strcmp(nm, "photoSize") && strcmp(nm, "photoSizeProgressive")) continue;
        if (tl_get(q, qn, c, "type", &tv) != 0 || tv.kind != 3) continue;
        l = tv.len < 7 ? tv.len : 7;
        memcpy(t, tv.p, l);
        t[l] = 0;
        if (tl_get(q, qn, c, "w", &tv) == 0) tw = (int)tv.i;
        if (tl_get(q, qn, c, "h", &tv) == 0) th = (int)tv.i;
        if (tl_get(q, qn, c, "size", &tv) == 0) sz = tv.i;
        else if (tl_get(q, qn, c, "sizes", &tv) == 0 && tv.kind == 5 && tv.count > 0) {
            uint32_t last = 0;
            memcpy(&last, tv.elems + 4 * (tv.count - 1), 4);
            sz = (long long)last;
        }
        if (!found) { strncpy(best, t, sizeof(best) - 1); best[sizeof(best) - 1] = 0; bw = tw; bh = th; bs = sz; found = 1; }
        if (!strcmp(t, "m")) { strncpy(best, t, sizeof(best) - 1); best[sizeof(best) - 1] = 0; bw = tw; bh = th; bs = sz; break; }
    }
    if (!found) return -1;
    strncpy(type, best, tcap - 1);
    type[tcap - 1] = 0;
    *w = bw; *h = bh; *size = bs;
    return 0;
}

static void extract_media(const uint8_t* p, int n, uint32_t ctor, TgMsg* msg)
{
    const char* nm = tl_ctor_name(ctor);

    if (!strcmp(nm, "messageMediaPhoto")) {
        TlVal ph, v;
        if (tl_get(p, n, ctor, "photo", &ph) == 0 && ph.kind == 4 &&
            !strcmp(tl_ctor_name(ph.ctor), "photo")) {
            if (tl_get(ph.p, ph.len, ph.ctor, "id", &v) == 0) msg->media_id = v.i;
            if (tl_get(ph.p, ph.len, ph.ctor, "access_hash", &v) == 0) msg->media_access = v.i;
            if (tl_get(ph.p, ph.len, ph.ctor, "dc_id", &v) == 0) msg->media_dc = (int)v.i;
            if (tl_get(ph.p, ph.len, ph.ctor, "file_reference", &v) == 0 && v.kind == 3) {
                int l = v.len > 128 ? 128 : v.len;
                memcpy(msg->mref, v.p, l);
                msg->mreflen = l;
            }
            msg->media_kind = 1;
            if (pick_thumb(ph.p, ph.len, ph.ctor, "sizes", msg->thumb, sizeof(msg->thumb),
                           &msg->media_w, &msg->media_h, &msg->media_size) != 0) {
                msg->media_kind = 0;
                msg->thumb[0] = 0;
            }
        }
        return;
    }

    if (!strcmp(nm, "messageMediaDocument")) {
        TlVal doc, v, attrs;
        int isVideo = 0;
        if (tl_get(p, n, ctor, "video", &v) == 0) isVideo = 1;
        if (tl_get(p, n, ctor, "document", &doc) != 0 || doc.kind != 4 ||
            strcmp(tl_ctor_name(doc.ctor), "document")) return;
        if (tl_get(doc.p, doc.len, doc.ctor, "attributes", &attrs) == 0 && attrs.kind == 5) {
            int idx = 0;
            uint32_t ac;
            const uint8_t* ap;
            int al;
            while (tl_vec_next(&attrs, &idx, &ac, &ap, &al)) {
                if (!strcmp(tl_ctor_name(ac), "documentAttributeVideo")) { isVideo = 1; break; }
            }
        }
        if (!isVideo) return;
        msg->media_kind = 2;
        if (tl_get(doc.p, doc.len, doc.ctor, "id", &v) == 0) msg->media_id = v.i;
        if (tl_get(doc.p, doc.len, doc.ctor, "access_hash", &v) == 0) msg->media_access = v.i;
        if (tl_get(doc.p, doc.len, doc.ctor, "dc_id", &v) == 0) msg->media_dc = (int)v.i;
        if (tl_get(doc.p, doc.len, doc.ctor, "file_reference", &v) == 0 && v.kind == 3) {
            int l = v.len > 128 ? 128 : v.len;
            memcpy(msg->mref, v.p, l);
            msg->mreflen = l;
        }
        if (pick_thumb(doc.p, doc.len, doc.ctor, "thumbs", msg->thumb, sizeof(msg->thumb),
                       &msg->media_w, &msg->media_h, &msg->media_size) != 0) {
            msg->thumb[0] = 0;
        }
    }
}

static int get_str(const uint8_t* p, int n, uint32_t c, const char* f, char* out, int cap)
{
    TlVal v;
    int sl;
    out[0] = 0;
    if (tl_get(p, n, c, f, &v) != 0 || v.kind != 3) return -1;
    sl = v.len;
    if (sl > cap - 1) sl = cap - 1;
    memcpy(out, v.p, sl);
    out[sl] = 0;
    return 0;
}

static int64_t get_i64(const uint8_t* p, int n, uint32_t c, const char* f)
{
    TlVal v;
    if (tl_get(p, n, c, f, &v) != 0) return 0;
    return v.i;
}

static int get_int(const uint8_t* p, int n, uint32_t c, const char* f, int def)
{
    TlVal v;
    if (tl_get(p, n, c, f, &v) != 0) return def;
    return (int)v.i;
}

static int split_body(const uint8_t* b, int n, uint32_t* ctor, const uint8_t** p, int* plen)
{
    if (n < 4) return -1;
    memcpy(ctor, b, 4);
    *p = b + 4;
    *plen = n - 4;
    return 0;
}

static int rpc_error(const uint8_t* b, int n, char* out, int cap)
{
    int code, l;
    if (n < 12 || memcmp(b, "\x19\xca\x44\x21", 4) != 0) return 0;
    memcpy(&code, b + 4, 4);
    l = b[8];
    if (l > cap - 20) l = cap - 20;
    if (l < 0) l = 0;
    memcpy(out, b + 9, l);
    out[l] = 0;
    {
        char tmp[32];
        sprintf(tmp, " (code %d)", code);
        strncat(out, tmp, cap - strlen(out) - 1);
    }
    return 1;
}

static int add_months_wrap(TgClient* c, TlWriter* w)
{
    if (c->inited) return 0;
    tw_u32(w, 0xda9b0d0d);
    tw_i32(w, 236);
    tw_u32(w, 0xc1cd5ea9);
    tw_i32(w, 0);
    tw_i32(w, c->api_id);
    tw_str(w, "AIMTG", 5);
    tw_str(w, "Windows", 7);
    tw_str(w, "5.9.3797", 8);
    tw_str(w, "en", 2);
    tw_str(w, "", 0);
    tw_str(w, "en", 2);
    c->inited = 1;
    return 0;
}

static int call(TgClient* c, TlWriter* w, uint8_t* resp, int max, int* rlen, char* err, int errlen)
{
    TlWriter full;
    int r;
    if (c->inited) {
        r = mtp_session_call(&c->s, w, resp, max, rlen, err, errlen);
    } else {
        full.n = 0;
        add_months_wrap(c, &full);
        tw_raw(&full, w->buf, w->n);
        r = mtp_session_call(&c->s, &full, resp, max, rlen, err, errlen);
    }
    if (r == 0) {
        MtpAuth upd;
        mtp_session_get_auth(&c->s, &upd);
        if (upd.server_time_diff != c->auth.server_time_diff) {
            c->auth = upd;
            if (c->sess_path[0]) mtp_auth_save(&c->auth, c->sess_path);
        }
    }
    return r;
}

int tg_open(TgClient* c, const char* sessfile, int api_id, char* err, int errlen)
{
    memset(c, 0, sizeof(*c));
    c->api_id = api_id;
    if (mtp_auth_load(&c->auth, sessfile) != 0) { strcpy(err, "no saved session"); return -1; }
    if (mtp_session_open(&c->s, "149.154.167.51", 443, c->auth.dc ? c->auth.dc : 2, 1,
                         &c->auth, err, errlen) != 0) return -1;
    c->inited = 0;
    strncpy(c->sess_path, sessfile, sizeof(c->sess_path) - 1);
    c->sess_path[sizeof(c->sess_path) - 1] = 0;
    return 0;
}

void tg_close(TgClient* c) { mtp_session_close(&c->s); }

static void parse_maps(const uint8_t* p, int n, uint32_t ctor, Maps* m)
{
    TlVal v;
    int idx;
    m->nu = m->nc = 0;
    if (tl_get(p, n, ctor, "users", &v) == 0) {
        uint32_t uc = ctor; const uint8_t* up = p; int un = n;
        idx = 0;
        while (tl_vec_next(&v, &idx, &uc, &up, &un) && m->nu < 400) {
            Ent* e = &m->u[m->nu];
            char last[96];
            memset(e, 0, sizeof(*e));
            e->type = 1;
            e->id = get_i64(up, un, uc, "id");
            e->ah = get_i64(up, un, uc, "access_hash");
            get_str(up, un, uc, "first_name", e->title, sizeof(e->title));
            if (get_str(up, un, uc, "last_name", last, sizeof(last)) == 0 && last[0]) {
                strncat(e->title, " ", sizeof(e->title) - strlen(e->title) - 1);
                strncat(e->title, last, sizeof(e->title) - strlen(e->title) - 1);
            }
            get_str(up, un, uc, "username", e->uname, sizeof(e->uname));
            m->nu++;
        }
    }
    if (tl_get(p, n, ctor, "chats", &v) == 0) {
        uint32_t cc = ctor; const uint8_t* cp = p; int cn = n;
        idx = 0;
        while (tl_vec_next(&v, &idx, &cc, &cp, &cn) && m->nc < 400) {
            Ent* e = &m->c[m->nc];
            memset(e, 0, sizeof(*e));
            e->id = get_i64(cp, cn, cc, "id");
            e->ah = get_i64(cp, cn, cc, "access_hash");
            get_str(cp, cn, cc, "title", e->title, sizeof(e->title));
            get_str(cp, cn, cc, "username", e->uname, sizeof(e->uname));
            if (!e->title[0]) continue;
            m->nc++;
        }
    }
}

static const char* find_name(Maps* m, int type, int64_t id)
{
    int i;
    if (type == 1) {
        for (i = 0; i < m->nu; i++) if (m->u[i].id == id) return m->u[i].title;
    } else {
        for (i = 0; i < m->nc; i++) if (m->c[i].id == id) return m->c[i].title;
    }
    return "";
}

int tg_fetch_self(TgClient* c, char* err, int errlen)
{
    static uint8_t resp[1 << 18];
    TlWriter w;
    int rlen = 0;

    w.n = 0;
    tw_u32(&w, 0x0d91a548);       /* users.getUsers */
    tw_u32(&w, 0x1cb5c415);       /* vector */
    tw_i32(&w, 1);
    tw_u32(&w, 0xf7c1b13f);       /* inputUserSelf */
    if (call(c, &w, resp, sizeof(resp), &rlen, err, errlen) != 0) return -1;
    if (rpc_error(resp, rlen, err, errlen)) return -1;
    {
        uint32_t vc, count;
        const uint8_t* p;
        int off, avail;
        if (rlen < 8) { strcpy(err, "self: short"); return -1; }
        memcpy(&vc, resp, 4);
        if (vc == 0x1cb5c415) {
            memcpy(&count, resp + 4, 4);
            off = 8;
        } else if (vc < 1000) {
            count = vc;          /* bare vector, seen on some servers */
            off = 4;
        } else {
            sprintf(err, "self: bad vector %08x len=%d", vc, rlen);
            return -1;
        }
        if (count < 1) { strcpy(err, "self: empty"); return -1; }
        p = resp + off;
        avail = rlen - off;
        {
            uint32_t uctor;
            int ulen;
            memcpy(&uctor, p, 4);
            if (tl_obj_len(p + 4, avail - 4, uctor, &ulen) != 0) { strcpy(err, "self: parse"); return -1; }
            c->self_id = get_i64(p + 4, ulen, uctor, "id");
            get_str(p + 4, ulen, uctor, "first_name", c->self_name, sizeof(c->self_name));
            {
                char last[96];
                if (get_str(p + 4, ulen, uctor, "last_name", last, sizeof(last)) == 0 && last[0]) {
                    strncat(c->self_name, " ", sizeof(c->self_name) - strlen(c->self_name) - 1);
                    strncat(c->self_name, last, sizeof(c->self_name) - strlen(c->self_name) - 1);
                }
            }
            get_str(p + 4, ulen, uctor, "username", c->self_username, sizeof(c->self_username));
            c->self_access = get_i64(p + 4, ulen, uctor, "access_hash");
        }
    }
    return 0;
}

int tg_fetch_dialogs(TgClient* c, TgDialog* out, int max, int* total, int folder_id, char* err, int errlen)
{
    static uint8_t resp[1 << 20];
    static Maps m;
    int n = 0, off_date = 0, off_id = 0, off_type = 0;
    int64_t off_peer = 0, off_access = 0;
    int first = 1;

    *total = 0;
    while (n < max) {
        TlWriter w;
        int rlen = 0, pageLimit = max - n, got = 0, i;
        uint32_t ctor;
        const uint8_t* p;
        int plen;
        TlVal vd, vm;
        int midx = 0;

        if (pageLimit > 100) pageLimit = 100;
        w.n = 0;
        tw_u32(&w, 0xa0f4cb4f);          /* messages.getDialogs */
        if (folder_id != 0) { tw_i32(&w, 2); tw_i32(&w, folder_id); }
        else tw_i32(&w, 0);
        tw_i32(&w, off_date);
        tw_i32(&w, off_id);
        write_input_peer(&w, off_type, off_peer, off_access);
        tw_i32(&w, pageLimit);
        tw_i64(&w, 0);
        if (call(c, &w, resp, sizeof(resp), &rlen, err, errlen) != 0) return n > 0 ? n : -1;
        if (rpc_error(resp, rlen, err, errlen)) return n > 0 ? n : -1;
        if (split_body(resp, rlen, &ctor, &p, &plen) != 0) return n > 0 ? n : -1;

        if (first) {
            TlVal v;
            if (tl_get(p, plen, ctor, "count", &v) == 0) *total = (int)v.i;
            first = 0;
        }
        parse_maps(p, plen, ctor, &m);
        if (tl_get(p, plen, ctor, "dialogs", &vd) != 0) break;
        if (tl_get(p, plen, ctor, "messages", &vm) != 0) vm.kind = 0;

        {
            int di = 0;
            uint32_t dctor;
            const uint8_t* dp;
            int dl;
            while (tl_vec_next(&vd, &di, &dctor, &dp, &dl) && n < max) {
                TgDialog* d = &out[n];
                TlVal peer;
                int64_t pid = 0;
                int ptype = 0, dup = 0;

                memset(d, 0, sizeof(*d));
                d->unread = get_int(dp, dl, dctor, "unread_count", 0);
                d->pinned = (tl_get(dp, dl, dctor, "pinned", &peer) == 0) ? 1 : 0;
                d->folder_id = get_int(dp, dl, dctor, "folder_id", folder_id);
                d->top_message = get_i64(dp, dl, dctor, "top_message");
                if (tl_get(dp, dl, dctor, "peer", &peer) == 0 && peer.kind == 4) {
                    TlVal idv;
                    if (peer.ctor == 0x59511722) { ptype = 1; tl_get(peer.p, peer.len, peer.ctor, "user_id", &idv); pid = idv.i; }
                    else if (peer.ctor == 0x36c6019a) { ptype = 2; tl_get(peer.p, peer.len, peer.ctor, "chat_id", &idv); pid = idv.i; }
                    else if (peer.ctor == 0xa2a5371e) { ptype = 3; tl_get(peer.p, peer.len, peer.ctor, "channel_id", &idv); pid = idv.i; }
                }
                d->type = ptype;
                d->id = pid;
                if (ptype == 1) {
                    for (i = 0; i < m.nu; i++) if (m.u[i].id == pid) {
                        strncpy(d->title, m.u[i].title, sizeof(d->title) - 1);
                        strncpy(d->username, m.u[i].uname, sizeof(d->username) - 1);
                        d->access_hash = m.u[i].ah;
                        break;
                    }
                } else if (ptype >= 2) {
                    for (i = 0; i < m.nc; i++) if (m.c[i].id == pid) {
                        strncpy(d->title, m.c[i].title, sizeof(d->title) - 1);
                        strncpy(d->username, m.c[i].uname, sizeof(d->username) - 1);
                        d->access_hash = m.c[i].ah;
                        break;
                    }
                }
                if (!d->title[0]) {
                    if (ptype == 1) sprintf(d->title, "User %I64d", (long long)pid);
                    else sprintf(d->title, "Chat %I64d", (long long)pid);
                }

                if (vm.kind == 5 && midx < vm.count) {
                    uint32_t mc;
                    const uint8_t* mp;
                    int ml, mi2 = midx;
                    if (tl_vec_next(&vm, &mi2, &mc, &mp, &ml)) {
                        TlVal msg;
                        d->date = get_int(mp, ml, mc, "date", 0);
                        TlVal mediav;
                        int haveMedia = (tl_get(mp, ml, mc, "media", &mediav) == 0 && mediav.kind == 4);
                        d->preview[0] = 0;
                        if (tl_get(mp, ml, mc, "message", &msg) == 0 && msg.kind == 3 && msg.len > 0) {
                            int sl = msg.len;
                            if (sl > (int)sizeof(d->preview) - 1) sl = (int)sizeof(d->preview) - 1;
                            memcpy(d->preview, msg.p, sl);
                            d->preview[sl] = 0;
                            EmojiToText(d->preview, sizeof(d->preview));
                        }
                        if (haveMedia) {
                            char lab[128];
                            media_label(mediav.p, mediav.len, mediav.ctor, lab, sizeof(lab));
                            if (lab[0]) {
                                if (d->preview[0])
                                    strncat(d->preview, " ", sizeof(d->preview) - strlen(d->preview) - 1);
                                strncat(d->preview, lab, sizeof(d->preview) - strlen(d->preview) - 1);
                            }
                        }
                        if (!d->preview[0]) strcpy(d->preview, "[empty]");
                    }
                    midx++;
                }

                for (i = 0; i < n; i++) if (out[i].type == d->type && out[i].id == d->id) { dup = 1; break; }
                if (dup) { memset(d, 0, sizeof(*d)); continue; }

                off_type = d->type;
                off_peer = d->id;
                off_access = d->access_hash;
                off_id = (int)d->top_message;
                off_date = d->date;
                n++;
                got++;
            }
        }

        if (got == 0) break;
        if (got < pageLimit) break;
        if (off_id == 0 && off_peer == 0) break;
    }
    return n;
}

int tg_cache_save(const char* path, const TgDialog* d, int n, int total)
{
    FILE* f = fopen(path, "wb");
    uint32_t magic = 0x434d4941u;
    int ver = 1;
    if (!f) return -1;
    fwrite(&magic, 4, 1, f);
    fwrite(&ver, 4, 1, f);
    fwrite(&n, 4, 1, f);
    fwrite(&total, 4, 1, f);
    if (n > 0) fwrite(d, sizeof(TgDialog), n, f);
    fclose(f);
    return 0;
}

int tg_cache_load(const char* path, TgDialog* d, int max, int* outn, int* outtotal)
{
    FILE* f = fopen(path, "rb");
    uint32_t magic = 0;
    int ver = 0, n = 0, t = 0;
    if (!f) return -1;
    if (fread(&magic, 4, 1, f) != 1 || magic != 0x434d4941u) { fclose(f); return -1; }
    if (fread(&ver, 4, 1, f) != 1 || ver != 1) { fclose(f); return -1; }
    if (fread(&n, 4, 1, f) != 1 || fread(&t, 4, 1, f) != 1) { fclose(f); return -1; }
    if (n < 0 || n > max) { fclose(f); return -1; }
    if (n > 0 && (int)fread(d, sizeof(TgDialog), n, f) != n) { fclose(f); return -1; }
    fclose(f);
    *outn = n;
    *outtotal = t;
    return 0;
}

static void write_input_peer(TlWriter* w, int type, int64_t id, int64_t access)
{
    if (type == 1) {
        tw_u32(w, 0xdde8a54c);
        tw_i64(w, id);
        tw_i64(w, access);
    } else if (type == 2) {
        tw_u32(w, 0x35a95cb9);
        tw_i64(w, id);
    } else if (type == 3) {
        tw_u32(w, 0x27bcbbfc);
        tw_i64(w, id);
        tw_i64(w, access);
    } else {
        tw_u32(w, 0x7da07ec9);       /* inputPeerSelf */
    }
}

int tg_fetch_history(TgClient* c, int peer_type, int64_t peer_id, int64_t access,
                     int limit, TgMsg* out, int max, char* err, int errlen)
{
    static uint8_t resp[1 << 20];
    static Maps m;
    TlWriter w;
    int rlen = 0, n = 0;
    uint32_t ctor;
    const uint8_t* p;
    int plen;
    TlVal vm;

    w.n = 0;
    tw_u32(&w, 0x4423e6c5);          /* messages.getHistory */
    write_input_peer(&w, peer_type, peer_id, access);
    tw_i32(&w, 0);
    tw_i32(&w, 0);
    tw_i32(&w, 0);
    tw_i32(&w, limit);
    tw_i32(&w, 0);
    tw_i32(&w, 0);
    tw_i64(&w, 0);
    if (call(c, &w, resp, sizeof(resp), &rlen, err, errlen) != 0) return -1;
    if (rpc_error(resp, rlen, err, errlen)) return -1;
    if (split_body(resp, rlen, &ctor, &p, &plen) != 0) { strcpy(err, "hist: short"); return -1; }
    parse_maps(p, plen, ctor, &m);
    if (tl_get(p, plen, ctor, "messages", &vm) != 0) { strcpy(err, "hist: no messages"); return -1; }

    {
        int idx = 0;
        uint32_t mc;
        const uint8_t* mp;
        int ml;
        while (tl_vec_next(&vm, &idx, &mc, &mp, &ml) && n < max) {
            TgMsg* msg = &out[n];
            TlVal v;
            int64_t from_id = 0;
            int from_type = 0;
            memset(msg, 0, sizeof(*msg));
            msg->id = get_int(mp, ml, mc, "id", 0);
            msg->date = get_int(mp, ml, mc, "date", 0);
            msg->out = (tl_get(mp, ml, mc, "out", &v) == 0) ? 1 : 0;
            {
                TlVal mediav;
                int haveMedia = (tl_get(mp, ml, mc, "media", &mediav) == 0 && mediav.kind == 4);
                msg->text[0] = 0;
                if (tl_get(mp, ml, mc, "message", &v) == 0 && v.kind == 3 && v.len > 0) {
                    int sl = v.len;
                    if (sl > (int)sizeof(msg->text) - 1) sl = (int)sizeof(msg->text) - 1;
                    memcpy(msg->text, v.p, sl);
                    msg->text[sl] = 0;
                    EmojiToText(msg->text, sizeof(msg->text));
                }
                if (haveMedia) {
                    extract_media(mediav.p, mediav.len, mediav.ctor, msg);
                    if (!(msg->media_kind && msg->thumb[0])) {
                        char lab[128];
                        media_label(mediav.p, mediav.len, mediav.ctor, lab, sizeof(lab));
                        if (lab[0]) {
                            if (msg->text[0])
                                strncat(msg->text, " ", sizeof(msg->text) - strlen(msg->text) - 1);
                            strncat(msg->text, lab, sizeof(msg->text) - strlen(msg->text) - 1);
                        }
                    }
                }
                if (!msg->text[0] && !(msg->media_kind && msg->thumb[0])) strcpy(msg->text, "[empty]");
            }
            if (tl_get(mp, ml, mc, "from_id", &v) == 0 && v.kind == 4) {
                TlVal idv;
                if (v.ctor == 0x59511722) { from_type = 1; tl_get(v.p, v.len, v.ctor, "user_id", &idv); from_id = idv.i; }
                else if (v.ctor == 0x36c6019a) { from_type = 2; tl_get(v.p, v.len, v.ctor, "chat_id", &idv); from_id = idv.i; }
                else if (v.ctor == 0xa2a5371e) { from_type = 3; tl_get(v.p, v.len, v.ctor, "channel_id", &idv); from_id = idv.i; }
            }
            if (!from_id) {
                if (peer_type == 1) { from_type = 1; from_id = peer_id; }
                else if (msg->out) { from_type = 1; from_id = c->self_id; }
            }
            msg->from_type = from_type;
            msg->from_id = from_id;
            if (from_id) {
                strncpy(msg->from, find_name(&m, from_type, from_id), sizeof(msg->from) - 1);
                if (!msg->from[0] && msg->out && from_id == c->self_id)
                    strncpy(msg->from, c->self_name, sizeof(msg->from) - 1);
            }
            if (!msg->from[0]) strcpy(msg->from, msg->out ? "You" : "Unknown");
            n++;
        }
    }
    return n;
}

int tg_send_text(TgClient* c, int peer_type, int64_t peer_id, int64_t access,
                 const char* text, char* err, int errlen)
{
    static uint8_t resp[1 << 18];
    TlWriter w;
    int rlen = 0;
    uint8_t rnd[8];
    uint64_t rid;

    rnd_bytes(rnd, 8);
    rid = 0;
    memcpy(&rid, rnd, 8);

    w.n = 0;
    tw_u32(&w, 0xfef48f62);          /* messages.sendMessage */
    tw_i32(&w, 0);                   /* flags */
    write_input_peer(&w, peer_type, peer_id, access);
    tw_str(&w, text, (int)strlen(text));
    tw_u64(&w, rid);
    if (call(c, &w, resp, sizeof(resp), &rlen, err, errlen) != 0) return -1;
    if (rpc_error(resp, rlen, err, errlen)) return -1;
    return 0;
}

int tg_resolve_username(TgClient* c, const char* username,
                        int* out_type, int64_t* out_id, int64_t* out_access,
                        char* out_title, int titlecap, char* err, int errlen)
{
    static uint8_t resp[1 << 18];
    static Maps m;
    TlWriter w;
    int rlen = 0, i;
    uint32_t ctor;
    const uint8_t* p;
    int plen;
    TlVal peer;

    w.n = 0;
    tw_u32(&w, 0x725afbbc);       /* contacts.resolveUsername */
    tw_i32(&w, 0);
    tw_str(&w, username, (int)strlen(username));
    if (call(c, &w, resp, sizeof(resp), &rlen, err, errlen) != 0) return -1;
    if (rpc_error(resp, rlen, err, errlen)) return -1;
    if (split_body(resp, rlen, &ctor, &p, &plen) != 0) return -1;
    if (ctor != 0x7f077ad9) { strcpy(err, "bad resolvedPeer"); return -1; }

    parse_maps(p, plen, ctor, &m);
    if (tl_get(p, plen, ctor, "peer", &peer) != 0 || peer.kind != 4) { strcpy(err, "no peer"); return -1; }

    *out_type = 0; *out_id = 0; *out_access = 0;
    if (out_title && titlecap > 0) out_title[0] = 0;

    if (peer.ctor == 0x59511722) {
        TlVal idv;
        *out_type = 1;
        tl_get(peer.p, peer.len, peer.ctor, "user_id", &idv);
        *out_id = idv.i;
        for (i = 0; i < m.nu; i++) if (m.u[i].id == *out_id) {
            *out_access = m.u[i].ah;
            if (out_title) strncpy(out_title, m.u[i].title, titlecap - 1);
            break;
        }
    } else if (peer.ctor == 0x36c6019a) {
        TlVal idv;
        *out_type = 2;
        tl_get(peer.p, peer.len, peer.ctor, "chat_id", &idv);
        *out_id = idv.i;
        for (i = 0; i < m.nc; i++) if (m.c[i].id == *out_id) {
            if (out_title) strncpy(out_title, m.c[i].title, titlecap - 1);
            break;
        }
    } else if (peer.ctor == 0xa2a5371e) {
        TlVal idv;
        *out_type = 3;
        tl_get(peer.p, peer.len, peer.ctor, "channel_id", &idv);
        *out_id = idv.i;
        for (i = 0; i < m.nc; i++) if (m.c[i].id == *out_id) {
            *out_access = m.c[i].ah;
            if (out_title) strncpy(out_title, m.c[i].title, titlecap - 1);
            break;
        }
    } else {
        strcpy(err, "unknown peer type");
        return -1;
    }
    return 0;
}
/* ---------------- login ---------------- */

static int err_or_ok(const uint8_t* b, int n, char* err, int cap)
{
    if (n >= 4 && memcmp(b, "\x19\xca\x44\x21", 4) == 0) {
        int code;
        int l;
        char msg[200];
        memcpy(&code, b + 4, 4);
        l = b[8];
        if (l > 180) l = 180;
        if (l < 0) l = 0;
        memcpy(msg, b + 9, l);
        msg[l] = 0;
        sprintf(err, "%s (code %d)", msg, code);
        return -1;
    }
    return 0;
}

int tg_login_send(TgClient* c, const char* sessfile, int api_id, const char* api_hash,
                  const char* phone, char* code_hash, int cap, char* err, int errlen)
{
    static uint8_t resp[1 << 18];
    MtpAuth a;
    TlWriter w;
    int rlen = 0;
    uint32_t ctor;
    const uint8_t* p;
    int plen;
    TlVal v;

    if (mtp_handshake_mode("149.154.167.51", 443, 2, 1, &a, err, errlen) != 0) return -1;
    if (mtp_auth_save(&a, sessfile) != 0) { strcpy(err, "cannot save session"); return -1; }
    if (tg_open(c, sessfile, api_id, err, errlen) != 0) return -1;

    w.n = 0;
    tw_u32(&w, 0xa677244f);      /* auth.sendCode */
    tw_str(&w, phone, (int)strlen(phone));
    tw_i32(&w, api_id);
    tw_str(&w, api_hash, (int)strlen(api_hash));
    tw_u32(&w, 0xad253d78);      /* codeSettings */
    tw_i32(&w, 0);
    if (call(c, &w, resp, sizeof(resp), &rlen, err, errlen) != 0) return -1;
    if (err_or_ok(resp, rlen, err, errlen)) return -1;
    if (split_body(resp, rlen, &ctor, &p, &plen) != 0) { strcpy(err, "short sentCode"); return -1; }
    if (ctor != 0x5e002502) { sprintf(err, "unexpected sentCode %08x", ctor); return -1; }
    {
        const uint8_t* q = p;
        int n = plen;
        uint32_t flags2, tctor;
        int tl, l, prefix;
        if (n < 8) { strcpy(err, "short sentCode body"); return -1; }
        memcpy(&flags2, q, 4); q += 4; n -= 4;
        memcpy(&tctor, q, 4);
        if (tl_obj_len(q + 4, n - 4, tctor, &tl) != 0) { strcpy(err, "bad sentCode type"); return -1; }
        q += 4 + tl; n -= 4 + tl;
        if (n < 1) { strcpy(err, "no phone_code_hash"); return -1; }
        l = q[0];
        prefix = 1;
        if (l < 254) { q++; n--; }
        else {
            if (n < 4) { strcpy(err, "bad hash length"); return -1; }
            l = q[1] | (q[2] << 8) | (q[3] << 16);
            q += 4; n -= 4;
            prefix = 4;
        }
        if (l <= 0 || l > n || l > cap - 1) { strcpy(err, "bad hash"); return -1; }
        memcpy(code_hash, q, l);
        code_hash[l] = 0;
        (void)prefix;
        (void)flags2;
    }
    return 0;
}

int tg_login_code(TgClient* c, const char* sessfile, int api_id, const char* phone,
                  const char* code_hash, const char* code, int* need_password,
                  char* err, int errlen)
{
    static uint8_t resp[1 << 18];
    TlWriter w;
    int rlen = 0;
    uint32_t ctor;

    *need_password = 0;
    if (tg_open(c, sessfile, api_id, err, errlen) != 0) return -1;

    w.n = 0;
    tw_u32(&w, 0x8d52a951);      /* auth.signIn */
    tw_i32(&w, 1);               /* phone_code present */
    tw_str(&w, phone, (int)strlen(phone));
    tw_str(&w, code_hash, (int)strlen(code_hash));
    tw_str(&w, code, (int)strlen(code));
    if (call(c, &w, resp, sizeof(resp), &rlen, err, errlen) != 0) return -1;
    if (err_or_ok(resp, rlen, err, errlen)) {
        if (strstr(err, "SESSION_PASSWORD_NEEDED")) {
            *need_password = 1;
            err[0] = 0;
            return 0;
        }
        return -1;
    }
    memcpy(&ctor, resp, 4);
    if (ctor != 0x2ea2c0d4) { sprintf(err, "unexpected signIn %08x", ctor); return -1; }
    return 0;
}

int tg_login_password(TgClient* c, const char* sessfile, int api_id, const char* password,
                      char* err, int errlen)
{
    static uint8_t resp[1 << 18];
    TlWriter w;
    int rlen = 0;
    uint32_t ctor, actx;
    const uint8_t* p;
    int plen;
    TlVal salgo, sb, sid;
    const uint8_t *salt1, *salt2, *pb, *B;
    int s1len, s2len, plen2, Blen, g;
    uint8_t A[256], M1[32];
    int64_t srp_id = 0;

    if (tg_open(c, sessfile, api_id, err, errlen) != 0) return -1;

    w.n = 0;
    tw_u32(&w, 0x548a30f5);      /* account.getPassword */
    if (call(c, &w, resp, sizeof(resp), &rlen, err, errlen) != 0) return -1;
    if (err_or_ok(resp, rlen, err, errlen)) return -1;
    if (split_body(resp, rlen, &ctor, &p, &plen) != 0) { strcpy(err, "short password"); return -1; }
    if (ctor != 0x957b50fb) { sprintf(err, "unexpected password %08x", ctor); return -1; }

    if (tl_get(p, plen, ctor, "current_algo", &salgo) != 0 || salgo.kind != 4) {
        strcpy(err, "no current_algo");
        return -1;
    }
    actx = salgo.ctor;
    if (actx != 0x3a912d4a) { sprintf(err, "unsupported kdf %08x", actx); return -1; }
    {
        TlVal v;
        if (tl_get(salgo.p, salgo.len, actx, "salt1", &v) != 0) { strcpy(err, "salt1"); return -1; }
        salt1 = v.p; s1len = v.len;
        if (tl_get(salgo.p, salgo.len, actx, "salt2", &v) != 0) { strcpy(err, "salt2"); return -1; }
        salt2 = v.p; s2len = v.len;
        if (tl_get(salgo.p, salgo.len, actx, "g", &v) != 0) { strcpy(err, "g"); return -1; }
        g = (int)v.i;
        if (tl_get(salgo.p, salgo.len, actx, "p", &v) != 0) { strcpy(err, "p"); return -1; }
        pb = v.p; plen2 = v.len;
    }
    if (tl_get(p, plen, ctor, "srp_B", &sb) != 0 || sb.kind != 3) { strcpy(err, "no srp_B"); return -1; }
    B = sb.p; Blen = sb.len;
    if (tl_get(p, plen, ctor, "srp_id", &sid) != 0) { strcpy(err, "no srp_id"); return -1; }
    srp_id = sid.i;

    if (tg_srp_check(pb, plen2, g, salt1, s1len, salt2, s2len, B, Blen, password, A, M1) != 0) {
        strcpy(err, "SRP computation failed");
        return -1;
    }

    w.n = 0;
    tw_u32(&w, 0xd18b4d16);      /* auth.checkPassword */
    tw_u32(&w, 0xd27ff082);      /* inputCheckPasswordSRP */
    tw_i64(&w, srp_id);
    tw_str(&w, A, 256);
    tw_str(&w, M1, 32);
    if (call(c, &w, resp, sizeof(resp), &rlen, err, errlen) != 0) return -1;
    if (err_or_ok(resp, rlen, err, errlen)) return -1;
    memcpy(&ctor, resp, 4);
    if (ctor != 0x2ea2c0d4) { sprintf(err, "unexpected checkPassword %08x", ctor); return -1; }
    return 0;
}


/* ---------------- session store ---------------- */

void tg_sessions_dir(char* out, int cap)
{
    char d[MAX_PATH];
    GetModuleFileNameA(NULL, d, MAX_PATH);
    {
        char* p = strrchr(d, '\\');
        if (p) p[1] = 0;
    }
    strncat(d, "sessions", MAX_PATH - strlen(d) - 1);
    CreateDirectoryA(d, NULL);
    strncpy(out, d, cap - 1);
    out[cap - 1] = 0;
}

void tg_session_path(const char* file, char* out, int cap)
{
    char d[MAX_PATH];
    tg_sessions_dir(d, MAX_PATH);
    _snprintf(out, cap - 1, "%s\\%s", d, file);
    out[cap - 1] = 0;
}

static void ini_path(char* out, int cap)
{
    char d[MAX_PATH];
    GetModuleFileNameA(NULL, d, MAX_PATH);
    {
        char* p = strrchr(d, '\\');
        if (p) p[1] = 0;
    }
    strncat(d, "aimtg.ini", MAX_PATH - strlen(d) - 1);
    strncpy(out, d, cap - 1);
    out[cap - 1] = 0;
}

int tg_sessions_scan(TgSessionMeta* out, int max)
{
    char dir[MAX_PATH], pat[MAX_PATH];
    WIN32_FIND_DATAA fd;
    HANDLE h;
    int n = 0;

    tg_sessions_dir(dir, MAX_PATH);
    _snprintf(pat, sizeof(pat), "%s\\*.session", dir);
    h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        char full[MAX_PATH], meta[MAX_PATH];
        char* dot;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        if (n >= max) break;
        memset(&out[n], 0, sizeof(out[n]));
        strncpy(out[n].file, fd.cFileName, sizeof(out[n].file) - 1);
        _snprintf(meta, sizeof(meta), "%s\\%s", dir, fd.cFileName);
        strncpy(full, meta, sizeof(full) - 1);
        full[sizeof(full) - 1] = 0;
        dot = strrchr(full, '.');
        if (dot) lstrcpyA(dot, ".ini");
        GetPrivateProfileStringA("account", "phone", "", out[n].phone, sizeof(out[n].phone), full);
        GetPrivateProfileStringA("account", "name", "", out[n].name, sizeof(out[n].name), full);
        GetPrivateProfileStringA("account", "username", "", out[n].username, sizeof(out[n].username), full);
        out[n].api_id = GetPrivateProfileIntA("account", "api_id", 0, full);
        n++;
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return n;
}

int tg_session_save_meta(const char* file, const char* phone, const char* name,
                         const char* username, int api_id)
{
    char dir[MAX_PATH], meta[MAX_PATH];
    char num[16];
    tg_sessions_dir(dir, MAX_PATH);
    _snprintf(meta, sizeof(meta), "%s\\%s", dir, file);
    {
        char* dot = strrchr(meta, '.');
        if (dot) lstrcpyA(dot, ".ini");
    }
    WritePrivateProfileStringA("account", "phone", phone, meta);
    WritePrivateProfileStringA("account", "name", name, meta);
    WritePrivateProfileStringA("account", "username", username, meta);
    wsprintfA(num, "%d", api_id);
    WritePrivateProfileStringA("account", "api_id", num, meta);
    return 0;
}

void tg_session_set_current(const char* file)
{
    char ini[MAX_PATH];
    ini_path(ini, MAX_PATH);
    WritePrivateProfileStringA("telegram", "current", file, ini);
}

int tg_session_get_current(char* out, int cap)
{
    char ini[MAX_PATH];
    ini_path(ini, MAX_PATH);
    GetPrivateProfileStringA("telegram", "current", "", out, cap, ini);
    return out[0] ? 1 : 0;
}

int tg_session_delete(const char* file)
{
    char dir[MAX_PATH], full[MAX_PATH], meta[MAX_PATH];
    tg_sessions_dir(dir, MAX_PATH);
    _snprintf(full, sizeof(full), "%s\\%s", dir, file);
    strncpy(meta, full, sizeof(meta) - 1);
    meta[sizeof(meta) - 1] = 0;
    {
        char* dot = strrchr(meta, '.');
        if (dot) lstrcpyA(dot, ".ini");
    }
    DeleteFileA(full);
    DeleteFileA(meta);
    return 0;
}
void tg_session_update_name(const char* file, const char* name, const char* username)
{
    char dir[MAX_PATH], meta[MAX_PATH];
    tg_sessions_dir(dir, MAX_PATH);
    _snprintf(meta, sizeof(meta), "%s\\%s", dir, file);
    {
        char* dot = strrchr(meta, '.');
        if (dot) lstrcpyA(dot, ".ini");
    }
    WritePrivateProfileStringA("account", "name", name, meta);
    WritePrivateProfileStringA("account", "username", username, meta);
}
static void write_init_for(TlWriter* w, int api_id)
{
    tw_u32(w, 0xda9b0d0d);
    tw_i32(w, 236);
    tw_u32(w, 0xc1cd5ea9);
    tw_i32(w, 0);
    tw_i32(w, api_id);
    tw_str(w, "AIMTG", 5);
    tw_str(w, "Windows", 7);
    tw_str(w, "5.9.3797", 8);
    tw_str(w, "en", 2);
    tw_str(w, "", 0);
    tw_str(w, "en", 2);
}

static int call_sess(MtpSession* s, int* inited, int api_id, TlWriter* w,
                     uint8_t* resp, int max, int* rlen, char* err, int errlen)
{
    if (*inited) return mtp_session_call(s, w, resp, max, rlen, err, errlen);
    {
        TlWriter full;
        full.n = 0;
        write_init_for(&full, api_id);
        tw_raw(&full, w->buf, w->n);
        *inited = 1;
        return mtp_session_call(s, &full, resp, max, rlen, err, errlen);
    }
}

struct FileCtx {
    int dc;
    int inited;
    MtpSession s;
};

static FileCtx g_file[3];

static int dc_ip(int dc, char* out)
{
    static const char* ips[] = { "", "149.154.175.50", "149.154.167.51",
                                 "149.154.175.100", "149.154.167.91", "91.108.56.130" };
    if (dc < 1 || dc > 5) return 0;
    strcpy(out, ips[dc]);
    return 1;
}

static FileCtx* get_file_ctx(TgClient* c, int dc, char* err, int errlen)
{
    int i;
    char ip[32];
    MtpAuth fa;
    FileCtx* fc = 0;
    static uint8_t resp[1 << 16];

    for (i = 0; i < 3; i++) if (g_file[i].dc == dc) return &g_file[i];
    if (!dc_ip(dc, ip)) { strcpy(err, "unknown dc"); return 0; }
    if (mtp_handshake_mode(ip, 443, dc, 1, &fa, err, errlen) != 0) return 0;

    for (i = 0; i < 3; i++) if (!g_file[i].dc) { fc = &g_file[i]; break; }
    if (!fc) fc = &g_file[0];
    memset(&fc->s, 0, sizeof(fc->s));
    if (mtp_session_open(&fc->s, ip, 443, dc, 1, &fa, err, errlen) != 0) return 0;
    fc->dc = dc;
    fc->inited = 0;

    {
        TlWriter w;
        int rlen = 0;
        uint32_t ctor;
        const uint8_t* p;
        int plen;
        TlVal idv, bv;
        int64_t eid = 0;
        const uint8_t* eb = 0;
        int ebl = 0;

        w.n = 0;
        tw_u32(&w, 0xe5bfffcd);      /* auth.exportAuthorization */
        tw_i32(&w, dc);
        if (call(c, &w, resp, sizeof(resp), &rlen, err, errlen) != 0) return 0;
        if (err_or_ok(resp, rlen, err, errlen)) return 0;
        if (split_body(resp, rlen, &ctor, &p, &plen) != 0) return 0;
        if (tl_get(p, plen, ctor, "id", &idv) != 0) return 0;
        if (tl_get(p, plen, ctor, "bytes", &bv) != 0 || bv.kind != 3) return 0;
        eid = idv.i;
        eb = bv.p;
        ebl = bv.len;

        w.n = 0;
        tw_u32(&w, 0xa57a7dad);      /* auth.importAuthorization */
        tw_i64(&w, eid);
        tw_str(&w, eb, ebl);
        if (call_sess(&fc->s, &fc->inited, c->api_id, &w, resp, sizeof(resp), &rlen,
                      err, errlen) != 0) return 0;
        if (err_or_ok(resp, rlen, err, errlen)) return 0;
    }
    return fc;
}

static int download_file(TgClient* c, int kind, int64_t id, int64_t access, int dc0,
                         const unsigned char* ref, int reflen, const char* thumb,
                         long long fsize, const char* path, char* err, int errlen)
{
    static uint8_t resp[1 << 19];
    TlWriter w;
    FILE* f;
    long long off = 0;
    int total = 0;
    int rlen, limit = 128 * 1024;
    uint32_t ctor;
    const uint8_t* p;
    int plen;
    FileCtx* fc = 0;
    int dc;

    if (!id || !thumb || !thumb[0]) { strcpy(err, "no preview"); return -1; }
    f = fopen(path, "wb");
    if (!f) { strcpy(err, "cannot create preview file"); return -1; }

    dc = dc0 ? dc0 : c->auth.dc;
    if (dc != c->auth.dc) {
        fc = get_file_ctx(c, dc, err, errlen);
        if (!fc) { fclose(f); return -1; }
    }

    while (off < (fsize > 0 ? fsize : 2000000LL) && total < 4 * 1024 * 1024) {
        w.n = 0;
        tw_u32(&w, 0xbe5335be);              /* upload.getFile */
        tw_i32(&w, 1);                       /* precise */
        if (kind == 1) tw_u32(&w, 0x40181ffe);   /* inputPhotoFileLocation */
        else tw_u32(&w, 0xbad07584);         /* inputDocumentFileLocation */
        tw_i64(&w, id);
        tw_i64(&w, access);
        tw_str(&w, ref, reflen);
        tw_str(&w, thumb, (int)strlen(thumb));
        tw_i64(&w, off);
        tw_i32(&w, limit);
        if (fc != 0) {
            if (call_sess(&fc->s, &fc->inited, c->api_id, &w, resp, sizeof(resp), &rlen,
                          err, errlen) != 0) { fclose(f); remove(path); return -1; }
        } else {
            if (call(c, &w, resp, sizeof(resp), &rlen, err, errlen) != 0) {
                fclose(f); remove(path); return -1;
            }
        }
        if (err_or_ok(resp, rlen, err, errlen)) { fclose(f); remove(path); return -1; }
        if (split_body(resp, rlen, &ctor, &p, &plen) != 0) { fclose(f); remove(path); return -1; }
        if (ctor == 0xf18cda44) { strcpy(err, "cdn file not supported"); fclose(f); remove(path); return -1; }
        if (ctor != 0x096a18d5) { sprintf(err, "unexpected file %08x", ctor); fclose(f); remove(path); return -1; }
        if (getenv("MTP_DEBUG")) { fprintf(stderr, "file ctor=%08x plen=%d\n", ctor, plen); fflush(stderr); }
        {
            const uint8_t* q = p;
            int n = plen;
            uint32_t tctor;
            int tl, l;
            if (n < 8) break;
            memcpy(&tctor, q, 4);
            if (tl_obj_len(q + 4, n - 4, tctor, &tl) != 0) break;
            q += 4 + tl;
            n -= 4 + tl;
            if (n < 5) break;
            q += 4; n -= 4;              /* mtime */
            l = q[0];
            if (l < 254) { q++; n--; }
            else {
                if (n < 4) break;
                l = q[1] | (q[2] << 8) | (q[3] << 16);
                q += 4; n -= 4;
            }
            if (l <= 0 || l > n) break;
            if (getenv("MTP_DEBUG")) { fprintf(stderr, "chunk %d at %I64d\n", l, off); fflush(stderr); }
            fwrite(q, 1, l, f);
            total += l;
            off += l;
            if (l < limit) break;
        }
    }
    fclose(f);
    if (total <= 0) { remove(path); strcpy(err, "empty preview"); return -1; }
    return 0;
}

int tg_download_preview(TgClient* c, const TgMsg* m, const char* path, char* err, int errlen)
{
    return download_file(c, m->media_kind, m->media_id, m->media_access, m->media_dc,
                         m->mref, m->mreflen, m->thumb, m->media_size, path, err, errlen);
}

int tg_download_full(TgClient* c, int kind, int64_t id, int64_t access, int dc,
                     const unsigned char* ref, int reflen,
                     const char* path, char* err, int errlen)
{
    static const char* photo_sizes[] = { "y", "x", "", "m" };
    static const char* video_sizes[] = { "y", "x", "m" };
    const char** sizes = kind == 1 ? photo_sizes : video_sizes;
    int n = kind == 1 ? 4 : 3;
    int i;

    if (!id) { strcpy(err, "no media"); return -1; }
    for (i = 0; i < n; i++) {
        if (download_file(c, kind, id, access, dc, ref, reflen, sizes[i], 0,
                          path, err, errlen) == 0)
            return 0;
    }
    return -1;
}