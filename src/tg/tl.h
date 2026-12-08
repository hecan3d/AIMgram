#ifndef AIMTG_TL_H
#define AIMTG_TL_H

#include <stdint.h>

struct TlVal {
    int kind;            /* 1 int, 2 long, 3 bytes, 4 boxed/bare, 5 vector */
    int64_t i;
    const uint8_t* p;
    int len;
    uint32_t ctor;
    int count;
    const uint8_t* elems;
    const char* elemType;
};

/* obj points at the object including its constructor id */
int tl_get(const uint8_t* obj, int objlen, uint32_t ctor, const char* field, TlVal* out);
int tl_obj_len(const uint8_t* obj, int objlen, uint32_t ctor, int* outlen);
const char* tl_ctor_name(uint32_t ctor);
int tl_find_ctor(uint32_t ctor);

/* iterate a captured vector of boxed objects; returns 1 on success */
int tl_vec_next(const TlVal* vec, int* index, uint32_t* ctor,
                const uint8_t** obj, int* objlen);

int tl_str(const TlVal* v, const uint8_t** s, int* slen);

#endif
