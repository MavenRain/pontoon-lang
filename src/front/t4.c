/* The T4 Bristol Fashion Boolean circuit exporter (S15, Q-S15-1 (a) to
   Q-S15-3 (a), Q-S0-24 (a), Q-S1-7 (a), Q-S0-20 (a)):
   - Pure {AND, XOR, INV} canonical COSIC Bristol Fashion, LSB-first wire order,
     strict SSA topological numbering (out = N_in + gate_idx, in0 != in1).
   - Non-restoring binary division + Dadda 3:2/2:2 multiply with 1-AND Free-XOR
     full/half adders for `quote-leg` (single-leg swap witness) and `quote`
     (two-leg joint quote + credit link B2 + slippage floor qtT9).
   - Exact-width binary adder tree for `tally` (bounded by LIST_BOUNDS Members,
     threshold floor t >= tMin).
   - Structural FNV-1a Core fingerprinting (`T4_DRIFT`) and serialized atomic
     directory export (`flock` + `mkdtemp` + backup/rollback). */
#define _POSIX_C_SOURCE 200809L
#define _DARWIN_C_SOURCE 1

#include "front/t4.h"

#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

enum {
  T4_JSON_CAP = 4096u,
  T4_STREAM_BUF = 16384u,
  T4_MAX_INPUTS = 136u,
  T4_MAX_OUTPUTS = 16u
};

typedef enum {
  T4_GATE_AND = 0,
  T4_GATE_XOR = 1,
  T4_GATE_INV = 2
} T4GateOp;

typedef struct {
  uint8_t op;
  uint32_t in0;
  uint32_t in1;
  uint32_t out;
} T4Gate;

typedef struct {
  T4CircuitId circ;
  uint64_t bps;
  uint64_t t_min;
  uint32_t ballot_bound;
  uint32_t n_in;
  uint32_t n_out;
  uint32_t niv;
  uint32_t nov;
  uint32_t in_w[T4_MAX_INPUTS];
  uint32_t out_w[T4_MAX_OUTPUTS];
  uint32_t n_wires;
  uint32_t n_gates;
  uint32_t cap_gates;
  T4Gate *gates;
  uint32_t w_zero;
  uint32_t w_one;
  int has_consts;
  int failed;
  uint32_t n_and;
  uint32_t n_xor;
  uint32_t n_inv;
  uint32_t and_depth;
} T4Builder;

typedef struct {
  char *data;
  size_t len;
  size_t cap;
  int err;
} T4Buf;

static int lookup_circuit(const char *name, T4CircuitId *out) {
  if (name == NULL) return 0;
  if (strcmp(name, "quote") == 0) { if (out != NULL) *out = T4_CIRC_QUOTE; return 1; }
  if (strcmp(name, "quote-leg") == 0) { if (out != NULL) *out = T4_CIRC_QUOTE_LEG; return 1; }
  if (strcmp(name, "tally") == 0) { if (out != NULL) *out = T4_CIRC_TALLY; return 1; }
  return 0;
}

int t4_find_circuit(const char *name) { return lookup_circuit(name, NULL); }

static void t4_printf(T4Buf *b, const char *fmt, ...) {
  va_list ap;
  int n;
  if (b->err) return;
  va_start(ap, fmt);
  n = vsnprintf(b->data + b->len, b->cap - b->len, fmt, ap);
  va_end(ap);
  if (n < 0 || (size_t)n >= b->cap - b->len) { b->err = 1; return; }
  b->len += (size_t)n;
}

/* DL Core structural validation (FNV-1a fingerprints, matching src/front/t3.c). */

static const DefInfo *find_def(const Machine *m, const char *name) {
  uint32_t i;
  for (i = 0u; m != NULL && m->defs != NULL && i < m->def_count; i++) {
    if (strcmp(m->defs[i].name, name) == 0) return &m->defs[i];
  }
  return NULL;
}

static int find_family_id(const Machine *m, const char *name, uint32_t *id_out) {
  uint32_t i;
  for (i = 0u; m != NULL && m->families != NULL && i < m->family_count; i++) {
    if (strcmp(m->families[i].name, name) == 0) {
      if (id_out != NULL) *id_out = i;
      return 1;
    }
  }
  return 0;
}

static uint64_t fnv1a_u64(uint64_t h, uint64_t v) {
  unsigned i;
  for (i = 0u; i < 8u; i++) { h ^= (v >> (8u * i)) & 0xffu; h *= 1099511628211ULL; }
  return h;
}

static uint64_t fnv1a_bytes(uint64_t h, const void *buf, size_t len) {
  const unsigned char *p = (const unsigned char *)buf;
  size_t i;
  for (i = 0u; i < len; i++) { h ^= p[i]; h *= 1099511628211ULL; }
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
  uint32_t i, j;
  h = hash_name(h, f->name);
  h = fnv1a_u64(h, f->ctor_count);
  for (i = 0u; i < f->ctor_count; i++) {
    const CtorInfo *ctor = &m->ctors[f->first_ctor + i];
    h = hash_name(h, ctor->name);
    h = fnv1a_u64(h, ctor->field_count);
    for (j = 0u; j < ctor->field_count; j++)
      h = hash_name(h, ctor->fields[j].name);
  }
  return h;
}

