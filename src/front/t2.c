/* The T2 Noir relation exporter (S13, Q-S13-1 (a), Q-S13-2 (a)).
   Hybrid DL-checked tables: each relation keeps its input names, Noir types
   and relation body here, while TAG_DIG, N, input count, order, wrapper kinds,
   parameter and projection paths, and domain globals (B, TAG_LEAF, TAG_NODE,
   TAG_HANDLE, TAG_COMMIT, TAG_SECRET, DEPTH) are read and cross-checked from the
   checked Core terms in Machine without invoking the evaluator (OI-31). */
#define _POSIX_C_SOURCE 200809L
#define _DARWIN_C_SOURCE
#include "front/t2.h"

#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#define T2_MAX_PAIRS 32u
#define T2_MAX_SLOTS (T2_MAX_PAIRS * 2u)
#define T2_BUF_CAP 32768u
#define T2_ELIG_DEPTH 8u

typedef enum {
  NOIR_FIELD,
  NOIR_U64,
  NOIR_PATH
} NoirType;

typedef enum {
  DG_AM,
  DG_HT,
  DG_DM,
  DG_TK,
  DG_NF,
  DG_CMT,
  DG_SH,
  DG_SIDE,
  DG_SUM,
  DG_MV_TAG,
  DG_MV_OUT,
  DG_TO_MONT,
  DG_NAT_FE,
  DG_RAW_FE
} DgKind;

typedef enum {
  T2_SWAP,
  T2_ATTEST,
  T2_QUOTE,
  T2_RELREF,
  T2_ELIG,
  T2_SHARE
} T2RelId;

typedef struct {
  const char *name;
  NoirType type;
  DgKind kind;
  uint32_t dl_index; /* De Bruijn index at the digest body. */
  const char *dl_fields[2]; /* From the outermost projection to its receiver. */
} T2Input;

typedef struct {
  const char *name;
  NoirType type;
} T2Extra;

typedef struct {
  T2RelId id;
  const char *name;
  const char *dg_def;
  uint32_t dg_params;
  const T2Input *inputs;
  uint32_t dg_count;
  const T2Extra *extras;
  uint32_t extra_count;
  int inline_params;
  int emit_swap_ok;
  int emit_merkle_root;
  const char *body;
} T2Rel;

static const T2Input SWAP_INPUTS[] = {
  {"keep", NOIR_U64, DG_AM, 2u, {"prKeep"}},
  {"cap", NOIR_U64, DG_AM, 2u, {"prCap"}},
  {"domain", NOIR_FIELD, DG_DM, 1u, {"plDomain"}},
  {"token", NOIR_FIELD, DG_TK, 1u, {"plToken"}},
  {"asset", NOIR_U64, DG_AM, 1u, {"plAsset"}},
  {"credit", NOIR_U64, DG_AM, 1u, {"plCredit"}},
  {"shares", NOIR_FIELD, DG_SH, 1u, {"plShares"}},
  {"side", NOIR_U64, DG_SIDE, 0u, {"swSide"}},
  {"dx", NOIR_U64, DG_AM, 0u, {"swIn"}},
  {"e", NOIR_U64, DG_AM, 0u, {"swNet"}},
  {"dy", NOIR_U64, DG_AM, 0u, {"swOut"}},
  {"y2", NOIR_U64, DG_AM, 0u, {"swNew"}},
};

static const T2Input ATTEST_INPUTS[] = {
  {"depth", NOIR_U64, DG_HT, 4u, {"brDepth"}},
  {"delay", NOIR_FIELD, DG_HT, 4u, {"brDelay"}},
  {"root", NOIR_FIELD, DG_TO_MONT, 3u, {NULL}},
  {"a_domain", NOIR_FIELD, DG_DM, 2u, {"atDomain"}},
  {"a_token", NOIR_FIELD, DG_TK, 2u, {"atToken"}},
  {"a_height", NOIR_U64, DG_HT, 2u, {"atHeight"}},
  {"a_amount", NOIR_FIELD, DG_AM, 2u, {"atAmount"}},
  {"a_to", NOIR_FIELD, DG_CMT, 2u, {"atTo"}},
  {"a_null", NOIR_U64, DG_NF, 2u, {"atNull"}},
  {"a_dst_domain", NOIR_FIELD, DG_DM, 2u, {"atDstDomain"}},
  {"a_dst_token", NOIR_FIELD, DG_TK, 2u, {"atDstToken"}},
  {"a_floor", NOIR_FIELD, DG_AM, 2u, {"atFloor"}},
  {"tip", NOIR_U64, DG_HT, 1u, {NULL}},
  {"cur", NOIR_FIELD, DG_HT, 0u, {NULL}},
};

static const T2Extra ATTEST_EXTRAS[] = {
  {"low_value", NOIR_U64},
  {"low_next", NOIR_U64},
  {"path", NOIR_PATH},
  {"bits", NOIR_PATH},
};

