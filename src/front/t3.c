/* The T3 TFHE circuit exporter and static depth/noise checker (S14,
   Q-S14-1 (a), Q-S14-2 (a), Q-S14-3 (a), OI-14). */
#define _POSIX_C_SOURCE 200809L
#define _DARWIN_C_SOURCE
#include "front/t3.h"

#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#define T3_MAX_NODES 65536u
#define T3_MAX_STEPS 32u
#define T3_IR_CAP 16384u
#define T3_JSON_CAP 4096u
#define T3_COL_CAP 80u

typedef enum { RN_TRIVIAL = 0, RN_IN, RN_ADD, RN_SCALE, RN_PBS } RnOp;

typedef struct {
  RnOp op;
  int32_t a, b;
  uint8_t imm, max_val, noise;
  uint32_t pbs_depth;
} RnNode;

typedef struct {
  const char *lhs, *expr;
  uint32_t pbs, depth;
} T3Step;

struct T3Dag {
  T3CircuitId circ;
  uint64_t bps, dag_hash;
  uint32_t eff_bound, n, cap, n_pbs, n_lin, max_val_seen, max_noise_seen, step_count;
  int32_t zero_node, side, t0, t1, t2, t3, t4, t5, t6, t7, out_accept;
  int failed, bound_viol;
  RnNode *nodes;
  int32_t g[T3_AMOUNT_BLOCKS], cap_w[T3_AMOUNT_BLOCKS], asset[T3_AMOUNT_BLOCKS];
  int32_t credit[T3_AMOUNT_BLOCKS], dx[T3_AMOUNT_BLOCKS], e[T3_AMOUNT_BLOCKS];
  int32_t dy[T3_AMOUNT_BLOCKS], y2[T3_AMOUNT_BLOCKS], floor_v[T3_AMOUNT_BLOCKS];
  int32_t mask_r[T3_AMOUNT_BLOCKS], out_mask[T3_AMOUNT_BLOCKS];
  int32_t out_asset[T3_AMOUNT_BLOCKS], out_credit[T3_AMOUNT_BLOCKS];
  uint32_t out_depth;
  T3Step steps[T3_MAX_STEPS];
};

static int lookup_circuit(const char *name, T3CircuitId *out) {
  if (name == NULL) return 0;
  if (strcmp(name, "swap") == 0) { if (out != NULL) *out = T3_CIRC_SWAP; return 1; }
  if (strcmp(name, "swap-floor") == 0) { if (out != NULL) *out = T3_CIRC_SWAP_FLOOR; return 1; }
  if (strcmp(name, "swap-seal") == 0) { if (out != NULL) *out = T3_CIRC_SWAP_SEAL; return 1; }
  if (strcmp(name, "swap-floor-seal") == 0) { if (out != NULL) *out = T3_CIRC_SWAP_FLOOR_SEAL; return 1; }
  if (strcmp(name, "mask") == 0) { if (out != NULL) *out = T3_CIRC_MASK; return 1; }
  return 0;
}

int t3_find_circuit(const char *name) { return lookup_circuit(name, NULL); }

void t3_lut_table(T3LutId lut, uint8_t out[16]) {
  unsigned v;
  for (v = 0u; v < 16u; v++) {
    unsigned hi = v >> 2, lo = v & 3u, m = hi == 1u ? lo : hi;
    switch (lut) {
      case T3_LUT_MSG:      out[v] = (uint8_t)lo; break;
      case T3_LUT_CARRY:    out[v] = (uint8_t)hi; break;
      case T3_LUT_GP:       out[v] = (uint8_t)(v >= 4u ? 1u : (v == 3u ? 2u : 0u)); break;
      case T3_LUT_GP0:      out[v] = (uint8_t)(v >= 4u ? 1u : 0u); break;
      case T3_LUT_GP_MERGE: out[v] = (uint8_t)(hi == 2u ? lo : hi); break;
      case T3_LUT_CMP:      out[v] = (uint8_t)((hi >= lo) + (hi > lo)); break;
      case T3_LUT_MERGE:    out[v] = (uint8_t)m; break;
      case T3_LUT_LE:       out[v] = (uint8_t)(m != 2u); break;
      case T3_LUT_LT:       out[v] = (uint8_t)(m == 0u); break;
      case T3_LUT_EQ_BLK:   out[v] = (uint8_t)(hi == lo); break;
      case T3_LUT_MUL_LO:   out[v] = (uint8_t)((hi * lo) & 3u); break;
      case T3_LUT_MUL_HI:   out[v] = (uint8_t)((hi * lo) >> 2); break;
      case T3_LUT_MUL2_LO:  out[v] = (uint8_t)((2u * lo) & 3u); break;
      case T3_LUT_MUL2_HI:  out[v] = (uint8_t)((2u * lo) >> 2); break;
      case T3_LUT_MUL3_LO:  out[v] = (uint8_t)((3u * lo) & 3u); break;
      case T3_LUT_MUL3_HI:  out[v] = (uint8_t)((3u * lo) >> 2); break;
      case T3_LUT_IF_SEL1:  out[v] = (uint8_t)((hi & 1u) ? lo : 0u); break;
      case T3_LUT_IF_SEL0:  out[v] = (uint8_t)((hi & 1u) ? 0u : lo); break;
      case T3_LUT_ALL2:     out[v] = (uint8_t)(v == 2u); break;
      case T3_LUT_ALL3:     out[v] = (uint8_t)(v == 3u); break;
      case T3_LUT_ALL4:     out[v] = (uint8_t)(v == 4u); break;
      case T3_LUT_ALL5:     out[v] = (uint8_t)(v == 5u); break;
      case T3_LUT_NOT_BIT:  out[v] = (uint8_t)(v == 0u); break;
    }
  }
}

/* DL Core validation (zero evaluator calls, OI-31). */

static const DefInfo *find_def(const Machine *m, const char *name) {
  uint32_t i;
  for (i = 0u; m != NULL && m->defs != NULL && i < m->def_count; i++) {
    if (strcmp(m->defs[i].name, name) == 0) return &m->defs[i];
  }
  return NULL;
}

static const FamilyInfo *find_family(const Machine *m, const char *name) {
  uint32_t i;
  for (i = 0u; m != NULL && m->families != NULL && i < m->family_count; i++) {
    if (strcmp(m->families[i].name, name) == 0) return &m->families[i];
  }
  return NULL;
}

static uint64_t fnv1a_u64(uint64_t h, uint64_t v) {
  unsigned i;
  for (i = 0u; i < 8u; i++) { h ^= (v >> (8u * i)) & 0xffu; h *= 1099511628211ULL; }
  return h;
}

static uint64_t hash_name(uint64_t h, const char *name) {
  while (*name != '\0') {
    h ^= (unsigned char)*name++;
    h *= 1099511628211ULL;
  }
  return h * 1099511628211ULL;
}

static uint64_t hash_family(const Machine *m, uint64_t h, uint32_t id) {
  const FamilyInfo *f = &m->families[id];
  h = hash_name(h, f->name);
  h = fnv1a_u64(h, f->ctor_count);
  for (uint32_t i = 0u; i < f->ctor_count; i++) {
    const CtorInfo *ctor = &m->ctors[f->first_ctor + i];
    h = hash_name(h, ctor->name);
    h = fnv1a_u64(h, ctor->field_count);
    for (uint32_t j = 0u; j < ctor->field_count; j++)
      h = hash_name(h, ctor->fields[j].name);
  }
  return h;
}

