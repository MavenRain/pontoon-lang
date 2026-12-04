/* S15 T4 Bristol Fashion format validator and differential parity evaluator
   (`build/t4tool`, Q-S15-1 (a) to Q-S15-3 (a)). Standalone C99: links zero
   crypto code and zero external libraries. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

enum {
  MAX_INPUTS = 136u,
  MAX_OUTPUTS = 16u
};

typedef enum {
  OP_AND = 0,
  OP_XOR = 1,
  OP_INV = 2
} GateOp;

typedef struct {
  uint8_t op;
  uint32_t in0;
  uint32_t in1;
  uint32_t out;
} Gate;

typedef struct {
  uint32_t n_gates, n_wires, n_in, n_out;
  uint32_t niv, nov;
  uint32_t in_w[MAX_INPUTS], out_w[MAX_OUTPUTS];
  Gate *gates;
  uint32_t n_and, n_xor, n_inv, and_depth;
  size_t bytes;
  uint64_t hash;
} Circuit;

static void c_free(Circuit *c) { free(c->gates); c->gates = NULL; }

static uint64_t fnv1a_bytes(const unsigned char *p, size_t n) {
  uint64_t h = 14695981039346656037ULL;
  size_t i;
  for (i = 0u; i < n; i++) { h ^= p[i]; h *= 1099511628211ULL; }
  return h;
}

static int next_line(const char **cur, const char *end, char *buf, size_t cap) {
  const char *p = *cur, *nl;
  size_t len;
  if (p >= end) return 0;
  nl = p;
  while (nl < end && *nl != '\n') nl++;
  len = (size_t)(nl - p);
  if (len >= cap) return -1;
  memcpy(buf, p, len);
  buf[len] = '\0';
  if (len > 0u && buf[len - 1u] == '\r') buf[len - 1u] = '\0';
  *cur = (nl < end) ? nl + 1 : end;
  return 1;
}

static int parse_u32_tok(const char **p, uint32_t *out) {
  uint64_t v = 0u;
  const char *s = *p;
  while (*s == ' ' || *s == '\t') s++;
  if (*s < '0' || *s > '9') return 0;
  while (*s >= '0' && *s <= '9') {
    v = v * 10u + (uint64_t)(*s - '0');
    if (v > 0xffffffffULL) return 0;
    s++;
  }
  *p = s;
  *out = (uint32_t)v;
  return 1;
}

static int parse_u64_str(const char *s, uint64_t *out) {
  uint64_t v = 0u;
  if (s == NULL || *s == '\0') return 0;
  for (; *s != '\0'; s++) {
    uint64_t d;
    if (*s < '0' || *s > '9') return 0;
    d = (uint64_t)(*s - '0');
    if (v > (~0ULL - d) / 10ULL) return 0;
    v = v * 10ULL + d;
  }
  *out = v;
  return 1;
}

static int line_end_ok(const char *p) {
  while (*p == ' ' || *p == '\t') p++;
  return *p == '\0';
}

/* Strict canonical COSIC Bristol Fashion parser over pure {AND, XOR, INV}. */
static int parse_bristol_buf(const char *data, size_t len, Circuit *c) {
  const char *cur = data, *end = data + len, *p;
  char line[1024];
  uint32_t i, s, *depth;
  int r;

  memset(c, 0, sizeof *c);
  if (len == 0u) return 0;
  c->bytes = len;
  c->hash = fnv1a_bytes((const unsigned char *)data, len);

  /* Line 1: ngates nwires */
  if (next_line(&cur, end, line, sizeof line) != 1) return 0;
  p = line;
  if (!parse_u32_tok(&p, &c->n_gates) || !parse_u32_tok(&p, &c->n_wires) || !line_end_ok(p))
    return 0;

  /* Line 2: niv w_0 ... w_{niv-1} */
  if (next_line(&cur, end, line, sizeof line) != 1) return 0;
  p = line;
  if (!parse_u32_tok(&p, &c->niv) || c->niv == 0u || c->niv > MAX_INPUTS) return 0;
  s = 0u;
  for (i = 0u; i < c->niv; i++) {
    if (!parse_u32_tok(&p, &c->in_w[i]) || c->in_w[i] == 0u) return 0;
    s += c->in_w[i];
  }
  if (!line_end_ok(p)) return 0;
  c->n_in = s;

  /* Line 3: nov w_0 ... w_{nov-1} */
  if (next_line(&cur, end, line, sizeof line) != 1) return 0;
  p = line;
  if (!parse_u32_tok(&p, &c->nov) || c->nov == 0u || c->nov > MAX_OUTPUTS) return 0;
  s = 0u;
  for (i = 0u; i < c->nov; i++) {
    if (!parse_u32_tok(&p, &c->out_w[i]) || c->out_w[i] == 0u) return 0;
    s += c->out_w[i];
  }
  if (!line_end_ok(p)) return 0;
  c->n_out = s;

  if (c->n_wires != c->n_in + c->n_gates || c->n_out > c->n_wires) return 0;

  /* Line 4: blank separator */
  if (next_line(&cur, end, line, sizeof line) != 1 || line[0] != '\0') return 0;

  c->gates = (Gate *)malloc((size_t)c->n_gates * sizeof(Gate));
  depth = (uint32_t *)calloc((size_t)c->n_wires, sizeof(uint32_t));
  if (c->gates == NULL || depth == NULL) { free(depth); c_free(c); return 0; }

  for (i = 0u; i < c->n_gates; i++) {
    uint32_t ni = 0u, no = 0u, a = 0u, bv = 0u, out = 0u;
    if (next_line(&cur, end, line, sizeof line) != 1) { free(depth); c_free(c); return 0; }
    p = line;
    if (!parse_u32_tok(&p, &ni) || !parse_u32_tok(&p, &no) || no != 1u) {
      free(depth); c_free(c); return 0;
    }
    if (ni == 2u) {
      if (!parse_u32_tok(&p, &a) || !parse_u32_tok(&p, &bv) || !parse_u32_tok(&p, &out)) {
        free(depth); c_free(c); return 0;
      }
      while (*p == ' ' || *p == '\t') p++;
      if (out != c->n_in + i || a >= out || bv >= out || a == bv) {
        free(depth); c_free(c); return 0;
      }
      if (strcmp(p, "AND") == 0) {
        uint32_t d = (depth[a] > depth[bv] ? depth[a] : depth[bv]) + 1u;
        c->gates[i].op = OP_AND; c->n_and++;
        depth[out] = d;
        if (d > c->and_depth) c->and_depth = d;
      } else if (strcmp(p, "XOR") == 0) {
        c->gates[i].op = OP_XOR; c->n_xor++;
        depth[out] = depth[a] > depth[bv] ? depth[a] : depth[bv];
      } else {
        free(depth); c_free(c); return 0;
      }
      c->gates[i].in0 = a; c->gates[i].in1 = bv; c->gates[i].out = out;
    } else if (ni == 1u) {
      if (!parse_u32_tok(&p, &a) || !parse_u32_tok(&p, &out)) {
        free(depth); c_free(c); return 0;
      }
      while (*p == ' ' || *p == '\t') p++;
      if (out != c->n_in + i || a >= out || strcmp(p, "INV") != 0) {
        free(depth); c_free(c); return 0;
      }
      c->gates[i].op = OP_INV; c->n_inv++;
      c->gates[i].in0 = a; c->gates[i].in1 = 0u; c->gates[i].out = out;
      depth[out] = depth[a];
    } else {
      free(depth); c_free(c); return 0;
    }
  }
  while ((r = next_line(&cur, end, line, sizeof line)) != 0) {
    if (r < 0 || line[0] != '\0') { free(depth); c_free(c); return 0; }
  }
  free(depth);
  return 1;
}