static const T2Input QUOTE_INPUTS[] = {
  {"rs_keep", NOIR_U64, DG_AM, 6u, {"prKeep"}},
  {"rs_cap", NOIR_U64, DG_AM, 6u, {"prCap"}},
  {"rd_keep", NOIR_U64, DG_AM, 5u, {"prKeep"}},
  {"rd_cap", NOIR_U64, DG_AM, 5u, {"prCap"}},
  {"s_domain", NOIR_FIELD, DG_DM, 4u, {"plDomain"}},
  {"s_token", NOIR_FIELD, DG_TK, 4u, {"plToken"}},
  {"s_asset", NOIR_U64, DG_AM, 4u, {"plAsset"}},
  {"s_credit", NOIR_U64, DG_AM, 4u, {"plCredit"}},
  {"s_shares", NOIR_FIELD, DG_SH, 4u, {"plShares"}},
  {"d_domain", NOIR_FIELD, DG_DM, 3u, {"plDomain"}},
  {"d_token", NOIR_FIELD, DG_TK, 3u, {"plToken"}},
  {"d_asset", NOIR_U64, DG_AM, 3u, {"plAsset"}},
  {"d_credit", NOIR_U64, DG_AM, 3u, {"plCredit"}},
  {"d_shares", NOIR_FIELD, DG_SH, 3u, {"plShares"}},
  {"a_domain", NOIR_FIELD, DG_DM, 2u, {"atDomain", "mvAtt"}},
  {"a_token", NOIR_FIELD, DG_TK, 2u, {"atToken", "mvAtt"}},
  {"a_height", NOIR_FIELD, DG_HT, 2u, {"atHeight", "mvAtt"}},
  {"a_amount", NOIR_U64, DG_AM, 2u, {"atAmount", "mvAtt"}},
  {"a_to", NOIR_FIELD, DG_CMT, 2u, {"atTo", "mvAtt"}},
  {"a_null", NOIR_FIELD, DG_NF, 2u, {"atNull", "mvAtt"}},
  {"a_dst_domain", NOIR_FIELD, DG_DM, 2u, {"atDstDomain", "mvAtt"}},
  {"a_dst_token", NOIR_FIELD, DG_TK, 2u, {"atDstToken", "mvAtt"}},
  {"a_floor", NOIR_U64, DG_AM, 2u, {"atFloor", "mvAtt"}},
  {"tag", NOIR_FIELD, DG_MV_TAG, 2u, {"mvState"}},
  {"out", NOIR_FIELD, DG_MV_OUT, 2u, {"mvState"}},
  {"due", NOIR_U64, DG_HT, 2u, {"mvDue"}},
  {"s_side", NOIR_U64, DG_SIDE, 1u, {"swSide", "qtSrc"}},
  {"s_in", NOIR_U64, DG_AM, 1u, {"swIn", "qtSrc"}},
  {"s_net", NOIR_U64, DG_AM, 1u, {"swNet", "qtSrc"}},
  {"s_out", NOIR_U64, DG_AM, 1u, {"swOut", "qtSrc"}},
  {"s_new", NOIR_U64, DG_AM, 1u, {"swNew", "qtSrc"}},
  {"d_side", NOIR_U64, DG_SIDE, 1u, {"swSide", "qtDst"}},
  {"d_in", NOIR_U64, DG_AM, 1u, {"swIn", "qtDst"}},
  {"d_net", NOIR_U64, DG_AM, 1u, {"swNet", "qtDst"}},
  {"d_out", NOIR_U64, DG_AM, 1u, {"swOut", "qtDst"}},
  {"d_new", NOIR_U64, DG_AM, 1u, {"swNew", "qtDst"}},
  {"cur", NOIR_U64, DG_HT, 0u, {NULL}},
};

static const T2Input RELREF_INPUTS[] = {
  {"mode", NOIR_FIELD, DG_SUM, 2u, {NULL}},
  {"a_domain", NOIR_FIELD, DG_DM, 1u, {"atDomain", "mvAtt"}},
  {"a_token", NOIR_FIELD, DG_TK, 1u, {"atToken", "mvAtt"}},
  {"a_height", NOIR_FIELD, DG_HT, 1u, {"atHeight", "mvAtt"}},
  {"a_amount", NOIR_FIELD, DG_AM, 1u, {"atAmount", "mvAtt"}},
  {"a_to", NOIR_FIELD, DG_CMT, 1u, {"atTo", "mvAtt"}},
  {"a_null", NOIR_FIELD, DG_NF, 1u, {"atNull", "mvAtt"}},
  {"a_dst_domain", NOIR_FIELD, DG_DM, 1u, {"atDstDomain", "mvAtt"}},
  {"a_dst_token", NOIR_FIELD, DG_TK, 1u, {"atDstToken", "mvAtt"}},
  {"a_floor", NOIR_FIELD, DG_AM, 1u, {"atFloor", "mvAtt"}},
  {"tag", NOIR_FIELD, DG_MV_TAG, 1u, {"mvState"}},
  {"out", NOIR_FIELD, DG_MV_OUT, 1u, {"mvState"}},
  {"due", NOIR_U64, DG_HT, 1u, {"mvDue"}},
  {"cur", NOIR_U64, DG_HT, 0u, {NULL}},
};

static const T2Input ELIG_INPUTS[] = {
  {"root_s", NOIR_FIELD, DG_TO_MONT, 2u, {NULL}},
  {"hu", NOIR_FIELD, DG_TO_MONT, 1u, {NULL}},
  {"cm", NOIR_FIELD, DG_TO_MONT, 0u, {NULL}},
};

static const T2Extra ELIG_EXTRAS[] = {
  {"rho_u", NOIR_FIELD},
  {"auc_id", NOIR_FIELD},
  {"a_u", NOIR_FIELD},
  {"path", NOIR_PATH},
  {"bits", NOIR_PATH},
  {"tx", NOIR_FIELD},
};

static const T2Input SHARE_INPUTS[] = {
  {"id", NOIR_FIELD, DG_RAW_FE, 2u, {NULL}},
  {"idx", NOIR_FIELD, DG_NAT_FE, 1u, {NULL}},
  {"cm", NOIR_FIELD, DG_TO_MONT, 0u, {NULL}},
};

