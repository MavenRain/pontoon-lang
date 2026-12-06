/* Committee member mode for pontoon-lang S15c (pontoond).
 * TCP mesh, big-endian length-prefixed framing, OS getentropy seed input,
 * and a protocol-agnostic plan VM executing Wasm module entries in-process. */
#if defined(__linux__) && !defined(_DEFAULT_SOURCE)
#define _DEFAULT_SOURCE
#endif
#include "member.h"
#include "replay.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/random.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

enum {
  PLAN_FILE_MAX = 33554432u, PLAN_REGS_MAX = 1048576u, PLAN_INST_MAX = 524288u,
  PLAN_CALL_ARGS_MAX = 64u, PLAN_CALL_OUT_MAX = 64u, PLAN_PICK_MAX = 16u,
  PLAN_SET_MAX = 32u, PLAN_OUT_WORDS_MAX = 4096u, PLAN_OUT_LINES_MAX = 1024u,
  FRAME_HDR_LEN = 4u, FRAME_META_LEN = 5u,
  FRAME_WORDS_MAX = (MEMBER_FRAME_CAP - FRAME_META_LEN) / 8u,
  HELLO_WORDS = 4u, ABORT_SEND_MS = 200u, ABORT_DRAIN_MS = 30u
};

static const uint64_t HELLO_MAGIC = 0x504E544E4D454D31ULL; /* "PNTNMEM1" */
static const uint64_t HELLO_VER = 1ULL;
static const uint32_t ROUND_CTRL = 0xFFFFFFFFu;

typedef enum { FK_HELLO = 0, FK_DATA = 1, FK_ABORT = 2, FK_DONE = 3 } FrameKind;
typedef enum { IO_OK = 0, IO_ABORT, IO_CLOSED, IO_TIMEOUT, IO_CAP, IO_BAD_FRAME, IO_BAD_KIND, IO_ERR } IoSt;
typedef enum {
  OP_SET = 0, OP_COPY, OP_XOR, OP_IDX2, OP_PICK, OP_CALL,
  OP_CHECK, OP_EQ, OP_SEND, OP_RECV, OP_OUT, OP_HALT
} PlanOp;
typedef enum { ARG_CONST = 0, ARG_SEED, ARG_REG, ARG_INBOX } ArgKind;

typedef struct { ArgKind kind; uint32_t idx, len; uint64_t val; } PlanArg;
typedef struct { PlanOp op; uint32_t a, b, c, d, off, cnt; uint64_t uval; } PlanInstr;
typedef struct {
  uint32_t nregs;
  PlanInstr *insts; size_t n_insts, cap_insts;
  PlanArg *args; size_t n_args, cap_args;
  uint64_t *vals; size_t n_vals, cap_vals;
  uint32_t *bases; size_t n_bases, cap_bases;
} Plan;
typedef struct { uint32_t addr; uint16_t port; int set; } Endpoint;
typedef struct { uint64_t *words; size_t len; } OutLine;
typedef struct {
  const char *mod_path, *plan_path, *trace_path;
  uint32_t id, n, timeout_ms;
  uint64_t step_limit;
  Endpoint bind_ep, peers[MEMBER_MAX_N];
  int has_cli_peers;
} MemberCfg;
typedef struct {
  MemberCfg cfg;
  WasmModule *mod; WasmInstance *inst; Plan plan;
  uint64_t *regs, *inbox; size_t inbox_len, inbox_cap;
  unsigned char *tx_buf; size_t tx_cap;
  OutLine *outs; size_t n_outs, cap_outs;
  uint64_t seed[MEMBER_SEED_WORDS];
  int lfd, fd[MEMBER_MAX_N];
  FILE *trace_fp;
} MemberState;

static void put_be32(unsigned char *p, uint32_t v) {
  p[0] = (unsigned char)(v >> 24); p[1] = (unsigned char)(v >> 16);
  p[2] = (unsigned char)(v >> 8); p[3] = (unsigned char)v;
}
static uint32_t get_be32(const unsigned char *p) {
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}
static void put_be64(unsigned char *p, uint64_t v) {
  put_be32(p, (uint32_t)(v >> 32)); put_be32(p + 4, (uint32_t)v);
}
static uint64_t get_be64(const unsigned char *p) {
  return ((uint64_t)get_be32(p) << 32) | (uint64_t)get_be32(p + 4);
}
static int64_t now_ms(void) {
  struct timespec ts;
  if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0) {
    return (int64_t)ts.tv_sec * 1000LL + (int64_t)(ts.tv_nsec / 1000000L);
  }
  return 0LL;
}
static void wipe_bytes(unsigned char *b, size_t n) {
  volatile unsigned char *p = b; size_t i; for (i = 0u; i < n; i++) p[i] = 0u;
}
static void wipe_u64s(uint64_t *b, size_t n) {
  volatile uint64_t *p = b; size_t i; for (i = 0u; i < n; i++) p[i] = 0u;
}

static int parse_u64_span(const char *s, size_t len, uint64_t *out) {
  uint64_t v = 0u; size_t i;
  if (len == 0u) return 0;
  if (len > 2u && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
    for (i = 2u; i < len; i++) {
      uint64_t d; char ch = s[i];
      if (ch >= '0' && ch <= '9') d = (uint64_t)(ch - '0');
      else if (ch >= 'a' && ch <= 'f') d = (uint64_t)(ch - 'a' + 10);
      else if (ch >= 'A' && ch <= 'F') d = (uint64_t)(ch - 'A' + 10);
      else return 0;
      if (v > (UINT64_MAX >> 4)) return 0;
      v = (v << 4) | d;
    }
    *out = v; return 1;
  }
  for (i = 0u; i < len; i++) {
    uint64_t d;
    if (s[i] < '0' || s[i] > '9') return 0;
    d = (uint64_t)(s[i] - '0');
    if (v > (UINT64_MAX - d) / 10u) return 0;
    v = v * 10u + d;
  }
  *out = v; return 1;
}

static int parse_u32_tok(const char *s, uint32_t *out) {
  uint64_t v = 0u;
  if (!parse_u64_span(s, strlen(s), &v) || v > UINT32_MAX) return 0;
  *out = (uint32_t)v; return 1;
}

static int parse_host_port(const char *s, int allow_zero_port, Endpoint *ep) {
  const char *colon = strrchr(s, ':'); char host[64]; size_t hlen;
  uint32_t port = 0u; struct in_addr ina;
  if (colon == NULL || colon == s || colon[1] == '\0') return 0;
  hlen = (size_t)(colon - s);
  if (hlen >= sizeof host) return 0;
  memcpy(host, s, hlen); host[hlen] = '\0';
  if (inet_pton(AF_INET, host, &ina) != 1 || !parse_u32_tok(colon + 1, &port) || port > 65535u) return 0;
  if (!allow_zero_port && port == 0u) return 0;
  ep->addr = ina.s_addr; ep->port = (uint16_t)port; ep->set = 1; return 1;
}

static unsigned char *read_file_cap(const char *path, size_t max_bytes, size_t *out_len) {
  FILE *f = fopen(path, "rb"); unsigned char *buf = NULL; size_t len = 0u, cap = 0u, got;
  if (f == NULL) return NULL;
  for (;;) {
    if (len == cap) {
      size_t nc; unsigned char *nb;
      if (cap >= max_bytes) {
        int ch = fgetc(f);
        if (ch == EOF && !ferror(f)) break;
        free(buf); fclose(f); return NULL;
      }
      nc = cap == 0u ? (max_bytes < 65536u ? max_bytes : 65536u)
                     : (cap > max_bytes / 2u ? max_bytes : cap * 2u);
      if (nc == 0u) nc = 1u;
      if ((nb = realloc(buf, nc + 1u)) == NULL) { free(buf); fclose(f); return NULL; }
      buf = nb; cap = nc;
    }
    got = fread(buf + len, 1u, cap - len, f); len += got;
    if (got == 0u) {
      if (ferror(f)) { free(buf); fclose(f); return NULL; }
      break;
    }
  }
  fclose(f);
  if (buf == NULL && (buf = malloc(1u)) == NULL) return NULL;
  buf[len] = '\0'; *out_len = len; return buf;
}

static void plan_free(Plan *p) {
  free(p->insts); free(p->args); free(p->vals); free(p->bases); memset(p, 0, sizeof *p);
}

