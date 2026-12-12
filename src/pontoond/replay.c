/* Log parser and replay driver for pontoon-lang S11 (pontoond).
 * Pure verifier: all state transition checks run inside the T1 Wasm module. */
#include "replay.h"

#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum {
  OFF_MEMBERS = 192u, OFF_POOLS = 59616u, OFF_HOLDS = 60264u, OFF_LOGS = 62704u,
  OFF_AM_BASE = 59616u, OFF_AM_CLOSES = 119040u, OFF_AM_SIGS = 135432u,
  BOUND_SM = 16u, BOUND_LG = 1024u, REASON_N = 15u,
  MOVE_WIDTH = 13u, BW_WIDTH = 14u, LEGACY_MIN = 2u,
  OFF_BT_SIGS = OFF_MEMBERS + 8u * (1u + BOUND_SM * 16u),
  OFF_BT_MOVES = OFF_BT_SIGS + 8u * (1u + BOUND_SM * 40u),
  OFF_BT_RELS = OFF_BT_MOVES + 8u * (1u + BOUND_SM * BW_WIDTH),
  R_OVER_CAP = 0u, R_BAD_WITNESS = 1u, R_BAD_STATE = 6u, R_BAD_CLOSE = 13u, R_NO_DOMAIN = 14u
};

/* Flat u64 word list storing n records of stride k words in exact wire order. */
typedef struct { uint64_t *d; size_t n, cap; } WList;
typedef struct { uint64_t t, delay, key[16], batch; WList members, rules, depths, prices; } ParamsRec;
typedef struct { WList moves, releases, sigs; } BatchRec;
typedef struct { ParamsRec next; uint64_t new_root, stmt_root, stmt_height; WList closes, sigs; } AmendRec;
typedef ReplayEntryKind EntryKind;
#define ENT_ATTEST REPLAY_KIND_ATTEST
#define ENT_QUOTE REPLAY_KIND_QUOTE
#define ENT_RELEASE REPLAY_KIND_RELEASE
#define ENT_REFUND REPLAY_KIND_REFUND
#define ENT_ADD REPLAY_KIND_ADD
#define ENT_REMOVE REPLAY_KIND_REMOVE
#define ENT_AMEND REPLAY_KIND_AMEND
#define ENT_BATCH REPLAY_KIND_BATCH
typedef struct { EntryKind kind; uint64_t lw[29]; AmendRec *amend; BatchRec *batch; } EntryRec;
typedef struct { int has_params, needs_step; ParamsRec params; WList pools, holds; EntryRec *ents; size_t n_ents, cap_ents; } LogFile;
typedef struct { ParamsRec cur, next; uint64_t ss_at, batch_run; WList pools, moves, nfs, holds, pays, rels; } GovState;
typedef struct { uint64_t calls, steps; } RStats;

static const char *const REASONS[REASON_N] = {
  "overCap", "badWitness", "belowFloor", "reused", "smallBatch",
  "stale", "badState", "notDue", "badShares", "lastShare",
  "badCert", "belowTMin", "badPrice", "badClose", "noDomain"
};

const char *replay_reason_str(uint64_t code) { return code < REASON_N ? REASONS[code] : NULL; }

int replay_parse_u64(const char *s, uint64_t *out) {
  char tmp[64], *end = NULL; size_t n = strlen(s); int base = 10; unsigned long long v;
  if (n == 0u || n >= sizeof tmp) return 0;
  memcpy(tmp, s, n + 1u);
  if (n > 1u && tmp[n - 1u] == 'w') { tmp[n - 1u] = '\0'; n--; }
  if (n == 0u || tmp[0] < '0' || tmp[0] > '9') return 0;
  if (n > 2u && tmp[0] == '0' && (tmp[1] == 'x' || tmp[1] == 'X')) base = 16;
  errno = 0; v = strtoull(tmp, &end, base);
  if (errno != 0 || end == NULL || *end != '\0') return 0;
  *out = (uint64_t)v; return 1;
}

const char *replay_line_error(ReplayLineError err) {
  return err == REPLAY_LINE_NUL ? "NUL byte in text input" : "read error or out of memory";
}

char *replay_read_line(FILE *f, ReplayLineError *err) {
  size_t cap = 256u, len = 0u; char *buf = malloc(cap); int ch;
  *err = REPLAY_LINE_OK;
  if (buf == NULL) { *err = REPLAY_LINE_IO; return NULL; }
  for (;;) {
    ch = fgetc(f);
    if (ch == EOF) {
      if (ferror(f)) { free(buf); *err = REPLAY_LINE_IO; return NULL; }
      if (len == 0u) { free(buf); return NULL; }
      break;
    }
    if (ch == '\n') break;
    if (ch == '\0') { free(buf); *err = REPLAY_LINE_NUL; return NULL; }
    if (len + 2u >= cap) {
      char *nb;
      if (cap > SIZE_MAX / 2u) { free(buf); *err = REPLAY_LINE_IO; return NULL; }
      nb = realloc(buf, cap * 2u);
      if (nb == NULL) { free(buf); *err = REPLAY_LINE_IO; return NULL; }
      buf = nb; cap *= 2u;
    }
    buf[len++] = (char)ch;
  }
  if (len > 0u && buf[len - 1u] == '\r') len--;
  buf[len] = '\0'; return buf;
}

static int wl_add(WList *l, const uint64_t *el, size_t k, int front) {
  if (l->n == l->cap) {
    size_t nc; uint64_t *nb;
    if (l->cap > SIZE_MAX / 2u) return 0;
    nc = l->cap == 0u ? 16u : l->cap * 2u;
    if (nc > SIZE_MAX / (k * sizeof(uint64_t))) return 0;
    nb = realloc(l->d, nc * k * sizeof(uint64_t));
    if (nb == NULL) return 0;
    l->d = nb; l->cap = nc;
  }
  if (front && l->n > 0u) memmove(l->d + k, l->d, l->n * k * sizeof(uint64_t));
  memcpy(l->d + (front ? 0u : l->n * k), el, k * sizeof(uint64_t));
  l->n++; return 1;
}

static int wl_clone(WList *dst, const WList *src, size_t k) {
  memset(dst, 0, sizeof *dst);
  if (src->n == 0u) return 1;
  if ((dst->d = malloc(src->n * k * sizeof(uint64_t))) == NULL) return 0;
  memcpy(dst->d, src->d, src->n * k * sizeof(uint64_t));
  dst->n = dst->cap = src->n; return 1;
}

