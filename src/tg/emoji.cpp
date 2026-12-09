/* emoji.cpp - Unicode emoji -> AIM-style ASCII emoticons */
#include "emoji.h"
#include <string.h>

struct EmojiMap {
    unsigned int cp;
    const char* txt;
};

static const EmojiMap g_map[] = {
    { 0x1F600, ":)" }, { 0x1F603, ":D" }, { 0x1F604, ":D" }, { 0x1F601, ":D" },
    { 0x1F602, ":D" }, { 0x1F923, ":D" }, { 0x1F60A, ":)" }, { 0x1F642, ":)" },
    { 0x1F643, "(: " }, { 0x1F609, ";)" }, { 0x1F60F, ";)" }, { 0x1F60E, "B-)" },
    { 0x1F60D, "<3" }, { 0x1F970, "<3" }, { 0x1F618, ":*" }, { 0x1F617, ":*" },
    { 0x1F61A, ":*" }, { 0x1F60B, ":P" }, { 0x1F61B, ":P" }, { 0x1F61C, ";P" },
    { 0x1F61D, "xP" }, { 0x1F914, "[hmm]" }, { 0x1F644, "[roll]" },
    { 0x1F622, ":(" }, { 0x1F62D, "(T_T)" }, { 0x1F614, ":(" }, { 0x1F641, ":(" },
    { 0x1F97A, ":(" }, { 0x1F620, ">:(" }, { 0x1F621, ">:(" }, { 0x1F624, "[huff]" },
    { 0x1F62E, ":o" }, { 0x1F631, "D:" }, { 0x1F634, "Zzz" }, { 0x1F971, "[yawn]" },
    { 0x1F44D, "(y)" }, { 0x1F44E, "(n)" }, { 0x1F44C, "OK" }, { 0x1F44F, "[clap]" },
    { 0x1F64F, "[pray]" }, { 0x1F4AA, "[flex]" }, { 0x1F91D, "[handshake]" },
    { 0x1F525, "[fire]" }, { 0x1F4A9, "[poop]" }, { 0x1F480, "[skull]" },
    { 0x2764,  "<3" }, { 0x1F495, "<3" }, { 0x1F497, "<3" }, { 0x1F49B, "<3" },
    { 0x1F49A, "<3" }, { 0x1F499, "<3" }, { 0x1F49C, "<3" }, { 0x1F5A4, "<3" },
    { 0x1F389, "[party]" }, { 0x1F37A, "[beer]" }, { 0x1F3B5, "[music]" },
    { 0x26A1,  "[zap]" }, { 0x2B50,  "[star]" }, { 0x1F4AC, "[chat]" },
    { 0x1F4F7, "[photo]" }, { 0x1F3A4, "[mic]" }, { 0x1F680, "[rocket]" },
    { 0x1F4AF, "100" }, { 0x1F4A5, "[boom]" }, { 0x1F4A4, "Zzz" },
    { 0x1F60C, "u_u" }, { 0x1F929, "*_*" }, { 0x1F92F, "[mindblown]" },
    { 0x263A,  ":)" }, { 0x2639, ":(" }, { 0x1F610, ":|" }, { 0x1F611, ":|" },
    { 0x1F636, ":|" }, { 0x1F62C, ">_<" }, { 0x1F605, ":D" }, { 0x1F606, ":D" },
    { 0x1F607, "O:)" }, { 0x1F608, ">:)" }, { 0x1F47B, "[ghost]" },
    { 0x1F480, "[skull]" }, { 0x1F921, "[clown]" }, { 0x1F63A, ":3" },
    { 0x1F63B, "<3" }, { 0x1F63C, ":3" }, { 0x1F408, "[cat]" }, { 0x1F415, "[dog]" },
    { 0x1F633, ":o" }, { 0x1F612, "-_-" },
    { 0x1F61E, ":(" }, { 0x1F625, ":(" }, { 0x1F629, ":S" },
    { 0x1F92C, "[swear]" }, { 0x1F634, "Zzz" }, { 0x1F62F, ":o" }, { 0x1F632, "O:" }, { 0x1F628, "D:" },
    { 0x1F630, ":o" }, { 0x1F635, "x_x" }, { 0x231A, "[watch]" }, { 0x231B, "[hourglass]" },
    { 0x1F382, "[cake]" }, { 0x1F393, "[grad]" }, { 0x1F4F1, "[phone]" },
    { 0x1F4BB, "[laptop]" }, { 0x1F4B0, "[money]" }, { 0x1F3AF, "[target]" },
    { 0x1F3AE, "[game]" }, { 0x1F3B2, "[dice]" }, { 0x1F3C6, "[trophy]" },
    { 0x1F3E0, "[home]" }, { 0x1F697, "[car]" }, { 0x1F6B2, "[bike]" },
    { 0x1F4E6, "[box]" }, { 0x1F4C5, "[date]" }, { 0x1F4CA, "[chart]" }
};

static int decode_utf8(const unsigned char* p, int* len)
{
    unsigned int c = p[0];
    if (c < 0x80) { *len = 1; return (int)c; }
    if ((c & 0xE0) == 0xC0 && p[1]) { *len = 2; return ((int)(c & 0x1F) << 6) | (p[1] & 0x3F); }
    if ((c & 0xF0) == 0xE0 && p[1] && p[2]) {
        *len = 3;
        return ((int)(c & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F);
    }
    if ((c & 0xF8) == 0xF0 && p[1] && p[2] && p[3]) {
        *len = 4;
        return ((int)(c & 0x07) << 18) | ((p[1] & 0x3F) << 12) |
               ((p[2] & 0x3F) << 6) | (p[3] & 0x3F);
    }
    *len = 1;
    return (int)c;
}

void EmojiToText(char* utf8, int cap)
{
    char out[4096];
    const unsigned char* p = (const unsigned char*)utf8;
    int o = 0;
    int i;

    if (!utf8 || cap <= 0) return;
    while (*p && o < (int)sizeof(out) - 8) {
        int len = 1;
        int cp = decode_utf8(p, &len);
        if (cp == 0xFE0F || cp == 0x200D || cp == 0x20E3) {
            p += len;
            continue;
        }
        for (i = 0; i < (int)(sizeof(g_map) / sizeof(g_map[0])); i++) {
            if (g_map[i].cp == (unsigned int)cp) {
                int tl = (int)strlen(g_map[i].txt);
                memcpy(out + o, g_map[i].txt, tl);
                o += tl;
                p += len;
                break;
            }
        }
        if (i == (int)(sizeof(g_map) / sizeof(g_map[0]))) {
            /* Unmapped emoji / symbols have no glyph in old fonts: drop them
               instead of drawing boxes. Keep normal text (Cyrillic, dashes). */
            if ((cp >= 0x1F000 && cp <= 0x1FAFF) ||
                (cp >= 0x2600 && cp <= 0x27BF) ||
                (cp >= 0x2300 && cp <= 0x23FF) ||
                (cp >= 0x2B00 && cp <= 0x2BFF) ||
                (cp >= 0x2190 && cp <= 0x21FF)) {
                p += len;
                continue;
            }
            if (o + len >= (int)sizeof(out)) break;
            memcpy(out + o, p, len);
            o += len;
            p += len;
        }
    }
    out[o] = 0;
    strncpy(utf8, out, cap - 1);
    utf8[cap - 1] = 0;
}