static void *grow_arr(void *ptr, size_t *cap, size_t n, size_t elem, size_t lim) {
  size_t nc; void *nb;
  if (n >= lim) return NULL;
  if (n < *cap) return ptr;
  if (*cap > SIZE_MAX / (2u * elem)) return NULL;
  nc = *cap == 0u ? 256u : *cap * 2u;
  if (nc > lim) nc = lim;
  if ((nb = realloc(ptr, nc * elem)) == NULL) return NULL;
  *cap = nc; return nb;
}

static int reg_range_ok(uint32_t idx, uint32_t len, uint32_t nregs) {
  return len >= 1u && idx < nregs && len <= nregs - idx;
}

static int parse_plan_arg(const char *tok, uint32_t nregs, int allow_const,
                          int allow_seed, int allow_inbox, int allow_slice, PlanArg *out) {
  const char *body, *plus; uint64_t v = 0u, ln = 1u;
  memset(out, 0, sizeof *out);
  if (tok[0] == '\0' || tok[1] != ':') return 0;
  body = tok + 2;
  if (tok[0] == 'c') {
    if (!allow_const || !parse_u64_span(body, strlen(body), &v)) return 0;
    out->kind = ARG_CONST; out->len = 1u; out->val = v; return 1;
  }
  if (tok[0] == 's') {
    if (!allow_seed || !parse_u64_span(body, strlen(body), &v) || v >= MEMBER_SEED_WORDS) return 0;
    out->kind = ARG_SEED; out->idx = (uint32_t)v; out->len = 1u; return 1;
  }
  if (tok[0] != 'r' && (tok[0] != 'i' || !allow_inbox)) return 0;
  plus = strchr(body, '+');
  if (plus != NULL) {
    if (!allow_slice || !parse_u64_span(body, (size_t)(plus - body), &v) || v > UINT32_MAX ||
        !parse_u64_span(plus + 1, strlen(plus + 1), &ln) || ln == 0u || ln > UINT32_MAX) return 0;
  } else if (!parse_u64_span(body, strlen(body), &v) || v > UINT32_MAX) return 0;
  out->kind = (tok[0] == 'r') ? ARG_REG : ARG_INBOX;
  out->idx = (uint32_t)v; out->len = (uint32_t)ln;
  if (out->kind == ARG_REG && !reg_range_ok(out->idx, out->len, nregs)) return 0;
  if (out->kind == ARG_INBOX && (out->idx > FRAME_WORDS_MAX || out->len > FRAME_WORDS_MAX - out->idx)) return 0;
  return 1;
}

static int tokenize_line(char *line, char **toks, size_t cap, size_t *out_n) {
  char *p = line; size_t n = 0u;
  while (*p != '\0') {
    while (*p == ' ' || *p == '\t') p++;
    if (*p == '\0' || *p == '#') break;
    if (n >= cap) return 0;
    toks[n++] = p;
    while (*p != '\0' && *p != ' ' && *p != '\t' && *p != '#') p++;
    if (*p == '#') { *p = '\0'; break; }
    if (*p != '\0') *p++ = '\0';
  }
  *out_n = n; return 1;
}

#define PFAIL(...) do { snprintf(eb, ec, __VA_ARGS__); goto fail; } while (0)