static char *read_file_all(const char *path, size_t *len_out) {
  struct stat st;
  FILE *f;
  char *buf;
  size_t got;
  if (stat(path, &st) != 0 || st.st_size <= 0) return NULL;
  f = fopen(path, "rb");
  if (f == NULL) return NULL;
  buf = (char *)malloc((size_t)st.st_size + 1u);
  if (buf == NULL) { fclose(f); return NULL; }
  got = fread(buf, 1u, (size_t)st.st_size, f);
  fclose(f);
  if (got != (size_t)st.st_size) { free(buf); return NULL; }
  buf[got] = '\0';
  *len_out = got;
  return buf;
}

static int parse_bristol_file(const char *path, Circuit *c) {
  size_t len = 0u;
  char *buf = read_file_all(path, &len);
  int ok;
  if (buf == NULL) return 0;
  ok = parse_bristol_buf(buf, len, c);
  free(buf);
  return ok;
}

static void eval_bristol(const Circuit *c, const uint8_t *in_bits, uint8_t *out_bits, uint8_t *sc) {
  uint32_t i;
  memcpy(sc, in_bits, c->n_in);
  for (i = 0u; i < c->n_gates; i++) {
    const Gate *g = &c->gates[i];
    if (g->op == OP_AND) sc[g->out] = (uint8_t)(sc[g->in0] & sc[g->in1]);
    else if (g->op == OP_XOR) sc[g->out] = (uint8_t)(sc[g->in0] ^ sc[g->in1]);
    else sc[g->out] = (uint8_t)(sc[g->in0] ^ 1u);
  }
  memcpy(out_bits, sc + (c->n_wires - c->n_out), c->n_out);
}