static int key_eq(const uint64_t *a, const uint64_t *b) {
  size_t i;
  for (i = 0u; i < 16u; i++) if ((a[i] & 0xFFFFFFFFull) != (b[i] & 0xFFFFFFFFull)) return 0;
  return 1;
}
static void params_free(ParamsRec *p) {
  free(p->members.d); free(p->rules.d); free(p->depths.d); free(p->prices.d); memset(p, 0, sizeof *p);
}
static int wl_match(const uint64_t *el, int mode, uint64_t a, uint64_t b, const uint64_t *key) {
  return mode == 0 ? (el[0] == a && el[1] == b) : (mode == 1 ? el[5] == a : (el[0] == a && el[1] == b && key_eq(el + 2u, key)));
}
static const uint64_t *wl_find(const WList *l, size_t k, int mode, uint64_t a, uint64_t b, const uint64_t *key) {
  size_t i;
  for (i = 0u; i < l->n; i++) if (wl_match(l->d + i * k, mode, a, b, key)) return l->d + i * k;
  return NULL;
}
static void wl_drop(WList *l, size_t k, int mode, uint64_t a, uint64_t b, const uint64_t *key) {
  size_t i, w = 0u;
  for (i = 0u; i < l->n; i++)
    if (!wl_match(l->d + i * k, mode, a, b, key)) {
      if (w != i) memmove(l->d + w * k, l->d + i * k, k * sizeof(uint64_t));
      w++;
    }
  l->n = w;
}
static int wl_put(WList *l, size_t k, int mode, uint64_t a, uint64_t b, const uint64_t *key, const uint64_t *el) {
  wl_drop(l, k, mode, a, b, key); return wl_add(l, el, k, 1);
}
static int params_clone(ParamsRec *dst, const ParamsRec *src, const WList *drop) {
  size_t i; memset(dst, 0, sizeof *dst);
  dst->t = src->t; dst->delay = src->delay; memcpy(dst->key, src->key, sizeof dst->key);
  dst->batch = src->batch;
  if (!wl_clone(&dst->members, &src->members, 16u) || !wl_clone(&dst->depths, &src->depths, 2u) ||
      !wl_clone(&dst->prices, &src->prices, 1u)) { params_free(dst); return 0; }
  for (i = 0u; i < src->rules.n; i++) {
    const uint64_t *r = src->rules.d + 4u * i;
    if (drop != NULL && wl_find(drop, 2u, 0, r[0], r[1], NULL) != NULL) continue;
    if (!wl_add(&dst->rules, r, 4u, 0)) { params_free(dst); return 0; }
  }
  return 1;
}
static void log_free(LogFile *lf) {
  size_t i; params_free(&lf->params); free(lf->pools.d); free(lf->holds.d);
  for (i = 0u; i < lf->n_ents; i++) {
    AmendRec *am = lf->ents[i].amend;
    BatchRec *bt = lf->ents[i].batch;
    if (am != NULL) {
      params_free(&am->next); free(am->closes.d); free(am->sigs.d); free(am);
    }
    if (bt != NULL) {
      free(bt->moves.d); free(bt->releases.d); free(bt->sigs.d); free(bt);
    }
  }
  free(lf->ents); memset(lf, 0, sizeof *lf);
}
static void state_free(GovState *st) {
  params_free(&st->cur); params_free(&st->next);
  free(st->pools.d); free(st->moves.d); free(st->nfs.d);
  free(st->holds.d); free(st->pays.d); free(st->rels.d); memset(st, 0, sizeof *st);
}

static WList *params_wlist(ParamsRec *p, const char *kw, size_t *k) {
  if (strcmp(kw, "member") == 0) { *k = 16u; return &p->members; }
  if (strcmp(kw, "poolrule") == 0) { *k = 4u; return &p->rules; }
  if (strcmp(kw, "depth") == 0) { *k = 2u; return &p->depths; }
  if (strcmp(kw, "price") == 0) { *k = 1u; return &p->prices; }
  return NULL;
}

static int parse_words(char **toks, size_t ntok, size_t want, uint64_t *out, size_t ln, char *eb, size_t ec) {
  size_t i;
  if (ntok != want + 1u) { snprintf(eb, ec, "line %lu: '%s' expects %lu fields", (unsigned long)ln, toks[0], (unsigned long)want); return 0; }
  for (i = 0u; i < want; i++)
    if (!replay_parse_u64(toks[i + 1u], &out[i])) { snprintf(eb, ec, "line %lu: bad u64 '%s'", (unsigned long)ln, toks[i + 1u]); return 0; }
  return 1;
}