static uint64_t hash_core(const Machine *m, uint64_t h, const Core *t, uint32_t depth) {
  if (t == NULL) return fnv1a_u64(h, 0u);
  if (depth == 0u || h == 0u) return 0u;
  h = fnv1a_u64(h, (uint64_t)t->kind + 1u);
  if (t->kind == CORE_GLOBAL) {
    const DefInfo *d = &m->defs[t->index];
    h = hash_name(h, d->name);
    /* bps is an input to the circuit builder, with its shape checked separately. */
    return strcmp(d->name, "bps") == 0 ? h : hash_core(m, h, d->body, depth - 1u);
  }
  h = fnv1a_u64(h, t->index);
  h = fnv1a_u64(h, t->nat);
  if (t->kind == CORE_OP) {
    h = fnv1a_u64(h, t->op);
    if (t->op == OP_FAMILY || t->op == OP_FOLD_FAMILY) {
      h = hash_family(m, h, t->inst);
    } else if (t->op == OP_CTOR || t->op == OP_PROJ) {
      const CtorInfo *ctor = &m->ctors[t->inst];
      h = hash_family(m, h, ctor->family);
      h = hash_name(h, ctor->name);
      if (t->op == OP_PROJ) h = hash_name(h, ctor->fields[t->field].name);
    } else {
      h = fnv1a_u64(h, t->inst);
      if (t->op == OP_ELIM && t->field != 0u) h = hash_family(m, h, t->field - 1u);
      else h = fnv1a_u64(h, t->field);
    }
  }
  h = hash_core(m, h, t->a, depth - 1u);
  h = hash_core(m, h, t->b, depth - 1u);
  if (h == 0u) return 0u;
  h = fnv1a_u64(h, t->argc);
  for (uint32_t i = 0u; i < t->argc && h != 0u; i++)
    h = hash_core(m, h, t->args[i], depth - 1u);
  return h;
}

static int check_shape(const Machine *m, const Core *term, const char *name,
                       uint64_t expected_hash, Diag *diag) {
  uint64_t actual_hash = hash_core(m, 14695981039346656037ULL, term, 128u);
  if (term == NULL || actual_hash != expected_hash)
    return diag_fail(diag, "T3_DRIFT", name, "%s differs from the T3 circuit definition (%016llx)",
                     name, (unsigned long long)actual_hash);
  return 1;
}

static int check_domain_t3(const Machine *m, T3CircuitId circ, uint64_t *bps_out, Diag *diag) {
  const DefInfo *bps, *swap;
  const FamilyInfo *rule;
  const Core *body, *pr_ok = NULL;
  int has_floor = circ == T3_CIRC_SWAP_FLOOR || circ == T3_CIRC_SWAP_FLOOR_SEAL;
  int is_seal = circ == T3_CIRC_SWAP_SEAL || circ == T3_CIRC_SWAP_FLOOR_SEAL;

  if (circ == T3_CIRC_MASK) {
    const DefInfo *md = find_def(m, "maskDec");
    const DefInfo *um = find_def(m, "unmask");
    if (!check_shape(m, md == NULL ? NULL : md->body, "maskDec", 0x118ee7e23b0b26d7ULL, diag) ||
        !check_shape(m, um == NULL ? NULL : um->body, "unmask", 0x82b2f751b5eabc4dULL, diag)) return 0;
    *bps_out = 0u;
    return 1;
  }
  bps = find_def(m, "bps");
  swap = find_def(m, "swap");
  rule = find_family(m, "PoolRule");
  body = bps == NULL ? NULL : bps->body;

  if (body == NULL || body->kind != CORE_OP || body->op != OP_CTOR ||
      strcmp(m->ctors[body->inst].name, "amountOf") != 0 ||
      strcmp(m->families[m->ctors[body->inst].family].name, "Amount") != 0 ||
      body->argc != 1u || body->args[0]->kind != CORE_NAT || body->args[0]->nat == 0u)
    return diag_fail(diag, "T3_DRIFT", "bps", "cannot read nonzero domain constant bps");
  if (rule != NULL && rule->ctor_count == 1u) {
    const CtorInfo *ctor = &m->ctors[rule->first_ctor];
    for (uint32_t i = 0u; i < ctor->field_count; i++)
      if (strcmp(ctor->fields[i].name, "prOk") == 0) pr_ok = ctor->fields[i].type;
  }
  /* Pin the checked terms that the hand-built DAG implements. The walk
     includes argument order, global dependency bodies, and constructor order.
     Binder names and declaration indices do not affect the fingerprints. */
  if (!check_shape(m, pr_ok, "PoolRule.prOk", 0xfeee5df466f755e8ULL, diag) ||
      !check_shape(m, swap == NULL ? NULL : swap->body, "swap", 0x3050772a0e31f6cdULL, diag)) return 0;
  if (has_floor) {
    const DefInfo *last = find_def(m, "qtLast");
    if (!check_shape(m, last == NULL ? NULL : last->body, "qtLast", 0x60559e13b4d53411ULL, diag)) return 0;
  }
  if (is_seal) {
    const DefInfo *sp = find_def(m, "sealPoolStep");
    if (!check_shape(m, sp == NULL ? NULL : sp->body, "sealPoolStep", 0x65277080478a8c4cULL, diag)) return 0;
  }
  *bps_out = body->args[0]->nat;
  return 1;
}

/* Radix-4 MESSAGE_2_CARRY_2 DAG builder and static bound checker. */

static int32_t rn_push(T3Dag *c, RnOp op, int32_t a, int32_t b, uint8_t imm,
                       uint8_t mv, uint8_t ns, uint32_t pd) {
  int32_t id;
  if (c->failed || c->n >= c->cap) { c->failed = 1; return c->zero_node; }
  id = (int32_t)c->n++;
  c->nodes[id].op = op; c->nodes[id].a = a; c->nodes[id].b = b;
  c->nodes[id].imm = imm; c->nodes[id].max_val = mv; c->nodes[id].noise = ns;
  c->nodes[id].pbs_depth = pd;
  return id;
}

static int32_t rn_trivial(T3Dag *c, uint8_t v) {
  return v == 0u ? c->zero_node : rn_push(c, RN_TRIVIAL, -1, -1, v, v, 0u, 0u);
}

static int32_t rn_in(T3Dag *c, uint8_t mv) {
  return rn_push(c, RN_IN, -1, -1, 0u, mv, 1u, 0u);
}

static int32_t rn_add(T3Dag *c, int32_t a, int32_t b) {
  uint32_t mv, ns, pd1, pd2;
  if (c->failed) return c->zero_node;
  if (a == c->zero_node) return b;
  if (b == c->zero_node) return a;
  if (c->nodes[a].op == RN_TRIVIAL && c->nodes[b].op == RN_TRIVIAL) {
    uint32_t s = (uint32_t)c->nodes[a].imm + (uint32_t)c->nodes[b].imm;
    if (s >= T3_PLAIN) { c->bound_viol = 1; c->failed = 1; return c->zero_node; }
    return rn_trivial(c, (uint8_t)s);
  }
  mv = (uint32_t)c->nodes[a].max_val + (uint32_t)c->nodes[b].max_val;
  ns = (uint32_t)c->nodes[a].noise + (uint32_t)c->nodes[b].noise;
  if (mv >= T3_PLAIN || ns > T3_MAX_NOISE) { c->bound_viol = 1; c->failed = 1; return c->zero_node; }
  pd1 = c->nodes[a].pbs_depth; pd2 = c->nodes[b].pbs_depth;
  c->n_lin++;
  return rn_push(c, RN_ADD, a, b, 0u, (uint8_t)mv, (uint8_t)ns, pd1 > pd2 ? pd1 : pd2);
}

static int32_t rn_scale(T3Dag *c, int32_t a, uint8_t k) {
  uint32_t mv, ns;
  if (c->failed || k == 0u || a == c->zero_node) return c->zero_node;
  if (k == 1u) return a;
  if (c->nodes[a].op == RN_TRIVIAL) {
    uint32_t s = (uint32_t)c->nodes[a].imm * (uint32_t)k;
    if (s >= T3_PLAIN) { c->bound_viol = 1; c->failed = 1; return c->zero_node; }
    return rn_trivial(c, (uint8_t)s);
  }
  mv = (uint32_t)c->nodes[a].max_val * (uint32_t)k;
  ns = (uint32_t)c->nodes[a].noise * (uint32_t)k;
  if (mv >= T3_PLAIN || ns > T3_MAX_NOISE) { c->bound_viol = 1; c->failed = 1; return c->zero_node; }
  c->n_lin++;
  return rn_push(c, RN_SCALE, a, -1, k, (uint8_t)mv, (uint8_t)ns, c->nodes[a].pbs_depth);
}