static void pack_u64(uint8_t *dst, uint64_t v) {
  uint32_t i;
  for (i = 0u; i < 64u; i++) dst[i] = (uint8_t)((v >> i) & 1u);
}

static uint64_t unpack_u64(const uint8_t *src) {
  uint32_t i;
  uint64_t v = 0u;
  for (i = 0u; i < 64u; i++) v |= ((uint64_t)(src[i] & 1u)) << i;
  return v;
}

static int check_manifest_match(const char *json_path, const Circuit *c) {
  size_t len = 0u;
  char *js = read_file_all(json_path, &len);
  char want[512];
  int ok;
  if (js == NULL) return 0;
  snprintf(want, sizeof want,
           "\"niv\":%u,\"nov\":%u,\"in_wires\":%u,\"out_wires\":%u,"
           "\"wires\":%u,\"gates\":%u,\"and\":%u,\"xor\":%u,\"inv\":%u,"
           "\"and_depth\":%u,\"bytes\":%zu,\"circuit_hash\":\"%016llx\"}",
           c->niv, c->nov, c->n_in, c->n_out, c->n_wires, c->n_gates,
           c->n_and, c->n_xor, c->n_inv, c->and_depth, c->bytes,
           (unsigned long long)c->hash);
  ok = (strstr(js, want) != NULL);
  free(js);
  return ok;
}

/* Portable C99 128-bit arithmetic and clear domain oracle. */
typedef struct { uint64_t lo, hi; } U128;

static U128 u128_mul64(uint64_t a, uint64_t b) {
  uint64_t a0 = a & 0xffffffffULL, a1 = a >> 32;
  uint64_t b0 = b & 0xffffffffULL, b1 = b >> 32;
  uint64_t p00 = a0 * b0, p01 = a0 * b1, p10 = a1 * b0, p11 = a1 * b1;
  uint64_t mid = (p00 >> 32) + (p01 & 0xffffffffULL) + (p10 & 0xffffffffULL);
  U128 r;
  r.lo = (p00 & 0xffffffffULL) | (mid << 32);
  r.hi = p11 + (p01 >> 32) + (p10 >> 32) + (mid >> 32);
  return r;
}

static int u128_add64(U128 a, uint64_t b, U128 *out) {
  uint64_t lo = a.lo + b;
  uint64_t hi = a.hi + (lo < a.lo ? 1u : 0u);
  if (hi < a.hi) return 0;
  out->lo = lo; out->hi = hi;
  return 1;
}

static int u128_le(U128 a, U128 b) { return a.hi < b.hi || (a.hi == b.hi && a.lo <= b.lo); }
static int u128_lt(U128 a, U128 b) { return a.hi < b.hi || (a.hi == b.hi && a.lo < b.lo); }

static uint64_t u128_div64(U128 a, uint64_t d) {
  uint64_t rem = a.hi, q = 0u;
  int i;
  for (i = 63; i >= 0; i--) {
    uint64_t top = rem >> 63;
    rem = (rem << 1) | ((a.lo >> i) & 1u);
    if (top || rem >= d) { rem -= d; q |= (1ULL << i); }
  }
  return q;
}