static const T2Extra SHARE_EXTRAS[] = {
  {"w", NOIR_FIELD},
};

static const char SWAP_BODY[] =
  "    swap_ok(keep, cap, asset, credit, side, dx, e, dy, y2);\n";

static const char ATTEST_BODY[] =
  "    assert(a_height + depth <= tip);\n"
  "    let leaf = hs_msg(TAG_LEAF, low_value as Field, low_next as Field);\n"
  "    assert(merkle_root(leaf, path, bits) == root);\n"
  "    assert(low_value < a_null);\n"
  "    assert((a_null < low_next) | (low_next == 0));\n";

static const char QUOTE_BODY[] =
  "    assert(tag == 0);\n"
  "    assert(out == 0);\n"
  "    assert(cur < due);\n"
  "    assert(s_domain == a_domain);\n"
  "    assert(s_token == a_token);\n"
  "    assert(d_domain == a_dst_domain);\n"
  "    assert(d_token == a_dst_token);\n"
  "    assert(s_side == 0);\n"
  "    assert(d_side == 1);\n"
  "    assert(s_in == a_amount);\n"
  "    assert(d_in == s_out);\n"
  "    swap_ok(rs_keep, rs_cap, s_asset, s_credit, s_side, s_in, s_net, s_out, s_new);\n"
  "    swap_ok(rd_keep, rd_cap, d_asset, d_credit, d_side, d_in, d_net, d_out, d_new);\n"
  "    assert(a_floor <= d_out);\n";

static const char RELREF_BODY[] =
  "    assert(mode * (mode - 1) == 0);\n"
  "    assert(tag * (tag - 1) == 0);\n"
  "    assert((1 - tag) * out == 0);\n"
  "    if mode == 0 {\n"
  "        assert(tag == 1);\n"
  "    } else {\n"
  "        assert(tag == 0);\n"
  "        assert(due <= cur);\n"
  "    }\n";

static const char ELIG_BODY[] =
  "    let c_u = hs_msg(TAG_SECRET, rho_u, 0);\n"
  "    let leaf = hs_msg(TAG_LEAF, a_u, c_u);\n"
  "    assert(merkle_root(leaf, path, bits) == root_s);\n"
  "    assert(hs_msg(TAG_HANDLE, rho_u, auc_id) == hu);\n"
  "    assert(hs_msg(TAG_COMMIT, tx, c_u) == cm);\n";

static const char SHARE_BODY[] =
  "    assert(w == id + 2 * idx + 3 * cm);\n";

static const T2Rel RELATIONS[] = {
  {T2_SWAP, "swap", "dgSwap", 3u, SWAP_INPUTS, 12u, NULL, 0u, 0, 1, 0, SWAP_BODY},
  {T2_ATTEST, "attest", "dgAttest", 5u, ATTEST_INPUTS, 14u, ATTEST_EXTRAS, 4u, 0, 0, 1, ATTEST_BODY},
  {T2_QUOTE, "quote", "dgQuote", 7u, QUOTE_INPUTS, 37u, NULL, 0u, 0, 1, 0, QUOTE_BODY},
  {T2_RELREF, "relref", "dgRelref", 3u, RELREF_INPUTS, 14u, NULL, 0u, 0, 0, 0, RELREF_BODY},
  {T2_ELIG, "elig", "dgElig", 3u, ELIG_INPUTS, 3u, ELIG_EXTRAS, 6u, 0, 0, 1, ELIG_BODY},
  {T2_SHARE, "share", "dgShare", 3u, SHARE_INPUTS, 3u, SHARE_EXTRAS, 1u, 1, 0, 0, SHARE_BODY},
};

static const T2Rel *lookup_rel(const char *name) {
  size_t i;
  if (name == NULL) return NULL;
  for (i = 0; i < sizeof RELATIONS / sizeof RELATIONS[0]; i++) {
    if (strcmp(RELATIONS[i].name, name) == 0) return &RELATIONS[i];
  }
  return NULL;
}

int t2_find_relation(const char *name) {
  return lookup_rel(name) != NULL;
}

static const DefInfo *find_def(const Machine *m, const char *name) {
  uint32_t i;
  if (m == NULL || m->defs == NULL) return NULL;
  for (i = 0; i < m->def_count; i++) {
    if (strcmp(m->defs[i].name, name) == 0) return &m->defs[i];
  }
  return NULL;
}

static int find_family(const Machine *m, const char *name) {
  uint32_t i;
  if (m == NULL || m->families == NULL) return 0;
  for (i = 0; i < m->family_count; i++) {
    if (strcmp(m->families[i].name, name) == 0) return 1;
  }
  return 0;
}

static int is_global(const Machine *m, const Core *t, const char *name) {
  return t != NULL && t->kind == CORE_GLOBAL && t->index < m->def_count &&
         strcmp(m->defs[t->index].name, name) == 0;
}

static const Core *peel_lams(const Core *t, uint32_t *count) {
  uint32_t n = 0u;
  while (t != NULL && t->kind == CORE_LAM) {
    n++;
    t = t->b;
  }
  if (count != NULL) *count = n;
  return t;
}

static const Core *unroll_app(const Core *t, const Core **args, uint32_t max_args, uint32_t *argc) {
  const Core *rev[8];
  uint32_t n = 0u;
  uint32_t i;
  if (max_args > 8u) return NULL;
  while (t != NULL && t->kind == CORE_APP) {
    if (n >= max_args) return NULL;
    rev[n++] = t->b;
    t = t->a;
  }
  for (i = 0; i < n; i++) args[i] = rev[n - 1u - i];
  *argc = n;
  return t;
}