static int32_t rn_pbs(T3Dag *c, int32_t a, T3LutId lut, uint8_t out_max) {
  if (c->failed) return c->zero_node;
  if (c->nodes[a].op == RN_TRIVIAL) {
    uint8_t tbl[16];
    t3_lut_table(lut, tbl);
    return rn_trivial(c, tbl[c->nodes[a].imm]);
  }
  if (c->nodes[a].max_val >= T3_PLAIN || c->nodes[a].noise > T3_MAX_NOISE) {
    c->bound_viol = 1; c->failed = 1; return c->zero_node;
  }
  if (c->nodes[a].max_val > c->max_val_seen) c->max_val_seen = c->nodes[a].max_val;
  if (c->nodes[a].noise > c->max_noise_seen) c->max_noise_seen = c->nodes[a].noise;
  c->n_pbs++;
  return rn_push(c, RN_PBS, a, -1, (uint8_t)lut, out_max, 1u, c->nodes[a].pbs_depth + 1u);
}

static int32_t rn_pair(T3Dag *c, int32_t hi, int32_t lo) { return rn_add(c, rn_scale(c, hi, 4u), lo); }

static int32_t rn_and_many(T3Dag *c, const int32_t *bits, uint32_t n) {
  int32_t buf[64];
  uint32_t i;
  for (i = 0u; i < n; i++) buf[i] = bits[i];
  while (n > 1u) {
    uint32_t next_n = 0u;
    for (i = 0u; i < n;) {
      uint32_t rem = n - i, grp = rem >= 5u ? 5u : rem;
      if (grp == 1u) {
        buf[next_n++] = buf[i];
      } else {
        int32_t acc = buf[i];
        uint32_t j;
        T3LutId lut = grp == 5u ? T3_LUT_ALL5 : (grp == 4u ? T3_LUT_ALL4 : (grp == 3u ? T3_LUT_ALL3 : T3_LUT_ALL2));
        for (j = 1u; j < grp; j++) acc = rn_add(c, acc, buf[i + j]);
        buf[next_n++] = rn_pbs(c, acc, lut, 1u);
      }
      i += grp;
    }
    n = next_n;
  }
  return buf[0];
}

static void rn_add_sklansky(T3Dag *c, const int32_t *a, const int32_t *b, uint32_t w,
                            int32_t *out, int32_t *cout) {
  int32_t s[T3_WIDE_BLOCKS], gp[T3_WIDE_BLOCKS];
  uint32_t i, step, blk;
  for (i = 0u; i < w; i++) s[i] = rn_add(c, a[i], b[i]);
  gp[0] = rn_pbs(c, s[0], T3_LUT_GP0, 1u);
  for (i = 1u; i < w; i++) gp[i] = rn_pbs(c, s[i], T3_LUT_GP, 2u);
  for (step = 1u; step < w; step <<= 1u) {
    for (blk = 0u; blk < w; blk += 2u * step) {
      uint32_t hi = blk + step, lo = hi - 1u;
      for (i = hi; i < blk + 2u * step && i < w; i++)
        gp[i] = rn_pbs(c, rn_pair(c, gp[i], gp[lo]), T3_LUT_GP_MERGE, blk == 0u ? 1u : 2u);
    }
  }
  out[0] = rn_pbs(c, s[0], T3_LUT_MSG, 3u);
  for (i = 1u; i < w; i++) out[i] = rn_pbs(c, rn_add(c, s[i], gp[i - 1u]), T3_LUT_MSG, 3u);
  *cout = gp[w - 1u];
}

static int32_t rn_cmp_radix(T3Dag *c, const int32_t *a, const int32_t *b, uint32_t w, int is_lt) {
  int32_t st[T3_WIDE_BLOCKS];
  uint32_t i, n = w;
  for (i = 0u; i < w; i++) st[i] = rn_pbs(c, rn_pair(c, a[i], b[i]), T3_LUT_CMP, 2u);
  while (n > 2u) {
    uint32_t next_n = 0u;
    for (i = 0u; i + 1u < n; i += 2u) st[next_n++] = rn_pbs(c, rn_pair(c, st[i + 1u], st[i]), T3_LUT_MERGE, 2u);
    if (n & 1u) st[next_n++] = st[n - 1u];
    n = next_n;
  }
  return rn_pbs(c, rn_pair(c, st[1], st[0]), is_lt ? T3_LUT_LT : T3_LUT_LE, 1u);
}

static int32_t rn_eq_radix(T3Dag *c, const int32_t *a, const int32_t *b, uint32_t w) {
  int32_t eqs[T3_WIDE_BLOCKS];
  uint32_t i;
  for (i = 0u; i < w; i++) eqs[i] = rn_pbs(c, rn_pair(c, a[i], b[i]), T3_LUT_EQ_BLK, 1u);
  return rn_and_many(c, eqs, w);
}

static void rn_compress_and_add(T3Dag *c, int32_t *col, uint32_t cnt[T3_WIDE_BLOCKS], int32_t *out) {
  static const uint32_t DADDA5[] = {26u, 11u, 5u, 2u};
  int32_t *next_col = (int32_t *)malloc((size_t)T3_WIDE_BLOCKS * T3_COL_CAP * sizeof(int32_t));
  int32_t r0[T3_WIDE_BLOCKS], r1[T3_WIDE_BLOCKS], dummy_co;
  uint32_t next_cnt[T3_WIDE_BLOCKS], k, i, stg;
  if (next_col == NULL) { c->failed = 1; return; }
  for (stg = 0u; stg < 4u; stg++) {
    uint32_t target = DADDA5[stg], maxh = 0u;
    for (k = 0u; k < T3_WIDE_BLOCKS; k++) if (cnt[k] > maxh) maxh = cnt[k];
    if (maxh <= target) continue;
    memset(next_cnt, 0, sizeof next_cnt);
    for (k = 0u; k < T3_WIDE_BLOCKS; k++) {
      uint32_t idx = 0u, rem = cnt[k], cur_out = next_cnt[k];
      while (cur_out + rem > target) {
        uint32_t grp = cur_out + rem - target + 1u, j;
        int32_t acc;
        if (grp > 5u) grp = 5u;
        if (grp > rem) grp = rem;
        acc = col[k * T3_COL_CAP + idx];
        for (j = 1u; j < grp; j++) acc = rn_add(c, acc, col[k * T3_COL_CAP + idx + j]);
        next_col[k * T3_COL_CAP + next_cnt[k]++] = rn_pbs(c, acc, T3_LUT_MSG, 3u);
        if (k + 1u < T3_WIDE_BLOCKS)
          next_col[(k + 1u) * T3_COL_CAP + next_cnt[k + 1u]++] = rn_pbs(c, acc, T3_LUT_CARRY, (uint8_t)((3u * grp) / 4u));
        idx += grp; rem -= grp; cur_out += 1u;
      }
      while (idx < cnt[k]) next_col[k * T3_COL_CAP + next_cnt[k]++] = col[k * T3_COL_CAP + idx++];
    }
    for (k = 0u; k < T3_WIDE_BLOCKS; k++) {
      cnt[k] = next_cnt[k];
      for (i = 0u; i < cnt[k]; i++) col[k * T3_COL_CAP + i] = next_col[k * T3_COL_CAP + i];
    }
  }
  free(next_col);
  for (k = 0u; k < T3_WIDE_BLOCKS; k++) {
    if (cnt[k] > 2u) { c->failed = 1; return; }
    r0[k] = cnt[k] > 0u ? col[k * T3_COL_CAP + 0u] : c->zero_node;
    r1[k] = cnt[k] > 1u ? col[k * T3_COL_CAP + 1u] : c->zero_node;
  }
  rn_add_sklansky(c, r0, r1, T3_WIDE_BLOCKS, out, &dummy_co);
}