static uint64_t hash_core(const Machine *m, uint64_t h, const Core *t,
                          const char *skip_global, uint32_t depth) {
  uint32_t i;
  if (t == NULL) return fnv1a_u64(h, 0u);
  if (depth == 0u || h == 0u) return 0u;
  h = fnv1a_u64(h, (uint64_t)t->kind + 1u);
  if (t->kind == CORE_GLOBAL) {
    const DefInfo *d = &m->defs[t->index];
    h = hash_name(h, d->name);
    if (skip_global != NULL && strcmp(d->name, skip_global) == 0) return h;
    return hash_core(m, h, d->body, skip_global, depth - 1u);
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
  h = hash_core(m, h, t->a, skip_global, depth - 1u);
  h = hash_core(m, h, t->b, skip_global, depth - 1u);
  if (h == 0u) return 0u;
  h = fnv1a_u64(h, t->argc);
  for (i = 0u; i < t->argc && h != 0u; i++)
    h = hash_core(m, h, t->args[i], skip_global, depth - 1u);
  return h;
}

static int check_shape(const Machine *m, const Core *term, const char *name,
                       const char *skip_global, uint64_t expected_hash, Diag *diag) {
  uint64_t actual_hash = hash_core(m, 14695981039346656037ULL, term, skip_global, 256u);
  if (term == NULL || actual_hash == 0u || actual_hash != expected_hash)
    return diag_fail(diag, "T4_DRIFT", name, "%s differs from the T4 circuit definition (%016llx)",
                     name, (unsigned long long)actual_hash);
  return 1;
}

static int read_box_nat(const Machine *m, const char *def_name, const char *fam_name,
                        const char *ctor_name, uint64_t *val_out, Diag *diag) {
  const DefInfo *d = find_def(m, def_name);
  const Core *body = (d == NULL) ? NULL : d->body;
  if (body == NULL || body->kind != CORE_OP || body->op != OP_CTOR ||
      strcmp(m->ctors[body->inst].name, ctor_name) != 0 ||
      strcmp(m->families[m->ctors[body->inst].family].name, fam_name) != 0 ||
      body->argc != 1u || body->args[0]->kind != CORE_NAT || body->args[0]->nat == 0u)
    return diag_fail(diag, "T4_DRIFT", def_name, "cannot read nonzero domain constant %s", def_name);
  *val_out = body->args[0]->nat;
  return 1;
}

/* Pin expected Core hashes (pmFloor re-pinned in S23 per Q-S23-8 (a) after adding pmBatch). */
#define T4_HASH_PROK    0xfeee5df466f755e8ULL
#define T4_HASH_SWAP    0x3050772a0e31f6cdULL
#define T4_HASH_QUOTE   0xb37db457e8f55ae3ULL
#define T4_HASH_PMFLOOR 0xe15c80d9fdd4d0ecULL
#define T4_HASH_BALLOT  0xcd589fb00f59c27bULL
#define T4_HASH_HTLE    0xd8a583d9fd5ed533ULL

static int check_domain_t4(const Machine *m, T4CircuitId circ, uint64_t *bps_out,
                           uint64_t *tmin_out, uint32_t *bound_out, Diag *diag) {
  uint32_t fid = 0u, i;
  *bps_out = 0u; *tmin_out = 0u; *bound_out = 0u;
  if (circ == T4_CIRC_QUOTE || circ == T4_CIRC_QUOTE_LEG) {
    const Core *pr_ok = NULL;
    if (!read_box_nat(m, "bps", "Amount", "amountOf", bps_out, diag)) return 0;
    if (find_family_id(m, "PoolRule", &fid) && m->families[fid].ctor_count == 1u) {
      const CtorInfo *ctor = &m->ctors[m->families[fid].first_ctor];
      for (i = 0u; i < ctor->field_count; i++)
        if (strcmp(ctor->fields[i].name, "prOk") == 0) pr_ok = ctor->fields[i].type;
    }
    if (!check_shape(m, pr_ok, "PoolRule.prOk", "bps", T4_HASH_PROK, diag)) return 0;
    if (circ == T4_CIRC_QUOTE_LEG) {
      const DefInfo *sw = find_def(m, "swap");
      if (!check_shape(m, sw == NULL ? NULL : sw->body, "swap", "bps", T4_HASH_SWAP, diag)) return 0;
    } else {
      const DefInfo *qt = find_def(m, "quote");
      if (!check_shape(m, qt == NULL ? NULL : qt->body, "quote", "bps", T4_HASH_QUOTE, diag)) return 0;
    }
    return 1;
  }
  /* T4_CIRC_TALLY */
  {
    uint32_t mid = 0u, bid = 0u, pid = 0u, mb = 0u;
    const Core *pm_floor = NULL;
    const DefInfo *ht_le = find_def(m, "htLe");
    const CtorInfo *ballot;
    uint64_t bh;
    if (!read_box_nat(m, "tMin", "Height", "heightOf", tmin_out, diag)) return 0;
    if (!find_family_id(m, "Members", &mid))
      return diag_fail(diag, "T4_DRIFT", "Members", "missing domain family Members");
    mb = family_bound(m, mid);
    if (mb == 0u || mb > T4_MAX_BALLOTS)
      return diag_fail(diag, "T4_DRIFT", "Members", "Members bound %u out of range", mb);
    if (!find_family_id(m, "Ballot", &bid) || m->families[bid].ctor_count != 1u ||
        m->families[bid].param_count != 0u || m->families[bid].index_count != 0u)
      return diag_fail(diag, "T4_DRIFT", "Ballot", "expected one constructor for non-indexed Ballot");
    ballot = &m->ctors[m->families[bid].first_ctor];
    bh = hash_family(m, 14695981039346656037ULL, bid);
    for (i = 0u; i < ballot->field_count; i++)
      bh = hash_core(m, bh, ballot->fields[i].type, NULL, 256u);
    if (bh != T4_HASH_BALLOT)
      return diag_fail(diag, "T4_DRIFT", "Ballot", "Ballot differs from the T4 circuit definition (%016llx)",
                       (unsigned long long)bh);
    if (find_family_id(m, "Params", &pid) && m->families[pid].ctor_count == 1u) {
      const CtorInfo *ctor = &m->ctors[m->families[pid].first_ctor];
      for (i = 0u; i < ctor->field_count; i++)
        if (strcmp(ctor->fields[i].name, "pmFloor") == 0) pm_floor = ctor->fields[i].type;
    }
    if (!check_shape(m, pm_floor, "Params.pmFloor", "tMin", T4_HASH_PMFLOOR, diag)) return 0;
    if (!check_shape(m, ht_le == NULL ? NULL : ht_le->body, "htLe", "tMin", T4_HASH_HTLE, diag)) return 0;
    *bound_out = mb;
    return 1;
  }
}

/* Pure {AND, XOR, INV} Bristol Fashion circuit builder. */

static void b_init(T4Builder *b, T4CircuitId circ, uint32_t niv, const uint32_t *in_w,
                   uint32_t nov, const uint32_t *out_w) {
  uint32_t i, s = 0u;
  memset(b, 0, sizeof *b);
  b->circ = circ;
  b->niv = niv;
  b->nov = nov;
  for (i = 0u; i < niv; i++) { b->in_w[i] = in_w[i]; s += in_w[i]; }
  b->n_in = s;
  s = 0u;
  for (i = 0u; i < nov; i++) { b->out_w[i] = out_w[i]; s += out_w[i]; }
  b->n_out = s;
  b->n_wires = b->n_in;
  b->cap_gates = 16384u;
  b->gates = (T4Gate *)malloc((size_t)b->cap_gates * sizeof(T4Gate));
  if (b->gates == NULL) b->failed = 1;
}

static void b_free(T4Builder *b) { free(b->gates); b->gates = NULL; }

static uint32_t b_push(T4Builder *b, T4GateOp op, uint32_t in0, uint32_t in1) {
  uint32_t out;
  if (b->failed) return 0u;
  if (op != T4_GATE_INV && in0 == in1) { b->failed = 1; return 0u; }
  if (b->n_gates >= b->cap_gates) {
    uint32_t ncap = b->cap_gates * 2u;
    T4Gate *ng = (T4Gate *)realloc(b->gates, (size_t)ncap * sizeof(T4Gate));
    if (ng == NULL) { b->failed = 1; return 0u; }
    b->gates = ng;
    b->cap_gates = ncap;
  }
  out = b->n_wires++;
  b->gates[b->n_gates].op = (uint8_t)op;
  b->gates[b->n_gates].in0 = in0;
  b->gates[b->n_gates].in1 = in1;
  b->gates[b->n_gates].out = out;
  b->n_gates++;
  return out;
}

static uint32_t g_and(T4Builder *b, uint32_t x, uint32_t y) { return b_push(b, T4_GATE_AND, x, y); }
static uint32_t g_xor(T4Builder *b, uint32_t x, uint32_t y) { return b_push(b, T4_GATE_XOR, x, y); }
static uint32_t g_inv(T4Builder *b, uint32_t x) { return b_push(b, T4_GATE_INV, x, 0u); }

static void b_ensure_consts(T4Builder *b) {
  uint32_t inv0;
  if (b->has_consts) return;
  inv0 = g_inv(b, 0u);
  b->w_one = g_xor(b, 0u, inv0);
  b->w_zero = g_inv(b, b->w_one);
  b->has_consts = 1;
}

static uint32_t g_zero(T4Builder *b) { b_ensure_consts(b); return b->w_zero; }
static uint32_t g_one(T4Builder *b) { b_ensure_consts(b); return b->w_one; }

static uint32_t g_and_c(T4Builder *b, uint32_t x, uint32_t y) {
  if (b->has_consts) {
    if (x == b->w_zero || y == b->w_zero) return b->w_zero;
    if (x == b->w_one) return y;
    if (y == b->w_one) return x;
  }
  if (x == y) return x;
  return g_and(b, x, y);
}

static uint32_t g_xor_c(T4Builder *b, uint32_t x, uint32_t y) {
  if (b->has_consts) {
    if (x == b->w_zero) return y;
    if (y == b->w_zero) return x;
    if (x == b->w_one) return g_inv(b, y);
    if (y == b->w_one) return g_inv(b, x);
  }
  if (x == y) return g_zero(b);
  return g_xor(b, x, y);
}

static uint32_t g_inv_c(T4Builder *b, uint32_t x) {
  if (b->has_consts) {
    if (x == b->w_zero) return b->w_one;
    if (x == b->w_one) return b->w_zero;
  }
  return g_inv(b, x);
}

static uint32_t g_or_c(T4Builder *b, uint32_t x, uint32_t y) {
  if (b->has_consts) {
    if (x == b->w_one || y == b->w_one) return b->w_one;
    if (x == b->w_zero) return y;
    if (y == b->w_zero) return x;
  }
  if (x == y) return x;
  return g_inv(b, g_and(b, g_inv(b, x), g_inv(b, y)));
}

static uint32_t g_copy_out(T4Builder *b, uint32_t w) {
  b_ensure_consts(b);
  if (w == b->w_zero) return g_inv(b, b->w_one);
  if (w == b->w_one) return g_inv(b, b->w_zero);
  return g_xor(b, w, b->w_zero);
}

static void fa1(T4Builder *b, uint32_t a, uint32_t bv, uint32_t cin,
                uint32_t *sum, uint32_t *cout) {
  uint32_t t1 = g_xor_c(b, a, cin);
  uint32_t t2 = g_xor_c(b, bv, cin);
  uint32_t m = g_and_c(b, t1, t2);
  *sum = g_xor_c(b, t1, bv);
  *cout = g_xor_c(b, m, cin);
}

static void ha1(T4Builder *b, uint32_t a, uint32_t bv,
                uint32_t *sum, uint32_t *cout) {
  *sum = g_xor_c(b, a, bv);
  *cout = g_and_c(b, a, bv);
}

static uint32_t mux1(T4Builder *b, uint32_t sel, uint32_t t, uint32_t f) {
  if (t == f) return t;
  return g_xor_c(b, g_and_c(b, g_xor_c(b, t, f), sel), f);
}

static void mux_vec(T4Builder *b, uint32_t sel, const uint32_t *t, const uint32_t *f,
                    uint32_t *out, uint32_t w) {
  uint32_t i;
  for (i = 0u; i < w; i++) out[i] = mux1(b, sel, t[i], f[i]);
}

static void add_vec(T4Builder *b, const uint32_t *a, const uint32_t *bv,
                    uint32_t cin, uint32_t *out, uint32_t *cout_out, uint32_t w) {
  uint32_t i, c = cin;
  for (i = 0u; i < w; i++) {
    uint32_t s, nc;
    fa1(b, a[i], bv[i], c, &s, &nc);
    if (out != NULL) out[i] = s;
    c = nc;
  }
  if (cout_out != NULL) *cout_out = c;
}

static void sub_vec(T4Builder *b, const uint32_t *a, const uint32_t *bv,
                    uint32_t *out, uint32_t *ge_out, uint32_t w) {
  uint32_t i, c = g_one(b);
  for (i = 0u; i < w; i++) {
    uint32_t s, nc;
    fa1(b, a[i], g_inv_c(b, bv[i]), c, &s, &nc);
    if (out != NULL) out[i] = s;
    c = nc;
  }
  if (ge_out != NULL) *ge_out = c;
}

static uint32_t cmp_le(T4Builder *b, const uint32_t *a, const uint32_t *bv, uint32_t w) {
  uint32_t ge = 0u;
  sub_vec(b, bv, a, NULL, &ge, w);
  return ge;
}

static uint32_t cmp_le_const(T4Builder *b, const uint32_t *a, uint64_t cv, uint32_t w) {
  uint32_t cbits[64], i;
  for (i = 0u; i < w; i++) cbits[i] = ((cv >> i) & 1u) ? g_one(b) : g_zero(b);
  return cmp_le(b, a, cbits, w);
}

static uint32_t cmp_ge_const(T4Builder *b, const uint32_t *a, uint64_t cv, uint32_t w) {
  uint32_t cbits[64], i;
  for (i = 0u; i < w; i++) cbits[i] = ((cv >> i) & 1u) ? g_one(b) : g_zero(b);
  return cmp_le(b, cbits, a, w);
}

static uint32_t or_tree(T4Builder *b, const uint32_t *bits, uint32_t w) {
  uint32_t cur[128], i, n = w;
  if (w == 0u) return g_zero(b);
  for (i = 0u; i < w; i++) cur[i] = bits[i];
  while (n > 1u) {
    uint32_t nxt = 0u;
    for (i = 0u; i + 1u < n; i += 2u) cur[nxt++] = g_or_c(b, cur[i], cur[i + 1u]);
    if (n & 1u) cur[nxt++] = cur[n - 1u];
    n = nxt;
  }
  return cur[0];
}

typedef struct {
  uint32_t w[256];
  uint32_t head;
  uint32_t tail;
} T4ColQ;

static uint32_t col_len(const T4ColQ *q) { return q->tail - q->head; }
static void col_push(T4Builder *b, T4ColQ *q, uint32_t wire) {
  if (col_len(q) >= 255u) { b->failed = 1; return; }
  q->w[(q->tail++) & 255u] = wire;
}
static uint32_t col_pop(T4ColQ *q) { return q->w[(q->head++) & 255u]; }

static void mul_dadda(T4Builder *b, const uint32_t *a, uint32_t aw,
                      const uint32_t *bv, uint32_t bw, uint32_t *out) {
  static const uint32_t dseq[] = {2u, 3u, 4u, 6u, 9u, 13u, 19u, 28u, 42u, 63u, 94u};
  T4ColQ cols[128];
  uint32_t out_w = aw + bw;
  uint32_t i, j, c, maxh = 0u;
  int st;
  uint32_t row0[128], row1[128];

  for (c = 0u; c < out_w; c++) { cols[c].head = 0u; cols[c].tail = 0u; }
  for (i = 0u; i < aw; i++)
    for (j = 0u; j < bw; j++)
      col_push(b, &cols[i + j], g_and_c(b, a[i], bv[j]));
  for (c = 0u; c < out_w; c++)
    if (col_len(&cols[c]) > maxh) maxh = col_len(&cols[c]);
  st = (int)(sizeof dseq / sizeof dseq[0]) - 1;
  while (st >= 0 && dseq[st] >= maxh) st--;
  for (; st >= 0; st--) {
    uint32_t target = dseq[st];
    for (c = 0u; c < out_w; c++) {
      while (col_len(&cols[c]) > target) {
        uint32_t s, co;
        if (col_len(&cols[c]) == target + 1u) {
          uint32_t u = col_pop(&cols[c]), v = col_pop(&cols[c]);
          ha1(b, u, v, &s, &co);
        } else {
          uint32_t u = col_pop(&cols[c]), v = col_pop(&cols[c]), w = col_pop(&cols[c]);
          fa1(b, u, v, w, &s, &co);
        }
        col_push(b, &cols[c], s);
        if (c + 1u < out_w) col_push(b, &cols[c + 1u], co);
      }
    }
  }
  for (c = 0u; c < out_w; c++) {
    uint32_t n = col_len(&cols[c]);
    row0[c] = (n >= 1u) ? col_pop(&cols[c]) : g_zero(b);
    row1[c] = (n >= 2u) ? col_pop(&cols[c]) : g_zero(b);
  }
  add_vec(b, row0, row1, g_zero(b), out, NULL, out_w);
}

static void div_nonrestoring(T4Builder *b, const uint32_t *N, uint32_t nw_hi,
                             uint32_t q_bits, const uint32_t *D, uint32_t dw,
                             uint32_t *q) {
  uint32_t R[65], A[65], Rn[65];
  uint32_t i, k, s = g_zero(b);
  for (i = 0u; i < dw; i++) R[i] = (i < nw_hi) ? N[q_bits + i] : g_zero(b);
  for (k = q_bits; k > 0u; k--) {
    uint32_t sub = g_inv_c(b, s);
    uint32_t c = sub;
    A[0] = N[k - 1u];
    for (i = 0u; i < dw; i++) A[i + 1u] = R[i];
    for (i = 0u; i < dw; i++) {
      uint32_t bi = g_xor_c(b, D[i], sub);
      uint32_t sum, nc;
      fa1(b, A[i], bi, c, &sum, &nc);
      Rn[i] = sum;
      c = nc;
    }
    s = g_xor_c(b, g_xor_c(b, A[dw], sub), c);
    q[k - 1u] = g_inv_c(b, s);
    for (i = 0u; i < dw; i++) R[i] = Rn[i];
  }
}

static uint32_t bitlen_u64(uint64_t v) {
  uint32_t n = 0u;
  while (v != 0u) { n++; v >>= 1u; }
  return n;
}

static uint32_t ctz_u64(uint64_t v) {
  uint32_t n = 0u;
  if (v == 0u) return 64u;
  while ((v & 1u) == 0u) { n++; v >>= 1u; }
  return n;
}

static void emit_swap_leg_core(T4Builder *b, uint64_t B,
                               const uint32_t *g, const uint32_t *cap,
                               const uint32_t *x, const uint32_t *y,
                               const uint32_t *dx,
                               uint32_t *ok_out, uint32_t *e_out,
                               uint32_t *dy_out, uint32_t *y2_out) {
  uint32_t W = T4_WIDTH;
  uint32_t pr_ok, ov_xdx = 0u, cap_ok, ov_xe = 0u, d_nz;
  uint32_t s_xdx[64], D[64], Dm1[64], D_lo128[128], xy[128], N[128], one_vec[64];
  uint32_t g_bits = bitlen_u64(B);
  uint32_t tz = ctz_u64(B);
  uint64_t B_odd = B >> tz;
  uint32_t b_odd_bits = bitlen_u64(B_odd);
  uint32_t P[128], B_odd_wires[64], i;

  if (g_bits > W) g_bits = W;
  pr_ok = cmp_le_const(b, g, B, W);
  add_vec(b, x, dx, g_zero(b), s_xdx, &ov_xdx, W);
  cap_ok = g_and_c(b, g_inv_c(b, ov_xdx), cmp_le(b, s_xdx, cap, W));

  mul_dadda(b, dx, W, g, g_bits, P);
  for (i = 0u; i < b_odd_bits; i++)
    B_odd_wires[i] = ((B_odd >> i) & 1u) ? g_one(b) : g_zero(b);
  if (B_odd == 1u) {
    for (i = 0u; i < W; i++) e_out[i] = (i + tz < W + g_bits) ? P[i + tz] : g_zero(b);
  } else {
    div_nonrestoring(b, P + tz, g_bits - tz, W, B_odd_wires, b_odd_bits, e_out);
  }

  add_vec(b, x, e_out, g_zero(b), D, &ov_xe, W);
  d_nz = or_tree(b, D, W);

  mul_dadda(b, x, W, y, W, xy);
  one_vec[0] = g_one(b);
  for (i = 1u; i < W; i++) one_vec[i] = g_zero(b);
  sub_vec(b, D, one_vec, Dm1, NULL, W);
  for (i = 0u; i < W; i++) D_lo128[i] = Dm1[i];
  for (i = W; i < 2u * W; i++) D_lo128[i] = g_zero(b);
  add_vec(b, xy, D_lo128, g_zero(b), N, NULL, 2u * W);

  div_nonrestoring(b, N, W, W, D, W, y2_out);
  sub_vec(b, y, y2_out, dy_out, NULL, W);

  *ok_out = g_and_c(b, g_and_c(b, pr_ok, cap_ok), g_and_c(b, g_inv_c(b, ov_xe), d_nz));
}

static void build_quote_leg(T4Builder *b, uint64_t B) {
  uint32_t W = T4_WIDTH, i, off = 0u;
  uint32_t in_w[6] = {T4_WIDTH, T4_WIDTH, T4_WIDTH, T4_WIDTH, 1u, T4_WIDTH};
  uint32_t out_w[4] = {1u, T4_WIDTH, T4_WIDTH, T4_WIDTH};
  uint32_t g[64], cap[64], asset[64], credit[64], side, dx[64];
  uint32_t x[64], y[64], ok, e[64], dy[64], y2[64];
  b_init(b, T4_CIRC_QUOTE_LEG, 6u, in_w, 4u, out_w);
  b->bps = B;
  for (i = 0u; i < W; i++) g[i] = off++;
  for (i = 0u; i < W; i++) cap[i] = off++;
  for (i = 0u; i < W; i++) asset[i] = off++;
  for (i = 0u; i < W; i++) credit[i] = off++;
  side = off++;
  for (i = 0u; i < W; i++) dx[i] = off++;
  mux_vec(b, side, credit, asset, x, W);
  mux_vec(b, side, asset, credit, y, W);
  emit_swap_leg_core(b, B, g, cap, x, y, dx, &ok, e, dy, y2);
  for (i = 0u; i < W; i++) e[i] = g_and_c(b, e[i], ok);
  for (i = 0u; i < W; i++) dy[i] = g_and_c(b, dy[i], ok);
  for (i = 0u; i < W; i++) y2[i] = g_and_c(b, y2[i], ok);
  (void)g_copy_out(b, ok);
  for (i = 0u; i < W; i++) (void)g_copy_out(b, e[i]);
  for (i = 0u; i < W; i++) (void)g_copy_out(b, dy[i]);
  for (i = 0u; i < W; i++) (void)g_copy_out(b, y2[i]);
}

static void build_quote(T4Builder *b, uint64_t B) {
  uint32_t W = T4_WIDTH, i, off = 0u;
  uint32_t in_w[10], out_w[7];
  uint32_t gs[64], caps[64], sa[64], sc[64], gd[64], capd[64], da[64], dc[64], dx[64], flr[64];
  uint32_t ok_s, es[64], dys[64], y2s[64], ok_d, ed[64], dyd[64], y2d[64], flr_ok, ok;
  for (i = 0u; i < 10u; i++) in_w[i] = W;
  out_w[0] = 1u;
  for (i = 1u; i < 7u; i++) out_w[i] = W;
  b_init(b, T4_CIRC_QUOTE, 10u, in_w, 7u, out_w);
  b->bps = B;
  for (i = 0u; i < W; i++) gs[i] = off++;
  for (i = 0u; i < W; i++) caps[i] = off++;
  for (i = 0u; i < W; i++) sa[i] = off++;
  for (i = 0u; i < W; i++) sc[i] = off++;
  for (i = 0u; i < W; i++) gd[i] = off++;
  for (i = 0u; i < W; i++) capd[i] = off++;
  for (i = 0u; i < W; i++) da[i] = off++;
  for (i = 0u; i < W; i++) dc[i] = off++;
  for (i = 0u; i < W; i++) dx[i] = off++;
  for (i = 0u; i < W; i++) flr[i] = off++;
  emit_swap_leg_core(b, B, gs, caps, sa, sc, dx, &ok_s, es, dys, y2s);
  emit_swap_leg_core(b, B, gd, capd, dc, da, dys, &ok_d, ed, dyd, y2d);
  flr_ok = cmp_le(b, flr, dyd, W);
  ok = g_and_c(b, g_and_c(b, ok_s, ok_d), flr_ok);
  for (i = 0u; i < W; i++) es[i] = g_and_c(b, es[i], ok);
  for (i = 0u; i < W; i++) dys[i] = g_and_c(b, dys[i], ok);
  for (i = 0u; i < W; i++) y2s[i] = g_and_c(b, y2s[i], ok);
  for (i = 0u; i < W; i++) ed[i] = g_and_c(b, ed[i], ok);
  for (i = 0u; i < W; i++) dyd[i] = g_and_c(b, dyd[i], ok);
  for (i = 0u; i < W; i++) y2d[i] = g_and_c(b, y2d[i], ok);
  (void)g_copy_out(b, ok);
  for (i = 0u; i < W; i++) (void)g_copy_out(b, es[i]);
  for (i = 0u; i < W; i++) (void)g_copy_out(b, dys[i]);
  for (i = 0u; i < W; i++) (void)g_copy_out(b, y2s[i]);
  for (i = 0u; i < W; i++) (void)g_copy_out(b, ed[i]);
  for (i = 0u; i < W; i++) (void)g_copy_out(b, dyd[i]);
  for (i = 0u; i < W; i++) (void)g_copy_out(b, y2d[i]);
}

static void build_tally(T4Builder *b, uint32_t M, uint64_t t_min) {
  uint32_t W = T4_WIDTH, i, j, off = 0u, cur_n, cur_w;
  uint32_t in_w[T4_MAX_INPUTS], out_w[1] = {1u};
  uint32_t tv[64], acc[T4_MAX_BALLOTS][72];
  uint32_t t_ok, hi_nz, lo_ge, passed;
  in_w[0] = W;
  for (i = 0u; i < M; i++) { in_w[1u + 2u * i] = 1u; in_w[2u + 2u * i] = W; }
  b_init(b, T4_CIRC_TALLY, 1u + 2u * M, in_w, 1u, out_w);
  b->t_min = t_min;
  b->ballot_bound = M;
  for (j = 0u; j < W; j++) tv[j] = off++;
  for (i = 0u; i < M; i++) {
    uint32_t vbit = off++;
    for (j = 0u; j < W; j++) acc[i][j] = g_and_c(b, off++, vbit);
  }
  cur_n = M; cur_w = W;
  while (cur_n > 1u) {
    uint32_t nxt = 0u;
    for (i = 0u; i + 1u < cur_n; i += 2u) {
      uint32_t co = 0u;
      add_vec(b, acc[i], acc[i + 1u], g_zero(b), acc[nxt], &co, cur_w);
      acc[nxt][cur_w] = co;
      nxt++;
    }
    if (cur_n & 1u) {
      for (j = 0u; j < cur_w; j++) acc[nxt][j] = acc[cur_n - 1u][j];
      acc[nxt][cur_w] = g_zero(b);
      nxt++;
    }
    cur_n = nxt; cur_w++;
  }
  t_ok = cmp_ge_const(b, tv, t_min, W);
  hi_nz = (cur_w > W) ? or_tree(b, acc[0] + W, cur_w - W) : g_zero(b);
  lo_ge = cmp_le(b, tv, acc[0], W);
  passed = g_and_c(b, t_ok, g_or_c(b, hi_nz, lo_ge));
  (void)g_copy_out(b, passed);
}

static int compute_stats(T4Builder *b) {
  uint32_t *depth = (uint32_t *)calloc((size_t)b->n_wires, sizeof(uint32_t));
  uint32_t i;
  if (depth == NULL) { b->failed = 1; return 0; }
  b->n_and = 0u; b->n_xor = 0u; b->n_inv = 0u; b->and_depth = 0u;
  for (i = 0u; i < b->n_gates; i++) {
    const T4Gate *g = &b->gates[i];
    if (g->op == T4_GATE_AND) {
      uint32_t d = (depth[g->in0] > depth[g->in1] ? depth[g->in0] : depth[g->in1]) + 1u;
      depth[g->out] = d;
      if (d > b->and_depth) b->and_depth = d;
      b->n_and++;
    } else if (g->op == T4_GATE_XOR) {
      depth[g->out] = depth[g->in0] > depth[g->in1] ? depth[g->in0] : depth[g->in1];
      b->n_xor++;
    } else {
      depth[g->out] = depth[g->in0];
      b->n_inv++;
    }
  }
  free(depth);
  return 1;
}

/* Stream Bristol Fashion circuit to FILE while hashing exact bytes. */
typedef struct {
  FILE *f;
  char buf[T4_STREAM_BUF];
  size_t pos;
  size_t total_bytes;
  uint64_t hash;
  int err;
} T4Stream;

static void st_flush(T4Stream *s) {
  if (s->err || s->pos == 0u) return;
  if (fwrite(s->buf, 1u, s->pos, s->f) != s->pos) { s->err = 1; return; }
  s->pos = 0u;
}

static void st_write(T4Stream *s, const char *p, size_t n) {
  if (s->err) return;
  s->hash = fnv1a_bytes(s->hash, p, n);
  s->total_bytes += n;
  if (s->pos + n > sizeof s->buf) {
    st_flush(s);
    if (s->err) return;
    if (n >= sizeof s->buf) {
      if (fwrite(p, 1u, n, s->f) != n) s->err = 1;
      return;
    }
  }
  memcpy(s->buf + s->pos, p, n);
  s->pos += n;
}

static void st_printf(T4Stream *s, const char *fmt, ...) {
  char line[128];
  va_list ap;
  int n;
  if (s->err) return;
  va_start(ap, fmt);
  n = vsnprintf(line, sizeof line, fmt, ap);
  va_end(ap);
  if (n < 0 || (size_t)n >= sizeof line) { s->err = 1; return; }
  st_write(s, line, (size_t)n);
}

static int stream_bristol(const T4Builder *b, FILE *f, size_t *bytes_out, uint64_t *hash_out) {
  T4Stream s;
  uint32_t i;
  s.f = f; s.pos = 0u; s.total_bytes = 0u; s.hash = 14695981039346656037ULL; s.err = 0;
  st_printf(&s, "%u %u\n", b->n_gates, b->n_wires);
  st_printf(&s, "%u", b->niv);
  for (i = 0u; i < b->niv; i++) st_printf(&s, " %u", b->in_w[i]);
  st_write(&s, "\n", 1u);
  st_printf(&s, "%u", b->nov);
  for (i = 0u; i < b->nov; i++) st_printf(&s, " %u", b->out_w[i]);
  st_write(&s, "\n\n", 2u);
  for (i = 0u; i < b->n_gates && !s.err; i++) {
    const T4Gate *g = &b->gates[i];
    if (g->op == T4_GATE_INV)
      st_printf(&s, "1 1 %u %u INV\n", g->in0, g->out);
    else
      st_printf(&s, "2 1 %u %u %u %s\n", g->in0, g->in1, g->out,
                g->op == T4_GATE_AND ? "AND" : "XOR");
  }
  st_flush(&s);
  if (s.err || fflush(f) != 0 || ferror(f)) return 0;
  if (bytes_out != NULL) *bytes_out = s.total_bytes;
  if (hash_out != NULL) *hash_out = s.hash;
  return 1;
}

static void emit_t4_json(T4Buf *jb, const T4Builder *b, const char *name,
                         size_t bytes, uint64_t chash) {
  t4_printf(jb, "{\"format\":\"pontoon-t4-bristol-v1\",\"protocol\":\"wrk-ccs17\","
            "\"circuit\":\"%s\",\"bit_order\":\"lsb\",\"width_bits\":%u,",
            name, T4_WIDTH);
  if (b->circ == T4_CIRC_TALLY) {
    t4_printf(jb, "\"wide_bits\":null,\"division\":null,\"ballot_bound\":%u,\"t_min\":%llu,",
              b->ballot_bound, (unsigned long long)b->t_min);
  } else {
    t4_printf(jb, "\"wide_bits\":%u,\"division\":\"non-restoring\",\"bps\":%llu,",
              T4_WIDE, (unsigned long long)b->bps);
  }
  t4_printf(jb, "\"niv\":%u,\"nov\":%u,\"in_wires\":%u,\"out_wires\":%u,"
            "\"wires\":%u,\"gates\":%u,\"and\":%u,\"xor\":%u,\"inv\":%u,"
            "\"and_depth\":%u,\"bytes\":%zu,\"circuit_hash\":\"%016llx\"}\n",
            b->niv, b->nov, b->n_in, b->n_out, b->n_wires, b->n_gates,
            b->n_and, b->n_xor, b->n_inv, b->and_depth, bytes,
            (unsigned long long)chash);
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

static int write_buf(const char *path, const T4Buf *buf, Diag *diag) {
  FILE *f = fopen(path, "wb");
  size_t w;
  int ce;
  if (f == NULL) return diag_fail(diag, "IO", NULL, "cannot write '%s'", path);
  w = fwrite(buf->data, 1u, buf->len, f);
  ce = fclose(f);
  if (w != buf->len || ce != 0) return diag_fail(diag, "IO", NULL, "cannot write '%s'", path);
  return 1;
}

static int save_t4_project(Arena *arena, const char *dir, const char *name,
                           const T4Builder *b, Diag *diag) {
  char *br_path = join_name(arena, dir, name, ".bristol");
  char *js_path = join_name(arena, dir, name, ".json");
  char *tdir = join_name(arena, dir, ".langc-t4.XXXXXX", "");
  char *tbr = NULL, *tjs = NULL, *bak = NULL;
  int fd, backed = 0, ok = 0;
  size_t br_bytes = 0u;
  uint64_t br_hash = 0u;
  T4Buf js_buf;
  FILE *bf;

  if (br_path == NULL || js_path == NULL || tdir == NULL)
    return diag_fail(diag, "OOM", NULL, "no memory for T4 output paths");
  fd = open(dir, O_RDONLY | O_DIRECTORY);
  if (fd < 0) return diag_fail(diag, "IO", NULL, "cannot open '%s'", dir);
  if (flock(fd, LOCK_EX) != 0 || mkdtemp(tdir) == NULL) {
    close(fd); return diag_fail(diag, "IO", NULL, "cannot prepare output in '%s'", dir);
  }
  tbr = join_name(arena, tdir, name, ".bristol");
  tjs = join_name(arena, tdir, name, ".json");
  bak = join_name(arena, tdir, "previous.json", "");
  if (tbr == NULL || tjs == NULL || bak == NULL) {
    diag_fail(diag, "OOM", NULL, "no memory for T4 temporary paths"); goto done;
  }
  if (!check_reg_path(br_path, diag) || !check_reg_path(js_path, diag)) goto done;
  bf = fopen(tbr, "wb");
  if (bf == NULL) { diag_fail(diag, "IO", NULL, "cannot write '%s'", tbr); goto done; }
  if (!stream_bristol(b, bf, &br_bytes, &br_hash)) {
    fclose(bf); diag_fail(diag, "IO", NULL, "cannot write '%s'", tbr); goto done;
  }
  if (fclose(bf) != 0) { diag_fail(diag, "IO", NULL, "cannot write '%s'", tbr); goto done; }

  js_buf.data = arena_alloc(arena, T4_JSON_CAP); js_buf.len = 0u; js_buf.cap = T4_JSON_CAP; js_buf.err = 0;
  if (js_buf.data == NULL) { diag_fail(diag, "OOM", NULL, "no memory for T4 manifest"); goto done; }
  emit_t4_json(&js_buf, b, name, br_bytes, br_hash);
  if (js_buf.err) { diag_fail(diag, "OOM", NULL, "T4 manifest exceeds buffer capacity"); goto done; }
  if (!write_buf(tjs, &js_buf, diag)) goto done;

  if (link(js_path, bak) == 0) backed = 1;
  else if (errno != ENOENT) { diag_fail(diag, "IO", NULL, "cannot save previous '%s'", js_path); goto done; }
  if (rename(tjs, js_path) != 0) { diag_fail(diag, "IO", NULL, "cannot replace '%s'", js_path); goto done; }
  if (rename(tbr, br_path) != 0) {
    int rest = backed ? rename(bak, js_path) : unlink(js_path);
    if (rest != 0 && backed) {
      diag_fail(diag, "IO", NULL, "cannot replace '%s' or restore '%s'", br_path, bak);
      bak = NULL;
    } else {
      diag_fail(diag, "IO", NULL, "cannot replace '%s'", br_path);
    }
    goto done;
  }
  ok = 1;
done:
  if (tbr != NULL) unlink(tbr);
  if (tjs != NULL) unlink(tjs);
  if (bak != NULL) unlink(bak);
  rmdir(tdir); close(fd);
  return ok;
}

int t4_export(Arena *arena, const Machine *m, const char *name,
              const char *out_dir, FILE *out, Diag *diag) {
  T4CircuitId circ;
  uint64_t bps = 0u, t_min = 0u;
  uint32_t bound = 0u;
  T4Builder b;
  int ok;

  if (!lookup_circuit(name, &circ)) {
    diag_fail(diag, "USAGE", NULL, "unknown t4 circuit '%s'", name == NULL ? "" : name);
    return 2;
  }
  if (!check_domain_t4(m, circ, &bps, &t_min, &bound, diag)) return 1;
  switch (circ) {
    case T4_CIRC_QUOTE:     build_quote(&b, bps); break;
    case T4_CIRC_QUOTE_LEG: build_quote_leg(&b, bps); break;
    case T4_CIRC_TALLY:     build_tally(&b, bound, t_min); break;
  }
  if (b.failed || !compute_stats(&b)) {
    b_free(&b);
    diag_fail(diag, "OOM", NULL, "cannot build T4 circuit '%s'", name);
    return 2;
  }
  if (out_dir == NULL) {
    ok = stream_bristol(&b, out, NULL, NULL);
    b_free(&b);
    if (!ok) { diag_fail(diag, "IO", NULL, "cannot write T4 Bristol circuit"); return 2; }
    return 0;
  }
  ok = save_t4_project(arena, out_dir, name, &b, diag);
  b_free(&b);
  return ok ? 0 : 2;
}