static int plan_load(const char *path, const WasmModule *mod, uint32_t self_id,
                     uint32_t n_parties, Plan *plan, char *eb, size_t ec) {
  size_t flen = 0u, pos = 0u, lineno = 0u, out_lines = 0u;
  unsigned char *raw = read_file_cap(path, PLAN_FILE_MAX, &flen);
  char *toks[96]; int saw_hdr = 0, saw_halt = 0;
  WasmInfo minfo; uint64_t mem_bytes;

  memset(plan, 0, sizeof *plan);
  wasm_module_info(mod, &minfo);
  mem_bytes = minfo.has_memory ? (uint64_t)minfo.mem_pages * (uint64_t)WASM_PAGE_BYTES : 0u;
  if (raw == NULL) { snprintf(eb, ec, "cannot read plan '%s'", path); return 0; }
  if (memchr(raw, 0, flen) != NULL) { free(raw); snprintf(eb, ec, "plan '%s': NUL byte", path); return 0; }

  while (pos < flen) {
    size_t start = pos, lend, ntok = 0u; PlanInstr in, *ninst;
    while (pos < flen && raw[pos] != '\n') pos++;
    lend = pos; if (pos < flen) pos++;
    if (lend > start && raw[lend - 1u] == '\r') lend--;
    raw[lend] = '\0'; lineno++;
    if (!tokenize_line((char *)(raw + start), toks, 96u, &ntok)) PFAIL("plan line %zu: too many tokens", lineno);
    if (ntok == 0u) continue;
    if (saw_halt) PFAIL("plan line %zu: instruction after halt", lineno);

    if (!saw_hdr) {
      uint32_t ver = 0u, nregs = 0u;
      if (ntok != 3u || strcmp(toks[0], "plan") != 0 || !parse_u32_tok(toks[1], &ver) || ver != 1u ||
          !parse_u32_tok(toks[2], &nregs) || nregs == 0u || nregs > PLAN_REGS_MAX)
        PFAIL("plan line %zu: bad header", lineno);
      plan->nregs = nregs; saw_hdr = 1; continue;
    }

    memset(&in, 0, sizeof in);
    if (strcmp(toks[0], "set") == 0) {
      uint32_t dst = 0u, k, cnt = (uint32_t)(ntok > 2u ? ntok - 2u : 0u);
      if (cnt == 0u || cnt > PLAN_SET_MAX || !parse_u32_tok(toks[1], &dst) || !reg_range_ok(dst, cnt, plan->nregs))
        PFAIL("plan line %zu: bad set", lineno);
      in.op = OP_SET; in.a = dst; in.off = (uint32_t)plan->n_vals; in.cnt = cnt;
      for (k = 0u; k < cnt; k++) {
        uint64_t v = 0u, *nv;
        if (!parse_u64_span(toks[2u + k], strlen(toks[2u + k]), &v) ||
            (nv = grow_arr(plan->vals, &plan->cap_vals, plan->n_vals, sizeof *plan->vals, UINT32_MAX)) == NULL)
          PFAIL("plan line %zu: bad set value", lineno);
        plan->vals = nv;
        plan->vals[plan->n_vals++] = v;
      }
    } else if (strcmp(toks[0], "copy") == 0) {
      uint32_t dst = 0u, len = 0u; PlanArg src;
      if (ntok != 4u || !parse_u32_tok(toks[1], &dst) || !parse_u32_tok(toks[3], &len) ||
          !reg_range_ok(dst, len, plan->nregs) || !parse_plan_arg(toks[2], plan->nregs, 0, 0, 1, 0, &src))
        PFAIL("plan line %zu: bad copy", lineno);
      if (src.kind == ARG_REG && !reg_range_ok(src.idx, len, plan->nregs)) PFAIL("plan line %zu: copy OOB", lineno);
      if (src.kind == ARG_INBOX && (src.idx > FRAME_WORDS_MAX || len > FRAME_WORDS_MAX - src.idx))
        PFAIL("plan line %zu: copy inbox OOB", lineno);
      in.op = OP_COPY; in.a = dst; in.b = src.idx; in.c = len; in.d = (src.kind == ARG_INBOX) ? 1u : 0u;
    } else if (strcmp(toks[0], "xor") == 0) {
      uint32_t dst = 0u, ra = 0u, rb = 0u, len = 0u;
      if (ntok != 5u || !parse_u32_tok(toks[1], &dst) || !parse_u32_tok(toks[2], &ra) ||
          !parse_u32_tok(toks[3], &rb) || !parse_u32_tok(toks[4], &len) ||
          !reg_range_ok(dst, len, plan->nregs) || !reg_range_ok(ra, len, plan->nregs) ||
          !reg_range_ok(rb, len, plan->nregs))
        PFAIL("plan line %zu: bad xor", lineno);
      in.op = OP_XOR; in.a = dst; in.b = ra; in.c = rb; in.d = len;
    } else if (strcmp(toks[0], "idx2") == 0) {
      uint32_t dst = 0u, hi = 0u, lo = 0u;
      if (ntok != 4u || !parse_u32_tok(toks[1], &dst) || !parse_u32_tok(toks[2], &hi) ||
          !parse_u32_tok(toks[3], &lo) || dst >= plan->nregs || hi >= plan->nregs || lo >= plan->nregs)
        PFAIL("plan line %zu: bad idx2", lineno);
      in.op = OP_IDX2; in.a = dst; in.b = hi; in.c = lo;
    } else if (strcmp(toks[0], "pick") == 0) {
      uint32_t dst = 0u, ireg = 0u, width = 0u, k, cnt = (uint32_t)(ntok > 4u ? ntok - 4u : 0u);
      if (cnt < 2u || cnt > PLAN_PICK_MAX || !parse_u32_tok(toks[1], &dst) ||
          !parse_u32_tok(toks[2], &ireg) || !parse_u32_tok(toks[3], &width) ||
          ireg >= plan->nregs || !reg_range_ok(dst, width, plan->nregs))
        PFAIL("plan line %zu: bad pick", lineno);
      in.op = OP_PICK; in.a = dst; in.b = ireg; in.c = width; in.off = (uint32_t)plan->n_bases; in.cnt = cnt;
      for (k = 0u; k < cnt; k++) {
        uint32_t base = 0u, *nb;
        if (!parse_u32_tok(toks[4u + k], &base) || !reg_range_ok(base, width, plan->nregs) ||
            (nb = grow_arr(plan->bases, &plan->cap_bases, plan->n_bases, sizeof *plan->bases, UINT32_MAX)) == NULL)
          PFAIL("plan line %zu: bad pick base", lineno);
        plan->bases = nb;
        plan->bases[plan->n_bases++] = base;
      }
    } else if (strcmp(toks[0], "call") == 0) {
      uint32_t fidx = 0u, pcnt = 0u, rcnt = 0u, dst = 0u, out_n = 0u, tot = 0u, k, cnt;
      if (ntok < 4u || !parse_u32_tok(toks[2], &dst) || !parse_u32_tok(toks[3], &out_n) ||
          out_n > PLAN_CALL_OUT_MAX || (out_n > 0u && (!reg_range_ok(dst, out_n, plan->nregs) || (uint64_t)out_n * 8u > mem_bytes)) ||
          !wasm_find_export_func(mod, toks[1], &fidx, &pcnt, &rcnt) || rcnt != 1u || pcnt > PLAN_CALL_ARGS_MAX)
        PFAIL("plan line %zu: bad call '%s'", lineno, ntok > 1u ? toks[1] : "");
      cnt = (uint32_t)(ntok - 4u);
      in.op = OP_CALL; in.a = dst; in.b = fidx; in.c = out_n; in.d = pcnt;
      in.off = (uint32_t)plan->n_args; in.cnt = cnt;
      for (k = 0u; k < cnt; k++) {
        PlanArg a, *na;
        if (!parse_plan_arg(toks[4u + k], plan->nregs, 1, 1, 1, 1, &a) || a.len > PLAN_CALL_ARGS_MAX - tot ||
            (na = grow_arr(plan->args, &plan->cap_args, plan->n_args, sizeof *plan->args, UINT32_MAX)) == NULL)
          PFAIL("plan line %zu: bad call arg", lineno);
        plan->args = na;
        plan->args[plan->n_args++] = a; tot += a.len;
      }
      if (tot != pcnt) PFAIL("plan line %zu: call arity mismatch", lineno);
    } else if (strcmp(toks[0], "check") == 0) {
      uint32_t r = 0u; uint64_t want = 0u;
      if (ntok != 3u || !parse_u32_tok(toks[1], &r) || r >= plan->nregs ||
          !parse_u64_span(toks[2], strlen(toks[2]), &want)) PFAIL("plan line %zu: bad check", lineno);
      in.op = OP_CHECK; in.a = r; in.uval = want;
    } else if (strcmp(toks[0], "eq") == 0) {
      uint32_t ra = 0u, rb = 0u, len = 0u;
      if (ntok != 4u || !parse_u32_tok(toks[1], &ra) || !parse_u32_tok(toks[2], &rb) ||
          !parse_u32_tok(toks[3], &len) || !reg_range_ok(ra, len, plan->nregs) ||
          !reg_range_ok(rb, len, plan->nregs)) PFAIL("plan line %zu: bad eq", lineno);
      in.op = OP_EQ; in.a = ra; in.b = rb; in.c = len;
    } else if (strcmp(toks[0], "send") == 0) {
      uint32_t peer = 0u, rnd = 0u, tot = 0u, k, cnt;
      if (ntok < 4u || !parse_u32_tok(toks[1], &peer) || !parse_u32_tok(toks[2], &rnd) ||
          peer >= n_parties || peer == self_id || rnd == ROUND_CTRL) PFAIL("plan line %zu: bad send", lineno);
      cnt = (uint32_t)(ntok - 3u);
      in.op = OP_SEND; in.a = peer; in.b = rnd; in.off = (uint32_t)plan->n_args; in.cnt = cnt;
      for (k = 0u; k < cnt; k++) {
        PlanArg a, *na;
        if (!parse_plan_arg(toks[3u + k], plan->nregs, 1, 0, 0, 1, &a) || a.len > FRAME_WORDS_MAX - tot ||
            (na = grow_arr(plan->args, &plan->cap_args, plan->n_args, sizeof *plan->args, UINT32_MAX)) == NULL)
          PFAIL("plan line %zu: bad send operand", lineno);
        plan->args = na;
        plan->args[plan->n_args++] = a; tot += a.len;
      }
      in.c = tot;
    } else if (strcmp(toks[0], "recv") == 0) {
      uint32_t peer = 0u, rnd = 0u, want_w = 0u;
      if (ntok != 4u || !parse_u32_tok(toks[1], &peer) || !parse_u32_tok(toks[2], &rnd) ||
          !parse_u32_tok(toks[3], &want_w) || peer >= n_parties || peer == self_id ||
          rnd == ROUND_CTRL || want_w > FRAME_WORDS_MAX) PFAIL("plan line %zu: bad recv", lineno);
      in.op = OP_RECV; in.a = peer; in.b = rnd; in.c = want_w;
    } else if (strcmp(toks[0], "out") == 0) {
      uint32_t tot = 0u, k, cnt;
      if (ntok < 2u) PFAIL("plan line %zu: bad out", lineno);
      if (out_lines >= PLAN_OUT_LINES_MAX) PFAIL("plan line %zu: too many out lines", lineno);
      cnt = (uint32_t)(ntok - 1u);
      in.op = OP_OUT; in.off = (uint32_t)plan->n_args; in.cnt = cnt;
      for (k = 0u; k < cnt; k++) {
        PlanArg a, *na;
        if (!parse_plan_arg(toks[1u + k], plan->nregs, 0, 0, 0, 1, &a) || a.len > PLAN_OUT_WORDS_MAX - tot ||
            (na = grow_arr(plan->args, &plan->cap_args, plan->n_args, sizeof *plan->args, UINT32_MAX)) == NULL)
          PFAIL("plan line %zu: bad out operand", lineno);
        plan->args = na;
        plan->args[plan->n_args++] = a; tot += a.len;
      }
      in.c = tot; out_lines++;
    } else if (strcmp(toks[0], "halt") == 0) {
      if (ntok != 1u) PFAIL("plan line %zu: bad halt", lineno);
      in.op = OP_HALT; saw_halt = 1;
    } else {
      PFAIL("plan line %zu: unknown op '%s'", lineno, toks[0]);
    }
    if ((ninst = grow_arr(plan->insts, &plan->cap_insts, plan->n_insts, sizeof *plan->insts, PLAN_INST_MAX)) == NULL)
      PFAIL("plan line %zu: instruction cap or OOM", lineno);
    plan->insts = ninst;
    plan->insts[plan->n_insts++] = in;
  }

  free(raw);
  if (!saw_hdr || !saw_halt) { snprintf(eb, ec, "plan '%s': missing header or halt", path); plan_free(plan); return 0; }
  return 1;
fail:
  free(raw); plan_free(plan); return 0;
}
#undef PFAIL

static const char *io_why(IoSt st) {
  switch (st) {
    case IO_OK: return "ok";
    case IO_ABORT: return "peer-abort";
    case IO_CLOSED: return "peer-closed";
    case IO_TIMEOUT: return "timeout";
    case IO_CAP: return "frame-cap";
    case IO_BAD_FRAME: return "bad-frame";
    case IO_BAD_KIND: return "bad-kind";
    case IO_ERR: return "io";
  }
  return "io";
}

static int set_sock_opts(int fd, uint32_t timeout_ms) {
  int one = 1, fl; struct timeval tv;
  tv.tv_sec = (time_t)(timeout_ms / 1000u);
  tv.tv_usec = (suseconds_t)((timeout_ms % 1000u) * 1000u);
  (void)setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
  (void)setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
  (void)setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
  fl = fcntl(fd, F_GETFL, 0);
  return fl >= 0 && fcntl(fd, F_SETFL, fl | O_NONBLOCK) == 0;
}

