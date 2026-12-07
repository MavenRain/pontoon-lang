/* S14 + S14b T3 verification harness (`build/t3tool`):
   1. Full 64/128-bit Radix-4 DAG differential parity (swap, swap-floor,
      swap-seal, swap-floor-seal on 22 vectors; mask on 10 vectors) against
      clear C reference + static depth/noise/API refusal checks.
   2. Real 128-bit CGGI TFHE ciphertext verification of T3 Radix-4 LUTs at
      max_val=15, max_noise=5 (5:2 compressor, 5-way AND, CMP/MERGE/LE/LT,
      4x4->8 multiply, mux64 select LUTs, and 8-bit Sklansky mask add).
   3. (n=5, t=2) Shamir LWE threshold decryption-share check over BN254 Fr
      plus law C1 differential `unmask (maskDec c r) == open c` on real
      encrypted blocks (with tampered-share and wrong-mask refusal rows). */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "crypto/tfhe.h"
#include "front/t3.h"

typedef struct { uint64_t lo, hi; } U128;

static int u64_add_ok(uint64_t a, uint64_t b, uint64_t *out) { *out = a + b; return *out >= a; }

static U128 u64_mul_w(uint64_t a, uint64_t b) {
  uint64_t a0 = a & 0xffffffffu, a1 = a >> 32, b0 = b & 0xffffffffu, b1 = b >> 32;
  uint64_t p00 = a0 * b0, p01 = a0 * b1, p10 = a1 * b0, p11 = a1 * b1;
  uint64_t mid = (p00 >> 32) + (p01 & 0xffffffffu) + (p10 & 0xffffffffu);
  U128 r;
  r.lo = (p00 & 0xffffffffu) | (mid << 32);
  r.hi = p11 + (p01 >> 32) + (p10 >> 32) + (mid >> 32);
  return r;
}

static int u128_add_ok(U128 a, U128 b, U128 *out) {
  uint64_t lo = a.lo + b.lo, c = lo < a.lo ? 1u : 0u;
  uint64_t h1 = a.hi + b.hi, h2 = h1 + c;
  out->lo = lo; out->hi = h2;
  return h1 >= a.hi && h2 >= h1;
}

static int u128_le(U128 a, U128 b) { return a.hi < b.hi || (a.hi == b.hi && a.lo <= b.lo); }
static int u128_lt(U128 a, U128 b) { return a.hi < b.hi || (a.hi == b.hi && a.lo < b.lo); }

static T3SwapOut ref_swap(const T3SwapIn *in, uint64_t bps, int with_floor, int is_seal) {
  uint64_t x = (in->side & 1u) == 0u ? in->asset : in->credit;
  uint64_t y = (in->side & 1u) == 0u ? in->credit : in->asset;
  uint64_t s1 = 0u, s4 = 0u, xe = 0u;
  U128 eb = u64_mul_w(in->e, bps), dxg = u64_mul_w(in->dx, in->g), wb, ebb;
  U128 xy = u64_mul_w(x, y), xey2, wxe, xyxe;
  T3SwapOut r;
  memset(&r, 0, sizeof r);
  wb.lo = bps; wb.hi = 0u;
  r.t0_prOk = (uint8_t)(in->g <= bps);
  r.t1_cap = (uint8_t)(u64_add_ok(x, in->dx, &s1) && s1 <= in->cap);
  r.t2_feeLo = (uint8_t)u128_le(eb, dxg);
  r.t3_feeHi = (uint8_t)(u128_add_ok(eb, wb, &ebb) && u128_lt(dxg, ebb));
  r.t4_sum = (uint8_t)(u64_add_ok(in->y2, in->dy, &s4) && s4 == y);
  if (u64_add_ok(x, in->e, &xe)) {
    xey2 = u64_mul_w(xe, in->y2); wxe.lo = xe; wxe.hi = 0u;
    r.t5_prodLo = (uint8_t)u128_le(xy, xey2);
    r.t6_prodHi = (uint8_t)(u128_add_ok(xy, wxe, &xyxe) && u128_lt(xey2, xyxe));
  } else { r.t5_prodLo = 0u; r.t6_prodHi = 0u; }
  r.t7_floor = with_floor ? (uint8_t)(in->floor_v <= in->dy) : 1u;
  r.accept = (uint8_t)(r.t0_prOk && r.t1_cap && r.t2_feeLo && r.t3_feeHi &&
                       r.t4_sum && r.t5_prodLo && r.t6_prodHi && r.t7_floor);
  if (is_seal) {
    if (r.accept) {
      r.out_asset = (in->side & 1u) == 0u ? s1 : in->y2;
      r.out_credit = (in->side & 1u) == 0u ? in->y2 : s1;
    } else {
      r.out_asset = in->asset;
      r.out_credit = in->credit;
    }
  }
  return r;
}