static int read_nat_fe(const Machine *m, const Core *t, uint64_t *out) {
  const Core *args[2];
  uint32_t argc = 0u;
  const Core *h = unroll_app(t, args, 2u, &argc);
  if (h == NULL || argc != 1u || !is_global(m, h, "natFe")) return 0;
  if (args[0] == NULL || args[0]->kind != CORE_NAT) return 0;
  *out = args[0]->nat;
  return 1;
}

static int read_hs_msg(const Machine *m, const Core *t, uint64_t *tag, const Core **x, const Core **y) {
  const Core *args[4];
  uint32_t argc = 0u;
  const Core *h = unroll_app(t, args, 4u, &argc);
  if (h == NULL || argc != 3u || !is_global(m, h, "hsMsg")) return 0;
  if (!read_nat_fe(m, args[0], tag)) return 0;
  if (x != NULL) *x = args[1];
  if (y != NULL) *y = args[2];
  return 1;
}

static int read_box_nat(const Machine *m, const char *name, uint64_t *out) {
  const DefInfo *d = find_def(m, name);
  const Core *b;
  if (d == NULL || d->body == NULL) return 0;
  b = d->body;
  if (b->kind == CORE_OP && b->op == OP_CTOR && b->argc == 1u &&
      b->args[0] != NULL && b->args[0]->kind == CORE_NAT) {
    *out = b->args[0]->nat;
    return 1;
  }
  return 0;
}

static int read_hs_def_tag(const Machine *m, const char *name, uint64_t *out) {
  const DefInfo *d = find_def(m, name);
  const Core *body;
  if (d == NULL || d->body == NULL) return 0;
  body = peel_lams(d->body, NULL);
  return read_hs_msg(m, body, out, NULL, NULL);
}

static int read_mk_node_tag(const Machine *m, uint64_t *out) {
  const DefInfo *d = find_def(m, "mkNode");
  const Core *body;
  uint64_t k1 = 0u, k2 = 0u;
  if (d == NULL || d->body == NULL) return 0;
  body = peel_lams(d->body, NULL);
  if (body == NULL || body->kind != CORE_OP || body->op != OP_ELIM ||
      body->inst != 2u || body->argc != 4u) return 0;
  if (!read_hs_msg(m, peel_lams(body->args[1], NULL), &k1, NULL, NULL)) return 0;
  if (!read_hs_msg(m, peel_lams(body->args[2], NULL), &k2, NULL, NULL)) return 0;
  if (k1 != k2) return 0;
  *out = k1;
  return 1;
}

static int nf_tree_depth(const Machine *m, const Core *t, uint32_t *depth, uint32_t lim) {
  const Core *args[4];
  uint32_t argc = 0u;
  const Core *h;
  uint32_t dl = 0u, dr = 0u;
  if (t == NULL || lim == 0u) return 0;
  h = unroll_app(t, args, 4u, &argc);
  if (h == NULL) return 0;
  if (argc == 3u && is_global(m, h, "nfPair")) {
    *depth = 1u;
    return 1;
  }
  if (argc == 2u && is_global(m, h, "nfNode")) {
    if (!nf_tree_depth(m, args[0], &dl, lim - 1u)) return 0;
    if (!nf_tree_depth(m, args[1], &dr, lim - 1u)) return 0;
    if (dl != dr) return 0;
    *depth = dl + 1u;
    return 1;
  }
  return 0;
}

static int read_nf_root_depth(const Machine *m, uint32_t *out) {
  const DefInfo *d = find_def(m, "nfRoot4");
  const Core *body;
  if (d == NULL || d->body == NULL) return 0;
  body = peel_lams(d->body, NULL);
  if (body != NULL && body->kind == CORE_APP && body->a != NULL && body->a->kind == CORE_LAM) {
    body = body->a->b;
  }
  return nf_tree_depth(m, body, out, 32u);
}

static const Core *unwrap_input(const Machine *m, const Core *t, DgKind kind) {
  static const struct {
    const char *name;
    DgKind kind;
  } WRAPS[] = {
    {"dgAm", DG_AM},
    {"dgHt", DG_HT},
    {"dgDm", DG_DM},
    {"dgTk", DG_TK},
    {"dgNf", DG_NF},
    {"dgCmt", DG_CMT},
    {"dgSh", DG_SH},
    {"dgSide", DG_SIDE},
    {"dgSum", DG_SUM},
    {"dgMvTag", DG_MV_TAG},
    {"dgMvOut", DG_MV_OUT},
    {"natFe", DG_NAT_FE},
  };
  const Core *args[4];
  uint32_t argc = 0u;
  const Core *h;
  size_t i;
  if (kind == DG_RAW_FE) return t;
  h = unroll_app(t, args, 4u, &argc);
  if (kind == DG_TO_MONT) {
    return argc == 2u && is_global(m, h, "feToMont") && is_global(m, args[0], "frMod") ? args[1] : NULL;
  }
  if (argc != 1u) return NULL;
  for (i = 0; i < sizeof WRAPS / sizeof WRAPS[0]; i++) {
    if (kind == WRAPS[i].kind && is_global(m, h, WRAPS[i].name)) return args[0];
  }
  return NULL;
}

