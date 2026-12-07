/* S14b2 sealed-reserve TFHE, threshold and Schnorr worker (`build/sealworker`,
   Q-S14b2-1 (a), Q-S14b2-2 (a), Q-S14b2-3 (a), Q-S14b2-4 (a)).
   Built with TinyCC and never linked into `build/langc` or `build/pontoond`.
   Subcommands:
     eval                    real 144-PBS mask DAG walk + 24-PBS mux64 + 5x32 Shamir
     gen-batch IN WANT       parity and 32-block mask batch for `pontoond call seal.wasm -`
     plan N I|want [FAULT]   2-round committee plan (N in 3..5) for `pontoond member` */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "crypto/bn254.h"
#include "crypto/keccak.h"
#include "crypto/poseidon.h"
#include "crypto/tfhe.h"
#include "front/base.h"
#include "front/t3.h"

enum {
  SEAL_MIN_N = 3u,
  SEAL_MAX_N = 5u,
  SEAL_R1_WORDS = 269u, /* 4 digest + 8 witness + 1 r_share + 32*8 partials */
  SEAL_R2_WORDS = 24u,  /* 16 G1 R + 8 Fe s */
  SEAL_CERT_WORDS = 40u /* 16 G1 pk + 16 G1 R + 8 Fe s */
};

typedef enum {
  SEAL_FAULT_NONE = 0,
  SEAL_FAULT_BAD_PARTIAL = 1,
  SEAL_FAULT_BAD_DIGEST = 2,
  SEAL_FAULT_BAD_SIG = 3
} SealFault;

/* Shared public settlement fixture (small attestation values for O(n) natFe;
   full 64-bit wraparound mask r exercising all 32 radix-4 blocks). */
static const uint64_t FIX_RUN = 1u;
static const uint64_t FIX_AT = 15u;
static const uint64_t FIX_DUE = 20u;
static const uint64_t FIX_PS_DM = 1u;
static const uint64_t FIX_PS_TK = 2u;
static const uint64_t FIX_PD_DM = 3u;
static const uint64_t FIX_PD_TK = 4u;
static const uint64_t FIX_HT = 10u;
static const uint64_t FIX_AM = 100u;
static const uint64_t FIX_TO = 7u;
static const uint64_t FIX_NF = 9u;
static const uint64_t FIX_FL = 50u;
static const uint64_t FIX_OK = 1u;
static const uint64_t FIX_C = 85u;
static const uint64_t FIX_R = 0xffffffffffffffd0ULL;
static const uint64_t FIX_HID = 101u;

static int parse_u32_arg(const char *s, uint32_t *out) {
  uint64_t v = 0u;
  size_t i;
  if (s == NULL || s[0] == '\0') return 0;
  for (i = 0u; s[i] != '\0'; i++) {
    if (s[i] < '0' || s[i] > '9') return 0;
    v = v * 10u + (uint64_t)(s[i] - '0');
    if (v > 0xffffffffULL) return 0;
  }
  *out = (uint32_t)v;
  return 1;
}

/* =========================================================================
   1. Poseidon2, BN254 G1 Schnorr and domain/seal.lang native oracles
   ========================================================================= */

static void hs_pair(const PoseidonParams *p, Fe *h, const Fe *x, const Fe *y) {
  Fe s[POSEIDON_WIDTH];
  memset(s, 0, sizeof s);
  s[1] = *x;
  s[2] = *y;
  poseidon_perm(s, p);
  *h = s[0];
}

static void hs_msg_fe(const PoseidonParams *p, Fe *out, const Fe *t, const Fe *x, const Fe *y) {
  Fe xy;
  hs_pair(p, &xy, x, y);
  hs_pair(p, out, t, &xy);
}

static void dg_step_fe(const PoseidonParams *p, Fe *d, const Fe *x, const Fe *y) {
  Fe nxt;
  hs_msg_fe(p, &nxt, d, x, y);
  *d = nxt;
}

static void sc_fr_in(Fe *out, const Fe *x) {
  U256 u, v;
  fe_to_u256(&u, x);
  scalar_reduce(&v, &u);
  (void)fe_from_u256(out, &v, &BN254_FR);
}

static void sc_gen(G1 *g) {
  memset(g, 0, sizeof *g);
  g->x.w[0] = 1u;
  g->y.w[0] = 2u;
}

static void sc_mul(G1 *out, const G1 *p, const Fe *k) {
  U256 u;
  fe_to_u256(&u, k);
  ec0_mul(out, p, &u, &BN254_FP);
}

static void sc_challenge(const PoseidonParams *p, Fe *e, const G1 *pk, const G1 *r, const Fe *m) {
  Fe rx, ry, px, py, hr, hp, h;
  sc_fr_in(&rx, &r->x);
  sc_fr_in(&ry, &r->y);
  sc_fr_in(&px, &pk->x);
  sc_fr_in(&py, &pk->y);
  hs_pair(p, &hr, &rx, &ry);
  hs_pair(p, &hp, &px, &py);
  hs_pair(p, &h, &hr, &hp);
  hs_pair(p, e, &h, m);
}

static void sc_sign(const PoseidonParams *p, G1 *pk, G1 *r, Fe *s, uint64_t sk, const Fe *m) {
  G1 g;
  Fe x, k, e, t;
  sc_gen(&g);
  fe_from_u64(&x, sk);
  sc_mul(pk, &g, &x);
  hs_pair(p, &k, &x, m);
  sc_mul(r, &g, &k);
  sc_challenge(p, &e, pk, r, m);
  fe_mul(&t, &e, &x, &BN254_FR);
  fe_add(s, &k, &t, &BN254_FR);
}

static void seal_msg_c(const PoseidonParams *p, Fe *msg_out,
                       uint64_t run, uint64_t at, uint64_t dm, uint64_t tk,
                       uint64_t ht, uint64_t am, uint64_t to, uint64_t nf,
                       uint64_t ddm, uint64_t dtk, uint64_t fl, uint64_t ok, uint64_t out) {
  /* R = 2^256 mod r (modR1 frMod in domain/domain.lang). */
  static const Fe FR_R1 = {{
    0x4ffffffbu, 0xac96341cu, 0x9f60cd29u, 0x36fc7695u,
    0x7879462eu, 0x666ea36fu, 0x9a07df2fu, 0x0e0a77c1u
  }};
  Fe t17, t16, t15, f_ok, f_out, o, d, zero;
  Fe f_at, f_nf, f_dm, f_tk, f_ht, f_am, f_to, f_ddm, f_dtk, f_fl;
  Fe f_run, r_inv, d_unmont;

  fe_from_u64(&t17, 17u);
  fe_from_u64(&t16, 16u);
  fe_from_u64(&t15, 15u);
  fe_from_u64(&f_ok, ok ? 1u : 0u);
  fe_from_u64(&f_out, out);
  hs_msg_fe(p, &o, &t17, &f_ok, &f_out);

  fe_from_u64(&f_at, at);
  fe_from_u64(&f_nf, nf);
  fe_from_u64(&f_dm, dm);
  fe_from_u64(&f_tk, tk);
  fe_from_u64(&f_ht, ht);
  fe_from_u64(&f_am, am);
  fe_from_u64(&f_to, to);
  fe_from_u64(&f_ddm, ddm);
  fe_from_u64(&f_dtk, dtk);
  fe_from_u64(&f_fl, fl);
  fe_from_u64(&zero, 0u);

  hs_msg_fe(p, &d, &t16, &f_at, &f_nf);
  dg_step_fe(p, &d, &f_dm, &f_tk);
  dg_step_fe(p, &d, &f_ht, &f_am);
  dg_step_fe(p, &d, &f_to, &f_ddm);
  dg_step_fe(p, &d, &f_dtk, &f_fl);
  dg_step_fe(p, &d, &o, &zero);

  /* mpcMsg passes canonical d raw into Montgomery poseidon2, so native
     hs_msg(15, run, d_unmont) multiplies d by R^-1 mod r first. */
  fe_from_u64(&f_run, run);
  fe_inv(&r_inv, &FR_R1, &BN254_FR);
  fe_mul(&d_unmont, &d, &r_inv, &BN254_FR);
  hs_msg_fe(p, msg_out, &t15, &f_run, &d_unmont);
}

static void sh_stub_witness(Fe *w_out, const Fe *hid, const Fe *idx, const Fe *cm) {
  Fe tmp2, tmp3;
  fe_add(&tmp2, idx, idx, &BN254_FR);
  fe_add(&tmp3, cm, cm, &BN254_FR);
  fe_add(&tmp3, &tmp3, cm, &BN254_FR);
  fe_add(w_out, hid, &tmp2, &BN254_FR);
  fe_add(w_out, w_out, &tmp3, &BN254_FR);
}

static void fe_from_commit(Fe *out, const uint8_t commit[TFHE_COMMIT_BYTES]) {
  U256 u, v;
  u256_from_be(&u, commit);
  scalar_reduce(&v, &u);
  (void)fe_from_u256(out, &v, &BN254_FR);
}