static int domain_swap_check(uint64_t B, uint64_t g, uint64_t cap, uint64_t asset,
                             uint64_t credit, uint64_t side, uint64_t dx,
                             uint64_t e, uint64_t dy, uint64_t y2) {
  uint64_t x = side ? credit : asset, y = side ? asset : credit;
  U128 eB, dxg, eBpB, xy, xey2, xy_xe;
  if (g > B || x > ~0ULL - dx || x + dx > cap) return 0;
  eB = u128_mul64(e, B); dxg = u128_mul64(dx, g);
  if (!u128_le(eB, dxg) || !u128_add64(eB, B, &eBpB) || !u128_lt(dxg, eBpB)) return 0;
  if (y2 > ~0ULL - dy || y2 + dy != y || x > ~0ULL - e) return 0;
  xy = u128_mul64(x, y); xey2 = u128_mul64(x + e, y2);
  if (!u128_le(xy, xey2) || !u128_add64(xy, x + e, &xy_xe) || !u128_lt(xey2, xy_xe)) return 0;
  return 1;
}

static void clear_swap(uint64_t B, uint64_t g, uint64_t cap, uint64_t asset,
                       uint64_t credit, uint64_t side, uint64_t dx,
                       uint64_t *ok, uint64_t *e, uint64_t *dy, uint64_t *y2) {
  uint64_t x = side ? credit : asset, y = side ? asset : credit, ev, D, y2v;
  U128 num;
  *ok = 0u; *e = 0u; *dy = 0u; *y2 = 0u;
  if (g > B || x > ~0ULL - dx || x + dx > cap) return;
  ev = u128_div64(u128_mul64(dx, g), B);
  if (x > ~0ULL - ev) return;
  D = x + ev;
  if (D == 0u) return;
  (void)u128_add64(u128_mul64(x, y), D - 1u, &num);
  y2v = u128_div64(num, D);
  *ok = 1u; *e = ev; *y2 = y2v; *dy = y - y2v;
}

static uint64_t xorshift64(uint64_t *s) {
  uint64_t x = *s;
  x ^= x << 13; x ^= x >> 7; x ^= x << 17;
  *s = x;
  return x;
}

static int check_fa1(void) {
  Circuit c;
  uint8_t in[3], out[2], *sc;
  int a, bv, cin;
  if (!parse_bristol_file("test/t4/fa1.bristol", &c)) return 0;
  if (c.n_in != 3u || c.n_out != 2u || c.n_and != 1u || c.n_xor != 4u || c.n_inv != 0u || c.and_depth != 1u) {
    c_free(&c); return 0;
  }
  sc = (uint8_t *)malloc(c.n_wires);
  for (a = 0; a < 2; a++) for (bv = 0; bv < 2; bv++) for (cin = 0; cin < 2; cin++) {
    in[0] = (uint8_t)a; in[1] = (uint8_t)bv; in[2] = (uint8_t)cin;
    eval_bristol(&c, in, out, sc);
    if (out[0] != (uint8_t)(a ^ bv ^ cin) || out[1] != (uint8_t)((a & bv) | (a & cin) | (bv & cin))) {
      free(sc); c_free(&c); return 0;
    }
  }
  free(sc); c_free(&c);
  return 1;
}

static int check_format_refusals(void) {
  static const char *bad[] = {
    /* 1. Truncated gate list */
    "2 5\n2 1 1\n1 1\n\n2 1 0 1 2 XOR\n",
    /* 2. Duplicate inputs in0 == in1 */
    "1 3\n2 1 1\n1 1\n\n2 1 0 0 2 XOR\n",
    /* 3. Backward/self topological wire reference in0 >= out */
    "1 3\n2 1 1\n1 1\n\n2 1 2 1 2 XOR\n",
    /* 4. Non-SSA output wire out != n_in + i */
    "2 4\n2 1 1\n1 1\n\n2 1 0 1 3 XOR\n2 1 0 1 2 XOR\n",
    /* 5. Unsupported extended gate opcode EQW */
    "1 3\n2 1 1\n1 1\n\n1 1 0 2 EQW\n",
    /* 6. Trailing garbage line */
    "1 3\n2 1 1\n1 1\n\n2 1 0 1 2 XOR\nextra\n",
  };
  size_t i;
  for (i = 0u; i < sizeof bad / sizeof bad[0]; i++) {
    Circuit c;
    if (parse_bristol_buf(bad[i], strlen(bad[i]), &c)) {
      c_free(&c);
      fprintf(stderr, "FAIL t4tool: malformed Bristol case %zu accepted\n", i + 1u);
      return 0;
    }
  }
  return 1;
}

