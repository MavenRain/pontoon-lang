/* Minimal 128-bit CGGI TFHE PBS and (n=5, t=2) Shamir LWE threshold
   decryption-share verification for S14 (`build/t3tool` only; never linked
   into `build/langc` or `build/pontoond`). */
#include "crypto/tfhe.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "crypto/keccak.h"

static const double TWO_POW_63 = 9223372036854775808.0;
static const double TWO_POW_64 = 18446744073709551616.0;

void tfhe_drbg_init(TfheDrbg *d, const uint8_t seed[TFHE_SEED_BYTES]) {
  memcpy(d->seed, seed, TFHE_SEED_BYTES);
  d->counter = 0u; d->used = 32u;
}

static uint8_t drbg_byte(TfheDrbg *d) {
  if (d->used >= 32u) {
    uint8_t msg[TFHE_SEED_BYTES + 8];
    unsigned i;
    memcpy(msg, d->seed, TFHE_SEED_BYTES);
    for (i = 0u; i < 8u; i++) msg[TFHE_SEED_BYTES + i] = (uint8_t)(d->counter >> (8u * i));
    keccak256(msg, sizeof msg, d->block);
    d->counter++; d->used = 0u;
  }
  return d->block[d->used++];
}

uint64_t tfhe_drbg_bytes(TfheDrbg *d, unsigned n) {
  uint64_t x = 0u;
  unsigned i;
  for (i = 0u; i < n; i++) x |= (uint64_t)drbg_byte(d) << (8u * i);
  return x;
}

static uint64_t drbg_u64(TfheDrbg *d) { return tfhe_drbg_bytes(d, 8u); }

uint64_t tfhe_tuniform(TfheDrbg *d, unsigned bound_log) {
  unsigned bits = bound_log + 2u, bytes = (bits + 7u) / 8u;
  uint64_t mask = bits == 64u ? ~((uint64_t)0) : (((uint64_t)1 << bits) - 1u);
  uint64_t r = tfhe_drbg_bytes(d, bytes) & mask;
  return (r >> 1) + (r & 1u) - ((uint64_t)1 << bound_log);
}

void tfhe_fft_init(TfheFft *f) {
  const double pi = 3.14159265358979323846;
  unsigned j;
  for (j = 0u; j < TFHE_FFT_M; j++) {
    double angle = pi * (double)j / (double)TFHE_POLY_N;
    f->twist_re[j] = cos(angle); f->twist_im[j] = sin(angle);
  }
  for (j = 0u; j < TFHE_FFT_M / 2u; j++) {
    double angle = -2.0 * pi * (double)j / (double)TFHE_FFT_M;
    f->root_re[j] = cos(angle); f->root_im[j] = sin(angle);
  }
}

static void fft_dif(const TfheFft *f, double *re, double *im) {
  unsigned len;
  for (len = TFHE_FFT_M; len >= 2u; len >>= 1) {
    unsigned half = len / 2u, step = TFHE_FFT_M / len, start, j;
    for (start = 0u; start < TFHE_FFT_M; start += len) {
      for (j = 0u; j < half; j++) {
        unsigned a = start + j, b = a + half;
        double wr = f->root_re[j * step], wi = f->root_im[j * step];
        double dr = re[a] - re[b], di = im[a] - im[b];
        re[a] += re[b]; im[a] += im[b];
        re[b] = dr * wr - di * wi; im[b] = dr * wi + di * wr;
      }
    }
  }
}

static void fft_dit_inverse(const TfheFft *f, double *re, double *im) {
  unsigned len;
  for (len = 2u; len <= TFHE_FFT_M; len <<= 1) {
    unsigned half = len / 2u, step = TFHE_FFT_M / len, start, j;
    for (start = 0u; start < TFHE_FFT_M; start += len) {
      for (j = 0u; j < half; j++) {
        unsigned a = start + j, b = a + half;
        double wr = f->root_re[j * step], wi = -f->root_im[j * step];
        double vr = re[b] * wr - im[b] * wi, vi = re[b] * wi + im[b] * wr;
        re[b] = re[a] - vr; im[b] = im[a] - vi;
        re[a] += vr; im[a] += vi;
      }
    }
  }
}