static int matches_input_source(const Machine *m, const Core *t, const T2Input *input) {
  size_t i;
  for (i = 0; i < sizeof input->dl_fields / sizeof input->dl_fields[0] && input->dl_fields[i] != NULL; i++) {
    if (t == NULL || t->kind != CORE_OP || t->op != OP_PROJ || t->argc != 1u ||
        t->inst >= m->ctor_count || t->field >= m->ctors[t->inst].field_count ||
        strcmp(m->ctors[t->inst].fields[t->field].name, input->dl_fields[i]) != 0) return 0;
    t = t->args[0];
  }
  return t != NULL && t->kind == CORE_VAR && t->index == input->dl_index;
}

typedef struct {
  uint64_t tag;
  uint32_t count;
} DgChain;

static int read_dg_chain(const Machine *m, const T2Rel *rel, DgChain *out, Diag *diag) {
  const DefInfo *d = find_def(m, rel->dg_def);
  const Core *cur;
  uint32_t params = 0u;
  const Core *pair_x[T2_MAX_PAIRS];
  const Core *pair_y[T2_MAX_PAIRS];
  uint32_t pair_count = 0u;
  const Core *slots[T2_MAX_SLOTS];
  uint32_t raw = 0u;
  uint32_t i;
  if (d == NULL || d->body == NULL) {
    return diag_fail(diag, "T2_DRIFT", rel->dg_def, "missing domain digest definition %s", rel->dg_def);
  }
  cur = peel_lams(d->body, &params);
  if (params != rel->dg_params) {
    return diag_fail(diag, "T2_DRIFT", rel->dg_def, "%s has %u parameters, table expects %u", rel->dg_def, params, rel->dg_params);
  }
  for (;;) {
    const Core *args[4];
    uint32_t argc = 0u;
    const Core *h = unroll_app(cur, args, 4u, &argc);
    if (h != NULL && argc == 3u && is_global(m, h, "dgStep")) {
      if (pair_count >= T2_MAX_PAIRS) {
        return diag_fail(diag, "T2_DRIFT", rel->dg_def, "%s digest chain exceeds %u steps", rel->dg_def, T2_MAX_PAIRS);
      }
      pair_x[pair_count] = args[1];
      pair_y[pair_count] = args[2];
      pair_count++;
      cur = args[0];
      continue;
    }
    break;
  }
  if (!read_hs_msg(m, cur, &out->tag, &slots[0], &slots[1])) {
    return diag_fail(diag, "T2_DRIFT", rel->dg_def, "%s chain head is not hsMsg (natFe K)", rel->dg_def);
  }
  raw = 2u;
  for (i = 0; i < pair_count; i++) {
    uint32_t idx = pair_count - 1u - i;
    if (raw + 2u > T2_MAX_SLOTS) {
      return diag_fail(diag, "T2_DRIFT", rel->dg_def, "%s has too many digest inputs", rel->dg_def);
    }
    slots[raw++] = pair_x[idx];
    slots[raw++] = pair_y[idx];
  }
  for (i = 0; i + 1u < raw; i++) {
    if (is_global(m, slots[i], "feZero")) {
      return diag_fail(diag, "T2_DRIFT", rel->dg_def, "%s has feZero pad before the final slot", rel->dg_def);
    }
  }
  if (is_global(m, slots[raw - 1u], "feZero")) {
    out->count = raw - 1u;
  } else {
    out->count = raw;
  }
  if (out->count != rel->dg_count) {
    return diag_fail(diag, "T2_DRIFT", rel->dg_def, "%s has %u inputs, table expects %u", rel->dg_def, out->count, rel->dg_count);
  }
  for (i = 0; i < rel->dg_count; i++) {
    const T2Input *input = &rel->inputs[i];
    const Core *inner = unwrap_input(m, slots[i], input->kind);
    if (inner == NULL) {
      return diag_fail(diag, "T2_DRIFT", rel->dg_def, "%s input %u wrapper kind disagrees with table", rel->dg_def, i);
    }
    if (!matches_input_source(m, inner, input)) {
      return diag_fail(diag, "T2_DRIFT", rel->dg_def, "%s input %u source disagrees with table", rel->dg_def, i);
    }
  }
  return 1;
}

typedef struct {
  uint64_t tag_dig;
  uint32_t n;
  uint64_t bps;
  uint64_t tag_leaf;
  uint64_t tag_node;
  uint64_t tag_handle;
  uint64_t tag_commit;
  uint64_t tag_secret;
  uint32_t depth;
} T2Globals;