static int check_quote_leg_suite(const char *dir) {
  char br[512], js[512];
  Circuit c;
  uint8_t *in, *out, *sc;
  uint64_t B = 10000ULL, mask = ~0ULL, rng = 0x9e3779b97f4a7c15ULL;
  typedef struct { uint64_t g, cap, a, cr, side, dx; } Vec;
  Vec edge[20];
  uint32_t ne = 0u, i;

  snprintf(br, sizeof br, "%s/quote-leg.bristol", dir);
  snprintf(js, sizeof js, "%s/quote-leg.json", dir);
  if (!parse_bristol_file(br, &c) || !check_manifest_match(js, &c)) { c_free(&c); return 0; }
  in = (uint8_t *)malloc(c.n_in); out = (uint8_t *)malloc(c.n_out); sc = (uint8_t *)malloc(c.n_wires);

  edge[ne++] = (Vec){5000, 100, 30, 60, 0, 20};
  edge[ne++] = (Vec){5000, 100, 84, 35, 1, 15};
  edge[ne++] = (Vec){9970, 1000000, 1000, 1000, 0, 100};
  edge[ne++] = (Vec){9970, 1000000, 1000, 2000, 1, 100};
  edge[ne++] = (Vec){9970, mask, 1000, 2000, 0, 0};
  edge[ne++] = (Vec){9970, mask, 0, 2000, 0, 0};
  edge[ne++] = (Vec){0, mask, 0, 2000, 0, 50};
  edge[ne++] = (Vec){9970, mask, 0, 2000, 0, 50};
  edge[ne++] = (Vec){9970, mask, 500, 0, 0, 10};
  edge[ne++] = (Vec){B, mask, 1, 100, 0, 0};
  edge[ne++] = (Vec){B, mask, 0, 100, 0, 1};
  edge[ne++] = (Vec){B, mask, mask, mask, 0, 0};
  edge[ne++] = (Vec){B, mask, mask, mask, 0, 1};
  edge[ne++] = (Vec){B, 50, 30, 60, 0, 20};
  edge[ne++] = (Vec){B, 49, 30, 60, 0, 20};
  edge[ne++] = (Vec){B + 1, mask, 30, 60, 0, 20};
  edge[ne++] = (Vec){B, mask, 10, 21, 0, 5};
  edge[ne++] = (Vec){B, mask, 10, 22, 0, 5};
  edge[ne++] = (Vec){B, mask, mask - 1, mask, 0, 1};
  edge[ne++] = (Vec){9970, mask, mask >> 1, mask - 3, 1, (mask >> 2) + 7};

  for (i = 0u; i < 120u; i++) {
    Vec v;
    uint64_t cok, ce, cdy, cy2, bok, be, bdy, by2;
    if (i < ne) {
      v = edge[i];
    } else {
      v.g = (i % 7u == 0u) ? (B + (xorshift64(&rng) % 5u)) : (xorshift64(&rng) % (B + 1u));
      v.a = xorshift64(&rng); v.cr = xorshift64(&rng);
      v.side = xorshift64(&rng) & 1u; v.dx = xorshift64(&rng);
      if (i % 3u != 0u) {
        uint64_t x = v.side ? v.cr : v.a;
        v.dx = xorshift64(&rng) % (mask - x + 1u);
        v.cap = (x + v.dx) + (xorshift64(&rng) % (mask - (x + v.dx) + 1u));
      } else {
        v.cap = xorshift64(&rng);
      }
    }
    clear_swap(B, v.g, v.cap, v.a, v.cr, v.side, v.dx, &cok, &ce, &cdy, &cy2);
    pack_u64(in + 0u, v.g); pack_u64(in + 64u, v.cap);
    pack_u64(in + 128u, v.a); pack_u64(in + 192u, v.cr);
    in[256u] = (uint8_t)(v.side & 1u);
    pack_u64(in + 257u, v.dx);
    eval_bristol(&c, in, out, sc);
    bok = out[0]; be = unpack_u64(out + 1u); bdy = unpack_u64(out + 65u); by2 = unpack_u64(out + 129u);
    if (bok != cok || be != ce || bdy != cdy || by2 != cy2 ||
        (bok && !domain_swap_check(B, v.g, v.cap, v.a, v.cr, v.side, v.dx, be, bdy, by2))) {
      free(in); free(out); free(sc); c_free(&c); return 0;
    }
  }
  free(in); free(out); free(sc); c_free(&c);
  return 1;
}