static int run_dag_parity(unsigned *vec_out, unsigned *mask_out) {
  static const struct { const char *label; T3SwapIn in; } VECS[] = {
    {"golden_accept",       {5000, 100, 30, 60, 0, 20, 10, 15, 45, 15}},
    {"side1_accept",        {5000, 100, 60, 30, 1, 20, 10, 15, 45, 10}},
    {"zero_fee_g10000",     {10000, 100, 30, 60, 0, 20, 20, 24, 36, 24}},
    {"zero_keep_g0",        {0, 100, 30, 60, 0, 20, 0, 0, 60, 0}},
    {"cap_exact",           {5000, 50, 30, 60, 0, 20, 10, 15, 45, 10}},
    {"cap_over_1",          {5000, 49, 30, 60, 0, 20, 10, 15, 45, 10}},
    {"cap_ovf64",           {5000, ~0ULL, ~0ULL, 60, 0, 1, 0, 0, 60, 0}},
    {"bad_prOk",            {10001, 100, 30, 60, 0, 20, 20, 15, 45, 10}},
    {"bad_feeLo",           {5000, 100, 30, 60, 0, 20, 11, 15, 45, 10}},
    {"bad_feeHi",           {5000, 100, 30, 60, 0, 20, 9,  15, 45, 10}},
    {"fee_boundary_exact",  {9999, 1000, 100, 200, 0, 1, 0, 0, 200, 0}},
    {"fee_boundary_fail",   {10000, 1000, 100, 200, 0, 1, 0, 0, 200, 0}},
    {"bad_sum_hi",          {5000, 100, 30, 60, 0, 20, 10, 16, 45, 10}},
    {"bad_sum_lo",          {5000, 100, 30, 60, 0, 20, 10, 14, 45, 10}},
    {"sum_ovf64",           {5000, 100, 30, 0,  0, 20, 10, 1, ~0ULL, 0}},
    {"bad_prodLo",          {5000, 100, 30, 60, 0, 20, 10, 16, 44, 10}},
    {"bad_prodHi",          {5000, 100, 30, 60, 0, 20, 10, 14, 46, 10}},
    {"prod_boundary_exact", {10000, 1000, 10, 10, 0, 3, 3, 2, 8, 2}},
    {"prod_boundary_fail",  {10000, 1000, 10, 10, 0, 3, 3, 1, 9, 1}},
    {"ovf_xe64",            {10000, ~0ULL, ~0ULL - 15ULL, 100, 0, 32, 32, 0, 100, 0}},
    {"bad_floor",           {5000, 100, 30, 60, 0, 20, 10, 15, 45, 16}},
    {"large_64b",           {9970, ~0ULL, 1000000000000000ULL, 2000000000000000ULL,
                             0, 100000000000000ULL, 99700000000000ULL,
                             181322178776029ULL, 1818677821223971ULL, 180000000000000ULL}}
  };
  static const struct { const char *label; uint64_t c, r; } MASK_VECS[] = {
    {"zero_zero", 0ULL, 0ULL},
    {"small_sum", 100ULL, 50ULL},
    {"zero_max", 0ULL, ~0ULL},
    {"max_zero", ~0ULL, 0ULL},
    {"wrap_max_1", ~0ULL, 1ULL},
    {"wrap_1_max", 1ULL, ~0ULL},
    {"wrap_carry", ~0ULL - 9ULL, 25ULL},
    {"wrap_max_max", ~0ULL, ~0ULL},
    {"hex_mix", 0x123456789abcdef0ULL, 0xfedcba9876543210ULL},
    {"large_reserve", 1000000000000000ULL, 0xdeadbeefcafebabeULL}
  };
  Diag diag;
  T3Dag *d_swap = NULL, *d_floor = NULL, *d_sseal = NULL, *d_fseal = NULL, *d_mask = NULL, *d_tmp = NULL;
  T3Stats s_swap, s_floor, s_sseal, s_fseal, s_mask;
  T3SwapOut gtmp;
  uint64_t m_got = 0u;
  size_t i;
  int ok = 0;

  diag_init(&diag);
  d_swap = t3_dag_build("swap", 10000u, 0u, &diag);
  d_floor = t3_dag_build("swap-floor", 10000u, 0u, &diag);
  d_sseal = t3_dag_build("swap-seal", 10000u, 0u, &diag);
  d_fseal = t3_dag_build("swap-floor-seal", 10000u, 0u, &diag);
  d_mask = t3_dag_build("mask", 0u, 0u, &diag);
  if (d_swap == NULL || d_floor == NULL || d_sseal == NULL || d_fseal == NULL || d_mask == NULL) {
    fprintf(stderr, "FAIL t3tool: dag build\n"); goto out;
  }
  t3_dag_stats(d_swap, &s_swap); t3_dag_stats(d_floor, &s_floor);
  t3_dag_stats(d_sseal, &s_sseal); t3_dag_stats(d_fseal, &s_fseal);
  t3_dag_stats(d_mask, &s_mask);
  if (s_swap.pbs != 13583u || s_swap.pbs_depth != 33u || s_swap.max_val != 15u || s_swap.max_noise != 5u ||
      s_floor.pbs != 13647u || s_floor.pbs_depth != 34u || s_floor.max_val != 15u || s_floor.max_noise != 5u ||
      s_sseal.pbs != 13967u || s_sseal.pbs_depth != 35u || s_sseal.nodes != 34071u || s_sseal.max_val != 15u || s_sseal.max_noise != 5u ||
      s_fseal.pbs != 14031u || s_fseal.pbs_depth != 36u || s_fseal.nodes != 34294u || s_fseal.max_val != 15u || s_fseal.max_noise != 5u ||
      s_mask.pbs != 144u || s_mask.pbs_depth != 7u || s_mask.nodes != 432u || s_mask.max_val != 10u || s_mask.max_noise != 5u) {
    fprintf(stderr, "FAIL t3tool: stats mismatch\n"); goto out;
  }
  diag_init(&diag);
  if (t3_dag_build("swap", 10000u, 32u, &diag) != NULL || !diag.set || strcmp(diag.code, "REFUSE_DEPTH") != 0) {
    fprintf(stderr, "FAIL t3tool: expected REFUSE_DEPTH at bound 32\n"); goto out;
  }
  diag_init(&diag);
  if (t3_dag_build("swap-floor", 10000u, 33u, &diag) != NULL || !diag.set || strcmp(diag.code, "REFUSE_DEPTH") != 0) {
    fprintf(stderr, "FAIL t3tool: expected REFUSE_DEPTH at bound 33\n"); goto out;
  }
  diag_init(&diag);
  if (t3_dag_build("swap-seal", 10000u, 34u, &diag) != NULL || !diag.set || strcmp(diag.code, "REFUSE_DEPTH") != 0) {
    fprintf(stderr, "FAIL t3tool: expected REFUSE_DEPTH on swap-seal bound 34\n"); goto out;
  }
  diag_init(&diag);
  if ((d_tmp = t3_dag_build("swap-seal", 10000u, 35u, &diag)) == NULL) {
    fprintf(stderr, "FAIL t3tool: expected swap-seal bound 35 ok\n"); goto out;
  }
  t3_dag_free(d_tmp); d_tmp = NULL;
  diag_init(&diag);
  if (t3_dag_build("swap-floor-seal", 10000u, 35u, &diag) != NULL || !diag.set || strcmp(diag.code, "REFUSE_DEPTH") != 0) {
    fprintf(stderr, "FAIL t3tool: expected REFUSE_DEPTH on swap-floor-seal bound 35\n"); goto out;
  }
  diag_init(&diag);
  if ((d_tmp = t3_dag_build("swap-floor-seal", 10000u, 36u, &diag)) == NULL) {
    fprintf(stderr, "FAIL t3tool: expected swap-floor-seal bound 36 ok\n"); goto out;
  }
  t3_dag_free(d_tmp); d_tmp = NULL;
  diag_init(&diag);
  if (t3_dag_build("mask", 0u, 6u, &diag) != NULL || !diag.set || strcmp(diag.code, "REFUSE_DEPTH") != 0) {
    fprintf(stderr, "FAIL t3tool: expected REFUSE_DEPTH on mask bound 6\n"); goto out;
  }
  diag_init(&diag);
  if ((d_tmp = t3_dag_build("mask", 0u, 7u, &diag)) == NULL) {
    fprintf(stderr, "FAIL t3tool: expected mask bound 7 ok\n"); goto out;
  }
  t3_dag_free(d_tmp); d_tmp = NULL;
  diag_init(&diag);
  if (t3_dag_build("swap-seal", 0u, 0u, &diag) != NULL || !diag.set || strcmp(diag.code, "T3_DRIFT") != 0) {
    fprintf(stderr, "FAIL t3tool: expected T3_DRIFT on swap-seal bps=0\n"); goto out;
  }
  if (t3_dag_eval(d_mask, &VECS[0].in, &gtmp) != 0 ||
      t3_dag_eval_mask(d_swap, 1u, 2u, &m_got) != 0 ||
      t3_dag_eval_mask(d_sseal, 1u, 2u, &m_got) != 0) {
    fprintf(stderr, "FAIL t3tool: expected cross-circuit eval refusal\n"); goto out;
  }
  for (i = 0u; i < sizeof VECS / sizeof VECS[0]; i++) {
    T3SwapOut w1 = ref_swap(&VECS[i].in, 10000u, 0, 0), g1;
    T3SwapOut w2 = ref_swap(&VECS[i].in, 10000u, 1, 0), g2;
    T3SwapOut w3 = ref_swap(&VECS[i].in, 10000u, 0, 1), g3;
    T3SwapOut w4 = ref_swap(&VECS[i].in, 10000u, 1, 1), g4;
    if (!t3_dag_eval(d_swap, &VECS[i].in, &g1) || memcmp(&w1, &g1, sizeof w1) != 0 ||
        !t3_dag_eval(d_floor, &VECS[i].in, &g2) || memcmp(&w2, &g2, sizeof w2) != 0 ||
        !t3_dag_eval(d_sseal, &VECS[i].in, &g3) || memcmp(&w3, &g3, sizeof w3) != 0 ||
        !t3_dag_eval(d_fseal, &VECS[i].in, &g4) || memcmp(&w4, &g4, sizeof w4) != 0) {
      fprintf(stderr, "FAIL t3tool parity on %s\n", VECS[i].label); goto out;
    }
  }
  for (i = 0u; i < sizeof MASK_VECS / sizeof MASK_VECS[0]; i++) {
    uint64_t want = MASK_VECS[i].c + MASK_VECS[i].r;
    if (!t3_dag_eval_mask(d_mask, MASK_VECS[i].c, MASK_VECS[i].r, &m_got) ||
        m_got != want || (uint64_t)(m_got - MASK_VECS[i].r) != MASK_VECS[i].c) {
      fprintf(stderr, "FAIL t3tool mask parity on %s\n", MASK_VECS[i].label); goto out;
    }
  }
  *vec_out = (unsigned)(sizeof VECS / sizeof VECS[0]);
  *mask_out = (unsigned)(sizeof MASK_VECS / sizeof MASK_VECS[0]);
  ok = 1;
out:
  t3_dag_free(d_swap); t3_dag_free(d_floor);
  t3_dag_free(d_sseal); t3_dag_free(d_fseal);
  t3_dag_free(d_mask); t3_dag_free(d_tmp);
  return ok;
}

