/* Constant-time check with Valgrind memcheck ("ctgrind" technique).
 *
 * Secret inputs are marked as *uninitialised*.  Memcheck then reports every
 * branch ("Conditional jump ... depends on uninitialised value") and every
 * memory address ("Use of uninitialised value of size 8") computed from a
 * secret -- exactly the two classic timing leaks.  Arithmetic on secrets is
 * allowed.  Variable-latency instructions such as division are NOT caught.
 *
 * Usage: valgrind ./ct          (no memcheck errors = no leaks found)
 */
#include <stdint.h>
#include <string.h>
#include <valgrind/memcheck.h>
#include "api.h"
#include "kem.h"
#include "params.h"

#define SECRET(p, n) VALGRIND_MAKE_MEM_UNDEFINED(p, n)
#define PUBLIC(p, n) VALGRIND_MAKE_MEM_DEFINED(p, n)

#ifdef CT_SELFTEST
/* Positive control: the textbook way to decode a message bit, with a branch
 * on the secret bit.  The checker must flag it, otherwise an "OK" above would
 * mean nothing.  (The real poly_frommsg uses a branch-free mask instead.) */
__attribute__((noinline)) static void leaky_frommsg(int16_t r[256], const uint8_t m[32]) {
  for (int i = 0; i < 32; i++)
    for (int j = 0; j < 8; j++) {
      if ((m[i] >> j) & 1) r[8 * i + j] = (KYBER_Q + 1) / 2;
      else                 r[8 * i + j] = 0;
    }
}
#endif

int main(void) {
  uint8_t pk[CRYPTO_PUBLICKEYBYTES], sk[CRYPTO_SECRETKEYBYTES];
  uint8_t ct[CRYPTO_CIPHERTEXTBYTES], ss[CRYPTO_BYTES], coins[64];
  for (int i = 0; i < 64; i++) coins[i] = (uint8_t)(3 * i + 1);

  /* key generation: the seed (d, z) is secret */
  SECRET(coins, 64);
  crypto_kem_keypair_derand(pk, sk, coins);
  PUBLIC(pk, sizeof pk);            /* the public key is published */

  /* encapsulation: the message m is secret */
  SECRET(coins, 32);
  crypto_kem_enc_derand(ct, ss, pk, coins);
  PUBLIC(ct, sizeof ct);            /* the ciphertext is sent in the clear */

  /* decapsulation of a valid and of a tampered ciphertext.  The secret key
   * is s || pk || H(pk) || z; only s and the rejection key z are secret. */
  SECRET(sk, KYBER_INDCPA_SECRETKEYBYTES);
  SECRET(sk + CRYPTO_SECRETKEYBYTES - KYBER_SYMBYTES, KYBER_SYMBYTES);
  crypto_kem_dec(ss, ct, sk);
  ct[0] ^= 1;
  crypto_kem_dec(ss, ct, sk);

#ifdef CT_SELFTEST
  int16_t r[256];
  SECRET(coins, 32);
  leaky_frommsg(r, coins);
  volatile int16_t sink = r[0]; (void)sink;
#endif
  return 0;
}