static int check_quote_suite(const char *dir) {
  char br[512], js[512];
  Circuit c;
  uint8_t *in, *out, *sc;
  uint64_t B = 10000ULL, mask = ~0ULL, rng = 0xd1b54a32d192ed03ULL;
  typedef struct { uint64_t gs, cs, sa, sc, gd, cd, da, dc, dx, flr; } QVec;
  QVec edge[12];
  uint32_t ne = 0u, i;

  snprintf(br, sizeof br, "%s/quote.bristol", dir);
  snprintf(js, sizeof js, "%s/quote.json", dir);
  if (!parse_bristol_file(br, &c) || !check_manifest_match(js, &c)) { c_free(&c); return 0; }
  in = (uint8_t *)malloc(c.n_in); out = (uint8_t *)malloc(c.n_out); sc = (uint8_t *)malloc(c.n_wires);

  edge[ne++] = (QVec){5000, 100, 30, 60, 5000, 100, 84, 35, 20, 12};
  edge[ne++] = (QVec){5000, 100, 30, 60, 5000, 100, 84, 35, 20, 14};
  edge[ne++] = (QVec){5000, 100, 30, 60, 5000, 100, 84, 35, 20, 15};
  edge[ne++] = (QVec){5000, 49, 30, 60, 5000, 100, 84, 35, 20, 12};
  edge[ne++] = (QVec){5000, 100, 30, 60, 5000, 49, 84, 35, 20, 12};
  edge[ne++] = (QVec){B + 1, 100, 30, 60, 5000, 100, 84, 35, 20, 0};
  edge[ne++] = (QVec){5000, 100, 30, 60, B + 1, 100, 84, 35, 20, 0};
  edge[ne++] = (QVec){9970, mask, 0, 60, 9970, mask, 84, 35, 0, 0};
  edge[ne++] = (QVec){9970, mask, 30, 60, 9970, mask, 84, 0, 0, 0};
  edge[ne++] = (QVec){9970, mask, 1000, 1000, 9970, mask, 1000, 1000, 0, 0};
  edge[ne++] = (QVec){9970, mask, 1000, 1000, 9970, mask, 1000, 1000, 0, 1};
  edge[ne++] = (QVec){B, mask, mask - 10, mask, B, mask, mask, mask - 10, 10, 0};

  for (i = 0u; i < 72u; i++) {
    QVec v;
    uint64_t oks, ces, cdys, cy2s, okd, ced, cdyd, cy2d, cok;
    uint64_t bok, bes, bdys, by2s, bed, bdyd, by2d;
    if (i < ne) {
      v = edge[i];
    } else {
      v.gs = xorshift64(&rng) % (B + 1u); v.gd = xorshift64(&rng) % (B + 1u);
      v.sa = (xorshift64(&rng) & (mask >> 1)) | 1u;
      v.sc = (xorshift64(&rng) & (mask >> 1)) | 1u;
      v.da = (xorshift64(&rng) & (mask >> 1)) | 1u;
      v.dc = (xorshift64(&rng) & (mask >> 1)) | 1u;
      v.dx = xorshift64(&rng) & (mask >> 2);
      v.cs = mask; v.cd = mask;
      v.flr = (i % 4u == 0u) ? xorshift64(&rng) : 0u;
    }
    clear_swap(B, v.gs, v.cs, v.sa, v.sc, 0u, v.dx, &oks, &ces, &cdys, &cy2s);
    clear_swap(B, v.gd, v.cd, v.da, v.dc, 1u, cdys, &okd, &ced, &cdyd, &cy2d);
    cok = (oks && okd && v.flr <= cdyd) ? 1u : 0u;
    if (!cok) { ces = cdys = cy2s = ced = cdyd = cy2d = 0u; }
    pack_u64(in + 0u, v.gs); pack_u64(in + 64u, v.cs);
    pack_u64(in + 128u, v.sa); pack_u64(in + 192u, v.sc);
    pack_u64(in + 256u, v.gd); pack_u64(in + 320u, v.cd);
    pack_u64(in + 384u, v.da); pack_u64(in + 448u, v.dc);
    pack_u64(in + 512u, v.dx); pack_u64(in + 576u, v.flr);
    eval_bristol(&c, in, out, sc);
    bok = out[0];
    bes = unpack_u64(out + 1u); bdys = unpack_u64(out + 65u); by2s = unpack_u64(out + 129u);
    bed = unpack_u64(out + 193u); bdyd = unpack_u64(out + 257u); by2d = unpack_u64(out + 321u);
    if (bok != cok || bes != ces || bdys != cdys || by2s != cy2s ||
        bed != ced || bdyd != cdyd || by2d != cy2d ||
        (bok && (!domain_swap_check(B, v.gs, v.cs, v.sa, v.sc, 0u, v.dx, bes, bdys, by2s) ||
                 !domain_swap_check(B, v.gd, v.cd, v.da, v.dc, 1u, bdys, bed, bdyd, by2d) ||
                 v.flr > bdyd))) {
      free(in); free(out); free(sc); c_free(&c); return 0;
    }
  }
  free(in); free(out); free(sc); c_free(&c);
  return 1;
}