static int parse_log_file(const char *path, LogFile *lf, char *eb, size_t ec) {
  FILE *f = fopen(path, "rb");
  size_t ln = 0u; int saw_entry = 0, in_amend = 0; ReplayLineError line_err; AmendRec *am = NULL;
  BatchRec *bt = NULL;
  memset(lf, 0, sizeof *lf);
  if (f == NULL) { snprintf(eb, ec, "cannot open log '%s'", path); return 0; }
  for (;;) {
    char *line = replay_read_line(f, &line_err), *toks[44], *p, *kw;
    size_t ntok = 0u, k = 0u; uint64_t w[40]; WList *dst = NULL;
    if (line == NULL) break;
    ln++;
    if ((p = strchr(line, '#')) != NULL) *p = '\0';
    for (p = line; *p != '\0'; ) {
      while (*p == ' ' || *p == '\t') p++;
      if (*p == '\0') break;
      if (ntok >= 43u) { snprintf(eb, ec, "line %lu: too many fields", (unsigned long)ln); free(line); goto fail; }
      toks[ntok++] = p; while (*p != '\0' && *p != ' ' && *p != '\t') p++;
      if (*p != '\0') *p++ = '\0';
    }
    if (ntok == 0u) { free(line); continue; }
    kw = toks[0];
    if (bt != NULL) {
      if (strcmp(kw, "end_batch") == 0) {
        if (!parse_words(toks, ntok, 0u, w, ln, eb, ec)) { free(line); goto fail; }
        bt = NULL; free(line); continue;
      }
      if (strcmp(kw, "bt_move") == 0 && bt->releases.n == 0u && bt->sigs.n == 0u) {
        dst = &bt->moves; k = 3u;
      } else if (strcmp(kw, "bt_release") == 0 && bt->sigs.n == 0u) {
        dst = &bt->releases; k = 2u;
      } else if (strcmp(kw, "bt_sig") == 0) {
        dst = &bt->sigs; k = 40u;
      } else {
        snprintf(eb, ec, "line %lu: unexpected '%s' in batch", (unsigned long)ln, kw); free(line); goto fail;
      }
      if (dst->n >= BOUND_SM) {
        snprintf(eb, ec, "line %lu: too many '%s' rows", (unsigned long)ln, kw); free(line); goto fail;
      }
      if (!parse_words(toks, ntok, k, w, ln, eb, ec)) { free(line); goto fail; }
      if (!wl_add(dst, w, k, 0)) { free(line); goto oom; }
      free(line); continue;
    }
    if (in_amend) {
      if (strcmp(kw, "end_amend") == 0) {
        if (!parse_words(toks, ntok, 0u, w, ln, eb, ec)) { free(line); goto fail; }
        in_amend = 0; am = NULL; free(line); continue;
      }
      if (strncmp(kw, "am_", 3u) == 0) {
        dst = params_wlist(&am->next, kw + 3, &k);
        if (dst == NULL && strcmp(kw + 3, "close") == 0) { dst = &am->closes; k = 2u; }
        else if (dst == NULL && strcmp(kw + 3, "sig") == 0) { dst = &am->sigs; k = 40u; }
      }
      if (dst == NULL) { snprintf(eb, ec, "line %lu: unexpected '%s' in amend", (unsigned long)ln, kw); free(line); goto fail; }
      if (!parse_words(toks, ntok, k, w, ln, eb, ec)) { free(line); goto fail; }
      if (!wl_add(dst, w, k, 0)) { free(line); goto oom; }
      free(line); continue;
    }
    if (strcmp(kw, "params") == 0) {
      if (saw_entry || lf->has_params || !parse_words(toks, ntok, ntok == 20u ? 19u : 18u, w, ln, eb, ec)) {
        if (saw_entry || lf->has_params) snprintf(eb, ec, "line %lu: bad params", (unsigned long)ln);
        free(line); goto fail;
      }
      lf->params.t = w[0]; lf->params.delay = w[1]; memcpy(lf->params.key, w + 2u, 16u * sizeof(uint64_t));
      lf->params.batch = ntok == 20u ? w[18] : LEGACY_MIN;
      lf->has_params = 1; free(line); continue;
    }
    dst = params_wlist(&lf->params, kw, &k);
    if (dst == NULL && strcmp(kw, "pool") == 0) { dst = &lf->pools; k = 5u; }
    else if (dst == NULL && strcmp(kw, "holding") == 0) { dst = &lf->holds; k = 19u; }
    if (dst != NULL) {
      if (saw_entry || !parse_words(toks, ntok, k, w, ln, eb, ec)) {
        if (saw_entry) snprintf(eb, ec, "line %lu: genesis '%s' after entry", (unsigned long)ln, kw);
        free(line); goto fail;
      }
      if (!wl_add(dst, w, k, 0)) { free(line); goto oom; }
      free(line); continue;
    }
    saw_entry = 1;
    {
      EntryRec e; memset(&e, 0, sizeof e);
      if (strcmp(kw, "attest") == 0 || strcmp(kw, "quote") == 0) {
        size_t nw = kw[0] == 'a' ? 11u : 12u;
        if (!parse_words(toks, ntok, nw, w, ln, eb, ec)) { free(line); goto fail; }
        e.kind = kw[0] == 'a' ? ENT_ATTEST : ENT_QUOTE; e.lw[0] = (uint64_t)e.kind;
        memcpy(e.lw + 1u, w, nw * sizeof(uint64_t));
      } else if (strcmp(kw, "release") == 0 || strcmp(kw, "refund") == 0) {
        if (!parse_words(toks, ntok, 2u, w, ln, eb, ec)) { free(line); goto fail; }
        e.kind = kw[2] == 'l' ? ENT_RELEASE : ENT_REFUND; e.lw[0] = (uint64_t)e.kind; e.lw[1] = w[0]; e.lw[2] = w[1];
      } else if (strcmp(kw, "add") == 0 || strcmp(kw, "remove") == 0) {
        if (!parse_words(toks, ntok, 22u, w, ln, eb, ec)) { free(line); goto fail; }
        e.kind = kw[0] == 'a' ? ENT_ADD : ENT_REMOVE; e.lw[0] = (uint64_t)e.kind;
        memcpy(e.lw + 1u, w, 6u * sizeof(uint64_t)); memcpy(e.lw + 13u, w + 6u, 16u * sizeof(uint64_t));
      } else if (strcmp(kw, "batch") == 0) {
        if (!parse_words(toks, ntok, 6u, w, ln, eb, ec)) { free(line); goto fail; }
        if ((bt = calloc(1u, sizeof *bt)) == NULL) { free(line); goto oom; }
        e.kind = ENT_BATCH; e.lw[0] = (uint64_t)e.kind; memcpy(e.lw + 1u, w, 6u * sizeof(uint64_t));
        e.batch = bt; lf->needs_step = 1;
      } else if (strcmp(kw, "amend") == 0) {
        if (!parse_words(toks, ntok, ntok == 24u ? 23u : 22u, w, ln, eb, ec)) { free(line); goto fail; }
        if ((am = calloc(1u, sizeof *am)) == NULL) { free(line); goto oom; }
        am->next.batch = ntok == 24u ? w[22] : LEGACY_MIN;
        am->next.t = w[1]; am->next.delay = w[2]; memcpy(am->next.key, w + 3u, 16u * sizeof(uint64_t));
        am->new_root = w[19]; am->stmt_root = w[20]; am->stmt_height = w[21];
        e.kind = ENT_AMEND; e.lw[0] = 6u; e.lw[1] = w[0]; e.amend = am; lf->needs_step = 1; in_amend = 1;
      } else { snprintf(eb, ec, "line %lu: unknown record '%s'", (unsigned long)ln, kw); free(line); goto fail; }
      if (lf->n_ents == lf->cap_ents) {
        size_t nc; EntryRec *nb;
        if (lf->cap_ents > SIZE_MAX / 2u) { free(e.amend); free(e.batch); free(line); goto oom; }
        nc = lf->cap_ents == 0u ? 16u : lf->cap_ents * 2u;
        if (nc > SIZE_MAX / sizeof *nb) { free(e.amend); free(e.batch); free(line); goto oom; }
        nb = realloc(lf->ents, nc * sizeof *nb);
        if (nb == NULL) { free(e.amend); free(e.batch); free(line); goto oom; }
        lf->ents = nb; lf->cap_ents = nc;
      }
      lf->ents[lf->n_ents++] = e;
    }
    free(line);
  }
  fclose(f);
  if (line_err != REPLAY_LINE_OK) {
    snprintf(eb, ec, "line %lu: %s", (unsigned long)(ln + 1u), replay_line_error(line_err));
    goto fail_open;
  }
  if (in_amend) { snprintf(eb, ec, "unclosed amend block"); goto fail_open; }
  if (bt != NULL) { snprintf(eb, ec, "unclosed batch block"); goto fail_open; }
  if (!lf->has_params) { snprintf(eb, ec, "missing genesis params"); goto fail_open; }
  return 1;
oom: snprintf(eb, ec, "out of memory parsing log");
fail: fclose(f);
fail_open: log_free(lf); return 0;
}

static int wl_write(WasmInstance *inst, uint64_t off, size_t bound, const uint64_t *d,
                    size_t n, size_t k, char *eb, size_t ec) {
  uint64_t cnt = (uint64_t)n; WasmErr err;
  if (n > bound) { snprintf(eb, ec, "host list count %lu > %lu", (unsigned long)n, (unsigned long)bound); return 0; }
  err = wasm_mem_write_u64s(inst, off, &cnt, 1u);
  if (err == WASM_OK && n > 0u) err = wasm_mem_write_u64s(inst, off + 8u, d, n * k);
  if (err != WASM_OK) { snprintf(eb, ec, "memory write failed: %s", wasm_err_str(err)); return 0; }
  return 1;
}

static int write_params(WasmInstance *inst, uint64_t base, const ParamsRec *p, char *eb, size_t ec) {
  return wl_write(inst, base, BOUND_SM, p->members.d, p->members.n, 16u, eb, ec) &&
         wl_write(inst, base + 2056u, BOUND_LG, p->rules.d, p->rules.n, 4u, eb, ec) &&
         wl_write(inst, base + 34832u, BOUND_LG, p->depths.d, p->depths.n, 2u, eb, ec) &&
         wl_write(inst, base + 51224u, BOUND_LG, p->prices.d, p->prices.n, 1u, eb, ec);
}