static void rn_mul_radix(T3Dag *c, const int32_t *a, const int32_t *b, int32_t *out) {
  int32_t *col = (int32_t *)malloc((size_t)T3_WIDE_BLOCKS * T3_COL_CAP * sizeof(int32_t));
  uint32_t cnt[T3_WIDE_BLOCKS], i, j;
  if (col == NULL) { c->failed = 1; return; }
  memset(cnt, 0, sizeof cnt);
  for (i = 0u; i < T3_AMOUNT_BLOCKS; i++) {
    for (j = 0u; j < T3_AMOUNT_BLOCKS; j++) {
      int32_t p = rn_pair(c, a[i], b[j]);
      int32_t lo = rn_pbs(c, p, T3_LUT_MUL_LO, 3u), hi = rn_pbs(c, p, T3_LUT_MUL_HI, 2u);
      if (lo != c->zero_node) col[(i + j) * T3_COL_CAP + cnt[i + j]++] = lo;
      if (hi != c->zero_node && i + j + 1u < T3_WIDE_BLOCKS)
        col[(i + j + 1u) * T3_COL_CAP + cnt[i + j + 1u]++] = hi;
    }
  }
  rn_compress_and_add(c, col, cnt, out);
  free(col);
}

static void rn_mul_clear(T3Dag *c, const int32_t *a, uint64_t clear_b, int32_t *out) {
  int32_t *col = (int32_t *)malloc((size_t)T3_WIDE_BLOCKS * T3_COL_CAP * sizeof(int32_t));
  int32_t m2l[T3_AMOUNT_BLOCKS], m2h[T3_AMOUNT_BLOCKS], m3l[T3_AMOUNT_BLOCKS], m3h[T3_AMOUNT_BLOCKS];
  uint32_t cnt[T3_WIDE_BLOCKS], i, j;
  int has2 = 0, has3 = 0;
  if (col == NULL) { c->failed = 1; return; }
  memset(cnt, 0, sizeof cnt);
  for (j = 0u; j < T3_AMOUNT_BLOCKS; j++) {
    unsigned d = (unsigned)((clear_b >> (2u * j)) & 3u);
    if (d == 2u) has2 = 1;
    if (d == 3u) has3 = 1;
  }
  for (i = 0u; i < T3_AMOUNT_BLOCKS; i++) {
    if (has2) { m2l[i] = rn_pbs(c, a[i], T3_LUT_MUL2_LO, 3u); m2h[i] = rn_pbs(c, a[i], T3_LUT_MUL2_HI, 1u); }
    if (has3) { m3l[i] = rn_pbs(c, a[i], T3_LUT_MUL3_LO, 3u); m3h[i] = rn_pbs(c, a[i], T3_LUT_MUL3_HI, 2u); }
  }
  for (j = 0u; j < T3_AMOUNT_BLOCKS; j++) {
    unsigned d = (unsigned)((clear_b >> (2u * j)) & 3u);
    if (d == 0u) continue;
    for (i = 0u; i < T3_AMOUNT_BLOCKS; i++) {
      if (d == 1u) col[(i + j) * T3_COL_CAP + cnt[i + j]++] = a[i];
      else if (d == 2u) {
        col[(i + j) * T3_COL_CAP + cnt[i + j]++] = m2l[i];
        if (i + j + 1u < T3_WIDE_BLOCKS) col[(i + j + 1u) * T3_COL_CAP + cnt[i + j + 1u]++] = m2h[i];
      } else {
        col[(i + j) * T3_COL_CAP + cnt[i + j]++] = m3l[i];
        if (i + j + 1u < T3_WIDE_BLOCKS) col[(i + j + 1u) * T3_COL_CAP + cnt[i + j + 1u]++] = m3h[i];
      }
    }
  }
  rn_compress_and_add(c, col, cnt, out);
  free(col);
}

static uint32_t max_depth_vec(const T3Dag *c, const int32_t *v, uint32_t w) {
  uint32_t i, d = 0u;
  for (i = 0u; i < w; i++) if (c->nodes[v[i]].pbs_depth > d) d = c->nodes[v[i]].pbs_depth;
  return d;
}

static void rec_step(T3Dag *c, const char *lhs, const char *expr, uint32_t pbs0, uint32_t depth) {
  if (c->step_count >= T3_MAX_STEPS) { c->failed = 1; return; }
  c->steps[c->step_count].lhs = lhs; c->steps[c->step_count].expr = expr;
  c->steps[c->step_count].pbs = c->n_pbs - pbs0; c->steps[c->step_count].depth = depth;
  c->step_count++;
}

static uint64_t hash_dag(const T3Dag *c) {
  uint64_t h = 14695981039346656037ULL;
  uint32_t i;
  h = fnv1a_u64(fnv1a_u64(fnv1a_u64(h, (uint64_t)c->circ), c->bps), (uint64_t)c->n);
  for (i = 0u; i < c->n; i++) {
    uint64_t pack = ((uint64_t)c->nodes[i].op << 56) | ((uint64_t)c->nodes[i].imm << 48) |
                    ((uint64_t)c->nodes[i].max_val << 40) | ((uint64_t)c->nodes[i].noise << 32) |
                    (uint64_t)c->nodes[i].pbs_depth;
    h = fnv1a_u64(fnv1a_u64(fnv1a_u64(h, pack), (uint64_t)(uint32_t)c->nodes[i].a),
                  (uint64_t)(uint32_t)c->nodes[i].b);
  }
  /* Keep S14 swap / swap-floor hashes unchanged; commit output wiring on S14b circuits. */
  if (c->circ == T3_CIRC_SWAP_SEAL || c->circ == T3_CIRC_SWAP_FLOOR_SEAL) {
    h = fnv1a_u64(h, (uint64_t)(uint32_t)c->out_accept);
    for (i = 0u; i < T3_AMOUNT_BLOCKS; i++) h = fnv1a_u64(h, (uint64_t)(uint32_t)c->out_asset[i]);
    for (i = 0u; i < T3_AMOUNT_BLOCKS; i++) h = fnv1a_u64(h, (uint64_t)(uint32_t)c->out_credit[i]);
  } else if (c->circ == T3_CIRC_MASK) {
    for (i = 0u; i < T3_AMOUNT_BLOCKS; i++) h = fnv1a_u64(h, (uint64_t)(uint32_t)c->out_mask[i]);
  }
  return h;
}

static void rn_mux64(T3Dag *c, int32_t sel, const int32_t *on0, const int32_t *on1, int32_t *out) {
  uint32_t i;
  for (i = 0u; i < T3_AMOUNT_BLOCKS; i++) {
    int32_t v0 = rn_pbs(c, rn_pair(c, sel, on0[i]), T3_LUT_IF_SEL0, 3u);
    int32_t v1 = rn_pbs(c, rn_pair(c, sel, on1[i]), T3_LUT_IF_SEL1, 3u);
    out[i] = rn_pbs(c, rn_add(c, v0, v1), T3_LUT_MSG, 3u);
  }
}

