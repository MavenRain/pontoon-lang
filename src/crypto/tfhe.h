/* Minimal 128-bit CGGI TFHE PBS and (n=5, t=2) Shamir LWE threshold
   decryption-share verification for S14 (`build/t3tool` only; never linked
   into `build/langc` or `build/pontoond`, Q-S0-25 (b), Q-S1-1 (a), Q-S14-2 (a)).
   Parameter set (from sibling charter-lang S5, O5): tfhe-rs 1.8.0
   V1_4_PARAM_MESSAGE_2_CARRY_2_KS_PBS_TUNIFORM_2M128. */
#ifndef LANG_CRYPTO_TFHE_H
#define LANG_CRYPTO_TFHE_H

#include <stddef.h>
#include <stdint.h>

#include "crypto/bn254.h"

enum {
  TFHE_LWE_N = 918, TFHE_POLY_N = 2048, TFHE_BIG_N = 2048, TFHE_FFT_M = 1024,
  TFHE_LOG_2N = 12, TFHE_LWE_NOISE = 45, TFHE_GLWE_NOISE = 17,
  TFHE_PBS_BASE_LOG = 23, TFHE_PBS_LEVEL = 1, TFHE_KS_BASE_LOG = 4, TFHE_KS_LEVEL = 4,
  TFHE_PLAIN = 16, TFHE_DELTA_LOG = 59, TFHE_BOX = 128,
  TFHE_SEED_BYTES = 32, TFHE_BLOCK_WORDS = TFHE_BIG_N + 1
};

enum {
  TFHE_KSK_WORDS = TFHE_BIG_N * TFHE_KS_LEVEL * (TFHE_LWE_N + 1),
  TFHE_BSK_FOURIER_DOUBLES = TFHE_LWE_N * 2 * TFHE_PBS_LEVEL * 2 * 2 * TFHE_FFT_M
};

enum { TFHE_SHARE_N = 5, TFHE_SHARE_T = 2, TFHE_COMMIT_BYTES = 32 };

typedef struct {
  uint8_t seed[TFHE_SEED_BYTES];
  uint64_t counter;
  uint8_t block[32];
  unsigned used;
} TfheDrbg;

typedef struct {
  double twist_re[TFHE_FFT_M], twist_im[TFHE_FFT_M];
  double root_re[TFHE_FFT_M / 2], root_im[TFHE_FFT_M / 2];
} TfheFft;

typedef struct { double re[TFHE_FFT_M], im[TFHE_FFT_M]; } TfheFourier;

typedef struct {
  uint64_t lwe_key[TFHE_LWE_N];
  uint64_t glwe_key[TFHE_POLY_N];
  TfheFourier glwe_key_fourier;
  uint64_t *ksk;
  double *bsk_fourier;
} TfheKeys;

typedef struct {
  Fe shares[TFHE_SHARE_N][TFHE_BIG_N];
  uint8_t commits[TFHE_SHARE_N][TFHE_COMMIT_BYTES];
} TfheShareSet;

void tfhe_drbg_init(TfheDrbg *d, const uint8_t seed[TFHE_SEED_BYTES]);
uint64_t tfhe_drbg_bytes(TfheDrbg *d, unsigned n);
uint64_t tfhe_tuniform(TfheDrbg *d, unsigned bound_log);
void tfhe_fft_init(TfheFft *f);
uint64_t tfhe_encode(unsigned m);
unsigned tfhe_decode(uint64_t phase);
void tfhe_lwe_encrypt(uint64_t *ct, const uint64_t *key, size_t n, uint64_t plain,
                      unsigned noise_log, TfheDrbg *d);
uint64_t tfhe_lwe_phase(const uint64_t *ct, const uint64_t *key, size_t n);
int tfhe_keys_generate(TfheKeys *k, const TfheFft *f, TfheDrbg *d);
void tfhe_keys_release(TfheKeys *k);
void tfhe_lut(uint64_t lut[TFHE_POLY_N], const uint8_t table[TFHE_PLAIN]);
void tfhe_pbs(const TfheFft *f, uint64_t out[TFHE_BIG_N + 1], const uint64_t in[TFHE_BIG_N + 1],
              const TfheKeys *k, const uint64_t lut[TFHE_POLY_N]);
void tfhe_block_add(uint64_t dst[TFHE_BLOCK_WORDS], const uint64_t a[TFHE_BLOCK_WORDS]);
void tfhe_block_scale(uint64_t dst[TFHE_BLOCK_WORDS], uint64_t c);

void tfhe_share_deal(TfheShareSet *s, const uint64_t big_key[TFHE_BIG_N], TfheDrbg *d);
void tfhe_share_commit(uint8_t digest[TFHE_COMMIT_BYTES], unsigned party, const Fe share[TFHE_BIG_N]);
int tfhe_share_verify_commit(unsigned party, const Fe share[TFHE_BIG_N], const uint8_t commit[TFHE_COMMIT_BYTES]);
int tfhe_share_partial(Fe *partial, unsigned party, const Fe share[TFHE_BIG_N],
                       const uint64_t mask[TFHE_BIG_N], const Fe *noise_share);
int tfhe_share_verify_partial(const Fe *partial, unsigned party, const Fe share[TFHE_BIG_N],
                              const uint8_t commit[TFHE_COMMIT_BYTES],
                              const uint64_t mask[TFHE_BIG_N], const Fe *noise_share);
int tfhe_share_combine(uint64_t *phase_out, uint64_t body, const Fe *partials,
                       const unsigned *subset, unsigned m);

#endif
