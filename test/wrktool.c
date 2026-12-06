/* S15b T4 WRK authenticated garbling C99 differential oracle and pontoond
   Wasm parity batch driver (`build/wrktool`, Q-S15b-1 (a) to Q-S15b-4 (a)).
   Standalone C99: links zero src/crypto code and zero external libraries, and
   is never linked into pontoond. */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

enum {
  MAX_N = 5u,
  MAX_INPUTS = 136u,
  MAX_OUTPUTS = 16u,
  KOS_PAD_BITS = 256u
};

enum {
  DOM_PRG = 1u,
  DOM_GARBLE = 2u,
  DOM_MAC_HASH = 3u,
  DOM_ECHO_HASH = 4u,
  DOM_KOS_PRG = 5u,
  DOM_KOS_CHI = 6u,
  DOM_LAAND_H = 7u,
  DOM_LAAND_CHI = 8u,
  DOM_PERM = 9u
};

/* =========================================================================
   1. PRNG, 128-bit block, RFC 8439 ChaCha20, and Karatsuba GF(2^128)
   ========================================================================= */

static uint64_t xorshift64(uint64_t *s) {
  uint64_t x = *s;
  x ^= x << 13; x ^= x >> 7; x ^= x << 17;
  *s = x;
  return x;
}

typedef struct { uint32_t w[4]; } Blk128;

static Blk128 blk_zero(void) { Blk128 r = {{0u, 0u, 0u, 0u}}; return r; }

static Blk128 blk_xor(Blk128 a, Blk128 b) {
  Blk128 r;
  r.w[0] = a.w[0] ^ b.w[0]; r.w[1] = a.w[1] ^ b.w[1];
  r.w[2] = a.w[2] ^ b.w[2]; r.w[3] = a.w[3] ^ b.w[3];
  return r;
}

static int blk_eq(Blk128 a, Blk128 b) {
  return ((a.w[0] ^ b.w[0]) | (a.w[1] ^ b.w[1]) |
          (a.w[2] ^ b.w[2]) | (a.w[3] ^ b.w[3])) == 0u;
}

static Blk128 blk_sel(uint8_t bit, Blk128 v) {
  uint32_t m = 0u - (uint32_t)(bit & 1u);
  Blk128 r;
  r.w[0] = v.w[0] & m; r.w[1] = v.w[1] & m;
  r.w[2] = v.w[2] & m; r.w[3] = v.w[3] & m;
  return r;
}

static void blk_mac_to(Blk128 *r, const Blk128 *k, uint8_t bit, const Blk128 *d) {
  uint32_t m = 0u - (uint32_t)(bit & 1u);
  r->w[0] = k->w[0] ^ (d->w[0] & m); r->w[1] = k->w[1] ^ (d->w[1] & m);
  r->w[2] = k->w[2] ^ (d->w[2] & m); r->w[3] = k->w[3] ^ (d->w[3] & m);
}

static void blk_xor_to(Blk128 *r, const Blk128 *a, const Blk128 *b) {
  r->w[0] = a->w[0] ^ b->w[0]; r->w[1] = a->w[1] ^ b->w[1];
  r->w[2] = a->w[2] ^ b->w[2]; r->w[3] = a->w[3] ^ b->w[3];
}

static void blk_store_le(uint8_t *dst, Blk128 b) {
  unsigned i;
  for (i = 0u; i < 4u; i++) {
    uint32_t v = b.w[i];
    dst[4u * i + 0u] = (uint8_t)(v & 0xffu);
    dst[4u * i + 1u] = (uint8_t)((v >> 8) & 0xffu);
    dst[4u * i + 2u] = (uint8_t)((v >> 16) & 0xffu);
    dst[4u * i + 3u] = (uint8_t)((v >> 24) & 0xffu);
  }
}

static Blk128 blk_load_le(const uint8_t *src) {
  Blk128 b;
  unsigned i;
  for (i = 0u; i < 4u; i++) {
    b.w[i] = (uint32_t)src[4u * i + 0u] | ((uint32_t)src[4u * i + 1u] << 8) |
             ((uint32_t)src[4u * i + 2u] << 16) | ((uint32_t)src[4u * i + 3u] << 24);
  }
  return b;
}

static uint32_t cc_rotl(uint32_t x, unsigned n) { return (x << n) | (x >> (32u - n)); }

static void cc_qr(uint32_t *s, size_t a, size_t b, size_t c, size_t d) {
  s[a] += s[b]; s[d] = cc_rotl(s[d] ^ s[a], 16u);
  s[c] += s[d]; s[b] = cc_rotl(s[b] ^ s[c], 12u);
  s[a] += s[b]; s[d] = cc_rotl(s[d] ^ s[a], 8u);
  s[c] += s[d]; s[b] = cc_rotl(s[b] ^ s[c], 7u);
}

static void cc_block(const uint32_t key[8], uint32_t ct, uint32_t n0,
                     uint32_t n1, uint32_t n2, uint32_t out[16]) {
  static const uint32_t SIGMA[4] = {0x61707865u, 0x3320646eu, 0x79622d32u, 0x6b206574u};
  uint32_t in[16];
  size_t i;
  in[0] = SIGMA[0]; in[1] = SIGMA[1]; in[2] = SIGMA[2]; in[3] = SIGMA[3];
  for (i = 0u; i < 8u; i++) in[4u + i] = key[i];
  in[12] = ct; in[13] = n0; in[14] = n1; in[15] = n2;
  memcpy(out, in, sizeof in);
  for (i = 0u; i < 10u; i++) {
    cc_qr(out, 0u, 4u, 8u, 12u); cc_qr(out, 1u, 5u, 9u, 13u);
    cc_qr(out, 2u, 6u, 10u, 14u); cc_qr(out, 3u, 7u, 11u, 15u);
    cc_qr(out, 0u, 5u, 10u, 15u); cc_qr(out, 1u, 6u, 11u, 12u);
    cc_qr(out, 2u, 7u, 8u, 13u); cc_qr(out, 3u, 4u, 9u, 14u);
  }
  for (i = 0u; i < 16u; i++) out[i] += in[i];
}

static void clmul32(uint32_t a, uint32_t b, uint32_t *lo, uint32_t *hi) {
  uint32_t rlo = a & (0u - (b & 1u)), rhi = 0u;
  unsigned i;
  for (i = 1u; i < 32u; i++) {
    uint32_t am = a & (0u - ((b >> i) & 1u));
    rlo ^= (am << i);
    rhi ^= (am >> (32u - i));
  }
  *lo = rlo; *hi = rhi;
}

static void clmul64(uint32_t a0, uint32_t a1, uint32_t b0, uint32_t b1, uint32_t out[4]) {
  uint32_t z0l, z0h, z2l, z2h, z1l, z1h;
  clmul32(a0, b0, &z0l, &z0h);
  clmul32(a1, b1, &z2l, &z2h);
  clmul32(a0 ^ a1, b0 ^ b1, &z1l, &z1h);
  z1l ^= z0l ^ z2l; z1h ^= z0h ^ z2h;
  out[0] = z0l; out[1] = z0h ^ z1l; out[2] = z2l ^ z1h; out[3] = z2h;
}

static Blk128 gfmul128(Blk128 a, Blk128 b) {
  uint32_t z0[4], z2[4], z1[4], p[8], h0, h1, h2, h3, t;
  Blk128 r;
  clmul64(a.w[0], a.w[1], b.w[0], b.w[1], z0);
  clmul64(a.w[2], a.w[3], b.w[2], b.w[3], z2);
  clmul64(a.w[0] ^ a.w[2], a.w[1] ^ a.w[3], b.w[0] ^ b.w[2], b.w[1] ^ b.w[3], z1);
  z1[0] ^= z0[0] ^ z2[0]; z1[1] ^= z0[1] ^ z2[1];
  z1[2] ^= z0[2] ^ z2[2]; z1[3] ^= z0[3] ^ z2[3];
  p[0] = z0[0]; p[1] = z0[1]; p[2] = z0[2] ^ z1[0]; p[3] = z0[3] ^ z1[1];
  p[4] = z2[0] ^ z1[2]; p[5] = z2[1] ^ z1[3]; p[6] = z2[2]; p[7] = z2[3];
  h0 = p[4]; h1 = p[5]; h2 = p[6]; h3 = p[7];
  t = (h3 >> 25) ^ (h3 >> 30) ^ (h3 >> 31);
  h0 ^= t;
  r.w[0] = p[0] ^ h0 ^ (h0 << 1) ^ (h0 << 2) ^ (h0 << 7);
  r.w[1] = p[1] ^ h1 ^ (h1 << 1) ^ (h1 << 2) ^ (h1 << 7) ^ (h0 >> 31) ^ (h0 >> 30) ^ (h0 >> 25);
  r.w[2] = p[2] ^ h2 ^ (h2 << 1) ^ (h2 << 2) ^ (h2 << 7) ^ (h1 >> 31) ^ (h1 >> 30) ^ (h1 >> 25);
  r.w[3] = p[3] ^ h3 ^ (h3 << 1) ^ (h3 << 2) ^ (h3 << 7) ^ (h2 >> 31) ^ (h2 >> 30) ^ (h2 >> 25);
  return r;
}

static Blk128 gfmul128_ref(Blk128 a, Blk128 b) {
  Blk128 r = blk_zero(), v = a;
  unsigned i;
  for (i = 0u; i < 128u; i++) {
    uint32_t m = 0u - ((b.w[i >> 5] >> (i & 31u)) & 1u);
    uint32_t carry = 0u - (v.w[3] >> 31);
    r.w[0] ^= v.w[0] & m; r.w[1] ^= v.w[1] & m;
    r.w[2] ^= v.w[2] & m; r.w[3] ^= v.w[3] & m;
    v.w[3] = (v.w[3] << 1) | (v.w[2] >> 31);
    v.w[2] = (v.w[2] << 1) | (v.w[1] >> 31);
    v.w[1] = (v.w[1] << 1) | (v.w[0] >> 31);
    v.w[0] = (v.w[0] << 1) ^ (0x87u & carry);
  }
  return r;
}

/* =========================================================================
   2. Bristol Fashion parser and plaintext oracle (mirrors test/t4tool.c)
   ========================================================================= */

typedef enum { OP_AND = 0, OP_XOR = 1, OP_INV = 2 } GateOp;
typedef struct { uint8_t op; uint32_t in0, in1, out; } Gate;
typedef struct {
  uint32_t n_gates, n_wires, n_in, n_out, niv, nov;
  uint32_t in_w[MAX_INPUTS], out_w[MAX_OUTPUTS];
  Gate *gates;
  uint32_t n_and;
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
  memcpy(buf, p, len); buf[len] = '\0';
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
  *p = s; *out = (uint32_t)v;
  return 1;
}

static int line_end_ok(const char *p) {
  while (*p == ' ' || *p == '\t') p++;
  return *p == '\0';
}