static void fft_forward(const TfheFft *f, TfheFourier *out, const uint64_t poly[TFHE_POLY_N]) {
  unsigned j;
  for (j = 0u; j < TFHE_FFT_M; j++) {
    double x = (double)(int64_t)poly[j], y = (double)(int64_t)poly[j + TFHE_FFT_M];
    out->re[j] = x * f->twist_re[j] - y * f->twist_im[j];
    out->im[j] = x * f->twist_im[j] + y * f->twist_re[j];
  }
  fft_dif(f, out->re, out->im);
}

static void fourier_mul_add(TfheFourier *acc, const TfheFourier *a, const double *b_re, const double *b_im) {
  unsigned j;
  for (j = 0u; j < TFHE_FFT_M; j++) {
    acc->re[j] += a->re[j] * b_re[j] - a->im[j] * b_im[j];
    acc->im[j] += a->re[j] * b_im[j] + a->im[j] * b_re[j];
  }
}

static uint64_t torus_from_double(double x) {
  double r = rint(x);
  if (r >= -TWO_POW_63 && r < TWO_POW_63) return (uint64_t)(int64_t)r;
  r -= floor(r * (1.0 / TWO_POW_64) + 0.5) * TWO_POW_64;
  if (r >= TWO_POW_63) r -= TWO_POW_64;
  return (uint64_t)(int64_t)r;
}

static void fft_backward_add(const TfheFft *f, uint64_t poly[TFHE_POLY_N], TfheFourier *in) {
  const double scale = 1.0 / (double)TFHE_FFT_M;
  unsigned j;
  fft_dit_inverse(f, in->re, in->im);
  for (j = 0u; j < TFHE_FFT_M; j++) {
    double xr = in->re[j] * scale, xi = in->im[j] * scale;
    poly[j] += torus_from_double(xr * f->twist_re[j] + xi * f->twist_im[j]);
    poly[j + TFHE_FFT_M] += torus_from_double(xi * f->twist_re[j] - xr * f->twist_im[j]);
  }
}

static void poly_mul_key(const TfheFft *f, uint64_t out[TFHE_POLY_N], const uint64_t a[TFHE_POLY_N],
                         const TfheFourier *key) {
  uint64_t limb[TFHE_POLY_N], part[TFHE_POLY_N];
  const uint64_t mask = ((uint64_t)1 << 22) - 1u;
  TfheFourier fa, acc;
  unsigned l, j;
  memset(out, 0, TFHE_POLY_N * sizeof out[0]);
  for (l = 0u; l < 3u; l++) {
    unsigned shift = 22u * l;
    for (j = 0u; j < TFHE_POLY_N; j++) limb[j] = (a[j] >> shift) & mask;
    fft_forward(f, &fa, limb);
    memset(&acc, 0, sizeof acc);
    fourier_mul_add(&acc, &fa, key->re, key->im);
    memset(part, 0, sizeof part);
    fft_backward_add(f, part, &acc);
    for (j = 0u; j < TFHE_POLY_N; j++) out[j] += part[j] << shift;
  }
}

uint64_t tfhe_encode(unsigned m) { return (uint64_t)m << TFHE_DELTA_LOG; }
unsigned tfhe_decode(uint64_t phase) { return (unsigned)((phase + ((uint64_t)1 << (TFHE_DELTA_LOG - 1))) >> TFHE_DELTA_LOG); }

void tfhe_lwe_encrypt(uint64_t *ct, const uint64_t *key, size_t n, uint64_t plain,
                      unsigned noise_log, TfheDrbg *d) {
  uint64_t body = plain;
  size_t i;
  for (i = 0u; i < n; i++) { ct[i] = drbg_u64(d); body += ct[i] * key[i]; }
  ct[n] = body + tfhe_tuniform(d, noise_log);
}

uint64_t tfhe_lwe_phase(const uint64_t *ct, const uint64_t *key, size_t n) {
  uint64_t body = ct[n];
  size_t i;
  for (i = 0u; i < n; i++) body -= ct[i] * key[i];
  return body;
}