static int read_globals(const Machine *m, const T2Rel *rel, const DgChain *chain, T2Globals *g, Diag *diag) {
  uint64_t mk_tag = 0u;
  memset(g, 0, sizeof *g);
  g->tag_dig = chain->tag;
  g->n = chain->count;
  switch (rel->id) {
    case T2_SWAP:
    case T2_QUOTE:
      if (!read_box_nat(m, "bps", &g->bps)) {
        return diag_fail(diag, "T2_DRIFT", "bps", "cannot read domain constant bps");
      }
      return 1;
    case T2_ATTEST:
      if (find_def(m, "atT2x") == NULL) {
        return diag_fail(diag, "T2_DRIFT", "atT2x", "missing domain definition atT2x");
      }
      if (!read_hs_def_tag(m, "nfLeaf", &g->tag_leaf)) {
        return diag_fail(diag, "T2_DRIFT", "nfLeaf", "cannot read TAG_LEAF from nfLeaf");
      }
      if (!read_hs_def_tag(m, "nfNode", &g->tag_node)) {
        return diag_fail(diag, "T2_DRIFT", "nfNode", "cannot read TAG_NODE from nfNode");
      }
      if (!read_mk_node_tag(m, &mk_tag) || mk_tag != g->tag_node) {
        return diag_fail(diag, "T2_DRIFT", "mkNode", "mkNode tag disagrees with nfNode");
      }
      if (!read_nf_root_depth(m, &g->depth)) {
        return diag_fail(diag, "T2_DRIFT", "nfRoot4", "cannot read tree DEPTH from nfRoot4");
      }
      return 1;
    case T2_RELREF:
      return 1;
    case T2_ELIG:
      if (!find_family(m, "MkPath") || find_def(m, "eligT") == NULL) {
        return diag_fail(diag, "T2_DRIFT", "eligT", "missing domain definitions MkPath or eligT");
      }
      if (!read_hs_def_tag(m, "blLeaf", &g->tag_leaf)) {
        return diag_fail(diag, "T2_DRIFT", "blLeaf", "cannot read TAG_LEAF from blLeaf");
      }
      if (!read_mk_node_tag(m, &g->tag_node)) {
        return diag_fail(diag, "T2_DRIFT", "mkNode", "cannot read TAG_NODE from mkNode");
      }
      if (!read_hs_def_tag(m, "blHandle", &g->tag_handle)) {
        return diag_fail(diag, "T2_DRIFT", "blHandle", "cannot read TAG_HANDLE from blHandle");
      }
      if (!read_hs_def_tag(m, "blCm", &g->tag_commit)) {
        return diag_fail(diag, "T2_DRIFT", "blCm", "cannot read TAG_COMMIT from blCm");
      }
      if (!read_hs_def_tag(m, "blSecret", &g->tag_secret)) {
        return diag_fail(diag, "T2_DRIFT", "blSecret", "cannot read TAG_SECRET from blSecret");
      }
      g->depth = T2_ELIG_DEPTH;
      return 1;
    case T2_SHARE:
      if (find_def(m, "shStubT") == NULL) {
        return diag_fail(diag, "T2_DRIFT", "shStubT", "missing domain definition shStubT");
      }
      return 1;
  }
  return 0;
}

typedef struct {
  char *data;
  size_t len;
  size_t cap;
  int err;
} T2Buf;

static void buf_puts(T2Buf *b, const char *s) {
  size_t n;
  if (b->err) return;
  n = strlen(s);
  if (b->len + n >= b->cap) {
    b->err = 1;
    return;
  }
  memcpy(b->data + b->len, s, n);
  b->len += n;
  b->data[b->len] = '\0';
}

static void buf_printf(T2Buf *b, const char *fmt, ...) {
  va_list ap;
  int n;
  if (b->err) return;
  va_start(ap, fmt);
  n = vsnprintf(b->data + b->len, b->cap - b->len, fmt, ap);
  va_end(ap);
  if (n < 0 || (size_t)n >= b->cap - b->len) {
    b->err = 1;
    return;
  }
  b->len += (size_t)n;
}

static const char *noir_type_str(NoirType t) {
  switch (t) {
    case NOIR_FIELD: return "Field";
    case NOIR_U64: return "u64";
    case NOIR_PATH: return "[Field; DEPTH]";
  }
  return "Field";
}

static const char HS_MSG_FN[] =
  "fn hs_msg(t: Field, x: Field, y: Field) -> Field {\n"
  "    hash_2([t, hash_2([x, y])])\n"
  "}\n";

static const char DG_FN[] =
  "fn dg(v: [Field; N]) -> Field {\n"
  "    let mut d = TAG_DIG;\n"
  "    for i in 0..N / 2 {\n"
  "        d = hs_msg(d, v[2 * i], v[2 * i + 1]);\n"
  "    }\n"
  "    if N % 2 == 1 {\n"
  "        d = hs_msg(d, v[N - 1], 0);\n"
  "    }\n"
  "    d\n"
  "}\n";

static const char SWAP_OK_FN[] =
  "fn swap_ok(keep: u64, cap: u64, asset: u64, credit: u64, side: u64, dx: u64, e: u64, dy: u64, y2: u64) {\n"
  "    assert((keep as u128) <= B);\n"
  "    assert(side <= 1);\n"
  "    let x = if side == 0 { asset } else { credit };\n"
  "    let y = if side == 0 { credit } else { asset };\n"
  "    assert(x + dx <= cap);\n"
  "    let fee = (dx as u128) * (keep as u128);\n"
  "    assert((e as u128) * B <= fee);\n"
  "    assert(fee < (e as u128) * B + B);\n"
  "    assert(y2 + dy == y);\n"
  "    let xe = x + e;\n"
  "    let lhs = (xe as u128) * (y2 as u128);\n"
  "    let xy = (x as u128) * (y as u128);\n"
  "    assert(xy <= lhs);\n"
  "    assert(lhs < xy + (xe as u128));\n"
  "}\n";

static const char MERKLE_ROOT_FN[] =
  "fn merkle_root(leaf: Field, path: [Field; DEPTH], bits: [Field; DEPTH]) -> Field {\n"
  "    let mut cur = leaf;\n"
  "    for i in 0..DEPTH {\n"
  "        let b = bits[i];\n"
  "        assert(b * (1 - b) == 0);\n"
  "        let sib = path[i];\n"
  "        let left = cur + b * (sib - cur);\n"
  "        let right = sib + b * (cur - sib);\n"
  "        cur = hs_msg(TAG_NODE, left, right);\n"
  "    }\n"
  "    cur\n"
  "}\n";