static IoSt poll_one(int fd, short ev, int64_t deadline) {
  for (;;) {
    int64_t rem = deadline - now_ms(); struct pollfd pf; int rc;
    if (rem <= 0) return IO_TIMEOUT;
    if (rem > INT_MAX) rem = INT_MAX;
    pf.fd = fd; pf.events = ev; pf.revents = 0;
    rc = poll(&pf, 1, (int)rem);
    if (rc < 0 && errno == EINTR) continue;
    return rc == 0 ? IO_TIMEOUT : (rc < 0 ? IO_ERR : IO_OK);
  }
}

static int peek_abort_frame(int fd) {
  int64_t dl = now_ms() + 20LL;
  size_t budget = (size_t)MEMBER_FRAME_CAP + FRAME_HDR_LEN + FRAME_META_LEN;
  for (;;) {
    unsigned char buf[FRAME_HDR_LEN + FRAME_META_LEN]; size_t off = 0u, skip;
    uint32_t blen, rnd;
    while (off < sizeof buf) {
      ssize_t k;
      if (poll_one(fd, POLLIN, dl) != IO_OK) return 0;
      k = recv(fd, buf + off, sizeof buf - off, 0);
      if (k < 0 && (errno == EAGAIN || errno == EINTR)) continue;
      if (k <= 0) return 0;
      off += (size_t)k;
    }
    blen = get_be32(buf); rnd = get_be32(buf + FRAME_HDR_LEN + 1u);
    if (blen == FRAME_META_LEN && buf[FRAME_HDR_LEN] == (unsigned char)FK_ABORT && rnd == ROUND_CTRL) return 1;
    if (buf[FRAME_HDR_LEN] == (unsigned char)FK_ABORT || buf[FRAME_HDR_LEN] > (unsigned char)FK_DONE) return 0;
    if (blen < FRAME_META_LEN || blen > MEMBER_FRAME_CAP || ((blen - FRAME_META_LEN) & 7u) != 0u) return 0;
    skip = (size_t)(blen - FRAME_META_LEN);
    if (sizeof buf + skip > budget) return 0;
    budget -= sizeof buf + skip;
    while (skip > 0u) {
      unsigned char sink[4096]; size_t want = skip < sizeof sink ? skip : sizeof sink; ssize_t k;
      if (poll_one(fd, POLLIN, dl) != IO_OK) return 0;
      k = recv(fd, sink, want, 0);
      if (k < 0 && (errno == EAGAIN || errno == EINTR)) continue;
      if (k <= 0) return 0;
      skip -= (size_t)k;
    }
  }
}

static IoSt send_all(int fd, const unsigned char *buf, size_t len, int64_t deadline) {
  size_t off = 0u;
  while (off < len) {
    IoSt w = poll_one(fd, POLLOUT, deadline); ssize_t k; int e;
    if (w != IO_OK) return w;
    k = send(fd, buf + off, len - off, 0); e = errno;
    if (k < 0 && (e == EAGAIN || e == EINTR)) continue;
    if (k < 0) return (e == EPIPE || e == ECONNRESET) ? (peek_abort_frame(fd) ? IO_ABORT : IO_CLOSED) : IO_ERR;
    off += (size_t)k;
  }
  return IO_OK;
}

static IoSt recv_all(int fd, unsigned char *buf, size_t len, int64_t deadline) {
  size_t off = 0u;
  while (off < len) {
    IoSt w = poll_one(fd, POLLIN, deadline); ssize_t k; int e;
    if (w != IO_OK) return w;
    k = recv(fd, buf + off, len - off, 0); e = errno;
    if (k == 0) return IO_CLOSED;
    if (k < 0 && (e == EAGAIN || e == EINTR)) continue;
    if (k < 0) return (e == ECONNRESET) ? IO_CLOSED : IO_ERR;
    off += (size_t)k;
  }
  return IO_OK;
}

static IoSt send_frame(MemberState *ms, int fd, FrameKind kind, uint32_t rnd,
                       const uint64_t *words, size_t nwords, uint32_t timeout_ms) {
  size_t blen = FRAME_META_LEN + 8u * nwords, tot = FRAME_HDR_LEN + blen, i; IoSt st;
  if (nwords > FRAME_WORDS_MAX || blen > MEMBER_FRAME_CAP) return IO_CAP;
  if (tot > ms->tx_cap) {
    unsigned char *nb = realloc(ms->tx_buf, tot);
    if (nb == NULL) return IO_ERR;
    ms->tx_buf = nb; ms->tx_cap = tot;
  }
  put_be32(ms->tx_buf, (uint32_t)blen);
  ms->tx_buf[FRAME_HDR_LEN] = (unsigned char)kind;
  put_be32(ms->tx_buf + FRAME_HDR_LEN + 1u, rnd);
  for (i = 0u; i < nwords; i++) put_be64(ms->tx_buf + FRAME_HDR_LEN + FRAME_META_LEN + 8u * i, words[i]);
  if ((st = send_all(fd, ms->tx_buf, tot, now_ms() + (int64_t)timeout_ms)) != IO_OK) return st;
  if (ms->trace_fp != NULL && fwrite(ms->tx_buf, 1u, tot, ms->trace_fp) != tot && kind != FK_ABORT) return IO_ERR;
  return IO_OK;
}

static IoSt recv_frame(MemberState *ms, int fd, FrameKind *kind_out, uint32_t *rnd_out,
                       size_t *nwords_out, int64_t deadline) {
  unsigned char hdr[FRAME_HDR_LEN], *body; uint32_t blen; size_t nw, i; IoSt st;
  if ((st = recv_all(fd, hdr, FRAME_HDR_LEN, deadline)) != IO_OK) return st;
  blen = get_be32(hdr);
  if (blen > MEMBER_FRAME_CAP) return IO_CAP;
  if (blen < FRAME_META_LEN || ((blen - FRAME_META_LEN) & 7u) != 0u) return IO_BAD_FRAME;
  nw = (size_t)(blen - FRAME_META_LEN) / 8u;
  if ((body = malloc((size_t)blen)) == NULL) return IO_ERR;
  if ((st = recv_all(fd, body, (size_t)blen, deadline)) != IO_OK) { free(body); return st; }
  if (body[0] == (unsigned char)FK_ABORT) {
    uint32_t arnd = get_be32(body + 1u);
    free(body);
    return (nw == 0u && arnd == ROUND_CTRL) ? IO_ABORT : IO_BAD_FRAME;
  }
  if (body[0] > (unsigned char)FK_DONE) { free(body); return IO_BAD_KIND; }
  *kind_out = (FrameKind)body[0]; *rnd_out = get_be32(body + 1u);
  if (nw > 0u) {
    if (nw > ms->inbox_cap) {
      uint64_t *nb = (nw <= SIZE_MAX / sizeof(uint64_t)) ? realloc(ms->inbox, nw * sizeof(uint64_t)) : NULL;
      if (nb == NULL) { free(body); return IO_ERR; }
      ms->inbox = nb; ms->inbox_cap = nw;
    }
    for (i = 0u; i < nw; i++) ms->inbox[i] = get_be64(body + FRAME_META_LEN + 8u * i);
  }
  ms->inbox_len = nw; *nwords_out = nw; free(body); return IO_OK;
}

static void send_abort_all(MemberState *ms) {
  uint32_t p; int64_t dl;
  for (p = 0u; p < ms->cfg.n; p++) {
    if (ms->fd[p] < 0) continue;
    (void)send_frame(ms, ms->fd[p], FK_ABORT, ROUND_CTRL, NULL, 0u, ABORT_SEND_MS);
    (void)shutdown(ms->fd[p], SHUT_WR);
  }
  dl = now_ms() + (int64_t)ABORT_DRAIN_MS;
  for (;;) {
    struct pollfd pf[MEMBER_MAX_N]; uint32_t map[MEMBER_MAX_N], k = 0u, i;
    int64_t rem = dl - now_ms();
    if (rem <= 0) break;
    if (rem > INT_MAX) rem = INT_MAX;
    for (p = 0u; p < ms->cfg.n; p++) {
      if (ms->fd[p] >= 0) { pf[k].fd = ms->fd[p]; pf[k].events = POLLIN; pf[k].revents = 0; map[k++] = p; }
    }
    if (k == 0u || poll(pf, (nfds_t)k, (int)rem) <= 0) break;
    for (i = 0u; i < k; i++) {
      if ((pf[i].revents & (POLLIN | POLLHUP | POLLERR)) != 0) {
        unsigned char sink[256]; ssize_t r = recv(pf[i].fd, sink, sizeof sink, 0);
        if (r == 0 || (r < 0 && errno != EAGAIN && errno != EINTR)) { close(ms->fd[map[i]]); ms->fd[map[i]] = -1; }
      }
    }
  }
  for (p = 0u; p < ms->cfg.n; p++) if (ms->fd[p] >= 0) { close(ms->fd[p]); ms->fd[p] = -1; }
}