static ReplayStatus call_t1(WasmModule *mod, WasmInstance *inst, const char *name,
                            const uint64_t *argv, uint32_t argc, uint64_t *out, size_t out_n,
                            const ReplayOpts *opts, RStats *rs, uint64_t *why, char *eb, size_t ec) {
  uint32_t fi = 0u, pc = 0u, rc = 0u; uint64_t res = 0u; WasmStats st; WasmErr err; char werr[128];
  if (!wasm_find_export_func(mod, name, &fi, &pc, &rc)) { snprintf(eb, ec, "missing export '%s'", name); return REPLAY_ERROR; }
  if (rc != 1u) { snprintf(eb, ec, "export '%s' must return 1 value", name); return REPLAY_ERROR; }
  memset(&st, 0, sizeof st); werr[0] = '\0';
  err = wasm_call(inst, fi, argv, argc, opts->step_limit, &res, &st, werr, sizeof werr);
  rs->calls++; rs->steps += st.steps;
  if (err != WASM_OK) { snprintf(eb, ec, "%s failed: %s (%s)", name, wasm_err_str(err), werr); return REPLAY_ERROR; }
  if (res != 0u) { snprintf(eb, ec, "%s returned status %llu", name, (unsigned long long)res); return REPLAY_ERROR; }
  if ((err = wasm_mem_read_u64s(inst, 0u, out, out_n)) != WASM_OK) { snprintf(eb, ec, "out read failed: %s", wasm_err_str(err)); return REPLAY_ERROR; }
  if (out[0] > 1u || (out[0] == 1u && out[1] >= REASON_N)) { snprintf(eb, ec, "invalid verdict from %s", name); return REPLAY_ERROR; }
  if (out[0] == 1u) { *why = out[1]; return REPLAY_REJECT; }
  return REPLAY_ACCEPT;
}

static ReplayStatus call_gov_replay(WasmModule *mod, WasmInstance *inst, const ParamsRec *p,
                                    const uint64_t *pools, size_t np, const uint64_t *holds, size_t nh,
                                    const uint64_t *logs, size_t nl, uint64_t *out, const ReplayOpts *opts,
                                    RStats *rs, uint64_t *why, char *eb, size_t ec) {
  uint64_t argv[19];
  if (!write_params(inst, OFF_MEMBERS, p, eb, ec) ||
      !wl_write(inst, OFF_POOLS, BOUND_SM, pools, np, 5u, eb, ec) ||
      !wl_write(inst, OFF_HOLDS, BOUND_SM, holds, nh, 19u, eb, ec) ||
      !wl_write(inst, OFF_LOGS, BOUND_SM, logs, nl, 29u, eb, ec)) return REPLAY_ERROR;
  argv[0] = p->t; argv[1] = p->delay; memcpy(argv + 2u, p->key, 16u * sizeof(uint64_t));
  argv[18] = p->batch;
  return call_t1(mod, inst, "govReplayT1", argv, 19u, out, 15u, opts, rs, why, eb, ec);
}

static int sum_col(const WList *l, size_t k, size_t col, uint64_t *acc) {
  size_t i;
  for (i = 0u; i < l->n; i++) {
    uint64_t v = l->d[i * k + col];
    if (*acc > UINT64_MAX - v) return 0;
    *acc += v;
  }
  return 1;
}

static int copy_pools(const WList *src, int sort_key, ReplayPool **out, size_t *n_out) {
  ReplayPool *arr; size_t i, j;
  *out = NULL; *n_out = 0u;
  if (src->n == 0u) return 1;
  if (src->n > SIZE_MAX / sizeof *arr) return 0;
  if ((arr = malloc(src->n * sizeof *arr)) == NULL) return 0;
  for (i = 0u; i < src->n; i++) {
    const uint64_t *p = src->d + 5u * i;
    arr[i].domain = p[0]; arr[i].token = p[1]; arr[i].asset = p[2]; arr[i].credit = p[3]; arr[i].shares = p[4];
  }
  if (sort_key) {
    for (i = 1u; i < src->n; i++) {
      ReplayPool cur = arr[i];
      j = i;
      while (j > 0u && (arr[j - 1u].domain > cur.domain ||
                        (arr[j - 1u].domain == cur.domain && arr[j - 1u].token > cur.token))) {
        arr[j] = arr[j - 1u]; j--;
      }
      arr[j] = cur;
    }
  }
  *out = arr; *n_out = src->n;
  return 1;
}

static int copy_params(const ParamsRec *src, ReplayParams *dst) {
  size_t i;
  memset(dst, 0, sizeof *dst);
  dst->threshold = src->t; dst->delay = src->delay; dst->members = src->members.n;
  dst->batch_min = src->batch;
  if (src->rules.n > 0u) {
    if (src->rules.n > SIZE_MAX / sizeof *dst->rules) return 0;
    if ((dst->rules = malloc(src->rules.n * sizeof *dst->rules)) == NULL) return 0;
    for (i = 0u; i < src->rules.n; i++) {
      const uint64_t *r = src->rules.d + 4u * i;
      dst->rules[i].domain = r[0]; dst->rules[i].token = r[1]; dst->rules[i].fee_bps = r[2]; dst->rules[i].cap = r[3];
    }
    dst->n_rules = src->rules.n;
  }
  if (src->depths.n > 0u) {
    if (src->depths.n > SIZE_MAX / sizeof *dst->depths) return 0;
    if ((dst->depths = malloc(src->depths.n * sizeof *dst->depths)) == NULL) return 0;
    for (i = 0u; i < src->depths.n; i++) {
      const uint64_t *d = src->depths.d + 2u * i;
      dst->depths[i].domain = d[0]; dst->depths[i].min_depth = d[1];
    }
    dst->n_depths = src->depths.n;
  }
  if (src->prices.n > 0u) {
    if (src->prices.n > SIZE_MAX / sizeof *dst->prices) return 0;
    if ((dst->prices = malloc(src->prices.n * sizeof *dst->prices)) == NULL) return 0;
    memcpy(dst->prices, src->prices.d, src->prices.n * sizeof(uint64_t));
    dst->n_prices = src->prices.n;
  }
  return 1;
}

static void rparams_free(ReplayParams *p) {
  free(p->rules); free(p->depths); free(p->prices); memset(p, 0, sizeof *p);
}

void replay_report_free(ReplayReport *rep) {
  if (rep == NULL) return;
  free(rep->genesis_pools); free(rep->final_pools); free(rep->verdicts);
  rparams_free(&rep->cur); rparams_free(&rep->next);
  memset(rep, 0, sizeof *rep);
}

/* A batch step reuses the active rules and attested deposits. The guest
 * verifies both ordered lists and returns the two final asset balances. */