static int check_tally_suite(const char *dir) {
  char br[512], js[512];
  Circuit c;
  uint8_t *in, *out, *sc;
  uint64_t mask = ~0ULL, rng = 0x2545f4914f6cdd1dULL;
  uint32_t M = 16u, tcase, i;

  snprintf(br, sizeof br, "%s/tally.bristol", dir);
  snprintf(js, sizeof js, "%s/tally.json", dir);
  if (!parse_bristol_file(br, &c) || !check_manifest_match(js, &c)) { c_free(&c); return 0; }
  in = (uint8_t *)malloc(c.n_in); out = (uint8_t *)malloc(c.n_out); sc = (uint8_t *)malloc(c.n_wires);

  for (tcase = 0u; tcase < 120u; tcase++) {
    uint64_t tv, weights[16];
    uint8_t votes[16], want;
    U128 sum = {0u, 0u}, t128;
    uint32_t off = 0u;
    for (i = 0u; i < M; i++) { votes[i] = 0u; weights[i] = 0u; }
    if (tcase == 0u) { tv = 0u; votes[0] = 1u; weights[0] = 5u; }
    else if (tcase == 1u) { tv = 1u; votes[0] = 1u; votes[1] = 1u; weights[0] = 5u; weights[1] = 5u; }
    else if (tcase == 2u) { tv = 2u; votes[0] = 1u; weights[0] = 1u; }
    else if (tcase == 3u) { tv = 2u; votes[0] = 1u; votes[1] = 1u; weights[0] = 1u; weights[1] = 1u; }
    else if (tcase == 4u) { tv = 2u; votes[15] = 1u; weights[15] = 2u; }
    else if (tcase == 5u) { tv = 2u; for (i = 0u; i < M; i++) weights[i] = mask; }
    else if (tcase == 6u) { tv = mask; for (i = 0u; i < M; i++) { votes[i] = 1u; weights[i] = mask; } }
    else if (tcase == 7u) { tv = mask; votes[0] = 1u; weights[0] = mask; }
    else if (tcase == 8u) { tv = mask; votes[0] = 1u; weights[0] = mask - 1u; }
    else if (tcase == 9u) { tv = mask; votes[0] = 1u; votes[1] = 1u; weights[0] = (mask >> 1) + 1u; weights[1] = (mask >> 1) + 1u; }
    else if (tcase == 10u) { tv = M; for (i = 0u; i < M; i++) { votes[i] = 1u; weights[i] = 1u; } }
    else if (tcase == 11u) { tv = M; for (i = 0u; i + 1u < M; i++) { votes[i] = 1u; weights[i] = 1u; } }
    else {
      uint64_t rsum = 0u;
      for (i = 0u; i < M; i++) {
        votes[i] = (uint8_t)(xorshift64(&rng) & 1u);
        weights[i] = (tcase % 3u == 0u) ? (xorshift64(&rng) & 0xfffu) : xorshift64(&rng);
        if (votes[i]) rsum += weights[i];
      }
      if (tcase % 4u == 0u) tv = rsum;
      else if (tcase % 4u == 1u) tv = rsum + 1u;
      else if (tcase % 4u == 2u) tv = rsum > 0u ? rsum - 1u : 0u;
      else tv = xorshift64(&rng);
    }
    for (i = 0u; i < M; i++) if (votes[i]) (void)u128_add64(sum, weights[i], &sum);
    t128.lo = tv; t128.hi = 0u;
    want = (tv >= 2u && u128_le(t128, sum)) ? 1u : 0u;
    pack_u64(in + off, tv); off += 64u;
    for (i = 0u; i < M; i++) { in[off++] = votes[i]; pack_u64(in + off, weights[i]); off += 64u; }
    eval_bristol(&c, in, out, sc);
    if (out[0] != want) { free(in); free(out); free(sc); c_free(&c); return 0; }
  }
  free(in); free(out); free(sc); c_free(&c);
  return 1;
}

