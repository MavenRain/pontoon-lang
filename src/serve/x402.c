/* See x402.h. This file is the wire part: it opens no socket. The
   facilitator client (libcurl, Q-S17-2 (a)) comes in Unit 3. */
#include "x402.h"

#include <curl/curl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "b64.h"
#include "jsonin.h"

/* The memory limit of one JSON parse of a header or of a facilitator
   reply. */
#define X402_ARENA_BYTES ((size_t)8 << 20)

/* Base has no asset constant and no name constant: the OI-1 check found
   none in the x402 text (rows H1, H2; Q-S17-9 (a)). The Base Sepolia
   values are rows H3 and H4. */
static const X402Network NETWORKS[X402_NETWORK_COUNT] = {
  {X402_NET_BASE, "base", "eip155:8453", NULL, NULL, "2"},
  {X402_NET_BASE_SEPOLIA, "base-sepolia", "eip155:84532", "0x036CbD53842c5426634e7929541eC2318f3dCF7e", "USDC", "2"},
};

/* The order is the order of the 11 MCP tools (Q-S17-4 (a)). */
static const X402ToolSpec TOOL_SPECS[X402_TOOL_COUNT] = {
  {"check", X402_TIER_1},    {"fmt", X402_TIER_1},  {"explain", X402_TIER_1}, {"list-base", X402_TIER_1},
  {"show-law", X402_TIER_1}, {"eval", X402_TIER_1}, {"report", X402_TIER_1},  {"build", X402_TIER_2},
  {"t2", X402_TIER_3},       {"t3", X402_TIER_3},   {"t4", X402_TIER_3},
};

size_t x402_network_count(void) {
  return X402_NETWORK_COUNT;
}

const X402Network *x402_network_at(size_t idx) {
  return idx < X402_NETWORK_COUNT ? &NETWORKS[idx] : NULL;
}

const X402Network *x402_network_find(const char *name) {
  size_t i;
  for (i = 0; name != NULL && i < X402_NETWORK_COUNT; i++) {
    if (strcmp(NETWORKS[i].name, name) == 0 || strcmp(NETWORKS[i].caip2, name) == 0) {
      return &NETWORKS[i];
    }
  }
  return NULL;
}

static int is_digit(char c) {
  return c >= '0' && c <= '9';
}