static ReplayStatus run_batch(WasmModule *mod, WasmInstance *inst, GovState *st,
                              const ParamsRec *act, const EntryRec *e, const ReplayOpts *opts,
                              RStats *rs, uint64_t *why, char *eb, size_t ec) {
  const BatchRec *bt = e->batch;
  const uint64_t *n = e->lw + 2u; /* run, source pair, destination pair */
  const uint64_t *ps = wl_find(&st->pools, 5u, 0, n[1], n[2], NULL);
  const uint64_t *pd = wl_find(&st->pools, 5u, 0, n[3], n[4], NULL);
  const uint64_t *rsrc = wl_find(&act->rules, 4u, 0, n[1], n[2], NULL);
  const uint64_t *rdst = wl_find(&act->rules, 4u, 0, n[3], n[4], NULL);
  uint64_t rows[BOUND_SM * BW_WIDTH], argv[18], out[3];
  size_t i;
  ReplayStatus result;
  if (ps == NULL || pd == NULL || rsrc == NULL || rdst == NULL) {
    *why = R_BAD_STATE; return REPLAY_REJECT;
  }
  for (i = 0u; i < bt->moves.n; i++) {
    const uint64_t *m = bt->moves.d + i * 3u;
    const uint64_t *mv = wl_find(&st->moves, MOVE_WIDTH, 1, m[0], 0u, NULL);
    uint64_t *row = rows + i * BW_WIDTH;
    if (mv == NULL) { *why = R_BAD_STATE; return REPLAY_REJECT; }
    memcpy(row, mv, 9u * sizeof(uint64_t));
    row[9] = mv[11]; row[10] = m[1]; row[11] = mv[12]; row[12] = mv[9]; row[13] = m[2];
  }
  if (!wl_write(inst, OFF_MEMBERS, BOUND_SM, act->members.d, act->members.n, 16u, eb, ec) ||
      !wl_write(inst, OFF_BT_SIGS, BOUND_SM, bt->sigs.d, bt->sigs.n, 40u, eb, ec) ||
      !wl_write(inst, OFF_BT_MOVES, BOUND_SM, rows, bt->moves.n, BW_WIDTH, eb, ec) ||
      !wl_write(inst, OFF_BT_RELS, BOUND_SM, bt->releases.d, bt->releases.n, 2u, eb, ec))
    return REPLAY_ERROR;
  argv[0] = act->t; argv[1] = act->batch; argv[2] = act->delay;
  argv[3] = st->batch_run; argv[4] = n[0]; argv[5] = e->lw[1];
  argv[6] = ps[0]; argv[7] = ps[1]; argv[8] = ps[2]; argv[9] = rsrc[2]; argv[10] = rsrc[3]; argv[11] = ps[4];
  argv[12] = pd[0]; argv[13] = pd[1]; argv[14] = pd[2]; argv[15] = rdst[2]; argv[16] = rdst[3]; argv[17] = pd[4];
  result = call_t1(mod, inst, "batchReplayT1", argv, 18u, out, 3u, opts, rs, why, eb, ec);
  if (result != REPLAY_ACCEPT) return result;
  for (i = 0u; i < bt->releases.n; i++) {
    if (!wl_add(&st->rels, bt->releases.d + 2u * i + 1u, 1u, 1)) {
      snprintf(eb, ec, "out of memory recording releases"); return REPLAY_ERROR;
    }
  }
  st->pools.d[(size_t)(ps - st->pools.d) + 2u] = out[1];
  st->pools.d[(size_t)(pd - st->pools.d) + 2u] = out[2];
  for (i = 0u; i < bt->moves.n; i++) {
    const uint64_t *m = bt->moves.d + i * 3u;
    if (m[2] == 1u) wl_drop(&st->moves, MOVE_WIDTH, 1, m[0], 0u, NULL);
  }
  st->batch_run = n[0];
  return REPLAY_ACCEPT;
}