T3Dag *t3_dag_build(const char *name, uint64_t bps, uint32_t depth_bound, Diag *diag) {
  T3CircuitId circ;
  T3Dag *c;
  uint32_t eff, i, p0;
  int32_t b_triv[T3_AMOUNT_BLOCKS], x[T3_AMOUNT_BLOCKS], y[T3_AMOUNT_BLOCKS];
  int32_t s1[T3_AMOUNT_BLOCKS], s4[T3_AMOUNT_BLOCKS], xe[T3_AMOUNT_BLOCKS];
  int32_t eb[T3_WIDE_BLOCKS], dxg[T3_WIDE_BLOCKS], wb[T3_WIDE_BLOCKS], ebb[T3_WIDE_BLOCKS];
  int32_t xy[T3_WIDE_BLOCKS], xey2[T3_WIDE_BLOCKS], wxe[T3_WIDE_BLOCKS], xyxe[T3_WIDE_BLOCKS];
  int32_t co1, co4, co_xe, co_ebb, co_xyxe, pair[3], all7[7], swap_ok;
  int32_t na[T3_AMOUNT_BLOCKS], nc[T3_AMOUNT_BLOCKS], co_m;
  uint32_t d_a, d_c;
  int has_floor, is_seal;

  if (!lookup_circuit(name, &circ)) {
    if (diag != NULL) diag_fail(diag, "USAGE", NULL, "unknown t3 circuit '%s'", name == NULL ? "" : name);
    return NULL;
  }
  if (circ != T3_CIRC_MASK && bps == 0u) {
    if (diag != NULL) diag_fail(diag, "T3_DRIFT", "bps", "bps must be nonzero");
    return NULL;
  }
  eff = (depth_bound > 0u && depth_bound < T3_DEPTH_BOUND) ? depth_bound : T3_DEPTH_BOUND;
  c = (T3Dag *)calloc(1u, sizeof *c);
  if (c == NULL || (c->nodes = (RnNode *)malloc((size_t)T3_MAX_NODES * sizeof(RnNode))) == NULL) {
    free(c);
    if (diag != NULL) diag_fail(diag, "OOM", NULL, "no memory for T3 DAG");
    return NULL;
  }
  c->circ = circ; c->bps = circ == T3_CIRC_MASK ? 0u : bps; c->eff_bound = eff; c->cap = T3_MAX_NODES;
  c->zero_node = rn_push(c, RN_TRIVIAL, -1, -1, 0u, 0u, 0u, 0u);
  has_floor = circ == T3_CIRC_SWAP_FLOOR || circ == T3_CIRC_SWAP_FLOOR_SEAL;
  is_seal = circ == T3_CIRC_SWAP_SEAL || circ == T3_CIRC_SWAP_FLOOR_SEAL;

  if (circ == T3_CIRC_MASK) {
    for (i = 0u; i < T3_AMOUNT_BLOCKS; i++) { c->asset[i] = rn_in(c, 3u); c->mask_r[i] = rn_in(c, 3u); }
    c->side = c->zero_node; c->out_accept = c->zero_node;
    p0 = c->n_pbs; rn_add_sklansky(c, c->asset, c->mask_r, T3_AMOUNT_BLOCKS, c->out_mask, &co_m);
    c->out_depth = max_depth_vec(c, c->out_mask, T3_AMOUNT_BLOCKS);
    rec_step(c, "(m:r64, ovm:b1)", "add64 c r", p0, c->out_depth);
    goto finish;
  }

  for (i = 0u; i < T3_AMOUNT_BLOCKS; i++) {
    c->g[i] = rn_in(c, 3u); c->cap_w[i] = rn_in(c, 3u); c->asset[i] = rn_in(c, 3u);
    c->credit[i] = rn_in(c, 3u); c->dx[i] = rn_in(c, 3u); c->e[i] = rn_in(c, 3u);
    c->dy[i] = rn_in(c, 3u); c->y2[i] = rn_in(c, 3u);
    c->floor_v[i] = has_floor ? rn_in(c, 3u) : c->zero_node;
    b_triv[i] = rn_trivial(c, (uint8_t)((bps >> (2u * i)) & 3u));
  }
  c->side = rn_in(c, 1u);

  p0 = c->n_pbs; rn_mux64(c, c->side, c->asset, c->credit, x);
  rec_step(c, "x:r64", "mux64 side asset credit", p0, max_depth_vec(c, x, T3_AMOUNT_BLOCKS));
  p0 = c->n_pbs; rn_mux64(c, c->side, c->credit, c->asset, y);
  rec_step(c, "y:r64", "mux64 side credit asset", p0, max_depth_vec(c, y, T3_AMOUNT_BLOCKS));

  p0 = c->n_pbs; c->t0 = rn_cmp_radix(c, c->g, b_triv, T3_AMOUNT_BLOCKS, 0);
  rec_step(c, "t0:b1", "le64 g B", p0, c->nodes[c->t0].pbs_depth);

  p0 = c->n_pbs; rn_add_sklansky(c, x, c->dx, T3_AMOUNT_BLOCKS, s1, &co1);
  rec_step(c, "(s1:r64, ov1:b1)", "add64 x dx", p0, max_depth_vec(c, s1, T3_AMOUNT_BLOCKS));
  p0 = c->n_pbs;
  pair[0] = rn_pbs(c, co1, T3_LUT_NOT_BIT, 1u); pair[1] = rn_cmp_radix(c, s1, c->cap_w, T3_AMOUNT_BLOCKS, 0);
  c->t1 = rn_and_many(c, pair, 2u);
  rec_step(c, "t1:b1", "and2 (not1 ov1) (le64 s1 cap)", p0, c->nodes[c->t1].pbs_depth);

  p0 = c->n_pbs; rn_mul_clear(c, c->e, bps, eb);
  rec_step(c, "eb:r128", "mul64c e B", p0, max_depth_vec(c, eb, T3_WIDE_BLOCKS));
  p0 = c->n_pbs; rn_mul_radix(c, c->dx, c->g, dxg);
  rec_step(c, "dxg:r128", "mul64 dx g", p0, max_depth_vec(c, dxg, T3_WIDE_BLOCKS));
  p0 = c->n_pbs; c->t2 = rn_cmp_radix(c, eb, dxg, T3_WIDE_BLOCKS, 0);
  rec_step(c, "t2:b1", "le128 eb dxg", p0, c->nodes[c->t2].pbs_depth);

  p0 = c->n_pbs;
  for (i = 0u; i < T3_AMOUNT_BLOCKS; i++) wb[i] = b_triv[i];
  for (i = T3_AMOUNT_BLOCKS; i < T3_WIDE_BLOCKS; i++) wb[i] = c->zero_node;
  rn_add_sklansky(c, eb, wb, T3_WIDE_BLOCKS, ebb, &co_ebb);
  rec_step(c, "(ebb:r128, ov3:b1)", "add128 eb (wide B)", p0, max_depth_vec(c, ebb, T3_WIDE_BLOCKS));
  p0 = c->n_pbs;
  pair[0] = rn_pbs(c, co_ebb, T3_LUT_NOT_BIT, 1u); pair[1] = rn_cmp_radix(c, dxg, ebb, T3_WIDE_BLOCKS, 1);
  c->t3 = rn_and_many(c, pair, 2u);
  rec_step(c, "t3:b1", "and2 (not1 ov3) (lt128 dxg ebb)", p0, c->nodes[c->t3].pbs_depth);

  p0 = c->n_pbs; rn_add_sklansky(c, c->y2, c->dy, T3_AMOUNT_BLOCKS, s4, &co4);
  rec_step(c, "(s4:r64, ov4:b1)", "add64 y2 dy", p0, max_depth_vec(c, s4, T3_AMOUNT_BLOCKS));
  p0 = c->n_pbs;
  pair[0] = rn_pbs(c, co4, T3_LUT_NOT_BIT, 1u); pair[1] = rn_eq_radix(c, s4, y, T3_AMOUNT_BLOCKS);
  c->t4 = rn_and_many(c, pair, 2u);
  rec_step(c, "t4:b1", "and2 (not1 ov4) (eq64 s4 y)", p0, c->nodes[c->t4].pbs_depth);

  p0 = c->n_pbs; rn_add_sklansky(c, x, c->e, T3_AMOUNT_BLOCKS, xe, &co_xe);
  rec_step(c, "(xe:r64, ov5:b1)", "add64 x e", p0, max_depth_vec(c, xe, T3_AMOUNT_BLOCKS));
  p0 = c->n_pbs; rn_mul_radix(c, x, y, xy);
  rec_step(c, "xy:r128", "mul64 x y", p0, max_depth_vec(c, xy, T3_WIDE_BLOCKS));
  p0 = c->n_pbs; rn_mul_radix(c, xe, c->y2, xey2);
  rec_step(c, "xey2:r128", "mul64 xe y2", p0, max_depth_vec(c, xey2, T3_WIDE_BLOCKS));
  p0 = c->n_pbs;
  pair[0] = rn_pbs(c, co_xe, T3_LUT_NOT_BIT, 1u); pair[1] = rn_cmp_radix(c, xy, xey2, T3_WIDE_BLOCKS, 0);
  c->t5 = rn_and_many(c, pair, 2u);
  rec_step(c, "t5:b1", "and2 (not1 ov5) (le128 xy xey2)", p0, c->nodes[c->t5].pbs_depth);

  p0 = c->n_pbs;
  for (i = 0u; i < T3_AMOUNT_BLOCKS; i++) wxe[i] = xe[i];
  for (i = T3_AMOUNT_BLOCKS; i < T3_WIDE_BLOCKS; i++) wxe[i] = c->zero_node;
  rn_add_sklansky(c, xy, wxe, T3_WIDE_BLOCKS, xyxe, &co_xyxe);
  rec_step(c, "(xyxe:r128, ov6:b1)", "add128 xy (wide xe)", p0, max_depth_vec(c, xyxe, T3_WIDE_BLOCKS));
  p0 = c->n_pbs;
  pair[0] = rn_pbs(c, co_xe, T3_LUT_NOT_BIT, 1u); pair[1] = rn_pbs(c, co_xyxe, T3_LUT_NOT_BIT, 1u);
  pair[2] = rn_cmp_radix(c, xey2, xyxe, T3_WIDE_BLOCKS, 1);
  c->t6 = rn_and_many(c, pair, 3u);
  rec_step(c, "t6:b1", "and3 (not1 ov5) (not1 ov6) (lt128 xey2 xyxe)", p0, c->nodes[c->t6].pbs_depth);

  p0 = c->n_pbs;
  all7[0] = c->t0; all7[1] = c->t1; all7[2] = c->t2; all7[3] = c->t3;
  all7[4] = c->t4; all7[5] = c->t5; all7[6] = c->t6;
  swap_ok = rn_and_many(c, all7, 7u);
  rec_step(c, "swap_ok:b1", "and7 t0 t1 t2 t3 t4 t5 t6", p0, c->nodes[swap_ok].pbs_depth);

  if (has_floor) {
    p0 = c->n_pbs; c->t7 = rn_cmp_radix(c, c->floor_v, c->dy, T3_AMOUNT_BLOCKS, 0);
    rec_step(c, "t7:b1", "le64 floor dy", p0, c->nodes[c->t7].pbs_depth);
    p0 = c->n_pbs; pair[0] = swap_ok; pair[1] = c->t7; c->out_accept = rn_and_many(c, pair, 2u);
    rec_step(c, "accept:b1", "and2 swap_ok t7", p0, c->nodes[c->out_accept].pbs_depth);
  } else {
    c->t7 = c->zero_node; c->out_accept = swap_ok;
  }
  c->out_depth = c->nodes[c->out_accept].pbs_depth;

  if (is_seal) {
    /* Law P3 (swPool): the full input dx enters the in-side reserve (s1 = x + dx),
       so the fee stays in the pool; the out-side reserve becomes y2.
       side = 0 (assetIn): asset' = s1, credit' = y2. side = 1: mirror.
       Q-S1-8 (a): a refused step keeps the old sealed reserves via mux64. */
    p0 = c->n_pbs; rn_mux64(c, c->side, s1, c->y2, na);
    rec_step(c, "na:r64", "mux64 side s1 y2", p0, max_depth_vec(c, na, T3_AMOUNT_BLOCKS));
    p0 = c->n_pbs; rn_mux64(c, c->side, c->y2, s1, nc);
    rec_step(c, "nc:r64", "mux64 side y2 s1", p0, max_depth_vec(c, nc, T3_AMOUNT_BLOCKS));
    p0 = c->n_pbs; rn_mux64(c, c->out_accept, c->asset, na, c->out_asset);
    d_a = max_depth_vec(c, c->out_asset, T3_AMOUNT_BLOCKS);
    rec_step(c, "asset2:r64", has_floor ? "mux64 accept asset na" : "mux64 swap_ok asset na", p0, d_a);
    p0 = c->n_pbs; rn_mux64(c, c->out_accept, c->credit, nc, c->out_credit);
    d_c = max_depth_vec(c, c->out_credit, T3_AMOUNT_BLOCKS);
    rec_step(c, "credit2:r64", has_floor ? "mux64 accept credit nc" : "mux64 swap_ok credit nc", p0, d_c);
    if (d_a > c->out_depth) c->out_depth = d_a;
    if (d_c > c->out_depth) c->out_depth = d_c;
  }

finish:
  if (c->failed) {
    if (diag != NULL) {
      if (c->bound_viol) diag_fail(diag, "REFUSE_DEPTH", name, "T3 block noise or plaintext bound exceeded");
      else diag_fail(diag, "OOM", NULL, "T3 DAG build failed");
    }
    t3_dag_free(c); return NULL;
  }
  if (c->out_depth > eff) {
    if (diag != NULL)
      diag_fail(diag, "REFUSE_DEPTH", name, "T3 circuit %s PBS depth %u exceeds static bound %u",
                name, c->out_depth, eff);
    t3_dag_free(c); return NULL;
  }
  c->dag_hash = hash_dag(c);
  return c;
}