static void split_r_shares(uint64_t r_shares[SEAL_MAX_N], uint32_t n, uint64_t r_val) {
  uint32_t j;
  uint64_t acc = 0u;
  memset(r_shares, 0, SEAL_MAX_N * sizeof(uint64_t));
  for (j = 0u; j + 1u < n; j++) {
    r_shares[j] = 0x3000000000000001ULL + (uint64_t)j;
    acc += r_shares[j];
  }
  r_shares[n - 1u] = r_val - acc;
}

static int digest_cts_32(uint64_t out4[4], const uint64_t *cts32) {
  size_t total_words = (size_t)T3_AMOUNT_BLOCKS * (size_t)TFHE_BLOCK_WORDS;
  size_t total_bytes = total_words * 8u;
  unsigned char *buf = (unsigned char *)malloc(total_bytes);
  unsigned char dig[32];
  size_t i, k;
  if (buf == NULL) return 0;
  for (i = 0u; i < total_words; i++) {
    uint64_t v = cts32[i];
    for (k = 0u; k < 8u; k++) buf[8u * i + k] = (unsigned char)((v >> (8u * k)) & 0xffu);
  }
  keccak256(buf, total_bytes, dig);
  free(buf);
  for (i = 0u; i < 4u; i++) {
    uint64_t w = 0u;
    for (k = 0u; k < 8u; k++) w |= ((uint64_t)dig[8u * i + k]) << (8u * k);
    out4[i] = w;
  }
  return 1;
}

/* =========================================================================
   2. Formatting helpers for batch rows and plan emission
   ========================================================================= */

static void fprint_fe_sp(FILE *f, const Fe *x) {
  unsigned i;
  for (i = 0u; i < 8u; i++) fprintf(f, " %u", x->w[i]);
}

static void fprint_fe_cm(FILE *f, const Fe *x) {
  unsigned i;
  for (i = 0u; i < 8u; i++) fprintf(f, "%s%u", i ? "," : "", x->w[i]);
}

static void fprint_g1_cm(FILE *f, const G1 *g) {
  fprint_fe_cm(f, &g->x);
  fputc(',', f);
  fprint_fe_cm(f, &g->y);
}

static void fprint_sig_elem(FILE *f, const G1 *pk, const G1 *r, const Fe *s) {
  fprint_g1_cm(f, pk);
  fputc(',', f);
  fprint_g1_cm(f, r);
  fputc(',', f);
  fprint_fe_cm(f, s);
}

static void write_combine_row(FILE *fin, const Fe *p0, const Fe *p1, const Fe *p2,
                              unsigned x0, unsigned x1, unsigned x2, uint64_t body) {
  fprintf(fin, "sealCombineW");
  fprint_fe_sp(fin, p0);
  fprint_fe_sp(fin, p1);
  fprint_fe_sp(fin, p2);
  fprintf(fin, " %u %u %u %u %u out:2\n", x0, x1, x2,
          (unsigned)(body & 0xffffffffu), (unsigned)(body >> 32));
}

static void write_poly_row(FILE *fin, const Fe *p0, const Fe *p1, const Fe *p2, const Fe *p3,
                           unsigned x0, unsigned x1, unsigned x2, unsigned x3) {
  fprintf(fin, "sealPolyW");
  fprint_fe_sp(fin, p0);
  fprint_fe_sp(fin, p1);
  fprint_fe_sp(fin, p2);
  fprint_fe_sp(fin, p3);
  fprintf(fin, " %u %u %u %u out:2\n", x0, x1, x2, x3);
}

static void write_sig_row(FILE *fin, const G1 *pk, const G1 *r, const Fe *s, const Fe *m) {
  fprintf(fin, "sealSigW");
  fprint_fe_sp(fin, &pk->x);
  fprint_fe_sp(fin, &pk->y);
  fprint_fe_sp(fin, &r->x);
  fprint_fe_sp(fin, &r->y);
  fprint_fe_sp(fin, s);
  fprint_fe_sp(fin, m);
  fprintf(fin, " out:2\n");
}

static void write_cert_row(FILE *fin, uint64_t t, uint64_t ok, uint64_t out_amt,
                           const G1 pks[5], uint32_t n_sigs,
                           const G1 *sig_pks, const G1 *sig_rs, const Fe *sig_ss) {
  uint32_t i;
  fprintf(fin, "sealCertW %llu %llu %llu %llu %llu %llu %llu %llu %llu %llu %llu %llu %llu %llu at:192:5,",
          (unsigned long long)t, (unsigned long long)FIX_RUN, (unsigned long long)FIX_AT,
          (unsigned long long)FIX_PS_DM, (unsigned long long)FIX_PS_TK, (unsigned long long)FIX_HT,
          (unsigned long long)FIX_AM, (unsigned long long)FIX_TO, (unsigned long long)FIX_NF,
          (unsigned long long)FIX_PD_DM, (unsigned long long)FIX_PD_TK, (unsigned long long)FIX_FL,
          (unsigned long long)ok, (unsigned long long)out_amt);
  for (i = 0u; i < 5u; i++) {
    if (i > 0u) fputc(',', fin);
    fprint_g1_cm(fin, &pks[i]);
  }
  fprintf(fin, " at:2248:%u,", (unsigned)n_sigs);
  for (i = 0u; i < n_sigs; i++) {
    if (i > 0u) fputc(',', fin);
    fprint_sig_elem(fin, &sig_pks[i], &sig_rs[i], &sig_ss[i]);
  }
  fprintf(fin, " out:2\n");
}

static void emit_set_fe(FILE *f, uint32_t reg, const Fe *x) {
  fprintf(f, "set %u", reg);
  fprint_fe_sp(f, x);
  fputc('\n', f);
}

static void emit_set_g1(FILE *f, uint32_t reg, const G1 *g) {
  fprintf(f, "set %u", reg);
  fprint_fe_sp(f, &g->x);
  fprint_fe_sp(f, &g->y);
  fputc('\n', f);
}

/* =========================================================================
   3. Subcommand `eval`: full mask DAG walk (144 PBS) + mux64 (24 PBS) + 5x32
   ========================================================================= */

static int check_accessor_guards(const T3Dag *mask_dag, uint32_t n_nodes) {
  int32_t c_tmp[T3_AMOUNT_BLOCKS], r_tmp[T3_AMOUNT_BLOCKS], m_tmp[T3_AMOUNT_BLOCKS];
  Diag diag;
  T3Dag *swap_dag;

  if (t3_dag_node_count(NULL) != 0u) return 0;
  if (t3_dag_node_op(NULL, 0u) != T3_OP_TRIVIAL ||
      t3_dag_node_a(NULL, 0u) != -1 ||
      t3_dag_node_b(NULL, 0u) != -1 ||
      t3_dag_node_imm(NULL, 0u) != 0u) return 0;
  if (t3_dag_node_op(mask_dag, n_nodes) != T3_OP_TRIVIAL ||
      t3_dag_node_a(mask_dag, n_nodes) != -1 ||
      t3_dag_node_b(mask_dag, n_nodes) != -1 ||
      t3_dag_node_imm(mask_dag, n_nodes) != 0u) return 0;
  if (t3_dag_mask_inputs(NULL, c_tmp, r_tmp) != 0 ||
      t3_dag_mask_inputs(mask_dag, NULL, r_tmp) != 0 ||
      t3_dag_mask_inputs(mask_dag, c_tmp, NULL) != 0 ||
      t3_dag_mask_outputs(NULL, m_tmp) != 0 ||
      t3_dag_mask_outputs(mask_dag, NULL) != 0) return 0;

  diag_init(&diag);
  swap_dag = t3_dag_build("swap", 10000u, 0u, &diag);
  if (swap_dag == NULL) return 0;
  if (t3_dag_mask_inputs(swap_dag, c_tmp, r_tmp) != 0 ||
      t3_dag_mask_outputs(swap_dag, m_tmp) != 0) {
    t3_dag_free(swap_dag);
    return 0;
  }
  t3_dag_free(swap_dag);
  return 1;
}

