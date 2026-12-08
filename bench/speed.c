/* Median wall-clock time of ML-KEM-768 operations and their building blocks. */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include "api.h"
#include "kem.h"
#include "params.h"
#include "indcpa.h"
#include "poly.h"
#include "polyvec.h"
#include "fips202.h"

#define N 400  /* samples per operation, each a ~50 us batch */

static uint64_t now_ns(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC_RAW, &t);
  return (uint64_t)t.tv_sec * 1000000000u + (uint64_t)t.tv_nsec;
}

static int cmp(const void *a, const void *b) {
  uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
  return (x > y) - (x < y);
}

static uint64_t t[N];
static void report(const char *name, int reps) {
  qsort(t, N, sizeof t[0], cmp);
  printf("%-28s %10.1f\n", name, (double)t[N / 2] / reps);
}

/* The arm64 system counter ticks every ~41.7 ns (24 MHz), so a single sub-microsecond
 * call is only a dozen ticks.  Each sample therefore times a batch of calls sized to
 * last >= ~50 us, and the median per-call time is reported. */
#define BATCH_NS 50000u
#define TIME(name, stmt)                                                     \
  do {                                                                       \
    for (int i = 0; i < 200; i++) { stmt; }                                  \
    uint64_t s0 = now_ns(); for (int i = 0; i < 100; i++) { stmt; }         \
    uint64_t one = (now_ns() - s0) / 100 + 1;                                \
    int reps = (int)(BATCH_NS / one) + 1;                                    \
    for (int i = 0; i < N; i++) {                                            \
      uint64_t s = now_ns(); for (int j = 0; j < reps; j++) { stmt; }        \
      t[i] = now_ns() - s;                                                   \
    }                                                                        \
    report(name, reps);                                                      \
  } while (0)

int main(void) {
  uint8_t pk[CRYPTO_PUBLICKEYBYTES], sk[CRYPTO_SECRETKEYBYTES];
  uint8_t ct[CRYPTO_CIPHERTEXTBYTES], ss[CRYPTO_BYTES], seed[64] = {1};
  polyvec mat[KYBER_K], v;
  poly p, q, r;
  memset(&v, 0, sizeof v); memset(&q, 1, sizeof q);
  for (int i = 0; i < KYBER_N; i++) p.coeffs[i] = (int16_t)(i * 7 % KYBER_Q);
  keccak_state st;
  uint8_t buf[168 * 3];

  printf("%-28s %10s\n", "operation", "median ns");
  TIME("crypto_kem_keypair", crypto_kem_keypair_derand(pk, sk, seed));
  TIME("crypto_kem_enc", crypto_kem_enc_derand(ct, ss, pk, seed));
  TIME("crypto_kem_dec", crypto_kem_dec(ss, ct, sk));
  TIME("gen_matrix (3x3 SHAKE128)", gen_matrix(mat, seed, 0));
  TIME("poly_getnoise_eta1", poly_getnoise_eta1(&r, seed, 0));
  TIME("poly_ntt", poly_ntt(&p));
  TIME("poly_invntt_tomont", poly_invntt_tomont(&p));
  TIME("polyvec_basemul_acc", polyvec_basemul_acc_montgomery(&r, &v, &v));
  TIME("keccak (shake128 3 blocks)", (shake128_absorb_once(&st, seed, 34), shake128_squeezeblocks(buf, 3, &st)));
  (void)q;
  return 0;
}