static int bind_listen(MemberState *ms, uint16_t *bound_port, char *eb, size_t ec) {
  struct sockaddr_in a; socklen_t al = sizeof a; int one = 1, fl;
  if ((ms->lfd = socket(AF_INET, SOCK_STREAM, 0)) < 0) { snprintf(eb, ec, "socket failed"); return 0; }
  (void)setsockopt(ms->lfd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
  memset(&a, 0, sizeof a);
  a.sin_family = AF_INET; a.sin_addr.s_addr = ms->cfg.bind_ep.addr; a.sin_port = htons(ms->cfg.bind_ep.port);
  if (bind(ms->lfd, (struct sockaddr *)&a, sizeof a) != 0 || listen(ms->lfd, 16) != 0 ||
      getsockname(ms->lfd, (struct sockaddr *)&a, &al) != 0 ||
      (fl = fcntl(ms->lfd, F_GETFL, 0)) < 0 || fcntl(ms->lfd, F_SETFL, fl | O_NONBLOCK) != 0) {
    snprintf(eb, ec, "bind/listen failed: %s", strerror(errno));
    close(ms->lfd); ms->lfd = -1; return 0;
  }
  *bound_port = ntohs(a.sin_port); return 1;
}

static int read_stdin_peers(MemberState *ms, char *eb, size_t ec) {
  uint32_t seen = 0u; int saw_go = 0; ReplayLineError lerr = REPLAY_LINE_OK;
  for (;;) {
    char *line = replay_read_line(stdin, &lerr), *toks[8]; size_t ntok = 0u;
    if (line == NULL) {
      snprintf(eb, ec, "%s", lerr != REPLAY_LINE_OK ? replay_line_error(lerr) : "stdin ended before 'go'");
      return 0;
    }
    if (!tokenize_line(line, toks, 8u, &ntok)) { free(line); snprintf(eb, ec, "bad stdin line"); return 0; }
    if (ntok == 0u) { free(line); continue; }
    if (ntok == 1u && strcmp(toks[0], "go") == 0) { free(line); saw_go = 1; break; }
    if (ntok == 2u) {
      uint32_t pid = 0u; Endpoint ep;
      if (!parse_u32_tok(toks[0], &pid) || pid >= ms->cfg.n || pid == ms->cfg.id ||
          ms->cfg.peers[pid].set || !parse_host_port(toks[1], 0, &ep)) {
        free(line); snprintf(eb, ec, "bad stdin peer entry"); return 0;
      }
      ms->cfg.peers[pid] = ep; seen++; free(line); continue;
    }
    free(line); snprintf(eb, ec, "malformed stdin peer line"); return 0;
  }
  if (!saw_go || seen != ms->cfg.n - 1u) { snprintf(eb, ec, "incomplete peer table"); return 0; }
  return 1;
}

static int dial_one(const Endpoint *ep, uint32_t timeout_ms, int *fd_out, const char **why) {
  int64_t dl = now_ms() + (int64_t)timeout_ms;
  for (;;) {
    int fd = socket(AF_INET, SOCK_STREAM, 0), rc, e; struct sockaddr_in a;
    if (fd < 0 || !set_sock_opts(fd, timeout_ms)) { if (fd >= 0) close(fd); *why = "io"; return 2; }
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET; a.sin_addr.s_addr = ep->addr; a.sin_port = htons(ep->port);
    rc = connect(fd, (struct sockaddr *)&a, sizeof a); e = errno;
    if (rc == 0) { *fd_out = fd; return 0; }
    if (e == EINPROGRESS || e == EINTR) {
      IoSt st = poll_one(fd, POLLOUT, dl); int soerr = 0; socklen_t sl = sizeof soerr;
      if (st != IO_OK) { close(fd); *why = io_why(st); return st == IO_ERR ? 2 : 1; }
      if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &soerr, &sl) != 0) { close(fd); *why = "io"; return 2; }
      if (soerr == 0) { *fd_out = fd; return 0; }
      e = soerr;
    }
    close(fd);
    if (e == ECONNREFUSED) {
      int64_t rem = dl - now_ms();
      if (rem <= 0) { *why = "connect-refused"; return 1; }
      (void)poll(NULL, 0, rem > 10 ? 10 : (int)rem); continue;
    }
    *why = "connect-refused"; return 1;
  }
}

static int check_hello(const MemberState *ms, FrameKind fk, uint32_t rnd, size_t nw,
                       int exact, uint32_t want_id, uint32_t *got_id) {
  uint64_t sid;
  if (fk != FK_HELLO || rnd != 0u || nw != HELLO_WORDS) return 0;
  if (ms->inbox[0] != HELLO_MAGIC || ms->inbox[1] != HELLO_VER || ms->inbox[3] != (uint64_t)ms->cfg.n) return 0;
  sid = ms->inbox[2];
  if (sid >= (uint64_t)ms->cfg.n) return 0;
  if (exact ? ((uint32_t)sid != want_id) : ((uint32_t)sid <= ms->cfg.id || ms->fd[(uint32_t)sid] >= 0)) return 0;
  *got_id = (uint32_t)sid; return 1;
}

