/* Differential test: prints SHAKE-256 digests of deterministic outputs.
 * Build it against ref/ and opt/; the two outputs must be identical.     */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "api.h"
#include "kem.h"
#include "params.h"
#include "poly.h"
#include "polyvec.h"
#include "fips202.h"

static void digest(const char *name, const uint8_t *in, size_t len) {
  uint8_t h[16];
  shake256(h, sizeof h, in, len);
  printf("%-10s ", name);
  for (size_t i = 0; i < sizeof h; i++) printf("%02x", h[i]);
  printf("\n");
}

/* deterministic pseudo-random coefficients in [-bound, bound] */
static uint32_t s = 12345;
static int16_t rnd(int bound) {
  s = s * 1103515245u + 12345u;
  return (int16_t)((int)((s >> 8) % (uint32_t)(2 * bound + 1)) - bound);
}

#define ITER 2000
int main(void) {
  static uint8_t out[ITER][2 * KYBER_N];
  int fails = 0;

  /* NTT: inputs of absolute value < q, as the scheme guarantees */
  for (int i = 0; i < ITER; i++) {
    poly p;
    for (int j = 0; j < KYBER_N; j++) p.coeffs[j] = rnd(KYBER_Q - 1);
    poly_ntt(&p);
    memcpy(out[i], p.coeffs, sizeof p.coeffs);
  }
  digest("ntt", &out[0][0], sizeof out);

  /* inverse NTT: inputs bounded as after basemul (|x| < q) */
  for (int i = 0; i < ITER; i++) {
    poly p;
    for (int j = 0; j < KYBER_N; j++) p.coeffs[j] = rnd(KYBER_Q - 1);
    poly_invntt_tomont(&p);
    memcpy(out[i], p.coeffs, sizeof p.coeffs);
  }
  digest("invntt", &out[0][0], sizeof out);

  /* End to end: keygen / encaps / decaps with fixed seeds */
  uint8_t pk[CRYPTO_PUBLICKEYBYTES], sk[CRYPTO_SECRETKEYBYTES];
  uint8_t ct[CRYPTO_CIPHERTEXTBYTES], ss1[CRYPTO_BYTES], ss2[CRYPTO_BYTES];
  uint8_t seed[64], acc[64] = {0};
  for (int i = 0; i < 300; i++) {
    for (int j = 0; j < 64; j++) seed[j] = (uint8_t)(i * 31 + j);
    crypto_kem_keypair_derand(pk, sk, seed);
    crypto_kem_enc_derand(ct, ss1, pk, seed + 32);
    crypto_kem_dec(ss2, ct, sk);
    if (memcmp(ss1, ss2, CRYPTO_BYTES)) fails++;
    ct[i % CRYPTO_CIPHERTEXTBYTES] ^= 1;              /* tampered ciphertext */
    crypto_kem_dec(ss2, ct, sk);                      /* -> implicit rejection */
    if (!memcmp(ss1, ss2, CRYPTO_BYTES)) fails++;
    uint8_t tmp[64 + sizeof pk + sizeof ct + 2 * CRYPTO_BYTES];
    memcpy(tmp, acc, 64); memcpy(tmp + 64, pk, sizeof pk);
    memcpy(tmp + 64 + sizeof pk, ct, sizeof ct);
    memcpy(tmp + 64 + sizeof pk + sizeof ct, ss1, CRYPTO_BYTES);
    memcpy(tmp + 64 + sizeof pk + sizeof ct + CRYPTO_BYTES, ss2, CRYPTO_BYTES);
    shake256(acc, 64, tmp, sizeof tmp);
  }
  digest("kem", acc, sizeof acc);
  printf("roundtrip failures: %d\n", fails);
  return fails != 0;
}
