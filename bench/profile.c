/* Workload for callgrind: 200 x (keygen, encaps, decaps). */
#include <stdint.h>
#include "api.h"
#include "kem.h"
int main(void) {
  uint8_t pk[CRYPTO_PUBLICKEYBYTES], sk[CRYPTO_SECRETKEYBYTES];
  uint8_t ct[CRYPTO_CIPHERTEXTBYTES], ss[CRYPTO_BYTES], seed[64] = {7};
  for (int i = 0; i < 200; i++) {
    seed[0] = (uint8_t)i;
    crypto_kem_keypair_derand(pk, sk, seed);
    crypto_kem_enc_derand(ct, ss, pk, seed + 32);
    crypto_kem_dec(ss, ct, sk);
  }
  return ss[0] == 0x42;
}