static int mesh_connect(MemberState *ms, const char **why) {
  uint32_t j, k, p, want_accept = ms->cfg.n - 1u - ms->cfg.id;
  uint64_t hello[HELLO_WORDS];
  int peer_silenced[MEMBER_MAX_N];
  hello[0] = HELLO_MAGIC; hello[1] = HELLO_VER; hello[2] = ms->cfg.id; hello[3] = ms->cfg.n;
  memset(peer_silenced, 0, sizeof peer_silenced);

  for (j = 0u; j < ms->cfg.id; j++) {
    int fd = -1, drc = dial_one(&ms->cfg.peers[j], ms->cfg.timeout_ms, &fd, why);
    IoSt st; FrameKind fk = FK_HELLO; uint32_t rnd = 0u, sid = 0u; size_t nw = 0u;
    if (drc != 0) return drc;
    st = send_frame(ms, fd, FK_HELLO, 0u, hello, HELLO_WORDS, ms->cfg.timeout_ms);
    if (st == IO_OK) st = recv_frame(ms, fd, &fk, &rnd, &nw, now_ms() + (int64_t)ms->cfg.timeout_ms);
    if (st != IO_OK) { close(fd); *why = io_why(st); return st == IO_ERR ? 2 : 1; }
    if (!check_hello(ms, fk, rnd, nw, 1, j, &sid)) {
      (void)send_frame(ms, fd, FK_ABORT, ROUND_CTRL, NULL, 0u, ABORT_SEND_MS);
      close(fd); *why = "bad-hello"; return 1;
    }
    ms->fd[j] = fd;
  }
  for (k = 0u; k < want_accept; k++) {
    int64_t dl = now_ms() + (int64_t)ms->cfg.timeout_ms;
    int fd = -1;
    IoSt st; FrameKind fk = FK_HELLO; uint32_t rnd = 0u, sid = 0u; size_t nw = 0u;
    for (;;) {
      struct pollfd pf[MEMBER_MAX_N + 1u]; uint32_t pmap[MEMBER_MAX_N + 1u], nf = 1u, idx;
      int64_t rem = dl - now_ms(); int prc, partial_peer = 0;
      if (rem <= 0) { *why = "timeout"; return 1; }
      if (rem > INT_MAX) rem = INT_MAX;
      pf[0].fd = ms->lfd; pf[0].events = POLLIN; pf[0].revents = 0; pmap[0] = 0u;
      for (p = 0u; p < ms->cfg.n; p++) {
        if (ms->fd[p] >= 0) {
          short ev = 0;
#ifdef POLLRDHUP
          ev = POLLRDHUP;
#endif
          pf[nf].fd = ms->fd[p]; pf[nf].events = peer_silenced[p] ? ev : (short)(POLLIN | ev);
          pf[nf].revents = 0; pmap[nf++] = p;
        }
      }
      prc = poll(pf, (nfds_t)nf, (int)rem);
      if (prc < 0 && errno == EINTR) continue;
      if (prc == 0) { *why = "timeout"; return 1; }
      if (prc < 0) { *why = "io"; return 2; }
      for (idx = 1u; idx < nf; idx++) {
        short rv = pf[idx].revents;
        short hup_mask = POLLHUP | POLLERR;
#ifdef POLLRDHUP
        hup_mask |= POLLRDHUP;
#endif
        if ((rv & (POLLIN | hup_mask)) == 0) continue;
        if ((rv & POLLIN) == 0) { *why = peek_abort_frame(pf[idx].fd) ? "peer-abort" : "peer-closed"; return 1; }
        {
          unsigned char pk[FRAME_HDR_LEN + FRAME_META_LEN];
          ssize_t rk = recv(pf[idx].fd, pk, sizeof pk, MSG_PEEK);
          if (rk == 0 || (rk < 0 && errno != EAGAIN && errno != EINTR)) { *why = "peer-closed"; return 1; }
          if (rk >= (ssize_t)FRAME_HDR_LEN) {
            uint32_t blen = get_be32(pk);
            if (blen > MEMBER_FRAME_CAP) { *why = "frame-cap"; return 1; }
            if (blen < FRAME_META_LEN || ((blen - FRAME_META_LEN) & 7u) != 0u) { *why = "bad-frame"; return 1; }
          }
          if (rk >= (ssize_t)sizeof pk) {
            if (get_be32(pk) == FRAME_META_LEN && pk[FRAME_HDR_LEN] == (unsigned char)FK_ABORT &&
                get_be32(pk + FRAME_HDR_LEN + 1u) == ROUND_CTRL) { *why = "peer-abort"; return 1; }
            if (pk[FRAME_HDR_LEN] == (unsigned char)FK_ABORT) { *why = "bad-frame"; return 1; }
            if (pk[FRAME_HDR_LEN] > (unsigned char)FK_DONE) { *why = "bad-kind"; return 1; }
            peer_silenced[pmap[idx]] = 1;
          } else if (rk > 0) {
            if ((rv & hup_mask) != 0) { *why = "peer-closed"; return 1; }
            partial_peer = 1;
          }
        }
      }
      if ((pf[0].revents & (POLLERR | POLLNVAL)) != 0) { *why = "io"; return 2; }
      if ((pf[0].revents & POLLIN) != 0) {
        fd = accept(ms->lfd, NULL, NULL);
        if (fd >= 0) break;
        if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK || errno == ECONNABORTED) continue;
        *why = "io"; return 2;
      }
      if (partial_peer) (void)poll(NULL, 0, 1);
    }
    if (!set_sock_opts(fd, ms->cfg.timeout_ms)) { close(fd); *why = "io"; return 2; }
    if ((st = recv_frame(ms, fd, &fk, &rnd, &nw, dl)) != IO_OK) { close(fd); *why = io_why(st); return st == IO_ERR ? 2 : 1; }
    if (!check_hello(ms, fk, rnd, nw, 0, 0u, &sid)) {
      (void)send_frame(ms, fd, FK_ABORT, ROUND_CTRL, NULL, 0u, ABORT_SEND_MS);
      close(fd); *why = "bad-hello"; return 1;
    }
    if ((st = send_frame(ms, fd, FK_HELLO, 0u, hello, HELLO_WORDS, ms->cfg.timeout_ms)) != IO_OK) {
      close(fd); *why = io_why(st); return st == IO_ERR ? 2 : 1;
    }
    ms->fd[sid] = fd;
  }
  close(ms->lfd); ms->lfd = -1;
  if (ms->inbox != NULL && ms->inbox_cap > 0u) wipe_u64s(ms->inbox, ms->inbox_cap);
  ms->inbox_len = 0u;
  return 0;
}

static int wait_done_barrier(MemberState *ms, const char **why) {
  int got_done[MEMBER_MAX_N]; uint32_t p, rem_peers = 0u;
  unsigned char rbuf[MEMBER_MAX_N][FRAME_HDR_LEN + FRAME_META_LEN];
  size_t rlen[MEMBER_MAX_N];
  int64_t dl;
  memset(rlen, 0, sizeof rlen);
  for (p = 0u; p < ms->cfg.n; p++) {
    got_done[p] = (p == ms->cfg.id) ? 1 : 0;
    if (p != ms->cfg.id) {
      IoSt st = send_frame(ms, ms->fd[p], FK_DONE, ROUND_CTRL, NULL, 0u, ms->cfg.timeout_ms);
      if (st != IO_OK) { *why = io_why(st); return st == IO_ERR ? 2 : 1; }
      rem_peers++;
    }
  }
  dl = now_ms() + (int64_t)ms->cfg.timeout_ms;
  while (rem_peers > 0u) {
    struct pollfd pf[MEMBER_MAX_N]; uint32_t map[MEMBER_MAX_N], k = 0u, i;
    int64_t rem = dl - now_ms(); int prc;
    if (rem <= 0) { *why = "timeout"; return 1; }
    if (rem > INT_MAX) rem = INT_MAX;
    for (p = 0u; p < ms->cfg.n; p++) if (!got_done[p]) { pf[k].fd = ms->fd[p]; pf[k].events = POLLIN; pf[k].revents = 0; map[k++] = p; }
    prc = poll(pf, (nfds_t)k, (int)rem);
    if (prc < 0 && errno == EINTR) continue;
    if (prc == 0) { *why = "timeout"; return 1; }
    if (prc < 0) { *why = "io"; return 2; }
    for (i = 0u; i < k; i++) {
      uint32_t pid = map[i];
      if ((pf[i].revents & (POLLIN | POLLHUP | POLLERR)) == 0) continue;
      {
        ssize_t r = recv(ms->fd[pid], rbuf[pid] + rlen[pid], sizeof rbuf[pid] - rlen[pid], 0);
        int e = errno;
        if (r == 0) { *why = "peer-closed"; return 1; }
        if (r < 0) {
          if (e == EAGAIN || e == EINTR) continue;
          *why = (e == ECONNRESET) ? "peer-closed" : "io";
          return (e == ECONNRESET) ? 1 : 2;
        }
        rlen[pid] += (size_t)r;
        if (rlen[pid] >= FRAME_HDR_LEN) {
          uint32_t blen = get_be32(rbuf[pid]);
          if (blen > MEMBER_FRAME_CAP) { *why = "frame-cap"; return 1; }
          if (blen < FRAME_META_LEN || ((blen - FRAME_META_LEN) & 7u) != 0u) { *why = "bad-frame"; return 1; }
        }
        if (rlen[pid] == sizeof rbuf[pid]) {
          uint32_t blen = get_be32(rbuf[pid]), rnd = get_be32(rbuf[pid] + FRAME_HDR_LEN + 1u);
          unsigned char fk = rbuf[pid][FRAME_HDR_LEN];
          if (fk == (unsigned char)FK_ABORT) {
            *why = (blen == FRAME_META_LEN && rnd == ROUND_CTRL) ? "peer-abort" : "bad-frame";
            return 1;
          }
          if (fk != (unsigned char)FK_DONE) { *why = "bad-kind"; return 1; }
          if (rnd != ROUND_CTRL) { *why = "bad-round"; return 1; }
          if (blen != FRAME_META_LEN) { *why = "bad-len"; return 1; }
          got_done[pid] = 1; rem_peers--;
        }
      }
    }
  }
  return 0;
}