static void glwe_encrypt_zero(const TfheFft *f, uint64_t ct[2 * TFHE_POLY_N], const TfheKeys *k, TfheDrbg *d) {
  unsigned j;
  for (j = 0u; j < TFHE_POLY_N; j++) ct[j] = drbg_u64(d);
  poly_mul_key(f, ct + TFHE_POLY_N, ct, &k->glwe_key_fourier);
  for (j = 0u; j < TFHE_POLY_N; j++) ct[TFHE_POLY_N + j] += tfhe_tuniform(d, TFHE_GLWE_NOISE);
}

void tfhe_keys_release(TfheKeys *k) {
  free(k->ksk); free(k->bsk_fourier);
  k->ksk = NULL; k->bsk_fourier = NULL;
}

int tfhe_keys_generate(TfheKeys *k, const TfheFft *f, TfheDrbg *d) {
  TfheFourier poly;
  uint64_t ct[2 * TFHE_POLY_N];
  unsigned i, j, l, row, p;
  k->ksk = (uint64_t *)malloc((size_t)TFHE_KSK_WORDS * sizeof k->ksk[0]);
  k->bsk_fourier = (double *)malloc((size_t)TFHE_BSK_FOURIER_DOUBLES * sizeof k->bsk_fourier[0]);
  if (k->ksk == NULL || k->bsk_fourier == NULL) { tfhe_keys_release(k); return 0; }
  for (i = 0u; i < TFHE_LWE_N; i++) k->lwe_key[i] = tfhe_drbg_bytes(d, 1u) & 1u;
  for (j = 0u; j < TFHE_POLY_N; j++) k->glwe_key[j] = tfhe_drbg_bytes(d, 1u) & 1u;
  fft_forward(f, &k->glwe_key_fourier, k->glwe_key);
  for (j = 0u; j < TFHE_BIG_N; j++) {
    for (l = 0u; l < TFHE_KS_LEVEL; l++) {
      uint64_t *slot = k->ksk + ((size_t)j * TFHE_KS_LEVEL + l) * (TFHE_LWE_N + 1u);
      tfhe_lwe_encrypt(slot, k->lwe_key, TFHE_LWE_N, k->glwe_key[j] << (64u - TFHE_KS_BASE_LOG * (l + 1u)), TFHE_LWE_NOISE, d);
    }
  }
  for (i = 0u; i < TFHE_LWE_N; i++) {
    for (row = 0u; row < 2u; row++) {
      glwe_encrypt_zero(f, ct, k, d);
      ct[row * TFHE_POLY_N] += k->lwe_key[i] << (64u - TFHE_PBS_BASE_LOG);
      for (p = 0u; p < 2u; p++) {
        double *out = k->bsk_fourier + (((size_t)i * 2u + row) * 2u + p) * 2u * TFHE_FFT_M;
        fft_forward(f, &poly, ct + p * TFHE_POLY_N);
        memcpy(out, poly.re, sizeof poly.re); memcpy(out + TFHE_FFT_M, poly.im, sizeof poly.im);
      }
    }
  }
  return 1;
}

static void decompose(int64_t *digits, uint64_t x, unsigned base_log, unsigned level) {
  unsigned total = base_log * level, l;
  uint64_t base = (uint64_t)1 << base_log;
  uint64_t state = (x + ((uint64_t)1 << (63u - total))) >> (64u - total);
  for (l = level; l > 0u; l--) {
    uint64_t digit = state & (base - 1u);
    state >>= base_log;
    if (digit >= base / 2u) { digits[l - 1u] = (int64_t)digit - (int64_t)base; state += 1u; }
    else digits[l - 1u] = (int64_t)digit;
  }
}