static int cmd_eval(void) {
  static TfheFft fft;
  static TfheKeys keys;
  static TfheShareSet shares;
  TfheDrbg drbg;
  uint8_t seed[TFHE_SEED_BYTES];
  uint64_t luts[T3_LUT_COUNT][TFHE_POLY_N];
  T3Dag *dag = NULL;
  T3Stats st;
  Diag diag;
  int32_t c_nodes[T3_AMOUNT_BLOCKS], r_nodes[T3_AMOUNT_BLOCKS], m_nodes[T3_AMOUNT_BLOCKS];
  uint32_t n_nodes, i, j, pbs_mask = 0u, pbs_mux = 0u;
  uint64_t *cts = NULL;
  uint64_t eval_ref = 0u, direct_m = 0u, share_m = 0u;
  Fe partials[T3_AMOUNT_BLOCKS][TFHE_SHARE_N];
  unsigned all5[TFHE_SHARE_N] = {1u, 2u, 3u, 4u, 5u};
  int rc = 1;

  diag_init(&diag);
  dag = t3_dag_build("mask", 10000u, 0u, &diag);
  if (dag == NULL) {
    fprintf(stderr, "FAIL sealworker eval: t3_dag_build(mask)\n");
    return 1;
  }
  t3_dag_stats(dag, &st);
  n_nodes = t3_dag_node_count(dag);
  if (st.nodes != 432u || st.pbs != 144u || st.pbs_depth != 7u || n_nodes != st.nodes) {
    fprintf(stderr, "FAIL sealworker eval: mask stats mismatch\n");
    t3_dag_free(dag);
    return 1;
  }
  if (!check_accessor_guards(dag, n_nodes)) {
    fprintf(stderr, "FAIL sealworker eval: accessor guard check\n");
    t3_dag_free(dag);
    return 1;
  }
  if (!t3_dag_mask_inputs(dag, c_nodes, r_nodes) || !t3_dag_mask_outputs(dag, m_nodes)) {
    fprintf(stderr, "FAIL sealworker eval: mask input/output accessors\n");
    t3_dag_free(dag);
    return 1;
  }
  if (!t3_dag_eval_mask(dag, FIX_C, FIX_R, &eval_ref) || eval_ref != (FIX_C + FIX_R)) {
    fprintf(stderr, "FAIL sealworker eval: t3_dag_eval_mask mismatch\n");
    t3_dag_free(dag);
    return 1;
  }

  memset(seed, 0, sizeof seed);
  seed[0] = 0x14u; seed[1] = 0xb2u; seed[2] = 0x01u;
  tfhe_drbg_init(&drbg, seed);
  tfhe_fft_init(&fft);
  if (!tfhe_keys_generate(&keys, &fft, &drbg)) {
    fprintf(stderr, "FAIL sealworker eval: tfhe_keys_generate\n");
    t3_dag_free(dag);
    return 1;
  }

  for (i = 0u; i < T3_LUT_COUNT; i++) {
    uint8_t tbl[TFHE_PLAIN];
    t3_lut_table((T3LutId)i, tbl);
    tfhe_lut(luts[i], tbl);
  }

  cts = (uint64_t *)calloc((size_t)n_nodes * (size_t)TFHE_BLOCK_WORDS, sizeof(uint64_t));
  if (cts == NULL) {
    fprintf(stderr, "FAIL sealworker eval: oom\n");
    goto cleanup;
  }

  for (i = 0u; i < T3_AMOUNT_BLOCKS; i++) {
    if (c_nodes[i] < 0 || (uint32_t)c_nodes[i] >= n_nodes ||
        r_nodes[i] < 0 || (uint32_t)r_nodes[i] >= n_nodes ||
        m_nodes[i] < 0 || (uint32_t)m_nodes[i] >= n_nodes) {
      fprintf(stderr, "FAIL sealworker eval: bad mask node id\n");
      goto cleanup;
    }
    tfhe_lwe_encrypt(cts + (size_t)c_nodes[i] * TFHE_BLOCK_WORDS, keys.glwe_key, TFHE_BIG_N,
                     tfhe_encode((unsigned)((FIX_C >> (2u * i)) & 3u)), TFHE_GLWE_NOISE, &drbg);
    tfhe_lwe_encrypt(cts + (size_t)r_nodes[i] * TFHE_BLOCK_WORDS, keys.glwe_key, TFHE_BIG_N,
                     tfhe_encode((unsigned)((FIX_R >> (2u * i)) & 3u)), TFHE_GLWE_NOISE, &drbg);
  }

  /* Walk every node of the mask DAG through the 7 read-only accessors. */
  for (i = 0u; i < n_nodes; i++) {
    uint64_t *dst = cts + (size_t)i * TFHE_BLOCK_WORDS;
    T3NodeOp op = t3_dag_node_op(dag, i);
    int32_t a = t3_dag_node_a(dag, i);
    int32_t b = t3_dag_node_b(dag, i);
    uint8_t imm = t3_dag_node_imm(dag, i);
    switch (op) {
      case T3_OP_TRIVIAL:
        memset(dst, 0, (size_t)TFHE_BLOCK_WORDS * sizeof(uint64_t));
        dst[TFHE_BIG_N] = tfhe_encode(imm);
        break;
      case T3_OP_IN:
        break;
      case T3_OP_ADD:
        if (a < 0 || (uint32_t)a >= i || b < 0 || (uint32_t)b >= i) {
          fprintf(stderr, "FAIL sealworker eval: bad ADD ref at node %u\n", i);
          goto cleanup;
        }
        memcpy(dst, cts + (size_t)a * TFHE_BLOCK_WORDS, (size_t)TFHE_BLOCK_WORDS * sizeof(uint64_t));
        tfhe_block_add(dst, cts + (size_t)b * TFHE_BLOCK_WORDS);
        break;
      case T3_OP_SCALE:
        if (a < 0 || (uint32_t)a >= i) {
          fprintf(stderr, "FAIL sealworker eval: bad SCALE ref at node %u\n", i);
          goto cleanup;
        }
        memcpy(dst, cts + (size_t)a * TFHE_BLOCK_WORDS, (size_t)TFHE_BLOCK_WORDS * sizeof(uint64_t));
        tfhe_block_scale(dst, (uint64_t)imm);
        break;
      case T3_OP_PBS:
        if (a < 0 || (uint32_t)a >= i || imm >= T3_LUT_COUNT) {
          fprintf(stderr, "FAIL sealworker eval: bad PBS ref at node %u\n", i);
          goto cleanup;
        }
        tfhe_pbs(&fft, dst, cts + (size_t)a * TFHE_BLOCK_WORDS, &keys, luts[imm]);
        pbs_mask++;
        break;
    }
  }

  for (i = 0u; i < T3_AMOUNT_BLOCKS; i++) {
    const uint64_t *ct = cts + (size_t)m_nodes[i] * TFHE_BLOCK_WORDS;
    unsigned blk = tfhe_decode(tfhe_lwe_phase(ct, keys.glwe_key, TFHE_BIG_N));
    if (blk >= 4u) {
      fprintf(stderr, "FAIL sealworker eval: block %u decoded %u\n", i, blk);
      goto cleanup;
    }
    direct_m |= ((uint64_t)blk) << (2u * i);
  }
  if (pbs_mask != st.pbs || direct_m != eval_ref || (direct_m - FIX_R) != FIX_C) {
    fprintf(stderr, "FAIL sealworker eval: mask mismatch pbs=%u/%u direct=%llu ref=%llu\n",
            pbs_mask, st.pbs, (unsigned long long)direct_m, (unsigned long long)eval_ref);
    goto cleanup;
  }

  /* (n=5, t=2) Shamir deal, 5x32 partials, commit verification, combine and tamper check. */
  tfhe_share_deal(&shares, keys.glwe_key, &drbg);
  for (i = 0u; i < T3_AMOUNT_BLOCKS; i++) {
    const uint64_t *ct = cts + (size_t)m_nodes[i] * TFHE_BLOCK_WORDS;
    uint64_t phase = 0u;
    unsigned blk;
    for (j = 0u; j < TFHE_SHARE_N; j++) {
      if (!tfhe_share_partial(&partials[i][j], j + 1u, shares.shares[j], ct, NULL) ||
          !tfhe_share_verify_partial(&partials[i][j], j + 1u, shares.shares[j],
                                     shares.commits[j], ct, NULL)) {
        fprintf(stderr, "FAIL sealworker eval: share partial %u/%u\n", i, j);
        goto cleanup;
      }
    }
    if (!tfhe_share_combine(&phase, ct[TFHE_BIG_N], partials[i], all5, TFHE_SHARE_N)) {
      fprintf(stderr, "FAIL sealworker eval: share combine block %u\n", i);
      goto cleanup;
    }
    blk = tfhe_decode(phase);
    if (blk >= 4u) {
      fprintf(stderr, "FAIL sealworker eval: share block %u decoded %u\n", i, blk);
      goto cleanup;
    }
    share_m |= ((uint64_t)blk) << (2u * i);
  }
  if (share_m != eval_ref) {
    fprintf(stderr, "FAIL sealworker eval: share_m mismatch\n");
    goto cleanup;
  }
  {
    Fe bad5[TFHE_SHARE_N], one;
    uint64_t dummy_phase = 0u;
    const uint64_t *ct0 = cts + (size_t)m_nodes[0] * TFHE_BLOCK_WORDS;
    memcpy(bad5, partials[0], sizeof bad5);
    fe_from_u64(&one, 1u);
    fe_add(&bad5[3], &bad5[3], &one, &BN254_FR);
    if (tfhe_share_combine(&dummy_phase, ct0[TFHE_BIG_N], bad5, all5, TFHE_SHARE_N)) {
      fprintf(stderr, "FAIL sealworker eval: tampered spare partial accepted\n");
      goto cleanup;
    }
  }

  /* 8-block mux64 sample (24 real PBS): 4 blocks sel=0 and 4 blocks sel=1. */
  {
    uint64_t c_sel[2][TFHE_BLOCK_WORDS];
    uint64_t c_old[TFHE_BLOCK_WORDS], c_new[TFHE_BLOCK_WORDS];
    uint64_t pair_b[TFHE_BLOCK_WORDS], v0[TFHE_BLOCK_WORDS], v1[TFHE_BLOCK_WORDS], out_b[TFHE_BLOCK_WORDS];
    tfhe_lwe_encrypt(c_sel[0], keys.glwe_key, TFHE_BIG_N, tfhe_encode(0u), TFHE_GLWE_NOISE, &drbg);
    tfhe_lwe_encrypt(c_sel[1], keys.glwe_key, TFHE_BIG_N, tfhe_encode(1u), TFHE_GLWE_NOISE, &drbg);
    for (i = 0u; i < 8u; i++) {
      unsigned old_v = i & 3u;
      unsigned new_v = 3u - (i & 3u);
      unsigned sel_v = (i >= 4u) ? 1u : 0u;
      unsigned want_v = sel_v ? new_v : old_v;
      tfhe_lwe_encrypt(c_old, keys.glwe_key, TFHE_BIG_N, tfhe_encode(old_v), TFHE_GLWE_NOISE, &drbg);
      tfhe_lwe_encrypt(c_new, keys.glwe_key, TFHE_BIG_N, tfhe_encode(new_v), TFHE_GLWE_NOISE, &drbg);
      memcpy(pair_b, c_sel[sel_v], sizeof pair_b);
      tfhe_block_scale(pair_b, 4u);
      tfhe_block_add(pair_b, c_old);
      tfhe_pbs(&fft, v0, pair_b, &keys, luts[T3_LUT_IF_SEL0]);
      pbs_mux++;
      memcpy(pair_b, c_sel[sel_v], sizeof pair_b);
      tfhe_block_scale(pair_b, 4u);
      tfhe_block_add(pair_b, c_new);
      tfhe_pbs(&fft, v1, pair_b, &keys, luts[T3_LUT_IF_SEL1]);
      pbs_mux++;
      tfhe_block_add(v0, v1);
      tfhe_pbs(&fft, out_b, v0, &keys, luts[T3_LUT_MSG]);
      pbs_mux++;
      if (tfhe_decode(tfhe_lwe_phase(out_b, keys.glwe_key, TFHE_BIG_N)) != want_v) {
        fprintf(stderr, "FAIL sealworker eval: mux64 block %u mismatch\n", i);
        goto cleanup;
      }
    }
  }
  if (pbs_mux != 24u) {
    fprintf(stderr, "FAIL sealworker eval: mux64 pbs=%u want 24\n", pbs_mux);
    goto cleanup;
  }

  printf("sealworker eval: mask %u nodes, %u real PBS, mux64 %u real PBS, shares 5x32 ok, m=%llu ok\n",
         n_nodes, pbs_mask, pbs_mux, (unsigned long long)direct_m);
  if (fflush(stdout) == 0 && !ferror(stdout)) rc = 0;

cleanup:
  free(cts);
  tfhe_keys_release(&keys);
  t3_dag_free(dag);
  return rc;
}

