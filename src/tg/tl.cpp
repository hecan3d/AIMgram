/* tl.cpp - schema driven TL (de)serialization walker */
#include "tl.h"
#include <string.h>
#include <stdlib.h>
#include "tl_schema.h"

struct R {
    const uint8_t* p;
    int n;
    int ok;
};

static uint32_t r_u32(R* r)
{
    uint32_t v;
    if (!r->ok || r->n < 4) { r->ok = 0; return 0; }
    v = (uint32_t)r->p[0] | ((uint32_t)r->p[1] << 8) |
        ((uint32_t)r->p[2] << 16) | ((uint32_t)r->p[3] << 24);
    r->p += 4; r->n -= 4;
    return v;
}

static void r_skip(R* r, int k)
{
    if (!r->ok || k < 0 || r->n < k) { r->ok = 0; return; }
    r->p += k; r->n -= k;
}

static void r_string(R* r, const uint8_t** s, int* slen)
{
    int l, prefix = 1, pad;
    if (!r->ok || r->n < 1) { r->ok = 0; return; }
    l = r->p[0];
    if (l < 254) {
        r->p++; r->n--;
    } else {
        if (r->n < 4) { r->ok = 0; return; }
        l = (int)r->p[1] | ((int)r->p[2] << 8) | ((int)r->p[3] << 16);
        r->p += 4; r->n -= 4;
        prefix = 4;
    }
    if (l < 0 || r->n < l) { r->ok = 0; return; }
    if (s) *s = r->p;
    if (slen) *slen = l;
    r->p += l; r->n -= l;
    pad = (4 - ((prefix + l) & 3)) & 3;
    r_skip(r, pad);
}

static const TlCtor* ctor_by_id(uint32_t id)
{
    int lo = 0, hi = TL_NCTORS - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (TL_CTORS[mid].id == id) return &TL_CTORS[mid];
        if (TL_CTORS[mid].id < id) lo = mid + 1;
        else hi = mid - 1;
    }
    return NULL;
}

static const TlCtor* ctor_by_name(const char* name)
{
    int i;
    for (i = 0; i < TL_NCTORS; i++)
        if (!strcmp(TL_CTORS[i].name, name)) return &TL_CTORS[i];
    return NULL;
}

const char* tl_ctor_name(uint32_t ctor)
{
    const TlCtor* c = ctor_by_id(ctor);
    return c ? c->name : "?";
}

int tl_find_ctor(uint32_t ctor) { return ctor_by_id(ctor) ? 1 : 0; }

static void skip_type(R* r, const char* t);
static void skip_fields(R* r, const TlCtor* c);

static int is_vector(const char* t)
{
    return t[0] == 'V' && !strncmp(t, "Vector<", 7);
}

static void skip_type(R* r, const char* t)
{
    if (!r->ok) return;
    if (!strcmp(t, "int") || !strcmp(t, "Bool") || !strcmp(t, "#")) { r_skip(r, 4); return; }
    if (!strcmp(t, "long") || !strcmp(t, "double")) { r_skip(r, 8); return; }
    if (!strcmp(t, "int128")) { r_skip(r, 16); return; }
    if (!strcmp(t, "int256")) { r_skip(r, 32); return; }
    if (!strcmp(t, "string") || !strcmp(t, "bytes")) { r_string(r, NULL, NULL); return; }
    if (!strcmp(t, "true")) return;
    if (is_vector(t)) {
        char inner[128];
        int l = (int)strlen(t) - 8;
        uint32_t vc = r_u32(r);
        uint32_t cnt, k;
        if (l <= 0 || l >= (int)sizeof(inner)) { r->ok = 0; return; }
        memcpy(inner, t + 7, l);
        inner[l] = 0;
        if (vc == 0x1cb5c415u) vc = r_u32(r);       /* vector constructor */
        cnt = vc;
        if (cnt > 1000000u) { r->ok = 0; return; }
        for (k = 0; k < cnt && r->ok; k++) skip_type(r, inner);
        return;
    }
    if (t[0] >= 'A' && t[0] <= 'Z') {
        uint32_t id = r_u32(r);
        const TlCtor* c = ctor_by_id(id);
        if (!c) { r->ok = 0; return; }
        skip_fields(r, c);
        return;
    }
    /* bare type: constructor name equals the type name */
    {
        const TlCtor* c = ctor_by_name(t);
        if (!c) { r->ok = 0; return; }
        skip_fields(r, c);
    }
}

static void skip_fields(R* r, const TlCtor* c)
{
    uint32_t flags = 0, flags2 = 0;
    int i;
    for (i = 0; i < c->nfields && r->ok; i++) {
        const TlField* f = &c->fields[i];
        if (!strcmp(f->type, "#")) {
            uint32_t v = r_u32(r);
            if (!strcmp(f->name, "flags2")) flags2 = v;
            else flags = v;
            continue;
        }
        if (f->flag >= 0 && !((flags >> f->flag) & 1)) continue;
        if (f->flag2 >= 0 && !((flags2 >> f->flag2) & 1)) continue;
        skip_type(r, f->type);
    }
}

