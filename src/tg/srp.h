#ifndef AIMTG_SRP_H
#define AIMTG_SRP_H

#include <stdint.h>

/* Computes Telegram cloud-password SRP proof.
   p/g/salt1/salt2/B come from account.getPassword (current_algo + srp_B).
   Returns 0 on success; outputs 256-byte A and 32-byte M1. */
int tg_srp_check(const uint8_t* p, int plen, int g,
                 const uint8_t* salt1, int s1len,
                 const uint8_t* salt2, int s2len,
                 const uint8_t* B, int Blen,
                 const char* password,
                 uint8_t A_out[256], uint8_t M1_out[32]);

#endif