static ReplayStatus run_hybrid(WasmModule *mod, WasmInstance *inst, const LogFile *lf,
                               const ReplayOpts *opts, RStats *rs, ReplaySummary *sum,
                               uint64_t *why, ReplayReport *rep, char *eb, size_t ec) {
  GovState st; uint64_t argv[42], out[24], amends = 0u; size_t i; ReplayStatus r = REPLAY_ERROR;
  memset(&st, 0, sizeof st);
  if (rep != NULL) {
    memset(rep, 0, sizeof *rep);
    rep->parity = -1;
    rep->entries_total = lf->n_ents;
    if (!copy_pools(&lf->pools, 0, &rep->genesis_pools, &rep->n_genesis_pools) ||
        !copy_params(&lf->params, &rep->cur) || !copy_params(&lf->params, &rep->next)) goto oom;
    if (lf->n_ents > 0u) {
      if (lf->n_ents > SIZE_MAX / sizeof *rep->verdicts) goto oom;
      if ((rep->verdicts = calloc(lf->n_ents, sizeof *rep->verdicts)) == NULL) goto oom;
    }
  }
  if ((r = call_gov_replay(mod, inst, &lf->params, NULL, 0u, NULL, 0u, NULL, 0u, out, opts, rs, why, eb, ec)) != REPLAY_ACCEPT) {
    if (rep != NULL && r == REPLAY_REJECT) { rep->status = r; rep->reason = *why; rep->rejected_stage = REPLAY_STAGE_GENESIS; }
    goto done;
  }
  if (!params_clone(&st.cur, &lf->params, NULL) || !params_clone(&st.next, &lf->params, NULL) ||
      !wl_clone(&st.pools, &lf->pools, 5u) || !wl_clone(&st.holds, &lf->holds, 19u)) goto oom;
  if (rep != NULL) rep->has_final = 1;

  for (i = 0u; i < lf->n_ents; i++) {
    const EntryRec *e = &lf->ents[i]; uint64_t at = e->lw[1]; const uint64_t *n = e->lw + 2u;
    int use_cur = (at <= st.ss_at) ? 1 : 0;
    const ParamsRec *act = use_cur ? &st.cur : &st.next;
    ReplayStatus er = REPLAY_ACCEPT;
    switch (e->kind) {
      case ENT_ATTEST: {
        size_t j, off = 0u; int found = 0; uint64_t min_d = 0u;
        for (j = 0u; j < act->depths.n; j++)
          if (act->depths.d[2u * j] == n[0]) { min_d = act->depths.d[2u * j + 1u]; found = 1; break; }
        if (!found) { *why = R_NO_DOMAIN; er = REPLAY_REJECT; break; }
        argv[0] = min_d; argv[1] = act->delay; memcpy(argv + 2u, n, 10u * sizeof(uint64_t)); argv[12] = at;
        do {
          size_t chunk = st.nfs.n - off > BOUND_LG ? BOUND_LG : st.nfs.n - off;
          if (!wl_write(inst, OFF_MEMBERS, BOUND_LG, chunk > 0u ? st.nfs.d + off : NULL, chunk, 1u, eb, ec)) { r = REPLAY_ERROR; goto done; }
          if ((er = call_t1(mod, inst, "attestT1", argv, 13u, out, 13u, opts, rs, why, eb, ec)) != REPLAY_ACCEPT) break;
          off += chunk;
        } while (off < st.nfs.n);
        if (er != REPLAY_ACCEPT) break;
        out[13] = at; /* Keep the attestation height after the 12 Move words. */
        if (!wl_add(&st.moves, out + 1u, MOVE_WIDTH, 1) || !wl_add(&st.nfs, &n[5], 1u, 1)) goto oom;
        break;
      }
      case ENT_QUOTE: {
        const uint64_t *mv, *rsrc, *rdst, *ps, *pd; uint64_t pd_eff[5];
        if (n[1] > 1u || n[6] > 1u) { *why = R_BAD_WITNESS; er = REPLAY_REJECT; break; }
        mv = wl_find(&st.moves, MOVE_WIDTH, 1, n[0], 0u, NULL);
        if (mv == NULL || (rsrc = wl_find(&act->rules, 4u, 0, mv[0], mv[1], NULL)) == NULL ||
            (rdst = wl_find(&act->rules, 4u, 0, mv[6], mv[7], NULL)) == NULL ||
            (ps = wl_find(&st.pools, 5u, 0, mv[0], mv[1], NULL)) == NULL ||
            (pd = wl_find(&st.pools, 5u, 0, mv[6], mv[7], NULL)) == NULL) {
          *why = R_BAD_STATE; er = REPLAY_REJECT; break;
        }
        memcpy(pd_eff, pd, sizeof pd_eff);
        if (ps[0] == pd[0] && ps[1] == pd[1]) {
          if (n[1] == 0u) { pd_eff[2] = ps[2] <= UINT64_MAX - n[2] ? ps[2] + n[2] : ps[2]; pd_eff[3] = n[5]; }
          else { pd_eff[3] = ps[3] <= UINT64_MAX - n[2] ? ps[3] + n[2] : ps[3]; pd_eff[2] = n[5]; }
        }
        argv[0] = rsrc[2]; argv[1] = rsrc[3]; argv[2] = rdst[2]; argv[3] = rdst[3];
        memcpy(argv + 4u, ps, 5u * sizeof(uint64_t)); memcpy(argv + 9u, pd_eff, 5u * sizeof(uint64_t));
        memcpy(argv + 14u, mv, 12u * sizeof(uint64_t)); memcpy(argv + 26u, n + 1u, 10u * sizeof(uint64_t)); argv[36] = at;
        if ((er = call_t1(mod, inst, "quoteT1", argv, 37u, out, 23u, opts, rs, why, eb, ec)) != REPLAY_ACCEPT) break;
        if (!wl_put(&st.pools, 5u, 0, out[6], out[7], NULL, out + 6u)) goto oom;
        if (!(out[1] == out[6] && out[2] == out[7]) && !wl_put(&st.pools, 5u, 0, out[1], out[2], NULL, out + 1u)) goto oom;
        out[23] = mv[12];
        if (!wl_put(&st.moves, MOVE_WIDTH, 1, out[16], 0u, NULL, out + 11u)) goto oom;
        break;
      }
      case ENT_RELEASE: case ENT_REFUND: {
        const uint64_t *mv = wl_find(&st.moves, MOVE_WIDTH, 1, n[0], 0u, NULL);
        if (mv == NULL) { *why = R_BAD_STATE; er = REPLAY_REJECT; break; }
        memcpy(argv, mv, 12u * sizeof(uint64_t)); argv[12] = at;
        if ((er = call_t1(mod, inst, e->kind == ENT_RELEASE ? "releaseT1" : "refundT1",
                          argv, 13u, out, 6u, opts, rs, why, eb, ec)) != REPLAY_ACCEPT) break;
        wl_drop(&st.moves, MOVE_WIDTH, 1, n[0], 0u, NULL);
        if (!wl_add(&st.rels, &out[4], 1u, 1)) goto oom;
        break;
      }
      case ENT_ADD: case ENT_REMOVE: {
        const uint64_t *p0 = wl_find(&st.pools, 5u, 0, n[0], n[1], NULL);
        const uint64_t *h0 = wl_find(&st.holds, 19u, 2, n[0], n[1], e->lw + 13u);
        uint64_t up[5], uh[19], po[2];
        if ((er = call_gov_replay(mod, inst, act, p0, p0 ? 1u : 0u, h0, h0 ? 1u : 0u, e->lw, 1u, out, opts, rs, why, eb, ec)) != REPLAY_ACCEPT) break;
        up[0] = n[0]; up[1] = n[1]; up[2] = out[8]; up[3] = out[9]; up[4] = out[10];
        uh[0] = n[0]; uh[1] = n[1]; memcpy(uh + 2u, e->lw + 13u, 16u * sizeof(uint64_t)); uh[18] = out[11];
        if (!wl_put(&st.pools, 5u, 0, n[0], n[1], NULL, up) || !wl_put(&st.holds, 19u, 2, n[0], n[1], e->lw + 13u, uh)) goto oom;
        if (e->kind == ENT_REMOVE) { po[0] = out[12]; po[1] = out[13]; if (!wl_add(&st.pays, po, 2u, 1)) goto oom; }
        break;
      }
      case ENT_BATCH:
        er = run_batch(mod, inst, &st, act, e, opts, rs, why, eb, ec);
        break;
      case ENT_AMEND: {
        const AmendRec *am = e->amend; ParamsRec old_c, new_n; WList tp, th, ty; size_t j;
        if (!write_params(inst, OFF_MEMBERS, act, eb, ec) || !write_params(inst, OFF_AM_BASE, &am->next, eb, ec) ||
            !wl_write(inst, OFF_AM_CLOSES, BOUND_LG, am->closes.d, am->closes.n, 2u, eb, ec) ||
            !wl_write(inst, OFF_AM_SIGS, BOUND_SM, am->sigs.d, am->sigs.n, 40u, eb, ec)) { r = REPLAY_ERROR; goto done; }
        argv[0] = act->t; argv[1] = act->delay; memcpy(argv + 2u, act->key, 16u * sizeof(uint64_t));
        argv[18] = am->next.t; argv[19] = am->next.delay; memcpy(argv + 20u, am->next.key, 16u * sizeof(uint64_t));
        argv[36] = am->new_root; argv[37] = am->stmt_root; argv[38] = am->stmt_height; argv[39] = at;
        argv[40] = act->batch; argv[41] = am->next.batch;
        if ((er = call_t1(mod, inst, "govAmendT1", argv, 42u, out, 2u, opts, rs, why, eb, ec)) != REPLAY_ACCEPT) break;
        memset(&tp, 0, sizeof tp); memset(&th, 0, sizeof th); memset(&ty, 0, sizeof ty);
        if (!wl_clone(&tp, &st.pools, 5u) || !wl_clone(&th, &st.holds, 19u) || !wl_clone(&ty, &st.pays, 2u)) {
          free(tp.d); free(th.d); free(ty.d); goto oom;
        }
        for (j = 0u; j < am->closes.n; j++) {
          uint64_t dm = am->closes.d[2u * j], tk = am->closes.d[2u * j + 1u], po[2];
          const uint64_t *p = wl_find(&tp, 5u, 0, dm, tk, NULL), *h = wl_find(&th, 19u, 2, dm, tk, act->key);
          if (p == NULL) { *why = R_BAD_STATE; er = REPLAY_REJECT; break; }
          if ((h != NULL ? h[18] : 0u) != p[4]) { *why = R_BAD_CLOSE; er = REPLAY_REJECT; break; }
          po[0] = p[2]; po[1] = p[3];
          wl_drop(&tp, 5u, 0, dm, tk, NULL); wl_drop(&th, 19u, 2, dm, tk, act->key);
          if (!wl_add(&ty, po, 2u, 1)) { free(tp.d); free(th.d); free(ty.d); goto oom; }
        }
        if (er != REPLAY_ACCEPT) { free(tp.d); free(th.d); free(ty.d); break; }
        if (!params_clone(&old_c, act, NULL)) { free(tp.d); free(th.d); free(ty.d); goto oom; }
        if (!params_clone(&new_n, &am->next, &am->closes)) { params_free(&old_c); free(tp.d); free(th.d); free(ty.d); goto oom; }
        params_free(&st.cur); params_free(&st.next); st.cur = old_c; st.next = new_n; st.ss_at = at;
        free(st.pools.d); free(st.holds.d); free(st.pays.d); st.pools = tp; st.holds = th; st.pays = ty;
        amends++;
        break;
      }
    }
    if (er == REPLAY_ERROR) { r = REPLAY_ERROR; goto done; }
    if (rep != NULL) {
      ReplayVerdict *v = &rep->verdicts[rep->n_verdicts++];
      v->index = (uint64_t)i; v->height = at; v->kind = e->kind; v->use_cur = use_cur;
      v->accepted = (er == REPLAY_ACCEPT) ? 1 : 0; v->reason = (er == REPLAY_REJECT) ? *why : 0u;
    }
    if (er == REPLAY_REJECT) {
      r = REPLAY_REJECT;
      if (rep != NULL) {
        rep->status = r; rep->reason = *why; rep->rejected_stage = REPLAY_STAGE_ENTRY;
        rep->rejected_index = (uint64_t)i; rep->rejected_height = at;
      }
      goto snapshot;
    }
  }
  memset(sum, 0, sizeof *sum);
  sum->at = st.ss_at; sum->pools = st.pools.n; sum->moves = st.moves.n; sum->nf = st.nfs.n;
  sum->hold = st.holds.n; sum->pay = st.pays.n; sum->rel = st.rels.n;
  if (!sum_col(&st.pools, 5u, 2u, &sum->pool_asset) || !sum_col(&st.pools, 5u, 3u, &sum->pool_credit) ||
      !sum_col(&st.pools, 5u, 4u, &sum->pool_shares) || !sum_col(&st.holds, 19u, 18u, &sum->hold_shares) ||
      !sum_col(&st.pays, 2u, 0u, &sum->pay_asset) || !sum_col(&st.pays, 2u, 1u, &sum->pay_credit) ||
      !sum_col(&st.rels, 1u, 0u, &sum->rel_amount)) {
    *why = R_OVER_CAP; r = REPLAY_REJECT;
    if (rep != NULL) { rep->status = r; rep->reason = *why; rep->rejected_stage = REPLAY_STAGE_SUMMARY; }
    goto snapshot;
  }
  r = REPLAY_ACCEPT;
  if (rep != NULL) { rep->status = r; rep->has_totals = 1; rep->summary = *sum; }
snapshot:
  if (rep != NULL) {
    rep->ss_at = st.ss_at; rep->amendments = amends;
    rep->summary.at = st.ss_at; rep->summary.pools = st.pools.n; rep->summary.moves = st.moves.n;
    rep->summary.nf = st.nfs.n; rep->summary.hold = st.holds.n; rep->summary.pay = st.pays.n; rep->summary.rel = st.rels.n;
    rparams_free(&rep->cur); rparams_free(&rep->next);
    if (!copy_pools(&st.pools, 1, &rep->final_pools, &rep->n_final_pools) ||
        !copy_params(&st.cur, &rep->cur) || !copy_params(&st.next, &rep->next)) goto oom;
  }
  goto done;
oom: snprintf(eb, ec, "out of memory during replay"); r = REPLAY_ERROR;
done:
  if (r == REPLAY_ERROR && rep != NULL) replay_report_free(rep);
  state_free(&st); return r;
}