static void emit_main_nr(T2Buf *b, const T2Rel *rel, const T2Globals *g) {
  uint32_t i;
  buf_puts(b, "use poseidon::poseidon::bn254::hash_2;\n\n");
  switch (rel->id) {
    case T2_SWAP:
    case T2_QUOTE:
      buf_printf(b, "global TAG_DIG: Field = %llu;\n", (unsigned long long)g->tag_dig);
      buf_printf(b, "global N: u32 = %u;\n", g->n);
      buf_printf(b, "global B: u128 = %llu;\n", (unsigned long long)g->bps);
      break;
    case T2_ATTEST:
      buf_printf(b, "global TAG_DIG: Field = %llu;\n", (unsigned long long)g->tag_dig);
      buf_printf(b, "global TAG_LEAF: Field = %llu;\n", (unsigned long long)g->tag_leaf);
      buf_printf(b, "global TAG_NODE: Field = %llu;\n", (unsigned long long)g->tag_node);
      buf_printf(b, "global DEPTH: u32 = %u;\n", g->depth);
      buf_printf(b, "global N: u32 = %u;\n", g->n);
      break;
    case T2_RELREF:
    case T2_SHARE:
      buf_printf(b, "global TAG_DIG: Field = %llu;\n", (unsigned long long)g->tag_dig);
      buf_printf(b, "global N: u32 = %u;\n", g->n);
      break;
    case T2_ELIG:
      buf_printf(b, "global TAG_DIG: Field = %llu;\n", (unsigned long long)g->tag_dig);
      buf_printf(b, "global TAG_LEAF: Field = %llu;\n", (unsigned long long)g->tag_leaf);
      buf_printf(b, "global TAG_NODE: Field = %llu;\n", (unsigned long long)g->tag_node);
      buf_printf(b, "global TAG_HANDLE: Field = %llu;\n", (unsigned long long)g->tag_handle);
      buf_printf(b, "global TAG_COMMIT: Field = %llu;\n", (unsigned long long)g->tag_commit);
      buf_printf(b, "global TAG_SECRET: Field = %llu;\n", (unsigned long long)g->tag_secret);
      buf_printf(b, "global DEPTH: u32 = %u;\n", g->depth);
      buf_printf(b, "global N: u32 = %u;\n", g->n);
      break;
  }
  buf_puts(b, "\n");
  buf_puts(b, HS_MSG_FN);
  buf_puts(b, "\n");
  buf_puts(b, DG_FN);
  buf_puts(b, "\n");
  if (rel->emit_swap_ok) {
    buf_puts(b, SWAP_OK_FN);
    buf_puts(b, "\n");
  }
  if (rel->emit_merkle_root) {
    buf_puts(b, MERKLE_ROOT_FN);
    buf_puts(b, "\n");
  }
  if (rel->inline_params) {
    buf_puts(b, "fn main(dig: pub Field");
    for (i = 0; i < rel->dg_count; i++) {
      buf_printf(b, ", %s: %s", rel->inputs[i].name, noir_type_str(rel->inputs[i].type));
    }
    for (i = 0; i < rel->extra_count; i++) {
      buf_printf(b, ", %s: %s", rel->extras[i].name, noir_type_str(rel->extras[i].type));
    }
    buf_puts(b, ") {\n");
  } else {
    buf_puts(b, "fn main(\n    dig: pub Field,\n");
    for (i = 0; i < rel->dg_count; i++) {
      buf_printf(b, "    %s: %s,\n", rel->inputs[i].name, noir_type_str(rel->inputs[i].type));
    }
    for (i = 0; i < rel->extra_count; i++) {
      buf_printf(b, "    %s: %s,\n", rel->extras[i].name, noir_type_str(rel->extras[i].type));
    }
    buf_puts(b, ") {\n");
  }
  buf_puts(b, rel->body);
  buf_puts(b, "    assert(dg([");
  for (i = 0; i < rel->dg_count; i++) {
    if (i > 0u) buf_puts(b, ", ");
    buf_puts(b, rel->inputs[i].name);
    if (rel->inputs[i].type == NOIR_U64) buf_puts(b, " as Field");
  }
  buf_puts(b, "]) == dig);\n}\n");
}

static void emit_nargo_toml(T2Buf *b, const T2Rel *rel) {
  buf_printf(b,
             "[package]\n"
             "name = \"t2_%s\"\n"
             "type = \"bin\"\n"
             "authors = [\"\"]\n"
             "\n"
             "[dependencies]\n"
             "poseidon = { tag = \"v0.1.1\", git = \"https://github.com/noir-lang/poseidon\" }\n",
             rel->name);
}

static int write_file_bytes(const char *path, const T2Buf *b, Diag *diag) {
  FILE *f = fopen(path, "wb");
  size_t wrote;
  int close_err;
  if (f == NULL) {
    diag_fail(diag, "IO", NULL, "cannot write '%s'", path);
    return 0;
  }
  wrote = fwrite(b->data, 1, b->len, f);
  close_err = fclose(f);
  if (wrote != b->len || close_err != 0) {
    diag_fail(diag, "IO", NULL, "cannot write '%s'", path);
    return 0;
  }
  return 1;
}

static char *join_path(Arena *arena, const char *dir, const char *file) {
  size_t dlen = strlen(dir);
  size_t flen = strlen(file);
  char *p;
  while (dlen > 1u && dir[dlen - 1u] == '/') dlen--;
  p = arena_alloc(arena, dlen + 1u + flen + 1u);
  if (p == NULL) return NULL;
  memcpy(p, dir, dlen);
  p[dlen] = '/';
  memcpy(p + dlen + 1u, file, flen + 1u);
  return p;
}