int tl_obj_len(const uint8_t* obj, int objlen, uint32_t ctor, int* outlen)
{
    R r;
    const TlCtor* c = ctor_by_id(ctor);
    if (!c) return -1;
    r.p = obj; r.n = objlen; r.ok = 1;
    skip_fields(&r, c);
    if (!r.ok) return -1;
    *outlen = objlen - r.n;
    return 0;
}

static int get_type(R* r, const char* t, TlVal* v)
{
    memset(v, 0, sizeof(*v));
    if (!strcmp(t, "int")) { v->kind = 1; v->i = (int32_t)r_u32(r); return r->ok ? 0 : -1; }
    if (!strcmp(t, "long")) {
        uint32_t lo = r_u32(r), hi = r_u32(r);
        v->kind = 2;
        v->i = (int64_t)(((uint64_t)hi << 32) | lo);
        return r->ok ? 0 : -1;
    }
    if (!strcmp(t, "double")) { v->kind = 2; r_skip(r, 8); return r->ok ? 0 : -1; }
    if (!strcmp(t, "int128")) { v->kind = 3; v->p = r->p; v->len = 16; r_skip(r, 16); return r->ok ? 0 : -1; }
    if (!strcmp(t, "int256")) { v->kind = 3; v->p = r->p; v->len = 32; r_skip(r, 32); return r->ok ? 0 : -1; }
    if (!strcmp(t, "string") || !strcmp(t, "bytes")) {
        v->kind = 3;
        r_string(r, &v->p, &v->len);
        return r->ok ? 0 : -1;
    }
    if (!strcmp(t, "true")) { v->kind = 1; v->i = 1; return 0; }
    if (is_vector(t)) {
        char inner[128];
        int l = (int)strlen(t) - 8;
        uint32_t cnt;
        const uint8_t* start;
        int i;
        if (l <= 0 || l >= (int)sizeof(inner)) return -1;
        memcpy(inner, t + 7, l);
        inner[l] = 0;
        cnt = r_u32(r);
        if (cnt == 0x1cb5c415u) cnt = r_u32(r);
        if (!r->ok || cnt > 1000000u) return -1;
        start = r->p;
        for (i = 0; i < (int)cnt && r->ok; i++) skip_type(r, inner);
        if (!r->ok) return -1;
        v->kind = 5;
        v->count = (int)cnt;
        v->elems = start;
        v->len = (int)(r->p - start);
        v->elemType = t + 7;
        return 0;
    }
    if (t[0] >= 'A' && t[0] <= 'Z') {
        uint32_t id = r_u32(r);
        const TlCtor* c = ctor_by_id(id);
        if (!c) return -1;
        v->kind = 4;
        v->ctor = id;
        v->p = r->p;
        {
            int before = r->n;
            skip_fields(r, c);
            v->len = before - r->n;
        }
        return r->ok ? 0 : -1;
    }
    {
        const TlCtor* c = ctor_by_name(t);
        if (!c) return -1;
        v->kind = 4;
        v->ctor = c->id;
        v->p = r->p;
        {
            int before = r->n;
            skip_fields(r, c);
            v->len = before - r->n;
        }
        return r->ok ? 0 : -1;
    }
}

static int walk(R* r, const TlCtor* c, const char* want, TlVal* out)
{
    uint32_t flags = 0, flags2 = 0;
    int i;
    for (i = 0; i < c->nfields && r->ok; i++) {
        const TlField* f = &c->fields[i];
        if (!strcmp(f->type, "#")) {
            uint32_t v = r_u32(r);
            if (!strcmp(f->name, "flags2")) flags2 = v;
            else flags = v;
            continue;
        }
        if (f->flag >= 0 && !((flags >> f->flag) & 1)) continue;
        if (f->flag2 >= 0 && !((flags2 >> f->flag2) & 1)) continue;
        if (want && !strcmp(f->name, want)) return get_type(r, f->type, out);
        skip_type(r, f->type);
    }
    return want ? 1 : 0;
}

int tl_get(const uint8_t* obj, int objlen, uint32_t ctor, const char* field, TlVal* out)
{
    R r;
    const TlCtor* c = ctor_by_id(ctor);
    if (!c) return -1;
    r.p = obj; r.n = objlen; r.ok = 1;
    if (walk(&r, c, field, out) != 0) return -1;
    return r.ok ? 0 : -1;
}

int tl_vec_next(const TlVal* vec, int* index, uint32_t* ctor,
                const uint8_t** obj, int* objlen)
{
    R r;
    const TlCtor* c;
    uint32_t id;
    int start;
    if (!vec || vec->kind != 5 || *index >= vec->count) return 0;
    r.p = vec->elems;
    r.n = vec->len;
    r.ok = 1;
    for (start = 0; start < *index; start++) skip_type(&r, vec->elemType);
    if (!r.ok) return 0;
    id = r_u32(&r);
    c = ctor_by_id(id);
    if (!c) return 0;
    *ctor = id;
    *obj = r.p;
    start = r.n;
    skip_fields(&r, c);
    if (!r.ok) return 0;
    *objlen = start - r.n;
    (*index)++;
    return 1;
}

int tl_str(const TlVal* v, const uint8_t** s, int* slen)
{
    if (v->kind != 3) return -1;
    *s = v->p;
    *slen = v->len;
    return 0;
}