static ReplayStatus run_direct(WasmModule *mod, WasmInstance *inst, const LogFile *lf,
                               const ReplayOpts *opts, RStats *rs, ReplaySummary *sum,
                               uint64_t *why, char *eb, size_t ec) {
  uint64_t out[15], lw_flat[BOUND_SM * 29]; size_t i; ReplayStatus st;
  for (i = 0u; i < lf->n_ents; i++) memcpy(lw_flat + 29u * i, lf->ents[i].lw, 29u * sizeof(uint64_t));
  st = call_gov_replay(mod, inst, &lf->params, lf->pools.d, lf->pools.n, lf->holds.d, lf->holds.n,
                       lw_flat, lf->n_ents, out, opts, rs, why, eb, ec);
  if (st == REPLAY_ACCEPT) {
    sum->at = out[1]; sum->pools = out[2]; sum->moves = out[3]; sum->nf = out[4];
    sum->hold = out[5]; sum->pay = out[6]; sum->rel = out[7]; sum->pool_asset = out[8];
    sum->pool_credit = out[9]; sum->pool_shares = out[10]; sum->hold_shares = out[11];
    sum->pay_asset = out[12]; sum->pay_credit = out[13]; sum->rel_amount = out[14];
  }
  return st;
}

static int summary_eq(const ReplaySummary *a, const ReplaySummary *b) {
  return a->at == b->at && a->pools == b->pools && a->moves == b->moves && a->nf == b->nf &&
         a->hold == b->hold && a->pay == b->pay && a->rel == b->rel &&
         a->pool_asset == b->pool_asset && a->pool_credit == b->pool_credit &&
         a->pool_shares == b->pool_shares && a->hold_shares == b->hold_shares &&
         a->pay_asset == b->pay_asset && a->pay_credit == b->pay_credit && a->rel_amount == b->rel_amount;
}

ReplayStatus replay_run_file(WasmModule *mod, WasmInstance *inst, const char *log_path,
                             const ReplayOpts *opts, ReplaySummary *sum, uint64_t *why,
                             char *eb, size_t ec) {
  LogFile lf; RStats rs = {0u, 0u}; ReplayStatus st; int direct; clock_t t0 = clock();
  if (!parse_log_file(log_path, &lf, eb, ec)) return REPLAY_ERROR;
  direct = !opts->force_step && !lf.needs_step &&
           lf.n_ents <= BOUND_SM && lf.pools.n <= BOUND_SM && lf.holds.n <= BOUND_SM;
  if (direct) st = run_direct(mod, inst, &lf, opts, &rs, sum, why, eb, ec);
  else st = run_hybrid(mod, inst, &lf, opts, &rs, sum, why, NULL, eb, ec);
  if (opts->show_stats) {
    clock_t c = clock();
    uint64_t us = (c != (clock_t)-1 && t0 != (clock_t)-1) ? (uint64_t)((double)(c - t0) * 1000000.0 / (double)CLOCKS_PER_SEC) : 0u;
    fprintf(stderr, "STATS replay mode=%s calls=%llu steps=%llu exec_us=%llu\n",
            direct ? "direct" : "step", (unsigned long long)rs.calls, (unsigned long long)rs.steps, (unsigned long long)us);
  }
  log_free(&lf); return st;
}

ReplayStatus replay_run_report(WasmModule *mod, WasmInstance *inst, const char *log_path,
                               const ReplayOpts *opts, ReplayReport *rep, char *eb, size_t ec) {
  LogFile lf; RStats rs = {0u, 0u}; ReplaySummary sum; uint64_t why = 0u; ReplayStatus st;
  int can_direct; clock_t t0 = clock();
  memset(rep, 0, sizeof *rep);
  if (!parse_log_file(log_path, &lf, eb, ec)) return REPLAY_ERROR;
  st = run_hybrid(mod, inst, &lf, opts, &rs, &sum, &why, rep, eb, ec);
  can_direct = !opts->force_step && !lf.needs_step &&
               lf.n_ents <= BOUND_SM && lf.pools.n <= BOUND_SM && lf.holds.n <= BOUND_SM;
  if (st != REPLAY_ERROR && can_direct) {
    ReplaySummary dsum; uint64_t dwhy = 0u; ReplayStatus dst;
    memset(&dsum, 0, sizeof dsum);
    dst = run_direct(mod, inst, &lf, opts, &rs, &dsum, &dwhy, eb, ec);
    if (dst == REPLAY_ERROR) { replay_report_free(rep); log_free(&lf); return REPLAY_ERROR; }
    if (dst != st || (st == REPLAY_REJECT && dwhy != why) ||
        (st == REPLAY_ACCEPT && !summary_eq(&sum, &dsum))) {
      snprintf(eb, ec, "direct/step parity mismatch");
      replay_report_free(rep); log_free(&lf); return REPLAY_ERROR;
    }
    rep->parity = 1;
  }
  if (opts->show_stats) {
    clock_t c = clock();
    uint64_t us = (c != (clock_t)-1 && t0 != (clock_t)-1) ? (uint64_t)((double)(c - t0) * 1000000.0 / (double)CLOCKS_PER_SEC) : 0u;
    fprintf(stderr, "STATS replay mode=step parity=%s calls=%llu steps=%llu exec_us=%llu\n",
            rep->parity == 1 ? "true" : "null", (unsigned long long)rs.calls, (unsigned long long)rs.steps, (unsigned long long)us);
  }
  log_free(&lf); return st;
}