void t3_dag_stats(const T3Dag *dag, T3Stats *stats) {
  memset(stats, 0, sizeof *stats);
  if (dag == NULL) return;
  stats->bps = dag->bps; stats->nodes = dag->n; stats->pbs = dag->n_pbs;
  stats->lin = dag->n_lin; stats->pbs_depth = dag->out_depth;
  stats->depth_bound = dag->eff_bound; stats->max_val = dag->max_val_seen;
  stats->max_noise = dag->max_noise_seen; stats->dag_hash = dag->dag_hash;
}

static uint64_t pack_u64_blocks(const uint8_t *val, const int32_t *nodes) {
  uint64_t acc = 0u;
  uint32_t i;
  for (i = 0u; i < T3_AMOUNT_BLOCKS; i++)
    acc |= ((uint64_t)(val[nodes[i]] & 3u)) << (2u * i);
  return acc;
}

static int eval_nodes(const T3Dag *dag, uint8_t *val) {
  uint8_t luts[T3_LUT_COUNT][16];
  uint32_t i;
  for (i = 0u; i < T3_LUT_COUNT; i++) t3_lut_table((T3LutId)i, luts[i]);
  for (i = 0u; i < dag->n; i++) {
    RnNode nd = dag->nodes[i];
    switch (nd.op) {
      case RN_TRIVIAL: case RN_IN: break;
      case RN_ADD: {
        unsigned s = (unsigned)val[nd.a] + (unsigned)val[nd.b];
        if (s >= T3_PLAIN) return 0;
        val[i] = (uint8_t)s; break;
      }
      case RN_SCALE: {
        unsigned s = (unsigned)val[nd.a] * (unsigned)nd.imm;
        if (s >= T3_PLAIN) return 0;
        val[i] = (uint8_t)s; break;
      }
      case RN_PBS:
        if (val[nd.a] >= T3_PLAIN) return 0;
        val[i] = luts[nd.imm][val[nd.a]]; break;
    }
  }
  return 1;
}