static void pair_ct(uint64_t out[TFHE_BLOCK_WORDS], const uint64_t hi[TFHE_BLOCK_WORDS],
                    const uint64_t lo[TFHE_BLOCK_WORDS]) {
  memcpy(out, hi, TFHE_BLOCK_WORDS * sizeof out[0]);
  tfhe_block_scale(out, 4u); tfhe_block_add(out, lo);
}

static unsigned dec_ct(const uint64_t ct[TFHE_BLOCK_WORDS], const TfheKeys *k) {
  return tfhe_decode(tfhe_lwe_phase(ct, k->glwe_key, TFHE_BIG_N));
}

static void make_t3_lut(uint64_t lut[TFHE_POLY_N], T3LutId id) {
  uint8_t tbl[16];
  t3_lut_table(id, tbl); tfhe_lut(lut, tbl);
}

static int run_tfhe_and_shares(unsigned *pbs_out, unsigned *share_ok_out, unsigned *share_bad_out) {
  static TfheFft fft;
  static TfheKeys keys;
  static TfheShareSet shares;
  TfheDrbg drbg;
  uint8_t seed[TFHE_SEED_BYTES];
  uint64_t l_msg[TFHE_POLY_N], l_car[TFHE_POLY_N], l_mlo[TFHE_POLY_N], l_mhi[TFHE_POLY_N];
  uint64_t l_gp0[TFHE_POLY_N], l_gp[TFHE_POLY_N], l_gpm[TFHE_POLY_N], l_all5[TFHE_POLY_N];
  uint64_t l_cmp[TFHE_POLY_N], l_mrg[TFHE_POLY_N], l_le[TFHE_POLY_N], l_lt[TFHE_POLY_N], l_not[TFHE_POLY_N];
  uint64_t l_sel0[TFHE_POLY_N], l_sel1[TFHE_POLY_N];
  uint64_t c3[5][TFHE_BLOCK_WORDS], c1[5][TFHE_BLOCK_WORDS], c0[4][TFHE_BLOCK_WORDS], c2[TFHE_BLOCK_WORDS];
  uint64_t acc[TFHE_BLOCK_WORDS], m_out[TFHE_BLOCK_WORDS], k_out[TFHE_BLOCK_WORDS], p[TFHE_BLOCK_WORDS];
  uint64_t prod_out[4][TFHE_BLOCK_WORDS];
  unsigned i, pbs = 0u, sok = 0u, sbad = 0u;

  memset(seed, 0, sizeof seed); seed[0] = 0x14; seed[1] = 0x54; seed[2] = 0x73;
  tfhe_drbg_init(&drbg, seed); tfhe_fft_init(&fft);
  if (!tfhe_keys_generate(&keys, &fft, &drbg)) return 0;

  make_t3_lut(l_msg, T3_LUT_MSG); make_t3_lut(l_car, T3_LUT_CARRY);
  make_t3_lut(l_mlo, T3_LUT_MUL_LO); make_t3_lut(l_mhi, T3_LUT_MUL_HI);
  make_t3_lut(l_gp0, T3_LUT_GP0); make_t3_lut(l_gp, T3_LUT_GP);
  make_t3_lut(l_gpm, T3_LUT_GP_MERGE); make_t3_lut(l_all5, T3_LUT_ALL5);
  make_t3_lut(l_cmp, T3_LUT_CMP); make_t3_lut(l_mrg, T3_LUT_MERGE);
  make_t3_lut(l_le, T3_LUT_LE); make_t3_lut(l_lt, T3_LUT_LT); make_t3_lut(l_not, T3_LUT_NOT_BIT);
  make_t3_lut(l_sel0, T3_LUT_IF_SEL0); make_t3_lut(l_sel1, T3_LUT_IF_SEL1);

  for (i = 0u; i < 5u; i++) {
    tfhe_lwe_encrypt(c3[i], keys.glwe_key, TFHE_BIG_N, tfhe_encode(3u), TFHE_GLWE_NOISE, &drbg);
    tfhe_lwe_encrypt(c1[i], keys.glwe_key, TFHE_BIG_N, tfhe_encode(1u), TFHE_GLWE_NOISE, &drbg);
  }
  for (i = 0u; i < 4u; i++) {
    tfhe_lwe_encrypt(c0[i], keys.glwe_key, TFHE_BIG_N, tfhe_encode(0u), TFHE_GLWE_NOISE, &drbg);
  }
  tfhe_lwe_encrypt(c2, keys.glwe_key, TFHE_BIG_N, tfhe_encode(2u), TFHE_GLWE_NOISE, &drbg);

  /* 0. NOT_BIT on 4 fresh zeros (tests negacyclic LUT tail for table[0] != 0) and 1 */
  for (i = 0u; i < 4u; i++) {
    tfhe_pbs(&fft, m_out, c0[i], &keys, l_not); pbs++;
    if (dec_ct(m_out, &keys) != 1u) goto fail;
  }
  tfhe_pbs(&fft, m_out, c1[0], &keys, l_not); pbs++;
  if (dec_ct(m_out, &keys) != 0u) goto fail;

  /* 1. 5:2 compressor at max_val=15, max_noise=5 */
  memcpy(acc, c3[0], sizeof acc);
  for (i = 1u; i < 5u; i++) tfhe_block_add(acc, c3[i]);
  tfhe_pbs(&fft, m_out, acc, &keys, l_msg); pbs++;
  tfhe_pbs(&fft, k_out, acc, &keys, l_car); pbs++;
  if (dec_ct(m_out, &keys) != 3u || dec_ct(k_out, &keys) != 3u) goto fail;

  /* 2. 5-way AND at max_noise=5 */
  memcpy(acc, c1[0], sizeof acc);
  for (i = 1u; i < 5u; i++) tfhe_block_add(acc, c1[i]);
  tfhe_pbs(&fft, m_out, acc, &keys, l_all5); pbs++;
  if (dec_ct(m_out, &keys) != 1u) goto fail;
  memcpy(acc, c1[0], sizeof acc);
  for (i = 1u; i < 4u; i++) tfhe_block_add(acc, c1[i]);
  tfhe_block_add(acc, c0[0]);
  tfhe_pbs(&fft, m_out, acc, &keys, l_all5); pbs++;
  if (dec_ct(m_out, &keys) != 0u) goto fail;

  /* 3. CMP / MERGE / LE / LT on encrypted pairs */
  pair_ct(p, c1[0], c2); tfhe_pbs(&fft, m_out, p, &keys, l_cmp); pbs++;
  pair_ct(p, c2, c2);    tfhe_pbs(&fft, k_out, p, &keys, l_cmp); pbs++;
  pair_ct(p, k_out, m_out);
  tfhe_pbs(&fft, acc, p, &keys, l_le); pbs++; if (dec_ct(acc, &keys) != 1u) goto fail;
  tfhe_pbs(&fft, acc, p, &keys, l_lt); pbs++; if (dec_ct(acc, &keys) != 1u) goto fail;
  pair_ct(p, k_out, k_out);
  tfhe_pbs(&fft, acc, p, &keys, l_lt); pbs++; if (dec_ct(acc, &keys) != 0u) goto fail;
  tfhe_pbs(&fft, acc, p, &keys, l_mrg); pbs++; if (dec_ct(acc, &keys) != 1u) goto fail;

  /* 4. Real ciphertext 4x4->8 multiply: 15 * 15 = 225 */
  {
    uint64_t lo[2][2][TFHE_BLOCK_WORDS], hi[2][2][TFHE_BLOCK_WORDS];
    uint64_t r0[4][TFHE_BLOCK_WORDS], r1[4][TFHE_BLOCK_WORDS], s[4][TFHE_BLOCK_WORDS], gp[4][TFHE_BLOCK_WORDS];
    uint64_t c1_msg[TFHE_BLOCK_WORDS], c1_car[TFHE_BLOCK_WORDS];
    unsigned j, res = 0u;
    for (i = 0u; i < 2u; i++) {
      for (j = 0u; j < 2u; j++) {
        pair_ct(p, c3[i], c3[2u + j]);
        tfhe_pbs(&fft, lo[i][j], p, &keys, l_mlo); pbs++;
        tfhe_pbs(&fft, hi[i][j], p, &keys, l_mhi); pbs++;
      }
    }
    memcpy(acc, lo[0][1], sizeof acc); tfhe_block_add(acc, lo[1][0]); tfhe_block_add(acc, hi[0][0]);
    tfhe_pbs(&fft, c1_msg, acc, &keys, l_msg); pbs++; tfhe_pbs(&fft, c1_car, acc, &keys, l_car); pbs++;
    memcpy(acc, lo[1][1], sizeof acc); tfhe_block_add(acc, hi[0][1]); tfhe_block_add(acc, hi[1][0]);
    tfhe_pbs(&fft, r0[2], acc, &keys, l_msg); pbs++; tfhe_pbs(&fft, r1[3], acc, &keys, l_car); pbs++;
    memcpy(r0[0], lo[0][0], sizeof r0[0]); memset(r1[0], 0, sizeof r1[0]);
    memcpy(r0[1], c1_msg, sizeof r0[1]);   memset(r1[1], 0, sizeof r1[1]);
    memcpy(r1[2], c1_car, sizeof r1[2]);   memcpy(r0[3], hi[1][1], sizeof r0[3]);
    for (i = 0u; i < 4u; i++) { memcpy(s[i], r0[i], sizeof s[i]); tfhe_block_add(s[i], r1[i]); }
    tfhe_pbs(&fft, gp[0], s[0], &keys, l_gp0); pbs++;
    for (i = 1u; i < 4u; i++) { tfhe_pbs(&fft, gp[i], s[i], &keys, l_gp); pbs++; }
    pair_ct(p, gp[1], gp[0]); tfhe_pbs(&fft, gp[1], p, &keys, l_gpm); pbs++;
    pair_ct(p, gp[3], gp[2]); tfhe_pbs(&fft, gp[3], p, &keys, l_gpm); pbs++;
    pair_ct(p, gp[2], gp[1]); tfhe_pbs(&fft, gp[2], p, &keys, l_gpm); pbs++;
    pair_ct(p, gp[3], gp[1]); tfhe_pbs(&fft, gp[3], p, &keys, l_gpm); pbs++;
    tfhe_pbs(&fft, prod_out[0], s[0], &keys, l_msg); pbs++;
    for (i = 1u; i < 4u; i++) {
      memcpy(acc, s[i], sizeof acc); tfhe_block_add(acc, gp[i - 1u]);
      tfhe_pbs(&fft, prod_out[i], acc, &keys, l_msg); pbs++;
    }
    for (i = 0u; i < 4u; i++) res |= (dec_ct(prod_out[i], &keys) & 3u) << (2u * i);
    if (res != 225u || dec_ct(gp[3], &keys) != 0u) goto fail;
  }

  /* 5. (n=5, t=2) Shamir LWE threshold decryption share check on prod_out[3] (msg 3) */
  {
    const uint64_t *ct = prod_out[3];
    uint64_t want_phase = tfhe_lwe_phase(ct, keys.glwe_key, TFHE_BIG_N), phase = 0u;
    Fe partials[TFHE_SHARE_N], sub_p[3], bad_p[4], e0, c1n, c2n, npart[3], one;
    unsigned a, b, c, all5[5] = {1u, 2u, 3u, 4u, 5u}, subn[3] = {1u, 3u, 5u};
    unsigned sub2[2] = {1u, 2u}, dup3[3] = {1u, 1u, 2u}, bad0[3] = {0u, 1u, 2u};
    unsigned bad6[3] = {1u, 2u, 6u}, sub4[4] = {1u, 2u, 3u, 4u};
    uint8_t bad_cm[TFHE_COMMIT_BYTES];

    tfhe_share_deal(&shares, keys.glwe_key, &drbg);
    for (i = 0u; i < TFHE_SHARE_N; i++) {
      if (!tfhe_share_partial(&partials[i], i + 1u, shares.shares[i], ct, NULL) ||
          !tfhe_share_verify_partial(&partials[i], i + 1u, shares.shares[i], shares.commits[i], ct, NULL)) goto fail;
    }
    for (a = 1u; a <= 5u; a++) {
      for (b = a + 1u; b <= 5u; b++) {
        for (c = b + 1u; c <= 5u; c++) {
          unsigned sub[3];
          sub[0] = a; sub[1] = b; sub[2] = c;
          sub_p[0] = partials[a - 1u]; sub_p[1] = partials[b - 1u]; sub_p[2] = partials[c - 1u];
          if (!tfhe_share_combine(&phase, ct[TFHE_BIG_N], sub_p, sub, 3u) ||
              phase != want_phase || tfhe_decode(phase) != 3u) goto fail;
          sok++;
        }
      }
    }
    if (!tfhe_share_combine(&phase, ct[TFHE_BIG_N], partials, all5, 5u) ||
        phase != want_phase || tfhe_decode(phase) != 3u) goto fail;
    sok++;
    fe_from_u64(&e0, (uint64_t)1u << 40); fe_neg(&e0, &e0, &BN254_FR);
    fe_from_u64(&c1n, 1234567u); fe_from_u64(&c2n, 891011u);
    for (i = 0u; i < 3u; i++) {
      Fe x, x2, t1, t2, ns, accn;
      fe_from_u64(&x, subn[i]); fe_mul(&x2, &x, &x, &BN254_FR);
      fe_mul(&t1, &c1n, &x, &BN254_FR); fe_mul(&t2, &c2n, &x2, &BN254_FR);
      fe_add(&accn, &e0, &t1, &BN254_FR); fe_add(&ns, &accn, &t2, &BN254_FR);
      if (!tfhe_share_partial(&npart[i], subn[i], shares.shares[subn[i] - 1u], ct, &ns)) goto fail;
    }
    if (!tfhe_share_combine(&phase, ct[TFHE_BIG_N], npart, subn, 3u) ||
        phase != want_phase + ((uint64_t)1u << 40) || tfhe_decode(phase) != 3u) goto fail;
    sok++;

    fe_from_u64(&one, 1u);
    if (tfhe_share_combine(&phase, ct[TFHE_BIG_N], partials, sub2, 2u)) goto fail; sbad++;
    if (tfhe_share_combine(&phase, ct[TFHE_BIG_N], partials, dup3, 3u)) goto fail; sbad++;
    if (tfhe_share_combine(&phase, ct[TFHE_BIG_N], partials, bad0, 3u)) goto fail; sbad++;
    if (tfhe_share_combine(&phase, ct[TFHE_BIG_N], partials, bad6, 3u)) goto fail; sbad++;
    memcpy(bad_p, partials, 4u * sizeof(Fe)); fe_add(&bad_p[3], &bad_p[3], &one, &BN254_FR);
    if (tfhe_share_combine(&phase, ct[TFHE_BIG_N], bad_p, sub4, 4u)) goto fail; sbad++;
    memcpy(bad_cm, shares.commits[0], TFHE_COMMIT_BYTES); bad_cm[0] ^= 1u;
    if (tfhe_share_verify_commit(1u, shares.shares[0], bad_cm)) goto fail; sbad++;
    if (tfhe_share_verify_partial(&bad_p[3], 4u, shares.shares[3], shares.commits[3], ct, NULL)) goto fail; sbad++;
  }

  /* 6. S14b real 128-bit TFHE mux64 block select (IF_SEL0 / IF_SEL1 / MSG) */
  {
    uint64_t v0[TFHE_BLOCK_WORDS], v1[TFHE_BLOCK_WORDS], mux_o[TFHE_BLOCK_WORDS];
    /* sel = 0 keeps old = 3 (ignores new = 1) */
    pair_ct(p, c0[0], c3[0]); tfhe_pbs(&fft, v0, p, &keys, l_sel0); pbs++;
    pair_ct(p, c0[0], c1[0]); tfhe_pbs(&fft, v1, p, &keys, l_sel1); pbs++;
    memcpy(acc, v0, sizeof acc); tfhe_block_add(acc, v1);
    tfhe_pbs(&fft, mux_o, acc, &keys, l_msg); pbs++;
    if (dec_ct(mux_o, &keys) != 3u) goto fail;
    /* sel = 1 takes new = 1 (ignores old = 3) */
    pair_ct(p, c1[1], c3[0]); tfhe_pbs(&fft, v0, p, &keys, l_sel0); pbs++;
    pair_ct(p, c1[1], c1[0]); tfhe_pbs(&fft, v1, p, &keys, l_sel1); pbs++;
    memcpy(acc, v0, sizeof acc); tfhe_block_add(acc, v1);
    tfhe_pbs(&fft, mux_o, acc, &keys, l_msg); pbs++;
    if (dec_ct(mux_o, &keys) != 1u) goto fail;
  }

  /* 7. S14b real 8-bit (4-block) TFHE mask Sklansky add + C1 differential on
        (n=5, t=2) Shamir shares: unmask (maskDec c r) == open c (wraparound). */
  {
    const unsigned x_plain = 0xfau, r_plain = 0x19u; /* (250 + 25) mod 256 = 19 */
    const unsigned r_sh[5] = {0x41u, 0x77u, 0x33u, 0x99u, (0x19u - (0x41u + 0x77u + 0x33u + 0x99u)) & 0xffu};
    uint64_t cx[4][TFHE_BLOCK_WORDS], cr[4][TFHE_BLOCK_WORDS];
    uint64_t ms[4][TFHE_BLOCK_WORDS], mgp[4][TFHE_BLOCK_WORDS], m_ct[4][TFHE_BLOCK_WORDS];
    unsigned x_open = 0u, m_open = 0u, m_open2 = 0u, r_rec = 0u, j;
    unsigned q1[3] = {1u, 3u, 5u}, q2[3] = {2u, 4u, 5u}, q4[4] = {1u, 2u, 3u, 4u};
    Fe part[TFHE_SHARE_N], sp1[3], sp2[3], bad_p[4], one;
    uint64_t phase = 0u;

    for (i = 0u; i < 4u; i++) {
      tfhe_lwe_encrypt(cx[i], keys.glwe_key, TFHE_BIG_N, tfhe_encode((x_plain >> (2u * i)) & 3u), TFHE_GLWE_NOISE, &drbg);
      tfhe_lwe_encrypt(cr[i], keys.glwe_key, TFHE_BIG_N, tfhe_encode((r_plain >> (2u * i)) & 3u), TFHE_GLWE_NOISE, &drbg);
      memcpy(ms[i], cx[i], sizeof ms[i]); tfhe_block_add(ms[i], cr[i]);
    }
    tfhe_pbs(&fft, mgp[0], ms[0], &keys, l_gp0); pbs++;
    for (i = 1u; i < 4u; i++) { tfhe_pbs(&fft, mgp[i], ms[i], &keys, l_gp); pbs++; }
    pair_ct(p, mgp[1], mgp[0]); tfhe_pbs(&fft, mgp[1], p, &keys, l_gpm); pbs++;
    pair_ct(p, mgp[3], mgp[2]); tfhe_pbs(&fft, mgp[3], p, &keys, l_gpm); pbs++;
    pair_ct(p, mgp[2], mgp[1]); tfhe_pbs(&fft, mgp[2], p, &keys, l_gpm); pbs++;
    pair_ct(p, mgp[3], mgp[1]); tfhe_pbs(&fft, mgp[3], p, &keys, l_gpm); pbs++;
    tfhe_pbs(&fft, m_ct[0], ms[0], &keys, l_msg); pbs++;
    for (i = 1u; i < 4u; i++) {
      memcpy(acc, ms[i], sizeof acc); tfhe_block_add(acc, mgp[i - 1u]);
      tfhe_pbs(&fft, m_ct[i], acc, &keys, l_msg); pbs++;
    }
    if (dec_ct(mgp[3], &keys) != 1u) goto fail; /* carry-out from 250 + 25 */

    for (i = 0u; i < 4u; i++) {
      /* open c via (n=5, t=2) Shamir shares */
      for (j = 0u; j < TFHE_SHARE_N; j++) {
        if (!tfhe_share_partial(&part[j], j + 1u, shares.shares[j], cx[i], NULL)) goto fail;
        if (i == 0u && !tfhe_share_verify_partial(&part[j], j + 1u, shares.shares[j], shares.commits[j], cx[i], NULL)) goto fail;
      }
      sp1[0] = part[0]; sp1[1] = part[2]; sp1[2] = part[4];
      if (!tfhe_share_combine(&phase, cx[i][TFHE_BIG_N], sp1, q1, 3u)) goto fail;
      x_open |= (tfhe_decode(phase) & 3u) << (2u * i);
      sok++;

      /* maskDec c r via (n=5, t=2) Shamir shares (two distinct quorums) */
      for (j = 0u; j < TFHE_SHARE_N; j++) {
        if (!tfhe_share_partial(&part[j], j + 1u, shares.shares[j], m_ct[i], NULL)) goto fail;
        if (i == 0u && !tfhe_share_verify_partial(&part[j], j + 1u, shares.shares[j], shares.commits[j], m_ct[i], NULL)) goto fail;
      }
      sp1[0] = part[0]; sp1[1] = part[2]; sp1[2] = part[4];
      sp2[0] = part[1]; sp2[1] = part[3]; sp2[2] = part[4];
      if (!tfhe_share_combine(&phase, m_ct[i][TFHE_BIG_N], sp1, q1, 3u)) goto fail;
      m_open |= (tfhe_decode(phase) & 3u) << (2u * i);
      if (!tfhe_share_combine(&phase, m_ct[i][TFHE_BIG_N], sp2, q2, 3u)) goto fail;
      m_open2 |= (tfhe_decode(phase) & 3u) << (2u * i);
      sok++;

      if (i == 0u) {
        fe_from_u64(&one, 1u);
        memcpy(bad_p, part, 4u * sizeof(Fe)); fe_add(&bad_p[0], &bad_p[0], &one, &BN254_FR);
        if (tfhe_share_combine(&phase, m_ct[0][TFHE_BIG_N], bad_p, q4, 4u)) goto fail; sbad++;
        if (tfhe_share_verify_partial(&bad_p[0], 1u, shares.shares[0], shares.commits[0], m_ct[0], NULL)) goto fail; sbad++;
      }
    }
    for (j = 0u; j < 5u; j++) r_rec = (r_rec + r_sh[j]) & 0xffu;
    if (x_open != x_plain || m_open != ((x_plain + r_plain) & 0xffu) || m_open != m_open2 ||
        r_rec != r_plain || ((m_open - r_rec) & 0xffu) != x_open) goto fail;
    if (((m_open - (r_rec ^ 1u)) & 0xffu) == x_open) goto fail;
    sbad++;
  }

  tfhe_keys_release(&keys);
  *pbs_out = pbs; *share_ok_out = sok; *share_bad_out = sbad;
  return 1;
fail:
  tfhe_keys_release(&keys);
  return 0;
}

int main(void) {
  unsigned vecs = 0u, mvecs = 0u, pbs = 0u, sok = 0u, sbad = 0u;
  if (!run_dag_parity(&vecs, &mvecs)) return 1;
  if (!run_tfhe_and_shares(&pbs, &sok, &sbad)) {
    fprintf(stderr, "FAIL t3tool: real TFHE or share check failed\n");
    return 1;
  }
  printf("t3 tfhe: %u swap parity vectors (4 circuits), %u mask vectors, %u real PBS, shares %u ok %u refused, C1 maskDec ok\n",
         vecs, mvecs, pbs, sok, sbad);
  return 0;
}
