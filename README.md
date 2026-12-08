# mlkem-neon

Profiling, ARM NEON optimisation and constant-time verification of the
ML-KEM-768 (FIPS 203) reference implementation.

ML-KEM is the post-quantum key exchange that TLS now uses in the hybrid group
`X25519MLKEM768` (see the companion project
[pq-tls-bench](https://github.com/900921jason/pq-tls-bench)). This project
looks one level lower: where does the C code spend its time, how much can
SIMD help, and does the optimised code stay free of timing leaks?

| Step | Tool | Result |
|---|---|---|
| 1. Profile | Valgrind callgrind | Polynomial arithmetic (NTT, inverse NTT, multiplication, reductions) is **about 60%** of all instructions; Keccak is 26% |
| 2. Optimise | NEON intrinsics | NTT, inverse NTT, base multiplication and Barrett reduction vectorised; **2.16x fewer instructions**; NTT **2.7x** / inverse NTT **3.8x** faster, decapsulation **1.55x** faster end to end |
| 3. Verify correctness | Differential test | Output is **bit-for-bit identical** to the reference (NTT, inverse NTT, 300 full KEM runs including tampered ciphertexts) |
| 4. Verify constant time | Valgrind memcheck ("ctgrind") | **No secret-dependent branch or memory address** in either build, with gcc and clang at -O0, -O1, -O2, -O3 and -Os |

## Layout

```
ref/     upstream reference code, unmodified except one test-only annotation (see ref/UPSTREAM)
opt/     the same code with NEON versions of the hot functions
  neon.h   bit-exact NEON Montgomery multiplication and Barrett reduction
  ntt.c    NEON ntt() and invntt()
  poly.c   NEON poly_basemul_montgomery() and poly_reduce()
bench/
  test.c     differential test (ref/ and opt/ must print the same digests)
  speed.c    median time of the KEM and of each building block
  speed.sh   runs ref and opt alternately and reports median of medians
  profile.c  workload for callgrind
  ct.c, ct.sh  constant-time check and its positive control
```

The reference code comes from
[pq-crystals/kyber](https://github.com/pq-crystals/kyber) (`main`, FIPS 203
version; public domain / Apache 2.0). Both builds use the same compiler and
flags (`gcc -O3 -march=armv8.2-a`), so the only difference is the code.

## Run

Requires Docker on an ARM64 machine (Apple Silicon, Graviton, Raspberry Pi 4+).

```bash
docker build -t mlkem-neon .
docker run --rm -v "$PWD":/work mlkem-neon make test           # correctness
docker run --rm -v "$PWD":/work mlkem-neon make speed          # timing
docker run --rm -v "$PWD":/work mlkem-neon make profile-ref    # hotspots (also profile-opt)
docker run --rm -v "$PWD":/work mlkem-neon make ct             # constant-time check
```

## 1. Where the time goes

Callgrind, 200 x (keygen + encaps + decaps), built with `-fno-inline` so each
helper shows up separately:

| Function | Share of instructions |
|---|---:|
| `KeccakF1600_StatePermute` (SHAKE / SHA-3) | 25.8% |
| `montgomery_reduce` | 16.1% |
| `ntt` | 10.3% |
| `fqmul` | 8.6% |
| `basemul` | 7.6% |
| `invntt` | 7.0% |
| `barrett_reduce` | 7.0% |
| `rej_uniform` (matrix sampling) | 4.6% |
| `poly_reduce` | 2.4% |

Everything except Keccak and sampling is 16-bit polynomial arithmetic on 256
coefficients: the same operation on many independent values, which is the
textbook case for SIMD. A 128-bit NEON register holds 8 coefficients.

## 2. The NEON implementation

**Montgomery multiplication without widening.** The reference computes
`(a*b - t*q) >> 16` in 32 bits. With NEON this is four instructions on eight
16-bit lanes (`sqdmulh`, `mul`, `sqdmulh`, `shsub`):

```
hi = high16(2*a*b)        lo = a * (b * q^-1 mod 2^16)
t  = high16(2*lo*q)       result = (hi - t) / 2
```

The low halves of `a*b` and `t*q` are equal by construction, so the halved
difference is *exactly* the reference value, not an approximation. The same
argument makes the Barrett reduction exact (`sqdmulh` then a rounding shift
by 11 equals `(v*a + 2^25) >> 26`).

**Shuffles for the last NTT layers.** For layer distances 128 down to 8 the
inner loop vectorises directly. At distance 4 and 2 both halves of a
butterfly sit in the same register, so two registers are de-interleaved with
`uzp1/uzp2` (64-bit lanes for distance 4, 32-bit lanes for distance 2),
processed together and re-interleaved with `zip1/zip2`. Base multiplication
uses `vld2/vst2` to split even and odd coefficients.

Because every helper is bit-exact, the optimised build produces the same
public keys, ciphertexts and shared secrets as the reference. `make test`
checks this.

## 3. Results

Instruction counts (callgrind, normal `-O3` inlining, 200 iterations):

| Build | Instructions per keygen + encaps + decaps |
|---|---:|
| ref | 1.87 M |
| opt | 0.87 M (**2.16x fewer**) |

After the optimisation, Keccak becomes the dominant cost (56% of the
remaining instructions), so the next step would be a NEON / ARMv8.2-SHA3
Keccak that hashes two or four SHAKE streams in parallel.

Wall-clock time (Apple M1, in Docker, gcc 14 `-O3`; `make speed`: ref and opt alternate
7 times and the median of the per-round medians is reported; each sample times a ~50 µs
batch of calls because the arm64 counter ticks only every 41.7 ns):

| Operation | ref (ns) | opt (ns) | Speed-up |
|---|---:|---:|---:|
| `crypto_kem_keypair` | 33,750 | 25,771 | 1.31x |
| `crypto_kem_enc` | 39,354 | 27,188 | 1.45x |
| `crypto_kem_dec` | 50,667 | 32,792 | **1.55x** |
| `poly_ntt` | 1,334 | 492 | **2.71x** |
| `poly_invntt_tomont` | 1,844 | 490 | **3.76x** |
| `polyvec_basemul_acc` | 1,841 | 957 | 1.92x |
| `gen_matrix` (3×3 SHAKE128) | 11,283 | 11,100 | 1.02x (not optimised) |
| `poly_getnoise_eta1` | 524 | 524 | 1.00x (not optimised) |
| Keccak (SHAKE128, 3 blocks) | 1,089 | 1,070 | 1.02x (not optimised) |

The arithmetic kernels get 1.9–3.8x faster, but whole operations only 1.3–1.55x:
Amdahl's law. Matrix generation alone (pure SHAKE128) is ~11 µs of the ~26 µs
optimised keygen, so hashing now bounds the end-to-end speed-up. Decapsulation gains
most because it runs the most NTTs (it re-encrypts to check the ciphertext).

## 4. Constant-time verification

A timing side channel appears when a branch or a memory address depends on a
secret. `bench/ct.c` uses Valgrind memcheck the way
[ctgrind](https://github.com/agl/ctgrind) does: secret inputs are marked as
*uninitialised*, and memcheck reports every branch or address computed from
them, while ordinary arithmetic on secrets is allowed.

What is secret: the keygen seed, the encapsulated message, the secret vector
`s` and the implicit-rejection key `z`. What is public: the public key, the
ciphertext, and the matrix seed rho (derived from the secret seed but
published, so it is declassified with a test-only annotation).

| Build | gcc -O0/-O1/-O2/-O3/-Os | clang -O0/-O1/-O2/-O3/-Os |
|---|---|---|
| ref | OK x5 | OK x5 |
| opt (NEON) | OK x5 | OK x5 |

**Positive control.** `-DCT_SELFTEST` adds a textbook message decoder with an
`if` on each secret bit. The checker flags it at `-O0` with both compilers.
At `-O2` both compilers turn that `if` into a branch-free select, so it is not
flagged. That is why the check runs on the compiled binary and across
optimisation levels: constant time is a property of the machine code, not of
the source.

**Limits.** Memcheck does not see variable-latency instructions such as
division (the class of the 2024 "KyberSlash" bug, already fixed upstream),
nor cache effects of public data. It checks one execution path per run, so it
complements, rather than replaces, formal tools.

## Takeaways

1. **Profile first.** Half of ML-KEM is polynomial arithmetic that maps
   cleanly onto SIMD; Keccak is the other half and needs a different
   technique.
2. **Exactness is what makes SIMD safe to ship.** Choosing instruction
   sequences that are provably equal to the reference turns a risky rewrite
   into one that a differential test can fully confirm.
3. **Verify constant time on binaries, not on source**, and keep a positive
   control so that "no findings" actually means something.
4. **Kernel speed-ups are not system speed-ups.** 2.7–3.8x faster NTTs gave
   1.3–1.55x faster KEM operations, because the untouched SHAKE/Keccak work
   now dominates. Measure end to end before claiming a gain.