/* =========================================================================
   4. Subcommand `gen-batch IN WANT`: unit parity + 32-block mask batch
   ========================================================================= */

static int cmd_gen_batch(const char *in_path, const char *want_path) {
  static TfheShareSet shares;
  PoseidonParams pp;
  TfheDrbg drbg;
  uint8_t seed[TFHE_SEED_BYTES];
  uint64_t glwe_key[TFHE_POLY_N];
  uint64_t ct[TFHE_BLOCK_WORDS];
  uint64_t *mask_cts = NULL;
  T3Dag *dag = NULL;
  Diag diag;
  Fe partials[TFHE_SHARE_N], bad_p, noncanon, one;
  Fe hid, idx, cm, w_ok, w_bad;
  Fe msg, msg0;
  G1 pks[5], rs[5];
  Fe ss[5], bad_s;
  uint64_t phase = 0u, body, m_val = 0u;
  unsigned sub3[3] = {1u, 3u, 5u};
  unsigned all5[TFHE_SHARE_N] = {1u, 2u, 3u, 4u, 5u};
  uint32_t i, j;
  FILE *fin = NULL, *fwant = NULL;
  int rc = 1;

  poseidon_params(&pp, &BN254_FR);
  memset(seed, 0, sizeof seed);
  seed[0] = 0x51u; seed[1] = 0x4bu; seed[2] = 0x02u;
  tfhe_drbg_init(&drbg, seed);
  for (i = 0u; i < TFHE_POLY_N; i++) glwe_key[i] = tfhe_drbg_bytes(&drbg, 1u) & 1u;
  tfhe_share_deal(&shares, glwe_key, &drbg);

  tfhe_lwe_encrypt(ct, glwe_key, TFHE_BIG_N, tfhe_encode(11u), TFHE_GLWE_NOISE, &drbg);
  body = ct[TFHE_BIG_N];
  for (i = 0u; i < TFHE_SHARE_N; i++) {
    if (!tfhe_share_partial(&partials[i], i + 1u, shares.shares[i], ct, NULL)) goto cleanup;
  }
  {
    Fe sp[3];
    sp[0] = partials[0]; sp[1] = partials[2]; sp[2] = partials[4];
    if (!tfhe_share_combine(&phase, body, sp, sub3, 3u) || tfhe_decode(phase) != 11u) goto cleanup;
  }

  fe_from_u64(&hid, FIX_HID);
  fe_from_u64(&idx, 3u);
  fe_from_u64(&cm, 99999u);
  sh_stub_witness(&w_ok, &hid, &idx, &cm);
  fe_from_u64(&one, 1u);
  fe_add(&w_bad, &w_ok, &one, &BN254_FR);
  for (i = 0u; i < 8u; i++) noncanon.w[i] = BN254_FR.w[i];

  seal_msg_c(&pp, &msg, FIX_RUN, FIX_AT, FIX_PS_DM, FIX_PS_TK, FIX_HT, FIX_AM,
             FIX_TO, FIX_NF, FIX_PD_DM, FIX_PD_TK, FIX_FL, FIX_OK, FIX_C);
  seal_msg_c(&pp, &msg0, FIX_RUN, FIX_AT, FIX_PS_DM, FIX_PS_TK, FIX_HT, FIX_AM,
             FIX_TO, FIX_NF, FIX_PD_DM, FIX_PD_TK, FIX_FL, 0u, 0u);
  for (i = 0u; i < 5u; i++) sc_sign(&pp, &pks[i], &rs[i], &ss[i], (uint64_t)(i + 1u), &msg);
  fe_add(&bad_s, &ss[0], &one, &BN254_FR);

  diag_init(&diag);
  dag = t3_dag_build("mask", 10000u, 0u, &diag);
  if (dag == NULL || !t3_dag_eval_mask(dag, FIX_C, FIX_R, &m_val) || m_val != (FIX_C + FIX_R)) {
    fprintf(stderr, "FAIL sealworker gen-batch: t3_dag_eval_mask\n");
    goto cleanup;
  }
  mask_cts = (uint64_t *)calloc((size_t)T3_AMOUNT_BLOCKS * (size_t)TFHE_BLOCK_WORDS, sizeof(uint64_t));
  if (mask_cts == NULL) {
    fprintf(stderr, "FAIL sealworker gen-batch: oom\n");
    goto cleanup;
  }
  for (i = 0u; i < T3_AMOUNT_BLOCKS; i++) {
    tfhe_lwe_encrypt(mask_cts + (size_t)i * TFHE_BLOCK_WORDS, glwe_key, TFHE_BIG_N,
                     tfhe_encode((unsigned)((m_val >> (2u * i)) & 3u)), TFHE_GLWE_NOISE, &drbg);
  }

  fin = fopen(in_path, "w");
  fwant = fopen(want_path, "w");
  if (fin == NULL || fwant == NULL) {
    fprintf(stderr, "FAIL sealworker gen-batch: cannot open output files\n");
    goto cleanup;
  }

  /* 1. sealShareW: accept, wrong witness, non-canonical input. */
  fprintf(fin, "sealShareW");
  fprint_fe_sp(fin, &hid); fprint_fe_sp(fin, &idx); fprint_fe_sp(fin, &cm); fprint_fe_sp(fin, &w_ok);
  fprintf(fin, " out:2\n");
  fprintf(fwant, "0 0 1\n");
  fprintf(fin, "sealShareW");
  fprint_fe_sp(fin, &hid); fprint_fe_sp(fin, &idx); fprint_fe_sp(fin, &cm); fprint_fe_sp(fin, &w_bad);
  fprintf(fin, " out:2\n");
  fprintf(fwant, "0 0 0\n");
  fprintf(fin, "sealShareW");
  fprint_fe_sp(fin, &noncanon); fprint_fe_sp(fin, &idx); fprint_fe_sp(fin, &cm); fprint_fe_sp(fin, &w_ok);
  fprintf(fin, " out:2\n");
  fprintf(fwant, "0 0 0\n");

  /* 2. sealCombineW: subsets (1,3,5), (5,2,4), negative-secret carry branch,
     x=0, x=6, dup x, noncanon, padding bit >= 16. */
  write_combine_row(fin, &partials[0], &partials[2], &partials[4], 1u, 3u, 5u, body);
  fprintf(fwant, "0 0 11\n");
  write_combine_row(fin, &partials[4], &partials[1], &partials[3], 5u, 2u, 4u, body);
  fprintf(fwant, "0 0 11\n");
  {
    /* Negative secret sec = -5 (mod r) with bLo = 0xfffffffb so bLo + 5 carries. */
    Fe c0, c1, c2, neg5, py[3];
    uint64_t neg_body = tfhe_encode(7u) - 5u;
    fe_from_u64(&neg5, 5u);
    fe_neg(&c0, &neg5, &BN254_FR);
    fe_from_u64(&c1, 17u);
    fe_from_u64(&c2, 29u);
    for (i = 0u; i < 3u; i++) {
      Fe x, x2, t1, t2;
      fe_from_u64(&x, (uint64_t)(i + 1u));
      fe_mul(&x2, &x, &x, &BN254_FR);
      fe_mul(&t1, &c1, &x, &BN254_FR);
      fe_mul(&t2, &c2, &x2, &BN254_FR);
      fe_add(&py[i], &c0, &t1, &BN254_FR);
      fe_add(&py[i], &py[i], &t2, &BN254_FR);
    }
    write_combine_row(fin, &py[0], &py[1], &py[2], 1u, 2u, 3u, neg_body);
    fprintf(fwant, "0 0 7\n");
  }
  write_combine_row(fin, &partials[0], &partials[2], &partials[4], 0u, 3u, 5u, body);
  fprintf(fwant, "0 1 1\n");
  write_combine_row(fin, &partials[0], &partials[2], &partials[4], 1u, 3u, 6u, body);
  fprintf(fwant, "0 1 1\n");
  write_combine_row(fin, &partials[0], &partials[0], &partials[4], 1u, 1u, 5u, body);
  fprintf(fwant, "0 1 1\n");
  write_combine_row(fin, &noncanon, &partials[2], &partials[4], 1u, 3u, 5u, body);
  fprintf(fwant, "0 1 1\n");
  write_combine_row(fin, &partials[0], &partials[2], &partials[4], 1u, 3u, 5u, body ^ ((uint64_t)1u << 63));
  fprintf(fwant, "0 1 1\n");

  /* 3. sealPolyW: spare 4 ok, spare 5 ok, bad partial, dup x, noncanon. */
  write_poly_row(fin, &partials[0], &partials[1], &partials[2], &partials[3], 1u, 2u, 3u, 4u);
  fprintf(fwant, "0 0 1\n");
  write_poly_row(fin, &partials[0], &partials[1], &partials[2], &partials[4], 1u, 2u, 3u, 5u);
  fprintf(fwant, "0 0 1\n");
  fe_add(&bad_p, &partials[3], &one, &BN254_FR);
  write_poly_row(fin, &partials[0], &partials[1], &partials[2], &bad_p, 1u, 2u, 3u, 4u);
  fprintf(fwant, "0 0 0\n");
  write_poly_row(fin, &partials[0], &partials[1], &partials[2], &partials[2], 1u, 2u, 3u, 3u);
  fprintf(fwant, "0 0 0\n");
  write_poly_row(fin, &partials[0], &partials[1], &partials[2], &noncanon, 1u, 2u, 3u, 4u);
  fprintf(fwant, "0 0 0\n");

  /* 4. sealPackW: 64-bit pattern and invalid block >= 4. */
  {
    uint64_t v = 0x0123456789abcdefULL;
    fprintf(fin, "sealPackW");
    for (i = 0u; i < T3_AMOUNT_BLOCKS; i++) fprintf(fin, " %u", (unsigned)((v >> (2u * i)) & 3u));
    fprintf(fin, " out:2\n");
    fprintf(fwant, "0 0 %llu\n", (unsigned long long)v);
    fprintf(fin, "sealPackW 4");
    for (i = 1u; i < T3_AMOUNT_BLOCKS; i++) fprintf(fin, " 0");
    fprintf(fin, " out:2\n");
    fprintf(fwant, "0 1 1\n");
  }

  /* 5. sealFlowW: accept+wrap, ok=0 zeroing, bad src pool, bad dst pool, stale due, bad ok=2. */
  {
    uint64_t rsh[SEAL_MAX_N];
    split_r_shares(rsh, 5u, FIX_R);
    fprintf(fin, "sealFlowW 1 2 3 4 1 2 3 4 100 15 20 1 %llu %llu %llu %llu %llu %llu out:7\n",
            (unsigned long long)m_val, (unsigned long long)rsh[0], (unsigned long long)rsh[1],
            (unsigned long long)rsh[2], (unsigned long long)rsh[3], (unsigned long long)rsh[4]);
    fprintf(fwant, "0 0 1 2 100 3 4 85\n");
    fprintf(fin, "sealFlowW 1 2 3 4 1 2 3 4 100 15 20 0 %llu %llu %llu %llu %llu %llu out:7\n",
            (unsigned long long)m_val, (unsigned long long)rsh[0], (unsigned long long)rsh[1],
            (unsigned long long)rsh[2], (unsigned long long)rsh[3], (unsigned long long)rsh[4]);
    fprintf(fwant, "0 0 1 2 0 3 4 0\n");
    fprintf(fin, "sealFlowW 9 2 3 4 1 2 3 4 100 15 20 1 %llu 0 0 0 0 0 out:7\n", (unsigned long long)m_val);
    fprintf(fwant, "0 1 1 0 0 0 0 0\n");
    fprintf(fin, "sealFlowW 1 2 3 9 1 2 3 4 100 15 20 1 %llu 0 0 0 0 0 out:7\n", (unsigned long long)m_val);
    fprintf(fwant, "0 1 1 0 0 0 0 0\n");
    fprintf(fin, "sealFlowW 1 2 3 4 1 2 3 4 100 20 20 1 %llu 0 0 0 0 0 out:7\n", (unsigned long long)m_val);
    fprintf(fwant, "0 1 5 0 0 0 0 0\n");
    fprintf(fin, "sealFlowW 1 2 3 4 1 2 3 4 100 15 20 2 %llu 0 0 0 0 0 out:7\n", (unsigned long long)m_val);
    fprintf(fwant, "0 1 1 0 0 0 0 0\n");
  }

  /* 6. sealMsgW: accept ok=1 out=85, accept ok=0 out=0, refuse ok=0 out=1, refuse ok=2. */
  fprintf(fin, "sealMsgW 1 15 1 2 10 100 7 9 3 4 50 1 85 out:9\n");
  fprintf(fwant, "0 0"); fprint_fe_sp(fwant, &msg); fputc('\n', fwant);
  fprintf(fin, "sealMsgW 1 15 1 2 10 100 7 9 3 4 50 0 0 out:9\n");
  fprintf(fwant, "0 0"); fprint_fe_sp(fwant, &msg0); fputc('\n', fwant);
  fprintf(fin, "sealMsgW 1 15 1 2 10 100 7 9 3 4 50 0 1 out:9\n");
  fprintf(fwant, "0 1 1 0 0 0 0 0 0 0\n");
  fprintf(fin, "sealMsgW 1 15 1 2 10 100 7 9 3 4 50 2 85 out:9\n");
  fprintf(fwant, "0 1 1 0 0 0 0 0 0 0\n");

  /* 7. sealSigW: valid sig, bad s, noncanon msg. */
  write_sig_row(fin, &pks[0], &rs[0], &ss[0], &msg);
  fprintf(fwant, "0 0 1\n");
  write_sig_row(fin, &pks[0], &rs[0], &bad_s, &msg);
  fprintf(fwant, "0 0 0\n");
  write_sig_row(fin, &pks[0], &rs[0], &ss[0], &noncanon);
  fprintf(fwant, "0 0 0\n");

  /* 8. sealCertW replay rows: accept t=2, refuse 1 sig, refuse t=1,
     refuse dup signer, refuse wrong ok, refuse wrong out. */
  write_cert_row(fin, 2u, 1u, FIX_C, pks, 2u, pks, rs, ss);
  fprintf(fwant, "0 0 1\n");
  write_cert_row(fin, 2u, 1u, FIX_C, pks, 1u, pks, rs, ss);
  fprintf(fwant, "0 0 0\n");
  write_cert_row(fin, 1u, 1u, FIX_C, pks, 1u, pks, rs, ss);
  fprintf(fwant, "0 0 0\n");
  {
    G1 dup_pk[2], dup_r[2];
    Fe dup_s[2];
    dup_pk[0] = pks[0]; dup_pk[1] = pks[0];
    dup_r[0] = rs[0]; dup_r[1] = rs[0];
    dup_s[0] = ss[0]; dup_s[1] = ss[0];
    write_cert_row(fin, 2u, 1u, FIX_C, pks, 2u, dup_pk, dup_r, dup_s);
    fprintf(fwant, "0 0 0\n");
  }
  write_cert_row(fin, 2u, 0u, 0u, pks, 2u, pks, rs, ss);
  fprintf(fwant, "0 0 0\n");
  write_cert_row(fin, 2u, 1u, FIX_C + 1u, pks, 2u, pks, rs, ss);
  fprintf(fwant, "0 0 0\n");

  /* 9. 32-block mask combine + spare poly + pack batch (97 rows). */
  for (i = 0u; i < T3_AMOUNT_BLOCKS; i++) {
    const uint64_t *mct = mask_cts + (size_t)i * TFHE_BLOCK_WORDS;
    Fe bp[TFHE_SHARE_N];
    uint64_t bphase = 0u;
    unsigned blk = (unsigned)((m_val >> (2u * i)) & 3u);
    for (j = 0u; j < TFHE_SHARE_N; j++) {
      if (!tfhe_share_partial(&bp[j], j + 1u, shares.shares[j], mct, NULL)) goto cleanup;
    }
    if (!tfhe_share_combine(&bphase, mct[TFHE_BIG_N], bp, all5, TFHE_SHARE_N) ||
        tfhe_decode(bphase) != blk) {
      fprintf(stderr, "FAIL sealworker gen-batch: mask block %u combine\n", i);
      goto cleanup;
    }
    write_combine_row(fin, &bp[0], &bp[1], &bp[2], 1u, 2u, 3u, mct[TFHE_BIG_N]);
    fprintf(fwant, "0 0 %u\n", blk);
    write_poly_row(fin, &bp[0], &bp[1], &bp[2], &bp[3], 1u, 2u, 3u, 4u);
    fprintf(fwant, "0 0 1\n");
    write_poly_row(fin, &bp[0], &bp[1], &bp[2], &bp[4], 1u, 2u, 3u, 5u);
    fprintf(fwant, "0 0 1\n");
  }
  fprintf(fin, "sealPackW");
  for (i = 0u; i < T3_AMOUNT_BLOCKS; i++) fprintf(fin, " %u", (unsigned)((m_val >> (2u * i)) & 3u));
  fprintf(fin, " out:2\n");
  fprintf(fwant, "0 0 %llu\n", (unsigned long long)m_val);

  if (!ferror(fin) && !ferror(fwant)) rc = 0;

cleanup:
  if (fin != NULL && fclose(fin) != 0) rc = 1;
  if (fwant != NULL && fclose(fwant) != 0) rc = 1;
  free(mask_cts);
  if (dag != NULL) t3_dag_free(dag);
  return rc;
}