static int run_plan(MemberState *ms, const char **why) {
  size_t pc, send_cap = 0u; uint64_t *send_words = NULL; int rc = 0;
  for (pc = 0u; pc < ms->plan.n_insts; pc++) {
    const PlanInstr *in = &ms->plan.insts[pc]; uint32_t k;
    switch (in->op) {
      case OP_SET:
        memcpy(ms->regs + in->a, ms->plan.vals + in->off, (size_t)in->cnt * sizeof(uint64_t));
        break;
      case OP_COPY:
        if (in->d != 0u) {
          if ((size_t)in->b > ms->inbox_len || (size_t)in->c > ms->inbox_len - (size_t)in->b) { *why = "bad-len"; rc = 1; goto done; }
          memcpy(ms->regs + in->a, ms->inbox + in->b, (size_t)in->c * sizeof(uint64_t));
        } else memmove(ms->regs + in->a, ms->regs + in->b, (size_t)in->c * sizeof(uint64_t));
        break;
      case OP_XOR: {
        int partial = (in->a != in->b && in->a < in->b + in->d && in->b < in->a + in->d) ||
                      (in->a != in->c && in->a < in->c + in->d && in->c < in->a + in->d);
        if (partial) {
          uint64_t *tmp = malloc((size_t)in->d * sizeof(uint64_t));
          if (tmp == NULL) { *why = "io"; rc = 2; goto done; }
          for (k = 0u; k < in->d; k++) tmp[k] = ms->regs[in->b + k] ^ ms->regs[in->c + k];
          memcpy(ms->regs + in->a, tmp, (size_t)in->d * sizeof(uint64_t));
          wipe_u64s(tmp, (size_t)in->d); free(tmp);
        } else {
          for (k = 0u; k < in->d; k++) ms->regs[in->a + k] = ms->regs[in->b + k] ^ ms->regs[in->c + k];
        }
        break;
      }
      case OP_IDX2: {
        uint64_t hi = ms->regs[in->b], lo = ms->regs[in->c];
        if (hi > 1u || lo > 1u) { *why = "bad-index"; rc = 1; goto done; }
        ms->regs[in->a] = (hi << 1) | lo;
        break;
      }
      case OP_PICK: {
        uint64_t idx = ms->regs[in->b];
        if (idx >= (uint64_t)in->cnt) { *why = "bad-index"; rc = 1; goto done; }
        memmove(ms->regs + in->a, ms->regs + ms->plan.bases[in->off + (uint32_t)idx], (size_t)in->c * sizeof(uint64_t));
        break;
      }
      case OP_CALL: {
        static const uint64_t ZEROS[PLAN_CALL_OUT_MAX] = {0u};
        uint64_t argv[PLAN_CALL_ARGS_MAX], res = 0u; uint32_t argc = 0u, j;
        WasmStats st; WasmErr err; char eb[128];
        for (k = 0u; k < in->cnt; k++) {
          const PlanArg *a = &ms->plan.args[in->off + k];
          switch (a->kind) {
            case ARG_CONST: argv[argc++] = a->val; break;
            case ARG_SEED: argv[argc++] = ms->seed[a->idx]; break;
            case ARG_REG: for (j = 0u; j < a->len; j++) argv[argc++] = ms->regs[a->idx + j]; break;
            case ARG_INBOX:
              if ((size_t)a->idx > ms->inbox_len || (size_t)a->len > ms->inbox_len - (size_t)a->idx) {
                wipe_u64s(argv, PLAN_CALL_ARGS_MAX); *why = "bad-len"; rc = 1; goto done;
              }
              for (j = 0u; j < a->len; j++) argv[argc++] = ms->inbox[a->idx + j];
              break;
          }
        }
        if (in->c > 0u && wasm_mem_write_u64s(ms->inst, 0u, ZEROS, (size_t)in->c) != WASM_OK) {
          wipe_u64s(argv, PLAN_CALL_ARGS_MAX); *why = "module-error"; rc = 1; goto done;
        }
        memset(&st, 0, sizeof st); eb[0] = '\0';
        err = wasm_call(ms->inst, in->b, argv, argc, ms->cfg.step_limit, &res, &st, eb, sizeof eb);
        wipe_u64s(argv, PLAN_CALL_ARGS_MAX);
        if (wasm_err_is_trap(err)) {
          if (in->c > 0u) (void)wasm_mem_write_u64s(ms->inst, 0u, ZEROS, (size_t)in->c);
          *why = "module-trap"; rc = 1; goto done;
        }
        if (err != WASM_OK || res != 0u) {
          if (in->c > 0u) (void)wasm_mem_write_u64s(ms->inst, 0u, ZEROS, (size_t)in->c);
          *why = "module-error"; rc = 1; goto done;
        }
        if (in->c > 0u) {
          WasmErr rerr = wasm_mem_read_u64s(ms->inst, 0u, ms->regs + in->a, (size_t)in->c);
          (void)wasm_mem_write_u64s(ms->inst, 0u, ZEROS, (size_t)in->c);
          if (rerr != WASM_OK) { *why = "module-error"; rc = 1; goto done; }
        }
        break;
      }
      case OP_CHECK:
        if (ms->regs[in->a] != in->uval) { *why = "check-failed"; rc = 1; goto done; }
        break;
      case OP_EQ:
        for (k = 0u; k < in->c; k++) if (ms->regs[in->a + k] != ms->regs[in->b + k]) { *why = "check-failed"; rc = 1; goto done; }
        break;
      case OP_SEND: {
        size_t pos = 0u; IoSt st;
        if ((size_t)in->c > send_cap) {
          uint64_t *nb = realloc(send_words, (size_t)in->c * sizeof(uint64_t));
          if (nb == NULL) { *why = "io"; rc = 2; goto done; }
          send_words = nb; send_cap = (size_t)in->c;
        }
        for (k = 0u; k < in->cnt; k++) {
          const PlanArg *a = &ms->plan.args[in->off + k];
          switch (a->kind) {
            case ARG_CONST: send_words[pos++] = a->val; break;
            case ARG_REG: memcpy(send_words + pos, ms->regs + a->idx, (size_t)a->len * sizeof(uint64_t)); pos += a->len; break;
            case ARG_SEED: case ARG_INBOX: *why = "io"; rc = 2; goto done;
          }
        }
        st = send_frame(ms, ms->fd[in->a], FK_DATA, in->b, send_words, pos, ms->cfg.timeout_ms);
        if (st != IO_OK) { *why = io_why(st); rc = st == IO_ERR ? 2 : 1; goto done; }
        break;
      }
      case OP_RECV: {
        FrameKind fk = FK_DATA; uint32_t rnd = 0u; size_t nw = 0u;
        IoSt st = recv_frame(ms, ms->fd[in->a], &fk, &rnd, &nw, now_ms() + (int64_t)ms->cfg.timeout_ms);
        if (st != IO_OK) { *why = io_why(st); rc = st == IO_ERR ? 2 : 1; goto done; }
        if (fk != FK_DATA) { *why = "bad-kind"; rc = 1; goto done; }
        if (rnd != in->b) { *why = "bad-round"; rc = 1; goto done; }
        if (nw != (size_t)in->c) { *why = "bad-len"; rc = 1; goto done; }
        break;
      }
      case OP_OUT: {
        uint64_t *copy = malloc((size_t)in->c * sizeof(uint64_t)); size_t pos = 0u;
        OutLine *no = copy == NULL ? NULL : grow_arr(ms->outs, &ms->cap_outs, ms->n_outs, sizeof *ms->outs, PLAN_OUT_LINES_MAX);
        if (copy == NULL || no == NULL) {
          free(copy); *why = "io"; rc = 2; goto done;
        }
        ms->outs = no;
        for (k = 0u; k < in->cnt; k++) {
          const PlanArg *a = &ms->plan.args[in->off + k];
          memcpy(copy + pos, ms->regs + a->idx, (size_t)a->len * sizeof(uint64_t)); pos += a->len;
        }
        ms->outs[ms->n_outs].words = copy; ms->outs[ms->n_outs].len = pos; ms->n_outs++;
        break;
      }
      case OP_HALT: rc = wait_done_barrier(ms, why); goto done;
    }
  }
done:
  if (send_words != NULL) wipe_u64s(send_words, send_cap);
  free(send_words); return rc;
}