static void keyswitch(uint64_t out[TFHE_LWE_N + 1], const uint64_t in[TFHE_BIG_N + 1], const uint64_t *ksk) {
  int64_t digits[TFHE_KS_LEVEL];
  unsigned i, j, l;
  memset(out, 0, TFHE_LWE_N * sizeof out[0]);
  out[TFHE_LWE_N] = in[TFHE_BIG_N];
  for (j = 0u; j < TFHE_BIG_N; j++) {
    decompose(digits, in[j], TFHE_KS_BASE_LOG, TFHE_KS_LEVEL);
    for (l = 0u; l < TFHE_KS_LEVEL; l++) {
      const uint64_t *row = ksk + ((size_t)j * TFHE_KS_LEVEL + l) * (TFHE_LWE_N + 1u);
      uint64_t digit = (uint64_t)digits[l];
      if (digit == 0u) continue;
      for (i = 0u; i <= TFHE_LWE_N; i++) out[i] -= digit * row[i];
    }
  }
}

static void modulus_switch(uint64_t out[TFHE_LWE_N + 1], const uint64_t in[TFHE_LWE_N + 1]) {
  const unsigned shift = 64u - TFHE_LOG_2N;
  const uint64_t half_case = (uint64_t)1 << (shift - 1u);
  uint64_t sum_half = 0u;
  int64_t sum_halving_doubled = 0;
  unsigned i;
  for (i = 0u; i < TFHE_LWE_N; i++) {
    uint64_t switched = (in[i] + half_case) >> shift;
    int64_t error = (int64_t)((switched << shift) - in[i]), half = error / 2;
    sum_halving_doubled += 2 * half - error;
    sum_half += (uint64_t)half;
    out[i] = switched;
  }
  sum_half -= (uint64_t)(sum_halving_doubled / 2);
  out[TFHE_LWE_N] = (in[TFHE_LWE_N] + (sum_half - half_case) + half_case) >> shift;
}

void tfhe_lut(uint64_t lut[TFHE_POLY_N], const uint8_t table[TFHE_PLAIN]) {
  const unsigned half = TFHE_BOX / 2u;
  unsigned j;
  for (j = 0u; j < TFHE_POLY_N; j++) {
    unsigned src = j + half;
    lut[j] = src < TFHE_POLY_N ? tfhe_encode(table[src / TFHE_BOX] % TFHE_PLAIN)
                               : 0u - tfhe_encode(table[(src - TFHE_POLY_N) / TFHE_BOX] % TFHE_PLAIN);
  }
}

static void poly_monomial_mul(uint64_t *out, const uint64_t *in, unsigned power) {
  unsigned j;
  for (j = 0u; j < TFHE_POLY_N; j++) {
    unsigned k = j + power;
    if (k >= 2u * TFHE_POLY_N) k -= 2u * TFHE_POLY_N;
    if (k < TFHE_POLY_N) out[k] = in[j];
    else out[k - TFHE_POLY_N] = 0u - in[j];
  }
}

void tfhe_pbs(const TfheFft *f, uint64_t out[TFHE_BIG_N + 1], const uint64_t in[TFHE_BIG_N + 1],
              const TfheKeys *k, const uint64_t lut[TFHE_POLY_N]) {
  uint64_t small[TFHE_LWE_N + 1], switched[TFHE_LWE_N + 1];
  uint64_t acc[2 * TFHE_POLY_N], diff[2 * TFHE_POLY_N];
  int64_t digit[TFHE_PBS_LEVEL];
  TfheFourier fd[2], fout;
  unsigned i, j, p, t, body;
  keyswitch(small, in, k->ksk);
  modulus_switch(switched, small);
  body = (unsigned)switched[TFHE_LWE_N];
  memset(acc, 0, TFHE_POLY_N * sizeof acc[0]);
  poly_monomial_mul(acc + TFHE_POLY_N, lut, body == 0u ? 0u : 2u * TFHE_POLY_N - body);
  for (i = 0u; i < TFHE_LWE_N; i++) {
    unsigned a = (unsigned)switched[i];
    if (a == 0u) continue;
    for (p = 0u; p < 2u; p++) {
      poly_monomial_mul(diff + p * TFHE_POLY_N, acc + p * TFHE_POLY_N, a);
      for (j = 0u; j < TFHE_POLY_N; j++) {
        decompose(digit, diff[p * TFHE_POLY_N + j] - acc[p * TFHE_POLY_N + j], TFHE_PBS_BASE_LOG, TFHE_PBS_LEVEL);
        diff[p * TFHE_POLY_N + j] = (uint64_t)digit[0];
      }
      fft_forward(f, &fd[p], diff + p * TFHE_POLY_N);
    }
    for (t = 0u; t < 2u; t++) {
      memset(&fout, 0, sizeof fout);
      for (p = 0u; p < 2u; p++) {
        const double *row = k->bsk_fourier + (((size_t)i * 2u + p) * 2u + t) * 2u * TFHE_FFT_M;
        fourier_mul_add(&fout, &fd[p], row, row + TFHE_FFT_M);
      }
      fft_backward_add(f, acc + t * TFHE_POLY_N, &fout);
    }
  }
  out[0] = acc[0];
  for (j = 1u; j < TFHE_POLY_N; j++) out[j] = 0u - acc[TFHE_POLY_N - j];
  out[TFHE_BIG_N] = acc[TFHE_POLY_N];
}