/* =========================================================================
   5. Subcommand `plan N I|want [FAULT]`: 2-round `pontoond member` plans
   ========================================================================= */

typedef struct {
  uint32_t r_dig_own, r_dig_rx, r_hid, r_idx, r_cm, r_w, r_rshare;
  uint32_t r_parts, r_r1_tx, r_blocks, r_m, r_flow, r_msg, r_cert, r_r2_tx, r_out;
  uint32_t total;
} PlanLayout;

static void plan_layout_init(PlanLayout *L, uint32_t n) {
  uint32_t r = 0u;
  L->r_dig_own = r; r += 4u;
  L->r_dig_rx = r; r += n * 4u;
  L->r_hid = r; r += 8u;
  L->r_idx = r; r += n * 8u;
  L->r_cm = r; r += n * 8u;
  L->r_w = r; r += n * 8u;
  L->r_rshare = r; r += SEAL_MAX_N;
  L->r_parts = r; r += n * T3_AMOUNT_BLOCKS * 8u;
  L->r_r1_tx = r; r += SEAL_R1_WORDS;
  L->r_blocks = r; r += T3_AMOUNT_BLOCKS;
  L->r_m = r; r += 1u;
  L->r_flow = r; r += 7u;
  L->r_msg = r; r += 9u;
  L->r_cert = r; r += n * SEAL_CERT_WORDS;
  L->r_r2_tx = r; r += SEAL_R2_WORDS;
  L->r_out = r; r += 8u;
  L->total = r;
}