static int parse_member_args(int argc, char **argv, MemberCfg *cfg) {
  int i, have_id = 0, have_n = 0, have_bind = 0, have_timeout = 0, have_limit = 0;
  uint32_t peer_cnt = 0u, pos_cnt = 0u, p; const char *peer_strs[MEMBER_MAX_N];
  memset(cfg, 0, sizeof *cfg);
  cfg->timeout_ms = MEMBER_TIMEOUT_DEFAULT; cfg->step_limit = WASM_STEP_LIMIT_DEFAULT;
  for (i = 2; i < argc; i++) {
    if (strcmp(argv[i], "--id") == 0 && i + 1 < argc) { if (have_id || !parse_u32_tok(argv[++i], &cfg->id)) return 0; have_id = 1; }
    else if (strcmp(argv[i], "--n") == 0 && i + 1 < argc) { if (have_n || !parse_u32_tok(argv[++i], &cfg->n)) return 0; have_n = 1; }
    else if (strcmp(argv[i], "--bind") == 0 && i + 1 < argc) { if (have_bind || !parse_host_port(argv[++i], 1, &cfg->bind_ep)) return 0; have_bind = 1; }
    else if (strcmp(argv[i], "--peer") == 0 && i + 1 < argc) { if (peer_cnt >= MEMBER_MAX_N) return 0; peer_strs[peer_cnt++] = argv[++i]; }
    else if (strcmp(argv[i], "--timeout-ms") == 0 && i + 1 < argc) {
      if (have_timeout || !parse_u32_tok(argv[++i], &cfg->timeout_ms) || cfg->timeout_ms == 0u || cfg->timeout_ms > MEMBER_TIMEOUT_MAX) return 0;
      have_timeout = 1;
    } else if (strcmp(argv[i], "--trace") == 0 && i + 1 < argc) { if (cfg->trace_path != NULL) return 0; cfg->trace_path = argv[++i]; }
    else if (strcmp(argv[i], "--limit") == 0 && i + 1 < argc) { if (have_limit || !replay_parse_u64(argv[++i], &cfg->step_limit)) return 0; have_limit = 1; }
    else if (argv[i][0] == '-') return 0;
    else if (pos_cnt == 0u) { cfg->mod_path = argv[i]; pos_cnt++; }
    else if (pos_cnt == 1u) { cfg->plan_path = argv[i]; pos_cnt++; }
    else return 0;
  }
  if (pos_cnt != 2u || !have_id || !have_n || !have_bind || cfg->n < 2u || cfg->n > MEMBER_MAX_N || cfg->id >= cfg->n) return 0;
  if (peer_cnt != 0u) {
    if (peer_cnt != cfg->n - 1u) return 0;
    cfg->has_cli_peers = 1;
    if (cfg->id < cfg->n - 1u && cfg->bind_ep.port == 0u) return 0;
    for (p = 0u; p < peer_cnt; p++) {
      const char *eq = strchr(peer_strs[p], '='); char idb[16]; size_t il; uint32_t pid = 0u; Endpoint ep;
      if (eq == NULL || eq == peer_strs[p] || (il = (size_t)(eq - peer_strs[p])) >= sizeof idb) return 0;
      memcpy(idb, peer_strs[p], il); idb[il] = '\0';
      if (!parse_u32_tok(idb, &pid) || pid >= cfg->n || pid == cfg->id ||
          cfg->peers[pid].set || !parse_host_port(eq + 1, 0, &ep)) return 0;
      cfg->peers[pid] = ep;
    }
  }
  return 1;
}

static int take_os_seed(uint64_t seed[MEMBER_SEED_WORDS], char *eb, size_t ec) {
  unsigned char raw[MEMBER_SEED_BYTES]; uint32_t k;
  if (getentropy(raw, sizeof raw) != 0) { snprintf(eb, ec, "getentropy failed"); return 0; }
  for (k = 0u; k < MEMBER_SEED_WORDS; k++) {
    seed[k] = (uint64_t)raw[4u * k] | ((uint64_t)raw[4u * k + 1u] << 8) |
              ((uint64_t)raw[4u * k + 2u] << 16) | ((uint64_t)raw[4u * k + 3u] << 24);
  }
  wipe_bytes(raw, sizeof raw); return 1;
}

static void member_cleanup(MemberState *ms) {
  size_t i; uint32_t p;
  if (ms->lfd >= 0) close(ms->lfd);
  for (p = 0u; p < MEMBER_MAX_N; p++) if (ms->fd[p] >= 0) close(ms->fd[p]);
  if (ms->trace_fp != NULL) fclose(ms->trace_fp);
  for (i = 0u; i < ms->n_outs; i++) free(ms->outs[i].words);
  free(ms->outs);
  if (ms->tx_buf != NULL) wipe_bytes(ms->tx_buf, ms->tx_cap);
  free(ms->tx_buf);
  if (ms->inbox != NULL) wipe_u64s(ms->inbox, ms->inbox_cap);
  free(ms->inbox);
  if (ms->regs != NULL) wipe_u64s(ms->regs, ms->plan.nregs);
  free(ms->regs);
  plan_free(&ms->plan);
  if (ms->inst != NULL) { wasm_instance_wipe(ms->inst); wasm_instance_free(ms->inst); }
  if (ms->mod != NULL) wasm_module_free(ms->mod);
  wipe_u64s(ms->seed, MEMBER_SEED_WORDS);
}

int cmd_member(int argc, char **argv) {
  MemberState ms; unsigned char *mod_bytes; size_t mod_len = 0u, i, j;
  char eb[256]; const char *why = "io"; WasmErr err; uint16_t bport = 0u; uint32_t p; int rc = 2;

  memset(&ms, 0, sizeof ms); ms.lfd = -1;
  for (p = 0u; p < MEMBER_MAX_N; p++) ms.fd[p] = -1;
  if (!parse_member_args(argc, argv, &ms.cfg)) {
    fputs("usage: pontoond member MODULE PLAN --id I --n N --bind HOST:PORT "
          "[--peer J=HOST:PORT]... [--timeout-ms T] [--trace FILE] [--limit N]\n", stderr);
    return 2;
  }
  signal(SIGPIPE, SIG_IGN);
  if ((mod_bytes = read_file_cap(ms.cfg.mod_path, 67108864u, &mod_len)) == NULL) {
    fprintf(stderr, "pontoond: cannot read '%s'\n", ms.cfg.mod_path); goto cleanup;
  }
  eb[0] = '\0'; err = wasm_module_load(mod_bytes, mod_len, &ms.mod, eb, sizeof eb); free(mod_bytes);
  if (err != WASM_OK) { fprintf(stderr, "pontoond: load failed: %s (%s)\n", wasm_err_str(err), eb); goto cleanup; }
  eb[0] = '\0';
  if ((err = wasm_module_validate_all(ms.mod, NULL, eb, sizeof eb)) != WASM_OK) {
    fprintf(stderr, "pontoond: validate failed: %s (%s)\n", wasm_err_str(err), eb); goto cleanup;
  }
  if ((err = wasm_instance_new(ms.mod, &ms.inst)) != WASM_OK) {
    fprintf(stderr, "pontoond: instance failed: %s\n", wasm_err_str(err)); goto cleanup;
  }
  eb[0] = '\0';
  if (!plan_load(ms.cfg.plan_path, ms.mod, ms.cfg.id, ms.cfg.n, &ms.plan, eb, sizeof eb) ||
      (ms.regs = calloc((size_t)ms.plan.nregs, sizeof(uint64_t))) == NULL ||
      !take_os_seed(ms.seed, eb, sizeof eb)) {
    fprintf(stderr, "pontoond: %s\n", eb[0] ? eb : "out of memory"); goto cleanup;
  }
  if (ms.cfg.trace_path != NULL && (ms.trace_fp = fopen(ms.cfg.trace_path, "wb")) == NULL) {
    fprintf(stderr, "pontoond: cannot open trace '%s'\n", ms.cfg.trace_path); goto cleanup;
  }
  eb[0] = '\0';
  if (!bind_listen(&ms, &bport, eb, sizeof eb)) { fprintf(stderr, "pontoond: %s\n", eb); goto cleanup; }
  if (!ms.cfg.has_cli_peers) {
    printf("port %u\n", (unsigned)bport);
    if (fflush(stdout) != 0 || ferror(stdout)) { fputs("pontoond: stdout write failed\n", stderr); goto cleanup; }
    eb[0] = '\0';
    if (!read_stdin_peers(&ms, eb, sizeof eb)) { fprintf(stderr, "pontoond: %s\n", eb); goto cleanup; }
  }
  rc = mesh_connect(&ms, &why);
  if (rc == 0) rc = run_plan(&ms, &why);
  if (rc == 1) { send_abort_all(&ms); fprintf(stderr, "pontoond: refused: %s\n", why); }
  else if (rc == 2) { fprintf(stderr, "pontoond: %s\n", why); }
  else {
    for (i = 0u; i < ms.n_outs; i++) {
      fputs("out", stdout);
      for (j = 0u; j < ms.outs[i].len; j++) printf(" %llu", (unsigned long long)ms.outs[i].words[j]);
      putchar('\n');
    }
    if (fflush(stdout) != 0 || ferror(stdout)) { fputs("pontoond: stdout write failed\n", stderr); rc = 2; }
    if (ms.trace_fp != NULL) {
      FILE *tf = ms.trace_fp; int ferr; ms.trace_fp = NULL;
      ferr = (fflush(tf) != 0 || ferror(tf));
      if (fclose(tf) != 0 || ferr) {
        fputs("pontoond: trace write failed\n", stderr); rc = 2;
      }
    }
  }
cleanup:
  member_cleanup(&ms); return rc;
}