void tfhe_block_add(uint64_t dst[TFHE_BLOCK_WORDS], const uint64_t a[TFHE_BLOCK_WORDS]) {
  unsigned j;
  for (j = 0u; j < TFHE_BLOCK_WORDS; j++) dst[j] += a[j];
}

void tfhe_block_scale(uint64_t dst[TFHE_BLOCK_WORDS], uint64_t c) {
  unsigned j;
  for (j = 0u; j < TFHE_BLOCK_WORDS; j++) dst[j] *= c;
}

/* (n=5, t=2) Shamir threshold LWE decryption shares over BN254 Fr. */

static void drbg_fr(Fe *out, TfheDrbg *d) {
  U256 u;
  for (;;) {
    u.limb[0] = drbg_u64(d); u.limb[1] = drbg_u64(d);
    u.limb[2] = drbg_u64(d); u.limb[3] = drbg_u64(d) & 0x3fffffffffffffffULL;
    if (fe_from_u256(out, &u, &BN254_FR)) return;
  }
}

void tfhe_share_commit(uint8_t digest[TFHE_COMMIT_BYTES], unsigned party, const Fe share[TFHE_BIG_N]) {
  static uint8_t buf[4u + (size_t)TFHE_BIG_N * 32u];
  unsigned j;
  buf[0] = (uint8_t)(party & 0xffu); buf[1] = (uint8_t)((party >> 8) & 0xffu);
  buf[2] = (uint8_t)((party >> 16) & 0xffu); buf[3] = (uint8_t)((party >> 24) & 0xffu);
  for (j = 0u; j < TFHE_BIG_N; j++) {
    U256 u;
    fe_to_u256(&u, &share[j]);
    u256_to_be(buf + 4u + (size_t)j * 32u, &u);
  }
  keccak256(buf, sizeof buf, digest);
}

int tfhe_share_verify_commit(unsigned party, const Fe share[TFHE_BIG_N], const uint8_t commit[TFHE_COMMIT_BYTES]) {
  uint8_t got[TFHE_COMMIT_BYTES];
  if (party < 1u || party > TFHE_SHARE_N) return 0;
  tfhe_share_commit(got, party, share);
  return memcmp(got, commit, TFHE_COMMIT_BYTES) == 0;
}

void tfhe_share_deal(TfheShareSet *s, const uint64_t big_key[TFHE_BIG_N], TfheDrbg *d) {
  unsigned j, p;
  for (j = 0u; j < TFHE_BIG_N; j++) {
    Fe c0, c1, c2;
    fe_from_u64(&c0, big_key[j] & 1u); drbg_fr(&c1, d); drbg_fr(&c2, d);
    for (p = 1u; p <= TFHE_SHARE_N; p++) {
      Fe x, x2, t1, t2, acc;
      fe_from_u64(&x, p); fe_mul(&x2, &x, &x, &BN254_FR);
      fe_mul(&t1, &c1, &x, &BN254_FR); fe_mul(&t2, &c2, &x2, &BN254_FR);
      fe_add(&acc, &c0, &t1, &BN254_FR); fe_add(&s->shares[p - 1u][j], &acc, &t2, &BN254_FR);
    }
  }
  for (p = 1u; p <= TFHE_SHARE_N; p++) tfhe_share_commit(s->commits[p - 1u], p, s->shares[p - 1u]);
}

