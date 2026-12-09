#ifndef AIMTG_EMOJI_H
#define AIMTG_EMOJI_H

/* Replaces common Unicode emoji inside a UTF-8 string with ASCII emoticons.
   The buffer must be NUL-terminated and have room for the result. */
void EmojiToText(char* utf8, int cap);

#endif