static const char *entry_kind_str(ReplayEntryKind k) {
  switch (k) {
    case REPLAY_KIND_ATTEST: return "attest";
    case REPLAY_KIND_QUOTE: return "quote";
    case REPLAY_KIND_RELEASE: return "release";
    case REPLAY_KIND_REFUND: return "refund";
    case REPLAY_KIND_ADD: return "add";
    case REPLAY_KIND_REMOVE: return "remove";
    case REPLAY_KIND_AMEND: return "amend";
    case REPLAY_KIND_BATCH: return "batch";
  }
  return "unknown";
}

static const char *stage_str(ReplayStage s) {
  switch (s) {
    case REPLAY_STAGE_NONE: return NULL;
    case REPLAY_STAGE_GENESIS: return "genesis";
    case REPLAY_STAGE_ENTRY: return "entry";
    case REPLAY_STAGE_SUMMARY: return "summary";
  }
  return NULL;
}

static void put_pools_json(FILE *out, const ReplayPool *ps, size_t n) {
  size_t i;
  fputc('[', out);
  for (i = 0u; i < n; i++) {
    if (i > 0u) fputc(',', out);
    fprintf(out, "{\"domain\":%llu,\"token\":%llu,\"asset\":%llu,\"credit\":%llu,\"shares\":%llu}",
            (unsigned long long)ps[i].domain, (unsigned long long)ps[i].token,
            (unsigned long long)ps[i].asset, (unsigned long long)ps[i].credit,
            (unsigned long long)ps[i].shares);
  }
  fputc(']', out);
}

static void put_params_json(FILE *out, const ReplayParams *p) {
  size_t i;
  fprintf(out, "{\"threshold\":%llu,\"delay\":%llu,\"batch_min\":%llu,\"members\":%llu,\"rules\":[",
          (unsigned long long)p->threshold, (unsigned long long)p->delay,
          (unsigned long long)p->batch_min, (unsigned long long)p->members);
  for (i = 0u; i < p->n_rules; i++) {
    if (i > 0u) fputc(',', out);
    fprintf(out, "{\"domain\":%llu,\"token\":%llu,\"fee_bps\":%llu,\"cap\":%llu}",
            (unsigned long long)p->rules[i].domain, (unsigned long long)p->rules[i].token,
            (unsigned long long)p->rules[i].fee_bps, (unsigned long long)p->rules[i].cap);
  }
  fputs("],\"depths\":[", out);
  for (i = 0u; i < p->n_depths; i++) {
    if (i > 0u) fputc(',', out);
    fprintf(out, "{\"domain\":%llu,\"min_depth\":%llu}",
            (unsigned long long)p->depths[i].domain, (unsigned long long)p->depths[i].min_depth);
  }
  fputs("],\"prices\":[", out);
  for (i = 0u; i < p->n_prices; i++) {
    if (i > 0u) fputc(',', out);
    fprintf(out, "%llu", (unsigned long long)p->prices[i]);
  }
  fputs("]}", out);
}

int replay_write_json(FILE *out, const ReplayReport *rep) {
  const char *why = rep->status == REPLAY_REJECT ? replay_reason_str(rep->reason) : NULL;
  const char *stg = stage_str(rep->rejected_stage);
  size_t i;
  fputs("{\"schema\":\"pontoon-t5-replay-v1\",\"verdict\":", out);
  fputs(rep->status == REPLAY_ACCEPT ? "\"accept\"" : "\"reject\"", out);
  fputs(",\"reason\":", out);
  if (why != NULL) fprintf(out, "\"%s\"", why); else fputs("null", out);
  fputs(",\"rejected_stage\":", out);
  if (stg != NULL) fprintf(out, "\"%s\"", stg); else fputs("null", out);
  fputs(",\"rejected_index\":", out);
  if (rep->rejected_stage == REPLAY_STAGE_ENTRY) fprintf(out, "%llu", (unsigned long long)rep->rejected_index);
  else fputs("null", out);
  fputs(",\"rejected_height\":", out);
  if (rep->rejected_stage == REPLAY_STAGE_ENTRY) fprintf(out, "%llu", (unsigned long long)rep->rejected_height);
  else fputs("null", out);
  fputs(",\"mode\":\"step\",\"parity\":", out);
  fputs(rep->parity == 1 ? "true" : "null", out);
  fputs(",\"pools\":{\"genesis\":", out);
  put_pools_json(out, rep->genesis_pools, rep->n_genesis_pools);
  fputs(",\"final\":", out);
  if (rep->has_final) put_pools_json(out, rep->final_pools, rep->n_final_pools); else fputs("null", out);
  fputs(",\"totals\":", out);
  if (rep->has_totals) {
    fprintf(out, "{\"pool_asset\":%llu,\"pool_credit\":%llu,\"pool_shares\":%llu,\"hold_shares\":%llu,\"pay_asset\":%llu,\"pay_credit\":%llu,\"rel_amount\":%llu}",
            (unsigned long long)rep->summary.pool_asset, (unsigned long long)rep->summary.pool_credit,
            (unsigned long long)rep->summary.pool_shares, (unsigned long long)rep->summary.hold_shares,
            (unsigned long long)rep->summary.pay_asset, (unsigned long long)rep->summary.pay_credit,
            (unsigned long long)rep->summary.rel_amount);
  } else fputs("null", out);
  fprintf(out, "},\"governance\":{\"ss_at\":%llu,\"amendments\":%llu,\"cur\":",
          (unsigned long long)rep->ss_at, (unsigned long long)rep->amendments);
  put_params_json(out, &rep->cur);
  fputs(",\"next\":", out);
  put_params_json(out, &rep->next);
  fputs(",\"counts\":", out);
  if (rep->has_final) {
    fprintf(out, "{\"pools\":%llu,\"moves\":%llu,\"nf\":%llu,\"hold\":%llu,\"pay\":%llu,\"rel\":%llu}",
            (unsigned long long)rep->summary.pools, (unsigned long long)rep->summary.moves,
            (unsigned long long)rep->summary.nf, (unsigned long long)rep->summary.hold,
            (unsigned long long)rep->summary.pay, (unsigned long long)rep->summary.rel);
  } else fputs("null", out);
  fprintf(out, "},\"laws\":{\"discharged\":16,\"assumed\":5,\"at_target\":2,\"external\":3,\"total\":26},\"entries_total\":%llu,\"entries_processed\":%llu,\"verdicts\":[",
          (unsigned long long)rep->entries_total, (unsigned long long)rep->n_verdicts);
  for (i = 0u; i < rep->n_verdicts; i++) {
    const ReplayVerdict *v = &rep->verdicts[i];
    const char *vw = v->accepted ? NULL : replay_reason_str(v->reason);
    if (i > 0u) fputc(',', out);
    fprintf(out, "{\"index\":%llu,\"height\":%llu,\"kind\":\"%s\",\"epoch\":\"%s\",\"verdict\":\"%s\",\"reason\":",
            (unsigned long long)v->index, (unsigned long long)v->height,
            entry_kind_str(v->kind), v->use_cur ? "cur" : "next",
            v->accepted ? "accept" : "reject");
    if (vw != NULL) fprintf(out, "\"%s\"", vw); else fputs("null", out);
    fputc('}', out);
  }
  fputs("]}\n", out);
  return fflush(out) == 0 && !ferror(out);
}