int tfhe_share_partial(Fe *partial, unsigned party, const Fe share[TFHE_BIG_N],
                       const uint64_t mask[TFHE_BIG_N], const Fe *noise_share) {
  Fe acc, term, aj;
  unsigned j;
  if (party < 1u || party > TFHE_SHARE_N) return 0;
  fe_from_u64(&acc, 0u);
  for (j = 0u; j < TFHE_BIG_N; j++) {
    fe_from_u64(&aj, mask[j]); fe_mul(&term, &aj, &share[j], &BN254_FR);
    fe_add(&acc, &acc, &term, &BN254_FR);
  }
  if (noise_share != NULL) fe_add(&acc, &acc, noise_share, &BN254_FR);
  *partial = acc;
  return 1;
}

int tfhe_share_verify_partial(const Fe *partial, unsigned party, const Fe share[TFHE_BIG_N],
                              const uint8_t commit[TFHE_COMMIT_BYTES],
                              const uint64_t mask[TFHE_BIG_N], const Fe *noise_share) {
  Fe expected;
  if (!tfhe_share_verify_commit(party, share, commit)) return 0;
  if (!tfhe_share_partial(&expected, party, share, mask, noise_share)) return 0;
  return fe_eq(partial, &expected);
}

static void lagrange_eval3(Fe *out, const Fe ys[3], const unsigned xs[3], const Fe *z) {
  Fe acc;
  unsigned i, j;
  fe_from_u64(&acc, 0u);
  for (i = 0u; i < 3u; i++) {
    Fe num, den, xi, xj, diff, inv, term;
    fe_from_u64(&num, 1u); fe_from_u64(&den, 1u); fe_from_u64(&xi, xs[i]);
    for (j = 0u; j < 3u; j++) {
      if (j == i) continue;
      fe_from_u64(&xj, xs[j]);
      fe_sub(&diff, z, &xj, &BN254_FR); fe_mul(&num, &num, &diff, &BN254_FR);
      fe_sub(&diff, &xi, &xj, &BN254_FR); fe_mul(&den, &den, &diff, &BN254_FR);
    }
    fe_inv(&inv, &den, &BN254_FR);
    fe_mul(&term, &num, &inv, &BN254_FR); fe_mul(&term, &term, &ys[i], &BN254_FR);
    fe_add(&acc, &acc, &term, &BN254_FR);
  }
  *out = acc;
}

int tfhe_share_combine(uint64_t *phase_out, uint64_t body, const Fe *partials,
                       const unsigned *subset, unsigned m) {
  unsigned seen[TFHE_SHARE_N + 1], i;
  Fe zero, secret, neg_secret;
  U256 u;
  uint64_t s_mod64;
  if (m <= TFHE_SHARE_T || m > TFHE_SHARE_N) return 0;
  memset(seen, 0, sizeof seen);
  for (i = 0u; i < m; i++) {
    if (subset[i] < 1u || subset[i] > TFHE_SHARE_N || seen[subset[i]]) return 0;
    seen[subset[i]] = 1u;
  }
  for (i = TFHE_SHARE_T + 1u; i < m; i++) {
    Fe z, expected;
    fe_from_u64(&z, subset[i]);
    lagrange_eval3(&expected, partials, subset, &z);
    if (!fe_eq(&expected, &partials[i])) return 0;
  }
  fe_from_u64(&zero, 0u);
  lagrange_eval3(&secret, partials, subset, &zero);
  fe_neg(&neg_secret, &secret, &BN254_FR);
  if (fe_lt(&neg_secret, &secret)) { fe_to_u256(&u, &neg_secret); s_mod64 = 0u - u.limb[0]; }
  else { fe_to_u256(&u, &secret); s_mod64 = u.limb[0]; }
  *phase_out = body - s_mod64;
  return 1;
}