static int is_letter(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

static int is_hex(char c) {
  return is_digit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

/* in_set returns 1 when c is a letter, a digit or one byte of extra. */
static int in_set(char c, const char *extra) {
  return is_letter(c) || is_digit(c) || (c != '\0' && strchr(extra, c) != NULL);
}

int x402_address_ok(const char *text) {
  size_t i;
  if (text == NULL || strlen(text) != X402_ADDRESS_LEN || text[0] != '0' || text[1] != 'x') {
    return 0;
  }
  for (i = 2; i < X402_ADDRESS_LEN; i++) {
    if (!is_hex(text[i])) {
      return 0;
    }
  }
  return 1;
}

int x402_facilitator_url_ok(const char *url) {
  const char *p;
  size_t skip;
  size_t host_len = 0;
  if (url == NULL || strlen(url) > X402_URL_MAX) {
    return 0;
  }
  skip = strncmp(url, "https://", 8) == 0 ? 8 : (strncmp(url, "http://", 7) == 0 ? 7 : 0);
  if (skip == 0) {
    return 0;
  }
  p = url + skip;
  while (in_set(*p, "-.")) {
    p++;
    host_len++;
  }
  if (host_len == 0 || host_len > 253) {
    return 0;
  }
  if (*p == ':') {
    unsigned long port = 0;
    size_t digits = 0;
    p++;
    while (is_digit(*p) && digits < 6) {
      port = port * 10 + (unsigned long)(*p - '0');
      p++;
      digits++;
    }
    if (digits == 0 || digits > 5 || port == 0 || port > 65535) {
      return 0;
    }
  }
  if (*p == '\0') {
    return 1;
  }
  if (*p != '/') {
    return 0;
  }
  while (in_set(*p, "-._~/")) {
    p++;
  }
  return *p == '\0';
}

size_t x402_tool_count(void) {
  return X402_TOOL_COUNT;
}

const X402ToolSpec *x402_tool_at(size_t idx) {
  return idx < X402_TOOL_COUNT ? &TOOL_SPECS[idx] : NULL;
}

const X402ToolSpec *x402_tool_find(const char *name) {
  size_t i;
  for (i = 0; name != NULL && i < X402_TOOL_COUNT; i++) {
    if (strcmp(TOOL_SPECS[i].name, name) == 0) {
      return &TOOL_SPECS[i];
    }
  }
  return NULL;
}

int x402_cents_to_atomic(uint64_t cents, uint64_t *out_atomic) {
  if (cents < X402_CENTS_MIN || cents > X402_CENTS_MAX) {
    return 0;
  }
  *out_atomic = cents * X402_ATOMIC_PER_CENT;
  return 1;
}

int x402_tool_cents(const X402Prices *prices, const X402ToolSpec *tool, uint64_t *out_cents) {
  uint64_t cents = 0;
  if (prices == NULL || tool == NULL) {
    return 0;
  }
  switch (tool->tier) {
    case X402_TIER_1:
      cents = prices->cents[0];
      break;
    case X402_TIER_2:
      cents = prices->cents[1];
      break;
    case X402_TIER_3:
      cents = prices->cents[2];
      break;
  }
  if (cents < X402_CENTS_MIN || cents > X402_CENTS_MAX) {
    return 0;
  }
  *out_cents = cents;
  return 1;
}

/* name_ok returns 1 when s is 1 to 64 bytes of printable ASCII. */
static int name_ok(const char *s) {
  size_t n = s != NULL ? strlen(s) : 0;
  size_t i;
  if (n == 0 || n >= X402_NAME_MAX) {
    return 0;
  }
  for (i = 0; i < n; i++) {
    if (s[i] < 0x20 || s[i] > 0x7e) {
      return 0;
    }
  }
  return 1;
}

X402OfferStatus x402_offer_init(X402Offer *out, const X402Network *net, const X402ToolSpec *tool, const char *pay_to,
                                uint64_t cents, const char *asset, const char *asset_name) {
  uint64_t atomic = 0;
  const char *use_asset = NULL;
  const char *use_name = NULL;
  if (out == NULL || net == NULL || tool == NULL) {
    return X402_OFFER_BAD_INPUT;
  }
  if (!x402_address_ok(pay_to)) {
    return X402_OFFER_BAD_PAY_TO;
  }
  if (!x402_cents_to_atomic(cents, &atomic)) {
    return X402_OFFER_BAD_CENTS;
  }
  switch (net->id) {
    case X402_NET_BASE:
      if (asset == NULL || asset_name == NULL) {
        return X402_OFFER_ASSET_NEEDED;
      }
      use_asset = asset;
      use_name = asset_name;
      break;
    case X402_NET_BASE_SEPOLIA:
      if (asset != NULL || asset_name != NULL) {
        return X402_OFFER_ASSET_FIXED;
      }
      use_asset = net->asset;
      use_name = net->eip712_name;
      break;
  }
  if (!x402_address_ok(use_asset)) {
    return X402_OFFER_BAD_ASSET;
  }
  if (!name_ok(use_name)) {
    return X402_OFFER_BAD_ASSET_NAME;
  }
  memset(out, 0, sizeof *out);
  out->tool = tool->name;
  out->network = net->caip2;
  out->eip712_version = net->eip712_version;
  out->cents = cents;
  snprintf(out->amount, sizeof out->amount, "%llu", (unsigned long long)atomic);
  memcpy(out->asset, use_asset, X402_ADDRESS_LEN);
  memcpy(out->pay_to, pay_to, X402_ADDRESS_LEN);
  memcpy(out->eip712_name, use_name, strlen(use_name));
  return X402_OFFER_OK;
}

/* name_is returns 1 when the len bytes of name are want. The letters of
   name can be in any case. want is in upper case. */
static int name_is(const char *name, size_t len, const char *want) {
  size_t n = strlen(want);
  size_t i;
  if (name == NULL || len != n) {
    return 0;
  }
  for (i = 0; i < n; i++) {
    char c = name[i];
    if (c >= 'a' && c <= 'z') {
      c = (char)(c - 'a' + 'A');
    }
    if (c != want[i]) {
      return 0;
    }
  }
  return 1;
}

X402HeaderPick x402_select_payment_header(const X402Header *hdrs, size_t n_hdrs, const char **val, size_t *len) {
  size_t i;
  size_t found = 0;
  size_t at = 0;
  for (i = 0; hdrs != NULL && i < n_hdrs; i++) {
    if (name_is(hdrs[i].name, hdrs[i].name_len, "PAYMENT-SIGNATURE")) {
      at = found == 0 ? i : at;
      found++;
    }
  }
  *val = NULL;
  *len = 0;
  if (found == 0) {
    return X402_HDR_NONE;
  }
  if (found > 1) {
    return X402_HDR_DUP;
  }
  *val = hdrs[at].value;
  *len = hdrs[at].value_len;
  return X402_HDR_ONE;
}

/* A text writer on a buffer of a fixed size. OK becomes 0 when the text
   does not fit with its NUL. */
typedef struct {
  char *dst;
  size_t cap;
  size_t len;
  int ok;
} Wr;

static void wr_n(Wr *w, const char *p, size_t n) {
  if (!w->ok || w->cap - w->len <= n) {
    w->ok = 0;
    return;
  }
  memcpy(w->dst + w->len, p, n);
  w->len += n;
}

static void wr_s(Wr *w, const char *s) {
  wr_n(w, s, strlen(s));
}

static void wr_u64(Wr *w, uint64_t v) {
  char text[24];
  snprintf(text, sizeof text, "%llu", (unsigned long long)v);
  wr_s(w, text);
}

/* wr_json_str writes s as a JSON string of printable ASCII. A different
   byte becomes '?'. */
static void wr_json_str(Wr *w, const char *s) {
  wr_n(w, "\"", 1);
  for (; *s != '\0'; s++) {
    char c = (*s < 0x20 || *s > 0x7e) ? '?' : *s;
    if (c == '"' || c == '\\') {
      wr_n(w, "\\", 1);
    }
    wr_n(w, &c, 1);
  }
  wr_n(w, "\"", 1);
}

/* wr_end adds the NUL and gives the length. It returns 0 when the text
   did not fit. */
static int wr_end(Wr *w, size_t *out_len) {
  if (!w->ok || w->cap == 0) {
    return 0;
  }
  w->dst[w->len] = '\0';
  *out_len = w->len;
  return 1;
}

static void wr_requirements(Wr *w, const X402Offer *offer) {
  wr_s(w, "{\"scheme\":\"exact\",\"network\":");
  wr_json_str(w, offer->network);
  wr_s(w, ",\"amount\":");
  wr_json_str(w, offer->amount);
  wr_s(w, ",\"asset\":");
  wr_json_str(w, offer->asset);
  wr_s(w, ",\"payTo\":");
  wr_json_str(w, offer->pay_to);
  wr_s(w, ",\"maxTimeoutSeconds\":");
  wr_u64(w, X402_MAX_TIMEOUT_SECONDS);
  wr_s(w, ",\"extra\":{\"name\":");
  wr_json_str(w, offer->eip712_name);
  wr_s(w, ",\"version\":");
  wr_json_str(w, offer->eip712_version);
  wr_s(w, "}}");
}

int x402_requirements_json(const X402Offer *offer, char *dst, size_t cap, size_t *out_len) {
  Wr w = {dst, cap, 0, 1};
  if (offer == NULL || dst == NULL || cap == 0) {
    return 0;
  }
  wr_requirements(&w, offer);
  return wr_end(&w, out_len);
}

int x402_required_json(const X402Offer *offer, const char *resource_url, const char *description,
                       const char *error_msg, char *dst, size_t cap, size_t *out_len) {
  Wr w = {dst, cap, 0, 1};
  if (offer == NULL || resource_url == NULL || dst == NULL || cap == 0) {
    return 0;
  }
  wr_s(&w, "{\"x402Version\":");
  wr_u64(&w, X402_VERSION);
  wr_s(&w, ",\"error\":");
  wr_json_str(&w, error_msg != NULL ? error_msg : "payment required");
  wr_s(&w, ",\"resource\":{\"url\":");
  wr_json_str(&w, resource_url);
  wr_s(&w, ",\"description\":");
  if (description != NULL) {
    wr_json_str(&w, description);
  } else {
    wr_s(&w, "\"pontoon-lang ");
    wr_s(&w, offer->tool);
    wr_s(&w, " tool\"");
  }
  wr_s(&w, ",\"mimeType\":\"application/json\"},\"accepts\":[");
  wr_requirements(&w, offer);
  wr_s(&w, "]}");
  return wr_end(&w, out_len);
}

int x402_header_encode(const char *json, size_t len, char *dst, size_t cap, size_t *out_len) {
  if (json == NULL || dst == NULL) {
    return 0;
  }
  return b64_encode((const unsigned char *)json, len, dst, cap, out_len);
}

int x402_build_challenge(const X402Offer *offer, const char *resource_url, const char *description,
                         const char *error_msg, X402Challenge *out) {
  static const char field[] = "PAYMENT-REQUIRED: ";
  size_t pre = sizeof field - 1;
  size_t b64_len = 0;
  size_t body_len = 0;
  if (out == NULL) {
    return 0;
  }
  memset(out, 0, sizeof *out);
  if (!x402_required_json(offer, resource_url, description, error_msg, out->body, sizeof out->body, &body_len)) {
    return 0;
  }
  memcpy(out->header, field, pre);
  if (!x402_header_encode(out->body, body_len, out->header + pre, sizeof out->header - pre - 2, &b64_len)) {
    return 0;
  }
  memcpy(out->header + pre + b64_len, "\r\n", 3);
  out->body_len = body_len;
  out->header_len = pre + b64_len + 2;
  return 1;
}

int x402_facilitator_body(const char *payment_json, size_t payment_len, const X402Offer *offer, char *dst, size_t cap,
                          size_t *out_len) {
  Wr w = {dst, cap, 0, 1};
  if (payment_json == NULL || payment_len == 0 || offer == NULL || dst == NULL || cap == 0) {
    return 0;
  }
  wr_s(&w, "{\"x402Version\":");
  wr_u64(&w, X402_VERSION);
  wr_s(&w, ",\"paymentPayload\":");
  wr_n(&w, payment_json, payment_len);
  wr_s(&w, ",\"paymentRequirements\":");
  wr_requirements(&w, offer);
  wr_s(&w, "}");
  return wr_end(&w, out_len);
}

static int is_kind(const JsonValue *v, JsonKind kind) {
  return v != NULL && v->kind == kind;
}

/* str_is returns 1 when the member key of obj is the string want. */
static int str_is(const JsonValue *obj, const char *key, const char *want) {
  const char *s = json_get_string(json_member(obj, key));
  return s != NULL && strcmp(s, want) == 0;
}

/* num_is returns 1 when the member key of obj is a number with the
   source text want. */
static int num_is(const JsonValue *obj, const char *key, const char *want) {
  const JsonValue *v = json_member(obj, key);
  return is_kind(v, JSON_NUMBER) && strcmp(v->text, want) == 0;
}

/* payment_fault gives NULL when root is a PaymentPayload for offer, else
   the reason word. Each compare is exact, byte for byte. */
static const char *payment_fault(const JsonValue *root, const X402Offer *offer) {
  const JsonValue *acc;
  const JsonValue *extra;
  char seconds[16];
  snprintf(seconds, sizeof seconds, "%d", X402_MAX_TIMEOUT_SECONDS);
  if (root->kind != JSON_OBJECT) {
    return "bad_json";
  }
  if (!num_is(root, "x402Version", "2")) {
    return "bad_version";
  }
  if (!is_kind(json_member(root, "payload"), JSON_OBJECT)) {
    return "bad_payload";
  }
  acc = json_member(root, "accepted");
  if (!is_kind(acc, JSON_OBJECT)) {
    return "bad_accepted";
  }
  extra = json_member(acc, "extra");
  if (!str_is(acc, "scheme", "exact")) {
    return "accepted_scheme";
  }
  if (!str_is(acc, "network", offer->network)) {
    return "accepted_network";
  }
  if (!str_is(acc, "amount", offer->amount)) {
    return "accepted_amount";
  }
  if (!str_is(acc, "asset", offer->asset)) {
    return "accepted_asset";
  }
  if (!str_is(acc, "payTo", offer->pay_to)) {
    return "accepted_pay_to";
  }
  if (!num_is(acc, "maxTimeoutSeconds", seconds)) {
    return "accepted_timeout";
  }
  if (!is_kind(extra, JSON_OBJECT) || !str_is(extra, "name", offer->eip712_name) ||
      !str_is(extra, "version", offer->eip712_version)) {
    return "accepted_extra";
  }
  /* The offer is EIP-3009 only (OI-1 rows F11, F12). */
  if (json_member(extra, "assetTransferMethod") != NULL && !str_is(extra, "assetTransferMethod", "eip3009")) {
    return "transfer_method";
  }
  return NULL;
}

static int refuse(char *reason, size_t reason_cap, const char *word) {
  if (reason != NULL && reason_cap > 0) {
    snprintf(reason, reason_cap, "%s", word);
  }
  return 0;
}

int x402_payment_check(const char *header_val, size_t header_len, const X402Offer *offer, char *decoded_json,
                       size_t decoded_cap, size_t *decoded_len, char *reason, size_t reason_cap) {
  Arena arena;
  Diag diag;
  JsonValue root;
  size_t len = 0;
  const char *fault;
  if (header_val == NULL || offer == NULL || decoded_json == NULL || header_len == 0 || header_len > X402_HEADER_MAX ||
      decoded_cap == 0) {
    return refuse(reason, reason_cap, "bad_header");
  }
  if (!b64_decode(header_val, header_len, (unsigned char *)decoded_json, decoded_cap - 1, &len) || len == 0) {
    return refuse(reason, reason_cap, "bad_base64");
  }
  decoded_json[len] = '\0';
  arena_init(&arena, X402_ARENA_BYTES);
  diag_init(&diag);
  fault = json_parse(&arena, decoded_json, len, &root, &diag) ? payment_fault(&root, offer) : "bad_json";
  arena_release(&arena);
  if (fault != NULL) {
    return refuse(reason, reason_cap, fault);
  }
  *decoded_len = len;
  if (reason != NULL && reason_cap > 0) {
    reason[0] = '\0';
  }
  return 1;
}

static X402Result set_reply(X402Reply *out, X402Result result, const char *reason) {
  size_t i;
  out->result = result;
  for (i = 0; reason[i] != '\0' && i < X402_REASON_MAX - 1; i++) {
    char c = reason[i];
    out->reason[i] = in_set(c, "_.:- ") ? c : '_';
  }
  out->reason[i] = '\0';
  return result;
}

/* text_member gives the text of the string member key of object when it
   is not empty and has no NUL byte, else NULL. */
static const char *text_member(const JsonValue *object, const char *key) {
  const char *s = json_get_string(json_member(object, key));
  return s != NULL && s[0] != '\0' ? s : NULL;
}

/* token_ok returns 1 when s is 1 to 127 letters, digits and "_.:-". */
static int token_ok(const char *s) {
  size_t n = s != NULL ? strlen(s) : 0;
  size_t i;
  if (n == 0 || n >= X402_TOKEN_MAX) {
    return 0;
  }
  for (i = 0; i < n; i++) {
    if (!in_set(s[i], "_.:-")) {
      return 0;
    }
  }
  return 1;
}

static X402Result judge_verify(const JsonValue *root, X402Reply *out) {
  const JsonValue *flag = json_member(root, "isValid");
  const char *reason = text_member(root, "invalidReason");
  if (is_kind(flag, JSON_TRUE)) {
    return set_reply(out, X402_PAID, "");
  }
  if (is_kind(flag, JSON_FALSE)) {
    return set_reply(out, X402_REFUSED, reason != NULL ? reason : "");
  }
  return set_reply(out, X402_UPSTREAM, "contract");
}

static X402Result judge_settle(const JsonValue *root, X402Reply *out) {
  const JsonValue *flag = json_member(root, "success");
  const char *reason = text_member(root, "errorReason");
  const char *tx = text_member(root, "transaction");
  const char *net = text_member(root, "network");
  if (is_kind(flag, JSON_FALSE)) {
    return set_reply(out, X402_REFUSED, reason != NULL ? reason : "");
  }
  if (!is_kind(flag, JSON_TRUE) || !token_ok(tx) || !token_ok(net)) {
    return set_reply(out, X402_UPSTREAM, "contract");
  }
  memcpy(out->transaction, tx, strlen(tx));
  memcpy(out->network, net, strlen(net));
  return set_reply(out, X402_PAID, "");
}

static X402Result parse_reply(const char *body, size_t len, int settle, X402Reply *out) {
  Arena arena;
  Diag diag;
  JsonValue root;
  X402Result result;
  memset(out, 0, sizeof *out);
  if (body == NULL || len == 0 || len > X402_REPLY_MAX) {
    return set_reply(out, X402_UPSTREAM, "bad_json");
  }
  arena_init(&arena, X402_ARENA_BYTES);
  diag_init(&diag);
  if (!json_parse(&arena, body, len, &root, &diag) || root.kind != JSON_OBJECT) {
    result = set_reply(out, X402_UPSTREAM, "bad_json");
  } else {
    result = settle ? judge_settle(&root, out) : judge_verify(&root, out);
  }
  arena_release(&arena);
  return result;
}

X402Result x402_verify_parse(const char *body, size_t len, X402Reply *out) {
  return parse_reply(body, len, 0, out);
}

X402Result x402_settle_parse(const char *body, size_t len, X402Reply *out) {
  return parse_reply(body, len, 1, out);
}

/* ---- Facilitator client (libcurl, S17a2; Q-S17-2 (a)) ---- */

typedef struct {
  char *buf;
  size_t len;
  size_t cap;
  int overflow;
} CurlBuf;

static size_t curl_write_cb(char *ptr, size_t size, size_t nmemb, void *userdata) {
  CurlBuf *cb = (CurlBuf *)userdata;
  size_t total;
  if (size == 0 || nmemb == 0) {
    return 0;
  }
  if (nmemb > ((size_t)-1) / size) {
    cb->overflow = 1;
    return 0;
  }
  total = size * nmemb;
  if (total > cb->cap - cb->len) {
    cb->overflow = 1;
    return 0;
  }
  memcpy(cb->buf + cb->len, ptr, total);
  cb->len += total;
  return total;
}

static int build_endpoint_url(const char *base_url, const char *endpoint, char *dst, size_t cap) {
  size_t blen;
  size_t elen;
  if (!x402_facilitator_url_ok(base_url) || endpoint == NULL) {
    return 0;
  }
  blen = strlen(base_url);
  while (blen > 0 && base_url[blen - 1] == '/') {
    blen--;
  }
  elen = strlen(endpoint);
  if (blen + elen + 1 > cap) {
    return 0;
  }
  memcpy(dst, base_url, blen);
  memcpy(dst + blen, endpoint, elen);
  dst[blen + elen] = '\0';
  return 1;
}

static X402Result x402_call(const char *base_url, const char *endpoint, const char *payment_json, size_t payment_len,
                            const X402Offer *offer, int is_settle, X402Reply *out, char *raw_dst, size_t raw_cap,
                            size_t *raw_len) {
  static int curl_inited = 0;
  char url[X402_URL_MAX + 32];
  size_t req_cap = X402_HEADER_MAX + 2048;
  char *req_buf = NULL;
  size_t req_len = 0;
  CurlBuf cb;
  CURL *eh = NULL;
  struct curl_slist *hdrs = NULL;
  CURLcode cc;
  long http_code = 0;
  X402Result res;
  if (raw_len != NULL) *raw_len = 0;
  if (raw_dst != NULL && raw_cap > 0) raw_dst[0] = '\0';
  if (out == NULL) {
    return X402_UPSTREAM;
  }
  memset(out, 0, sizeof *out);
  if (offer == NULL || payment_json == NULL || payment_len == 0 ||
      !build_endpoint_url(base_url, endpoint, url, sizeof url)) {
    return set_reply(out, X402_UPSTREAM, "bad_input");
  }
  req_buf = (char *)malloc(req_cap);
  cb.buf = (char *)malloc(X402_REPLY_MAX + 1);
  cb.len = 0;
  cb.cap = X402_REPLY_MAX;
  cb.overflow = 0;
  if (req_buf == NULL || cb.buf == NULL) {
    free(req_buf);
    free(cb.buf);
    return set_reply(out, X402_UPSTREAM, "oom");
  }
  if (!x402_facilitator_body(payment_json, payment_len, offer, req_buf, req_cap, &req_len)) {
    free(req_buf);
    free(cb.buf);
    return set_reply(out, X402_UPSTREAM, "bad_body");
  }
  if (!curl_inited) {
    if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK) {
      free(req_buf);
      free(cb.buf);
      return set_reply(out, X402_UPSTREAM, "curl_init");
    }
    curl_inited = 1;
  }
  eh = curl_easy_init();
  if (eh == NULL) {
    free(req_buf);
    free(cb.buf);
    return set_reply(out, X402_UPSTREAM, "curl_init");
  }
  hdrs = curl_slist_append(hdrs, "Content-Type: application/json");
  hdrs = curl_slist_append(hdrs, "Accept: application/json");
  hdrs = curl_slist_append(hdrs, "Expect:");
  if (hdrs == NULL) {
    curl_easy_cleanup(eh);
    free(req_buf);
    free(cb.buf);
    return set_reply(out, X402_UPSTREAM, "oom");
  }
  curl_easy_setopt(eh, CURLOPT_URL, url);
  curl_easy_setopt(eh, CURLOPT_POST, 1L);
  curl_easy_setopt(eh, CURLOPT_POSTFIELDS, req_buf);
  curl_easy_setopt(eh, CURLOPT_POSTFIELDSIZE_LARGE, (curl_off_t)req_len);
  curl_easy_setopt(eh, CURLOPT_HTTPHEADER, hdrs);
  curl_easy_setopt(eh, CURLOPT_FOLLOWLOCATION, 0L);
  curl_easy_setopt(eh, CURLOPT_MAXREDIRS, 0L);
  curl_easy_setopt(eh, CURLOPT_TIMEOUT, 30L);
  curl_easy_setopt(eh, CURLOPT_CONNECTTIMEOUT, 10L);
  curl_easy_setopt(eh, CURLOPT_NOSIGNAL, 1L);
  curl_easy_setopt(eh, CURLOPT_NOPROGRESS, 1L);
  curl_easy_setopt(eh, CURLOPT_NOPROXY, "127.0.0.1,localhost");
#ifdef CURLOPT_PROTOCOLS_STR
  curl_easy_setopt(eh, CURLOPT_PROTOCOLS_STR, "http,https");
#else
  curl_easy_setopt(eh, CURLOPT_PROTOCOLS, (long)(CURLPROTO_HTTP | CURLPROTO_HTTPS));
#endif
  curl_easy_setopt(eh, CURLOPT_WRITEFUNCTION, curl_write_cb);
  curl_easy_setopt(eh, CURLOPT_WRITEDATA, &cb);
  cc = curl_easy_perform(eh);
  curl_easy_getinfo(eh, CURLINFO_RESPONSE_CODE, &http_code);
  curl_slist_free_all(hdrs);
  curl_easy_cleanup(eh);
  free(req_buf);
  if (cb.overflow) {
    free(cb.buf);
    return set_reply(out, X402_UPSTREAM, "reply_too_large");
  }
  if (cc != CURLE_OK) {
    free(cb.buf);
    return set_reply(out, X402_UPSTREAM, cc == CURLE_OPERATION_TIMEDOUT ? "timeout" : "transport");
  }
  if (http_code != 200L) {
    free(cb.buf);
    return set_reply(out, X402_UPSTREAM, "http_status");
  }
  cb.buf[cb.len] = '\0';
  res = is_settle ? x402_settle_parse(cb.buf, cb.len, out) : x402_verify_parse(cb.buf, cb.len, out);
  if (is_settle && res == X402_PAID && strcmp(out->network, offer->network) != 0) {
    free(cb.buf);
    out->transaction[0] = '\0';
    out->network[0] = '\0';
    return set_reply(out, X402_UPSTREAM, "network");
  }
  if (is_settle && res == X402_PAID && raw_dst != NULL) {
    if (cb.len + 1 > raw_cap) {
      free(cb.buf);
      out->transaction[0] = '\0';
      out->network[0] = '\0';
      return set_reply(out, X402_UPSTREAM, "reply_too_large");
    }
    memcpy(raw_dst, cb.buf, cb.len + 1);
    if (raw_len != NULL) *raw_len = cb.len;
  }
  free(cb.buf);
  return res;
}

X402Result x402_verify(const char *base_url, const char *payment_json, size_t payment_len, const X402Offer *offer,
                       X402Reply *out) {
  return x402_call(base_url, "/verify", payment_json, payment_len, offer, 0, out, NULL, 0, NULL);
}

X402Result x402_settle(const char *base_url, const char *payment_json, size_t payment_len, const X402Offer *offer,
                       X402Reply *out) {
  return x402_call(base_url, "/settle", payment_json, payment_len, offer, 1, out, NULL, 0, NULL);
}

X402Result x402_settle_raw(const char *base_url, const char *payment_json, size_t payment_len, const X402Offer *offer,
                           X402Reply *out, char *raw_dst, size_t raw_cap, size_t *raw_len) {
  return x402_call(base_url, "/settle", payment_json, payment_len, offer, 1, out, raw_dst, raw_cap, raw_len);
}