static uint32_t part_reg(const PlanLayout *L, uint32_t party, uint32_t blk) {
  return L->r_parts + (party * T3_AMOUNT_BLOCKS + blk) * 8u;
}

static void emit_r1_recv_store(FILE *f, const PlanLayout *L, uint32_t peer) {
  fprintf(f, "recv %u 1 %u\n", peer, (unsigned)SEAL_R1_WORDS);
  fprintf(f, "copy %u i:0 4\n", L->r_dig_rx + 4u * peer);
  fprintf(f, "copy %u i:4 8\n", L->r_w + 8u * peer);
  fprintf(f, "copy %u i:12 1\n", L->r_rshare + peer);
  fprintf(f, "copy %u i:13 %u\n", part_reg(L, peer, 0u), T3_AMOUNT_BLOCKS * 8u);
}

static void emit_r1_check_peer(FILE *f, const PlanLayout *L, uint32_t peer) {
  fprintf(f, "eq %u %u 4\n", L->r_dig_own, L->r_dig_rx + 4u * peer);
  fprintf(f, "call sealShareW %u 2 r:%u+8 r:%u+8 r:%u+8 r:%u+8\n",
          L->r_out, L->r_hid, L->r_idx + 8u * peer, L->r_cm + 8u * peer, L->r_w + 8u * peer);
  fprintf(f, "check %u 0\n", L->r_out);
  fprintf(f, "check %u 1\n", L->r_out + 1u);
}

static void emit_r1_recv_peer(FILE *f, const PlanLayout *L, uint32_t peer) {
  emit_r1_recv_store(f, L, peer);
  emit_r1_check_peer(f, L, peer);
}

static void emit_r1_local_checks(FILE *f, const PlanLayout *L, uint32_t n, uint32_t me,
                                 const uint64_t bodies[T3_AMOUNT_BLOCKS]) {
  uint32_t b;
  fprintf(f, "call sealShareW %u 2 r:%u+8 r:%u+8 r:%u+8 r:%u+8\n",
          L->r_out, L->r_hid, L->r_idx + 8u * me, L->r_cm + 8u * me, L->r_w + 8u * me);
  fprintf(f, "check %u 0\n", L->r_out);
  fprintf(f, "check %u 1\n", L->r_out + 1u);

  for (b = 0u; b < T3_AMOUNT_BLOCKS; b++) {
    uint32_t p0 = part_reg(L, 0u, b);
    uint32_t p1 = part_reg(L, 1u, b);
    uint32_t p2 = part_reg(L, 2u, b);
    uint32_t sp;
    for (sp = 3u; sp < n; sp++) {
      fprintf(f, "call sealPolyW %u 2 r:%u+8 r:%u+8 r:%u+8 r:%u+8 c:1 c:2 c:3 c:%u\n",
              L->r_out, p0, p1, p2, part_reg(L, sp, b), sp + 1u);
      fprintf(f, "check %u 0\n", L->r_out);
      fprintf(f, "check %u 1\n", L->r_out + 1u);
    }
    fprintf(f, "call sealCombineW %u 2 r:%u+8 r:%u+8 r:%u+8 c:1 c:2 c:3 c:%u c:%u\n",
            L->r_out, p0, p1, p2,
            (unsigned)(bodies[b] & 0xffffffffu), (unsigned)(bodies[b] >> 32));
    fprintf(f, "check %u 0\n", L->r_out);
    fprintf(f, "copy %u r:%u 1\n", L->r_blocks + b, L->r_out + 1u);
  }

  fprintf(f, "call sealPackW %u 2 r:%u+%u\n", L->r_out, L->r_blocks, T3_AMOUNT_BLOCKS);
  fprintf(f, "check %u 0\n", L->r_out);
  fprintf(f, "copy %u r:%u 1\n", L->r_m, L->r_out + 1u);

  fprintf(f, "call sealFlowW %u 7 c:%llu c:%llu c:%llu c:%llu c:%llu c:%llu c:%llu c:%llu "
             "c:%llu c:%llu c:%llu c:%llu r:%u r:%u+5\n",
          L->r_flow,
          (unsigned long long)FIX_PS_DM, (unsigned long long)FIX_PS_TK,
          (unsigned long long)FIX_PD_DM, (unsigned long long)FIX_PD_TK,
          (unsigned long long)FIX_PS_DM, (unsigned long long)FIX_PS_TK,
          (unsigned long long)FIX_PD_DM, (unsigned long long)FIX_PD_TK,
          (unsigned long long)FIX_AM, (unsigned long long)FIX_AT,
          (unsigned long long)FIX_DUE, (unsigned long long)FIX_OK,
          L->r_m, L->r_rshare);
  fprintf(f, "check %u 0\n", L->r_flow);
}