int t3_dag_eval(const T3Dag *dag, const T3SwapIn *in, T3SwapOut *out) {
  uint8_t *val;
  uint32_t i;
  int has_floor, is_seal;
  if (dag == NULL || in == NULL || out == NULL || dag->circ == T3_CIRC_MASK) return 0;
  memset(out, 0, sizeof *out);
  val = (uint8_t *)malloc((size_t)dag->n);
  if (val == NULL) return 0;
  has_floor = dag->circ == T3_CIRC_SWAP_FLOOR || dag->circ == T3_CIRC_SWAP_FLOOR_SEAL;
  is_seal = dag->circ == T3_CIRC_SWAP_SEAL || dag->circ == T3_CIRC_SWAP_FLOOR_SEAL;
  for (i = 0u; i < dag->n; i++) if (dag->nodes[i].op == RN_TRIVIAL) val[i] = dag->nodes[i].imm;
  for (i = 0u; i < T3_AMOUNT_BLOCKS; i++) {
    val[dag->g[i]] = (uint8_t)((in->g >> (2u * i)) & 3u);
    val[dag->cap_w[i]] = (uint8_t)((in->cap >> (2u * i)) & 3u);
    val[dag->asset[i]] = (uint8_t)((in->asset >> (2u * i)) & 3u);
    val[dag->credit[i]] = (uint8_t)((in->credit >> (2u * i)) & 3u);
    val[dag->dx[i]] = (uint8_t)((in->dx >> (2u * i)) & 3u);
    val[dag->e[i]] = (uint8_t)((in->e >> (2u * i)) & 3u);
    val[dag->dy[i]] = (uint8_t)((in->dy >> (2u * i)) & 3u);
    val[dag->y2[i]] = (uint8_t)((in->y2 >> (2u * i)) & 3u);
    if (has_floor) val[dag->floor_v[i]] = (uint8_t)((in->floor_v >> (2u * i)) & 3u);
  }
  val[dag->side] = (uint8_t)(in->side & 1u);
  if (!eval_nodes(dag, val)) { free(val); return 0; }
  out->t0_prOk = val[dag->t0]; out->t1_cap = val[dag->t1]; out->t2_feeLo = val[dag->t2];
  out->t3_feeHi = val[dag->t3]; out->t4_sum = val[dag->t4]; out->t5_prodLo = val[dag->t5];
  out->t6_prodHi = val[dag->t6];
  out->t7_floor = has_floor ? val[dag->t7] : 1u;
  out->accept = val[dag->out_accept];
  if (is_seal) {
    out->out_asset = pack_u64_blocks(val, dag->out_asset);
    out->out_credit = pack_u64_blocks(val, dag->out_credit);
  }
  free(val);
  return 1;
}

int t3_dag_eval_mask(const T3Dag *dag, uint64_t c, uint64_t r, uint64_t *m_out) {
  uint8_t *val;
  uint32_t i;
  if (dag == NULL || m_out == NULL || dag->circ != T3_CIRC_MASK) return 0;
  val = (uint8_t *)malloc((size_t)dag->n);
  if (val == NULL) return 0;
  for (i = 0u; i < dag->n; i++) if (dag->nodes[i].op == RN_TRIVIAL) val[i] = dag->nodes[i].imm;
  for (i = 0u; i < T3_AMOUNT_BLOCKS; i++) {
    val[dag->asset[i]] = (uint8_t)((c >> (2u * i)) & 3u);
    val[dag->mask_r[i]] = (uint8_t)((r >> (2u * i)) & 3u);
  }
  if (!eval_nodes(dag, val)) { free(val); return 0; }
  *m_out = pack_u64_blocks(val, dag->out_mask);
  free(val);
  return 1;
}

/* Read-only accessors (contract in t3.h). */
uint32_t t3_dag_node_count(const T3Dag *dag) {
  return dag != NULL ? dag->n : 0u;
}

T3NodeOp t3_dag_node_op(const T3Dag *dag, uint32_t idx) {
  if (dag == NULL || idx >= dag->n) return T3_OP_TRIVIAL;
  switch (dag->nodes[idx].op) {
    case RN_TRIVIAL: return T3_OP_TRIVIAL;
    case RN_IN:      return T3_OP_IN;
    case RN_ADD:     return T3_OP_ADD;
    case RN_SCALE:   return T3_OP_SCALE;
    case RN_PBS:     return T3_OP_PBS;
  }
  return T3_OP_TRIVIAL;
}

int32_t t3_dag_node_a(const T3Dag *dag, uint32_t idx) {
  if (dag == NULL || idx >= dag->n) return -1;
  return dag->nodes[idx].a;
}

int32_t t3_dag_node_b(const T3Dag *dag, uint32_t idx) {
  if (dag == NULL || idx >= dag->n) return -1;
  return dag->nodes[idx].b;
}

uint8_t t3_dag_node_imm(const T3Dag *dag, uint32_t idx) {
  if (dag == NULL || idx >= dag->n) return 0u;
  return dag->nodes[idx].imm;
}

int t3_dag_mask_inputs(const T3Dag *dag, int32_t c_nodes[T3_AMOUNT_BLOCKS],
                       int32_t r_nodes[T3_AMOUNT_BLOCKS]) {
  if (dag == NULL || dag->circ != T3_CIRC_MASK || c_nodes == NULL || r_nodes == NULL) return 0;
  memcpy(c_nodes, dag->asset, sizeof dag->asset);
  memcpy(r_nodes, dag->mask_r, sizeof dag->mask_r);
  return 1;
}

int t3_dag_mask_outputs(const T3Dag *dag, int32_t m_nodes[T3_AMOUNT_BLOCKS]) {
  if (dag == NULL || dag->circ != T3_CIRC_MASK || m_nodes == NULL) return 0;
  memcpy(m_nodes, dag->out_mask, sizeof dag->out_mask);
  return 1;
}

void t3_dag_free(T3Dag *dag) { if (dag != NULL) { free(dag->nodes); free(dag); } }

/* Text IR (.t3), JSON manifest (.json), and serialized directory writes. */

typedef struct { char *data; size_t len, cap; int err; } T3Buf;

static void t3_printf(T3Buf *b, const char *fmt, ...) {
  va_list ap;
  int n;
  if (b->err) return;
  va_start(ap, fmt);
  n = vsnprintf(b->data + b->len, b->cap - b->len, fmt, ap);
  va_end(ap);
  if (n < 0 || (size_t)n >= b->cap - b->len) { b->err = 1; return; }
  b->len += (size_t)n;
}

static void emit_t3_ir(T3Buf *b, const T3Dag *dag, const char *name) {
  T3Stats st;
  uint32_t i;
  const char *ret_s = "swap_ok";
  t3_dag_stats(dag, &st);
  t3_printf(b, "# pontoon-t3-radix4-v1\ncircuit %s\n"
            "params V1_4_PARAM_MESSAGE_2_CARRY_2_KS_PBS_TUNIFORM_2M128\n"
            "width amount=64 wide=128 block_bits=2 plain_mod=%u max_noise=%u\n",
            name, T3_PLAIN, T3_MAX_NOISE);
  if (dag->circ != T3_CIRC_MASK)
    t3_printf(b, "const B:c64 = %llu\n", (unsigned long long)st.bps);
  switch (dag->circ) {
    case T3_CIRC_SWAP:
      t3_printf(b, "inputs g:r64 cap:r64 asset:r64 credit:r64 side:b1 dx:r64 e:r64 dy:r64 y2:r64\n"
                "outputs swap_ok:b1\n");
      ret_s = "swap_ok";
      break;
    case T3_CIRC_SWAP_FLOOR:
      t3_printf(b, "inputs g:r64 cap:r64 asset:r64 credit:r64 side:b1 dx:r64 e:r64 dy:r64 y2:r64 floor:r64\n"
                "outputs accept:b1\n");
      ret_s = "accept";
      break;
    case T3_CIRC_SWAP_SEAL:
      t3_printf(b, "inputs g:r64 cap:r64 asset:r64 credit:r64 side:b1 dx:r64 e:r64 dy:r64 y2:r64\n"
                "outputs swap_ok:b1 asset2:r64 credit2:r64\n");
      ret_s = "(swap_ok, asset2, credit2)";
      break;
    case T3_CIRC_SWAP_FLOOR_SEAL:
      t3_printf(b, "inputs g:r64 cap:r64 asset:r64 credit:r64 side:b1 dx:r64 e:r64 dy:r64 y2:r64 floor:r64\n"
                "outputs accept:b1 asset2:r64 credit2:r64\n");
      ret_s = "(accept, asset2, credit2)";
      break;
    case T3_CIRC_MASK:
      t3_printf(b, "inputs c:r64 r:r64\noutputs m:r64\n");
      ret_s = "m";
      break;
  }
  t3_printf(b, "stats nodes=%u pbs=%u lin=%u pbs_depth=%u depth_bound=%u max_val=%u max_noise=%u dag_hash=%016llx\n",
            st.nodes, st.pbs, st.lin, st.pbs_depth, st.depth_bound,
            st.max_val, st.max_noise, (unsigned long long)st.dag_hash);
  for (i = 0u; i < dag->step_count; i++)
    t3_printf(b, "  %s = %s  # pbs=%u depth=%u\n",
              dag->steps[i].lhs, dag->steps[i].expr, dag->steps[i].pbs, dag->steps[i].depth);
  t3_printf(b, "return %s\n", ret_s);
}