static int cmd_eval_leg(int argc, char **argv) {
  Circuit c;
  uint64_t a[6];
  uint8_t *in, *out, *sc;
  int i;
  if (argc != 9) return 2;
  for (i = 0; i < 6; i++) if (!parse_u64_str(argv[3 + i], &a[i])) return 2;
  if (!parse_bristol_file(argv[2], &c) || c.n_in != 321u || c.n_out != 193u) { c_free(&c); return 1; }
  in = (uint8_t *)malloc(c.n_in); out = (uint8_t *)malloc(c.n_out); sc = (uint8_t *)malloc(c.n_wires);
  pack_u64(in + 0u, a[0]); pack_u64(in + 64u, a[1]);
  pack_u64(in + 128u, a[2]); pack_u64(in + 192u, a[3]);
  in[256u] = (uint8_t)(a[4] & 1u);
  pack_u64(in + 257u, a[5]);
  eval_bristol(&c, in, out, sc);
  printf("%u %llu %llu %llu\n", (unsigned)out[0],
         (unsigned long long)unpack_u64(out + 1u),
         (unsigned long long)unpack_u64(out + 65u),
         (unsigned long long)unpack_u64(out + 129u));
  free(in); free(out); free(sc); c_free(&c);
  return 0;
}

static int cmd_eval_quote(int argc, char **argv) {
  Circuit c;
  uint64_t a[10];
  uint8_t *in, *out, *sc;
  int i;
  if (argc != 13) return 2;
  for (i = 0; i < 10; i++) if (!parse_u64_str(argv[3 + i], &a[i])) return 2;
  if (!parse_bristol_file(argv[2], &c) || c.n_in != 640u || c.n_out != 385u) { c_free(&c); return 1; }
  in = (uint8_t *)malloc(c.n_in); out = (uint8_t *)malloc(c.n_out); sc = (uint8_t *)malloc(c.n_wires);
  for (i = 0; i < 10; i++) pack_u64(in + (uint32_t)i * 64u, a[i]);
  eval_bristol(&c, in, out, sc);
  printf("%u %llu %llu %llu %llu %llu %llu\n", (unsigned)out[0],
         (unsigned long long)unpack_u64(out + 1u),
         (unsigned long long)unpack_u64(out + 65u),
         (unsigned long long)unpack_u64(out + 129u),
         (unsigned long long)unpack_u64(out + 193u),
         (unsigned long long)unpack_u64(out + 257u),
         (unsigned long long)unpack_u64(out + 321u));
  free(in); free(out); free(sc); c_free(&c);
  return 0;
}

int main(int argc, char **argv) {
  if (argc == 3 && strcmp(argv[1], "check") == 0) {
    if (!check_fa1()) { fputs("FAIL t4tool: fa1 positive control\n", stderr); return 1; }
    if (!check_format_refusals()) return 1;
    if (!check_quote_leg_suite(argv[2])) { fputs("FAIL t4tool: quote-leg parity\n", stderr); return 1; }
    if (!check_quote_suite(argv[2])) { fputs("FAIL t4tool: quote parity\n", stderr); return 1; }
    if (!check_tally_suite(argv[2])) { fputs("FAIL t4tool: tally parity\n", stderr); return 1; }
    puts("t4 bristol: fa1 8/8, format refusals 6/6, quote-leg 120/120, quote 72/72, tally 120/120");
    return 0;
  }
  if (argc >= 2 && strcmp(argv[1], "eval-leg") == 0) return cmd_eval_leg(argc, argv);
  if (argc >= 2 && strcmp(argv[1], "eval-quote") == 0) return cmd_eval_quote(argc, argv);
  fputs("usage: t4tool check DIR | eval-leg FILE ... | eval-quote FILE ...\n", stderr);
  return 2;
}