static void emit_r2_recv_store(FILE *f, const PlanLayout *L, uint32_t peer) {
  uint32_t cbase = L->r_cert + SEAL_CERT_WORDS * peer;
  fprintf(f, "recv %u 2 %u\n", peer, (unsigned)SEAL_R2_WORDS);
  fprintf(f, "copy %u i:0 %u\n", cbase + 16u, (unsigned)SEAL_R2_WORDS);
}

static void emit_r2_check_peer(FILE *f, const PlanLayout *L, uint32_t peer) {
  uint32_t cbase = L->r_cert + SEAL_CERT_WORDS * peer;
  fprintf(f, "call sealSigW %u 2 r:%u+16 r:%u+16 r:%u+8 r:%u+8\n",
          L->r_out, cbase, cbase + 16u, cbase + 32u, L->r_msg + 1u);
  fprintf(f, "check %u 0\n", L->r_out);
  fprintf(f, "check %u 1\n", L->r_out + 1u);
}

static void emit_r2_recv_peer(FILE *f, const PlanLayout *L, uint32_t peer) {
  emit_r2_recv_store(f, L, peer);
  emit_r2_check_peer(f, L, peer);
}

static int cmd_plan(int argc, char **argv) {
  static TfheShareSet shares;
  PoseidonParams pp;
  TfheDrbg drbg;
  uint8_t seed[TFHE_SEED_BYTES];
  uint64_t glwe_key[TFHE_POLY_N];
  uint64_t *cts = NULL;
  uint64_t bodies[T3_AMOUNT_BLOCKS];
  uint64_t ct_dig[4], r_shares[SEAL_MAX_N], m_val = 0u;
  Fe partials[SEAL_MAX_N][T3_AMOUNT_BLOCKS];
  Fe hid, idxs[SEAL_MAX_N], cms[SEAL_MAX_N], ws[SEAL_MAX_N], msg;
  G1 pks[SEAL_MAX_N], rs[SEAL_MAX_N];
  Fe ss[SEAL_MAX_N];
  unsigned sub[SEAL_MAX_N];
  T3Dag *dag = NULL;
  Diag diag;
  PlanLayout L;
  uint32_t n = 0u, me = 0u, j, b, a;
  int want_only = 0;
  SealFault fault = SEAL_FAULT_NONE;
  FILE *f = stdout;
  int rc = 1;

  if (argc < 4 || argc > 5) {
    fprintf(stderr, "usage: %s plan N I|want [none|bad-partial|bad-digest|bad-sig]\n", argv[0]);
    return 2;
  }
  if (!parse_u32_arg(argv[2], &n) || n < SEAL_MIN_N || n > SEAL_MAX_N) {
    fprintf(stderr, "FAIL sealworker plan: bad N='%s' (want 3..5)\n", argv[2]);
    return 2;
  }
  if (strcmp(argv[3], "want") == 0) {
    want_only = 1;
  } else if (!parse_u32_arg(argv[3], &me) || me >= n) {
    fprintf(stderr, "FAIL sealworker plan: bad I='%s'\n", argv[3]);
    return 2;
  }
  if (argc == 5) {
    if (strcmp(argv[4], "none") == 0) fault = SEAL_FAULT_NONE;
    else if (strcmp(argv[4], "bad-partial") == 0) fault = SEAL_FAULT_BAD_PARTIAL;
    else if (strcmp(argv[4], "bad-digest") == 0) fault = SEAL_FAULT_BAD_DIGEST;
    else if (strcmp(argv[4], "bad-sig") == 0) fault = SEAL_FAULT_BAD_SIG;
    else {
      fprintf(stderr, "FAIL sealworker plan: bad fault '%s'\n", argv[4]);
      return 2;
    }
  }
  if (fault != SEAL_FAULT_NONE && (want_only || me != 1u)) {
    fprintf(stderr, "FAIL sealworker plan: fault '%s' requires I=1\n", argv[4]);
    return 2;
  }

  diag_init(&diag);
  dag = t3_dag_build("mask", 10000u, 0u, &diag);
  if (dag == NULL || !t3_dag_eval_mask(dag, FIX_C, FIX_R, &m_val) || m_val != (FIX_C + FIX_R)) {
    fprintf(stderr, "FAIL sealworker plan: t3_dag_eval_mask\n");
    goto cleanup;
  }
  t3_dag_free(dag);
  dag = NULL;

  poseidon_params(&pp, &BN254_FR);
  memset(seed, 0, sizeof seed);
  seed[0] = 0x51u; seed[1] = 0x4bu; seed[2] = 0x10u; seed[3] = (uint8_t)n;
  tfhe_drbg_init(&drbg, seed);
  for (j = 0u; j < TFHE_POLY_N; j++) glwe_key[j] = tfhe_drbg_bytes(&drbg, 1u) & 1u;
  tfhe_share_deal(&shares, glwe_key, &drbg);

  cts = (uint64_t *)calloc((size_t)T3_AMOUNT_BLOCKS * (size_t)TFHE_BLOCK_WORDS, sizeof(uint64_t));
  if (cts == NULL) {
    fprintf(stderr, "FAIL sealworker plan: oom\n");
    goto cleanup;
  }
  for (b = 0u; b < T3_AMOUNT_BLOCKS; b++) {
    uint64_t *ct = cts + (size_t)b * TFHE_BLOCK_WORDS;
    tfhe_lwe_encrypt(ct, glwe_key, TFHE_BIG_N,
                     tfhe_encode((unsigned)((m_val >> (2u * b)) & 3u)), TFHE_GLWE_NOISE, &drbg);
    bodies[b] = ct[TFHE_BIG_N];
  }
  if (!digest_cts_32(ct_dig, cts)) {
    fprintf(stderr, "FAIL sealworker plan: oom digest\n");
    goto cleanup;
  }

  for (j = 0u; j < n; j++) sub[j] = j + 1u;
  for (b = 0u; b < T3_AMOUNT_BLOCKS; b++) {
    const uint64_t *ct = cts + (size_t)b * TFHE_BLOCK_WORDS;
    Fe bp[SEAL_MAX_N];
    uint64_t phase = 0u;
    for (j = 0u; j < n; j++) {
      if (!tfhe_share_partial(&partials[j][b], j + 1u, shares.shares[j], ct, NULL)) goto cleanup;
      bp[j] = partials[j][b];
    }
    if (!tfhe_share_combine(&phase, bodies[b], bp, sub, n) ||
        tfhe_decode(phase) != (unsigned)((m_val >> (2u * b)) & 3u)) {
      fprintf(stderr, "FAIL sealworker plan: combine self-check block %u\n", b);
      goto cleanup;
    }
  }

  fe_from_u64(&hid, FIX_HID);
  for (j = 0u; j < n; j++) {
    fe_from_u64(&idxs[j], (uint64_t)(j + 1u));
    fe_from_commit(&cms[j], shares.commits[j]);
    sh_stub_witness(&ws[j], &hid, &idxs[j], &cms[j]);
  }
  split_r_shares(r_shares, n, FIX_R);
  seal_msg_c(&pp, &msg, FIX_RUN, FIX_AT, FIX_PS_DM, FIX_PS_TK, FIX_HT, FIX_AM,
             FIX_TO, FIX_NF, FIX_PD_DM, FIX_PD_TK, FIX_FL, FIX_OK, FIX_C);
  for (j = 0u; j < n; j++) sc_sign(&pp, &pks[j], &rs[j], &ss[j], (uint64_t)(j + 1u), &msg);

  if (want_only) {
    fprintf(f, "out %llu %llu %llu %llu %llu %llu %llu",
            (unsigned long long)m_val,
            (unsigned long long)FIX_PS_DM, (unsigned long long)FIX_PS_TK,
            (unsigned long long)FIX_AM,
            (unsigned long long)FIX_PD_DM, (unsigned long long)FIX_PD_TK,
            (unsigned long long)FIX_C);
    fprint_fe_sp(f, &msg);
    for (j = 0u; j < n; j++) {
      fprint_fe_sp(f, &pks[j].x);
      fprint_fe_sp(f, &pks[j].y);
      fprint_fe_sp(f, &rs[j].x);
      fprint_fe_sp(f, &rs[j].y);
      fprint_fe_sp(f, &ss[j]);
    }
    fputc('\n', f);
    if (fflush(f) == 0 && !ferror(f)) rc = 0;
    goto cleanup;
  }

  plan_layout_init(&L, n);
  fprintf(f, "plan 1 %u\n", L.total);

  /* Public inputs shared by every member. */
  fprintf(f, "set %u %llu %llu %llu %llu\n", L.r_dig_own,
          (unsigned long long)ct_dig[0], (unsigned long long)ct_dig[1],
          (unsigned long long)ct_dig[2], (unsigned long long)ct_dig[3]);
  emit_set_fe(f, L.r_hid, &hid);
  for (j = 0u; j < n; j++) {
    emit_set_fe(f, L.r_idx + 8u * j, &idxs[j]);
    emit_set_fe(f, L.r_cm + 8u * j, &cms[j]);
    emit_set_g1(f, L.r_cert + SEAL_CERT_WORDS * j, &pks[j]);
  }

  /* Private inputs known only to member `me` before round 1. */
  emit_set_fe(f, L.r_w + 8u * me, &ws[me]);
  fprintf(f, "set %u %llu\n", L.r_rshare + me, (unsigned long long)r_shares[me]);
  for (b = 0u; b < T3_AMOUNT_BLOCKS; b++) {
    emit_set_fe(f, part_reg(&L, me, b), &partials[me][b]);
  }
  emit_set_g1(f, L.r_cert + SEAL_CERT_WORDS * me + 16u, &rs[me]);
  emit_set_fe(f, L.r_cert + SEAL_CERT_WORDS * me + 32u, &ss[me]);

  /* Assemble round 1 TX buffer (with optional fault injected on TX only). */
  fprintf(f, "copy %u r:%u 4\n", L.r_r1_tx, L.r_dig_own);
  fprintf(f, "copy %u r:%u 8\n", L.r_r1_tx + 4u, L.r_w + 8u * me);
  fprintf(f, "copy %u r:%u 1\n", L.r_r1_tx + 12u, L.r_rshare + me);
  fprintf(f, "copy %u r:%u %u\n", L.r_r1_tx + 13u, part_reg(&L, me, 0u), T3_AMOUNT_BLOCKS * 8u);
  if (fault == SEAL_FAULT_BAD_DIGEST) {
    fprintf(f, "set %u %llu\n", L.r_r1_tx, (unsigned long long)(ct_dig[0] ^ 1ULL));
  } else if (fault == SEAL_FAULT_BAD_PARTIAL) {
    /* Subtract 2^63 mod r from party 1's block-0 partial: breaks sealPolyW for n>=4
       and flips phase bit 63 (+16 >= 16) in sealCombineW for n=3. */
    Fe delta, bad_p;
    fe_from_u64(&delta, (uint64_t)1u << 63);
    fe_sub(&bad_p, &partials[me][0], &delta, &BN254_FR);
    emit_set_fe(f, L.r_r1_tx + 13u, &bad_p);
  }

  /* Round 1a: parties 1..n-1 send to party 0; party 0 drains all round 1 frames
     before checking so every peer is blocked in recv and gets clean FK_ABORT on fault. */
  for (j = 1u; j < n; j++) {
    if (me == j) fprintf(f, "send 0 1 r:%u+%u\n", L.r_r1_tx, (unsigned)SEAL_R1_WORDS);
    else if (me == 0u) emit_r1_recv_store(f, &L, j);
  }
  if (me == 0u) {
    for (j = 1u; j < n; j++) emit_r1_check_peer(f, &L, j);
    emit_r1_local_checks(f, &L, n, me, bodies);
  }

  /* Round 1b: party 0 sends to 1..n-1. */
  for (j = 1u; j < n; j++) {
    if (me == 0u) fprintf(f, "send %u 1 r:%u+%u\n", j, L.r_r1_tx, (unsigned)SEAL_R1_WORDS);
    else if (me == j) emit_r1_recv_peer(f, &L, 0u);
  }

  /* Round 1c: pairwise exchange among 1..n-1, then local round 1 checks for 1..n-1. */
  for (a = 1u; a < n; a++) {
    for (j = a + 1u; j < n; j++) {
      if (me == a) {
        fprintf(f, "send %u 1 r:%u+%u\n", j, L.r_r1_tx, (unsigned)SEAL_R1_WORDS);
        emit_r1_recv_peer(f, &L, j);
      } else if (me == j) {
        emit_r1_recv_peer(f, &L, a);
        fprintf(f, "send %u 1 r:%u+%u\n", a, L.r_r1_tx, (unsigned)SEAL_R1_WORDS);
      }
    }
  }
  if (me >= 1u) emit_r1_local_checks(f, &L, n, me, bodies);

  /* Round 2 setup (parallel across all parties): derive msg from unmasked flow
     and verify own Schnorr signature. */
  fprintf(f, "call sealMsgW %u 9 c:%llu c:%llu c:%llu c:%llu c:%llu c:%llu c:%llu c:%llu "
             "c:%llu c:%llu c:%llu c:%llu r:%u\n",
          L.r_msg,
          (unsigned long long)FIX_RUN, (unsigned long long)FIX_AT,
          (unsigned long long)FIX_PS_DM, (unsigned long long)FIX_PS_TK,
          (unsigned long long)FIX_HT, (unsigned long long)FIX_AM,
          (unsigned long long)FIX_TO, (unsigned long long)FIX_NF,
          (unsigned long long)FIX_PD_DM, (unsigned long long)FIX_PD_TK,
          (unsigned long long)FIX_FL, (unsigned long long)FIX_OK,
          L.r_flow + 6u);
  fprintf(f, "check %u 0\n", L.r_msg);
  {
    uint32_t cbase = L.r_cert + SEAL_CERT_WORDS * me;
    fprintf(f, "call sealSigW %u 2 r:%u+16 r:%u+16 r:%u+8 r:%u+8\n",
            L.r_out, cbase, cbase + 16u, cbase + 32u, L.r_msg + 1u);
    fprintf(f, "check %u 0\n", L.r_out);
    fprintf(f, "check %u 1\n", L.r_out + 1u);
    fprintf(f, "copy %u r:%u %u\n", L.r_r2_tx, cbase + 16u, (unsigned)SEAL_R2_WORDS);
  }
  if (fault == SEAL_FAULT_BAD_SIG) {
    Fe one, bad_s;
    fe_from_u64(&one, 1u);
    fe_add(&bad_s, &ss[me], &one, &BN254_FR);
    emit_set_fe(f, L.r_r2_tx + 16u, &bad_s);
  }

  /* Round 2a: parties 1..n-1 send (R, s) to party 0; party 0 drains all frames
     before checking signatures so every peer gets clean FK_ABORT on bad-sig. */
  for (j = 1u; j < n; j++) {
    if (me == j) fprintf(f, "send 0 2 r:%u+%u\n", L.r_r2_tx, (unsigned)SEAL_R2_WORDS);
    else if (me == 0u) emit_r2_recv_store(f, &L, j);
  }
  if (me == 0u) {
    for (j = 1u; j < n; j++) emit_r2_check_peer(f, &L, j);
  }

  /* Round 2b: party 0 sends (R, s) to 1..n-1. */
  for (j = 1u; j < n; j++) {
    if (me == 0u) fprintf(f, "send %u 2 r:%u+%u\n", j, L.r_r2_tx, (unsigned)SEAL_R2_WORDS);
    else if (me == j) emit_r2_recv_peer(f, &L, 0u);
  }

  /* Round 2c: pairwise signature exchange and verification among 1..n-1. */
  for (a = 1u; a < n; a++) {
    for (j = a + 1u; j < n; j++) {
      if (me == a) {
        fprintf(f, "send %u 2 r:%u+%u\n", j, L.r_r2_tx, (unsigned)SEAL_R2_WORDS);
        emit_r2_recv_peer(f, &L, j);
      } else if (me == j) {
        emit_r2_recv_peer(f, &L, a);
        fprintf(f, "send %u 2 r:%u+%u\n", a, L.r_r2_tx, (unsigned)SEAL_R2_WORDS);
      }
    }
  }

  fprintf(f, "out r:%u r:%u+6 r:%u+8 r:%u+%u\n",
          L.r_m, L.r_flow + 1u, L.r_msg + 1u, L.r_cert, n * SEAL_CERT_WORDS);
  fputs("halt\n", f);
  if (fflush(f) == 0 && !ferror(f)) rc = 0;

cleanup:
  free(cts);
  if (dag != NULL) t3_dag_free(dag);
  return rc;
}

int main(int argc, char **argv) {
  if (argc == 2 && strcmp(argv[1], "eval") == 0) return cmd_eval();
  if (argc == 4 && strcmp(argv[1], "gen-batch") == 0) return cmd_gen_batch(argv[2], argv[3]);
  if (argc >= 2 && strcmp(argv[1], "plan") == 0) return cmd_plan(argc, argv);
  fprintf(stderr, "usage: %s eval | gen-batch IN WANT | plan N I|want [FAULT]\n", argv[0]);
  return 2;
}