static int check_output_path(const char *path, Diag *diag) {
  struct stat st;
  if (lstat(path, &st) == 0) {
    if (S_ISREG(st.st_mode)) return 1;
  } else if (errno == ENOENT) {
    return 1;
  }
  return diag_fail(diag, "IO", NULL, "cannot replace '%s'", path);
}

static int save_project(Arena *arena, const char *dir, const T2Buf *main_buf, const T2Buf *toml_buf, Diag *diag) {
  char *main_path = join_path(arena, dir, "main.nr");
  char *toml_path = join_path(arena, dir, "Nargo.toml");
  char *temp_dir = join_path(arena, dir, ".langc-t2.XXXXXX");
  char *temp_main;
  char *temp_toml;
  char *backup;
  int fd;
  int backed_up = 0;
  int ok = 0;
  if (main_path == NULL || toml_path == NULL || temp_dir == NULL) {
    return diag_fail(diag, "OOM", NULL, "no memory for T2 output paths");
  }
  fd = open(dir, O_RDONLY | O_DIRECTORY);
  if (fd < 0) return diag_fail(diag, "IO", NULL, "cannot open '%s'", dir);
  /* Serialize exports into this directory, including rollback. */
  if (flock(fd, LOCK_EX) != 0 || mkdtemp(temp_dir) == NULL) {
    close(fd);
    return diag_fail(diag, "IO", NULL, "cannot prepare output in '%s'", dir);
  }
  temp_main = join_path(arena, temp_dir, "main.nr");
  temp_toml = join_path(arena, temp_dir, "Nargo.toml");
  backup = join_path(arena, temp_dir, "previous.toml");
  if (temp_main == NULL || temp_toml == NULL || backup == NULL) {
    diag_fail(diag, "OOM", NULL, "no memory for T2 temporary paths");
    goto done;
  }
  if (!check_output_path(main_path, diag) || !check_output_path(toml_path, diag) ||
      !write_file_bytes(temp_main, main_buf, diag) || !write_file_bytes(temp_toml, toml_buf, diag)) goto done;
  /* Preserve the manifest until the circuit has been published. */
  if (link(toml_path, backup) == 0) {
    backed_up = 1;
  } else if (errno != ENOENT) {
    diag_fail(diag, "IO", NULL, "cannot save previous '%s'", toml_path);
    goto done;
  }
  if (rename(temp_toml, toml_path) != 0) {
    diag_fail(diag, "IO", NULL, "cannot replace '%s'", toml_path);
    goto done;
  }
  if (rename(temp_main, main_path) != 0) {
    int restored = backed_up ? rename(backup, toml_path) : unlink(toml_path);
    if (restored != 0 && backed_up) {
      diag_fail(diag, "IO", NULL, "cannot replace '%s' or restore manifest from '%s'", main_path, backup);
      backup = NULL; /* Keep the previous manifest for recovery. */
    } else if (restored != 0) {
      diag_fail(diag, "IO", NULL, "cannot replace '%s' or remove '%s'", main_path, toml_path);
    } else {
      diag_fail(diag, "IO", NULL, "cannot replace '%s'", main_path);
    }
    goto done;
  }
  ok = 1;
done:
  if (temp_main != NULL) unlink(temp_main);
  if (temp_toml != NULL) unlink(temp_toml);
  if (backup != NULL) unlink(backup);
  rmdir(temp_dir);
  close(fd);
  return ok;
}

int t2_export(Arena *arena, const Machine *m, const char *name, const char *out_dir, FILE *out, Diag *diag) {
  const T2Rel *rel = lookup_rel(name);
  DgChain chain;
  T2Globals g;
  T2Buf main_buf;
  T2Buf toml_buf;
  size_t wrote;
  if (rel == NULL) {
    diag_fail(diag, "USAGE", NULL, "unknown t2 relation '%s'", name == NULL ? "" : name);
    return 2;
  }
  memset(&chain, 0, sizeof chain);
  if (!read_dg_chain(m, rel, &chain, diag)) return 1;
  if (!read_globals(m, rel, &chain, &g, diag)) return 1;
  main_buf.data = arena_alloc(arena, T2_BUF_CAP);
  if (main_buf.data == NULL) {
    diag_fail(diag, "OOM", NULL, "no memory for T2 main.nr");
    return 2;
  }
  main_buf.len = 0u;
  main_buf.cap = T2_BUF_CAP;
  main_buf.err = 0;
  emit_main_nr(&main_buf, rel, &g);
  if (main_buf.err) {
    diag_fail(diag, "OOM", NULL, "T2 main.nr exceeds buffer capacity");
    return 2;
  }
  if (out_dir == NULL) {
    wrote = main_buf.len == 0u ? 0u : fwrite(main_buf.data, 1, main_buf.len, out);
    if (wrote != main_buf.len || fflush(out) != 0 || ferror(out)) {
      diag_fail(diag, "IO", NULL, "cannot write T2 main.nr");
      return 2;
    }
    return 0;
  }
  toml_buf.data = arena_alloc(arena, 1024u);
  if (toml_buf.data == NULL) {
    diag_fail(diag, "OOM", NULL, "no memory for T2 Nargo.toml");
    return 2;
  }
  toml_buf.len = 0u;
  toml_buf.cap = 1024u;
  toml_buf.err = 0;
  emit_nargo_toml(&toml_buf, rel);
  if (toml_buf.err) {
    diag_fail(diag, "OOM", NULL, "T2 Nargo.toml exceeds buffer capacity");
    return 2;
  }
  return save_project(arena, out_dir, &main_buf, &toml_buf, diag) ? 0 : 2;
}