static void emit_t3_json(T3Buf *b, const T3Dag *dag, const char *name) {
  T3Stats st;
  t3_dag_stats(dag, &st);
  t3_printf(b, "{\"format\":\"pontoon-t3-radix4-v1\",\"circuit\":\"%s\","
            "\"params\":\"V1_4_PARAM_MESSAGE_2_CARRY_2_KS_PBS_TUNIFORM_2M128\","
            "\"amount_bits\":64,\"wide_bits\":128,\"block_bits\":2,\"plain_mod\":%u,"
            "\"max_noise_bound\":%u,\"bps\":%llu,\"nodes\":%u,\"pbs\":%u,\"lin\":%u,"
            "\"pbs_depth\":%u,\"depth_bound\":%u,\"max_val\":%u,\"max_noise\":%u,"
            "\"dag_hash\":\"%016llx\"}\n",
            name, T3_PLAIN, T3_MAX_NOISE, (unsigned long long)st.bps, st.nodes, st.pbs,
            st.lin, st.pbs_depth, st.depth_bound, st.max_val, st.max_noise, (unsigned long long)st.dag_hash);
}

static int write_bytes(const char *path, const T3Buf *b, Diag *diag) {
  FILE *f = fopen(path, "wb");
  size_t w;
  int ce;
  if (f == NULL) return diag_fail(diag, "IO", NULL, "cannot write '%s'", path);
  w = fwrite(b->data, 1u, b->len, f);
  ce = fclose(f);
  if (w != b->len || ce != 0) return diag_fail(diag, "IO", NULL, "cannot write '%s'", path);
  return 1;
}

static char *join_name(Arena *arena, const char *dir, const char *base, const char *ext) {
  size_t dl = strlen(dir), bl = strlen(base), el = strlen(ext);
  char *p;
  while (dl > 1u && dir[dl - 1u] == '/') dl--;
  p = arena_alloc(arena, dl + 1u + bl + el + 1u);
  if (p == NULL) return NULL;
  memcpy(p, dir, dl); p[dl] = '/';
  memcpy(p + dl + 1u, base, bl); memcpy(p + dl + 1u + bl, ext, el + 1u);
  return p;
}

static int check_reg_path(const char *path, Diag *diag) {
  struct stat st;
  if (lstat(path, &st) == 0 ? S_ISREG(st.st_mode) : errno == ENOENT) return 1;
  return diag_fail(diag, "IO", NULL, "cannot replace '%s'", path);
}

static int save_t3_project(Arena *arena, const char *dir, const char *name,
                           const T3Buf *ir_buf, const T3Buf *json_buf, Diag *diag) {
  char *ir_path = join_name(arena, dir, name, ".t3");
  char *js_path = join_name(arena, dir, name, ".json");
  char *tdir = join_name(arena, dir, ".langc-t3.XXXXXX", "");
  char *tir = NULL, *tjs = NULL, *bak = NULL;
  int fd, backed = 0, ok = 0;
  if (ir_path == NULL || js_path == NULL || tdir == NULL)
    return diag_fail(diag, "OOM", NULL, "no memory for T3 output paths");
  fd = open(dir, O_RDONLY | O_DIRECTORY);
  if (fd < 0) return diag_fail(diag, "IO", NULL, "cannot open '%s'", dir);
  if (flock(fd, LOCK_EX) != 0 || mkdtemp(tdir) == NULL) {
    close(fd); return diag_fail(diag, "IO", NULL, "cannot prepare output in '%s'", dir);
  }
  tir = join_name(arena, tdir, name, ".t3");
  tjs = join_name(arena, tdir, name, ".json");
  bak = join_name(arena, tdir, "previous.json", "");
  if (tir == NULL || tjs == NULL || bak == NULL) {
    diag_fail(diag, "OOM", NULL, "no memory for T3 temporary paths"); goto done;
  }
  if (!check_reg_path(ir_path, diag) || !check_reg_path(js_path, diag) ||
      !write_bytes(tir, ir_buf, diag) || !write_bytes(tjs, json_buf, diag)) goto done;
  if (link(js_path, bak) == 0) backed = 1;
  else if (errno != ENOENT) { diag_fail(diag, "IO", NULL, "cannot save previous '%s'", js_path); goto done; }
  if (rename(tjs, js_path) != 0) { diag_fail(diag, "IO", NULL, "cannot replace '%s'", js_path); goto done; }
  if (rename(tir, ir_path) != 0) {
    int rest = backed ? rename(bak, js_path) : unlink(js_path);
    if (rest != 0 && backed) { diag_fail(diag, "IO", NULL, "cannot replace '%s' or restore '%s'", ir_path, bak); bak = NULL; }
    else diag_fail(diag, "IO", NULL, "cannot replace '%s'", ir_path);
    goto done;
  }
  ok = 1;
done:
  if (tir != NULL) unlink(tir);
  if (tjs != NULL) unlink(tjs);
  if (bak != NULL) unlink(bak);
  rmdir(tdir); close(fd);
  return ok;
}

int t3_export(Arena *arena, const Machine *m, const char *name, uint32_t depth_bound,
              const char *out_dir, FILE *out, Diag *diag) {
  T3CircuitId circ;
  uint64_t bps = 0u;
  T3Dag *dag;
  T3Buf ir_buf, js_buf;
  if (!lookup_circuit(name, &circ)) {
    diag_fail(diag, "USAGE", NULL, "unknown t3 circuit '%s'", name == NULL ? "" : name); return 2;
  }
  if (!check_domain_t3(m, circ, &bps, diag)) return 1;
  dag = t3_dag_build(name, bps, depth_bound, diag);
  if (dag == NULL) return (diag != NULL && diag->set && strcmp(diag->code, "OOM") == 0) ? 2 : 1;
  ir_buf.data = arena_alloc(arena, T3_IR_CAP); ir_buf.len = 0u; ir_buf.cap = T3_IR_CAP; ir_buf.err = 0;
  if (ir_buf.data == NULL) { t3_dag_free(dag); diag_fail(diag, "OOM", NULL, "no memory for T3 IR"); return 2; }
  emit_t3_ir(&ir_buf, dag, name);
  if (ir_buf.err) { t3_dag_free(dag); diag_fail(diag, "OOM", NULL, "T3 IR exceeds buffer capacity"); return 2; }
  if (out_dir == NULL) {
    size_t w = ir_buf.len == 0u ? 0u : fwrite(ir_buf.data, 1u, ir_buf.len, out);
    t3_dag_free(dag);
    if (w != ir_buf.len || fflush(out) != 0 || ferror(out)) { diag_fail(diag, "IO", NULL, "cannot write T3 IR"); return 2; }
    return 0;
  }
  js_buf.data = arena_alloc(arena, T3_JSON_CAP); js_buf.len = 0u; js_buf.cap = T3_JSON_CAP; js_buf.err = 0;
  if (js_buf.data == NULL) { t3_dag_free(dag); diag_fail(diag, "OOM", NULL, "no memory for T3 manifest"); return 2; }
  emit_t3_json(&js_buf, dag, name);
  t3_dag_free(dag);
  if (js_buf.err) { diag_fail(diag, "OOM", NULL, "T3 manifest exceeds buffer capacity"); return 2; }
  return save_t3_project(arena, out_dir, name, &ir_buf, &js_buf, diag) ? 0 : 2;
}