static int parse_bristol_file(const char *path, Circuit *c) {
  struct stat st;
  FILE *f;
  char *data, line[1024];
  const char *cur, *end, *p;
  uint32_t i, s;
  int r;
  memset(c, 0, sizeof *c);
  if (stat(path, &st) != 0 || st.st_size <= 0) return 0;
  f = fopen(path, "rb");
  if (!f) return 0;
  data = (char *)malloc((size_t)st.st_size + 1u);
  if (!data) { fclose(f); return 0; }
  if (fread(data, 1u, (size_t)st.st_size, f) != (size_t)st.st_size) { fclose(f); free(data); return 0; }
  fclose(f);
  data[st.st_size] = '\0';
  c->hash = fnv1a_bytes((const unsigned char *)data, (size_t)st.st_size);
  cur = data; end = data + st.st_size;

  if (next_line(&cur, end, line, sizeof line) != 1) { free(data); return 0; }
  p = line;
  if (!parse_u32_tok(&p, &c->n_gates) || !parse_u32_tok(&p, &c->n_wires) || !line_end_ok(p)) { free(data); return 0; }
  if (next_line(&cur, end, line, sizeof line) != 1) { free(data); return 0; }
  p = line;
  if (!parse_u32_tok(&p, &c->niv) || c->niv == 0u || c->niv > MAX_INPUTS) { free(data); return 0; }
  for (i = 0u, s = 0u; i < c->niv; i++) {
    if (!parse_u32_tok(&p, &c->in_w[i]) || c->in_w[i] == 0u || c->in_w[i] > UINT32_MAX - s) { free(data); return 0; }
    s += c->in_w[i];
  }
  if (!line_end_ok(p)) { free(data); return 0; }
  c->n_in = s;
  if (next_line(&cur, end, line, sizeof line) != 1) { free(data); return 0; }
  p = line;
  if (!parse_u32_tok(&p, &c->nov) || c->nov == 0u || c->nov > MAX_OUTPUTS) { free(data); return 0; }
  for (i = 0u, s = 0u; i < c->nov; i++) {
    if (!parse_u32_tok(&p, &c->out_w[i]) || c->out_w[i] == 0u || c->out_w[i] > UINT32_MAX - s) { free(data); return 0; }
    s += c->out_w[i];
  }
  if (!line_end_ok(p)) { free(data); return 0; }
  c->n_out = s;
  if ((uint64_t)c->n_in + (uint64_t)c->n_gates != (uint64_t)c->n_wires || c->n_out > c->n_wires) { free(data); return 0; }
  if (next_line(&cur, end, line, sizeof line) != 1 || line[0] != '\0') { free(data); return 0; }

  c->gates = (Gate *)malloc((size_t)(c->n_gates ? c->n_gates : 1u) * sizeof(Gate));
  if (!c->gates) { free(data); return 0; }
  for (i = 0u; i < c->n_gates; i++) {
    uint32_t ni = 0u, no = 0u, a = 0u, bv = 0u, out = 0u;
    if (next_line(&cur, end, line, sizeof line) != 1) { free(data); c_free(c); return 0; }
    p = line;
    if (!parse_u32_tok(&p, &ni) || !parse_u32_tok(&p, &no) || no != 1u) { free(data); c_free(c); return 0; }
    if (ni == 2u) {
      if (!parse_u32_tok(&p, &a) || !parse_u32_tok(&p, &bv) || !parse_u32_tok(&p, &out)) { free(data); c_free(c); return 0; }
      while (*p == ' ' || *p == '\t') p++;
      if (out != c->n_in + i || a >= out || bv >= out || a == bv) { free(data); c_free(c); return 0; }
      if (strcmp(p, "AND") == 0) { c->gates[i].op = OP_AND; c->n_and++; }
      else if (strcmp(p, "XOR") == 0) { c->gates[i].op = OP_XOR; }
      else { free(data); c_free(c); return 0; }
      c->gates[i].in0 = a; c->gates[i].in1 = bv; c->gates[i].out = out;
    } else if (ni == 1u) {
      if (!parse_u32_tok(&p, &a) || !parse_u32_tok(&p, &out)) { free(data); c_free(c); return 0; }
      while (*p == ' ' || *p == '\t') p++;
      if (out != c->n_in + i || a >= out || strcmp(p, "INV") != 0) { free(data); c_free(c); return 0; }
      c->gates[i].op = OP_INV; c->gates[i].in0 = a; c->gates[i].in1 = 0u; c->gates[i].out = out;
    } else { free(data); c_free(c); return 0; }
  }
  while ((r = next_line(&cur, end, line, sizeof line)) != 0) {
    if (r < 0 || line[0] != '\0') { free(data); c_free(c); return 0; }
  }
  free(data);
  return 1;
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

/* =========================================================================
   3. PRG, ChaCha20 sponge hash, and WRK row hash
   ========================================================================= */

typedef struct {
  uint32_t key[8], tag, blk_idx, pos, buf[16];
} Prg;

static void prg_init(Prg *p, const uint32_t seed[8], uint32_t tag) {
  memcpy(p->key, seed, 8u * sizeof(uint32_t));
  p->tag = tag; p->blk_idx = 0u; p->pos = 16u;
}

static uint32_t prg_u32(Prg *p) {
  if (p->pos >= 16u) { cc_block(p->key, p->blk_idx++, p->tag, 0u, 0u, p->buf); p->pos = 0u; }
  return p->buf[p->pos++];
}

static Blk128 prg_blk(Prg *p) {
  Blk128 r;
  r.w[0] = prg_u32(p); r.w[1] = prg_u32(p); r.w[2] = prg_u32(p); r.w[3] = prg_u32(p);
  return r;
}

typedef struct { uint32_t h[8], count, dom, a_id, b_id; } CcHash;

static void cchash_init(CcHash *st, uint32_t dom, uint32_t a_id, uint32_t b_id) {
  static const uint32_t ZK[8] = {0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u};
  uint32_t out[16];
  unsigned i;
  cc_block(ZK, 0u, dom, a_id, b_id, out);
  for (i = 0u; i < 8u; i++) st->h[i] = out[i] ^ out[8u + i];
  st->count = 0u; st->dom = dom; st->a_id = a_id; st->b_id = b_id;
}

static void cchash_absorb_blk(CcHash *st, Blk128 m) {
  uint32_t out[16];
  unsigned i;
  cc_block(st->h, m.w[0], m.w[1], m.w[2], m.w[3], out);
  for (i = 0u; i < 8u; i++) st->h[i] ^= out[i] ^ out[8u + i];
  st->count++;
}

static void cchash_absorb_bytes(CcHash *st, const uint8_t *buf, size_t len) {
  size_t off = 0u;
  uint8_t tmp[16];
  size_t rem;
  while (len - off >= 16u) {
    cchash_absorb_blk(st, blk_load_le(buf + off));
    off += 16u;
  }
  rem = len - off;
  memset(tmp, 0, sizeof tmp);
  if (rem > 0u) memcpy(tmp, buf + off, rem);
  tmp[rem] = 0x80u;
  cchash_absorb_blk(st, blk_load_le(tmp));
}

static void cchash_final(CcHash *st, uint8_t dig[32]) {
  uint32_t h_fin[8], out[16];
  unsigned i;
  for (i = 0u; i < 8u; i++) h_fin[i] = ~st->h[i];
  cc_block(h_fin, st->count, st->dom, st->a_id, st->b_id, out);
  for (i = 0u; i < 8u; i++) {
    uint32_t v = h_fin[i] ^ out[i] ^ out[8u + i];
    dig[4u * i + 0u] = (uint8_t)(v & 0xffu); dig[4u * i + 1u] = (uint8_t)((v >> 8) & 0xffu);
    dig[4u * i + 2u] = (uint8_t)((v >> 16) & 0xffu); dig[4u * i + 3u] = (uint8_t)((v >> 24) & 0xffu);
  }
}

static void wrk_hash_row(Blk128 la, Blk128 lb, uint32_t gid, uint32_t row_idx,
                         uint32_t garbler_id, uint32_t n, uint32_t circ_tag,
                         uint8_t *bit_pad, Blk128 out_blks[MAX_N]) {
  uint32_t key[8], words[32];
  uint32_t n_blks, n1, b, j;
  if (n < 2u || n > MAX_N) {
    *bit_pad = 0u;
    for (j = 0u; j < MAX_N; j++) out_blks[j] = blk_zero();
    return;
  }
  n_blks = (4u * n + 1u + 15u) / 16u;
  n1 = ((garbler_id & 0xffu) << 8) | (DOM_GARBLE << 2) | (row_idx & 3u);
  key[0] = la.w[0]; key[1] = la.w[1]; key[2] = la.w[2]; key[3] = la.w[3];
  key[4] = lb.w[0]; key[5] = lb.w[1]; key[6] = lb.w[2]; key[7] = lb.w[3];
  for (b = 0u; b < n_blks; b++) cc_block(key, b, gid, n1, circ_tag, words + 16u * b);
  for (j = 0u; j < n; j++) {
    out_blks[j].w[0] = words[4u * j + 0u]; out_blks[j].w[1] = words[4u * j + 1u];
    out_blks[j].w[2] = words[4u * j + 2u]; out_blks[j].w[3] = words[4u * j + 3u];
  }
  for (j = n; j < MAX_N; j++) out_blks[j] = blk_zero();
  *bit_pad = (uint8_t)(words[4u * n] & 1u);
}

/* =========================================================================
   4. Authenticated shared bits (pointer-based API for TinyCC arm64 safety)
   ========================================================================= */

typedef struct {
  uint8_t val[MAX_N];
  Blk128 M[MAX_N][MAX_N];
  Blk128 K[MAX_N][MAX_N];
} AShare;

typedef struct { AShare a, b, c; } ATriple;

typedef struct {
  uint32_t n, n_in, n_and;
  Blk128 delta[MAX_N];
  AShare *in_masks, *and_masks;
  ATriple *triples;
} FPre;

static void fpre_free(FPre *fp) {
  free(fp->in_masks); free(fp->and_masks); free(fp->triples);
  fp->in_masks = NULL; fp->and_masks = NULL; fp->triples = NULL;
}

static void ashare_xor(AShare *out, const AShare *a, const AShare *b, uint32_t n) {
  uint32_t i, j;
  for (i = 0u; i < n; i++) {
    out->val[i] = (uint8_t)(a->val[i] ^ b->val[i]);
    for (j = 0u; j < n; j++) {
      if (i == j) { out->M[i][j] = blk_zero(); out->K[i][j] = blk_zero(); }
      else { out->M[i][j] = blk_xor(a->M[i][j], b->M[i][j]); out->K[i][j] = blk_xor(a->K[i][j], b->K[i][j]); }
    }
  }
}

static void ashare_xor_const(AShare *a, uint8_t c, const Blk128 delta[MAX_N], uint32_t n) {
  uint32_t j;
  if ((c & 1u) == 0u) return;
  a->val[0] ^= 1u;
  for (j = 1u; j < n; j++) a->K[0][j] = blk_xor(a->K[0][j], delta[j]);
}

static void dealer_ashare(AShare *s, uint64_t *rng, uint8_t bit,
                          const Blk128 delta[MAX_N], uint32_t n) {
  uint32_t i, j;
  uint8_t acc = 0u;
  memset(s, 0, sizeof *s);
  for (i = 0u; i + 1u < n; i++) { s->val[i] = (uint8_t)(xorshift64(rng) & 1u); acc ^= s->val[i]; }
  s->val[n - 1u] = (uint8_t)(acc ^ (bit & 1u));
  for (i = 0u; i < n; i++) {
    for (j = 0u; j < n; j++) {
      if (i == j) continue;
      s->K[i][j].w[0] = (uint32_t)xorshift64(rng); s->K[i][j].w[1] = (uint32_t)xorshift64(rng);
      s->K[i][j].w[2] = (uint32_t)xorshift64(rng); s->K[i][j].w[3] = (uint32_t)xorshift64(rng);
      blk_mac_to(&s->M[i][j], &s->K[i][j], s->val[i], &delta[j]);
    }
  }
}

static int fpre_dealer(FPre *fp, uint32_t n, uint32_t n_in, uint32_t n_and, uint64_t seed) {
  uint64_t rng = seed ? seed : 0x9e3779b97f4a7c15ULL;
  uint32_t i;
  memset(fp, 0, sizeof *fp);
  if (n < 2u || n > MAX_N) return 0;
  fp->n = n; fp->n_in = n_in; fp->n_and = n_and;
  fp->in_masks = (AShare *)malloc((size_t)(n_in ? n_in : 1u) * sizeof(AShare));
  fp->and_masks = (AShare *)malloc((size_t)(n_and ? n_and : 1u) * sizeof(AShare));
  fp->triples = (ATriple *)malloc((size_t)(n_and ? n_and : 1u) * sizeof(ATriple));
  if (!fp->in_masks || !fp->and_masks || !fp->triples) { fpre_free(fp); return 0; }
  for (i = 0u; i < n; i++) {
    fp->delta[i].w[0] = (uint32_t)xorshift64(&rng); fp->delta[i].w[1] = (uint32_t)xorshift64(&rng);
    fp->delta[i].w[2] = (uint32_t)xorshift64(&rng); fp->delta[i].w[3] = (uint32_t)xorshift64(&rng);
  }
  for (i = 0u; i < n_in; i++) dealer_ashare(&fp->in_masks[i], &rng, (uint8_t)(xorshift64(&rng) & 1u), fp->delta, n);
  for (i = 0u; i < n_and; i++) {
    uint8_t mb = (uint8_t)(xorshift64(&rng) & 1u);
    uint8_t ab = (uint8_t)(xorshift64(&rng) & 1u);
    uint8_t bb = (uint8_t)(xorshift64(&rng) & 1u);
    dealer_ashare(&fp->and_masks[i], &rng, mb, fp->delta, n);
    dealer_ashare(&fp->triples[i].a, &rng, ab, fp->delta, n);
    dealer_ashare(&fp->triples[i].b, &rng, bb, fp->delta, n);
    dealer_ashare(&fp->triples[i].c, &rng, (uint8_t)(ab & bb), fp->delta, n);
  }
  return 1;
}

/* =========================================================================
   5. Stage B Real F_pre: KOS15 + GF(2^128) + Cross-Party + LaAND + Bucketing
   ========================================================================= */

typedef enum {
  FPRE_FAULT_NONE = 0,
  FPRE_FAULT_KOS_COL = 1,
  FPRE_FAULT_KOS_CROSS = 2,
  FPRE_FAULT_LAAND_BAD = 3,
  FPRE_FAULT_BUCKET_MAC = 4
} FPreFault;

static uint32_t bucket_size_40(uint32_t n_and) {
  if (n_and >= 280000u) return 3u;
  if (n_and >= 4096u) return 4u;
  if (n_and >= 1024u) return 5u;
  if (n_and >= 256u) return 6u;
  if (n_and >= 64u) return 8u;
  if (n_and >= 16u) return 11u;
  if (n_and >= 4u) return 19u;
  return 40u;
}

static void transpose32(uint32_t a[32]) {
  int j, k;
  uint32_t m = 0x0000ffffu, t;
  for (j = 16; j != 0; j >>= 1, m = m ^ (m << j)) {
    for (k = 0; k < 32; k = (k + j + 1) & ~j) {
      t = ((a[k] >> j) ^ a[k + j]) & m;
      a[k + j] ^= t; a[k] ^= (t << j);
    }
  }
}

static void transpose_m_x_128(const uint32_t *cols, uint32_t m, Blk128 *rows) {
  uint32_t nwords = m / 32u, w, b, r, tile[32];
  for (w = 0u; w < nwords; w++) {
    for (b = 0u; b < 4u; b++) {
      for (r = 0u; r < 32u; r++) tile[r] = cols[(32u * b + r) * nwords + w];
      transpose32(tile);
      for (r = 0u; r < 32u; r++) rows[32u * w + r].w[b] = tile[r];
    }
  }
}

static void kos_expand_col(Blk128 seed128, uint32_t col_idx, uint32_t pair_tag,
                           uint32_t nwords, uint32_t *dst) {
  uint32_t key[8] = {seed128.w[0], seed128.w[1], seed128.w[2], seed128.w[3], 0u, 0u, 0u, 0u};
  uint32_t out[16], w = 0u, ctr = 0u;
  while (w < nwords) {
    uint32_t take = nwords - w;
    if (take > 16u) take = 16u;
    cc_block(key, ctr++, DOM_KOS_PRG, pair_tag, col_idx, out);
    memcpy(dst + w, out, (size_t)take * sizeof(uint32_t));
    w += take;
  }
}

static void laand_hash(Blk128 key128, uint32_t t_idx, uint32_t rx, uint32_t tx,
                       uint32_t n, uint8_t *bit_out, Blk128 blks_out[MAX_N]) {
  uint32_t key[8] = {key128.w[0], key128.w[1], key128.w[2], key128.w[3], 0u, 0u, 0u, 0u};
  uint32_t words[32], b, j;
  uint32_t n1 = (DOM_LAAND_H << 16) | ((tx & 0xffu) << 8) | (rx & 0xffu);
  if (n < 2u || n > MAX_N) {
    *bit_out = 0u;
    for (j = 0u; j < MAX_N; j++) blks_out[j] = blk_zero();
    return;
  }
  for (b = 0u; b < 2u; b++) cc_block(key, b, t_idx, n1, 0u, words + 16u * b);
  for (j = 0u; j < n; j++) {
    blks_out[j].w[0] = words[4u * j + 0u]; blks_out[j].w[1] = words[4u * j + 1u];
    blks_out[j].w[2] = words[4u * j + 2u]; blks_out[j].w[3] = words[4u * j + 3u];
  }
  for (j = n; j < MAX_N; j++) blks_out[j] = blk_zero();
  *bit_out = (uint8_t)(words[20] & 1u);
}

typedef struct {
  uint32_t n, nbits;
  uint8_t *val[MAX_N];
  Blk128 *M[MAX_N][MAX_N], *K[MAX_N][MAX_N];
} ABitPool;

static void abit_pool_free(ABitPool *p) {
  uint32_t i, j;
  for (i = 0u; i < MAX_N; i++) {
    free(p->val[i]); p->val[i] = NULL;
    for (j = 0u; j < MAX_N; j++) {
      free(p->M[i][j]); p->M[i][j] = NULL;
      free(p->K[i][j]); p->K[i][j] = NULL;
    }
  }
}

static int abit_pool_alloc(ABitPool *p, uint32_t n, uint32_t nbits) {
  uint32_t i, j;
  memset(p, 0, sizeof *p);
  p->n = n; p->nbits = nbits;
  for (i = 0u; i < n; i++) {
    p->val[i] = (uint8_t *)calloc(nbits, 1u);
    if (!p->val[i]) { abit_pool_free(p); return 0; }
    for (j = 0u; j < n; j++) {
      if (i == j) continue;
      p->M[i][j] = (Blk128 *)malloc((size_t)nbits * sizeof(Blk128));
      p->K[i][j] = (Blk128 *)malloc((size_t)nbits * sizeof(Blk128));
      if (!p->M[i][j] || !p->K[i][j]) { abit_pool_free(p); return 0; }
    }
  }
  return 1;
}

static void abit_pool_get(AShare *s, const ABitPool *p, uint32_t idx) {
  uint32_t i, j;
  memset(s, 0, sizeof *s);
  for (i = 0u; i < p->n; i++) {
    s->val[i] = p->val[i][idx];
    for (j = 0u; j < p->n; j++) {
      if (i == j) continue;
      s->M[i][j] = p->M[i][j][idx]; s->K[i][j] = p->K[i][j][idx];
    }
  }
}

static int wrk_fpre_real(FPre *fp, uint32_t n, uint32_t n_in, uint32_t n_and,
                         uint64_t seed, FPreFault fault) {
  uint32_t B, L, ell, m, nwords;
  uint64_t L64, ell64, m64;
  ABitPool pool;
  uint32_t *x_packed[MAX_N], *T0 = NULL, *T1 = NULL, *U = NULL, *Q = NULL;
  Blk128 *t_rows = NULL, *q_rows = NULL, *chi_vec = NULL;
  Blk128 X_owner[MAX_N][MAX_N];
  uint32_t i, j, k, r, w, t, chi_seed[8], la_seed[8], perm_seed[8];
  uint64_t rng = seed ? seed : 0x517cc1b727220a95ULL;
  Prg prg[MAX_N];

  memset(fp, 0, sizeof *fp); memset(x_packed, 0, sizeof x_packed); memset(X_owner, 0, sizeof X_owner);
  if (n < 2u || n > MAX_N) return 0;
  B = bucket_size_40(n_and);
  L64 = (uint64_t)B * (uint64_t)n_and;
  ell64 = (uint64_t)n_in + (uint64_t)n_and + 3ULL * L64;
  m64 = ((ell64 + (uint64_t)KOS_PAD_BITS + 127ULL) / 128ULL) * 128ULL;
  if (L64 > (uint64_t)UINT32_MAX || ell64 > (uint64_t)UINT32_MAX ||
      m64 > (uint64_t)UINT32_MAX || m64 < ell64) return 0;
  L = (uint32_t)L64; ell = (uint32_t)ell64; m = (uint32_t)m64; nwords = m / 32u;
  fp->n = n; fp->n_in = n_in; fp->n_and = n_and;
  for (i = 0u; i < n; i++) {
    uint32_t ps[8];
    for (k = 0u; k < 8u; k++) ps[k] = (uint32_t)xorshift64(&rng);
    prg_init(&prg[i], ps, DOM_PRG);
    fp->delta[i] = prg_blk(&prg[i]);
  }
  if (!abit_pool_alloc(&pool, n, ell)) return 0;
  for (i = 0u; i < n; i++) {
    x_packed[i] = (uint32_t *)malloc((size_t)nwords * sizeof(uint32_t));
    if (!x_packed[i]) goto fail;
    for (w = 0u; w < nwords; w++) x_packed[i][w] = prg_u32(&prg[i]);
    for (k = 0u; k < ell; k++) pool.val[i][k] = (uint8_t)((x_packed[i][k >> 5] >> (k & 31u)) & 1u);
  }
  T0 = (uint32_t *)malloc((size_t)128u * nwords * sizeof(uint32_t));
  T1 = (uint32_t *)malloc((size_t)128u * nwords * sizeof(uint32_t));
  U  = (uint32_t *)malloc((size_t)128u * nwords * sizeof(uint32_t));
  Q  = (uint32_t *)malloc((size_t)128u * nwords * sizeof(uint32_t));
  t_rows = (Blk128 *)malloc((size_t)m * sizeof(Blk128));
  q_rows = (Blk128 *)malloc((size_t)m * sizeof(Blk128));
  chi_vec = (Blk128 *)malloc((size_t)m * sizeof(Blk128));
  if (!T0 || !T1 || !U || !Q || !t_rows || !q_rows || !chi_vec) goto fail;

  memset(chi_seed, 0, sizeof chi_seed);
  for (i = 0u; i < n; i++) for (k = 0u; k < 4u; k++) chi_seed[k] ^= prg_u32(&prg[i]);
  {
    uint32_t out[16], blk_i = 0u;
    for (k = 0u; k < m; k += 4u) {
      uint32_t qi;
      cc_block(chi_seed, blk_i++, DOM_KOS_CHI, 0u, 0u, out);
      for (qi = 0u; qi < 4u && (k + qi) < m; qi++) {
        chi_vec[k + qi].w[0] = out[4u * qi + 0u]; chi_vec[k + qi].w[1] = out[4u * qi + 1u];
        chi_vec[k + qi].w[2] = out[4u * qi + 2u]; chi_vec[k + qi].w[3] = out[4u * qi + 3u];
      }
    }
  }

  for (i = 0u; i < n; i++) {
    uint32_t ref_j = (i == 0u) ? 1u : 0u;
    Blk128 X_h = blk_zero();
    for (k = 0u; k < m; k++) {
      uint8_t xb = (uint8_t)((x_packed[i][k >> 5] >> (k & 31u)) & 1u);
      blk_mac_to(&X_h, &X_h, xb, &chi_vec[k]);
    }
    for (j = 0u; j < n; j++) {
      Blk128 T_chk = blk_zero(), Q_chk = blk_zero(), X_sent, prod, rhs;
      uint32_t r_bad = 128u;
      if (i == j) continue;
      if (fault == FPRE_FAULT_KOS_COL && i == 1u && j == 0u) {
        for (r = 0u; r < 128u; r++) {
          if (((fp->delta[0].w[r >> 5] >> (r & 31u)) & 1u) != 0u) { r_bad = r; break; }
        }
        if (r_bad == 128u) goto fail;
      }
      for (r = 0u; r < 128u; r++) {
        Blk128 k0, k1;
        uint8_t dr = (uint8_t)((fp->delta[j].w[r >> 5] >> (r & 31u)) & 1u);
        k0.w[0] = (uint32_t)xorshift64(&rng); k0.w[1] = (uint32_t)xorshift64(&rng);
        k0.w[2] = (uint32_t)xorshift64(&rng); k0.w[3] = (uint32_t)xorshift64(&rng);
        k1.w[0] = (uint32_t)xorshift64(&rng); k1.w[1] = (uint32_t)xorshift64(&rng);
        k1.w[2] = (uint32_t)xorshift64(&rng); k1.w[3] = (uint32_t)xorshift64(&rng);
        kos_expand_col(k0, r, (i << 8) | j, nwords, T0 + (size_t)r * nwords);
        kos_expand_col(k1, r, (i << 8) | j, nwords, T1 + (size_t)r * nwords);
        kos_expand_col(dr ? k1 : k0, r, (i << 8) | j, nwords, Q + (size_t)r * nwords);
        for (w = 0u; w < nwords; w++) {
          uint32_t xv = x_packed[i][w];
          if (fault == FPRE_FAULT_KOS_COL && i == 1u && j == 0u && r == r_bad && w == 0u) xv ^= 1u;
          if (fault == FPRE_FAULT_KOS_CROSS && i == 1u && j == 2u && w == 0u) xv ^= 1u;
          U[(size_t)r * nwords + w] = T0[(size_t)r * nwords + w] ^ T1[(size_t)r * nwords + w] ^ xv;
        }
        if (dr) for (w = 0u; w < nwords; w++) Q[(size_t)r * nwords + w] ^= U[(size_t)r * nwords + w];
      }
      transpose_m_x_128(T0, m, t_rows);
      transpose_m_x_128(Q, m, q_rows);
      for (k = 0u; k < m; k++) {
        prod = gfmul128(t_rows[k], chi_vec[k]); blk_xor_to(&T_chk, &T_chk, &prod);
        prod = gfmul128(q_rows[k], chi_vec[k]); blk_xor_to(&Q_chk, &Q_chk, &prod);
      }
      /* For FPRE_FAULT_KOS_CROSS, P_1 sends a pair-consistent X_{1,2} to P_2
         so P_2's local check passes and the cross-party X check below catches it. */
      X_sent = (fault == FPRE_FAULT_KOS_CROSS && i == 1u && j == 2u) ? blk_xor(X_h, chi_vec[0]) : X_h;
      X_owner[i][j] = X_sent;
      prod = gfmul128(X_sent, fp->delta[j]); blk_xor_to(&rhs, &T_chk, &prod);
      if (!blk_eq(Q_chk, rhs)) goto fail;
      memcpy(pool.M[i][j], t_rows, (size_t)ell * sizeof(Blk128));
      memcpy(pool.K[i][j], q_rows, (size_t)ell * sizeof(Blk128));
    }
    for (j = 0u; j < n; j++) {
      if (j == i) continue;
      if (!blk_eq(X_owner[i][j], X_owner[i][ref_j])) goto fail;
    }
  }
  free(T0); T0 = NULL; free(T1); T1 = NULL; free(U); U = NULL; free(Q); Q = NULL;
  free(t_rows); t_rows = NULL; free(q_rows); q_rows = NULL; free(chi_vec); chi_vec = NULL;
  for (i = 0u; i < n; i++) { free(x_packed[i]); x_packed[i] = NULL; }

  fp->in_masks = (AShare *)malloc((size_t)(n_in ? n_in : 1u) * sizeof(AShare));
  fp->and_masks = (AShare *)malloc((size_t)(n_and ? n_and : 1u) * sizeof(AShare));
  fp->triples = (ATriple *)malloc((size_t)(n_and ? n_and : 1u) * sizeof(ATriple));
  if (!fp->in_masks || !fp->and_masks || !fp->triples) goto fail;
  for (k = 0u; k < n_in; k++) abit_pool_get(&fp->in_masks[k], &pool, k);
  for (k = 0u; k < n_and; k++) abit_pool_get(&fp->and_masks[k], &pool, n_in + k);

  /* HaAND + LaAND + Bucketing */
  {
    uint32_t base = n_in + n_and, *perm;
    Blk128 *U_all = (Blk128 *)calloc((size_t)n * n * (L ? L : 1u), sizeof(Blk128));
    Blk128 U_hat[MAX_N][MAX_N];
    if (!U_all) goto fail;
    for (t = 0u; t < L; t++) {
      uint32_t ix = base + 3u * t, iy = ix + 1u, ir = ix + 2u;
      uint8_t xv[MAX_N], yv[MAX_N], zv[MAX_N];
      Blk128 Phi[MAX_N][MAX_N], U_t[MAX_N][MAX_N];
      for (i = 0u; i < n; i++) {
        xv[i] = pool.val[i][ix]; yv[i] = pool.val[i][iy];
        zv[i] = (uint8_t)(xv[i] & yv[i]);
        for (j = 0u; j < n; j++) {
          if (i == j) {
            Blk128 acc = blk_sel(yv[i], fp->delta[i]);
            for (k = 0u; k < n; k++) if (k != i) acc = blk_xor(acc, pool.K[k][i][iy]);
            Phi[i][i] = acc;
          } else Phi[i][j] = pool.M[i][j][iy];
          U_t[i][j] = blk_sel(xv[i], Phi[i][j]);
        }
      }
      for (k = 0u; k < n; k++) {
        for (i = 0u; i < n; i++) {
          uint8_t s_bit, sp_bit, u_bit, m_bit, t_bit;
          Blk128 S[MAX_N], Sp[MAX_N], W[MAX_N], Mpad[MAX_N], kd, tb;
          if (i == k) continue;
          laand_hash(pool.K[i][k][ix], t, i, k, n, &s_bit, S);
          blk_xor_to(&kd, &pool.K[i][k][ix], &fp->delta[k]);
          laand_hash(kd, t, i, k, n, &sp_bit, Sp);
          u_bit = (uint8_t)(s_bit ^ sp_bit ^ yv[k]);
          for (j = 0u; j < n; j++) {
            blk_xor_to(&W[j], &S[j], &Sp[j]);
            blk_xor_to(&W[j], &W[j], &Phi[k][j]);
          }
          laand_hash(pool.M[i][k][ix], t, i, k, n, &m_bit, Mpad);
          t_bit = (uint8_t)(m_bit ^ (xv[i] ? u_bit : 0u));
          zv[i] ^= t_bit; zv[k] ^= s_bit;
          for (j = 0u; j < n; j++) {
            blk_mac_to(&tb, &Mpad[j], xv[i], &W[j]);
            blk_xor_to(&U_t[i][j], &U_t[i][j], &tb);
            blk_xor_to(&U_t[k][j], &U_t[k][j], &S[j]);
          }
        }
      }
      if (fault == FPRE_FAULT_LAAND_BAD && t == 0u) zv[1] ^= 1u;
      for (i = 0u; i < n; i++) {
        uint8_t di = (uint8_t)(zv[i] ^ pool.val[i][ir]);
        pool.val[i][ir] = zv[i];
        if (di) for (j = 0u; j < n; j++) if (j != i) pool.K[i][j][ir] = blk_xor(pool.K[i][j][ir], fp->delta[j]);
      }
      for (i = 0u; i < n; i++) {
        for (j = 0u; j < n; j++) {
          Blk128 psi;
          if (i == j) {
            psi = blk_sel(zv[i], fp->delta[i]);
            for (k = 0u; k < n; k++) if (k != i) psi = blk_xor(psi, pool.K[k][i][ir]);
          } else psi = pool.M[i][j][ir];
          U_all[((size_t)t * n + i) * n + j] = blk_xor(U_t[i][j], psi);
        }
      }
    }
    memset(la_seed, 0, sizeof la_seed); memset(perm_seed, 0, sizeof perm_seed);
    for (i = 0u; i < n; i++) {
      for (k = 0u; k < 4u; k++) la_seed[k] ^= prg_u32(&prg[i]);
      for (k = 0u; k < 4u; k++) perm_seed[k] ^= prg_u32(&prg[i]);
    }
    memset(U_hat, 0, sizeof U_hat);
    {
      uint32_t out[16], blk_i = 0u;
      for (t = 0u; t < L; t++) {
        Blk128 chi_t;
        if ((t & 3u) == 0u) cc_block(la_seed, blk_i++, DOM_LAAND_CHI, 0u, 0u, out);
        chi_t.w[0] = out[4u * (t & 3u)]; chi_t.w[1] = out[4u * (t & 3u) + 1u];
        chi_t.w[2] = out[4u * (t & 3u) + 2u]; chi_t.w[3] = out[4u * (t & 3u) + 3u];
        for (i = 0u; i < n; i++) for (j = 0u; j < n; j++) {
          Blk128 prod = gfmul128(chi_t, U_all[((size_t)t * n + i) * n + j]);
          blk_xor_to(&U_hat[i][j], &U_hat[i][j], &prod);
        }
      }
    }
    free(U_all);
    for (j = 0u; j < n; j++) {
      Blk128 sum = blk_zero();
      for (i = 0u; i < n; i++) sum = blk_xor(sum, U_hat[i][j]);
      if (!blk_eq(sum, blk_zero())) goto fail;
    }

    perm = (uint32_t *)malloc((size_t)(L ? L : 1u) * sizeof(uint32_t));
    if (!perm) goto fail;
    for (t = 0u; t < L; t++) perm[t] = t;
    {
      Prg p_prg;
      prg_init(&p_prg, perm_seed, DOM_PERM);
      for (t = L; t > 1u; t--) {
        uint32_t idx = prg_u32(&p_prg) % t, tmp = perm[t - 1u];
        perm[t - 1u] = perm[idx]; perm[idx] = tmp;
      }
    }
    {
      uint32_t n_open = n_and * (B - 1u), g, bm;
      uint8_t *open_bits = (uint8_t *)malloc((size_t)(n_open ? n_open : 1u));
      CcHash tx_h[MAX_N][MAX_N], rx_h[MAX_N][MAX_N];
      if (!open_bits) { free(perm); goto fail; }
      for (i = 0u; i < n; i++) for (j = 0u; j < n; j++) if (i != j) {
        cchash_init(&tx_h[i][j], DOM_MAC_HASH, i, j);
        cchash_init(&rx_h[i][j], DOM_MAC_HASH, i, j);
      }
      for (g = 0u; g < n_and; g++) {
        uint32_t iy0 = base + 3u * perm[g * B] + 1u;
        for (bm = 1u; bm < B; bm++) {
          uint32_t iym = base + 3u * perm[g * B + bm] + 1u;
          uint8_t d_pub = 0u;
          for (i = 0u; i < n; i++) {
            uint8_t di = (uint8_t)(pool.val[i][iy0] ^ pool.val[i][iym]);
            uint8_t ds = (fault == FPRE_FAULT_BUCKET_MAC && g == 0u && bm == 1u && i == 1u) ? (uint8_t)(di ^ 1u) : di;
            d_pub ^= ds;
            for (j = 0u; j < n; j++) if (i != j) {
              Blk128 mt, kt, me;
              blk_xor_to(&mt, &pool.M[i][j][iy0], &pool.M[i][j][iym]);
              cchash_absorb_blk(&tx_h[i][j], mt);
              blk_xor_to(&kt, &pool.K[i][j][iy0], &pool.K[i][j][iym]);
              blk_mac_to(&me, &kt, ds, &fp->delta[j]);
              cchash_absorb_blk(&rx_h[i][j], me);
            }
          }
          open_bits[g * (B - 1u) + (bm - 1u)] = d_pub;
        }
      }
      for (i = 0u; i < n; i++) for (j = 0u; j < n; j++) if (i != j) {
        uint8_t dt[32], dr[32];
        cchash_final(&tx_h[i][j], dt); cchash_final(&rx_h[i][j], dr);
        if (memcmp(dt, dr, 32u) != 0) { free(open_bits); free(perm); goto fail; }
      }
      for (g = 0u; g < n_and; g++) {
        AShare xm, zm, tmp;
        uint32_t t0 = perm[g * B];
        abit_pool_get(&fp->triples[g].a, &pool, base + 3u * t0);
        abit_pool_get(&fp->triples[g].b, &pool, base + 3u * t0 + 1u);
        abit_pool_get(&fp->triples[g].c, &pool, base + 3u * t0 + 2u);
        for (bm = 1u; bm < B; bm++) {
          uint32_t tm = perm[g * B + bm];
          abit_pool_get(&xm, &pool, base + 3u * tm);
          abit_pool_get(&zm, &pool, base + 3u * tm + 2u);
          ashare_xor(&tmp, &fp->triples[g].a, &xm, n); fp->triples[g].a = tmp;
          ashare_xor(&tmp, &fp->triples[g].c, &zm, n); fp->triples[g].c = tmp;
          if (open_bits[g * (B - 1u) + (bm - 1u)]) {
            ashare_xor(&tmp, &fp->triples[g].c, &xm, n); fp->triples[g].c = tmp;
          }
        }
      }
      free(open_bits);
    }
    free(perm);
  }
  abit_pool_free(&pool);
  return 1;

fail:
  free(T0); free(T1); free(U); free(Q); free(t_rows); free(q_rows); free(chi_vec);
  for (i = 0u; i < n; i++) free(x_packed[i]);
  abit_pool_free(&pool); fpre_free(fp);
  return 0;
}

/* =========================================================================
   6. Stage A WRK online execution (with optional Wasm batch emission hook)
   ========================================================================= */

typedef enum {
  FAULT_NONE = 0,
  FAULT_GARBLED_ROW_BIT = 1,
  FAULT_GARBLED_ROW_LABEL = 2,
  FAULT_OUTPUT_MAC = 3,
  FAULT_INPUT_MAC = 4,
  FAULT_R1_BEAVER_MAC = 5,
  FAULT_OUTPUT_LABEL = 6,
  FAULT_R5_ECHO = 7
} OnlineFault;

typedef struct {
  FILE *fin;
  FILE *fwant;
  uint32_t stride;    /* 1 = every AND gate, >1 = sample every stride gates */
  uint32_t max_gates; /* 0 = unlimited */
  int emit_io_macs;
  uint64_t rows;
} BatchSink;

static void emit_blk_args(FILE *f, Blk128 b) {
  fprintf(f, " %u %u %u %u", b.w[0], b.w[1], b.w[2], b.w[3]);
}

static void emit_garble_call(BatchSink *bs, uint32_t n, Blk128 la, Blk128 lb,
                             uint32_t gid, uint32_t uv, uint32_t garbler, uint32_t ctag,
                             uint8_t rbit, Blk128 m0, const Blk128 T[MAX_N],
                             uint8_t ebit, Blk128 em0, const Blk128 eT[MAX_N]) {
  uint32_t j;
  if (n <= 3u) {
    fprintf(bs->fin, "garbleRow3W");
    emit_blk_args(bs->fin, la); emit_blk_args(bs->fin, lb);
    fprintf(bs->fin, " %u %u %u %u %u %u", gid, uv, garbler, n, ctag, (unsigned)rbit);
    emit_blk_args(bs->fin, m0);
    emit_blk_args(bs->fin, T[1]);
    emit_blk_args(bs->fin, n > 2u ? T[2] : blk_zero());
    fprintf(bs->fin, " out:14\n");
    fprintf(bs->fwant, "0 0 %u", (unsigned)ebit);
    emit_blk_args(bs->fwant, em0);
    emit_blk_args(bs->fwant, eT[1]);
    emit_blk_args(bs->fwant, n > 2u ? eT[2] : blk_zero());
    fprintf(bs->fwant, "\n");
  } else {
    fprintf(bs->fin, "garbleRow5W");
    emit_blk_args(bs->fin, la); emit_blk_args(bs->fin, lb);
    fprintf(bs->fin, " %u %u %u %u %u %u", gid, uv, garbler, n, ctag, (unsigned)rbit);
    emit_blk_args(bs->fin, m0);
    for (j = 1u; j < 5u; j++) emit_blk_args(bs->fin, j < n ? T[j] : blk_zero());
    fprintf(bs->fin, " out:22\n");
    fprintf(bs->fwant, "0 0 %u", (unsigned)ebit);
    emit_blk_args(bs->fwant, em0);
    for (j = 1u; j < 5u; j++) emit_blk_args(bs->fwant, j < n ? eT[j] : blk_zero());
    fprintf(bs->fwant, "\n");
  }
  bs->rows++;
}

static void emit_eval_call(BatchSink *bs, uint32_t n, Blk128 la, Blk128 lb,
                           uint32_t gid, uint32_t uv, uint32_t garbler, uint32_t ctag,
                           uint8_t ebit, Blk128 em0, const Blk128 eT[MAX_N],
                           Blk128 ki0, Blk128 d0, int expect_ok,
                           uint8_t rbit, const Blk128 decT[MAX_N]) {
  uint32_t j;
  if (n <= 3u) {
    fprintf(bs->fin, "evalRow3W");
    emit_blk_args(bs->fin, la); emit_blk_args(bs->fin, lb);
    fprintf(bs->fin, " %u %u %u %u %u %u", gid, uv, garbler, n, ctag, (unsigned)ebit);
    emit_blk_args(bs->fin, em0);
    emit_blk_args(bs->fin, eT[1]);
    emit_blk_args(bs->fin, n > 2u ? eT[2] : blk_zero());
    emit_blk_args(bs->fin, ki0); emit_blk_args(bs->fin, d0);
    fprintf(bs->fin, " out:11\n");
    if (expect_ok) {
      fprintf(bs->fwant, "0 0 1 %u", (unsigned)rbit);
      emit_blk_args(bs->fwant, decT[1]);
      emit_blk_args(bs->fwant, n > 2u ? decT[2] : blk_zero());
      fprintf(bs->fwant, "\n");
    } else {
      fprintf(bs->fwant, "0 1 1 0 0 0 0 0 0 0 0 0\n");
    }
  } else {
    fprintf(bs->fin, "evalRow5W");
    emit_blk_args(bs->fin, la); emit_blk_args(bs->fin, lb);
    fprintf(bs->fin, " %u %u %u %u %u %u", gid, uv, garbler, n, ctag, (unsigned)ebit);
    emit_blk_args(bs->fin, em0);
    for (j = 1u; j < 5u; j++) emit_blk_args(bs->fin, j < n ? eT[j] : blk_zero());
    emit_blk_args(bs->fin, ki0); emit_blk_args(bs->fin, d0);
    fprintf(bs->fin, " out:19\n");
    if (expect_ok) {
      fprintf(bs->fwant, "0 0 1 %u", (unsigned)rbit);
      for (j = 1u; j < 5u; j++) emit_blk_args(bs->fwant, j < n ? decT[j] : blk_zero());
      fprintf(bs->fwant, "\n");
    } else {
      fprintf(bs->fwant, "0 1 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0\n");
    }
  }
  bs->rows++;
}

static void emit_mac_call(BatchSink *bs, uint8_t bit, Blk128 mac, Blk128 key,
                          Blk128 delta, int expect_ok) {
  fprintf(bs->fin, "macCheckW %u", (unsigned)(bit & 1u));
  emit_blk_args(bs->fin, mac); emit_blk_args(bs->fin, key); emit_blk_args(bs->fin, delta);
  fprintf(bs->fin, " out:2\n");
  fprintf(bs->fwant, "0 0 %d\n", expect_ok ? 1 : 0);
  bs->rows++;
}

static int wrk_run_online(const Circuit *c, const FPre *fp, const uint8_t *in_bits,
                          uint8_t *out_bits_out, OnlineFault fault, uint64_t seed,
                          BatchSink *bs) {
  uint32_t n = fp->n, ctag = (uint32_t)(c->hash & 0xffffffffu);
  uint64_t rng = seed ? seed : 0xd1b54a32d192ed03ULL;
  uint32_t i, j, k, g, w, and_i, emitted_gates = 0u;
  size_t row_bytes = 1u + 16u * n;
  Prg prg[MAX_N];
  AShare *lambda = NULL, *r_tbl = NULL;
  Blk128 *L0[MAX_N], *Leval[MAX_N];
  uint8_t *r2_data[MAX_N], *zhat_eval = NULL, *zhat_in = NULL, *zhat_view = NULL, *lam_owner = NULL;
  uint8_t *zhat_out[MAX_N], *out_party[MAX_N];

  memset(L0, 0, sizeof L0); memset(Leval, 0, sizeof Leval);
  memset(r2_data, 0, sizeof r2_data); memset(zhat_out, 0, sizeof zhat_out);
  memset(out_party, 0, sizeof out_party);
  if (n < 2u || n > MAX_N || (uint64_t)c->n_and > (uint64_t)UINT32_MAX / 4ULL) return 0;

  for (i = 0u; i < n; i++) {
    uint32_t ps[8];
    for (k = 0u; k < 8u; k++) ps[k] = (uint32_t)xorshift64(&rng);
    prg_init(&prg[i], ps, DOM_PRG + 10u + i);
  }
  lambda = (AShare *)malloc((size_t)(c->n_wires ? c->n_wires : 1u) * sizeof(AShare));
  r_tbl = (AShare *)malloc((size_t)(c->n_and ? 4u * c->n_and : 1u) * sizeof(AShare));
  zhat_eval = (uint8_t *)calloc(c->n_wires ? c->n_wires : 1u, 1u);
  zhat_in = (uint8_t *)calloc(c->n_in ? c->n_in : 1u, 1u);
  zhat_view = (uint8_t *)calloc(c->n_in ? c->n_in : 1u, 1u);
  lam_owner = (uint8_t *)calloc(c->n_in ? c->n_in : 1u, 1u);
  if (!lambda || !r_tbl || !zhat_eval || !zhat_in || !zhat_view || !lam_owner) goto abort_clean;
  for (i = 1u; i < n; i++) {
    L0[i] = (Blk128 *)malloc((size_t)c->n_wires * sizeof(Blk128));
    Leval[i] = (Blk128 *)malloc((size_t)c->n_wires * sizeof(Blk128));
    r2_data[i] = (uint8_t *)calloc((size_t)(c->n_and ? 4u * c->n_and : 1u) * row_bytes, 1u);
    if (!L0[i] || !Leval[i] || !r2_data[i]) goto abort_clean;
  }
  for (i = 0u; i < n; i++) {
    zhat_out[i] = (uint8_t *)calloc(c->n_out, 1u);
    out_party[i] = (uint8_t *)calloc(c->n_out, 1u);
    if (!zhat_out[i] || !out_party[i]) goto abort_clean;
  }

  for (w = 0u; w < c->n_in; w++) lambda[w] = fp->in_masks[w];
  for (g = 0u, and_i = 0u; g < c->n_gates; g++) {
    const Gate *gt = &c->gates[g];
    if (gt->op == OP_AND) lambda[gt->out] = fp->and_masks[and_i++];
    else if (gt->op == OP_XOR) ashare_xor(&lambda[gt->out], &lambda[gt->in0], &lambda[gt->in1], n);
    else lambda[gt->out] = lambda[gt->in0];
  }

  /* R1: Beaver opening of (d_g, e_g) with ChaCha20 MAC-batch hash. */
  for (i = 0u; i < n; i++) {
    for (j = 0u; j < n; j++) {
      CcHash ht, hr;
      uint8_t dt[32], dr[32];
      if (i == j) continue;
      cchash_init(&ht, DOM_MAC_HASH, i, j);
      cchash_init(&hr, DOM_MAC_HASH, i, j);
      for (g = 0u, and_i = 0u; g < c->n_gates; g++) {
        const Gate *gt = &c->gates[g];
        uint8_t di, ei, ds;
        Blk128 md, me, kd, ke, mde, mee;
        if (gt->op != OP_AND) continue;
        di = (uint8_t)(lambda[gt->in0].val[i] ^ fp->triples[and_i].a.val[i]);
        ei = (uint8_t)(lambda[gt->in1].val[i] ^ fp->triples[and_i].b.val[i]);
        ds = (fault == FAULT_R1_BEAVER_MAC && i == 1u && j == 0u && and_i == 0u) ? (uint8_t)(di ^ 1u) : di;
        blk_xor_to(&md, &lambda[gt->in0].M[i][j], &fp->triples[and_i].a.M[i][j]);
        blk_xor_to(&me, &lambda[gt->in1].M[i][j], &fp->triples[and_i].b.M[i][j]);
        cchash_absorb_blk(&ht, md); cchash_absorb_blk(&ht, me);
        blk_xor_to(&kd, &lambda[gt->in0].K[i][j], &fp->triples[and_i].a.K[i][j]);
        blk_xor_to(&ke, &lambda[gt->in1].K[i][j], &fp->triples[and_i].b.K[i][j]);
        blk_mac_to(&mde, &kd, ds, &fp->delta[j]);
        blk_mac_to(&mee, &ke, ei, &fp->delta[j]);
        cchash_absorb_blk(&hr, mde); cchash_absorb_blk(&hr, mee);
        and_i++;
      }
      cchash_final(&ht, dt); cchash_final(&hr, dr);
      if (memcmp(dt, dr, 32u) != 0) goto abort_clean;
    }
  }
  for (g = 0u, and_i = 0u; g < c->n_gates; g++) {
    const Gate *gt = &c->gates[g];
    uint8_t dv = 0u, ev = 0u;
    AShare lab, tmp;
    if (gt->op != OP_AND) continue;
    for (i = 0u; i < n; i++) {
      dv ^= (uint8_t)(lambda[gt->in0].val[i] ^ fp->triples[and_i].a.val[i]);
      ev ^= (uint8_t)(lambda[gt->in1].val[i] ^ fp->triples[and_i].b.val[i]);
    }
    lab = fp->triples[and_i].c;
    if (dv) { ashare_xor(&tmp, &lab, &fp->triples[and_i].b, n); lab = tmp; }
    if (ev) { ashare_xor(&tmp, &lab, &fp->triples[and_i].a, n); lab = tmp; }
    ashare_xor_const(&lab, (uint8_t)(dv & ev), fp->delta, n);
    ashare_xor(&r_tbl[4u * and_i + 0u], &lab, &lambda[gt->out], n);
    ashare_xor(&r_tbl[4u * and_i + 1u], &r_tbl[4u * and_i + 0u], &lambda[gt->in0], n);
    ashare_xor(&r_tbl[4u * and_i + 2u], &r_tbl[4u * and_i + 0u], &lambda[gt->in1], n);
    ashare_xor(&r_tbl[4u * and_i + 3u], &r_tbl[4u * and_i + 1u], &lambda[gt->in1], n);
    ashare_xor_const(&r_tbl[4u * and_i + 3u], 1u, fp->delta, n);
    and_i++;
  }

  /* R2: Garbling by P_1..P_{n-1}. */
  for (i = 1u; i < n; i++) {
    for (w = 0u; w < c->n_in; w++) L0[i][w] = prg_blk(&prg[i]);
    emitted_gates = 0u;
    for (g = 0u, and_i = 0u; g < c->n_gates; g++) {
      const Gate *gt = &c->gates[g];
      if (gt->op == OP_XOR) L0[i][gt->out] = blk_xor(L0[i][gt->in0], L0[i][gt->in1]);
      else if (gt->op == OP_INV) L0[i][gt->out] = blk_xor(L0[i][gt->in0], fp->delta[i]);
      else {
        uint32_t uv;
        int want_emit = (bs != NULL && (and_i % bs->stride == 0u) &&
                         (bs->max_gates == 0u || emitted_gates < bs->max_gates));
        if (want_emit) emitted_gates++;
        L0[i][gt->out] = prg_blk(&prg[i]);
        for (uv = 0u; uv < 4u; uv++) {
          const AShare *rs = &r_tbl[4u * and_i + uv];
          Blk128 la, lb, pad[MAX_N], Traw[MAX_N], Tenc[MAX_N], em0;
          uint8_t bpad, ebit;
          uint8_t *dst = r2_data[i] + (size_t)(4u * and_i + uv) * row_bytes;
          memset(Traw, 0, sizeof Traw); memset(Tenc, 0, sizeof Tenc);
          blk_mac_to(&la, &L0[i][gt->in0], (uint8_t)((uv >> 1) & 1u), &fp->delta[i]);
          blk_mac_to(&lb, &L0[i][gt->in1], (uint8_t)(uv & 1u), &fp->delta[i]);
          wrk_hash_row(la, lb, g, uv, i, n, ctag, &bpad, pad);
          ebit = (uint8_t)((rs->val[i] & 1u) ^ bpad);
          blk_xor_to(&em0, &rs->M[i][0], &pad[0]);
          dst[0] = ebit; blk_store_le(dst + 1u, em0);
          for (j = 1u; j < n; j++) {
            Blk128 tv;
            if (j == i) {
              blk_mac_to(&tv, &L0[i][gt->out], rs->val[i], &fp->delta[i]);
              for (k = 0u; k < n; k++) if (k != i) blk_xor_to(&tv, &tv, &rs->K[k][i]);
            } else tv = rs->M[i][j];
            Traw[j] = tv; blk_xor_to(&Tenc[j], &tv, &pad[j]);
            blk_store_le(dst + 1u + 16u * j, Tenc[j]);
          }
          if (want_emit) {
            emit_garble_call(bs, n, la, lb, g, uv, i, ctag, rs->val[i], rs->M[i][0], Traw, ebit, em0, Tenc);
          }
        }
        and_i++;
      }
    }
    if (fault == FAULT_GARBLED_ROW_BIT && i == 1u && c->n_and > 0u) {
      uint32_t uv;
      for (uv = 0u; uv < 4u; uv++) r2_data[i][uv * row_bytes] ^= 1u;
    }
    if (fault == FAULT_GARBLED_ROW_LABEL && i == 1u && c->n_and > 0u) {
      uint32_t uv;
      for (uv = 0u; uv < 4u; uv++) r2_data[i][uv * row_bytes + 17u] ^= 1u;
    }
  }

  /* R3: Input mask unmasking + MAC checks. */
  for (w = 0u; w < c->n_in; w++) {
    uint32_t owner = w % n;
    uint8_t acc = lambda[w].val[owner];
    for (i = 0u; i < n; i++) {
      Blk128 mv, mexp;
      if (i == owner) continue;
      mv = lambda[w].M[i][owner];
      if (fault == FAULT_INPUT_MAC && w == 0u && i == 1u) mv.w[0] ^= 1u;
      blk_mac_to(&mexp, &lambda[w].K[i][owner], lambda[w].val[i], &fp->delta[owner]);
      if (bs != NULL && bs->emit_io_macs) {
        emit_mac_call(bs, lambda[w].val[i], mv, lambda[w].K[i][owner], fp->delta[owner], blk_eq(mv, mexp));
      }
      if (!blk_eq(mv, mexp)) goto abort_clean;
      acc ^= lambda[w].val[i];
    }
    lam_owner[w] = acc;
  }

  /* R4 + R5: Broadcast zhat + echo hash + active input labels. */
  for (w = 0u; w < c->n_in; w++) zhat_in[w] = (uint8_t)((in_bits[w] & 1u) ^ lam_owner[w]);
  {
    CcHash e0; uint8_t d0[32];
    cchash_init(&e0, DOM_ECHO_HASH, ctag, 0u);
    cchash_absorb_bytes(&e0, zhat_in, c->n_in);
    cchash_final(&e0, d0);
    for (i = 1u; i < n; i++) {
      CcHash ei; uint8_t di[32];
      memcpy(zhat_view, zhat_in, c->n_in);
      if (fault == FAULT_R5_ECHO && i == 1u && c->n_in > 0u) zhat_view[0] ^= 1u;
      cchash_init(&ei, DOM_ECHO_HASH, ctag, 0u);
      cchash_absorb_bytes(&ei, zhat_view, c->n_in);
      cchash_final(&ei, di);
      if (memcmp(d0, di, 32u) != 0) goto abort_clean;
      for (w = 0u; w < c->n_in; w++) blk_mac_to(&Leval[i][w], &L0[i][w], zhat_view[w], &fp->delta[i]);
    }
  }

  /* Local evaluation by P_0. */
  memcpy(zhat_eval, zhat_in, c->n_in);
  emitted_gates = 0u;
  for (g = 0u, and_i = 0u; g < c->n_gates; g++) {
    const Gate *gt = &c->gates[g];
    if (gt->op == OP_XOR) {
      zhat_eval[gt->out] = (uint8_t)(zhat_eval[gt->in0] ^ zhat_eval[gt->in1]);
      for (j = 1u; j < n; j++) Leval[j][gt->out] = blk_xor(Leval[j][gt->in0], Leval[j][gt->in1]);
    } else if (gt->op == OP_INV) {
      zhat_eval[gt->out] = (uint8_t)(zhat_eval[gt->in0] ^ 1u);
      for (j = 1u; j < n; j++) Leval[j][gt->out] = Leval[j][gt->in0];
    } else {
      uint32_t uv = ((uint32_t)(zhat_eval[gt->in0] & 1u) << 1) | (uint32_t)(zhat_eval[gt->in1] & 1u);
      const AShare *rs = &r_tbl[4u * and_i + uv];
      uint8_t z_acc = rs->val[0];
      Blk128 L_acc[MAX_N];
      int want_emit = (bs != NULL && (and_i % bs->stride == 0u) &&
                       (bs->max_gates == 0u || emitted_gates < bs->max_gates));
      if (want_emit) emitted_gates++;
      for (j = 1u; j < n; j++) L_acc[j] = rs->M[0][j];
      for (i = 1u; i < n; i++) {
        const uint8_t *src = r2_data[i] + (size_t)(4u * and_i + uv) * row_bytes;
        uint8_t bpad, ri, ebit = src[0];
        Blk128 pad[MAX_N], em0 = blk_load_le(src + 1u), eT[MAX_N], decT[MAX_N], mac_rx, mac_exp;
        memset(eT, 0, sizeof eT); memset(decT, 0, sizeof decT);
        wrk_hash_row(Leval[i][gt->in0], Leval[i][gt->in1], g, uv, i, n, ctag, &bpad, pad);
        ri = (uint8_t)((ebit ^ bpad) & 1u);
        blk_xor_to(&mac_rx, &em0, &pad[0]);
        blk_mac_to(&mac_exp, &rs->K[i][0], ri, &fp->delta[0]);
        for (j = 1u; j < n; j++) {
          eT[j] = blk_load_le(src + 1u + 16u * j);
          blk_xor_to(&decT[j], &eT[j], &pad[j]);
        }
        if (want_emit) {
          emit_eval_call(bs, n, Leval[i][gt->in0], Leval[i][gt->in1], g, uv, i, ctag,
                         ebit, em0, eT, rs->K[i][0], fp->delta[0], blk_eq(mac_rx, mac_exp), ri, decT);
        }
        if (!blk_eq(mac_rx, mac_exp)) goto abort_clean;
        z_acc ^= ri;
        for (j = 1u; j < n; j++) L_acc[j] = blk_xor(L_acc[j], decT[j]);
      }
      zhat_eval[gt->out] = z_acc;
      for (j = 1u; j < n; j++) Leval[j][gt->out] = L_acc[j];
      and_i++;
    }
  }

  /* R6: P_0 sends authenticated output labels to each garbler. */
  {
    uint32_t out_base = c->n_wires - c->n_out;
    memcpy(zhat_out[0], zhat_eval + out_base, c->n_out);
    for (j = 1u; j < n; j++) {
      for (w = 0u; w < c->n_out; w++) {
        uint8_t zh = zhat_eval[out_base + w] & 1u;
        Blk128 lbl = Leval[j][out_base + w], exp;
        blk_mac_to(&exp, &L0[j][out_base + w], zh, &fp->delta[j]);
        if (fault == FAULT_OUTPUT_LABEL && j == 1u && w == 0u) lbl.w[0] ^= 1u;
        if (bs != NULL && bs->emit_io_macs) {
          emit_mac_call(bs, zh, lbl, L0[j][out_base + w], fp->delta[j], blk_eq(lbl, exp));
        }
        if (!blk_eq(lbl, exp)) goto abort_clean;
        zhat_out[j][w] = zh;
      }
    }
  }

  /* R7: All parties open output wire masks and verify MACs. */
  {
    uint32_t out_base = c->n_wires - c->n_out;
    for (j = 0u; j < n; j++) {
      for (w = 0u; w < c->n_out; w++) {
        uint8_t lam = lambda[out_base + w].val[j];
        for (i = 0u; i < n; i++) {
          Blk128 mv, mexp;
          if (i == j) continue;
          mv = lambda[out_base + w].M[i][j];
          if (fault == FAULT_OUTPUT_MAC && i == 1u && j == 0u && w == 0u) mv.w[0] ^= 1u;
          blk_mac_to(&mexp, &lambda[out_base + w].K[i][j], lambda[out_base + w].val[i], &fp->delta[j]);
          if (bs != NULL && bs->emit_io_macs) {
            emit_mac_call(bs, lambda[out_base + w].val[i], mv, lambda[out_base + w].K[i][j], fp->delta[j], blk_eq(mv, mexp));
          }
          if (!blk_eq(mv, mexp)) goto abort_clean;
          lam ^= lambda[out_base + w].val[i];
        }
        out_party[j][w] = (uint8_t)(zhat_out[j][w] ^ lam);
      }
    }
    for (j = 1u; j < n; j++) if (memcmp(out_party[0], out_party[j], c->n_out) != 0) goto abort_clean;
    memcpy(out_bits_out, out_party[0], c->n_out);
  }

  for (i = 0u; i < n; i++) { free(L0[i]); free(Leval[i]); free(r2_data[i]); free(zhat_out[i]); free(out_party[i]); }
  free(lambda); free(r_tbl); free(zhat_eval); free(zhat_in); free(zhat_view); free(lam_owner);
  return 1;

abort_clean:
  for (i = 0u; i < n; i++) { free(L0[i]); free(Leval[i]); free(r2_data[i]); free(zhat_out[i]); free(out_party[i]); }
  free(lambda); free(r_tbl); free(zhat_eval); free(zhat_in); free(zhat_view); free(lam_owner);
  return 0;
}

/* =========================================================================
   7. Subcommand 1: oracle (Stage A + Stage B + cheating/honest twins)
   ========================================================================= */

static int run_selftest(void) {
  static const uint32_t KR[8] = {0x03020100u, 0x07060504u, 0x0b0a0908u, 0x0f0e0d0cu,
                                 0x13121110u, 0x17161514u, 0x1b1a1918u, 0x1f1e1d1cu};
  static const uint32_t WR[16] = {0xe4e7f110u, 0x15593bd1u, 0x1fdd0f50u, 0xc47120a3u,
                                  0xc7f4d1c7u, 0x0368c033u, 0x9aaa2204u, 0x4e6cd4c3u,
                                  0x466482d2u, 0x09aa9f07u, 0x05d7c214u, 0xa2028bd9u,
                                  0xd19c12b5u, 0xb94e16deu, 0xe883d0cbu, 0x4e3c50a2u};
  uint32_t out[16], i;
  uint64_t rng = 0x123456789abcdef0ULL;
  Blk128 x127 = {{0u, 0u, 0u, 0x80000000u}}, x1 = {{2u, 0u, 0u, 0u}}, poly = {{0x87u, 0u, 0u, 0u}};
  cc_block(KR, 1u, 0x09000000u, 0x4a000000u, 0u, out);
  if (memcmp(out, WR, sizeof WR) != 0) return 0;
  if (!blk_eq(gfmul128(x127, x1), poly) || !blk_eq(gfmul128_ref(x127, x1), poly)) return 0;
  for (i = 0u; i < 1000u; i++) {
    Blk128 a, b, c, p1, p2;
    a.w[0] = (uint32_t)xorshift64(&rng); a.w[1] = (uint32_t)xorshift64(&rng);
    a.w[2] = (uint32_t)xorshift64(&rng); a.w[3] = (uint32_t)xorshift64(&rng);
    b.w[0] = (uint32_t)xorshift64(&rng); b.w[1] = (uint32_t)xorshift64(&rng);
    b.w[2] = (uint32_t)xorshift64(&rng); b.w[3] = (uint32_t)xorshift64(&rng);
    c.w[0] = (uint32_t)xorshift64(&rng); c.w[1] = (uint32_t)xorshift64(&rng);
    c.w[2] = (uint32_t)xorshift64(&rng); c.w[3] = (uint32_t)xorshift64(&rng);
    p1 = gfmul128(a, b); p2 = gfmul128_ref(a, b);
    if (!blk_eq(p1, p2) || !blk_eq(p1, gfmul128(b, a))) return 0;
    if (!blk_eq(gfmul128(a, blk_xor(b, c)), blk_xor(p1, gfmul128(a, c)))) return 0;
  }
  return 1;
}

static int cmd_oracle(const char *circ_dir) {
  static const char *const CNAMES[4] = {"fa1", "tally", "quote-leg", "quote"};
  static const uint32_t NS[3] = {2u, 3u, 5u};
  static const OnlineFault FA[7] = {FAULT_GARBLED_ROW_BIT, FAULT_GARBLED_ROW_LABEL,
                                    FAULT_OUTPUT_MAC, FAULT_INPUT_MAC,
                                    FAULT_R1_BEAVER_MAC, FAULT_OUTPUT_LABEL,
                                    FAULT_R5_ECHO};
  static const FPreFault FB[4] = {FPRE_FAULT_KOS_COL, FPRE_FAULT_KOS_CROSS,
                                  FPRE_FAULT_LAAND_BAD, FPRE_FAULT_BUCKET_MAC};
  Circuit circs[4];
  uint32_t ci, ni, tr, w, a_ok = 0u, a_cheat = 0u, b_ok = 0u, b_cheat = 0u;
  uint64_t rng = 0xa0761d6478bd642fULL;
  uint8_t *in_b = NULL, *want = NULL, *got = NULL, *sc = NULL;
  int rc = 1;

  memset(circs, 0, sizeof circs);
  if (!run_selftest()) { fprintf(stderr, "FAIL wrk selftest\n"); return 1; }
  for (ci = 0u; ci < 4u; ci++) {
    char path[512];
    int pn = (ci == 0u) ? snprintf(path, sizeof path, "test/t4/fa1.bristol")
                        : snprintf(path, sizeof path, "%s/%s.bristol", circ_dir, CNAMES[ci]);
    if (pn < 0 || (size_t)pn >= sizeof path) {
      fprintf(stderr, "FAIL path too long for %s\n", CNAMES[ci]);
      goto done;
    }
    if (!parse_bristol_file(path, &circs[ci])) {
      fprintf(stderr, "FAIL parse %s\n", path);
      goto done;
    }
  }
  if (circs[0].n_in != 3u || circs[0].n_out != 2u) {
    fprintf(stderr, "FAIL fa1 arity (%u, %u)\n", circs[0].n_in, circs[0].n_out);
    goto done;
  }

  for (ci = 0u; ci < 4u; ci++) {
    const Circuit *c = &circs[ci];
    uint32_t trials_a = (ci == 0u) ? 8u : 2u;
    uint32_t trials_b = (ci == 0u) ? 8u : 1u;
    in_b = (uint8_t *)calloc(c->n_in ? c->n_in : 1u, 1u);
    want = (uint8_t *)calloc(c->n_out ? c->n_out : 1u, 1u);
    got = (uint8_t *)calloc(c->n_out ? c->n_out : 1u, 1u);
    sc = (uint8_t *)calloc(c->n_wires ? c->n_wires : 1u, 1u);
    if (!in_b || !want || !got || !sc) { fprintf(stderr, "FAIL alloc %s\n", CNAMES[ci]); goto done; }

    for (ni = 0u; ni < 3u; ni++) {
      uint32_t n = NS[ni];
      for (tr = 0u; tr < trials_a; tr++) {
        FPre fp;
        memset(&fp, 0, sizeof fp);
        if (ci == 0u) { in_b[0] = (uint8_t)(tr & 1u); in_b[1] = (uint8_t)((tr >> 1) & 1u); in_b[2] = (uint8_t)((tr >> 2) & 1u); }
        else for (w = 0u; w < c->n_in; w++) in_b[w] = (uint8_t)(xorshift64(&rng) & 1u);
        eval_bristol(c, in_b, want, sc);
        if (!fpre_dealer(&fp, n, c->n_in, c->n_and, xorshift64(&rng)) ||
            !wrk_run_online(c, &fp, in_b, got, FAULT_NONE, xorshift64(&rng), NULL) ||
            memcmp(want, got, c->n_out) != 0) {
          fprintf(stderr, "FAIL stageA %s n=%u tr=%u\n", CNAMES[ci], n, tr);
          fpre_free(&fp); goto done;
        }
        fpre_free(&fp); a_ok++;
      }
      /* Stage B: real KOS15 + LaAND + Bucketing on fa1/tally (n=2,3,5) and
         quote-leg/quote (n=2,3; quote n=5 covered in Stage A + Wasm batch
         dealer F_pre and quote-leg n=5 in Stage A so tcc gate stays fast). */
      if (ci < 2u || n <= 3u) {
        for (tr = 0u; tr < trials_b; tr++) {
          FPre fp;
          memset(&fp, 0, sizeof fp);
          if (ci == 0u) { in_b[0] = (uint8_t)(tr & 1u); in_b[1] = (uint8_t)((tr >> 1) & 1u); in_b[2] = (uint8_t)((tr >> 2) & 1u); }
          else for (w = 0u; w < c->n_in; w++) in_b[w] = (uint8_t)(xorshift64(&rng) & 1u);
          eval_bristol(c, in_b, want, sc);
          if (!wrk_fpre_real(&fp, n, c->n_in, c->n_and, xorshift64(&rng), FPRE_FAULT_NONE) ||
              !wrk_run_online(c, &fp, in_b, got, FAULT_NONE, xorshift64(&rng), NULL) ||
              memcmp(want, got, c->n_out) != 0) {
            fprintf(stderr, "FAIL stageB %s n=%u tr=%u\n", CNAMES[ci], n, tr);
            fpre_free(&fp); goto done;
          }
          fpre_free(&fp); b_ok++;
        }
      }
    }

    if (ci < 2u) {
      for (w = 0u; w < c->n_in; w++) in_b[w] = (uint8_t)(xorshift64(&rng) & 1u);
      eval_bristol(c, in_b, want, sc);
      for (tr = 0u; tr < 7u; tr++) {
        FPre fp1, fp2; uint64_t fs = 0x1111ULL + tr * 131ULL, os = 0x2222ULL + tr * 137ULL;
        memset(&fp1, 0, sizeof fp1); memset(&fp2, 0, sizeof fp2);
        if (!fpre_dealer(&fp1, 3u, c->n_in, c->n_and, fs) ||
            !fpre_dealer(&fp2, 3u, c->n_in, c->n_and, fs) ||
            wrk_run_online(c, &fp1, in_b, got, FA[tr], os, NULL) != 0 ||
            wrk_run_online(c, &fp2, in_b, got, FAULT_NONE, os, NULL) != 1 ||
            memcmp(want, got, c->n_out) != 0) {
          fprintf(stderr, "FAIL cheatA %s case=%u\n", CNAMES[ci], tr);
          fpre_free(&fp1); fpre_free(&fp2); goto done;
        }
        fpre_free(&fp1); fpre_free(&fp2); a_cheat++;
      }
      for (tr = 0u; tr < 4u; tr++) {
        FPre fp1, fp2; uint64_t fs = 0x5555ULL + tr * 149ULL;
        memset(&fp1, 0, sizeof fp1); memset(&fp2, 0, sizeof fp2);
        if (wrk_fpre_real(&fp1, 3u, c->n_in, c->n_and, fs, FB[tr]) != 0 ||
            wrk_fpre_real(&fp2, 3u, c->n_in, c->n_and, fs, FPRE_FAULT_NONE) != 1) {
          fprintf(stderr, "FAIL cheatB %s case=%u\n", CNAMES[ci], tr);
          fpre_free(&fp1); fpre_free(&fp2); goto done;
        }
        fpre_free(&fp1); fpre_free(&fp2); b_cheat++;
      }
    }
    free(in_b); in_b = NULL; free(want); want = NULL; free(got); got = NULL; free(sc); sc = NULL;
  }
  printf("wrk oracle: selftest ok, stageA %u/%u (%u cheat), stageB %u/%u (%u cheat)\n",
         a_ok, a_ok, a_cheat, b_ok, b_ok, b_cheat);
  rc = 0;

done:
  free(in_b); free(want); free(got); free(sc);
  for (ci = 0u; ci < 4u; ci++) c_free(&circs[ci]);
  return rc;
}

/* =========================================================================
   8. Subcommand 2: gen-batch (pontoond Wasm differential parity batch)
   ========================================================================= */

/* Real Schnorr fixture words (domain/domain.lang fxKey1..3, fxMpK1..3, natFe 77). */
static const char *const FX_OUT77 =
  "1879047785 331518413 2049837325 360297670 459047909 4167117528 4196031915 277301083";
static const char *const FX_OUT77_PLUS_R =
  "1610612330 1470400353 4092033438 1034788110 2631785538 2964418702 3679190485 1089181134";
static const char *const FX_K1 =
  "1,0,0,0,0,0,0,0,2,0,0,0,0,0,0,0";
static const char *const FX_K2 =
  "1837617107,3552708801,377953448,3648525993,1746408837,2609185883,773003778,50742503,"
  "1511563972,4282302330,3813904327,1755751497,2997787658,3884212118,235568274,367883148";
static const char *const FX_K3 =
  "420850672,4073936278,364439161,2467682375,2981543189,4093784764,3312183871,124370842,"
  "3657310817,3455188797,194796375,832463796,2366137461,1431296892,3762852905,716675518";
static const char *const FX_S1 =
  "1,0,0,0,0,0,0,0,2,0,0,0,0,0,0,0,"
  "1973503057,315050273,411156669,2938512441,2847562632,347118107,125161856,591378209,"
  "2501291559,3471042478,2600616884,1017844,2363452142,1420757729,589228804,639931968,"
  "2293936937,1208304117,55521662,549590115,1127961881,628205295,1858641226,75846137";
static const char *const FX_S1_BAD =
  "1,0,0,0,0,0,0,0,2,0,0,0,0,0,0,0,"
  "1973503057,315050273,411156669,2938512441,2847562632,347118107,125161856,591378209,"
  "2501291559,3471042478,2600616884,1017844,2363452142,1420757729,589228804,639931968,"
  "2293936936,1208304117,55521662,549590115,1127961881,628205295,1858641226,75846137";
static const char *const FX_S2 =
  "1837617107,3552708801,377953448,3648525993,1746408837,2609185883,773003778,50742503,"
  "1511563972,4282302330,3813904327,1755751497,2997787658,3884212118,235568274,367883148,"
  "877729675,2931400137,675325802,670062603,3225749198,2548436791,4151329824,116007101,"
  "3164188047,2724390280,1427938459,895450777,2874611645,3993755682,3367970991,397344100,"
  "339538228,3424794510,1317923498,3863598211,2691613261,3259329435,3024243838,346990627";
static const char *const FX_S3 =
  "420850672,4073936278,364439161,2467682375,2981543189,4093784764,3312183871,124370842,"
  "3657310817,3455188797,194796375,832463796,2366137461,1431296892,3762852905,716675518,"
  "202667590,1878033799,190209277,4254193605,1388506388,1243426238,3538581370,629199797,"
  "1122522880,3489430538,3668978437,3554934269,154561181,4177273873,3332388150,299352257,"
  "1856269006,1825197683,141311290,1396452785,1114850907,4040520734,3198949142,587173585";

static int cmd_gen_batch(const char *circ_dir, const char *in_path, const char *want_path) {
  BatchSink bs;
  uint64_t rng = 0xfeedface12345678ULL;
  uint32_t i, j, tr, w;
  Circuit c_fa1, c_tally, c_quote;
  uint8_t *in_b = NULL, *out_b = NULL;
  char path[512];
  int pn, rc = 1;

  memset(&c_fa1, 0, sizeof c_fa1);
  memset(&c_tally, 0, sizeof c_tally);
  memset(&c_quote, 0, sizeof c_quote);
  bs.fin = fopen(in_path, "wb");
  bs.fwant = fopen(want_path, "wb");
  bs.stride = 1u; bs.max_gates = 0u; bs.emit_io_macs = 0; bs.rows = 0u;
  if (!bs.fin || !bs.fwant) { fprintf(stderr, "FAIL open batch files\n"); goto done; }

  /* 1. 32 gfMulW vectors */
  for (i = 0u; i < 32u; i++) {
    Blk128 a, b, p;
    if (i == 0u) { a.w[0]=0u; a.w[1]=0u; a.w[2]=0u; a.w[3]=0x80000000u; b.w[0]=2u; b.w[1]=0u; b.w[2]=0u; b.w[3]=0u; }
    else if (i == 1u) { a = blk_zero(); b.w[0]=0xffffffffu; b.w[1]=1u; b.w[2]=2u; b.w[3]=3u; }
    else if (i == 2u) { a.w[0]=1u; a.w[1]=0u; a.w[2]=0u; a.w[3]=0u; b.w[0]=0xdeadbeefu; b.w[1]=0xcafebabeu; b.w[2]=0x12345678u; b.w[3]=0x9abcdef0u; }
    else {
      for (j = 0u; j < 4u; j++) { a.w[j] = (uint32_t)xorshift64(&rng); b.w[j] = (uint32_t)xorshift64(&rng); }
    }
    p = gfmul128(a, b);
    fprintf(bs.fin, "gfMulW"); emit_blk_args(bs.fin, a); emit_blk_args(bs.fin, b); fprintf(bs.fin, " out:5\n");
    fprintf(bs.fwant, "0 0"); emit_blk_args(bs.fwant, p); fprintf(bs.fwant, "\n");
    bs.rows++;
  }

  /* 2. 17 macCheckW (8 accept, 8 bad-mac reject, 1 non-binary bit reject) + 8 ccHashStepW + 16 kosCheckAccW/kosVerifyW */
  for (i = 0u; i < 16u; i++) {
    uint8_t bit = (uint8_t)(i & 1u);
    Blk128 k, d, m;
    for (j = 0u; j < 4u; j++) { k.w[j] = (uint32_t)xorshift64(&rng); d.w[j] = (uint32_t)xorshift64(&rng); }
    blk_mac_to(&m, &k, bit, &d);
    if (i >= 8u) m.w[i & 3u] ^= (1u << (i & 7u));
    emit_mac_call(&bs, bit, m, k, d, i < 8u);
  }
  {
    Blk128 k = {{1u, 2u, 3u, 4u}}, d = {{5u, 6u, 7u, 8u}};
    fprintf(bs.fin, "macCheckW 2"); emit_blk_args(bs.fin, k); emit_blk_args(bs.fin, k); emit_blk_args(bs.fin, d);
    fprintf(bs.fin, " out:2\n");
    fprintf(bs.fwant, "0 0 0\n"); bs.rows++;
  }
  for (i = 0u; i < 8u; i++) {
    CcHash st; Blk128 ha, hb, m, oa, ob;
    for (j = 0u; j < 4u; j++) {
      ha.w[j] = (uint32_t)xorshift64(&rng); hb.w[j] = (uint32_t)xorshift64(&rng);
      m.w[j] = (uint32_t)xorshift64(&rng);
      st.h[j] = ha.w[j]; st.h[4u + j] = hb.w[j];
    }
    st.count = 0u; st.dom = 0u; st.a_id = 0u; st.b_id = 0u;
    cchash_absorb_blk(&st, m);
    for (j = 0u; j < 4u; j++) { oa.w[j] = st.h[j]; ob.w[j] = st.h[4u + j]; }
    fprintf(bs.fin, "ccHashStepW"); emit_blk_args(bs.fin, ha); emit_blk_args(bs.fin, hb); emit_blk_args(bs.fin, m); fprintf(bs.fin, " out:9\n");
    fprintf(bs.fwant, "0 0"); emit_blk_args(bs.fwant, oa); emit_blk_args(bs.fwant, ob); fprintf(bs.fwant, "\n");
    bs.rows++;
  }
  for (i = 0u; i < 16u; i++) {
    Blk128 acc, v, chi, x, d, tchk, qchk, nxt, prod;
    for (j = 0u; j < 4u; j++) {
      acc.w[j] = (uint32_t)xorshift64(&rng); v.w[j] = (uint32_t)xorshift64(&rng);
      chi.w[j] = (uint32_t)xorshift64(&rng); x.w[j] = (uint32_t)xorshift64(&rng);
      d.w[j] = (uint32_t)xorshift64(&rng); tchk.w[j] = (uint32_t)xorshift64(&rng);
    }
    prod = gfmul128(v, chi); blk_xor_to(&nxt, &acc, &prod);
    fprintf(bs.fin, "kosCheckAccW"); emit_blk_args(bs.fin, acc); emit_blk_args(bs.fin, v); emit_blk_args(bs.fin, chi); fprintf(bs.fin, " out:5\n");
    fprintf(bs.fwant, "0 0"); emit_blk_args(bs.fwant, nxt); fprintf(bs.fwant, "\n");
    bs.rows++;
    prod = gfmul128(x, d); blk_xor_to(&qchk, &tchk, &prod);
    if (i >= 8u) qchk.w[0] ^= 1u;
    fprintf(bs.fin, "kosVerifyW"); emit_blk_args(bs.fin, qchk); emit_blk_args(bs.fin, tchk); emit_blk_args(bs.fin, x); emit_blk_args(bs.fin, d); fprintf(bs.fin, " out:2\n");
    fprintf(bs.fwant, "0 0 %d\n", i < 8u ? 1 : 0);
    bs.rows++;
  }

  /* 2b. hashRow3W (n=2,3 + 2 bad-range rejects), hashRow5W (n=4,5 + 2 bad-range rejects),
         plus garbleRow3W/5W unused-slot zeroing & bad-range rejects */
  for (i = 0u; i < 4u; i++) {
    uint32_t n = (i < 2u) ? 2u : 3u;
    uint32_t garbler = (i & 1u) ? (n - 1u) : 1u;
    uint32_t row = i & 3u, gid = 100u + i, ctag = 0x12345678u + i;
    uint8_t bpad;
    Blk128 la, lb, pad[MAX_N];
    for (j = 0u; j < 4u; j++) { la.w[j] = (uint32_t)xorshift64(&rng); lb.w[j] = (uint32_t)xorshift64(&rng); }
    wrk_hash_row(la, lb, gid, row, garbler, n, ctag, &bpad, pad);
    fprintf(bs.fin, "hashRow3W"); emit_blk_args(bs.fin, la); emit_blk_args(bs.fin, lb);
    fprintf(bs.fin, " %u %u %u %u %u out:14\n", gid, row, garbler, n, ctag);
    fprintf(bs.fwant, "0 0 %u", (unsigned)bpad);
    emit_blk_args(bs.fwant, pad[0]); emit_blk_args(bs.fwant, pad[1]); emit_blk_args(bs.fwant, pad[2]);
    fprintf(bs.fwant, "\n"); bs.rows++;
  }
  for (i = 0u; i < 4u; i++) {
    uint32_t n = (i < 2u) ? 4u : 5u;
    uint32_t garbler = (i & 1u) ? (n - 1u) : 1u;
    uint32_t row = i & 3u, gid = 200u + i, ctag = 0x23456789u + i;
    uint8_t bpad;
    Blk128 la, lb, pad[MAX_N];
    for (j = 0u; j < 4u; j++) { la.w[j] = (uint32_t)xorshift64(&rng); lb.w[j] = (uint32_t)xorshift64(&rng); }
    wrk_hash_row(la, lb, gid, row, garbler, n, ctag, &bpad, pad);
    fprintf(bs.fin, "hashRow5W"); emit_blk_args(bs.fin, la); emit_blk_args(bs.fin, lb);
    fprintf(bs.fin, " %u %u %u %u %u out:22\n", gid, row, garbler, n, ctag);
    fprintf(bs.fwant, "0 0 %u", (unsigned)bpad);
    for (j = 0u; j < 5u; j++) emit_blk_args(bs.fwant, pad[j]);
    fprintf(bs.fwant, "\n"); bs.rows++;
  }
  /* Bad-range rejects: hashRow3W (n=4; garbler=0), hashRow5W (n=3; row=4), garbleRow3W (rbit=2) */
  fprintf(bs.fin, "hashRow3W 1 2 3 4 5 6 7 8 10 0 1 4 99 out:14\n");
  fprintf(bs.fwant, "0 1 1 0 0 0 0 0 0 0 0 0 0 0 0\n"); bs.rows++;
  fprintf(bs.fin, "hashRow3W 1 2 3 4 5 6 7 8 10 0 0 3 99 out:14\n");
  fprintf(bs.fwant, "0 1 1 0 0 0 0 0 0 0 0 0 0 0 0\n"); bs.rows++;
  fprintf(bs.fin, "hashRow5W 1 2 3 4 5 6 7 8 10 0 1 3 99 out:22\n");
  fprintf(bs.fwant, "0 1 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0\n"); bs.rows++;
  fprintf(bs.fin, "hashRow5W 1 2 3 4 5 6 7 8 10 4 1 5 99 out:22\n");
  fprintf(bs.fwant, "0 1 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0\n"); bs.rows++;
  fprintf(bs.fin, "garbleRow3W 1 2 3 4 5 6 7 8 10 0 1 3 99 2 0 0 0 0 0 0 0 0 0 0 0 0 out:14\n");
  fprintf(bs.fwant, "0 1 1 0 0 0 0 0 0 0 0 0 0 0 0\n"); bs.rows++;
  /* Unused-slot zeroing: garbleRow3W (n=2) with non-zero t2 and garbleRow5W (n=4) with non-zero t4 */
  {
    Blk128 la = {{11u, 22u, 33u, 44u}}, lb = {{55u, 66u, 77u, 88u}};
    Blk128 m0 = {{1u, 2u, 3u, 4u}}, t1 = {{5u, 6u, 7u, 8u}}, junk = {{0xdeadbeefu, 0xcafebabeu, 0x11223344u, 0x55667788u}};
    Blk128 pad[MAX_N]; uint8_t bpad;
    wrk_hash_row(la, lb, 7u, 1u, 1u, 2u, 55u, &bpad, pad);
    fprintf(bs.fin, "garbleRow3W"); emit_blk_args(bs.fin, la); emit_blk_args(bs.fin, lb);
    fprintf(bs.fin, " 7 1 1 2 55 1"); emit_blk_args(bs.fin, m0); emit_blk_args(bs.fin, t1); emit_blk_args(bs.fin, junk);
    fprintf(bs.fin, " out:14\n");
    fprintf(bs.fwant, "0 0 %u", (unsigned)(1u ^ bpad));
    emit_blk_args(bs.fwant, blk_xor(m0, pad[0])); emit_blk_args(bs.fwant, blk_xor(t1, pad[1]));
    emit_blk_args(bs.fwant, blk_zero()); fprintf(bs.fwant, "\n"); bs.rows++;

    wrk_hash_row(la, lb, 8u, 2u, 3u, 4u, 66u, &bpad, pad);
    fprintf(bs.fin, "garbleRow5W"); emit_blk_args(bs.fin, la); emit_blk_args(bs.fin, lb);
    fprintf(bs.fin, " 8 2 3 4 66 0"); emit_blk_args(bs.fin, m0); emit_blk_args(bs.fin, t1);
    emit_blk_args(bs.fin, m0); emit_blk_args(bs.fin, t1); emit_blk_args(bs.fin, junk);
    fprintf(bs.fin, " out:22\n");
    fprintf(bs.fwant, "0 0 %u", (unsigned)bpad);
    emit_blk_args(bs.fwant, blk_xor(m0, pad[0])); emit_blk_args(bs.fwant, blk_xor(t1, pad[1]));
    emit_blk_args(bs.fwant, blk_xor(m0, pad[2])); emit_blk_args(bs.fwant, blk_xor(t1, pad[3]));
    emit_blk_args(bs.fwant, blk_zero()); fprintf(bs.fwant, "\n"); bs.rows++;
  }

  /* 3. 8 laAndSend5W + laAndRecv5W pairs (n=2, 3, 4, 5; x=0, 1; unused slots zeroed) + 4 bad-range rejects */
  for (i = 0u; i < 8u; i++) {
    static const uint32_t LNS[8] = {2u, 2u, 3u, 3u, 4u, 4u, 5u, 5u};
    uint32_t n = LNS[i];
    uint8_t xi = (uint8_t)(i & 1u), yk = (uint8_t)((i >> 1) & 1u);
    uint8_t s_bit, sp_bit, u_bit, m_bit, t_bit;
    Blk128 kix, dk, kd, mix, Phi[MAX_N], S[MAX_N], Sp[MAX_N], W[MAX_N], Mpad[MAX_N], T[MAX_N];
    memset(Phi, 0, sizeof Phi); memset(W, 0, sizeof W); memset(T, 0, sizeof T);
    for (j = 0u; j < 4u; j++) { kix.w[j] = (uint32_t)xorshift64(&rng); dk.w[j] = (uint32_t)xorshift64(&rng); }
    blk_xor_to(&kd, &kix, &dk);
    blk_mac_to(&mix, &kix, xi, &dk);
    for (j = 0u; j < 5u; j++) {
      for (w = 0u; w < 4u; w++) {
        /* Pass non-zero garbage in unused Phi[j] on odd iterations to verify zeroing. */
        Phi[j].w[w] = (j < n || (i & 1u)) ? (uint32_t)xorshift64(&rng) : 0u;
      }
    }
    laand_hash(kix, i, 0u, 1u, n, &s_bit, S);
    laand_hash(kd, i, 0u, 1u, n, &sp_bit, Sp);
    laand_hash(mix, i, 0u, 1u, n, &m_bit, Mpad);
    for (j = 0u; j < n; j++) {
      blk_xor_to(&W[j], &S[j], &Sp[j]); blk_xor_to(&W[j], &W[j], &Phi[j]);
      blk_mac_to(&T[j], &Mpad[j], xi, &W[j]);
    }
    for (j = n; j < 5u; j++) {
      W[j] = blk_zero();
      T[j] = blk_zero();
      if (!blk_eq(S[j], blk_zero()) || !blk_eq(Sp[j], blk_zero()) || !blk_eq(Mpad[j], blk_zero())) goto done;
    }
    u_bit = (uint8_t)(s_bit ^ sp_bit ^ yk);
    t_bit = (uint8_t)(m_bit ^ (xi ? u_bit : 0u));
    if ((uint8_t)(s_bit ^ t_bit) != (uint8_t)(xi & yk)) goto done;
    for (j = 0u; j < n; j++) {
      Blk128 stx, want_p;
      blk_xor_to(&stx, &S[j], &T[j]);
      want_p = blk_sel(xi, Phi[j]);
      if (!blk_eq(stx, want_p)) goto done;
    }
    fprintf(bs.fin, "laAndSend5W"); emit_blk_args(bs.fin, kix); emit_blk_args(bs.fin, dk);
    fprintf(bs.fin, " %u 0 1 %u %u", i, n, (unsigned)yk);
    for (j = 0u; j < 5u; j++) emit_blk_args(bs.fin, Phi[j]);
    fprintf(bs.fin, " out:22\n");
    fprintf(bs.fwant, "0 0 %u", (unsigned)u_bit);
    for (j = 0u; j < 5u; j++) emit_blk_args(bs.fwant, W[j]);
    fprintf(bs.fwant, "\n");
    bs.rows++;
    fprintf(bs.fin, "laAndRecv5W"); emit_blk_args(bs.fin, mix);
    fprintf(bs.fin, " %u 0 1 %u %u %u", i, n, (unsigned)xi, (unsigned)u_bit);
    for (j = 0u; j < 5u; j++) emit_blk_args(bs.fin, (j < n || (i & 1u)) ? (j < n ? W[j] : Phi[j]) : blk_zero());
    fprintf(bs.fin, " out:22\n");
    fprintf(bs.fwant, "0 0 %u", (unsigned)t_bit);
    for (j = 0u; j < 5u; j++) emit_blk_args(bs.fwant, T[j]);
    fprintf(bs.fwant, "\n");
    bs.rows++;
  }
  /* Bad-range rejects for laAndSend5W (n=1; rx==tx; yk=2) and laAndRecv5W (n=6) */
  fprintf(bs.fin, "laAndSend5W 1 2 3 4 5 6 7 8 0 0 1 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 out:22\n");
  fprintf(bs.fwant, "0 1 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0\n"); bs.rows++;
  fprintf(bs.fin, "laAndSend5W 1 2 3 4 5 6 7 8 0 1 1 3 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 out:22\n");
  fprintf(bs.fwant, "0 1 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0\n"); bs.rows++;
  fprintf(bs.fin, "laAndSend5W 1 2 3 4 5 6 7 8 0 0 1 3 2 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 out:22\n");
  fprintf(bs.fwant, "0 1 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0\n"); bs.rows++;
  fprintf(bs.fin, "laAndRecv5W 1 2 3 4 0 0 1 6 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 out:22\n");
  fprintf(bs.fwant, "0 1 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0\n"); bs.rows++;

  /* 4. Full fa1 (8/8 for n=2, 3, 4, 5) + cheating rows (n=3 and n=5 evalRow5W reject) */
  if (!parse_bristol_file("test/t4/fa1.bristol", &c_fa1)) goto done;
  if (c_fa1.n_in != 3u || c_fa1.n_out != 2u) goto done;
  {
    static const uint32_t NS[4] = {2u, 3u, 4u, 5u};
    uint8_t fa_in[3], fa_out[2];
    bs.stride = 1u; bs.max_gates = 0u; bs.emit_io_macs = 1;
    for (i = 0u; i < 4u; i++) {
      for (tr = 0u; tr < 8u; tr++) {
        FPre fp;
        memset(&fp, 0, sizeof fp);
        fa_in[0] = (uint8_t)(tr & 1u); fa_in[1] = (uint8_t)((tr >> 1) & 1u); fa_in[2] = (uint8_t)((tr >> 2) & 1u);
        if (!fpre_dealer(&fp, NS[i], c_fa1.n_in, c_fa1.n_and, xorshift64(&rng)) ||
            !wrk_run_online(&c_fa1, &fp, fa_in, fa_out, FAULT_NONE, xorshift64(&rng), &bs)) {
          fpre_free(&fp); goto done;
        }
        fpre_free(&fp);
      }
    }
    /* Cheating rows on fa1 n=3 emitted into Wasm batch (expect reject!). */
    for (tr = 0u; tr < 3u; tr++) {
      static const OnlineFault CF[3] = {FAULT_GARBLED_ROW_BIT, FAULT_OUTPUT_MAC, FAULT_INPUT_MAC};
      FPre fp;
      memset(&fp, 0, sizeof fp);
      fa_in[0] = 1u; fa_in[1] = 0u; fa_in[2] = 1u;
      if (!fpre_dealer(&fp, 3u, c_fa1.n_in, c_fa1.n_and, 0x9999ULL + tr) ||
          wrk_run_online(&c_fa1, &fp, fa_in, fa_out, CF[tr], 0x8888ULL + tr, &bs) != 0) {
        fpre_free(&fp); goto done;
      }
      fpre_free(&fp);
    }
    /* Cheating row on fa1 n=5 exercising evalRow5W badWitness rejection. */
    {
      FPre fp;
      memset(&fp, 0, sizeof fp);
      fa_in[0] = 1u; fa_in[1] = 1u; fa_in[2] = 0u;
      if (!fpre_dealer(&fp, 5u, c_fa1.n_in, c_fa1.n_and, 0x9a9aULL) ||
          wrk_run_online(&c_fa1, &fp, fa_in, fa_out, FAULT_GARBLED_ROW_BIT, 0x8b8bULL, &bs) != 0) {
        fpre_free(&fp); goto done;
      }
      fpre_free(&fp);
    }
  }
  c_free(&c_fa1);

  /* 5. Full tally (n=3 and n=5, ALL 2,128 AND gates!) + cheating rows */
  pn = snprintf(path, sizeof path, "%s/tally.bristol", circ_dir);
  if (pn < 0 || (size_t)pn >= sizeof path || !parse_bristol_file(path, &c_tally)) goto done;
  {
    static const uint32_t TNS[2] = {3u, 5u};
    in_b = (uint8_t *)calloc(c_tally.n_in ? c_tally.n_in : 1u, 1u);
    out_b = (uint8_t *)calloc(c_tally.n_out ? c_tally.n_out : 1u, 1u);
    if (!in_b || !out_b) goto done;
    for (w = 0u; w < c_tally.n_in; w++) in_b[w] = (uint8_t)(xorshift64(&rng) & 1u);
    bs.stride = 1u; bs.max_gates = 0u; bs.emit_io_macs = 0;
    for (i = 0u; i < 2u; i++) {
      FPre fp;
      memset(&fp, 0, sizeof fp);
      if (!fpre_dealer(&fp, TNS[i], c_tally.n_in, c_tally.n_and, xorshift64(&rng)) ||
          !wrk_run_online(&c_tally, &fp, in_b, out_b, FAULT_NONE, xorshift64(&rng), &bs)) {
        fpre_free(&fp); goto done;
      }
      fpre_free(&fp);
    }
    /* Tally n=3 cheating row (flipped garbled row bit -> evalRow3W rejects badWitness). */
    {
      FPre fp;
      memset(&fp, 0, sizeof fp);
      bs.stride = 1u; bs.max_gates = 1u; bs.emit_io_macs = 0;
      if (!fpre_dealer(&fp, 3u, c_tally.n_in, c_tally.n_and, 0x7777ULL) ||
          wrk_run_online(&c_tally, &fp, in_b, out_b, FAULT_GARBLED_ROW_BIT, 0x6666ULL, &bs) != 0) {
        fpre_free(&fp); goto done;
      }
      fpre_free(&fp);
    }
    free(in_b); in_b = NULL; free(out_b); out_b = NULL;
  }
  c_free(&c_tally);

  /* 6. 64 sampled quote AND gates (n=3 and n=5, stride=481 across 30,788 ANDs) */
  pn = snprintf(path, sizeof path, "%s/quote.bristol", circ_dir);
  if (pn < 0 || (size_t)pn >= sizeof path || !parse_bristol_file(path, &c_quote)) goto done;
  {
    static const uint32_t QNS[2] = {3u, 5u};
    in_b = (uint8_t *)calloc(c_quote.n_in ? c_quote.n_in : 1u, 1u);
    out_b = (uint8_t *)calloc(c_quote.n_out ? c_quote.n_out : 1u, 1u);
    if (!in_b || !out_b) goto done;
    for (w = 0u; w < c_quote.n_in; w++) in_b[w] = (uint8_t)(xorshift64(&rng) & 1u);
    bs.stride = 481u; bs.max_gates = 64u; bs.emit_io_macs = 0;
    for (i = 0u; i < 2u; i++) {
      FPre fp;
      memset(&fp, 0, sizeof fp);
      if (!fpre_dealer(&fp, QNS[i], c_quote.n_in, c_quote.n_and, xorshift64(&rng)) ||
          !wrk_run_online(&c_quote, &fp, in_b, out_b, FAULT_NONE, xorshift64(&rng), &bs)) {
        fpre_free(&fp); goto done;
      }
      fpre_free(&fp);
    }
    free(in_b); in_b = NULL; free(out_b); out_b = NULL;
  }
  c_free(&c_quote);

  /* 7. OI-36 mpcCertAllW: 10 real Schnorr certificate rows */
  /* Row 1: 3-of-3 valid -> 1 */
  fprintf(bs.fin, "mpcCertAllW 1 %s at:192:3,%s,%s,%s at:2248:3,%s,%s,%s out:2\n",
          FX_OUT77, FX_K1, FX_K2, FX_K3, FX_S1, FX_S2, FX_S3);
  fprintf(bs.fwant, "0 0 1\n"); bs.rows++;
  /* Row 2: 2-of-3 valid (passes mpcCert t=2, fails mpcCertAll unanimity) -> 0 */
  fprintf(bs.fin, "mpcCertAllW 1 %s at:192:3,%s,%s,%s at:2248:2,%s,%s out:2\n",
          FX_OUT77, FX_K1, FX_K2, FX_K3, FX_S1, FX_S2);
  fprintf(bs.fwant, "0 0 0\n"); bs.rows++;
  /* Row 3: duplicate member {k1, k1, k2} with {s1, s2} (2 distinct >= tMin, all signed) -> 1 */
  fprintf(bs.fin, "mpcCertAllW 1 %s at:192:3,%s,%s,%s at:2248:2,%s,%s out:2\n",
          FX_OUT77, FX_K1, FX_K1, FX_K2, FX_S1, FX_S2);
  fprintf(bs.fwant, "0 0 1\n"); bs.rows++;
  /* Row 4: singleton {k1} with {s1} (1 < tMin=2) -> 0 */
  fprintf(bs.fin, "mpcCertAllW 1 %s at:192:1,%s at:2248:1,%s out:2\n",
          FX_OUT77, FX_K1, FX_S1);
  fprintf(bs.fwant, "0 0 0\n"); bs.rows++;
  /* Row 5: empty {} with {} (0 < tMin=2) -> 0 */
  fprintf(bs.fin, "mpcCertAllW 1 %s at:192:0 at:2248:0 out:2\n", FX_OUT77);
  fprintf(bs.fwant, "0 0 0\n"); bs.rows++;
  /* Row 6: 3-of-3 with 1 flipped signature bit -> 0 */
  fprintf(bs.fin, "mpcCertAllW 1 %s at:192:3,%s,%s,%s at:2248:3,%s,%s,%s out:2\n",
          FX_OUT77, FX_K1, FX_K2, FX_K3, FX_S1_BAD, FX_S2, FX_S3);
  fprintf(bs.fwant, "0 0 0\n"); bs.rows++;
  /* Row 7: non-canonical output o' = FX_OUT77 + r_BN254 with valid 3-of-3 sigs -> 0 */
  fprintf(bs.fin, "mpcCertAllW 1 %s at:192:3,%s,%s,%s at:2248:3,%s,%s,%s out:2\n",
          FX_OUT77_PLUS_R, FX_K1, FX_K2, FX_K3, FX_S1, FX_S2, FX_S3);
  fprintf(bs.fwant, "0 0 0\n"); bs.rows++;
  /* Row 8: duplicate signatures {s1, s1} for 2 distinct members {k1, k2} -> 0 */
  fprintf(bs.fin, "mpcCertAllW 1 %s at:192:2,%s,%s at:2248:2,%s,%s out:2\n",
          FX_OUT77, FX_K1, FX_K2, FX_S1, FX_S1);
  fprintf(bs.fwant, "0 0 0\n"); bs.rows++;
  /* Row 9: wrong run height r=2 with valid r=1 3-of-3 sigs -> 0 */
  fprintf(bs.fin, "mpcCertAllW 2 %s at:192:3,%s,%s,%s at:2248:3,%s,%s,%s out:2\n",
          FX_OUT77, FX_K1, FX_K2, FX_K3, FX_S1, FX_S2, FX_S3);
  fprintf(bs.fwant, "0 0 0\n"); bs.rows++;
  /* Row 10: duplicate member below tMin {k1, k1} with {s1} (1 distinct < 2) -> 0 */
  fprintf(bs.fin, "mpcCertAllW 1 %s at:192:2,%s,%s at:2248:1,%s out:2\n",
          FX_OUT77, FX_K1, FX_K1, FX_S1);
  fprintf(bs.fwant, "0 0 0\n"); bs.rows++;

  /* 6. 4 seedWordsW parity vectors (S15c, RFC 8439 ChaCha20 sdExpand tag=1) */
  for (i = 0u; i < 4u; i++) {
    uint32_t sk[8], outw[16], ctr = i * 7u;
    if (i == 0u) {
      sk[0] = 0x03020100u; sk[1] = 0x07060504u; sk[2] = 0x0b0a0908u; sk[3] = 0x0f0e0d0cu;
      sk[4] = 0x13121110u; sk[5] = 0x17161514u; sk[6] = 0x1b1a1918u; sk[7] = 0x1f1e1d1cu;
    } else {
      for (j = 0u; j < 8u; j++) sk[j] = (uint32_t)xorshift64(&rng);
    }
    cc_block(sk, ctr, 1u, 0u, 0u, outw);
    fprintf(bs.fin, "seedWordsW");
    for (j = 0u; j < 8u; j++) fprintf(bs.fin, " %u", sk[j]);
    fprintf(bs.fin, " %u out:17\n", ctr);
    fprintf(bs.fwant, "0 0");
    for (j = 0u; j < 16u; j++) fprintf(bs.fwant, " %u", outw[j]);
    fputc('\n', bs.fwant);
    bs.rows++;
  }

  if (ferror(bs.fin) || ferror(bs.fwant)) goto done;
  if (fclose(bs.fin) != 0) { bs.fin = NULL; goto done; }
  bs.fin = NULL;
  if (fclose(bs.fwant) != 0) { bs.fwant = NULL; goto done; }
  bs.fwant = NULL;
  printf("wrk batch: %llu rows generated\n", (unsigned long long)bs.rows);
  rc = 0;

done:
  free(in_b); free(out_b);
  c_free(&c_fa1); c_free(&c_tally); c_free(&c_quote);
  if (bs.fin) fclose(bs.fin);
  if (bs.fwant) fclose(bs.fwant);
  return rc;
}

/* =========================================================================
   9. Subcommand 3: check-ot (verify 4-OT BN254 Chou-Orlandi Base OT)
   ========================================================================= */

static int parse_u64_line(const char *line, uint64_t *vals, size_t max_v, size_t *got) {
  const char *p = line;
  size_t n = 0u;
  while (*p != '\0') {
    uint64_t v = 0u;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (*p == '\0') break;
    if (*p < '0' || *p > '9' || n >= max_v) return 0;
    while (*p >= '0' && *p <= '9') {
      uint64_t d = (uint64_t)(*p - '0');
      if (v > (~(uint64_t)0u - d) / 10u) return 0;
      v = v * 10u + d;
      p++;
    }
    vals[n++] = v;
  }
  *got = n;
  return 1;
}

static int read_ot_line(FILE *f, char *buf, size_t cap, uint64_t *vals, size_t max_v, size_t *got) {
  if (!fgets(buf, (int)cap, f)) return 0;
  if (strchr(buf, '\n') == NULL && !feof(f)) return 0;
  return parse_u64_line(buf, vals, max_v, got);
}

static int cmd_check_ot(const char *ot_path) {
  static const uint32_t CHOICES[4] = {0u, 1u, 0u, 1u};
  static const size_t REJ_LENS[7] = {18u, 10u, 10u, 6u, 18u, 18u, 18u};
  FILE *f = fopen(ot_path, "rb");
  char line[512];
  uint64_t rk[4][8], sk[4][12], half[12], vals[24];
  size_t got = 0u, i, j, k;
  if (!f) { fprintf(stderr, "FAIL open %s\n", ot_path); return 1; }
  /* Expect:
     - 4 otRecvKeyW lines (0 0 k0..k3),
     - 4 otSendKeysW lines (0 0 k00..k03 k10..k13),
     - 1 otSendKeysW line for B = ((r+1)/2)*A (0 0 k0..k3 k1..k3 with K0 != K1),
     - 7 badWitness reject lines (2 off-curve, B=A infinity, b=0 recvKey, b=0/c=1 recvMsg, c=2 recvMsg, k=r otMul). */
  for (i = 0u; i < 4u; i++) {
    if (!read_ot_line(f, line, sizeof line, rk[i], 8u, &got) ||
        got != 6u || rk[i][0] != 0u || rk[i][1] != 0u) {
      fprintf(stderr, "FAIL ot recv key line %zu\n", i); fclose(f); return 1;
    }
    for (j = 0u; j < 4u; j++) {
      if (rk[i][2u + j] > 0xffffffffULL) { fprintf(stderr, "FAIL ot recv key range %zu\n", i); fclose(f); return 1; }
    }
  }
  for (i = 0u; i < 4u; i++) {
    if (!read_ot_line(f, line, sizeof line, sk[i], 12u, &got) ||
        got != 10u || sk[i][0] != 0u || sk[i][1] != 0u) {
      fprintf(stderr, "FAIL ot send keys line %zu\n", i); fclose(f); return 1;
    }
    for (j = 0u; j < 8u; j++) {
      if (sk[i][2u + j] > 0xffffffffULL) { fprintf(stderr, "FAIL ot send keys range %zu\n", i); fclose(f); return 1; }
    }
  }
  for (i = 0u; i < 4u; i++) {
    uint64_t *want = CHOICES[i] ? &sk[i][6] : &sk[i][2];
    uint64_t *other = CHOICES[i] ? &sk[i][2] : &sk[i][6];
    int eq_want = 1, eq_other = 1, want_zero = 1, other_zero = 1;
    for (j = 0u; j < 4u; j++) {
      if (rk[i][2u + j] != want[j]) eq_want = 0;
      if (rk[i][2u + j] != other[j]) eq_other = 0;
      if (rk[i][2u + j] != 0u) want_zero = 0;
      if (other[j] != 0u) other_zero = 0;
    }
    if (!eq_want || eq_other || want_zero || other_zero) {
      fprintf(stderr, "FAIL ot %zu key parity (eq=%d other=%d wz=%d oz=%d)\n",
              i, eq_want, eq_other, want_zero, other_zero);
      fclose(f); return 1;
    }
    for (k = 0u; k < i; k++) {
      int same = 1;
      for (j = 0u; j < 4u; j++) if (rk[i][2u + j] != rk[k][2u + j]) same = 0;
      if (same) { fprintf(stderr, "FAIL ot %zu duplicates %zu\n", i, k); fclose(f); return 1; }
    }
  }
  /* Line 9: B = ((r+1)/2)*A Chou-Orlandi y-parity regression (must give K0 != K1, both non-zero). */
  if (!read_ot_line(f, line, sizeof line, half, 12u, &got) ||
      got != 10u || half[0] != 0u || half[1] != 0u) {
    fprintf(stderr, "FAIL ot half-A line\n"); fclose(f); return 1;
  }
  {
    int eq = 1, z0 = 1, z1 = 1;
    for (j = 0u; j < 4u; j++) {
      if (half[2u + j] > 0xffffffffULL || half[6u + j] > 0xffffffffULL) {
        fprintf(stderr, "FAIL ot half-A range\n"); fclose(f); return 1;
      }
      if (half[2u + j] != half[6u + j]) eq = 0;
      if (half[2u + j] != 0u) z0 = 0;
      if (half[6u + j] != 0u) z1 = 0;
    }
    if (eq || z0 || z1) {
      fprintf(stderr, "FAIL ot half-A K0==K1 or zero (eq=%d z0=%d z1=%d)\n", eq, z0, z1);
      fclose(f); return 1;
    }
  }
  for (i = 0u; i < 7u; i++) {
    if (!read_ot_line(f, line, sizeof line, vals, 24u, &got) ||
        got != REJ_LENS[i] || vals[0] != 0u || vals[1] != 1u || vals[2] != 1u) {
      fprintf(stderr, "FAIL ot reject line %zu (got=%zu)\n", i, got); fclose(f); return 1;
    }
    for (j = 3u; j < got; j++) {
      if (vals[j] != 0u) { fprintf(stderr, "FAIL ot reject tail %zu[%zu]\n", i, j); fclose(f); return 1; }
    }
  }
  if (fgets(line, sizeof line, f) != NULL || ferror(f)) {
    fprintf(stderr, "FAIL ot trailing output\n"); fclose(f); return 1;
  }
  fclose(f);
  printf("wrk baseot: 4/4 BN254 Chou-Orlandi OTs ok, 1/1 half-A distinct, 7/7 bad inputs refused\n");
  return 0;
}

/* =========================================================================
   10. Subcommand 4: plan (S15c pontoond member plan generator)
   ========================================================================= */

typedef enum {
  PLAN_FAULT_NONE = 0,
  PLAN_FAULT_BAD_ROW = 1,
  PLAN_FAULT_BAD_OUT_MAC = 2,
  PLAN_FAULT_BAD_ECHO = 3
} PlanFault;

static int parse_u32_arg(const char *s, uint32_t *out) {
  const char *p = s;
  if (s == NULL || *s < '0' || *s > '9') return 0;
  if (!parse_u32_tok(&p, out) || *p != '\0') return 0;
  return 1;
}

static void emit_set_u32s(FILE *f, uint32_t dst, const uint32_t *v, uint32_t cnt) {
  uint32_t off = 0u, k;
  while (off < cnt) {
    uint32_t take = cnt - off;
    if (take > 32u) take = 32u;
    fprintf(f, "set %u", dst + off);
    for (k = 0u; k < take; k++) fprintf(f, " %u", v[off + k]);
    fputc('\n', f);
    off += take;
  }
}

static uint32_t pack_ashare_party(uint32_t *out, const AShare *s, uint32_t me, uint32_t n) {
  uint32_t j, pos = 0u;
  out[pos++] = (uint32_t)s->val[me];
  if (me == 0u) {
    for (j = 1u; j < n; j++) {
      out[pos++] = s->M[0][j].w[0]; out[pos++] = s->M[0][j].w[1];
      out[pos++] = s->M[0][j].w[2]; out[pos++] = s->M[0][j].w[3];
    }
    for (j = 1u; j < n; j++) {
      out[pos++] = s->K[j][0].w[0]; out[pos++] = s->K[j][0].w[1];
      out[pos++] = s->K[j][0].w[2]; out[pos++] = s->K[j][0].w[3];
    }
  } else {
    out[pos++] = s->M[me][0].w[0]; out[pos++] = s->M[me][0].w[1];
    out[pos++] = s->M[me][0].w[2]; out[pos++] = s->M[me][0].w[3];
    for (j = 1u; j < n; j++) {
      Blk128 b;
      if (j == me) {
        uint32_t k;
        b = blk_zero();
        for (k = 0u; k < n; k++) if (k != me) b = blk_xor(b, s->K[k][me]);
      } else {
        b = s->M[me][j];
      }
      out[pos++] = b.w[0]; out[pos++] = b.w[1]; out[pos++] = b.w[2]; out[pos++] = b.w[3];
    }
  }
  return pos;
}

static void emit_gate_rtbl(FILE *f, uint32_t me, uint32_t n, uint32_t sv_w,
                           uint32_t and_i, const Gate *gt, const FPre *fp, const AShare *lambda,
                           uint32_t r_zero, uint32_t r_const1, uint32_t r_dpub, uint32_t r_epub,
                           uint32_t r_de, uint32_t r_a, uint32_t r_b, uint32_t r_c,
                           uint32_t r_lab, uint32_t r_li0, uint32_t r_li1, uint32_t r_lo,
                           uint32_t r_tmp, uint32_t r_rtbl) {
  uint32_t v[36];
  pack_ashare_party(v, &fp->triples[and_i].a, me, n); emit_set_u32s(f, r_a, v, sv_w);
  pack_ashare_party(v, &fp->triples[and_i].b, me, n); emit_set_u32s(f, r_b, v, sv_w);
  pack_ashare_party(v, &fp->triples[and_i].c, me, n); emit_set_u32s(f, r_c, v, sv_w);
  pack_ashare_party(v, &lambda[gt->in0], me, n); emit_set_u32s(f, r_li0, v, sv_w);
  pack_ashare_party(v, &lambda[gt->in1], me, n); emit_set_u32s(f, r_li1, v, sv_w);
  pack_ashare_party(v, &lambda[gt->out], me, n); emit_set_u32s(f, r_lo, v, sv_w);
  fprintf(f, "pick %u %u %u %u %u\n", r_tmp, r_dpub + and_i, sv_w, r_zero, r_b);
  fprintf(f, "xor %u %u %u %u\n", r_lab, r_c, r_tmp, sv_w);
  fprintf(f, "pick %u %u %u %u %u\n", r_tmp, r_epub + and_i, sv_w, r_zero, r_a);
  fprintf(f, "xor %u %u %u %u\n", r_lab, r_lab, r_tmp, sv_w);
  fprintf(f, "idx2 %u %u %u\n", r_de, r_dpub + and_i, r_epub + and_i);
  fprintf(f, "pick %u %u %u %u %u %u %u\n", r_tmp, r_de, sv_w, r_zero, r_zero, r_zero, r_const1);
  fprintf(f, "xor %u %u %u %u\n", r_lab, r_lab, r_tmp, sv_w);
  fprintf(f, "xor %u %u %u %u\n", r_rtbl, r_lab, r_lo, sv_w);
  fprintf(f, "xor %u %u %u %u\n", r_rtbl + sv_w, r_rtbl, r_li0, sv_w);
  fprintf(f, "xor %u %u %u %u\n", r_rtbl + 2u * sv_w, r_rtbl, r_li1, sv_w);
  fprintf(f, "xor %u %u %u %u\n", r_rtbl + 3u * sv_w, r_rtbl + sv_w, r_li1, sv_w);
  fprintf(f, "xor %u %u %u %u\n", r_rtbl + 3u * sv_w, r_rtbl + 3u * sv_w, r_const1, sv_w);
}

static void emit_r1_send(FILE *f, uint32_t me, uint32_t peer, const Circuit *c, const FPre *fp,
                         const AShare *lambda, uint32_t r_zero, uint32_t r_ones8, uint32_t r_h,
                         uint32_t r_hinv, uint32_t r_r1_tx) {
  uint32_t g, and_i;
  fprintf(f, "call ccHashStepW %u 9 r:%u+8 c:0 c:%u c:%u c:%u\n",
          r_h, r_zero, (unsigned)DOM_MAC_HASH, me, peer);
  fprintf(f, "check %u 0\n", r_h);
  for (g = 0u, and_i = 0u; g < c->n_gates; g++) {
    const Gate *gt = &c->gates[g];
    Blk128 md, meb;
    if (gt->op != OP_AND) continue;
    blk_xor_to(&md, &lambda[gt->in0].M[me][peer], &fp->triples[and_i].a.M[me][peer]);
    blk_xor_to(&meb, &lambda[gt->in1].M[me][peer], &fp->triples[and_i].b.M[me][peer]);
    fprintf(f, "call ccHashStepW %u 9 r:%u+8 c:%u c:%u c:%u c:%u\n",
            r_h, r_h + 1u, md.w[0], md.w[1], md.w[2], md.w[3]);
    fprintf(f, "check %u 0\n", r_h);
    fprintf(f, "call ccHashStepW %u 9 r:%u+8 c:%u c:%u c:%u c:%u\n",
            r_h, r_h + 1u, meb.w[0], meb.w[1], meb.w[2], meb.w[3]);
    fprintf(f, "check %u 0\n", r_h);
    and_i++;
  }
  fprintf(f, "xor %u %u %u 8\n", r_hinv, r_h + 1u, r_ones8);
  fprintf(f, "call ccHashStepW %u 9 r:%u+8 c:%u c:%u c:%u c:%u\n",
          r_h, r_hinv, 2u * c->n_and, (unsigned)DOM_MAC_HASH, me, peer);
  fprintf(f, "check %u 0\n", r_h);
  fprintf(f, "copy %u r:%u 8\n", r_r1_tx + 2u * c->n_and, r_h + 1u);
  fprintf(f, "send %u 1 r:%u+%u\n", peer, r_r1_tx, 2u * c->n_and + 8u);
}

static void emit_r1_recv(FILE *f, uint32_t me, uint32_t peer, const Circuit *c, const FPre *fp,
                         const AShare *lambda, uint32_t r_zero, uint32_t r_ones8, uint32_t r_h,
                         uint32_t r_hinv, uint32_t r_blk0, uint32_t r_blk1, uint32_t r_blkt,
                         uint32_t r_r1_rx, uint32_t r_dpub, uint32_t r_epub) {
  uint32_t g, and_i, n_and = c->n_and;
  fprintf(f, "recv %u 1 %u\n", peer, 2u * n_and + 8u);
  fprintf(f, "copy %u i:0 %u\n", r_r1_rx, 2u * n_and + 8u);
  fprintf(f, "call ccHashStepW %u 9 r:%u+8 c:0 c:%u c:%u c:%u\n",
          r_h, r_zero, (unsigned)DOM_MAC_HASH, peer, me);
  fprintf(f, "check %u 0\n", r_h);
  for (g = 0u, and_i = 0u; g < c->n_gates; g++) {
    const Gate *gt = &c->gates[g];
    Blk128 kd, kd1, ke, ke1;
    if (gt->op != OP_AND) continue;
    blk_xor_to(&kd, &lambda[gt->in0].K[peer][me], &fp->triples[and_i].a.K[peer][me]);
    blk_xor_to(&kd1, &kd, &fp->delta[me]);
    blk_xor_to(&ke, &lambda[gt->in1].K[peer][me], &fp->triples[and_i].b.K[peer][me]);
    blk_xor_to(&ke1, &ke, &fp->delta[me]);
    fprintf(f, "set %u %u %u %u %u %u %u %u %u\n", r_blk0,
            kd.w[0], kd.w[1], kd.w[2], kd.w[3], kd1.w[0], kd1.w[1], kd1.w[2], kd1.w[3]);
    fprintf(f, "pick %u %u 4 %u %u\n", r_blkt, r_r1_rx + and_i, r_blk0, r_blk1);
    fprintf(f, "call ccHashStepW %u 9 r:%u+8 r:%u+4\n", r_h, r_h + 1u, r_blkt);
    fprintf(f, "check %u 0\n", r_h);
    fprintf(f, "set %u %u %u %u %u %u %u %u %u\n", r_blk0,
            ke.w[0], ke.w[1], ke.w[2], ke.w[3], ke1.w[0], ke1.w[1], ke1.w[2], ke1.w[3]);
    fprintf(f, "pick %u %u 4 %u %u\n", r_blkt, r_r1_rx + n_and + and_i, r_blk0, r_blk1);
    fprintf(f, "call ccHashStepW %u 9 r:%u+8 r:%u+4\n", r_h, r_h + 1u, r_blkt);
    fprintf(f, "check %u 0\n", r_h);
    and_i++;
  }
  fprintf(f, "xor %u %u %u 8\n", r_hinv, r_h + 1u, r_ones8);
  fprintf(f, "call ccHashStepW %u 9 r:%u+8 c:%u c:%u c:%u c:%u\n",
          r_h, r_hinv, 2u * n_and, (unsigned)DOM_MAC_HASH, peer, me);
  fprintf(f, "check %u 0\n", r_h);
  fprintf(f, "eq %u %u 8\n", r_h + 1u, r_r1_rx + 2u * n_and);
  fprintf(f, "xor %u %u %u %u\n", r_dpub, r_dpub, r_r1_rx, n_and);
  fprintf(f, "xor %u %u %u %u\n", r_epub, r_epub, r_r1_rx + n_and, n_and);
}

static void emit_r3_send(FILE *f, uint32_t me, uint32_t owner, uint32_t n, uint32_t n_in,
                         const AShare *lambda, uint32_t r_tx) {
  uint32_t w, cnt = 0u;
  for (w = 0u; w < n_in; w++) {
    if (w % n != owner) continue;
    fprintf(f, "set %u %u %u %u %u %u\n", r_tx + 5u * cnt, (unsigned)lambda[w].val[me],
            lambda[w].M[me][owner].w[0], lambda[w].M[me][owner].w[1],
            lambda[w].M[me][owner].w[2], lambda[w].M[me][owner].w[3]);
    cnt++;
  }
  if (cnt > 0u) fprintf(f, "send %u 3 r:%u+%u\n", owner, r_tx, 5u * cnt);
}

static void emit_r3_recv(FILE *f, uint32_t me, uint32_t peer, uint32_t n, uint32_t n_in,
                         const AShare *lambda, uint32_t r_zero, uint32_t r_uv, uint32_t r_delta,
                         uint32_t r_call, uint32_t r_rx, uint32_t r_lam_own) {
  uint32_t w, cnt = 0u, idx = 0u;
  for (w = 0u; w < n_in; w++) if (w % n == me) cnt++;
  if (cnt == 0u) return;
  fprintf(f, "recv %u 3 %u\n", peer, 5u * cnt);
  fprintf(f, "copy %u i:0 %u\n", r_rx, 5u * cnt);
  for (w = 0u; w < n_in; w++) {
    if (w % n != me) continue;
    fprintf(f, "idx2 %u %u %u\n", r_uv, r_rx + 5u * idx, r_zero);
    fprintf(f, "call macCheckW %u 2 r:%u r:%u+4 c:%u c:%u c:%u c:%u r:%u+4\n",
            r_call, r_rx + 5u * idx, r_rx + 5u * idx + 1u,
            lambda[w].K[peer][me].w[0], lambda[w].K[peer][me].w[1],
            lambda[w].K[peer][me].w[2], lambda[w].K[peer][me].w[3], r_delta);
    fprintf(f, "check %u 1\n", r_call + 1u);
    fprintf(f, "xor %u %u %u 1\n", r_lam_own + w, r_lam_own + w, r_rx + 5u * idx);
    idx++;
  }
}

static void emit_r4_send(FILE *f, uint32_t me, uint32_t peer, uint32_t n, uint32_t n_in,
                         PlanFault fault, uint32_t r_one, uint32_t r_tx) {
  uint32_t w, cnt = 0u;
  for (w = 0u; w < n_in; w++) if (w % n == me) cnt++;
  if (cnt == 0u) return;
  if (fault == PLAN_FAULT_BAD_ECHO && me == 0u && peer == 2u) {
    fprintf(f, "xor %u %u %u 1\n", r_tx, r_tx, r_one);
    fprintf(f, "send %u 4 r:%u+%u\n", peer, r_tx, cnt);
    fprintf(f, "xor %u %u %u 1\n", r_tx, r_tx, r_one);
    return;
  }
  fprintf(f, "send %u 4 r:%u+%u\n", peer, r_tx, cnt);
}

static void emit_r4_recv(FILE *f, uint32_t peer, uint32_t n, uint32_t n_in,
                         uint32_t r_zero, uint32_t r_uv, uint32_t r_rx, uint32_t r_zhat) {
  uint32_t w, cnt = 0u, idx = 0u;
  for (w = 0u; w < n_in; w++) if (w % n == peer) cnt++;
  if (cnt == 0u) return;
  fprintf(f, "recv %u 4 %u\n", peer, cnt);
  fprintf(f, "copy %u i:0 %u\n", r_rx, cnt);
  for (w = 0u; w < n_in; w++) {
    if (w % n != peer) continue;
    fprintf(f, "idx2 %u %u %u\n", r_uv, r_rx + idx, r_zero);
    fprintf(f, "copy %u r:%u 1\n", r_zhat + w, r_rx + idx);
    idx++;
  }
}

static void emit_r7_send(FILE *f, uint32_t me, uint32_t peer, uint32_t out_base, uint32_t n_out,
                         const AShare *lambda, PlanFault fault, uint32_t r_tx) {
  uint32_t w;
  for (w = 0u; w < n_out; w++) {
    Blk128 m = lambda[out_base + w].M[me][peer];
    if (fault == PLAN_FAULT_BAD_OUT_MAC && me == 1u && peer == 0u && w == 0u) m.w[0] ^= 1u;
    fprintf(f, "set %u %u %u %u %u %u\n", r_tx + 5u * w, (unsigned)lambda[out_base + w].val[me],
            m.w[0], m.w[1], m.w[2], m.w[3]);
  }
  fprintf(f, "send %u 7 r:%u+%u\n", peer, r_tx, 5u * n_out);
}

static void emit_r7_recv(FILE *f, uint32_t me, uint32_t peer, uint32_t out_base, uint32_t n_out,
                         const AShare *lambda, uint32_t r_zero, uint32_t r_uv, uint32_t r_delta,
                         uint32_t r_call, uint32_t r_rx, uint32_t r_out_bits) {
  uint32_t w;
  fprintf(f, "recv %u 7 %u\n", peer, 5u * n_out);
  fprintf(f, "copy %u i:0 %u\n", r_rx, 5u * n_out);
  for (w = 0u; w < n_out; w++) {
    const Blk128 *kv = &lambda[out_base + w].K[peer][me];
    fprintf(f, "idx2 %u %u %u\n", r_uv, r_rx + 5u * w, r_zero);
    fprintf(f, "call macCheckW %u 2 r:%u r:%u+4 c:%u c:%u c:%u c:%u r:%u+4\n",
            r_call, r_rx + 5u * w, r_rx + 5u * w + 1u,
            kv->w[0], kv->w[1], kv->w[2], kv->w[3], r_delta);
    fprintf(f, "check %u 1\n", r_call + 1u);
    fprintf(f, "xor %u %u %u 1\n", r_out_bits + w, r_out_bits + w, r_rx + 5u * w);
  }
}

static void emit_next_seed_blk(FILE *f, uint32_t dst, uint32_t r_seed_out,
                               uint32_t *seed_ctr, uint32_t *seed_slot) {
  if (*seed_slot == 0u) {
    fprintf(f, "call seedWordsW %u 17 s:0 s:1 s:2 s:3 s:4 s:5 s:6 s:7 c:%u\n",
            r_seed_out, (*seed_ctr)++);
    fprintf(f, "check %u 0\n", r_seed_out);
  }
  fprintf(f, "copy %u r:%u 4\n", dst, r_seed_out + 1u + 4u * (*seed_slot));
  *seed_slot = (*seed_slot + 1u) & 3u;
}

static int cmd_plan(int argc, char **argv) {
  Circuit c;
  FPre fp;
  AShare *lambda = NULL;
  uint8_t *in_bits = NULL, *out_want = NULL, *scratch = NULL;
  uint32_t n, me = 0u, in_idx = 0u, g, w, and_i, a, b, j, ctag, out_base;
  int want_only = 0, use5;
  PlanFault fault = PLAN_FAULT_NONE;
  uint64_t fpre_seed, in_rng;
  uint32_t sv_w, row_w, garble_out, eval_out, max_g, reg = 0u;
  uint32_t r_zero, r_one, r_ones8, r_delta, r_const1;
  uint32_t r_h, r_hinv, r_dig_rx, r_blk0, r_blk1, r_blkt, r_seed_out, r_call_out;
  uint32_t r_l1a, r_l1b, r_tv, r_a, r_b, r_c, r_lab, r_li0, r_li1, r_lo, r_tmp;
  uint32_t r_rtbl, r_rpick, r_gpick, r_uv, r_de, r_zacc, r_lacc, r_echo_p0, r_out_bits;
  uint32_t r_dpub, r_epub, r_r1_tx, r_r1_rx, r_zhat, r_lam_own, r_r3_tx, r_r3_rx;
  uint32_t r_r4_tx, r_r4_rx, r_r7_tx, r_r7_rx;
  uint32_t r_l0 = 0u, r_r2_tx = 0u, r_r5_tx = 0u, r_r6_rx = 0u;
  uint32_t r_r2_rx = 0u, r_leval = 0u, r_r6_tx = 0u;
  uint32_t seed_ctr = 0u, seed_slot = 0u, nblks;
  const char *garble_fn, *eval_fn;
  FILE *f = stdout;
  int rc = 1;

  memset(&c, 0, sizeof c);
  memset(&fp, 0, sizeof fp);
  if (argc < 5 || argc > 7) {
    fprintf(stderr, "usage: %s plan CIRC N I|want [IN_IDX] [none|bad-row|bad-out-mac|bad-echo]\n", argv[0]);
    return 2;
  }
  if (!parse_u32_arg(argv[3], &n) || n < 2u || n > MAX_N) {
    fprintf(stderr, "FAIL plan bad N='%s'\n", argv[3]); return 2;
  }
  if (strcmp(argv[4], "want") == 0) {
    want_only = 1;
  } else {
    if (!parse_u32_arg(argv[4], &me) || me >= n) {
      fprintf(stderr, "FAIL plan bad I='%s'\n", argv[4]); return 2;
    }
  }
  if (argc >= 6 && !parse_u32_arg(argv[5], &in_idx)) {
    fprintf(stderr, "FAIL plan bad IN_IDX='%s'\n", argv[5]); return 2;
  }
  if (argc >= 7) {
    if (strcmp(argv[6], "none") == 0) fault = PLAN_FAULT_NONE;
    else if (strcmp(argv[6], "bad-row") == 0) fault = PLAN_FAULT_BAD_ROW;
    else if (strcmp(argv[6], "bad-out-mac") == 0) fault = PLAN_FAULT_BAD_OUT_MAC;
    else if (strcmp(argv[6], "bad-echo") == 0) fault = PLAN_FAULT_BAD_ECHO;
    else { fprintf(stderr, "FAIL plan bad fault '%s'\n", argv[6]); return 2; }
  }
  if ((fault == PLAN_FAULT_BAD_ROW || fault == PLAN_FAULT_BAD_OUT_MAC) && (want_only || me != 1u)) {
    fprintf(stderr, "FAIL plan fault '%s' requires I=1\n", argv[6]); return 2;
  }
  if (fault == PLAN_FAULT_BAD_ECHO && (want_only || me != 0u || n < 3u)) {
    fprintf(stderr, "FAIL plan fault 'bad-echo' requires I=0 and N>=3\n"); return 2;
  }
  if (!parse_bristol_file(argv[2], &c) || c.n_and == 0u || c.n_out == 0u) {
    fprintf(stderr, "FAIL plan parse %s\n", argv[2]);
    goto done;
  }

  in_bits = (uint8_t *)calloc(c.n_in ? c.n_in : 1u, 1u);
  out_want = (uint8_t *)calloc(c.n_out, 1u);
  scratch = (uint8_t *)calloc(c.n_wires, 1u);
  if (!in_bits || !out_want || !scratch) { fprintf(stderr, "FAIL plan oom\n"); goto done; }
  if (c.n_in <= 8u) {
    for (w = 0u; w < c.n_in; w++) in_bits[w] = (uint8_t)((in_idx >> w) & 1u);
  } else if (c.n_in == 1104u && in_idx == 1u) {
    /* Zero votes against nonzero threshold (1) -> exercises out 0 on tally. */
    in_bits[1040] = 1u;
  } else {
    in_rng = 0x515c000012345678ULL ^ ((uint64_t)in_idx * 0x9e3779b97f4a7c15ULL);
    for (w = 0u; w < c.n_in; w++) in_bits[w] = (uint8_t)(xorshift64(&in_rng) & 1u);
  }
  eval_bristol(&c, in_bits, out_want, scratch);
  if (want_only) {
    fputs("out", f);
    for (w = 0u; w < c.n_out; w++) fprintf(f, " %u", (unsigned)out_want[w]);
    fputc('\n', f);
    rc = 0;
    goto done;
  }

  fpre_seed = 0x515cf00000000001ULL ^ ((uint64_t)n << 32) ^
              ((uint64_t)in_idx * 0x100000001b3ULL) ^ c.hash;
  if (!wrk_fpre_real(&fp, n, c.n_in, c.n_and, fpre_seed, FPRE_FAULT_NONE)) {
    fprintf(stderr, "FAIL plan fpre\n");
    goto done;
  }
  lambda = (AShare *)malloc((size_t)c.n_wires * sizeof(AShare));
  if (!lambda) { fprintf(stderr, "FAIL plan oom lambda\n"); goto done; }
  for (w = 0u; w < c.n_in; w++) lambda[w] = fp.in_masks[w];
  for (g = 0u, and_i = 0u; g < c.n_gates; g++) {
    const Gate *gt = &c.gates[g];
    if (gt->op == OP_AND) lambda[gt->out] = fp.and_masks[and_i++];
    else if (gt->op == OP_XOR) ashare_xor(&lambda[gt->out], &lambda[gt->in0], &lambda[gt->in1], n);
    else lambda[gt->out] = lambda[gt->in0];
  }

  ctag = (uint32_t)(c.hash & 0xffffffffu);
  out_base = c.n_wires - c.n_out;
  use5 = (n >= 4u);
  max_g = use5 ? 4u : 2u;
  garble_fn = use5 ? "garbleRow5W" : "garbleRow3W";
  eval_fn = use5 ? "evalRow5W" : "evalRow3W";
  garble_out = use5 ? 22u : 14u;
  eval_out = use5 ? 19u : 11u;
  sv_w = (me == 0u) ? (1u + 8u * (n - 1u)) : (1u + 4u * n);
  row_w = 1u + 4u * n;

  /* Deterministic flat register allocation */
  r_zero = reg; reg += 36u;
  r_one = reg; reg += 1u;
  r_ones8 = reg; reg += 8u;
  r_delta = reg; reg += 4u;
  r_const1 = reg; reg += sv_w;
  r_h = reg; reg += 9u;
  r_hinv = reg; reg += 8u;
  r_dig_rx = reg; reg += 8u;
  r_blk0 = reg; reg += 4u;
  r_blk1 = reg; reg += 4u;
  r_blkt = reg; reg += 4u;
  r_seed_out = reg; reg += 17u;
  r_call_out = reg; reg += 24u;
  r_l1a = reg; reg += 4u;
  r_l1b = reg; reg += 4u;
  r_tv = reg; reg += 4u;
  r_a = reg; reg += sv_w;
  r_b = reg; reg += sv_w;
  r_c = reg; reg += sv_w;
  r_lab = reg; reg += sv_w;
  r_li0 = reg; reg += sv_w;
  r_li1 = reg; reg += sv_w;
  r_lo = reg; reg += sv_w;
  r_tmp = reg; reg += sv_w;
  r_rtbl = reg; reg += 4u * sv_w;
  r_rpick = reg; reg += sv_w;
  r_gpick = reg; reg += row_w;
  r_uv = reg; reg += 1u;
  r_de = reg; reg += 1u;
  r_zacc = reg; reg += 1u;
  r_lacc = reg; reg += 4u * (n - 1u);
  r_echo_p0 = reg; reg += 8u;
  r_out_bits = reg; reg += c.n_out;
  r_dpub = reg; reg += c.n_and;
  r_epub = reg; reg += c.n_and;
  r_r1_tx = reg; reg += 2u * c.n_and + 8u;
  r_r1_rx = reg; reg += 2u * c.n_and + 8u;
  r_zhat = reg; reg += c.n_wires;
  r_lam_own = reg; reg += c.n_in;
  r_r3_tx = reg; reg += 5u * c.n_in;
  r_r3_rx = reg; reg += 5u * c.n_in;
  r_r4_tx = reg; reg += c.n_in;
  r_r4_rx = reg; reg += c.n_in;
  r_r7_tx = reg; reg += 5u * c.n_out;
  r_r7_rx = reg; reg += 5u * c.n_out;
  if (me == 0u) {
    r_r2_rx = reg; reg += (n - 1u) * 4u * c.n_and * row_w;
    r_leval = reg; reg += (n - 1u) * 4u * c.n_wires;
    r_r6_tx = reg; reg += 5u * c.n_out;
  } else {
    r_l0 = reg; reg += 4u * c.n_wires;
    r_r2_tx = reg; reg += 4u * c.n_and * row_w;
    r_r5_tx = reg; reg += 8u + 4u * c.n_in;
    r_r6_rx = reg; reg += 5u * c.n_out;
  }

  fprintf(f, "plan 1 %u\n", reg);
  fprintf(f, "set %u 1\n", r_one);
  fprintf(f, "set %u 4294967295 4294967295 4294967295 4294967295 4294967295 4294967295 4294967295 4294967295\n", r_ones8);
  fprintf(f, "set %u %u %u %u %u\n", r_delta,
          fp.delta[me].w[0], fp.delta[me].w[1], fp.delta[me].w[2], fp.delta[me].w[3]);
  if (me == 0u) {
    fprintf(f, "set %u 1\n", r_const1);
  } else {
    fprintf(f, "set %u %u %u %u %u\n", r_const1 + 1u + 4u * me,
            fp.delta[me].w[0], fp.delta[me].w[1], fp.delta[me].w[2], fp.delta[me].w[3]);
  }

  /* R1: Beaver opening of (d_g, e_g) with ChaCha20 MAC-batch verification */
  {
    uint32_t *db = (uint32_t *)malloc((size_t)c.n_and * sizeof(uint32_t));
    uint32_t *eb = (uint32_t *)malloc((size_t)c.n_and * sizeof(uint32_t));
    if (!db || !eb) { free(db); free(eb); goto done; }
    for (g = 0u, and_i = 0u; g < c.n_gates; g++) {
      const Gate *gt = &c.gates[g];
      if (gt->op != OP_AND) continue;
      db[and_i] = (uint32_t)(lambda[gt->in0].val[me] ^ fp.triples[and_i].a.val[me]);
      eb[and_i] = (uint32_t)(lambda[gt->in1].val[me] ^ fp.triples[and_i].b.val[me]);
      and_i++;
    }
    emit_set_u32s(f, r_dpub, db, c.n_and);
    emit_set_u32s(f, r_epub, eb, c.n_and);
    fprintf(f, "copy %u r:%u %u\n", r_r1_tx, r_dpub, c.n_and);
    fprintf(f, "copy %u r:%u %u\n", r_r1_tx + c.n_and, r_epub, c.n_and);
    free(db); free(eb);
  }
  for (a = 0u; a < n; a++) {
    for (b = a + 1u; b < n; b++) {
      if (me == a) {
        emit_r1_send(f, me, b, &c, &fp, lambda, r_zero, r_ones8, r_h, r_hinv, r_r1_tx);
        emit_r1_recv(f, me, b, &c, &fp, lambda, r_zero, r_ones8, r_h, r_hinv, r_blk0, r_blk1, r_blkt, r_r1_rx, r_dpub, r_epub);
      } else if (me == b) {
        emit_r1_recv(f, me, a, &c, &fp, lambda, r_zero, r_ones8, r_h, r_hinv, r_blk0, r_blk1, r_blkt, r_r1_rx, r_dpub, r_epub);
        emit_r1_send(f, me, a, &c, &fp, lambda, r_zero, r_ones8, r_h, r_hinv, r_r1_tx);
      }
    }
  }

  /* R2: Garbling (P1..P_{n-1} derive fresh L0 from getentropy via seedWordsW, garble, send to P0) */
  if (me >= 1u) {
    for (w = 0u; w < c.n_in; w++) emit_next_seed_blk(f, r_l0 + 4u * w, r_seed_out, &seed_ctr, &seed_slot);
    for (g = 0u, and_i = 0u; g < c.n_gates; g++) {
      const Gate *gt = &c.gates[g];
      if (gt->op == OP_XOR) {
        fprintf(f, "xor %u %u %u 4\n", r_l0 + 4u * gt->out, r_l0 + 4u * gt->in0, r_l0 + 4u * gt->in1);
      } else if (gt->op == OP_INV) {
        fprintf(f, "xor %u %u %u 4\n", r_l0 + 4u * gt->out, r_l0 + 4u * gt->in0, r_delta);
      } else {
        uint32_t uv;
        emit_next_seed_blk(f, r_l0 + 4u * gt->out, r_seed_out, &seed_ctr, &seed_slot);
        emit_gate_rtbl(f, me, n, sv_w, and_i, gt, &fp, lambda, r_zero, r_const1, r_dpub, r_epub,
                       r_de, r_a, r_b, r_c, r_lab, r_li0, r_li1, r_lo, r_tmp, r_rtbl);
        fprintf(f, "xor %u %u %u 4\n", r_l1a, r_l0 + 4u * gt->in0, r_delta);
        fprintf(f, "xor %u %u %u 4\n", r_l1b, r_l0 + 4u * gt->in1, r_delta);
        for (uv = 0u; uv < 4u; uv++) {
          uint32_t rs = r_rtbl + uv * sv_w;
          uint32_t la = (uv & 2u) ? r_l1a : (r_l0 + 4u * gt->in0);
          uint32_t lb = (uv & 1u) ? r_l1b : (r_l0 + 4u * gt->in1);
          uint32_t dst_row = r_r2_tx + (4u * and_i + uv) * row_w;
          fprintf(f, "pick %u %u 4 %u %u\n", r_blkt, rs, r_zero, r_delta);
          fprintf(f, "xor %u %u %u 4\n", r_tv, r_l0 + 4u * gt->out, r_blkt);
          fprintf(f, "xor %u %u %u 4\n", r_tv, r_tv, rs + 1u + 4u * me);
          fprintf(f, "call %s %u %u r:%u+4 r:%u+4 c:%u c:%u c:%u c:%u c:%u r:%u r:%u+4",
                  garble_fn, r_call_out, garble_out, la, lb, g, uv, me, n, ctag, rs, rs + 1u);
          for (j = 1u; j <= max_g; j++) {
            if (j >= n) fprintf(f, " r:%u+4", r_zero);
            else if (j == me) fprintf(f, " r:%u+4", r_tv);
            else fprintf(f, " r:%u+4", rs + 1u + 4u * j);
          }
          fputc('\n', f);
          fprintf(f, "check %u 0\n", r_call_out);
          fprintf(f, "copy %u r:%u %u\n", dst_row, r_call_out + 1u, row_w);
          if (fault == PLAN_FAULT_BAD_ROW && me == 1u && and_i == 0u) {
            fprintf(f, "xor %u %u %u 1\n", dst_row, dst_row, r_one);
          }
        }
        and_i++;
      }
    }
  }
  for (j = 1u; j < n; j++) {
    uint32_t r2_words = 4u * c.n_and * row_w;
    if (me == j) {
      fprintf(f, "send 0 2 r:%u+%u\n", r_r2_tx, r2_words);
    } else if (me == 0u) {
      fprintf(f, "recv %u 2 %u\n", j, r2_words);
      fprintf(f, "copy %u i:0 %u\n", r_r2_rx + (j - 1u) * r2_words, r2_words);
    }
  }

  /* R3: Input mask unmasking + MAC checks */
  for (w = 0u; w < c.n_in; w++) {
    if (w % n == me) fprintf(f, "set %u %u\n", r_lam_own + w, (unsigned)lambda[w].val[me]);
  }
  for (a = 0u; a < n; a++) {
    for (b = a + 1u; b < n; b++) {
      if (me == a) {
        emit_r3_send(f, me, b, n, c.n_in, lambda, r_r3_tx);
        emit_r3_recv(f, me, b, n, c.n_in, lambda, r_zero, r_uv, r_delta, r_call_out, r_r3_rx, r_lam_own);
      } else if (me == b) {
        emit_r3_recv(f, me, a, n, c.n_in, lambda, r_zero, r_uv, r_delta, r_call_out, r_r3_rx, r_lam_own);
        emit_r3_send(f, me, a, n, c.n_in, lambda, r_r3_tx);
      }
    }
  }

  /* R4: Broadcast zhat_in */
  {
    uint32_t cnt = 0u;
    for (w = 0u; w < c.n_in; w++) {
      if (w % n != me) continue;
      fprintf(f, "set %u %u\n", r_blk0, (unsigned)in_bits[w]);
      fprintf(f, "xor %u %u %u 1\n", r_zhat + w, r_lam_own + w, r_blk0);
      fprintf(f, "copy %u r:%u 1\n", r_r4_tx + cnt, r_zhat + w);
      cnt++;
    }
  }
  for (a = 0u; a < n; a++) {
    for (b = a + 1u; b < n; b++) {
      if (me == a) {
        emit_r4_send(f, me, b, n, c.n_in, fault, r_one, r_r4_tx);
        emit_r4_recv(f, b, n, c.n_in, r_zero, r_uv, r_r4_rx, r_zhat);
      } else if (me == b) {
        emit_r4_recv(f, a, n, c.n_in, r_zero, r_uv, r_r4_rx, r_zhat);
        emit_r4_send(f, me, a, n, c.n_in, fault, r_one, r_r4_tx);
      }
    }
  }

  /* R5: Pairwise echo hash over zhat_in + active input labels from garblers to P0 */
  fprintf(f, "call ccHashStepW %u 9 r:%u+8 c:0 c:%u c:%u c:0\n",
          r_h, r_zero, (unsigned)DOM_ECHO_HASH, ctag);
  fprintf(f, "check %u 0\n", r_h);
  nblks = 0u;
  for (w = 0u; w + 4u <= c.n_in; w += 4u) {
    fprintf(f, "call ccHashStepW %u 9 r:%u+8 r:%u+4\n", r_h, r_h + 1u, r_zhat + w);
    fprintf(f, "check %u 0\n", r_h);
    nblks++;
  }
  {
    uint32_t rem = c.n_in - w, k;
    fprintf(f, "set %u 0 0 0 0\n", r_blk0);
    for (k = 0u; k < rem; k++) fprintf(f, "copy %u r:%u 1\n", r_blk0 + k, r_zhat + w + k);
    fprintf(f, "set %u 128\n", r_blk0 + rem);
    fprintf(f, "call ccHashStepW %u 9 r:%u+8 r:%u+4\n", r_h, r_h + 1u, r_blk0);
    fprintf(f, "check %u 0\n", r_h);
    nblks++;
  }
  fprintf(f, "xor %u %u %u 8\n", r_hinv, r_h + 1u, r_ones8);
  fprintf(f, "call ccHashStepW %u 9 r:%u+8 c:%u c:%u c:%u c:0\n",
          r_h, r_hinv, nblks, (unsigned)DOM_ECHO_HASH, ctag);
  fprintf(f, "check %u 0\n", r_h);
  fprintf(f, "copy %u r:%u 8\n", r_echo_p0, r_h + 1u);
  for (a = 1u; a < n; a++) {
    for (b = a + 1u; b < n; b++) {
      if (me == a) {
        fprintf(f, "send %u 5 r:%u+8\n", b, r_echo_p0);
        fprintf(f, "recv %u 5 8\n", b);
        fprintf(f, "copy %u i:0 8\n", r_dig_rx);
        fprintf(f, "eq %u %u 8\n", r_echo_p0, r_dig_rx);
      } else if (me == b) {
        fprintf(f, "recv %u 5 8\n", a);
        fprintf(f, "copy %u i:0 8\n", r_dig_rx);
        fprintf(f, "eq %u %u 8\n", r_echo_p0, r_dig_rx);
        fprintf(f, "send %u 5 r:%u+8\n", a, r_echo_p0);
      }
    }
  }
  if (me >= 1u) {
    fprintf(f, "copy %u r:%u 8\n", r_r5_tx, r_echo_p0);
    for (w = 0u; w < c.n_in; w++) {
      fprintf(f, "xor %u %u %u 4\n", r_l1a, r_l0 + 4u * w, r_delta);
      fprintf(f, "pick %u %u 4 %u %u\n", r_r5_tx + 8u + 4u * w, r_zhat + w, r_l0 + 4u * w, r_l1a);
    }
  }
  for (j = 1u; j < n; j++) {
    uint32_t r5_words = 8u + 4u * c.n_in;
    if (me == j) {
      fprintf(f, "send 0 5 r:%u+%u\n", r_r5_tx, r5_words);
    } else if (me == 0u) {
      fprintf(f, "recv %u 5 %u\n", j, r5_words);
      fprintf(f, "copy %u i:0 8\n", r_dig_rx);
      fprintf(f, "eq %u %u 8\n", r_echo_p0, r_dig_rx);
      fprintf(f, "copy %u i:8 %u\n", r_leval + (j - 1u) * 4u * c.n_wires, 4u * c.n_in);
    }
  }

  /* Local evaluation by P0 */
  if (me == 0u) {
    for (g = 0u, and_i = 0u; g < c.n_gates; g++) {
      const Gate *gt = &c.gates[g];
      if (gt->op == OP_XOR) {
        fprintf(f, "xor %u %u %u 1\n", r_zhat + gt->out, r_zhat + gt->in0, r_zhat + gt->in1);
        for (j = 1u; j < n; j++) {
          uint32_t lb = r_leval + (j - 1u) * 4u * c.n_wires;
          fprintf(f, "xor %u %u %u 4\n", lb + 4u * gt->out, lb + 4u * gt->in0, lb + 4u * gt->in1);
        }
      } else if (gt->op == OP_INV) {
        fprintf(f, "xor %u %u %u 1\n", r_zhat + gt->out, r_zhat + gt->in0, r_one);
        for (j = 1u; j < n; j++) {
          uint32_t lb = r_leval + (j - 1u) * 4u * c.n_wires;
          fprintf(f, "copy %u r:%u 4\n", lb + 4u * gt->out, lb + 4u * gt->in0);
        }
      } else {
        uint32_t gi;
        emit_gate_rtbl(f, me, n, sv_w, and_i, gt, &fp, lambda, r_zero, r_const1, r_dpub, r_epub,
                       r_de, r_a, r_b, r_c, r_lab, r_li0, r_li1, r_lo, r_tmp, r_rtbl);
        fprintf(f, "idx2 %u %u %u\n", r_uv, r_zhat + gt->in0, r_zhat + gt->in1);
        fprintf(f, "pick %u %u %u %u %u %u %u\n", r_rpick, r_uv, sv_w,
                r_rtbl, r_rtbl + sv_w, r_rtbl + 2u * sv_w, r_rtbl + 3u * sv_w);
        fprintf(f, "copy %u r:%u 1\n", r_zacc, r_rpick);
        fprintf(f, "copy %u r:%u %u\n", r_lacc, r_rpick + 1u, 4u * (n - 1u));
        for (gi = 1u; gi < n; gi++) {
          uint32_t gbase = r_r2_rx + (gi - 1u) * 4u * c.n_and * row_w + 4u * and_i * row_w;
          uint32_t lb = r_leval + (gi - 1u) * 4u * c.n_wires;
          uint32_t ki0 = r_rpick + 1u + 4u * (n - 1u) + 4u * (gi - 1u);
          fprintf(f, "pick %u %u %u %u %u %u %u\n", r_gpick, r_uv, row_w,
                  gbase, gbase + row_w, gbase + 2u * row_w, gbase + 3u * row_w);
          fprintf(f, "call %s %u %u r:%u+4 r:%u+4 c:%u r:%u c:%u c:%u c:%u r:%u r:%u+4",
                  eval_fn, r_call_out, eval_out, lb + 4u * gt->in0, lb + 4u * gt->in1,
                  g, r_uv, gi, n, ctag, r_gpick, r_gpick + 1u);
          for (j = 1u; j <= max_g; j++) {
            if (j < n) fprintf(f, " r:%u+4", r_gpick + 1u + 4u * j);
            else fprintf(f, " r:%u+4", r_zero);
          }
          fprintf(f, " r:%u+4 r:%u+4\n", ki0, r_delta);
          fprintf(f, "check %u 0\n", r_call_out);
          fprintf(f, "check %u 1\n", r_call_out + 1u);
          fprintf(f, "xor %u %u %u 1\n", r_zacc, r_zacc, r_call_out + 2u);
          fprintf(f, "xor %u %u %u %u\n", r_lacc, r_lacc, r_call_out + 3u, 4u * (n - 1u));
        }
        fprintf(f, "copy %u r:%u 1\n", r_zhat + gt->out, r_zacc);
        for (gi = 1u; gi < n; gi++) {
          uint32_t lb = r_leval + (gi - 1u) * 4u * c.n_wires;
          fprintf(f, "copy %u r:%u 4\n", lb + 4u * gt->out, r_lacc + 4u * (gi - 1u));
        }
        and_i++;
      }
    }
  }

  /* R6: P0 sends authenticated output labels to each garbler */
  for (j = 1u; j < n; j++) {
    if (me == 0u) {
      uint32_t lb = r_leval + (j - 1u) * 4u * c.n_wires;
      for (w = 0u; w < c.n_out; w++) {
        fprintf(f, "copy %u r:%u 1\n", r_r6_tx + 5u * w, r_zhat + out_base + w);
        fprintf(f, "copy %u r:%u 4\n", r_r6_tx + 5u * w + 1u, lb + 4u * (out_base + w));
      }
      fprintf(f, "send %u 6 r:%u+%u\n", j, r_r6_tx, 5u * c.n_out);
    } else if (me == j) {
      fprintf(f, "recv 0 6 %u\n", 5u * c.n_out);
      fprintf(f, "copy %u i:0 %u\n", r_r6_rx, 5u * c.n_out);
      for (w = 0u; w < c.n_out; w++) {
        fprintf(f, "idx2 %u %u %u\n", r_uv, r_r6_rx + 5u * w, r_zero);
        fprintf(f, "call macCheckW %u 2 r:%u r:%u+4 r:%u+4 r:%u+4\n",
                r_call_out, r_r6_rx + 5u * w, r_r6_rx + 5u * w + 1u,
                r_l0 + 4u * (out_base + w), r_delta);
        fprintf(f, "check %u 1\n", r_call_out + 1u);
        fprintf(f, "copy %u r:%u 1\n", r_zhat + out_base + w, r_r6_rx + 5u * w);
      }
    }
  }

  /* R7: All parties open output wire masks, verify MACs, reconstruct output */
  for (w = 0u; w < c.n_out; w++) {
    fprintf(f, "set %u %u\n", r_blk0, (unsigned)lambda[out_base + w].val[me]);
    fprintf(f, "xor %u %u %u 1\n", r_out_bits + w, r_zhat + out_base + w, r_blk0);
  }
  for (a = 0u; a < n; a++) {
    for (b = a + 1u; b < n; b++) {
      if (me == a) {
        emit_r7_send(f, me, b, out_base, c.n_out, lambda, fault, r_r7_tx);
        emit_r7_recv(f, me, b, out_base, c.n_out, lambda, r_zero, r_uv, r_delta, r_call_out, r_r7_rx, r_out_bits);
      } else if (me == b) {
        emit_r7_recv(f, me, a, out_base, c.n_out, lambda, r_zero, r_uv, r_delta, r_call_out, r_r7_rx, r_out_bits);
        emit_r7_send(f, me, a, out_base, c.n_out, lambda, fault, r_r7_tx);
      }
    }
  }

  fprintf(f, "out r:%u+%u\n", r_out_bits, c.n_out);
  fputs("halt\n", f);
  if (fflush(f) == 0 && !ferror(f)) rc = 0;

done:
  free(lambda); free(in_bits); free(out_want); free(scratch);
  fpre_free(&fp); c_free(&c);
  return rc;
}

int main(int argc, char **argv) {
  if (argc == 3 && strcmp(argv[1], "oracle") == 0) return cmd_oracle(argv[2]);
  if (argc == 5 && strcmp(argv[1], "gen-batch") == 0) return cmd_gen_batch(argv[2], argv[3], argv[4]);
  if (argc == 3 && strcmp(argv[1], "check-ot") == 0) return cmd_check_ot(argv[2]);
  if (argc >= 2 && strcmp(argv[1], "plan") == 0) return cmd_plan(argc, argv);
  fprintf(stderr, "usage: %s oracle CIRC_DIR | gen-batch CIRC_DIR IN WANT | check-ot OT_OUT | plan CIRC N I|want [IN_IDX] [FAULT]\n", argv[0]);
  return 2;
}
