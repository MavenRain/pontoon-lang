/* servetool: the test tool of `langc serve` (S17a). Mode --unit runs the
   checks of the x402 wire part. It opens no socket. It has no address
   literal: make_runtime_addr makes each test address at run time (OI-5). */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "jsonin.h"
#include "serve/b64.h"
#include "serve/x402.h"

#define TOOL_ARENA_BYTES ((size_t)8 << 20)
#define TOOL_URL "http://127.0.0.1:8402/v1/tools/build"
#define UNIT_CHECKS 6

/* NEED records a condition that is false in the check that contains it. */
#define NEED(cond)                                  \
  do {                                              \
    if (!(cond)) {                                  \
      printf("  line %d: %s\n", __LINE__, #cond);   \
      ok = 0;                                       \
    }                                               \
  } while (0)

static void make_runtime_addr(char out[X402_ADDRESS_LEN + 1], char digit) {
  size_t i;
  out[0] = '0';
  out[1] = 'x';
  for (i = 2; i < X402_ADDRESS_LEN; i++) {
    out[i] = digit;
  }
  out[X402_ADDRESS_LEN] = '\0';
}

static int json_str_is(const JsonValue *obj, const char *key, const char *want) {
  const char *s = json_get_string(json_member(obj, key));
  return s != NULL && strcmp(s, want) == 0;
}

static int json_u64_is(const JsonValue *obj, const char *key, uint64_t want) {
  const JsonValue *v = json_member(obj, key);
  char text[24];
  snprintf(text, sizeof text, "%llu", (unsigned long long)want);
  return v != NULL && v->kind == JSON_NUMBER && strcmp(v->text, text) == 0;
}

/* One parsed JSON object. doc_close releases its memory. */
typedef struct {
  Arena arena;
  JsonValue root;
  int ok;
} Doc;

static void doc_open(Doc *doc, const char *text, size_t len) {
  Diag diag;
  arena_init(&doc->arena, TOOL_ARENA_BYTES);
  diag_init(&diag);
  doc->ok = json_parse(&doc->arena, text, len, &doc->root, &diag) && doc->root.kind == JSON_OBJECT;
}

static void doc_close(Doc *doc) {
  arena_release(&doc->arena);
}

static int make_offer(X402Offer *offer, const char *tool, uint64_t cents, const char *pay_to) {
  return x402_offer_init(offer, x402_network_find("base-sepolia"), x402_tool_find(tool), pay_to, cents, NULL, NULL) ==
         X402_OFFER_OK;
}

/* requirements_match returns 1 when req is the PaymentRequirements object
   of offer. */
static int requirements_match(const JsonValue *req, const X402Offer *offer) {
  const JsonValue *extra;
  if (req == NULL || req->kind != JSON_OBJECT) {
    return 0;
  }
  extra = json_member(req, "extra");
  if (extra == NULL || extra->kind != JSON_OBJECT) {
    return 0;
  }
  return json_str_is(req, "scheme", "exact") && json_str_is(req, "network", offer->network) &&
         json_str_is(req, "amount", offer->amount) && json_str_is(req, "asset", offer->asset) &&
         json_str_is(req, "payTo", offer->pay_to) && json_u64_is(req, "maxTimeoutSeconds", 60) &&
         json_str_is(extra, "name", offer->eip712_name) && json_str_is(extra, "version", offer->eip712_version);
}

/* ---- check 1: Base64 ---- */

static int b64_round(const char *raw, const char *padded) {
  char enc[64];
  char bare[64];
  unsigned char dec[64];
  size_t raw_len = strlen(raw);
  size_t bare_len;
  size_t n = 0;
  size_t m = 0;
  if (!b64_encode((const unsigned char *)raw, raw_len, enc, sizeof enc, &n) || n != strlen(padded) ||
      strcmp(enc, padded) != 0) {
    return 0;
  }
  if (!b64_decode(padded, n, dec, sizeof dec, &m) || m != raw_len || memcmp(dec, raw, m) != 0) {
    return 0;
  }
  bare_len = n;
  while (bare_len > 0 && padded[bare_len - 1] == '=') {
    bare_len--;
  }
  memcpy(bare, padded, bare_len);
  m = 0;
  return b64_decode(bare, bare_len, dec, sizeof dec, &m) && m == raw_len && memcmp(dec, raw, m) == 0;
}

static int b64_refused(const char *text) {
  unsigned char dec[64];
  size_t m = 0;
  return !b64_decode(text, strlen(text), dec, sizeof dec, &m);
}

static int unit_base64(void) {
  static const char *const raw[7] = {"", "f", "fo", "foo", "foob", "fooba", "foobar"};
  static const char *const enc[7] = {"", "Zg==", "Zm8=", "Zm9v", "Zm9vYg==", "Zm9vYmE=", "Zm9vYmFy"};
  static const char *const bad[14] = {"Z",    "Zh==", "Zm9=", "Zg=",   "Zm9v=", "Zg==Zg==", "Zm-v",
                                      "Zm_v", "Zm v", "====", "Zg===", "Zm8==", "Zh",       "Zm9"};
  unsigned char bytes[256];
  unsigned char back[256];
  char text[512];
  size_t n = 0;
  size_t m = 0;
  size_t i;
  int ok = 1;
  for (i = 0; i < 7; i++) {
    NEED(b64_round(raw[i], enc[i]));
  }
  for (i = 0; i < 14; i++) {
    NEED(b64_refused(bad[i]));
  }
  for (i = 0; i < 256; i++) {
    bytes[i] = (unsigned char)i;
  }
  NEED(b64_encode(bytes, 256, text, sizeof text, &n) && n == 344 && n == strlen(text));
  NEED(b64_decode(text, n, back, sizeof back, &m) && m == 256 && memcmp(back, bytes, 256) == 0);
  NEED(!b64_decode(text, n, back, 255, &m));
  NEED(!b64_encode(bytes, 3, text, 4, &n));
  NEED(b64_encode(bytes, 3, text, 5, &n) && n == 4);
  NEED(b64_encoded_len(0) == 0 && b64_encoded_len(1) == 4 && b64_encoded_len(3) == 4 && b64_encoded_len(4) == 8);
  NEED(b64_encoded_len(SIZE_MAX) == SIZE_MAX);
  NEED(b64_decoded_max(4) >= 3 && b64_decoded_max(3) >= 2 && b64_decoded_max(2) >= 1);
  return ok;
}

/* ---- check 2: networks, tools, tiers, addresses, URLs, offers ---- */

static int offer_status_is(const char *net, const char *pay_to, uint64_t cents, const char *asset, const char *name,
                           X402OfferStatus want) {
  X402Offer offer;
  return x402_offer_init(&offer, x402_network_find(net), x402_tool_find("check"), pay_to, cents, asset, name) == want;
}

static int unit_networks_and_tiers(void) {
  static const char *const names[X402_TOOL_COUNT] = {"check", "fmt",    "explain", "list-base", "show-law", "eval",
                                                     "report", "build", "t2",      "t3",        "t4"};
  static const uint64_t want[X402_TOOL_COUNT] = {2, 2, 2, 2, 2, 2, 2, 7, 19, 19, 19};
  static const char *const good_url[4] = {"https://x402.org/facilitator", "http://127.0.0.1:8402",
                                          "http://localhost:1/", "https://a-b.example:65535/v2/x402"};
  static const char *const bad_url[15] = {"",           "ftp://a",        "http://",         "http://a?b=1",
                                          "http://a#f", "http://u@a",     "http://a:0",      "http://a:65536",
                                          "http://a:",  "http://[::1]:80", "http://a b",     "https//a",
                                          "http://a/b c", "http://a:80x", "http://a:999999"};
  X402Prices prices = {{2, 7, 19}};
  X402Prices bad_prices = {{0, 7, 21}};
  const X402Network *base = x402_network_find("base");
  const X402Network *sep = x402_network_find("base-sepolia");
  char addr[X402_ADDRESS_LEN + 1];
  char other[X402_ADDRESS_LEN + 1];
  X402Offer offer;
  uint64_t cents = 0;
  uint64_t atomic = 0;
  size_t i;
  int ok = 1;
  make_runtime_addr(addr, 'a');
  make_runtime_addr(other, 'B');
  NEED(x402_network_count() == 2 && x402_network_at(2) == NULL && x402_network_at(0) == base &&
       x402_network_at(1) == sep);
  NEED(base != NULL && base->id == X402_NET_BASE && x402_network_find("eip155:8453") == base && base->asset == NULL &&
       base->eip712_name == NULL && strcmp(base->eip712_version, "2") == 0);
  NEED(sep != NULL && sep->id == X402_NET_BASE_SEPOLIA && x402_network_find("eip155:84532") == sep &&
       x402_address_ok(sep->asset) && strcmp(sep->eip712_name, "USDC") == 0 && strcmp(sep->eip712_version, "2") == 0);
  NEED(x402_network_find("ethereum") == NULL && x402_network_find("") == NULL && x402_network_find(NULL) == NULL &&
       x402_network_find("Base") == NULL);
  NEED(x402_tool_count() == X402_TOOL_COUNT && x402_tool_at(X402_TOOL_COUNT) == NULL &&
       x402_tool_find("drift") == NULL && x402_tool_find(NULL) == NULL);
  for (i = 0; i < X402_TOOL_COUNT; i++) {
    const X402ToolSpec *tool = x402_tool_at(i);
    NEED(tool != NULL && strcmp(tool->name, names[i]) == 0 && x402_tool_find(names[i]) == tool &&
         x402_tool_cents(&prices, tool, &cents) && cents == want[i]);
  }
  NEED(!x402_tool_cents(&bad_prices, x402_tool_find("check"), &cents));
  NEED(!x402_tool_cents(&bad_prices, x402_tool_find("t2"), &cents));
  NEED(x402_tool_cents(&bad_prices, x402_tool_find("build"), &cents) && cents == 7);
  NEED(x402_cents_to_atomic(1, &atomic) && atomic == 10000);
  NEED(x402_cents_to_atomic(20, &atomic) && atomic == 200000);
  NEED(!x402_cents_to_atomic(0, &atomic) && !x402_cents_to_atomic(21, &atomic));
  NEED(x402_address_ok(addr) && x402_address_ok(other) && !x402_address_ok(NULL) && !x402_address_ok("0x12"));
  addr[41] = 'g';
  NEED(!x402_address_ok(addr));
  addr[41] = 'a';
  addr[1] = 'X';
  NEED(!x402_address_ok(addr));
  addr[1] = 'x';
  for (i = 0; i < 4; i++) {
    NEED(x402_facilitator_url_ok(good_url[i]));
  }
  for (i = 0; i < 15; i++) {
    NEED(!x402_facilitator_url_ok(bad_url[i]));
  }
  NEED(!x402_facilitator_url_ok(NULL));
  NEED(offer_status_is("nope", addr, 1, NULL, NULL, X402_OFFER_BAD_INPUT));
  NEED(offer_status_is("base-sepolia", "0x12", 1, NULL, NULL, X402_OFFER_BAD_PAY_TO));
  NEED(offer_status_is("base-sepolia", addr, 0, NULL, NULL, X402_OFFER_BAD_CENTS));
  NEED(offer_status_is("base-sepolia", addr, 21, NULL, NULL, X402_OFFER_BAD_CENTS));
  NEED(offer_status_is("base-sepolia", addr, 1, other, NULL, X402_OFFER_ASSET_FIXED));
  NEED(offer_status_is("base-sepolia", addr, 1, NULL, "USDC", X402_OFFER_ASSET_FIXED));
  NEED(offer_status_is("base", addr, 1, NULL, NULL, X402_OFFER_ASSET_NEEDED));
  NEED(offer_status_is("base", addr, 1, other, NULL, X402_OFFER_ASSET_NEEDED));
  NEED(offer_status_is("base", addr, 1, NULL, "USD Coin", X402_OFFER_ASSET_NEEDED));
  NEED(offer_status_is("base", addr, 1, "0xzz", "USD Coin", X402_OFFER_BAD_ASSET));
  NEED(offer_status_is("base", addr, 1, other, "", X402_OFFER_BAD_ASSET_NAME));
  NEED(offer_status_is("base", addr, 1, other, "USD\tCoin", X402_OFFER_BAD_ASSET_NAME));
  NEED(x402_offer_init(&offer, base, x402_tool_find("t4"), addr, 20, other, "USD Coin") == X402_OFFER_OK &&
       strcmp(offer.network, "eip155:8453") == 0 && strcmp(offer.asset, other) == 0 &&
       strcmp(offer.pay_to, addr) == 0 && strcmp(offer.eip712_name, "USD Coin") == 0 &&
       strcmp(offer.amount, "200000") == 0 && strcmp(offer.tool, "t4") == 0 && offer.cents == 20);
  NEED(sep != NULL && make_offer(&offer, "check", 1, addr) && strcmp(offer.network, "eip155:84532") == 0 &&
       strcmp(offer.asset, sep->asset) == 0 && strcmp(offer.amount, "10000") == 0 &&
       strcmp(offer.eip712_name, "USDC") == 0 && strcmp(offer.eip712_version, "2") == 0);
  return ok;
}

/* ---- check 3: the 402 challenge (body and PAYMENT-REQUIRED header) ---- */

static int unit_challenge_402(void) {
  static char long_url[5001];
  char pay_to[X402_ADDRESS_LEN + 1];
  char back[X402_BODY_MAX];
  char small[32];
  char text[1024];
  X402Offer offer;
  X402Challenge ch;
  Doc doc;
  const JsonValue *res;
  const JsonValue *accepts;
  size_t n = 0;
  int ok = 1;
  make_runtime_addr(pay_to, '7');
  if (!make_offer(&offer, "build", 5, pay_to)) {
    return 0;
  }
  NEED(strcmp(offer.amount, "50000") == 0);
  NEED(x402_build_challenge(&offer, TOOL_URL, NULL, NULL, &ch));
  NEED(ch.header_len == strlen(ch.header) && ch.body_len == strlen(ch.body) && ch.header_len > 20);
  NEED(strncmp(ch.header, "PAYMENT-REQUIRED: ", 18) == 0);
  NEED(ch.header_len > 20 && strcmp(ch.header + ch.header_len - 2, "\r\n") == 0);
  NEED(ch.header_len > 20 && b64_decode(ch.header + 18, ch.header_len - 20, (unsigned char *)back, sizeof back, &n) &&
       n == ch.body_len && memcmp(back, ch.body, n) == 0);
  doc_open(&doc, ch.body, ch.body_len);
  NEED(doc.ok);
  if (doc.ok) {
    res = json_member(&doc.root, "resource");
    accepts = json_member(&doc.root, "accepts");
    NEED(json_u64_is(&doc.root, "x402Version", 2) && json_str_is(&doc.root, "error", "payment required"));
    NEED(res != NULL && res->kind == JSON_OBJECT && json_str_is(res, "url", TOOL_URL) &&
         json_str_is(res, "description", "pontoon-lang build tool") &&
         json_str_is(res, "mimeType", "application/json"));
    NEED(accepts != NULL && accepts->kind == JSON_ARRAY && accepts->count == 1 &&
         requirements_match(accepts->first, &offer));
  }
  doc_close(&doc);
  /* Untrusted text: a quote and a backslash get an escape; a control byte
     becomes '?'. */
  NEED(x402_build_challenge(&offer, "http://h/x", "say \"hi\"\n", "bad \\ pay\t", &ch));
  doc_open(&doc, ch.body, ch.body_len);
  NEED(doc.ok && json_str_is(&doc.root, "error", "bad \\ pay?"));
  if (doc.ok) {
    res = json_member(&doc.root, "resource");
    NEED(res != NULL && res->kind == JSON_OBJECT && json_str_is(res, "description", "say \"hi\"?"));
  }
  doc_close(&doc);
  NEED(!x402_requirements_json(&offer, small, sizeof small, &n));
  NEED(!x402_required_json(&offer, "http://h/x", NULL, NULL, small, sizeof small, &n));
  NEED(x402_requirements_json(&offer, text, sizeof text, &n) && n == strlen(text));
  memset(long_url, 'a', sizeof long_url - 1);
  long_url[sizeof long_url - 1] = '\0';
  NEED(!x402_build_challenge(&offer, long_url, NULL, NULL, &ch) && ch.body_len == 0 && ch.header_len == 0);
  return ok;
}

/* ---- check 4: the local check of a PAYMENT-SIGNATURE value ---- */

/* The parts of a test PaymentPayload. VERSION and TIMEOUT are JSON text.
   METHOD is NULL when there is no assetTransferMethod member. */
typedef struct {
  const char *version;
  const char *scheme;
  const char *network;
  const char *amount;
  const char *asset;
  const char *pay_to;
  const char *timeout;
  const char *name;
  const char *eip_version;
  const char *method;
} PayParts;

static PayParts parts_of(const X402Offer *offer) {
  PayParts p;
  p.version = "2";
  p.scheme = "exact";
  p.network = offer->network;
  p.amount = offer->amount;
  p.asset = offer->asset;
  p.pay_to = offer->pay_to;
  p.timeout = "60";
  p.name = offer->eip712_name;
  p.eip_version = offer->eip712_version;
  p.method = NULL;
  return p;
}

static int pay_header(const PayParts *p, char *hdr, size_t cap, size_t *hdr_len) {
  char json[2048];
  char method[96] = "";
  int n;
  if (p->method != NULL) {
    snprintf(method, sizeof method, ",\"assetTransferMethod\":\"%s\"", p->method);
  }
  n = snprintf(json, sizeof json,
               "{\"x402Version\":%s,\"accepted\":{\"scheme\":\"%s\",\"network\":\"%s\",\"amount\":\"%s\","
               "\"asset\":\"%s\",\"payTo\":\"%s\",\"maxTimeoutSeconds\":%s,\"extra\":{\"name\":\"%s\","
               "\"version\":\"%s\"%s}},\"payload\":{\"signature\":\"0x01\",\"authorization\":{}}}",
               p->version, p->scheme, p->network, p->amount, p->asset, p->pay_to, p->timeout, p->name, p->eip_version,
               method);
  if (n <= 0 || (size_t)n >= sizeof json) {
    return 0;
  }
  return b64_encode((const unsigned char *)json, (size_t)n, hdr, cap, hdr_len);
}

/* pay_reason_is returns 1 when the check refuses the payload with the
   reason want. A NULL want is: the check accepts the payload. */
static int pay_reason_is(const PayParts *p, const X402Offer *offer, const char *want) {
  char hdr[4096];
  char out[4096];
  char why[32];
  size_t hl = 0;
  size_t ol = 0;
  int got;
  if (!pay_header(p, hdr, sizeof hdr, &hl)) {
    return 0;
  }
  got = x402_payment_check(hdr, hl, offer, out, sizeof out, &ol, why, sizeof why);
  return want == NULL ? got : (!got && strcmp(why, want) == 0);
}

static int raw_reason_is(const char *text, const X402Offer *offer, const char *want) {
  char hdr[1024];
  char out[1024];
  char why[32];
  size_t hl = 0;
  size_t ol = 0;
  if (!b64_encode((const unsigned char *)text, strlen(text), hdr, sizeof hdr, &hl)) {
    return 0;
  }
  return !x402_payment_check(hdr, hl, offer, out, sizeof out, &ol, why, sizeof why) && strcmp(why, want) == 0;
}

static int unit_payment_check(void) {
  char pay_to[X402_ADDRESS_LEN + 1];
  char other[X402_ADDRESS_LEN + 1];
  char upper[X402_ADDRESS_LEN + 1];
  char hdr[4096];
  char out[4096];
  char body[8192];
  char why[32];
  X402Offer offer;
  PayParts p;
  PayParts q;
  Doc doc;
  const JsonValue *pp;
  size_t hl = 0;
  size_t ol = 0;
  size_t bare;
  size_t n = 0;
  int ok = 1;
  make_runtime_addr(pay_to, 'c');
  make_runtime_addr(other, 'd');
  make_runtime_addr(upper, 'C');
  if (!make_offer(&offer, "build", 5, pay_to)) {
    return 0;
  }
  p = parts_of(&offer);
  NEED(pay_header(&p, hdr, sizeof hdr, &hl));
  NEED(x402_payment_check(hdr, hl, &offer, out, sizeof out, &ol, why, sizeof why) && why[0] == '\0' &&
       ol == strlen(out));
  NEED(x402_facilitator_body(out, ol, &offer, body, sizeof body, &n) && n == strlen(body));
  doc_open(&doc, body, n);
  NEED(doc.ok && json_u64_is(&doc.root, "x402Version", 2));
  if (doc.ok) {
    pp = json_member(&doc.root, "paymentPayload");
    NEED(requirements_match(json_member(&doc.root, "paymentRequirements"), &offer));
    NEED(pp != NULL && pp->kind == JSON_OBJECT && json_u64_is(pp, "x402Version", 2) &&
         requirements_match(json_member(pp, "accepted"), &offer));
  }
  doc_close(&doc);
  NEED(!x402_facilitator_body(out, ol, &offer, body, 64, &n));
  /* Text without the '=' padding is a correct value too. */
  bare = hl;
  while (bare > 0 && hdr[bare - 1] == '=') {
    bare--;
  }
  NEED(x402_payment_check(hdr, bare, &offer, out, sizeof out, &ol, why, sizeof why));
  NEED(!x402_payment_check(hdr, hl, &offer, out, 8, &ol, why, sizeof why) && strcmp(why, "bad_base64") == 0);
  NEED(!x402_payment_check("!!!!", 4, &offer, out, sizeof out, &ol, why, sizeof why) &&
       strcmp(why, "bad_base64") == 0);
  NEED(!x402_payment_check("", 0, &offer, out, sizeof out, &ol, why, sizeof why) && strcmp(why, "bad_header") == 0);
  NEED(!x402_payment_check(hdr, X402_HEADER_MAX + 1, &offer, out, sizeof out, &ol, why, sizeof why) &&
       strcmp(why, "bad_header") == 0);
  q = p;
  q.method = "eip3009";
  NEED(pay_reason_is(&q, &offer, NULL));
  q.method = "permit2";
  NEED(pay_reason_is(&q, &offer, "transfer_method"));
  q = p;
  q.version = "1";
  NEED(pay_reason_is(&q, &offer, "bad_version"));
  q.version = "\"2\"";
  NEED(pay_reason_is(&q, &offer, "bad_version"));
  q.version = "2.0";
  NEED(pay_reason_is(&q, &offer, "bad_version"));
  q = p;
  q.amount = "50001";
  NEED(pay_reason_is(&q, &offer, "accepted_amount"));
  q.amount = "49999";
  NEED(pay_reason_is(&q, &offer, "accepted_amount"));
  q.amount = "050000";
  NEED(pay_reason_is(&q, &offer, "accepted_amount"));
  q = p;
  q.pay_to = other;
  NEED(pay_reason_is(&q, &offer, "accepted_pay_to"));
  q.pay_to = upper;
  NEED(pay_reason_is(&q, &offer, "accepted_pay_to"));
  q = p;
  q.asset = other;
  NEED(pay_reason_is(&q, &offer, "accepted_asset"));
  q = p;
  q.network = "eip155:8453";
  NEED(pay_reason_is(&q, &offer, "accepted_network"));
  q = p;
  q.scheme = "upto";
  NEED(pay_reason_is(&q, &offer, "accepted_scheme"));
  q = p;
  q.timeout = "61";
  NEED(pay_reason_is(&q, &offer, "accepted_timeout"));
  q.timeout = "\"60\"";
  NEED(pay_reason_is(&q, &offer, "accepted_timeout"));
  q = p;
  q.name = "USD Coin";
  NEED(pay_reason_is(&q, &offer, "accepted_extra"));
  q = p;
  q.eip_version = "1";
  NEED(pay_reason_is(&q, &offer, "accepted_extra"));
  NEED(raw_reason_is("[1]", &offer, "bad_json"));
  NEED(raw_reason_is("{", &offer, "bad_json"));
  NEED(raw_reason_is("{\"accepted\":{},\"payload\":{}}", &offer, "bad_version"));
  NEED(raw_reason_is("{\"x402Version\":2,\"accepted\":{}}", &offer, "bad_payload"));
  NEED(raw_reason_is("{\"x402Version\":2,\"accepted\":{},\"payload\":[]}", &offer, "bad_payload"));
  NEED(raw_reason_is("{\"x402Version\":2,\"payload\":{}}", &offer, "bad_accepted"));
  NEED(raw_reason_is("{\"x402Version\":2,\"accepted\":[],\"payload\":{}}", &offer, "bad_accepted"));
  NEED(raw_reason_is("{\"x402Version\":2,\"accepted\":{},\"payload\":{}}", &offer, "accepted_scheme"));
  return ok;
}

/* ---- check 5: the selection of the PAYMENT-SIGNATURE field ---- */

static X402Header hdr_of(const char *name, const char *value) {
  X402Header h;
  h.name = name;
  h.name_len = strlen(name);
  h.value = value;
  h.value_len = strlen(value);
  return h;
}

static int unit_header_select(void) {
  X402Header hs[3];
  const char *val = "x";
  size_t len = 9;
  int ok = 1;
  hs[0] = hdr_of("Content-Type", "application/json");
  hs[1] = hdr_of("X-PAYMENT", "abc");
  hs[2] = hdr_of("PAYMENT-SIGNATURES", "abc");
  NEED(x402_select_payment_header(hs, 3, &val, &len) == X402_HDR_NONE && val == NULL && len == 0);
  hs[2] = hdr_of("PAYMENT-SIGNATUR", "abc");
  NEED(x402_select_payment_header(hs, 3, &val, &len) == X402_HDR_NONE && val == NULL && len == 0);
  hs[1] = hdr_of("payment-signature", "abc");
  NEED(x402_select_payment_header(hs, 2, &val, &len) == X402_HDR_ONE && val == hs[1].value && len == 3);
  hs[1] = hdr_of("Payment-Signature", "abcd");
  NEED(x402_select_payment_header(hs, 2, &val, &len) == X402_HDR_ONE && val == hs[1].value && len == 4);
  hs[0] = hdr_of("PAYMENT-SIGNATURE", "a");
  hs[1] = hdr_of("Content-Type", "application/json");
  hs[2] = hdr_of("payment-signature", "b");
  NEED(x402_select_payment_header(hs, 3, &val, &len) == X402_HDR_DUP && val == NULL && len == 0);
  NEED(x402_select_payment_header(hs, 2, &val, &len) == X402_HDR_ONE && val == hs[0].value && len == 1);
  hs[2] = hdr_of("PAYMENT-SIGNATURE", "a");
  NEED(x402_select_payment_header(hs, 3, &val, &len) == X402_HDR_DUP && val == NULL && len == 0);
  NEED(x402_select_payment_header(hs, 0, &val, &len) == X402_HDR_NONE && val == NULL);
  NEED(x402_select_payment_header(NULL, 3, &val, &len) == X402_HDR_NONE && val == NULL);
  return ok;
}

/* ---- check 6: the readers of the facilitator replies ---- */

static int reply_is(int settle, const char *text, X402Result want, const char *reason) {
  X402Reply r;
  X402Result got = settle ? x402_settle_parse(text, strlen(text), &r) : x402_verify_parse(text, strlen(text), &r);
  return got == want && r.result == want && strcmp(r.reason, reason) == 0;
}

static int unit_reply_parsers(void) {
  static char big[65538];
  static const char good[] =
    "{\"success\":true,\"transaction\":\"0xabc123\",\"network\":\"eip155:84532\",\"payer\":\"0x01\"}";
  static const char start[] = "{\"isValid\":true}";
  char text[256];
  char rs[101];
  X402Reply r;
  int ok = 1;
  NEED(reply_is(0, "{\"isValid\":true}", X402_PAID, ""));
  NEED(reply_is(0, "{\"isValid\":true,\"payer\":\"0x01\"}", X402_PAID, ""));
  NEED(reply_is(0, "{\"isValid\":false,\"invalidReason\":\"invalid_exact_evm_payload_signature\"}", X402_REFUSED,
                "invalid_exact_evm_payload_signature"));
  NEED(reply_is(0, "{\"isValid\":false}", X402_REFUSED, ""));
  NEED(reply_is(0, "{\"isValid\":false,\"invalidReason\":\"a<b>\\\"c\"}", X402_REFUSED, "a_b__c"));
  NEED(reply_is(0, "{\"isValid\":\"true\"}", X402_UPSTREAM, "contract"));
  NEED(reply_is(0, "{\"isValid\":1}", X402_UPSTREAM, "contract"));
  NEED(reply_is(0, "{}", X402_UPSTREAM, "contract"));
  NEED(reply_is(0, "{\"success\":true}", X402_UPSTREAM, "contract"));
  NEED(reply_is(0, "[true]", X402_UPSTREAM, "bad_json"));
  NEED(reply_is(0, "{\"isValid\":true", X402_UPSTREAM, "bad_json"));
  NEED(reply_is(0, "", X402_UPSTREAM, "bad_json"));
  memset(rs, 'r', sizeof rs - 1);
  rs[sizeof rs - 1] = '\0';
  snprintf(text, sizeof text, "{\"isValid\":false,\"invalidReason\":\"%s\"}", rs);
  NEED(x402_verify_parse(text, strlen(text), &r) == X402_REFUSED && strlen(r.reason) == X402_REASON_MAX - 1);
  NEED(x402_settle_parse(good, strlen(good), &r) == X402_PAID && strcmp(r.transaction, "0xabc123") == 0 &&
       strcmp(r.network, "eip155:84532") == 0 && r.reason[0] == '\0');
  NEED(reply_is(1, "{\"success\":true,\"transaction\":\"0xabc123\"}", X402_UPSTREAM, "contract"));
  NEED(reply_is(1, "{\"success\":true,\"transaction\":\"0xabc123\",\"network\":\"\"}", X402_UPSTREAM, "contract"));
  NEED(reply_is(1, "{\"success\":true,\"transaction\":\"\",\"network\":\"eip155:84532\"}", X402_UPSTREAM, "contract"));
  NEED(reply_is(1, "{\"success\":true,\"network\":\"eip155:84532\"}", X402_UPSTREAM, "contract"));
  NEED(reply_is(1, "{\"success\":true,\"transaction\":\"0x ab\",\"network\":\"eip155:84532\"}", X402_UPSTREAM,
                "contract"));
  NEED(reply_is(1, "{\"success\":true,\"transaction\":7,\"network\":\"eip155:84532\"}", X402_UPSTREAM, "contract"));
  NEED(reply_is(1, "{\"success\":1,\"transaction\":\"0xabc123\",\"network\":\"eip155:84532\"}", X402_UPSTREAM,
                "contract"));
  NEED(reply_is(1, "{\"isValid\":true}", X402_UPSTREAM, "contract"));
  NEED(reply_is(1,
                "{\"success\":false,\"errorReason\":\"unexpected_settle_error\",\"transaction\":\"\","
                "\"network\":\"eip155:84532\"}",
                X402_REFUSED, "unexpected_settle_error"));
  NEED(reply_is(1, "{\"success\":false}", X402_REFUSED, ""));
  NEED(reply_is(1, "not json", X402_UPSTREAM, "bad_json"));
  /* The limit of a reply body is X402_REPLY_MAX bytes, inclusive. */
  memset(big, ' ', sizeof big);
  memcpy(big, start, sizeof start - 1);
  big[X402_REPLY_MAX] = '\0';
  NEED(x402_verify_parse(big, X402_REPLY_MAX, &r) == X402_PAID);
  big[X402_REPLY_MAX] = ' ';
  big[X402_REPLY_MAX + 1] = '\0';
  NEED(x402_verify_parse(big, X402_REPLY_MAX + 1, &r) == X402_UPSTREAM && strcmp(r.reason, "bad_json") == 0);
  return ok;
}

static int check_report(const char *name, int ok) {
  printf("%s %s\n", ok ? "ok  " : "FAIL", name);
  return ok ? 1 : 0;
}

static int run_unit(void) {
  int passed = 0;
  passed += check_report("unit_base64", unit_base64());
  passed += check_report("unit_networks_and_tiers", unit_networks_and_tiers());
  passed += check_report("unit_challenge_402", unit_challenge_402());
  passed += check_report("unit_payment_check", unit_payment_check());
  passed += check_report("unit_header_select", unit_header_select());
  passed += check_report("unit_reply_parsers", unit_reply_parsers());
  printf("serve unit: %d of %d\n", passed, UNIT_CHECKS);
  return passed == UNIT_CHECKS ? 0 : 1;
}

int main(int argc, char **argv) {
  if (argc == 2 && strcmp(argv[1], "--unit") == 0) {
    return run_unit();
  }
  fprintf(stderr, "usage: servetool --unit\n");
  return 2;
}
