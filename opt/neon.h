/* NEON helpers shared by ntt.c and poly.c.
 *
 * Every helper is bit-exact with the scalar reference:
 *   montmul  == montgomery_reduce((int32_t)a*b)
 *   barrett  == barrett_reduce(a)
 * so the optimised code produces identical outputs (checked by bench/test.c).
 */
#ifndef NEON_H
#define NEON_H
#include <arm_neon.h>
#include "params.h"
#include "reduce.h"

/* Montgomery multiplication a*b*2^-16 mod q, with bqinv = b*q^-1 mod 2^16.
 * hi = high half of 2ab, t = high half of 2*(ab*q^-1 mod 2^16)*q.  The low
 * halves of ab and t*q are equal, so (hi - t)/2 is exactly the reference
 * (ab - t*q) >> 16.  vqdmulh only saturates for -32768 * -32768, which the
 * bounded inputs of ML-KEM never reach.                                     */
static inline int16x8_t montmul(int16x8_t a, int16x8_t b, int16x8_t bqinv) {
  int16x8_t hi = vqdmulhq_s16(a, b);
  int16x8_t lo = vmulq_s16(a, bqinv);
  int16x8_t t  = vqdmulhq_s16(lo, vdupq_n_s16(KYBER_Q));
  return vhsubq_s16(hi, t);
}

/* Montgomery multiplication by a vector that is not precomputed. */
static inline int16x8_t montmul_v(int16x8_t a, int16x8_t b) {
  return montmul(a, b, vmulq_s16(b, vdupq_n_s16(QINV)));
}

/* Barrett reduction, reference: t = (v*a + 2^25) >> 26; return a - t*q.
 * vqdmulh gives floor(v*a / 2^15); a rounding shift by 11 then equals
 * floor((v*a + 2^25) / 2^26) exactly (nested floor division).            */
static inline int16x8_t barrett(int16x8_t a) {
  const int16_t v = ((1 << 26) + KYBER_Q / 2) / KYBER_Q;
  int16x8_t t = vrshrq_n_s16(vqdmulhq_n_s16(a, v), 11);
  return vmlsq_n_s16(a, t, KYBER_Q);
}
#endif
