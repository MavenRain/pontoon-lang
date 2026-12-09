/* servetool: the test tool of `langc serve` (S17a). Mode --unit runs the
   checks of the x402 wire part. It opens no socket. It has no address
   literal: make_runtime_addr makes each test address at run time (OI-5). */
#define _POSIX_C_SOURCE 200809L
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "jsonin.h"
#include "serve/b64.h"
#include "serve/child.h"
#include "serve/http.h"
#include "serve/prices.h"
#include "serve/x402.h"

#define TOOL_ARENA_BYTES ((size_t)8 << 20)
#define TOOL_URL "http://127.0.0.1:8402/v1/tools/build"
#define UNIT_CHECKS 10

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

/* ---- checks 7..10: HTTP parser, JSON normalizer, count log and binary lookup (S17b1) ---- */

static int unit_normalize_json(void) {
  int ok = 1;
  char a[] = "{\r\n  \"a\": 1,\n  \"b\": \"ok\"\r\n}";
  char b[] = "{\"a\":\"bad\nline\"}";
  char c[] = "  \t\r\n ";
  char d[] = {'{', '\0', '}'};
  NEED(serve_normalize_json(a, sizeof a - 1) == 1);
  NEED(strchr(a, '\r') == NULL && strchr(a, '\n') == NULL);
  {
    Doc doc;
    doc_open(&doc, a, sizeof a - 1);
    NEED(doc.ok && json_str_is(&doc.root, "b", "ok"));
    doc_close(&doc);
  }
  NEED(serve_normalize_json(b, sizeof b - 1) == 1);
  NEED(memchr(b, '\x01', sizeof b - 1) != NULL);
  {
    Doc doc;
    doc_open(&doc, b, sizeof b - 1);
    NEED(!doc.ok);
    doc_close(&doc);
  }
  NEED(serve_normalize_json(c, sizeof c - 1) == 0);
  NEED(serve_normalize_json(d, sizeof d) == 0);
  NEED(serve_normalize_json(a, 0) == 0);
  return ok;
}

static int unit_http_parse_head(void) {
  static const char good[] =
    "POST /v1/tools/check HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Type: application/json; charset=utf-8\r\n"
    "Content-Length: 2\r\nPayment-Signature: abc\r\n\r\n";
  static const char dup_sig[] =
    "POST /v1/tools/check HTTP/1.1\r\nPAYMENT-SIGNATURE: a\r\npayment-signature: b\r\n\r\n";
  static const char bad_ver[] = "GET /health HTTP/2.0\r\n\r\n";
  static const char bad_dot[] = "GET /v1/../health HTTP/1.1\r\n\r\n";
  static const char bad_q[] = "GET /health?x=1 HTTP/1.1\r\n\r\n";
  static const char dup_cl[] = "POST /mcp HTTP/1.1\r\nContent-Length: 2\r\nContent-Length: 2\r\n\r\n";
  static const char fold[] = "GET /health HTTP/1.1\r\n Host: x\r\n\r\n";
  char many[4096];
  size_t pos = 0;
  ServeHead h;
  int ok = 1;
  NEED(serve_http_parse_head(good, sizeof good - 1, &h) == 0);
  NEED(strcmp(h.method, "POST") == 0 && strcmp(h.target, "/v1/tools/check") == 0);
  NEED(h.has_len && h.content_len == 2 && serve_http_type_is_json(&h));
  NEED(h.sig != NULL && h.sig_len == 3 && memcmp(h.sig, "abc", 3) == 0);
  NEED(serve_http_parse_head(dup_sig, sizeof dup_sig - 1, &h) == 400);
  NEED(serve_http_parse_head(bad_ver, sizeof bad_ver - 1, &h) == 505);
  NEED(serve_http_parse_head(bad_dot, sizeof bad_dot - 1, &h) == 400);
  NEED(serve_http_parse_head(bad_q, sizeof bad_q - 1, &h) == 400);
  NEED(serve_http_parse_head(dup_cl, sizeof dup_cl - 1, &h) == 400);
  NEED(serve_http_parse_head(fold, sizeof fold - 1, &h) == 400);
  pos += (size_t)snprintf(many + pos, sizeof many - pos, "GET /health HTTP/1.1\r\n");
  for (int i = 0; i < SERVE_HEADER_COUNT_MAX + 1; i++) {
    pos += (size_t)snprintf(many + pos, sizeof many - pos, "X-H-%d: v\r\n", i);
  }
  pos += (size_t)snprintf(many + pos, sizeof many - pos, "\r\n");
  NEED(serve_http_parse_head(many, pos, &h) == 431);
  NEED(strcmp(serve_http_reason(200), "OK") == 0 && strcmp(serve_http_reason(402), "Payment Required") == 0 &&
       strcmp(serve_http_reason(503), "Service Unavailable") == 0 &&
       strcmp(serve_http_reason(599), "Internal Server Error") == 0);
  return ok;
}

static int unit_count_line(void) {
  static const char want[] =
    "1\tGET\t/health\t-\t200\tfree\t0\n"
    "2\tPOST\t/v1/tools/t2\tt2\t200\tsettled\t20\n";
  char *buf = NULL;
  size_t len = 0;
  FILE *mem = open_memstream(&buf, &len);
  int ok = mem != NULL;
  if (mem != NULL) {
    NEED(serve_count_line(mem, 1, "GET", "/health", "-", 200, "free", 0));
    NEED(serve_count_line(mem, 2, "POST", "/v1/tools/t2", "t2", 200, "settled", 20));
    NEED(fclose(mem) == 0);
    NEED(len == sizeof want - 1 && memcmp(buf, want, len) == 0);
  }
  free(buf);
  return ok;
}

static int unit_sibling_path(void) {
  char dir[SERVE_WORKDIR_MAX];
  char binary[SERVE_WORKDIR_MAX + 32];
  char want[SERVE_WORKDIR_MAX + 32];
  char got[SERVE_WORKDIR_MAX + 32];
  char cwd[4096];
  const char *old_path = getenv("PATH");
  char *saved_path = old_path != NULL ? strdup(old_path) : NULL;
  int ok = 1;
  if ((old_path != NULL && saved_path == NULL) || getcwd(cwd, sizeof cwd) == NULL ||
      !serve_workdir_make("/tmp", dir, sizeof dir)) {
    free(saved_path);
    return 0;
  }
  snprintf(binary, sizeof binary, "%s/runner", dir);
  snprintf(want, sizeof want, "%s/langc", dir);
  int fd = open(binary, O_WRONLY | O_CREAT | O_EXCL, 0700);
  NEED(fd >= 0);
  if (fd >= 0) NEED(close(fd) == 0);
  NEED(serve_sibling_path(binary, "langc", got, sizeof got) && strcmp(got, want) == 0);
  NEED(!serve_sibling_path(binary, "langc", got, 4));
  NEED(setenv("PATH", dir, 1) == 0);
  NEED(serve_sibling_path("runner", "langc", got, sizeof got) && strcmp(got, want) == 0);
  NEED(chmod(binary, 0600) == 0);
  NEED(!serve_sibling_path("runner", "langc", got, sizeof got));
  NEED(chmod(binary, 0700) == 0);
  NEED(setenv("PATH", "", 1) == 0);
  if (chdir(dir) == 0) {
    NEED(serve_sibling_path("runner", "langc", got, sizeof got) && strcmp(got, "./langc") == 0);
    NEED(chdir(cwd) == 0);
  } else {
    ok = 0;
  }
  NEED((saved_path != NULL ? setenv("PATH", saved_path, 1) : unsetenv("PATH")) == 0);
  free(saved_path);
  NEED(unlink(binary) == 0);
  NEED(rmdir(dir) == 0);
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
  passed += check_report("unit_normalize_json", unit_normalize_json());
  passed += check_report("unit_http_parse_head", unit_http_parse_head());
  passed += check_report("unit_count_line", unit_count_line());
  passed += check_report("unit_sibling_path", unit_sibling_path());
  printf("serve unit: %d of %d\n", passed, UNIT_CHECKS);
  return passed == UNIT_CHECKS ? 0 : 1;
}


/* ---- S17a2: --stub (10 checks) and --prices (6 checks) ---- */

#define STUB_CHECKS 10
#define PRICES_CHECKS 6

static long long tool_now_ms(void) {
  struct timeval tv;
  gettimeofday(&tv, NULL);
  return (long long)tv.tv_sec * 1000LL + (long long)(tv.tv_usec / 1000);
}

static void sleep_ms(int ms) {
  struct timespec ts;
  ts.tv_sec = ms / 1000;
  ts.tv_nsec = (long)(ms % 1000) * 1000000L;
  nanosleep(&ts, NULL);
}

typedef struct {
  pid_t pid;
  int out_fd;
  unsigned port;
  char url[64];
} StubProc;

static int reap_pid(pid_t pid, int timeout_ms, int *status_out) {
  long long deadline = tool_now_ms() + (long long)timeout_ms;
  for (;;) {
    pid_t r = waitpid(pid, status_out, WNOHANG);
    if (r == pid) {
      return 1;
    }
    if (r < 0) {
      if (errno == EINTR) {
        continue;
      }
      return 0;
    }
    if (tool_now_ms() >= deadline) {
      return 0;
    }
    sleep_ms(10);
  }
}

static void kill_stub(StubProc *sp) {
  int st = 0;
  if (sp->out_fd >= 0) {
    close(sp->out_fd);
    sp->out_fd = -1;
  }
  if (sp->pid > 0) {
    kill(sp->pid, SIGTERM);
    if (!reap_pid(sp->pid, 2000, &st)) {
      kill(sp->pid, SIGKILL);
      (void)waitpid(sp->pid, &st, 0);
    }
    sp->pid = -1;
  }
}

static int read_line_timeout(int fd, char *dst, size_t cap, int timeout_ms) {
  long long deadline = tool_now_ms() + (long long)timeout_ms;
  size_t len = 0;
  if (cap < 2) {
    return 0;
  }
  while (len + 1 < cap) {
    long long rem = deadline - tool_now_ms();
    struct pollfd p;
    int pr;
    char ch;
    ssize_t n;
    if (rem <= 0) {
      return 0;
    }
    p.fd = fd;
    p.events = POLLIN;
    p.revents = 0;
    pr = poll(&p, 1, rem > 500 ? 500 : (int)rem);
    if (pr < 0) {
      if (errno == EINTR) {
        continue;
      }
      return 0;
    }
    if (pr == 0) {
      continue;
    }
    n = read(fd, &ch, 1);
    if (n < 0) {
      if (errno == EINTR) {
        continue;
      }
      return 0;
    }
    if (n == 0) {
      break;
    }
    if (ch == '\n') {
      dst[len] = '\0';
      return 1;
    }
    dst[len++] = ch;
  }
  dst[len] = '\0';
  return len > 0;
}

static int start_stub(StubProc *sp, const char *stub_bin, const char *max_req) {
  int pfd[2];
  pid_t pid;
  char line[128];
  unsigned port = 0;
  memset(sp, 0, sizeof *sp);
  sp->pid = -1;
  sp->out_fd = -1;
  if (pipe(pfd) != 0) {
    return 0;
  }
  pid = fork();
  if (pid < 0) {
    close(pfd[0]);
    close(pfd[1]);
    return 0;
  }
  if (pid == 0) {
    int devnull;
    char *argv[6];
    int k = 0;
    close(pfd[0]);
    if (dup2(pfd[1], STDOUT_FILENO) < 0) {
      _exit(126);
    }
    close(pfd[1]);
    devnull = open("/dev/null", O_RDWR);
    if (devnull >= 0) {
      (void)dup2(devnull, STDIN_FILENO);
      (void)dup2(devnull, STDERR_FILENO);
      if (devnull > STDERR_FILENO) {
        close(devnull);
      }
    }
    argv[k++] = (char *)stub_bin;
    argv[k++] = (char *)"--port";
    argv[k++] = (char *)"0";
    if (max_req != NULL) {
      argv[k++] = (char *)"--max-requests";
      argv[k++] = (char *)max_req;
    }
    argv[k] = NULL;
    execv(stub_bin, argv);
    _exit(127);
  }
  close(pfd[1]);
  sp->pid = pid;
  sp->out_fd = pfd[0];
  if (!read_line_timeout(sp->out_fd, line, sizeof line, 5000) ||
      sscanf(line, "listening http://127.0.0.1:%u", &port) != 1 || port == 0 || port > 65535u) {
    kill_stub(sp);
    return 0;
  }
  sp->port = port;
  snprintf(sp->url, sizeof sp->url, "http://127.0.0.1:%u", port);
  return 1;
}

static int wait_stub_exit(StubProc *sp, int timeout_ms, int *exit_code) {
  int st = 0;
  if (sp->pid <= 0) {
    return 0;
  }
  if (!reap_pid(sp->pid, timeout_ms, &st)) {
    return 0;
  }
  sp->pid = -1;
  if (sp->out_fd >= 0) {
    close(sp->out_fd);
    sp->out_fd = -1;
  }
  if (!WIFEXITED(st)) {
    return 0;
  }
  *exit_code = WEXITSTATUS(st);
  return 1;
}

static int http_get_local(unsigned port, const char *path, int *status_out, char *body, size_t body_cap,
                          size_t *body_len) {
  int fd;
  struct sockaddr_in sa;
  char req[256];
  int rlen;
  char raw[4096];
  size_t raw_len = 0;
  size_t sent = 0;
  const char *sep;
  int code = 0;
  size_t blen;
  fd = socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) {
    return 0;
  }
  memset(&sa, 0, sizeof sa);
  sa.sin_family = AF_INET;
  sa.sin_port = htons((uint16_t)port);
  if (inet_pton(AF_INET, "127.0.0.1", &sa.sin_addr) != 1 ||
      connect(fd, (struct sockaddr *)&sa, sizeof sa) != 0) {
    close(fd);
    return 0;
  }
  rlen = snprintf(req, sizeof req, "GET %s HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n", path);
  if (rlen <= 0 || (size_t)rlen >= sizeof req) {
    close(fd);
    return 0;
  }
  while (sent < (size_t)rlen) {
    ssize_t n = write(fd, req + sent, (size_t)rlen - sent);
    if (n <= 0) {
      close(fd);
      return 0;
    }
    sent += (size_t)n;
  }
  while (raw_len + 1 < sizeof raw) {
    ssize_t n = read(fd, raw + raw_len, sizeof raw - 1 - raw_len);
    if (n < 0) {
      if (errno == EINTR) {
        continue;
      }
      close(fd);
      return 0;
    }
    if (n == 0) {
      break;
    }
    raw_len += (size_t)n;
  }
  close(fd);
  raw[raw_len] = '\0';
  if (sscanf(raw, "HTTP/1.%*d %d", &code) != 1) {
    return 0;
  }
  sep = strstr(raw, "\r\n\r\n");
  if (sep == NULL) {
    return 0;
  }
  sep += 4;
  blen = raw_len - (size_t)(sep - raw);
  if (blen + 1 > body_cap) {
    return 0;
  }
  memcpy(body, sep, blen);
  body[blen] = '\0';
  *status_out = code;
  *body_len = blen;
  return 1;
}

static int check_stats(unsigned port, uint64_t want_v, uint64_t want_s, uint64_t want_n) {
  int code = 0;
  char body[512];
  size_t blen = 0;
  Doc doc;
  int ok;
  if (!http_get_local(port, "/stats", &code, body, sizeof body, &blen) || code != 200) {
    return 0;
  }
  doc_open(&doc, body, blen);
  ok = doc.ok && json_u64_is(&doc.root, "verify_calls", want_v) && json_u64_is(&doc.root, "settle_calls", want_s) &&
       json_u64_is(&doc.root, "settled_nonces", want_n);
  doc_close(&doc);
  return ok;
}

static int make_payment_json(const X402Offer *offer, const char *sig, const char *from, const char *nonce,
                             const char *val, char *dst, size_t cap, size_t *out_len) {
  char acc[1024];
  size_t acc_len = 0;
  int n;
  if (!x402_requirements_json(offer, acc, sizeof acc, &acc_len)) {
    return 0;
  }
  n = snprintf(dst, cap,
               "{\"x402Version\":2,\"accepted\":%s,\"payload\":{\"signature\":\"%s\","
               "\"authorization\":{\"from\":\"%s\",\"nonce\":\"%s\",\"value\":\"%s\"}}}",
               acc, sig, from, nonce, val);
  if (n <= 0 || (size_t)n >= cap) {
    return 0;
  }
  *out_len = (size_t)n;
  return 1;
}

static int bind_closed_port(unsigned *port_out) {
  int fd;
  struct sockaddr_in sa;
  socklen_t slen = (socklen_t)sizeof sa;
  fd = socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) {
    return 0;
  }
  memset(&sa, 0, sizeof sa);
  sa.sin_family = AF_INET;
  sa.sin_port = htons(0);
  if (inet_pton(AF_INET, "127.0.0.1", &sa.sin_addr) != 1 || bind(fd, (struct sockaddr *)&sa, slen) != 0 ||
      getsockname(fd, (struct sockaddr *)&sa, &slen) != 0) {
    close(fd);
    return 0;
  }
  *port_out = (unsigned)ntohs(sa.sin_port);
  close(fd);
  return *port_out > 0;
}

static int start_oneshot_http(const char *raw_reply, unsigned *port_out, pid_t *pid_out) {
  int lfd;
  struct sockaddr_in sa;
  socklen_t slen = (socklen_t)sizeof sa;
  pid_t pid;
  lfd = socket(AF_INET, SOCK_STREAM, 0);
  if (lfd < 0) {
    return 0;
  }
  memset(&sa, 0, sizeof sa);
  sa.sin_family = AF_INET;
  sa.sin_port = htons(0);
  if (inet_pton(AF_INET, "127.0.0.1", &sa.sin_addr) != 1 || bind(lfd, (struct sockaddr *)&sa, slen) != 0 ||
      listen(lfd, 4) != 0 || getsockname(lfd, (struct sockaddr *)&sa, &slen) != 0) {
    close(lfd);
    return 0;
  }
  *port_out = (unsigned)ntohs(sa.sin_port);
  pid = fork();
  if (pid < 0) {
    close(lfd);
    return 0;
  }
  if (pid == 0) {
    struct pollfd p;
    int cfd;
    char req[4096];
    size_t rlen = strlen(raw_reply);
    size_t sent = 0;
    p.fd = lfd;
    p.events = POLLIN;
    p.revents = 0;
    if (poll(&p, 1, 5000) > 0) {
      cfd = accept(lfd, NULL, NULL);
      if (cfd >= 0) {
        (void)read(cfd, req, sizeof req);
        while (sent < rlen) {
          ssize_t n = write(cfd, raw_reply + sent, rlen - sent);
          if (n <= 0) {
            break;
          }
          sent += (size_t)n;
        }
        close(cfd);
      }
    }
    close(lfd);
    _exit(0);
  }
  close(lfd);
  *pid_out = pid;
  return 1;
}

static int is_tx_hex64(const char *s) {
  size_t i;
  if (s == NULL || strlen(s) != 66 || s[0] != '0' || s[1] != 'x') {
    return 0;
  }
  for (i = 2; i < 66; i++) {
    char c = s[i];
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) {
      return 0;
    }
  }
  return 1;
}

static int run_stub(const char *stub_bin) {
  StubProc sp;
  X402Offer offer;
  char pay_to[X402_ADDRESS_LEN + 1];
  char payer[X402_ADDRESS_LEN + 1];
  char pjson[2048];
  size_t plen = 0;
  X402Reply rep;
  int passed = 0;
  int ok;

  make_runtime_addr(pay_to, '1');
  make_runtime_addr(payer, '2');
  if (!make_offer(&offer, "build", 5, pay_to)) {
    printf("FAIL stub_setup: offer init failed\n");
    return 1;
  }
  if (!start_stub(&sp, stub_bin, NULL)) {
    printf("FAIL stub_setup: cannot start %s\n", stub_bin);
    return 1;
  }

  /* 1. health and initial stats */
  ok = 1;
  {
    int code = 0;
    char body[256];
    size_t blen = 0;
    Doc doc;
    NEED(http_get_local(sp.port, "/health", &code, body, sizeof body, &blen) && code == 200);
    doc_open(&doc, body, blen);
    NEED(doc.ok && json_str_is(&doc.root, "status", "ok") && json_str_is(&doc.root, "stub", "x402"));
    doc_close(&doc);
    NEED(check_stats(sp.port, 0, 0, 0));
  }
  passed += check_report("stub_health_and_stats", ok);

  /* 2. verify is read-only (2 calls on same nonce, 0 spent) */
  ok = 1;
  NEED(make_payment_json(&offer, "0xok1", payer, "nonce-1", offer.amount, pjson, sizeof pjson, &plen));
  NEED(x402_verify(sp.url, pjson, plen, &offer, &rep) == X402_PAID && rep.result == X402_PAID && rep.reason[0] == '\0');
  NEED(x402_verify(sp.url, pjson, plen, &offer, &rep) == X402_PAID && rep.result == X402_PAID);
  NEED(check_stats(sp.port, 2, 0, 0));
  passed += check_report("stub_verify_readonly", ok);

  /* 3. settle succeeds with tx hash, matching network and raw settle JSON */
  ok = 1;
  {
    char raw[1024];
    size_t raw_len = 0;
    Doc doc;
    NEED(x402_settle_raw(sp.url, pjson, plen, &offer, &rep, raw, sizeof raw, &raw_len) == X402_PAID &&
         rep.result == X402_PAID && is_tx_hex64(rep.transaction) && strcmp(rep.network, offer.network) == 0 &&
         rep.reason[0] == '\0' && raw_len > 0);
    doc_open(&doc, raw, raw_len);
    NEED(doc.ok && json_str_is(&doc.root, "transaction", rep.transaction) &&
         json_str_is(&doc.root, "network", offer.network));
    doc_close(&doc);
  }
  NEED(check_stats(sp.port, 2, 1, 1));
  passed += check_report("stub_settle_ok", ok);

  /* 4. replay refused on both verify and settle (kills M11) */
  ok = 1;
  NEED(x402_verify(sp.url, pjson, plen, &offer, &rep) == X402_REFUSED && strcmp(rep.reason, "replay") == 0);
  NEED(x402_settle(sp.url, pjson, plen, &offer, &rep) == X402_REFUSED && strcmp(rep.reason, "replay") == 0);
  NEED(check_stats(sp.port, 3, 2, 1));
  passed += check_report("stub_replay_refused", ok);

  /* 5. bad signature refused */
  ok = 1;
  NEED(make_payment_json(&offer, "0xbad1", payer, "nonce-2", offer.amount, pjson, sizeof pjson, &plen));
  NEED(x402_verify(sp.url, pjson, plen, &offer, &rep) == X402_REFUSED && strcmp(rep.reason, "invalid_signature") == 0);
  passed += check_report("stub_bad_sig", ok);

  /* 6. fail-settle: verify passes, settle refuses, nonce stays unspent */
  ok = 1;
  NEED(make_payment_json(&offer, "0xfailsettle1", payer, "nonce-3", offer.amount, pjson, sizeof pjson, &plen));
  NEED(x402_verify(sp.url, pjson, plen, &offer, &rep) == X402_PAID);
  NEED(x402_settle(sp.url, pjson, plen, &offer, &rep) == X402_REFUSED && strcmp(rep.reason, "settlement_failed") == 0);
  NEED(x402_verify(sp.url, pjson, plen, &offer, &rep) == X402_PAID);
  passed += check_report("stub_settle_fail", ok);

  /* 7. wrong authorization value refused */
  ok = 1;
  NEED(make_payment_json(&offer, "0xok2", payer, "nonce-4", "10000", pjson, sizeof pjson, &plen));
  NEED(x402_verify(sp.url, pjson, plen, &offer, &rep) == X402_REFUSED && strcmp(rep.reason, "insufficient_funds") == 0);
  passed += check_report("stub_wrong_amount", ok);

  /* 8. non-200 HTTP 500, 302 redirect, and settle network mismatch refused (kills M6) */
  ok = 1;
  NEED(make_payment_json(&offer, "0xhttp500a", payer, "nonce-5", offer.amount, pjson, sizeof pjson, &plen));
  NEED(x402_verify(sp.url, pjson, plen, &offer, &rep) == X402_UPSTREAM && strcmp(rep.reason, "http_status") == 0);
  NEED(x402_settle(sp.url, pjson, plen, &offer, &rep) == X402_UPSTREAM && strcmp(rep.reason, "http_status") == 0);
  {
    unsigned one_port = 0;
    pid_t one_pid = -1;
    int one_st = 0;
    char one_url[64];
    const char *bad_net_resp =
        "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: 68\r\nConnection: close\r\n\r\n"
        "{\"success\":true,\"transaction\":\"0xabc123\",\"network\":\"eip155:8453\"}   ";
    const char *redir_resp =
        "HTTP/1.1 302 Found\r\nLocation: http://127.0.0.1:1/verify\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
    NEED(start_oneshot_http(bad_net_resp, &one_port, &one_pid));
    if (one_pid > 0) {
      snprintf(one_url, sizeof one_url, "http://127.0.0.1:%u", one_port);
      NEED(x402_settle(one_url, pjson, plen, &offer, &rep) == X402_UPSTREAM && strcmp(rep.reason, "network") == 0 &&
           rep.transaction[0] == '\0' && rep.network[0] == '\0');
      (void)reap_pid(one_pid, 2000, &one_st);
    }
    one_pid = -1;
    NEED(start_oneshot_http(redir_resp, &one_port, &one_pid));
    if (one_pid > 0) {
      snprintf(one_url, sizeof one_url, "http://127.0.0.1:%u", one_port);
      NEED(x402_verify(one_url, pjson, plen, &offer, &rep) == X402_UPSTREAM &&
           strcmp(rep.reason, "http_status") == 0);
      (void)reap_pid(one_pid, 2000, &one_st);
    }
  }
  passed += check_report("stub_http500_refused", ok);

  /* 9. reply cap edges: 65536 passes, 65537 fails (kills M7) */
  ok = 1;
  NEED(make_payment_json(&offer, "0xexactcap1", payer, "nonce-6", offer.amount, pjson, sizeof pjson, &plen));
  NEED(x402_verify(sp.url, pjson, plen, &offer, &rep) == X402_PAID);
  NEED(make_payment_json(&offer, "0xovercap1", payer, "nonce-7", offer.amount, pjson, sizeof pjson, &plen));
  NEED(x402_verify(sp.url, pjson, plen, &offer, &rep) == X402_UPSTREAM && strcmp(rep.reason, "reply_too_large") == 0);
  passed += check_report("stub_reply_cap_edges", ok);

  kill_stub(&sp);

  /* 10. unreachable port, bad url scheme, and --max-requests exit */
  ok = 1;
  {
    unsigned closed_port = 0;
    char dead_url[64];
    StubProc sp2;
    int code = 0;
    char body[256];
    size_t blen = 0;
    int exit_rc = -1;
    NEED(bind_closed_port(&closed_port));
    snprintf(dead_url, sizeof dead_url, "http://127.0.0.1:%u", closed_port);
    NEED(make_payment_json(&offer, "0xok3", payer, "nonce-8", offer.amount, pjson, sizeof pjson, &plen));
    NEED(x402_verify(dead_url, pjson, plen, &offer, &rep) == X402_UPSTREAM && strcmp(rep.reason, "transport") == 0);
    NEED(x402_verify("ftp://127.0.0.1/x", pjson, plen, &offer, &rep) == X402_UPSTREAM &&
         strcmp(rep.reason, "bad_input") == 0);
    NEED(start_stub(&sp2, stub_bin, "2"));
    if (sp2.pid > 0) {
      NEED(http_get_local(sp2.port, "/health", &code, body, sizeof body, &blen) && code == 200);
      NEED(http_get_local(sp2.port, "/health", &code, body, sizeof body, &blen) && code == 200);
      NEED(wait_stub_exit(&sp2, 5000, &exit_rc) && exit_rc == 0);
      if (sp2.pid > 0) {
        kill_stub(&sp2);
      }
    }
  }
  passed += check_report("stub_unreachable_and_maxreq", ok);

  printf("serve stub: %d of %d\n", passed, STUB_CHECKS);
  return passed == STUB_CHECKS ? 0 : 1;
}

static int copy_file_bytes(const char *src, const char *dst) {
  FILE *in = fopen(src, "rb");
  FILE *out;
  char buf[4096];
  size_t n;
  if (in == NULL) {
    return 0;
  }
  out = fopen(dst, "wb");
  if (out == NULL) {
    fclose(in);
    return 0;
  }
  while ((n = fread(buf, 1, sizeof buf, in)) > 0) {
    if (fwrite(buf, 1, n, out) != n) {
      fclose(in);
      fclose(out);
      return 0;
    }
  }
  fclose(in);
  return fclose(out) == 0;
}

static int parse_ok_is(const char *json, uint64_t a, uint64_t b, uint64_t c) {
  X402Prices p;
  char err[128];
  return prices_parse_replay_json(json, strlen(json), &p, err, sizeof err) && p.cents[0] == a && p.cents[1] == b &&
         p.cents[2] == c;
}

static int parse_refused(const char *json) {
  X402Prices p;
  char err[128];
  err[0] = '\0';
  return !prices_parse_replay_json(json, strlen(json), &p, err, sizeof err) && err[0] != '\0' && p.cents[0] == 0;
}

static int run_prices(const char *pontoond_path, const char *module_path, const char *fixtures_dir) {
  char path_gen[PRICES_PATH_MAX];
  char path_am[PRICES_PATH_MAX];
  char path_one[PRICES_PATH_MAX];
  char path_bad[PRICES_PATH_MAX];
  X402Prices p;
  char err[160];
  int passed = 0;
  int ok;

  snprintf(path_gen, sizeof path_gen, "%s/prices-genesis.log", fixtures_dir);
  snprintf(path_am, sizeof path_am, "%s/prices-amend.log", fixtures_dir);
  snprintf(path_one, sizeof path_one, "%s/prices-one.log", fixtures_dir);
  snprintf(path_bad, sizeof path_bad, "%s/prices-bad.log", fixtures_dir);

  /* 1. JSON parser unit checks (kills M8, M9) */
  ok = 1;
  NEED(parse_ok_is("{\"verdict\":\"accept\",\"governance\":{\"cur\":{\"prices\":[1,5,20]},\"next\":{\"prices\":[2,6,15]}}}",
                   2, 6, 15));
  NEED(parse_ok_is("{\"verdict\":\"accept\",\"governance\":{\"next\":{\"prices\":[1,1,20]}}}", 1, 1, 20));
  NEED(parse_refused("{\"verdict\":\"accept\",\"governance\":{\"next\":{\"prices\":[]}}}"));
  NEED(parse_refused("{\"verdict\":\"accept\",\"governance\":{\"next\":{\"prices\":[5]}}}"));
  NEED(parse_refused("{\"verdict\":\"accept\",\"governance\":{\"next\":{\"prices\":[1,5]}}}"));
  NEED(parse_refused("{\"verdict\":\"accept\",\"governance\":{\"next\":{\"prices\":[1,5,10,20]}}}"));
  NEED(parse_refused("{\"verdict\":\"accept\",\"governance\":{\"next\":{\"prices\":[0,5,20]}}}"));
  NEED(parse_refused("{\"verdict\":\"accept\",\"governance\":{\"next\":{\"prices\":[1,5,21]}}}"));
  NEED(parse_refused("{\"verdict\":\"accept\",\"governance\":{\"next\":{\"prices\":[-1,5,20]}}}"));
  NEED(parse_refused("{\"verdict\":\"accept\",\"governance\":{\"next\":{\"prices\":[1.5,5,20]}}}"));
  NEED(parse_refused("{\"verdict\":\"accept\",\"governance\":{\"next\":{\"prices\":[\"1\",5,20]}}}"));
  NEED(parse_refused("{\"verdict\":\"reject\",\"reason\":\"badPrice\",\"governance\":{\"next\":{\"prices\":[1,5,20]}}}"));
  NEED(parse_refused("{\"verdict\":\"accept\",\"governance\":{\"cur\":{\"prices\":[1,5,20]}}}"));
  NEED(parse_refused("{\"verdict\":\"accept\"}"));
  NEED(parse_refused("not json"));
  passed += check_report("prices_json_parser", ok);

  /* 2. live pontoond 3-entry genesis */
  ok = 1;
  NEED(prices_load(pontoond_path, module_path, path_gen, &p, err, sizeof err));
  NEED(p.cents[0] == 1 && p.cents[1] == 5 && p.cents[2] == 20);
  passed += check_report("prices_live_genesis", ok);

  /* 3. live pontoond 3-entry amendment reads governance.next.prices */
  ok = 1;
  NEED(prices_load(pontoond_path, module_path, path_am, &p, err, sizeof err));
  NEED(p.cents[0] == 2 && p.cents[1] == 6 && p.cents[2] == 15);
  passed += check_report("prices_live_amend", ok);

  /* 4. live pontoond 1-entry log refused (kills M8 live) */
  ok = 1;
  err[0] = '\0';
  NEED(!prices_load(pontoond_path, module_path, path_one, &p, err, sizeof err) && err[0] != '\0');
  passed += check_report("prices_live_one_entry_refused", ok);

  /* 5. live pontoond badPrice log refused (kills M9 live) */
  ok = 1;
  err[0] = '\0';
  NEED(!prices_load(pontoond_path, module_path, path_bad, &p, err, sizeof err) && err[0] != '\0');
  passed += check_report("prices_live_bad_price_refused", ok);

  /* 6. stat cache hit, live reload on edit, no stale price on bad or missing file */
  ok = 1;
  {
    const char *tmp = getenv("TMPDIR");
    char tmp_log[PRICES_PATH_MAX];
    PricesCache cache;
    if (tmp == NULL || tmp[0] == '\0') {
      tmp = "/tmp";
    }
    snprintf(tmp_log, sizeof tmp_log, "%s/pontoon-prices-cache-%ld.log", tmp, (long)getpid());
    NEED(copy_file_bytes(path_gen, tmp_log));
    NEED(prices_cache_init(&cache, pontoond_path, module_path, tmp_log, err, sizeof err));
    NEED(cache.valid == 1 && cache.reloads == 1 && cache.prices.cents[0] == 1 && cache.prices.cents[1] == 5 &&
         cache.prices.cents[2] == 20);
    NEED(prices_cache_refresh(&cache, err, sizeof err));
    NEED(cache.reloads == 1);
    NEED(copy_file_bytes(path_am, tmp_log));
    NEED(prices_cache_refresh(&cache, err, sizeof err));
    NEED(cache.valid == 1 && cache.reloads == 2 && cache.prices.cents[0] == 2 && cache.prices.cents[1] == 6 &&
         cache.prices.cents[2] == 15);
    NEED(copy_file_bytes(path_bad, tmp_log));
    NEED(!prices_cache_refresh(&cache, err, sizeof err) && cache.valid == 0 && cache.prices.cents[0] == 0);
    NEED(copy_file_bytes(path_gen, tmp_log));
    NEED(prices_cache_refresh(&cache, err, sizeof err) && cache.valid == 1 && cache.prices.cents[0] == 1 &&
         cache.prices.cents[1] == 5 && cache.prices.cents[2] == 20);
    NEED(unlink(tmp_log) == 0);
    NEED(!prices_cache_refresh(&cache, err, sizeof err) && cache.valid == 0);
    (void)unlink(tmp_log);
  }
  passed += check_report("prices_cache_reload_and_missing", ok);

  printf("serve prices: %d of %d\n", passed, PRICES_CHECKS);
  return passed == PRICES_CHECKS ? 0 : 1;
}

/* ---- S17b2: mock child, HTTP client, --integration and --negative ---- */

#define STARTUP_CHECKS 7
#define ROUTE_CHECKS 13
#define HTTP_CHECKS 9
#define X402_INT_CHECKS 12
#define MCP_INT_CHECKS 6
#define COUNTLOG_CHECKS 2
#define HTTP_RESP_MAX ((size_t)10 << 20)

static int run_mock_mcp_child(void) {
  const char *log_path = getenv("PONTOON_TEST_CHILD_LOG");
  const char *mode = getenv("PONTOON_TEST_CHILD_MODE");
  if (log_path != NULL && log_path[0] != '\0') {
    FILE *f = fopen(log_path, "a");
    if (f != NULL) {
      fputs("called\n", f);
      fclose(f);
    }
  }
  if (mode != NULL && strcmp(mode, "fail") == 0) return 2;
  if (mode != NULL && strcmp(mode, "sleep") == 0) {
    sleep_ms(5000);
    return 0;
  }
  char buf[4096];
  while (fgets(buf, sizeof buf, stdin) != NULL) {
    if (strchr(buf, '\n') != NULL) break;
  }
  fputs("{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{\"content\":[{\"type\":\"text\",\"text\":\"mock-ok\"}],\"isError\":false}}\n",
        stdout);
  fflush(stdout);
  return 0;
}

typedef struct {
  int status;
  char *body;
  size_t body_len;
  char *hdr_required;
  char *hdr_response;
  char hdr_allow[64];
  char hdr_cache[64];
  char hdr_ctype[128];
} HttpResp;

static void http_resp_free(HttpResp *r) {
  free(r->body);
  free(r->hdr_required);
  free(r->hdr_response);
  memset(r, 0, sizeof *r);
}

static int ieq_n(const char *a, size_t n, const char *lower) {
  if (strlen(lower) != n) return 0;
  for (size_t i = 0; i < n; i++) {
    char c = a[i] >= 'A' && a[i] <= 'Z' ? (char)(a[i] - 'A' + 'a') : a[i];
    if (c != lower[i]) return 0;
  }
  return 1;
}

static int http_raw_exchange_ms(unsigned port, const char *req, size_t req_len, int timeout_ms, HttpResp *out) {
  int fd;
  struct sockaddr_in sa;
  size_t cap = 4096;
  size_t raw_len = 0;
  char *raw = NULL;
  size_t sent = 0;
  int wflags;
  memset(out, 0, sizeof *out);
  fd = socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) return 0;
  memset(&sa, 0, sizeof sa);
  sa.sin_family = AF_INET;
  sa.sin_port = htons((uint16_t)port);
  if (inet_pton(AF_INET, "127.0.0.1", &sa.sin_addr) != 1 || connect(fd, (struct sockaddr *)&sa, sizeof sa) != 0) {
    close(fd);
    return 0;
  }
  wflags = fcntl(fd, F_GETFL);
  if (wflags >= 0) (void)fcntl(fd, F_SETFL, wflags | O_NONBLOCK);
  raw = malloc(cap);
  if (raw == NULL) {
    close(fd);
    return 0;
  }
  {
    long long deadline = tool_now_ms() + (long long)timeout_ms;
    int write_done = 0;
    int read_done = 0;
    while (!read_done) {
      long long rem = deadline - tool_now_ms();
      struct pollfd p;
      int pr;
      if (rem <= 0) {
        free(raw);
        close(fd);
        return 0;
      }
      p.fd = fd;
      p.events = (short)(POLLIN | (!write_done ? POLLOUT : 0));
      p.revents = 0;
      pr = poll(&p, 1, rem > 500 ? 500 : (int)rem);
      if (pr < 0) {
        if (errno == EINTR) continue;
        free(raw);
        close(fd);
        return 0;
      }
      if (pr == 0) continue;
      if (!write_done && (p.revents & (POLLOUT | POLLERR | POLLHUP))) {
        ssize_t w = write(fd, req + sent, req_len - sent);
        if (w > 0) {
          sent += (size_t)w;
          if (sent == req_len) write_done = 1;
        } else if (w < 0 && errno != EAGAIN && errno != EINTR) {
          /* Early error reply may close write side before full body is sent. */
          write_done = 1;
        }
      }
      if (p.revents & (POLLIN | POLLHUP | POLLERR)) {
        char chunk[8192];
        ssize_t n = read(fd, chunk, sizeof chunk);
        if (n > 0) {
          if ((size_t)n > HTTP_RESP_MAX - raw_len) {
            free(raw);
            close(fd);
            return 0;
          }
          if (raw_len + (size_t)n + 1 > cap) {
            size_t ncap = cap;
            while (ncap < raw_len + (size_t)n + 1) ncap *= 2;
            char *nr = realloc(raw, ncap);
            if (nr == NULL) {
              free(raw);
              close(fd);
              return 0;
            }
            raw = nr;
            cap = ncap;
          }
          memcpy(raw + raw_len, chunk, (size_t)n);
          raw_len += (size_t)n;
        } else if (n == 0) {
          read_done = 1;
        } else if (errno != EAGAIN && errno != EINTR) {
          read_done = 1;
        }
      }
    }
  }
  close(fd);
  raw[raw_len] = '\0';
  {
    const char *sep = strstr(raw, "\r\n\r\n");
    const char *p;
    const char *hend;
    size_t blen;
    if (sep == NULL || sscanf(raw, "HTTP/1.%*d %d", &out->status) != 1) {
      free(raw);
      return 0;
    }
    hend = sep + 2;
    p = strstr(raw, "\r\n");
    if (p != NULL) p += 2;
    while (p != NULL && p < hend) {
      const char *eol = strstr(p, "\r\n");
      const char *col;
      if (eol == NULL || eol > hend) break;
      col = memchr(p, ':', (size_t)(eol - p));
      if (col != NULL) {
        size_t nlen = (size_t)(col - p);
        const char *v = col + 1;
        size_t vlen = (size_t)(eol - v);
        while (vlen > 0 && (*v == ' ' || *v == '\t')) {
          v++;
          vlen--;
        }
        while (vlen > 0 && (v[vlen - 1] == ' ' || v[vlen - 1] == '\t')) vlen--;
        if (ieq_n(p, nlen, "payment-required")) {
          free(out->hdr_required);
          out->hdr_required = malloc(vlen + 1);
          if (out->hdr_required != NULL) {
            memcpy(out->hdr_required, v, vlen);
            out->hdr_required[vlen] = '\0';
          }
        } else if (ieq_n(p, nlen, "payment-response")) {
          free(out->hdr_response);
          out->hdr_response = malloc(vlen + 1);
          if (out->hdr_response != NULL) {
            memcpy(out->hdr_response, v, vlen);
            out->hdr_response[vlen] = '\0';
          }
        } else if (ieq_n(p, nlen, "allow") && vlen < sizeof out->hdr_allow) {
          memcpy(out->hdr_allow, v, vlen);
          out->hdr_allow[vlen] = '\0';
        } else if (ieq_n(p, nlen, "cache-control") && vlen < sizeof out->hdr_cache) {
          memcpy(out->hdr_cache, v, vlen);
          out->hdr_cache[vlen] = '\0';
        } else if (ieq_n(p, nlen, "content-type") && vlen < sizeof out->hdr_ctype) {
          memcpy(out->hdr_ctype, v, vlen);
          out->hdr_ctype[vlen] = '\0';
        }
      }
      p = eol + 2;
    }
    sep += 4;
    blen = raw_len - (size_t)(sep - raw);
    out->body = malloc(blen + 1);
    if (out->body == NULL) {
      free(raw);
      http_resp_free(out);
      return 0;
    }
    memcpy(out->body, sep, blen);
    out->body[blen] = '\0';
    out->body_len = blen;
  }
  free(raw);
  return 1;
}

static int http_raw_exchange(unsigned port, const char *req, size_t req_len, HttpResp *out) {
  return http_raw_exchange_ms(port, req, req_len, 30000, out);
}

static int http_raw_str(unsigned port, const char *req, HttpResp *out) {
  return http_raw_exchange(port, req, strlen(req), out);
}

static int http_post_json_ms(unsigned port, const char *path, const char *pay_hdr, const char *body, size_t body_len,
                             int timeout_ms, HttpResp *out) {
  size_t hcap = 512 + (pay_hdr != NULL ? strlen(pay_hdr) + 32 : 0);
  char *req = malloc(hcap + body_len + 1);
  int hn;
  int ok;
  if (req == NULL) return 0;
  if (pay_hdr != NULL) {
    hn = snprintf(req, hcap,
                  "POST %s HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Type: application/json\r\n"
                  "Content-Length: %lu\r\nPAYMENT-SIGNATURE: %s\r\nConnection: close\r\n\r\n",
                  path, (unsigned long)body_len, pay_hdr);
  } else {
    hn = snprintf(req, hcap,
                  "POST %s HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Type: application/json\r\n"
                  "Content-Length: %lu\r\nConnection: close\r\n\r\n",
                  path, (unsigned long)body_len);
  }
  if (hn <= 0 || (size_t)hn >= hcap) {
    free(req);
    return 0;
  }
  memcpy(req + hn, body, body_len);
  ok = http_raw_exchange_ms(port, req, (size_t)hn + body_len, timeout_ms, out);
  free(req);
  return ok;
}

static int http_post_json(unsigned port, const char *path, const char *pay_hdr, const char *body, size_t body_len,
                          HttpResp *out) {
  return http_post_json_ms(port, path, pay_hdr, body, body_len, 30000, out);
}

static int make_payment_hdr(const X402Offer *offer, const char *sig, const char *from, const char *nonce,
                            const char *val, char *dst, size_t cap) {
  char pjson[2048];
  size_t plen = 0;
  size_t hlen = 0;
  return make_payment_json(offer, sig, from, nonce, val, pjson, sizeof pjson, &plen) &&
         x402_header_encode(pjson, plen, dst, cap, &hlen);
}

static int check_402_reply(const HttpResp *r, const X402Offer *offer, const char *want_url, const char *want_err) {
  unsigned char dec[X402_BODY_MAX + 1];
  size_t dlen = 0;
  Doc doc;
  int ok;
  if (r->status != 402 || strcmp(r->hdr_cache, "no-store") != 0 || r->hdr_required == NULL) return 0;
  if (!b64_decode(r->hdr_required, strlen(r->hdr_required), dec, sizeof dec - 1, &dlen)) return 0;
  if (dlen != r->body_len || memcmp(dec, r->body, dlen) != 0) return 0;
  doc_open(&doc, r->body, r->body_len);
  ok = doc.ok && json_u64_is(&doc.root, "x402Version", X402_VERSION);
  if (ok && want_err != NULL) ok = json_str_is(&doc.root, "error", want_err);
  if (ok && want_url != NULL) {
    const JsonValue *res = json_member(&doc.root, "resource");
    ok = res != NULL && res->kind == JSON_OBJECT && json_str_is(res, "url", want_url);
  }
  if (ok) {
    const JsonValue *acc = json_member(&doc.root, "accepts");
    ok = acc != NULL && acc->kind == JSON_ARRAY && acc->count == 1 && requirements_match(acc->first, offer);
  }
  doc_close(&doc);
  return ok;
}

static int check_200_receipt(const HttpResp *r, const X402Offer *offer) {
  unsigned char dec[4096];
  size_t dlen = 0;
  Doc doc;
  int ok;
  if (r->status != 200 || r->hdr_response == NULL) return 0;
  if (!b64_decode(r->hdr_response, strlen(r->hdr_response), dec, sizeof dec - 1, &dlen)) return 0;
  dec[dlen] = '\0';
  doc_open(&doc, (const char *)dec, dlen);
  {
    const JsonValue *suc = json_member(&doc.root, "success");
    const char *tx = json_get_string(json_member(&doc.root, "transaction"));
    ok = doc.ok && suc != NULL && suc->kind == JSON_TRUE && is_tx_hex64(tx) &&
         json_str_is(&doc.root, "network", offer->network);
  }
  doc_close(&doc);
  return ok;
}

static int check_path_blocked(const HttpResp *r, int is_mcp) {
  Doc doc;
  int ok;
  if (!is_mcp) {
    if (r->status != 400) return 0;
    doc_open(&doc, r->body, r->body_len);
    ok = doc.ok && json_get_string(json_member(&doc.root, "error")) != NULL;
    doc_close(&doc);
    return ok;
  }
  if (r->status != 200) return 0;
  doc_open(&doc, r->body, r->body_len);
  {
    const JsonValue *e = json_member(&doc.root, "error");
    const JsonValue *code = e != NULL ? json_member(e, "code") : NULL;
    ok = doc.ok && code != NULL && code->kind == JSON_NUMBER && strcmp(code->text, "-32602") == 0;
  }
  doc_close(&doc);
  return ok;
}

static int read_file_all(const char *path, char **out, size_t *out_len) {
  FILE *f = fopen(path, "rb");
  long sz;
  char *buf;
  *out = NULL;
  *out_len = 0;
  if (f == NULL) return 0;
  if (fseek(f, 0, SEEK_END) != 0 || (sz = ftell(f)) < 0 || fseek(f, 0, SEEK_SET) != 0) {
    fclose(f);
    return 0;
  }
  buf = malloc((size_t)sz + 1);
  if (buf == NULL) {
    fclose(f);
    return 0;
  }
  if (sz > 0 && fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
    free(buf);
    fclose(f);
    return 0;
  }
  fclose(f);
  buf[sz] = '\0';
  *out = buf;
  *out_len = (size_t)sz;
  return 1;
}

static int build_source_body(const char *src, size_t src_len, const char *extra_tail, char **out, size_t *out_len) {
  FILE *mem = open_memstream(out, out_len);
  if (mem == NULL) return 0;
  fputs("{\"source\":\"", mem);
  for (size_t i = 0; i < src_len; i++) {
    unsigned char c = (unsigned char)src[i];
    if (c == '"' || c == '\\') {
      fputc('\\', mem);
      fputc((int)c, mem);
    } else if (c == '\n') {
      fputs("\\n", mem);
    } else if (c == '\r') {
      fputs("\\r", mem);
    } else if (c == '\t') {
      fputs("\\t", mem);
    } else {
      fputc((int)c, mem);
    }
  }
  fputc('"', mem);
  if (extra_tail != NULL && extra_tail[0] != '\0') {
    fputc(',', mem);
    fputs(extra_tail, mem);
  }
  fputc('}', mem);
  if (ferror(mem) || fclose(mem) != 0) {
    free(*out);
    *out = NULL;
    return 0;
  }
  return 1;
}

static int decode_result_file(const JsonValue *res_obj, size_t idx, const char *want_name, unsigned char **out_raw,
                              size_t *out_len) {
  const JsonValue *files = json_member(res_obj, "files");
  const JsonValue *item;
  const char *data;
  size_t dcap;
  unsigned char *raw;
  *out_raw = NULL;
  *out_len = 0;
  if (files == NULL || files->kind != JSON_ARRAY || idx >= files->count) return 0;
  item = files->first;
  for (size_t i = 0; i < idx && item != NULL; i++) item = item->next;
  if (item == NULL || item->kind != JSON_OBJECT) return 0;
  if (!json_str_is(item, "name", want_name) || !json_str_is(item, "encoding", "base64")) return 0;
  data = json_get_string(json_member(item, "data"));
  if (data == NULL) return 0;
  dcap = b64_decoded_max(strlen(data)) + 1;
  raw = malloc(dcap > 0 ? dcap : 1);
  if (raw == NULL) return 0;
  if (!b64_decode(data, strlen(data), raw, dcap, out_len)) {
    free(raw);
    return 0;
  }
  *out_raw = raw;
  return 1;
}

static int run_serve_expect_exit2(const char *exe, char *const *argv) {
  int pfd[2];
  pid_t pid;
  char errbuf[512];
  size_t elen = 0;
  int st = 0;
  if (pipe(pfd) != 0) return 0;
  pid = fork();
  if (pid < 0) {
    close(pfd[0]);
    close(pfd[1]);
    return 0;
  }
  if (pid == 0) {
    int devnull = open("/dev/null", O_RDWR);
    close(pfd[0]);
    (void)dup2(pfd[1], STDERR_FILENO);
    close(pfd[1]);
    if (devnull >= 0) {
      (void)dup2(devnull, STDIN_FILENO);
      (void)dup2(devnull, STDOUT_FILENO);
      close(devnull);
    }
    unsetenv("PONTOON_PAY_TO");
    unsetenv("PONTOON_FACILITATOR_URL");
    execv(exe, argv);
    _exit(127);
  }
  close(pfd[1]);
  while (elen + 1 < sizeof errbuf) {
    ssize_t n = read(pfd[0], errbuf + elen, sizeof errbuf - 1 - elen);
    if (n <= 0) break;
    elen += (size_t)n;
  }
  close(pfd[0]);
  errbuf[elen] = '\0';
  if (!reap_pid(pid, 5000, &st)) {
    kill(pid, SIGKILL);
    (void)waitpid(pid, &st, 0);
    return 0;
  }
  return WIFEXITED(st) && WEXITSTATUS(st) == 2 && strstr(errbuf, "USAGE") != NULL;
}

static int start_serve_proc(StubProc *sp, const char *exe, char *const *argv, const char *child_log,
                            const char *child_mode) {
  int pfd[2];
  pid_t pid;
  char line[128];
  unsigned port = 0;
  memset(sp, 0, sizeof *sp);
  sp->pid = -1;
  sp->out_fd = -1;
  if (pipe(pfd) != 0) return 0;
  pid = fork();
  if (pid < 0) {
    close(pfd[0]);
    close(pfd[1]);
    return 0;
  }
  if (pid == 0) {
    int devnull = open("/dev/null", O_RDWR);
    close(pfd[0]);
    (void)dup2(pfd[1], STDOUT_FILENO);
    close(pfd[1]);
    if (devnull >= 0) {
      (void)dup2(devnull, STDIN_FILENO);
      (void)dup2(devnull, STDERR_FILENO);
      close(devnull);
    }
    unsetenv("PONTOON_PAY_TO");
    unsetenv("PONTOON_FACILITATOR_URL");
    unsetenv("PONTOON_TESTNET_PAYMENT");
    if (child_log != NULL) setenv("PONTOON_TEST_CHILD_LOG", child_log, 1);
    if (child_mode != NULL) setenv("PONTOON_TEST_CHILD_MODE", child_mode, 1);
    execv(exe, argv);
    _exit(127);
  }
  close(pfd[1]);
  sp->pid = pid;
  sp->out_fd = pfd[0];
  if (!read_line_timeout(sp->out_fd, line, sizeof line, 10000) ||
      sscanf(line, "listening http://127.0.0.1:%u", &port) != 1 || port == 0 || port > 65535u) {
    kill_stub(sp);
    return 0;
  }
  sp->port = port;
  snprintf(sp->url, sizeof sp->url, "http://127.0.0.1:%u", port);
  return 1;
}

static int check_count_log_file(const char *path, size_t min_lines, const char *pay_to, const char *payer,
                                size_t *out_lines) {
  char *text = NULL;
  size_t len = 0;
  size_t lines = 0;
  unsigned long prev_seq = 0;
  int settled_seen = 0;
  int ok = 1;
  if (!read_file_all(path, &text, &len) || len == 0) {
    free(text);
    return 0;
  }
  if (strstr(text, "0x") != NULL || strstr(text, pay_to) != NULL || strstr(text, payer) != NULL ||
      strstr(text, "PAYMENT") != NULL) {
    free(text);
    return 0;
  }
  {
    const char *p = text;
    const char *end = text + len;
    while (p < end) {
      const char *nl = memchr(p, '\n', (size_t)(end - p));
      char row[256];
      size_t rlen;
      unsigned long seq = 0;
      char method[16];
      char route[64];
      char tool[32];
      int hst = 0;
      char state[32];
      unsigned long cents = 0;
      if (nl == NULL) {
        ok = 0;
        break;
      }
      rlen = (size_t)(nl - p);
      if (rlen == 0 || rlen >= sizeof row) {
        ok = 0;
        break;
      }
      memcpy(row, p, rlen);
      row[rlen] = '\0';
      if (sscanf(row, "%lu\t%15[^\t]\t%63[^\t]\t%31[^\t]\t%d\t%31[^\t]\t%lu", &seq, method, route, tool, &hst, state,
                 &cents) != 7) {
        ok = 0;
        break;
      }
      if (seq != prev_seq + 1) ok = 0;
      prev_seq = seq;
      if (strcmp(state, "settled") == 0) {
        if (cents < 1 || cents > 20) ok = 0;
        settled_seen = 1;
      } else if (strcmp(state, "free") == 0 || strcmp(state, "challenge") == 0 || strcmp(state, "verify_fail") == 0 ||
                 strcmp(state, "settle_fail") == 0 || strcmp(state, "upstream_err") == 0) {
        if (cents != 0) ok = 0;
      } else {
        ok = 0;
      }
      lines++;
      p = nl + 1;
    }
  }
  free(text);
  if (out_lines != NULL) *out_lines = lines;
  return ok && lines >= min_lines && settled_seen;
}

static int run_integration(const char *self_bin, const char *serve_bin, const char *langc_bin, const char *pontoond_bin,
                           const char *stub_bin, const char *t1_wasm, const char *fixtures_dir, const char *domain_lang,
                           const char *count_log) {
  char pay_to[X402_ADDRESS_LEN + 1];
  char payer[X402_ADDRESS_LEN + 1];
  char asset_addr[X402_ADDRESS_LEN + 1];
  char path_gen[PRICES_PATH_MAX];
  char path_am[PRICES_PATH_MAX];
  char path_bad[PRICES_PATH_MAX];
  char path_one[PRICES_PATH_MAX];
  char tmp_price[PRICES_PATH_MAX];
  char tmp_dir[PRICES_PATH_MAX];
  char tmp_clog2[PRICES_PATH_MAX];
  char tmp_child_log[PRICES_PATH_MAX];
  const char *tmp_base = getenv("TMPDIR");
  StubProc stub;
  StubProc srv;
  char *dom_text = NULL;
  size_t dom_len = 0;
  int p_startup = 0;
  int p_routes = 0;
  int p_http = 0;
  int p_x402 = 0;
  int p_mcp = 0;
  int p_clog = 0;
  int ok;
  unsigned nonce_seq = 1;
  uint64_t exp_v = 0;
  uint64_t exp_s = 0;
  uint64_t exp_n = 0;
  size_t main_replies = 0;

  if (tmp_base == NULL || tmp_base[0] == '\0') tmp_base = "/tmp";
  make_runtime_addr(pay_to, '1');
  make_runtime_addr(payer, '2');
  make_runtime_addr(asset_addr, '3');
  snprintf(path_gen, sizeof path_gen, "%s/prices-genesis.log", fixtures_dir);
  snprintf(path_am, sizeof path_am, "%s/prices-amend.log", fixtures_dir);
  snprintf(path_bad, sizeof path_bad, "%s/prices-bad.log", fixtures_dir);
  snprintf(path_one, sizeof path_one, "%s/prices-one.log", fixtures_dir);
  snprintf(tmp_price, sizeof tmp_price, "%s/pontoon-int-price-%ld.log", tmp_base, (long)getpid());
  snprintf(tmp_clog2, sizeof tmp_clog2, "%s/pontoon-int-clog2-%ld.tsv", tmp_base, (long)getpid());
  snprintf(tmp_child_log, sizeof tmp_child_log, "%s/pontoon-int-child-%ld.log", tmp_base, (long)getpid());
  snprintf(tmp_dir, sizeof tmp_dir, "%s", tmp_base);
  (void)unlink(count_log);
  (void)unlink(tmp_clog2);
  (void)unlink(tmp_child_log);
  if (!copy_file_bytes(path_gen, tmp_price) || !read_file_all(domain_lang, &dom_text, &dom_len)) {
    printf("FAIL integration_setup: cannot copy price log or read domain.lang\n");
    free(dom_text);
    return 1;
  }
  if (!start_stub(&stub, stub_bin, NULL)) {
    printf("FAIL integration_setup: cannot start x402stub\n");
    free(dom_text);
    return 1;
  }

  /* ---- Group 1: serve startup (7 of 7) ---- */
  ok = 1;
  {
    char *av[] = {(char *)serve_bin, "--facilitator", stub.url, "--network", "base-sepolia", "--pontoond",
                  (char *)pontoond_bin, "--langc", (char *)langc_bin, "--price-module", (char *)t1_wasm, "--price-log",
                  tmp_price, "--count-log", tmp_clog2, NULL};
    NEED(run_serve_expect_exit2(serve_bin, av));
  }
  p_startup += check_report("startup_missing_pay_to", ok);

  ok = 1;
  {
    char *av[] = {(char *)serve_bin, "--pay-to", "0x1234", "--facilitator", stub.url, "--network", "base-sepolia",
                  "--pontoond", (char *)pontoond_bin, "--langc", (char *)langc_bin, "--price-module", (char *)t1_wasm,
                  "--price-log", tmp_price, "--count-log", tmp_clog2, NULL};
    NEED(run_serve_expect_exit2(serve_bin, av));
  }
  p_startup += check_report("startup_bad_pay_to", ok);

  ok = 1;
  {
    char *av[] = {(char *)serve_bin, "--pay-to", pay_to, "--network", "base-sepolia", "--pontoond",
                  (char *)pontoond_bin, "--langc", (char *)langc_bin, "--price-module", (char *)t1_wasm, "--price-log",
                  tmp_price, "--count-log", tmp_clog2, NULL};
    NEED(run_serve_expect_exit2(serve_bin, av));
  }
  p_startup += check_report("startup_missing_facilitator", ok);

  ok = 1;
  {
    char *av[] = {(char *)serve_bin, "--pay-to", pay_to, "--facilitator", stub.url, "--pontoond", (char *)pontoond_bin,
                  "--langc", (char *)langc_bin, "--price-module", (char *)t1_wasm, "--price-log", tmp_price,
                  "--count-log", tmp_clog2, NULL};
    NEED(run_serve_expect_exit2(serve_bin, av));
  }
  p_startup += check_report("startup_missing_network", ok);

  ok = 1;
  {
    char *av[] = {(char *)serve_bin, "--pay-to", pay_to, "--facilitator", stub.url, "--network", "base-sepolia",
                  "--pontoond", (char *)pontoond_bin, "--langc", (char *)langc_bin, "--price-module", (char *)t1_wasm,
                  "--price-log", tmp_price, NULL};
    NEED(run_serve_expect_exit2(serve_bin, av));
  }
  p_startup += check_report("startup_missing_count_log", ok);

  ok = 1;
  {
    char *av1[] = {(char *)serve_bin, "--pay-to", pay_to, "--facilitator", stub.url, "--network", "base-sepolia",
                   "--pontoond", (char *)pontoond_bin, "--langc", (char *)langc_bin, "--price-module", (char *)t1_wasm,
                   "--price-log", path_bad, "--count-log", tmp_clog2, NULL};
    char *av2[] = {(char *)serve_bin, "--pay-to", pay_to, "--facilitator", stub.url, "--network", "base-sepolia",
                   "--pontoond", (char *)pontoond_bin, "--langc", (char *)langc_bin, "--price-module", (char *)t1_wasm,
                   "--price-log", path_one, "--count-log", tmp_clog2, NULL};
    NEED(run_serve_expect_exit2(serve_bin, av1));
    NEED(run_serve_expect_exit2(serve_bin, av2));
  }
  p_startup += check_report("startup_bad_price_log", ok);

  ok = 1;
  {
    char *av1[] = {(char *)serve_bin, "--pay-to", pay_to, "--facilitator", stub.url, "--network", "base", "--pontoond",
                   (char *)pontoond_bin, "--langc", (char *)langc_bin, "--price-module", (char *)t1_wasm, "--price-log",
                   tmp_price, "--count-log", tmp_clog2, NULL};
    char *av2[] = {(char *)serve_bin, "--pay-to", pay_to, "--facilitator", stub.url, "--network", "base-sepolia",
                   "--asset", asset_addr, "--asset-name", "USDC", "--pontoond", (char *)pontoond_bin, "--langc",
                   (char *)langc_bin, "--price-module", (char *)t1_wasm, "--price-log", tmp_price, "--count-log",
                   tmp_clog2, NULL};
    NEED(run_serve_expect_exit2(serve_bin, av1));
    NEED(run_serve_expect_exit2(serve_bin, av2));
  }
  p_startup += check_report("startup_asset_rules", ok);
  printf("serve startup: %d of %d\n", p_startup, STARTUP_CHECKS);

  /* Start main server via `langc serve` execv wrapper (tests src/main.c row too). */
  {
    char *av[] = {(char *)langc_bin, "serve", "--pay-to", pay_to, "--facilitator", stub.url, "--network",
                  "base-sepolia", "--pontoond", (char *)pontoond_bin, "--langc", (char *)langc_bin, "--price-module",
                  (char *)t1_wasm, "--price-log", tmp_price, "--count-log", (char *)count_log, "--work-dir", tmp_dir,
                  "--port", "0", NULL};
    if (!start_serve_proc(&srv, langc_bin, av, NULL, NULL)) {
      printf("FAIL integration_setup: cannot start langc serve wrapper\n");
      kill_stub(&stub);
      free(dom_text);
      return 1;
    }
  }

  /* ---- Group 2: serve routes (13 of 13) ---- */
  {
    HttpResp r;
    ok = 1;
    NEED(http_raw_str(srv.port, "GET /health HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n", &r));
    main_replies++;
    NEED(r.status == 200 && strcmp(r.body, "{\"status\":\"ok\",\"version\":\"S17\"}") == 0);
    http_resp_free(&r);
    p_routes += check_report("route_health", ok);

    ok = 1;
    {
      static const char init_req[] =
        "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"initialize\",\"params\":{\"protocolVersion\":\"2025-11-25\"}}";
      NEED(http_post_json(srv.port, "/mcp", NULL, init_req, sizeof init_req - 1, &r));
      main_replies++;
      NEED(r.status == 200 && strstr(r.body, "\"protocolVersion\":\"2025-11-25\"") != NULL);
      http_resp_free(&r);
    }
    p_routes += check_report("route_mcp", ok);

    /* 7 tier-1 tools: check, fmt, explain, list-base, show-law, eval, report */
    {
      static const struct {
        const char *name;
        const char *route;
        const char *body;
        const char *needle;
      } T1_CASES[] = {
        {"check", "/v1/tools/check", "{\"source\":\"def x : Unit := unit\\n\"}", "diagnostics"},
        {"fmt", "/v1/tools/fmt", "{\"source\":\"def   x : Unit := unit\\n\"}", "def x"},
        {"explain", "/v1/tools/explain", "{\"code\":\"BLOCK_ORDER\"}", "BLOCK_ORDER"},
        {"list-base", "/v1/tools/list-base", "{}", "Amount"},
        {"show-law", "/v1/tools/show-law", "{\"law\":\"P1\"}", "P1"},
        {"eval", "/v1/tools/eval", "{\"source\":\"def x : Unit := unit\\n\",\"name\":\"x\"}", "unit"},
        {"report", "/v1/tools/report", "{\"source\":\"def x : Unit := unit\\n\"}", "progress"},
      };
      for (size_t i = 0; i < sizeof T1_CASES / sizeof T1_CASES[0]; i++) {
        X402Offer off;
        char hdr[4096];
        char nbuf[32];
        char cname[48];
        ok = 1;
        snprintf(nbuf, sizeof nbuf, "rt-n-%u", nonce_seq++);
        NEED(make_offer(&off, T1_CASES[i].name, 1, pay_to));
        NEED(make_payment_hdr(&off, "0xok1", payer, nbuf, off.amount, hdr, sizeof hdr));
        NEED(http_post_json(srv.port, T1_CASES[i].route, hdr, T1_CASES[i].body, strlen(T1_CASES[i].body), &r));
        main_replies++;
        exp_v++;
        exp_s++;
        exp_n++;
        NEED(check_200_receipt(&r, &off));
        NEED(strstr(r.body, "\"isError\":false") != NULL && strstr(r.body, T1_CASES[i].needle) != NULL);
        http_resp_free(&r);
        snprintf(cname, sizeof cname, "route_%s", T1_CASES[i].name);
        p_routes += check_report(cname, ok);
      }
    }

    /* build (tier 2 = 5c) -> Base64 module.wasm starting with \0asm */
    ok = 1;
    {
      static const char bbody[] = "{\"source\":\"def x : Unit := unit\\n\",\"target\":\"main\"}";
      X402Offer off;
      char hdr[4096];
      char nbuf[32];
      Doc doc;
      unsigned char *raw = NULL;
      size_t rlen = 0;
      snprintf(nbuf, sizeof nbuf, "rt-n-%u", nonce_seq++);
      NEED(make_offer(&off, "build", 5, pay_to));
      NEED(make_payment_hdr(&off, "0xok1", payer, nbuf, off.amount, hdr, sizeof hdr));
      NEED(http_post_json(srv.port, "/v1/tools/build", hdr, bbody, sizeof bbody - 1, &r));
      main_replies++;
      exp_v++;
      exp_s++;
      exp_n++;
      NEED(check_200_receipt(&r, &off));
      doc_open(&doc, r.body, r.body_len);
      NEED(doc.ok && decode_result_file(&doc.root, 0, "module.wasm", &raw, &rlen));
      NEED(rlen >= 8 && raw[0] == 0x00 && raw[1] == 'a' && raw[2] == 's' && raw[3] == 'm');
      free(raw);
      doc_close(&doc);
      http_resp_free(&r);
    }
    p_routes += check_report("route_build", ok);

    /* t2, t3, t4 (tier 3 = 20c) on full domain/domain.lang -> Base64 output files */
    {
      static const struct {
        const char *tool;
        const char *route;
        const char *tail;
        const char *f0;
        const char *f1;
        size_t min_f1;
      } EXPORTS[] = {
        {"t2", "/v1/tools/t2", "\"name\":\"swap\"", "Nargo.toml", "main.nr", 500},
        {"t3", "/v1/tools/t3", "\"name\":\"mask\"", "mask.json", "mask.t3", 200},
        {"t4", "/v1/tools/t4", "\"name\":\"quote\"", "quote.json", "quote.bristol", 3000000},
      };
      for (size_t i = 0; i < sizeof EXPORTS / sizeof EXPORTS[0]; i++) {
        X402Offer off;
        char hdr[4096];
        char nbuf[32];
        char *jbody = NULL;
        size_t jlen = 0;
        Doc doc;
        unsigned char *raw0 = NULL;
        unsigned char *raw1 = NULL;
        size_t len0 = 0;
        size_t len1 = 0;
        char cname[32];
        ok = 1;
        snprintf(nbuf, sizeof nbuf, "rt-n-%u", nonce_seq++);
        NEED(make_offer(&off, EXPORTS[i].tool, 20, pay_to));
        NEED(make_payment_hdr(&off, "0xok1", payer, nbuf, off.amount, hdr, sizeof hdr));
        NEED(build_source_body(dom_text, dom_len, EXPORTS[i].tail, &jbody, &jlen));
        NEED(http_post_json(srv.port, EXPORTS[i].route, hdr, jbody, jlen, &r));
        free(jbody);
        main_replies++;
        exp_v++;
        exp_s++;
        exp_n++;
        NEED(check_200_receipt(&r, &off));
        doc_open(&doc, r.body, r.body_len);
        NEED(doc.ok && decode_result_file(&doc.root, 0, EXPORTS[i].f0, &raw0, &len0) && len0 > 50);
        NEED(doc.ok && decode_result_file(&doc.root, 1, EXPORTS[i].f1, &raw1, &len1) && len1 >= EXPORTS[i].min_f1);
        free(raw0);
        free(raw1);
        doc_close(&doc);
        http_resp_free(&r);
        snprintf(cname, sizeof cname, "route_%s", EXPORTS[i].tool);
        p_routes += check_report(cname, ok);
      }
    }
  }
  printf("serve routes: %d of %d\n", p_routes, ROUTE_CHECKS);

  /* ---- Group 3: serve http (9 of 9) ---- */
  {
    HttpResp r;
    ok = 1;
    NEED(http_raw_str(srv.port, "GET /nope HTTP/1.1\r\nHost: x\r\n\r\n", &r) && r.status == 404);
    main_replies++;
    http_resp_free(&r);
    NEED(http_raw_str(srv.port, "GET /health/ HTTP/1.1\r\nHost: x\r\n\r\n", &r) && r.status == 404);
    main_replies++;
    http_resp_free(&r);
    p_http += check_report("http_404", ok);

    ok = 1;
    NEED(http_raw_str(srv.port, "POST /health HTTP/1.1\r\nHost: x\r\nContent-Length: 0\r\n\r\n", &r) &&
         r.status == 405 && strcmp(r.hdr_allow, "GET") == 0);
    main_replies++;
    http_resp_free(&r);
    NEED(http_raw_str(srv.port, "GET /v1/tools/list-base HTTP/1.1\r\nHost: x\r\n\r\n", &r) &&
         r.status == 405 && strcmp(r.hdr_allow, "POST") == 0);
    main_replies++;
    http_resp_free(&r);
    p_http += check_report("http_405_allow", ok);

    ok = 1;
    NEED(http_raw_str(srv.port, "POST /v1/tools/list-base HTTP/1.1\r\nHost: x\r\nContent-Type: application/json\r\n\r\n",
                      &r) &&
         r.status == 411);
    main_replies++;
    http_resp_free(&r);
    p_http += check_report("http_411_length", ok);

    /* 413 exact SERVE_TOOL_BODY_MAX allowed vs +1 refused (kills M24) */
    ok = 1;
    {
      char *exact = malloc(SERVE_TOOL_BODY_MAX + 2);
      if (exact != NULL) {
        memset(exact, ' ', SERVE_TOOL_BODY_MAX);
        exact[0] = '{';
        exact[SERVE_TOOL_BODY_MAX - 1] = '}';
        NEED(http_post_json(srv.port, "/v1/tools/list-base", NULL, exact, SERVE_TOOL_BODY_MAX, &r) && r.status == 402);
        main_replies++;
        http_resp_free(&r);
        exact[SERVE_TOOL_BODY_MAX - 1] = ' ';
        exact[SERVE_TOOL_BODY_MAX] = '}';
        NEED(http_post_json(srv.port, "/v1/tools/list-base", NULL, exact, SERVE_TOOL_BODY_MAX + 1, &r) &&
             r.status == 413);
        main_replies++;
        http_resp_free(&r);
        free(exact);
      } else {
        ok = 0;
      }
    }
    p_http += check_report("http_413_body_cap", ok);

    ok = 1;
    {
      char biguri[SERVE_LINE_MAX + 64];
      size_t pos = 0;
      memcpy(biguri, "GET /", 5);
      pos = 5;
      memset(biguri + pos, 'a', SERVE_LINE_MAX);
      pos += SERVE_LINE_MAX;
      memcpy(biguri + pos, " HTTP/1.1\r\n\r\n", 13);
      pos += 13;
      NEED(http_raw_exchange(srv.port, biguri, pos, &r) && r.status == 414);
      main_replies++;
      http_resp_free(&r);
    }
    p_http += check_report("http_414_uri", ok);

    ok = 1;
    NEED(http_raw_str(srv.port,
                      "POST /v1/tools/list-base HTTP/1.1\r\nHost: x\r\nContent-Type: text/plain\r\n"
                      "Content-Length: 2\r\n\r\n{}",
                      &r) &&
         r.status == 415);
    main_replies++;
    http_resp_free(&r);
    NEED(http_raw_str(srv.port,
                      "POST /v1/tools/list-base HTTP/1.1\r\nHost: x\r\n"
                      "Content-Type: application/json; charset=utf-8\r\nContent-Length: 2\r\n\r\n{}",
                      &r) &&
         r.status == 402);
    main_replies++;
    http_resp_free(&r);
    p_http += check_report("http_415_ctype", ok);

    ok = 1;
    {
      char many[4096];
      size_t pos = (size_t)snprintf(many, sizeof many, "GET /health HTTP/1.1\r\n");
      for (int i = 0; i < SERVE_HEADER_COUNT_MAX + 1; i++) {
        pos += (size_t)snprintf(many + pos, sizeof many - pos, "X-H-%d: 1\r\n", i);
      }
      pos += (size_t)snprintf(many + pos, sizeof many - pos, "\r\n");
      NEED(http_raw_exchange(srv.port, many, pos, &r) && r.status == 431);
      main_replies++;
      http_resp_free(&r);
    }
    p_http += check_report("http_431_head", ok);

    ok = 1;
    NEED(http_raw_str(srv.port,
                      "POST /v1/tools/list-base HTTP/1.1\r\nHost: x\r\nTransfer-Encoding: chunked\r\n\r\n0\r\n\r\n",
                      &r) &&
         r.status == 501);
    main_replies++;
    http_resp_free(&r);
    p_http += check_report("http_501_te", ok);

    ok = 1;
    NEED(http_raw_str(srv.port, "GET /health HTTP/2.0\r\nHost: x\r\n\r\n", &r) && r.status == 505);
    main_replies++;
    http_resp_free(&r);
    NEED(http_raw_str(srv.port,
                      "POST /v1/tools/list-base HTTP/1.1\r\nHost: x\r\nContent-Type: application/json\r\n"
                      "Content-Length: 2\r\nPAYMENT-SIGNATURE: a\r\npayment-signature: b\r\n\r\n{}",
                      &r) &&
         r.status == 400);
    main_replies++;
    http_resp_free(&r);
    NEED(http_post_json(srv.port, "/v1/tools/list-base", NULL, "{\r\n}\r\n", 6, &r) && r.status == 402);
    main_replies++;
    http_resp_free(&r);
    p_http += check_report("http_505_dup_multi", ok);
  }
  printf("serve http: %d of %d\n", p_http, HTTP_CHECKS);

  /* ---- Group 4: serve x402 (12 of 12) ---- */
  {
    HttpResp r;
    X402Offer off1;
    char url_lb[128];
    char hdr[4096];
    char hdr_paid[4096];
    snprintf(url_lb, sizeof url_lb, "%s/v1/tools/list-base", srv.url);
    (void)make_offer(&off1, "list-base", 1, pay_to);

    /* 1. unpaid 402 (kills M12) */
    ok = 1;
    NEED(http_post_json(srv.port, "/v1/tools/list-base", NULL, "{}", 2, &r));
    main_replies++;
    NEED(check_402_reply(&r, &off1, url_lb, "payment required"));
    NEED(check_stats(stub.port, exp_v, exp_s, exp_n));
    http_resp_free(&r);
    p_x402 += check_report("x402_unpaid_402", ok);

    /* 2. bad PAYMENT-SIGNATURE -> 402 with 0 /verify calls */
    ok = 1;
    NEED(http_post_json(srv.port, "/v1/tools/list-base", "!!!bad!!!", "{}", 2, &r));
    main_replies++;
    NEED(check_402_reply(&r, &off1, url_lb, "bad_base64"));
    NEED(check_stats(stub.port, exp_v, exp_s, exp_n));
    http_resp_free(&r);
    p_x402 += check_report("x402_bad_header_no_verify", ok);

    /* 3. verify refusal -> 402, child tool NEVER runs (kills M13) */
    ok = 1;
    {
      StubProc stub_m13;
      StubProc srv_m13;
      char clog_m13[PRICES_PATH_MAX];
      snprintf(clog_m13, sizeof clog_m13, "%s/pontoon-m13-%ld.tsv", tmp_base, (long)getpid());
      (void)unlink(clog_m13);
      (void)unlink(tmp_child_log);
      if (start_stub(&stub_m13, stub_bin, NULL)) {
        char *av[] = {(char *)serve_bin, "--pay-to", pay_to, "--facilitator", stub_m13.url, "--network", "base-sepolia",
                      "--pontoond", (char *)pontoond_bin, "--langc", (char *)self_bin, "--price-module",
                      (char *)t1_wasm, "--price-log", tmp_price, "--count-log", clog_m13, "--work-dir", tmp_dir,
                      "--port", "0", NULL};
        if (start_serve_proc(&srv_m13, serve_bin, av, tmp_child_log, "ok")) {
          NEED(make_payment_hdr(&off1, "0xbad1", payer, "m13-n1", off1.amount, hdr, sizeof hdr));
          NEED(http_post_json(srv_m13.port, "/v1/tools/list-base", hdr, "{}", 2, &r));
          NEED(r.status == 402 && strstr(r.body, "invalid_signature") != NULL);
          NEED(check_stats(stub_m13.port, 1, 0, 0));
          NEED(access(tmp_child_log, F_OK) != 0);
          http_resp_free(&r);
          kill_stub(&srv_m13);
        } else {
          ok = 0;
        }
        kill_stub(&stub_m13);
      } else {
        ok = 0;
      }
      (void)unlink(clog_m13);
      (void)unlink(tmp_child_log);
    }
    p_x402 += check_report("x402_verify_refusal_no_tool", ok);

    /* 4. paid 200 + PAYMENT-RESPONSE (kills M17) */
    ok = 1;
    NEED(make_payment_hdr(&off1, "0xok1", payer, "x402-paid-1", off1.amount, hdr_paid, sizeof hdr_paid));
    NEED(http_post_json(srv.port, "/v1/tools/list-base", hdr_paid, "{}", 2, &r));
    main_replies++;
    exp_v++;
    exp_s++;
    exp_n++;
    NEED(check_200_receipt(&r, &off1) && strstr(r.body, "Amount") != NULL);
    NEED(check_stats(stub.port, exp_v, exp_s, exp_n));
    http_resp_free(&r);
    p_x402 += check_report("x402_paid_200_receipt", ok);

    /* 5. replay refused 402, no tool output */
    ok = 1;
    NEED(http_post_json(srv.port, "/v1/tools/list-base", hdr_paid, "{}", 2, &r));
    main_replies++;
    exp_v++;
    NEED(check_402_reply(&r, &off1, url_lb, "replay") && strstr(r.body, "Amount") == NULL);
    NEED(check_stats(stub.port, exp_v, exp_s, exp_n));
    http_resp_free(&r);
    p_x402 += check_report("x402_replay_402", ok);

    /* 6. settle refusal -> 402, NO result leaked (kills M14) */
    ok = 1;
    NEED(make_payment_hdr(&off1, "0xfailsettle1", payer, "x402-fs-1", off1.amount, hdr, sizeof hdr));
    NEED(http_post_json(srv.port, "/v1/tools/list-base", hdr, "{}", 2, &r));
    main_replies++;
    exp_v++;
    exp_s++;
    NEED(check_402_reply(&r, &off1, url_lb, "settlement_failed") && strstr(r.body, "Amount") == NULL);
    NEED(check_stats(stub.port, exp_v, exp_s, exp_n));
    http_resp_free(&r);
    p_x402 += check_report("x402_settle_refusal_no_result", ok);

    /* 7. settle transport failure -> 502, NO result leaked (kills M15) */
    ok = 1;
    {
      StubProc stub1;
      StubProc srv1;
      char clog1[PRICES_PATH_MAX];
      snprintf(clog1, sizeof clog1, "%s/pontoon-m15-%ld.tsv", tmp_base, (long)getpid());
      (void)unlink(clog1);
      if (start_stub(&stub1, stub_bin, "1")) {
        char *av[] = {(char *)serve_bin, "--pay-to", pay_to, "--facilitator", stub1.url, "--network", "base-sepolia",
                      "--pontoond", (char *)pontoond_bin, "--langc", (char *)langc_bin, "--price-module",
                      (char *)t1_wasm, "--price-log", tmp_price, "--count-log", clog1, "--work-dir", tmp_dir, "--port",
                      "0", NULL};
        if (start_serve_proc(&srv1, serve_bin, av, NULL, NULL)) {
          NEED(make_payment_hdr(&off1, "0xok1", payer, "m15-n1", off1.amount, hdr, sizeof hdr));
          NEED(http_post_json(srv1.port, "/v1/tools/list-base", hdr, "{}", 2, &r));
          NEED(r.status == 502 && strstr(r.body, "Amount") == NULL && strstr(r.body, "settle") != NULL);
          http_resp_free(&r);
          kill_stub(&srv1);
        } else {
          ok = 0;
        }
        kill_stub(&stub1);
      } else {
        ok = 0;
      }
      (void)unlink(clog1);
    }
    p_x402 += check_report("x402_settle_upstream_502", ok);

    /* 8. child fail and child timeout -> 500, settle_calls == 0 (kills M16) */
    ok = 1;
    {
      StubProc stub_m16;
      StubProc srv_f;
      StubProc srv_t;
      char clog_m16[PRICES_PATH_MAX];
      snprintf(clog_m16, sizeof clog_m16, "%s/pontoon-m16-%ld.tsv", tmp_base, (long)getpid());
      (void)unlink(clog_m16);
      if (start_stub(&stub_m16, stub_bin, NULL)) {
        char *av[] = {(char *)serve_bin, "--pay-to", pay_to, "--facilitator", stub_m16.url, "--network", "base-sepolia",
                      "--pontoond", (char *)pontoond_bin, "--langc", (char *)self_bin, "--price-module",
                      (char *)t1_wasm, "--price-log", tmp_price, "--count-log", clog_m16, "--work-dir", tmp_dir,
                      "--tool-timeout", "1", "--port", "0", NULL};
        if (start_serve_proc(&srv_f, serve_bin, av, NULL, "fail")) {
          NEED(make_payment_hdr(&off1, "0xok1", payer, "m16-fail", off1.amount, hdr, sizeof hdr));
          NEED(http_post_json(srv_f.port, "/v1/tools/list-base", hdr, "{}", 2, &r) && r.status == 500);
          http_resp_free(&r);
          kill_stub(&srv_f);
        } else {
          ok = 0;
        }
        if (start_serve_proc(&srv_t, serve_bin, av, NULL, "sleep")) {
          NEED(make_payment_hdr(&off1, "0xok1", payer, "m16-sleep", off1.amount, hdr, sizeof hdr));
          NEED(http_post_json(srv_t.port, "/v1/tools/list-base", hdr, "{}", 2, &r) && r.status == 500);
          http_resp_free(&r);
          kill_stub(&srv_t);
        } else {
          ok = 0;
        }
        NEED(check_stats(stub_m16.port, 2, 0, 0));
        kill_stub(&stub_m16);
      } else {
        ok = 0;
      }
      (void)unlink(clog_m16);
    }
    p_x402 += check_report("x402_child_fail_timeout_no_settle", ok);

    /* 9. isError:true tool result is paid */
    ok = 1;
    {
      X402Offer off_chk;
      static const char bad_prog[] = "{\"source\":\"not valid pontoon ???\"}";
      NEED(make_offer(&off_chk, "check", 1, pay_to));
      NEED(make_payment_hdr(&off_chk, "0xok1", payer, "x402-iserr-1", off_chk.amount, hdr, sizeof hdr));
      NEED(http_post_json(srv.port, "/v1/tools/check", hdr, bad_prog, sizeof bad_prog - 1, &r));
      main_replies++;
      exp_v++;
      exp_s++;
      exp_n++;
      NEED(check_200_receipt(&r, &off_chk) && strstr(r.body, "\"isError\":true") != NULL);
      NEED(check_stats(stub.port, exp_v, exp_s, exp_n));
      http_resp_free(&r);
    }
    p_x402 += check_report("x402_is_error_paid", ok);

    /* 10. live price amendment mid-server reloads to [2, 6, 15] */
    ok = 1;
    {
      X402Offer off2;
      NEED(copy_file_bytes(path_am, tmp_price));
      NEED(make_offer(&off2, "list-base", 2, pay_to));
      NEED(http_post_json(srv.port, "/v1/tools/list-base", NULL, "{}", 2, &r));
      main_replies++;
      NEED(check_402_reply(&r, &off2, url_lb, "payment required"));
      http_resp_free(&r);
      NEED(make_payment_hdr(&off2, "0xok1", payer, "x402-am-1", off2.amount, hdr, sizeof hdr));
      NEED(http_post_json(srv.port, "/v1/tools/list-base", hdr, "{}", 2, &r));
      main_replies++;
      exp_v++;
      exp_s++;
      exp_n++;
      NEED(check_200_receipt(&r, &off2));
      http_resp_free(&r);
    }
    p_x402 += check_report("x402_live_price_amend", ok);

    /* 11. broken/missing price log mid-server -> 503, no stale price */
    ok = 1;
    NEED(copy_file_bytes(path_bad, tmp_price));
    NEED(http_post_json(srv.port, "/v1/tools/list-base", NULL, "{}", 2, &r) && r.status == 503);
    main_replies++;
    http_resp_free(&r);
    NEED(unlink(tmp_price) == 0);
    NEED(http_post_json(srv.port, "/v1/tools/list-base", NULL, "{}", 2, &r) && r.status == 503);
    main_replies++;
    http_resp_free(&r);
    NEED(copy_file_bytes(path_gen, tmp_price));
    NEED(http_post_json(srv.port, "/v1/tools/list-base", NULL, "{}", 2, &r) &&
         check_402_reply(&r, &off1, url_lb, "payment required"));
    main_replies++;
    http_resp_free(&r);
    NEED(check_stats(stub.port, exp_v, exp_s, exp_n));
    p_x402 += check_report("x402_broken_price_503", ok);

    /* 12. client path, \u0070ath, out, out_dir refused 400 free (kills M20) */
    ok = 1;
    {
      static const char p1[] = "{\"path\":\"domain/t1.lang\"}";
      static const char p2[] = "{\"\\u0070ath\":\"domain/t1.lang\"}";
      static const char p3[] = "{\"source\":\"def x : Unit := unit\\n\",\"target\":\"main\",\"out\":\"/tmp/x.wasm\"}";
      static const char p4[] = "{\"source\":\"def x : Unit := unit\\n\",\"name\":\"swap\",\"out_dir\":\"/tmp\"}";
      NEED(http_post_json(srv.port, "/v1/tools/check", NULL, p1, sizeof p1 - 1, &r) && check_path_blocked(&r, 0));
      main_replies++;
      http_resp_free(&r);
      NEED(http_post_json(srv.port, "/v1/tools/check", NULL, p2, sizeof p2 - 1, &r) && check_path_blocked(&r, 0));
      main_replies++;
      http_resp_free(&r);
      NEED(http_post_json(srv.port, "/v1/tools/build", NULL, p3, sizeof p3 - 1, &r) && check_path_blocked(&r, 0));
      main_replies++;
      http_resp_free(&r);
      NEED(http_post_json(srv.port, "/v1/tools/t2", NULL, p4, sizeof p4 - 1, &r) && check_path_blocked(&r, 0));
      main_replies++;
      http_resp_free(&r);
      NEED(check_stats(stub.port, exp_v, exp_s, exp_n));
    }
    p_x402 += check_report("x402_forbidden_paths_free", ok);
  }
  printf("serve x402: %d of %d\n", p_x402, X402_INT_CHECKS);

  /* ---- Group 5: serve mcp (6 of 6) ---- */
  {
    HttpResp r;
    static const char m_init[] =
      "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"initialize\",\"params\":{\"protocolVersion\":\"2025-11-25\"}}";
    static const char m_ping[] = "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"ping\"}";
    static const char m_list[] = "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"tools/list\"}";
    static const char m_note[] = "{\"jsonrpc\":\"2.0\",\"method\":\"notifications/initialized\"}";
    static const char m_call[] =
      "{\"jsonrpc\":\"2.0\",\"id\":\"m1\",\"method\":\"tools/call\",\"params\":{\"name\":\"list-base\",\"arguments\":{}}}";
    static const char m_path[] =
      "{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"tools/call\",\"params\":{\"name\":\"check\",\"arguments\":{\"path\":\"domain/t1.lang\"}}}";
    static const char m_out[] =
      "{\"jsonrpc\":\"2.0\",\"id\":10,\"method\":\"tools/call\",\"params\":{\"name\":\"build\",\"arguments\":{\"source\":\"def x : Unit := unit\\n\",\"target\":\"main\",\"out\":\"/tmp/z.wasm\"}}}";

    ok = 1;
    NEED(http_post_json(srv.port, "/mcp", NULL, m_init, sizeof m_init - 1, &r) && r.status == 200 &&
         strstr(r.body, "2025-11-25") != NULL && check_stats(stub.port, exp_v, exp_s, exp_n));
    main_replies++;
    http_resp_free(&r);
    p_mcp += check_report("mcp_initialize_free", ok);

    ok = 1;
    NEED(http_post_json(srv.port, "/mcp", NULL, m_ping, sizeof m_ping - 1, &r) && r.status == 200 &&
         strstr(r.body, "\"result\":{}") != NULL && check_stats(stub.port, exp_v, exp_s, exp_n));
    main_replies++;
    http_resp_free(&r);
    p_mcp += check_report("mcp_ping_free", ok);

    ok = 1;
    NEED(http_post_json(srv.port, "/mcp", NULL, m_list, sizeof m_list - 1, &r) && r.status == 200 &&
         strstr(r.body, "\"name\":\"t4\"") != NULL && check_stats(stub.port, exp_v, exp_s, exp_n));
    main_replies++;
    http_resp_free(&r);
    p_mcp += check_report("mcp_tools_list_free", ok);

    ok = 1;
    NEED(http_post_json(srv.port, "/mcp", NULL, m_note, sizeof m_note - 1, &r) && r.status == 202 && r.body_len == 0 &&
         check_stats(stub.port, exp_v, exp_s, exp_n));
    main_replies++;
    http_resp_free(&r);
    p_mcp += check_report("mcp_notification_202", ok);

    ok = 1;
    {
      X402Offer off1;
      X402Offer off_b;
      char hdr[4096];
      char url_mcp[128];
      static const char m_build[] =
        "{\"jsonrpc\":\"2.0\",\"id\":\"mb\",\"method\":\"tools/call\",\"params\":{\"name\":\"build\","
        "\"arguments\":{\"source\":\"def x : Unit := unit\\n\",\"target\":\"main\"}}}";
      Doc doc;
      unsigned char *raw = NULL;
      size_t rlen = 0;
      snprintf(url_mcp, sizeof url_mcp, "%s/mcp", srv.url);
      NEED(make_offer(&off1, "list-base", 1, pay_to));
      NEED(http_post_json(srv.port, "/mcp", NULL, m_call, sizeof m_call - 1, &r) &&
           check_402_reply(&r, &off1, url_mcp, "payment required"));
      main_replies++;
      http_resp_free(&r);
      NEED(make_payment_hdr(&off1, "0xok1", payer, "mcp-n-1", off1.amount, hdr, sizeof hdr));
      NEED(http_post_json(srv.port, "/mcp", hdr, m_call, sizeof m_call - 1, &r));
      main_replies++;
      exp_v++;
      exp_s++;
      exp_n++;
      NEED(check_200_receipt(&r, &off1) && strstr(r.body, "\"id\":\"m1\"") != NULL &&
           strstr(r.body, "Amount") != NULL);
      http_resp_free(&r);
      NEED(make_offer(&off_b, "build", 5, pay_to));
      NEED(make_payment_hdr(&off_b, "0xok1", payer, "mcp-n-2", off_b.amount, hdr, sizeof hdr));
      NEED(http_post_json(srv.port, "/mcp", hdr, m_build, sizeof m_build - 1, &r));
      main_replies++;
      exp_v++;
      exp_s++;
      exp_n++;
      NEED(check_200_receipt(&r, &off_b));
      doc_open(&doc, r.body, r.body_len);
      {
        const JsonValue *res = json_member(&doc.root, "result");
        NEED(doc.ok && res != NULL && decode_result_file(res, 0, "module.wasm", &raw, &rlen) && rlen >= 8);
      }
      free(raw);
      doc_close(&doc);
      http_resp_free(&r);
    }
    p_mcp += check_report("mcp_tools_call_paid", ok);

    ok = 1;
    NEED(http_post_json(srv.port, "/mcp", NULL, m_path, sizeof m_path - 1, &r) && check_path_blocked(&r, 1));
    main_replies++;
    http_resp_free(&r);
    NEED(http_post_json(srv.port, "/mcp", NULL, m_out, sizeof m_out - 1, &r) && check_path_blocked(&r, 1));
    main_replies++;
    http_resp_free(&r);
    NEED(check_stats(stub.port, exp_v, exp_s, exp_n));
    p_mcp += check_report("mcp_forbidden_path_rpc_error", ok);
  }
  printf("serve mcp: %d of %d\n", p_mcp, MCP_INT_CHECKS);

  kill_stub(&srv);

  /* ---- Group 6: serve count log (2 of 2) ---- */
  {
    size_t lines_first = 0;
    ok = 1;
    NEED(check_count_log_file(count_log, main_replies, pay_to, payer, &lines_first));
    NEED(lines_first == main_replies);
    p_clog += check_report("count_log_format_and_no_pii", ok);

    /* Restart server on SAME count_log and verify O_APPEND preserves prior rows (kills M23) */
    ok = 1;
    {
      StubProc srv2;
      HttpResp r;
      char *av[] = {(char *)serve_bin, "--pay-to", pay_to, "--facilitator", stub.url, "--network", "base-sepolia",
                    "--pontoond", (char *)pontoond_bin, "--langc", (char *)langc_bin, "--price-module",
                    (char *)t1_wasm, "--price-log", tmp_price, "--count-log", (char *)count_log, "--work-dir", tmp_dir,
                    "--port", "0", "--max-requests", "1", NULL};
      if (start_serve_proc(&srv2, serve_bin, av, NULL, NULL)) {
        int ec = -1;
        char *text = NULL;
        size_t len = 0;
        size_t nl_cnt = 0;
        NEED(http_raw_str(srv2.port, "GET /health HTTP/1.1\r\nHost: x\r\n\r\n", &r) && r.status == 200);
        http_resp_free(&r);
        NEED(wait_stub_exit(&srv2, 5000, &ec) && ec == 0);
        NEED(read_file_all(count_log, &text, &len));
        if (text != NULL) {
          for (size_t i = 0; i < len; i++) nl_cnt += text[i] == '\n' ? 1 : 0;
          NEED(nl_cnt == lines_first + 1);
          NEED(strstr(text, "\n1\tGET\t/health\t-\t200\tfree\t0\n") != NULL);
          free(text);
        }
      } else {
        ok = 0;
      }
    }
    p_clog += check_report("count_log_append_no_trunc", ok);
  }
  printf("serve count log: %d of %d\n", p_clog, COUNTLOG_CHECKS);

  kill_stub(&stub);
  (void)unlink(tmp_price);
  (void)unlink(tmp_clog2);
  free(dom_text);
  return (p_startup == STARTUP_CHECKS && p_routes == ROUTE_CHECKS && p_http == HTTP_CHECKS &&
          p_x402 == X402_INT_CHECKS && p_mcp == MCP_INT_CHECKS && p_clog == COUNTLOG_CHECKS)
           ? 0
           : 1;
}

/* ---- S19: public test-network row (--testnet, --testnet-selftest, 4 negatives) ---- */

#define TESTNET_CHECKS 4
#define TN_GUARD_CHECKS 37
#define TN_SPEND_CAP ((uint64_t)10000)
#define TN_NETWORK "base-sepolia"
#define TN_CAIP2 "eip155:84532"
#define TN_TOOL_NAME "list-base"
#define TN_TOOL_TARGET "/v1/tools/list-base"
#define TN_IO_TIMEOUT_MS 70000
#define TN_VALID_MARGIN_S 60

enum {
  TN_REFUSED_NONE = 0,
  TN_REFUSED_VERIFY = 1,
  TN_REFUSED_SETTLE = 2
};

typedef struct {
  char *data;
  size_t len;
  size_t cap;
} TnBuf;

typedef struct {
  const char *serve_bin;
  const char *langc_bin;
  const char *pontoond_bin;
  const char *t1_wasm;
  const char *price_log;
} TnPaths;

typedef struct {
  const char *pay_to;
  const char *facilitator;
  const char *payment;
  const char *network;
  int has_prices;
  X402Prices prices;
} TnInputs;

typedef struct {
  TnInputs in;
  const X402Network *net;
  const X402ToolSpec *tool;
  X402Offer offer;
} TnConfig;

typedef struct {
  int passed;
  int clog_ok;
  int refused_at;
  int leak;
} TnResult;

typedef struct {
  FILE *f;
  TnBuf *cap;
  const char *secret_payment;
  const char *secret_fac;
  int leak;
} TnOut;

static int tn_buf_add(TnBuf *b, const char *p, size_t n) {
  size_t need;
  if (n > ((size_t)-1) - b->len - 1) return 0;
  need = b->len + n + 1;
  if (need > b->cap) {
    size_t ncap = b->cap == 0 ? 256 : b->cap;
    char *nd;
    while (ncap < need) {
      if (ncap > ((size_t)-1) / 2) {
        ncap = need;
        break;
      }
      ncap *= 2;
    }
    nd = realloc(b->data, ncap);
    if (nd == NULL) return 0;
    b->data = nd;
    b->cap = ncap;
  }
  if (n > 0) memcpy(b->data + b->len, p, n);
  b->len += n;
  b->data[b->len] = '\0';
  return 1;
}

static uint32_t tn_rotr32(uint32_t x, unsigned n) {
  return (x >> n) | (x << (32U - n));
}

static void tn_sha256_transform(uint32_t h[8], const unsigned char block[64]) {
  static const uint32_t K[64] = {
    0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U, 0x3956c25bU, 0x59f111f1U, 0x923f82a4U, 0xab1c5ed5U,
    0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U, 0x72be5d74U, 0x80deb1feU, 0x9bdc06a7U, 0xc19bf174U,
    0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU, 0x2de92c6fU, 0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU,
    0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U, 0xc6e00bf3U, 0xd5a79147U, 0x06ca6351U, 0x14292967U,
    0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU, 0x53380d13U, 0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U,
    0xa2bfe8a1U, 0xa81a664bU, 0xc24b8b70U, 0xc76c51a3U, 0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U,
    0x19a4c116U, 0x1e376c08U, 0x2748774cU, 0x34b0bcb5U, 0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU, 0x682e6ff3U,
    0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U, 0x90befffaU, 0xa4506cebU, 0xbef9a3f7U, 0xc67178f2U,
  };
  uint32_t w[64];
  uint32_t v[8];
  size_t i;
  for (i = 0; i < 16; i++) {
    w[i] = ((uint32_t)block[i * 4] << 24) | ((uint32_t)block[i * 4 + 1] << 16) | ((uint32_t)block[i * 4 + 2] << 8) |
           (uint32_t)block[i * 4 + 3];
  }
  for (i = 16; i < 64; i++) {
    uint32_t s0 = tn_rotr32(w[i - 15], 7) ^ tn_rotr32(w[i - 15], 18) ^ (w[i - 15] >> 3);
    uint32_t s1 = tn_rotr32(w[i - 2], 17) ^ tn_rotr32(w[i - 2], 19) ^ (w[i - 2] >> 10);
    w[i] = w[i - 16] + s0 + w[i - 7] + s1;
  }
  memcpy(v, h, sizeof v);
  for (i = 0; i < 64; i++) {
    uint32_t s1 = tn_rotr32(v[4], 6) ^ tn_rotr32(v[4], 11) ^ tn_rotr32(v[4], 25);
    uint32_t ch = (v[4] & v[5]) ^ ((~v[4]) & v[6]);
    uint32_t t1 = v[7] + s1 + ch + K[i] + w[i];
    uint32_t s0 = tn_rotr32(v[0], 2) ^ tn_rotr32(v[0], 13) ^ tn_rotr32(v[0], 22);
    uint32_t maj = (v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]);
    uint32_t t2 = s0 + maj;
    v[7] = v[6];
    v[6] = v[5];
    v[5] = v[4];
    v[4] = v[3] + t1;
    v[3] = v[2];
    v[2] = v[1];
    v[1] = v[0];
    v[0] = t1 + t2;
  }
  for (i = 0; i < 8; i++) h[i] += v[i];
}

static void tn_sha256_hex(const char *s, char out[67]) {
  static const char hex[] = "0123456789abcdef";
  uint32_t h[8] = {0x6a09e667U, 0xbb67ae85U, 0x3c6ef372U, 0xa54ff53aU,
                   0x510e527fU, 0x9b05688cU, 0x1f83d9abU, 0x5be0cd19U};
  const unsigned char *p = (const unsigned char *)s;
  size_t len = strlen(s);
  size_t off = 0;
  unsigned char blk[64];
  size_t rem;
  uint64_t bits = (uint64_t)len * 8U;
  size_t i;
  while (len - off >= 64) {
    tn_sha256_transform(h, p + off);
    off += 64;
  }
  rem = len - off;
  memset(blk, 0, sizeof blk);
  if (rem > 0) memcpy(blk, p + off, rem);
  blk[rem] = 0x80U;
  if (rem >= 56) {
    tn_sha256_transform(h, blk);
    memset(blk, 0, sizeof blk);
  }
  for (i = 0; i < 8; i++) {
    blk[56 + i] = (unsigned char)((bits >> (56U - i * 8U)) & 0xffU);
  }
  tn_sha256_transform(h, blk);
  out[0] = '0';
  out[1] = 'x';
  for (i = 0; i < 8; i++) {
    size_t j;
    for (j = 0; j < 4; j++) {
      unsigned char b = (unsigned char)((h[i] >> (24U - j * 8U)) & 0xffU);
      out[2 + (i * 4 + j) * 2] = hex[(b >> 4) & 15U];
      out[3 + (i * 4 + j) * 2] = hex[b & 15U];
    }
  }
  out[66] = '\0';
}

static void tn_make_hex_fill(char *out, size_t nhex, char fill) {
  size_t i;
  out[0] = '0';
  out[1] = 'x';
  for (i = 0; i < nhex; i++) out[2 + i] = fill;
  out[2 + nhex] = '\0';
}

/* Builds a 65-byte secp256k1 signature (r on curve with even y, low-s, v=0x1b)
   starting with 0xbad at run time so g4 stays at 1 40-hex literal. */
static void tn_make_bogus_sig(char out[133]) {
  out[0] = '0';
  out[1] = 'x';
  out[2] = 'b';
  out[3] = 'a';
  out[4] = 'd';
  memset(out + 5, '0', 60);
  out[65] = '2';
  memset(out + 66, '1', 64);
  out[130] = '1';
  out[131] = 'b';
  out[132] = '\0';
}

static void tn_make_good_sig(char out[133]) {
  out[0] = '0';
  out[1] = 'x';
  memset(out + 2, '1', 64);
  memset(out + 66, '2', 64);
  out[130] = '1';
  out[131] = 'b';
  out[132] = '\0';
}

static int tn_is_hex(char c) {
  return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

static int tn_has_leak_pattern(const char *s) {
  size_t i;
  size_t hex_run = 0;
  for (i = 0; s[i] != '\0'; i++) {
    if (s[i] == '0' && (s[i + 1] == 'x' || s[i + 1] == 'X')) return 1;
    if (tn_is_hex(s[i])) {
      hex_run++;
      if (hex_run >= 16) return 1;
    } else {
      hex_run = 0;
    }
  }
  return 0;
}

static int tn_ascii_ieq(const char *a, const char *b) {
  size_t i;
  if (a == NULL || b == NULL) return 0;
  for (i = 0; a[i] != '\0' && b[i] != '\0'; i++) {
    char ca = a[i] >= 'A' && a[i] <= 'Z' ? (char)(a[i] - 'A' + 'a') : a[i];
    char cb = b[i] >= 'A' && b[i] <= 'Z' ? (char)(b[i] - 'A' + 'a') : b[i];
    if (ca != cb) return 0;
  }
  return a[i] == '\0' && b[i] == '\0';
}

static int tn_parse_u64(const char *s, uint64_t *out) {
  uint64_t v = 0;
  size_t i;
  if (s == NULL || s[0] == '\0' || (s[0] == '0' && s[1] != '\0')) return 0;
  for (i = 0; s[i] != '\0'; i++) {
    uint64_t d;
    if (s[i] < '0' || s[i] > '9') return 0;
    d = (uint64_t)(s[i] - '0');
    if (v > (UINT64_MAX - d) / 10) return 0;
    v = v * 10 + d;
  }
  *out = v;
  return 1;
}

static int tn_hex_bytes_exact(const char *s, size_t bytes) {
  size_t i;
  size_t need = 2 + bytes * 2;
  if (s == NULL || strlen(s) != need || s[0] != '0' || s[1] != 'x') return 0;
  for (i = 2; i < need; i++) {
    if (!tn_is_hex(s[i])) return 0;
  }
  return 1;
}

static int tn_hex_bytes_min(const char *s, size_t min_bytes) {
  size_t len;
  size_t i;
  if (s == NULL || s[0] != '0' || s[1] != 'x') return 0;
  len = strlen(s);
  if (len < 2 + min_bytes * 2 || (len % 2) != 0) return 0;
  for (i = 2; i < len; i++) {
    if (!tn_is_hex(s[i])) return 0;
  }
  return 1;
}

static const char *tn_json_str(const JsonValue *obj, const char *key) {
  const JsonValue *v = json_member(obj, key);
  if (v == NULL || v->kind != JSON_STRING || strlen(v->text) != v->len) return NULL;
  return v->text;
}

static int tn_has_secret_substr(const char *buf, const char *secret, int check_prefix16) {
  size_t slen;
  if (secret == NULL || secret[0] == '\0') return 0;
  if (strstr(buf, secret) != NULL) return 1;
  slen = strlen(secret);
  if (check_prefix16 && slen >= 16) {
    char pfx[17];
    memcpy(pfx, secret, 16);
    pfx[16] = '\0';
    if (strstr(buf, pfx) != NULL) return 1;
  }
  return 0;
}

static void tn_say(TnOut *o, const char *fmt, ...) {
  char buf[512];
  const char *line = buf;
  size_t len;
  va_list ap;
  int n;
  if (o == NULL) return;
  va_start(ap, fmt);
  n = vsnprintf(buf, sizeof buf, fmt, ap);
  va_end(ap);
  if (n < 0 || (size_t)n >= sizeof buf) {
    buf[sizeof buf - 1] = '\0';
    line = "FAIL: serve testnet: redaction";
    o->leak = 1;
  } else if (tn_has_leak_pattern(buf) || tn_has_secret_substr(buf, o->secret_payment, 1) ||
             tn_has_secret_substr(buf, o->secret_fac, 0)) {
    line = "FAIL: serve testnet: redaction";
    o->leak = 1;
  }
  len = strlen(line);
  if (o->f != NULL) {
    fwrite(line, 1, len, o->f);
    fputc('\n', o->f);
  }
  if (o->cap != NULL) {
    (void)tn_buf_add(o->cap, line, len);
    (void)tn_buf_add(o->cap, "\n", 1);
  }
}

static int tn_reason_safe(const char *s) {
  size_t i;
  size_t len;
  if (s == NULL || s[0] == '\0') return 0;
  len = strlen(s);
  if (len > 63) return 0;
  for (i = 0; i < len; i++) {
    char c = s[i];
    int ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '.' ||
             c == ':' || c == '-' || c == ' ';
    if (!ok) return 0;
  }
  return !tn_has_leak_pattern(s);
}

static const char *tn_guard_text(int guard) {
  static const char *const texts[21] = {
    "PONTOON_PAY_TO is necessary",
    "PONTOON_PAY_TO is not an address",
    "PONTOON_FACILITATOR_URL is necessary",
    "PONTOON_FACILITATOR_URL is not a valid facilitator URL",
    "governed offer price exceeds the 10000 atomic spend cap",
    "PONTOON_TESTNET_PAYMENT is necessary",
    "PONTOON_TESTNET_PAYMENT is not a PAYMENT-SIGNATURE value",
    "payment: accepted.scheme is not exact",
    "payment: accepted.network is not eip155:84532",
    "payment: accepted.asset is not the base-sepolia USDC contract",
    "payment: accepted.amount does not match the governed offer or cap",
    "payment: accepted.payTo is not PONTOON_PAY_TO",
    "payment: x402_payment_check refused accepted fields",
    "payment: authorization.to is not PONTOON_PAY_TO",
    "payment: authorization.from is not an address",
    "payment: authorization.from is PONTOON_PAY_TO",
    "payment: authorization.value does not match the governed offer or cap",
    "payment: authorization.validAfter is in the future",
    "payment: authorization.validBefore is less than 60 s from now",
    "payment: authorization.nonce is not 32 bytes of hex",
    "payment: payload.signature is not 65 or more bytes of hex",
  };
  if (guard < 1 || guard > 21) return "preflight guard failed";
  return texts[guard - 1];
}

static int tn_preflight(const TnInputs *in, long long now, TnConfig *cfg) {
  static char dec[X402_HEADER_MAX + 1];
  static char chk_dec[X402_HEADER_MAX + 1];
  char chk_reason[X402_REASON_MAX];
  size_t pay_len;
  size_t dec_len = 0;
  size_t chk_len = 0;
  Doc doc;
  const JsonValue *accepted;
  const JsonValue *payload;
  const JsonValue *auth;
  const char *want_net;
  const char *s;
  uint64_t cents = 0;
  uint64_t atomic = 0;
  uint64_t u = 0;
  int fail = 0;
  memset(cfg, 0, sizeof *cfg);
  if (in == NULL || in->pay_to == NULL || in->pay_to[0] == '\0') return 1;
  cfg->in = *in;
  if (!x402_address_ok(in->pay_to)) return 2;
  if (in->facilitator == NULL || in->facilitator[0] == '\0') return 3;
  if (!x402_facilitator_url_ok(in->facilitator)) return 4;
  want_net = (in->network != NULL && in->network[0] != '\0') ? in->network : TN_NETWORK;
  cfg->net = x402_network_find(want_net);
  cfg->tool = x402_tool_find(TN_TOOL_NAME);
  if (cfg->net == NULL || cfg->net->id != X402_NET_BASE_SEPOLIA || strcmp(cfg->net->caip2, TN_CAIP2) != 0) return 9;
  if (cfg->tool == NULL || !in->has_prices || !x402_tool_cents(&in->prices, cfg->tool, &cents) ||
      !x402_cents_to_atomic(cents, &atomic) || atomic > TN_SPEND_CAP ||
      x402_offer_init(&cfg->offer, cfg->net, cfg->tool, in->pay_to, cents, NULL, NULL) != X402_OFFER_OK) {
    return 5;
  }
  if (in->payment == NULL || in->payment[0] == '\0') return 6;
  pay_len = strlen(in->payment);
  if (pay_len > X402_HEADER_MAX) return 7;
  if (!b64_decode(in->payment, pay_len, (unsigned char *)dec, sizeof dec - 1, &dec_len) || dec_len == 0) return 7;
  dec[dec_len] = '\0';
  doc_open(&doc, dec, dec_len);
  if (!doc.ok || doc.root.kind != JSON_OBJECT) {
    doc_close(&doc);
    return 7;
  }
  accepted = json_member(&doc.root, "accepted");
  payload = json_member(&doc.root, "payload");
  auth = (payload != NULL && payload->kind == JSON_OBJECT) ? json_member(payload, "authorization") : NULL;
  if (accepted == NULL || accepted->kind != JSON_OBJECT || payload == NULL || payload->kind != JSON_OBJECT ||
      auth == NULL || auth->kind != JSON_OBJECT) {
    doc_close(&doc);
    return 7;
  }
  s = tn_json_str(accepted, "scheme");
  if (s == NULL || strcmp(s, "exact") != 0) fail = 8;
  if (fail == 0) {
    s = tn_json_str(accepted, "network");
    if (s == NULL || strcmp(s, TN_CAIP2) != 0) fail = 9;
  }
  if (fail == 0) {
    s = tn_json_str(accepted, "asset");
    if (s == NULL || strcmp(s, cfg->offer.asset) != 0) fail = 10;
  }
  if (fail == 0) {
    s = tn_json_str(accepted, "amount");
    if (s == NULL || strcmp(s, cfg->offer.amount) != 0 || !tn_parse_u64(s, &u) || u > TN_SPEND_CAP) fail = 11;
  }
  if (fail == 0) {
    s = tn_json_str(accepted, "payTo");
    if (s == NULL || strcmp(s, cfg->offer.pay_to) != 0) fail = 12;
  }
  if (fail == 0) {
    if (!x402_payment_check(in->payment, pay_len, &cfg->offer, chk_dec, sizeof chk_dec, &chk_len, chk_reason,
                            sizeof chk_reason)) {
      fail = 13;
    }
  }
  if (fail == 0) {
    s = tn_json_str(auth, "to");
    if (s == NULL || !tn_ascii_ieq(s, in->pay_to)) fail = 14;
  }
  if (fail == 0) {
    s = tn_json_str(auth, "from");
    if (s == NULL || !x402_address_ok(s)) {
      fail = 15;
    } else if (tn_ascii_ieq(s, in->pay_to)) {
      fail = 16;
    }
  }
  if (fail == 0) {
    s = tn_json_str(auth, "value");
    if (s == NULL || strcmp(s, cfg->offer.amount) != 0 || !tn_parse_u64(s, &u) || u > TN_SPEND_CAP) fail = 17;
  }
  if (fail == 0) {
    s = tn_json_str(auth, "validAfter");
    if (s == NULL || !tn_parse_u64(s, &u) || now < 0 || u > (uint64_t)now) fail = 18;
  }
  if (fail == 0) {
    s = tn_json_str(auth, "validBefore");
    if (s == NULL || !tn_parse_u64(s, &u) || now < 0 || u < (uint64_t)now + (uint64_t)TN_VALID_MARGIN_S) fail = 19;
  }
  if (fail == 0) {
    s = tn_json_str(auth, "nonce");
    if (!tn_hex_bytes_exact(s, 32)) fail = 20;
  }
  if (fail == 0) {
    s = tn_json_str(payload, "signature");
    if (!tn_hex_bytes_min(s, 65)) fail = 21;
  }
  doc_close(&doc);
  return fail;
}

static int tn_is_local_fault(const char *err) {
  static const char *const LOCAL[] = {
    "payment required",
    "invalid PAYMENT-SIGNATURE header",
    "bad_header",
    "bad_base64",
    "bad_json",
    "bad_version",
    "bad_payload",
    "bad_accepted",
    "accepted_scheme",
    "accepted_network",
    "accepted_amount",
    "accepted_asset",
    "accepted_pay_to",
    "accepted_timeout",
    "accepted_extra",
    "transfer_method",
  };
  size_t i;
  if (err == NULL) return 1;
  for (i = 0; i < sizeof LOCAL / sizeof LOCAL[0]; i++) {
    if (strcmp(err, LOCAL[i]) == 0) return 1;
  }
  return 0;
}

static void tn_reply_error(const HttpResp *r, char *dst, size_t cap) {
  Doc doc;
  const char *err;
  if (cap == 0) return;
  dst[0] = '\0';
  if (r == NULL || r->body == NULL || r->body_len == 0) return;
  doc_open(&doc, r->body, r->body_len);
  if (doc.ok && doc.root.kind == JSON_OBJECT) {
    err = tn_json_str(&doc.root, "error");
    if (err != NULL && strlen(err) < cap) strcpy(dst, err);
  }
  doc_close(&doc);
}

static int tn_check_refusal(const HttpResp *r) {
  Doc doc;
  const char *err;
  int ok = 0;
  if (r->status != 402 || r->hdr_required == NULL || r->hdr_required[0] == '\0' || r->hdr_response != NULL ||
      r->body == NULL) {
    return 0;
  }
  doc_open(&doc, r->body, r->body_len);
  if (doc.ok && doc.root.kind == JSON_OBJECT) {
    err = tn_json_str(&doc.root, "error");
    ok = json_member(&doc.root, "content") == NULL && err != NULL && err[0] != '\0' && !tn_is_local_fault(err);
  }
  doc_close(&doc);
  return ok;
}

static int tn_check_tool_body(const HttpResp *r) {
  Doc doc;
  int ok = 0;
  if (r->status != 200 || r->body == NULL || r->body_len == 0) return 0;
  doc_open(&doc, r->body, r->body_len);
  if (doc.ok && doc.root.kind == JSON_OBJECT) {
    const JsonValue *ie = json_member(&doc.root, "isError");
    const JsonValue *ct = json_member(&doc.root, "content");
    if (ie != NULL && ie->kind == JSON_FALSE && ct != NULL && ct->kind == JSON_ARRAY && ct->count >= 1 &&
        ct->first != NULL && ct->first->kind == JSON_OBJECT) {
      const char *tp = tn_json_str(ct->first, "type");
      const char *tx = tn_json_str(ct->first, "text");
      ok = tp != NULL && strcmp(tp, "text") == 0 && tx != NULL && strstr(tx, "Amount") != NULL;
    }
  }
  doc_close(&doc);
  return ok;
}

static int tn_check_payment_response(const HttpResp *r, const X402Offer *offer) {
  static unsigned char dec[X402_REPLY_MAX + 1];
  size_t dec_len = 0;
  Doc doc;
  int ok = 0;
  if (r->status != 200 || r->hdr_response == NULL || r->hdr_response[0] == '\0' || r->hdr_required != NULL) return 0;
  if (!b64_decode(r->hdr_response, strlen(r->hdr_response), dec, sizeof dec - 1, &dec_len) || dec_len == 0) return 0;
  dec[dec_len] = '\0';
  doc_open(&doc, (const char *)dec, dec_len);
  if (doc.ok && doc.root.kind == JSON_OBJECT) {
    const JsonValue *suc = json_member(&doc.root, "success");
    const char *tx = tn_json_str(&doc.root, "transaction");
    const char *net_s = tn_json_str(&doc.root, "network");
    const JsonValue *payer = json_member(&doc.root, "payer");
    ok = suc != NULL && suc->kind == JSON_TRUE && tn_hex_bytes_exact(tx, 32) && net_s != NULL &&
         strcmp(net_s, offer->network) == 0 &&
         (payer == NULL || x402_address_ok(tn_json_str(&doc.root, "payer")));
  }
  doc_close(&doc);
  return ok;
}

static int tn_col_eq(const char *p, size_t n, const char *want) {
  size_t wlen = strlen(want);
  return n == wlen && memcmp(p, want, n) == 0;
}

static int tn_parse_u64_n(const char *s, size_t n, uint64_t *out) {
  char tmp[32];
  if (n == 0 || n >= sizeof tmp) return 0;
  memcpy(tmp, s, n);
  tmp[n] = '\0';
  return tn_parse_u64(tmp, out);
}

static int tn_buf_has_leak(const char *data, size_t len) {
  size_t i;
  size_t hex_run = 0;
  for (i = 0; i < len; i++) {
    if (data[i] == '0' && i + 1 < len && (data[i + 1] == 'x' || data[i + 1] == 'X')) return 1;
    if (i + 7 <= len && memcmp(data + i, "PAYMENT", 7) == 0) return 1;
    if (tn_is_hex(data[i])) {
      hex_run++;
      if (hex_run >= 16) return 1;
    } else {
      hex_run = 0;
    }
  }
  return 0;
}

static int tn_check_count_log_buf(const char *data, size_t len, const X402Offer *offer, int *refused_at) {
  size_t pos = 0;
  unsigned long rows = 0;
  uint64_t sum_cents = 0;
  int got_refused = TN_REFUSED_NONE;
  if (refused_at != NULL) *refused_at = TN_REFUSED_NONE;
  if (offer == NULL || data == NULL || len == 0 || memchr(data, '\0', len) != NULL || tn_buf_has_leak(data, len)) {
    return 0;
  }
  while (pos < len) {
    const char *nl = memchr(data + pos, '\n', len - pos);
    size_t llen;
    const char *cols[7];
    size_t clens[7];
    size_t c = 0;
    size_t start = pos;
    size_t k;
    char want_seq[8];
    uint64_t cents = 0;
    if (nl == NULL) return 0;
    llen = (size_t)(nl - (data + pos));
    for (k = 0; k <= llen; k++) {
      if (k == llen || data[pos + k] == '\t') {
        if (c >= 7) return 0;
        cols[c] = data + start;
        clens[c] = (size_t)((data + pos + k) - (data + start));
        if (clens[c] == 0) return 0;
        c++;
        start = pos + k + 1;
      }
    }
    if (c != 7) return 0;
    rows++;
    if (rows > 4) return 0;
    snprintf(want_seq, sizeof want_seq, "%lu", rows);
    if (!tn_col_eq(cols[0], clens[0], want_seq) || !tn_col_eq(cols[1], clens[1], "POST") ||
        !tn_col_eq(cols[2], clens[2], TN_TOOL_TARGET) || !tn_col_eq(cols[3], clens[3], TN_TOOL_NAME)) {
      return 0;
    }
    if (!tn_parse_u64_n(cols[6], clens[6], &cents) || cents > UINT64_MAX - sum_cents) return 0;
    sum_cents += cents;
    if (rows == 1) {
      if (!tn_col_eq(cols[4], clens[4], "402") || !tn_col_eq(cols[5], clens[5], "challenge") || cents != 0) return 0;
    } else if (rows == 2) {
      if (!tn_col_eq(cols[4], clens[4], "402") || !tn_col_eq(cols[5], clens[5], "verify_fail") || cents != 0) return 0;
    } else if (rows == 3) {
      uint64_t atomic = 0;
      if (!tn_col_eq(cols[4], clens[4], "200") || !tn_col_eq(cols[5], clens[5], "settled") || cents != offer->cents ||
          !x402_cents_to_atomic(cents, &atomic) || atomic > TN_SPEND_CAP) {
        return 0;
      }
    } else {
      if (!tn_col_eq(cols[4], clens[4], "402") || cents != 0) return 0;
      if (tn_col_eq(cols[5], clens[5], "verify_fail")) {
        got_refused = TN_REFUSED_VERIFY;
      } else if (tn_col_eq(cols[5], clens[5], "settle_fail")) {
        got_refused = TN_REFUSED_SETTLE;
      } else {
        return 0;
      }
    }
    pos = (size_t)(nl - data) + 1;
  }
  {
    uint64_t sum_atomic = 0;
    if (rows != 4 || got_refused == TN_REFUSED_NONE || sum_cents != offer->cents ||
        !x402_cents_to_atomic(sum_cents, &sum_atomic) || sum_atomic > TN_SPEND_CAP) {
      return 0;
    }
  }
  if (refused_at != NULL) *refused_at = got_refused;
  return 1;
}

static int tn_check_count_log_file(const char *path, const X402Offer *offer, int *refused_at) {
  char *text = NULL;
  size_t len = 0;
  int ok = read_file_all(path, &text, &len) && tn_check_count_log_buf(text, len, offer, refused_at);
  free(text);
  return ok;
}

static int tn_count_log_states(const char *path, char *dst, size_t cap, int *rows_out) {
  char *text = NULL;
  size_t len = 0;
  size_t pos = 0;
  size_t out_len = 0;
  int rows = 0;
  int ok;
  if (rows_out != NULL) *rows_out = 0;
  if (cap == 0) return 0;
  dst[0] = '\0';
  ok = read_file_all(path, &text, &len);
  while (ok && pos < len) {
    const char *nl = memchr(text + pos, '\n', len - pos);
    size_t llen;
    const char *cols[7];
    size_t clens[7];
    size_t c = 0;
    size_t start = pos;
    size_t k;
    const char *tok = "?";
    size_t tlen;
    if (nl == NULL) {
      ok = 0;
      break;
    }
    llen = (size_t)(nl - (text + pos));
    for (k = 0; k <= llen; k++) {
      if (k == llen || text[pos + k] == '\t') {
        if (c >= 7) {
          ok = 0;
          break;
        }
        cols[c] = text + start;
        clens[c] = (size_t)((text + pos + k) - (text + start));
        c++;
        start = pos + k + 1;
      }
    }
    if (!ok || c != 7) {
      ok = 0;
      break;
    }
    if (tn_col_eq(cols[5], clens[5], "free")) {
      tok = "free";
    } else if (tn_col_eq(cols[5], clens[5], "challenge")) {
      tok = "challenge";
    } else if (tn_col_eq(cols[5], clens[5], "verify_fail")) {
      tok = "verify_fail";
    } else if (tn_col_eq(cols[5], clens[5], "settle_fail")) {
      tok = "settle_fail";
    } else if (tn_col_eq(cols[5], clens[5], "settled")) {
      tok = "settled";
    } else if (tn_col_eq(cols[5], clens[5], "upstream_err")) {
      tok = "upstream_err";
    }
    tlen = strlen(tok);
    if ((rows > 0 ? 1 : 0) + tlen + 1 > cap - out_len) {
      ok = 0;
      break;
    }
    if (rows > 0) dst[out_len++] = ',';
    memcpy(dst + out_len, tok, tlen);
    out_len += tlen;
    dst[out_len] = '\0';
    rows++;
    pos = (size_t)(nl - text) + 1;
  }
  free(text);
  if (rows_out != NULL) *rows_out = rows;
  return ok && rows > 0;
}

static void tn_fail_check(TnOut *out, TnOut *err, int num, const char *name, const HttpResp *r) {
  char reason[128];
  tn_say(out, "serve testnet check %d %s: FAIL", num, name);
  reason[0] = '\0';
  if (r != NULL) tn_reply_error(r, reason, sizeof reason);
  if (tn_reason_safe(reason)) {
    tn_say(err, "FAIL: serve testnet: %s reason=%s", name, reason);
  } else {
    tn_say(err, "FAIL: serve testnet: %s", name);
  }
}

static int tn_make_b64_payment(char *hdr, size_t hdr_cap, int version, const char *scheme, const char *network,
                               const char *asset, const char *acc_amt, const char *acc_pay_to, int timeout_s,
                               const char *extra_name, const char *extra_ver, const char *xfer_method,
                               const char *auth_from, const char *auth_to, const char *auth_val,
                               const char *valid_after, const char *valid_before, const char *nonce, const char *sig) {
  char json[4096];
  char extra_tail[128];
  int n;
  size_t hlen = 0;
  extra_tail[0] = '\0';
  if (xfer_method != NULL) {
    n = snprintf(extra_tail, sizeof extra_tail, ",\"assetTransferMethod\":\"%s\"", xfer_method);
    if (n <= 0 || (size_t)n >= sizeof extra_tail) return 0;
  }
  n = snprintf(json, sizeof json,
               "{\"x402Version\":%d,\"accepted\":{\"scheme\":\"%s\",\"network\":\"%s\",\"amount\":\"%s\","
               "\"asset\":\"%s\",\"payTo\":\"%s\",\"maxTimeoutSeconds\":%d,"
               "\"extra\":{\"name\":\"%s\",\"version\":\"%s\"%s}},"
               "\"payload\":{\"signature\":\"%s\",\"authorization\":{\"from\":\"%s\",\"to\":\"%s\","
               "\"value\":\"%s\",\"validAfter\":\"%s\",\"validBefore\":\"%s\",\"nonce\":\"%s\"}}}",
               version, scheme, network, acc_amt, asset, acc_pay_to, timeout_s, extra_name, extra_ver, extra_tail, sig,
               auth_from, auth_to, auth_val, valid_after, valid_before, nonce);
  if (n <= 0 || (size_t)n >= sizeof json) return 0;
  return x402_header_encode(json, (size_t)n, hdr, hdr_cap, &hlen);
}

static int tn_run(const TnConfig *cfg, const TnPaths *paths, const char *count_log, long long now, TnOut *out,
                  TnOut *err, TnResult *res) {
  StubProc srv;
  char want_url[256];
  char *av[24];
  int ac = 0;
  int stopped = 0;
  int srv_code = -1;
  int srv_ok = 0;
  memset(res, 0, sizeof *res);
  memset(&srv, 0, sizeof srv);
  srv.pid = -1;
  srv.out_fd = -1;
  if (out != NULL) {
    out->secret_payment = cfg->in.payment;
    out->secret_fac = cfg->in.facilitator;
  }
  if (err != NULL) {
    err->secret_payment = cfg->in.payment;
    err->secret_fac = cfg->in.facilitator;
  }
  (void)unlink(count_log);
  av[ac++] = (char *)paths->serve_bin;
  av[ac++] = (char *)"--pay-to";
  av[ac++] = (char *)cfg->in.pay_to;
  av[ac++] = (char *)"--facilitator";
  av[ac++] = (char *)cfg->in.facilitator;
  av[ac++] = (char *)"--network";
  av[ac++] = (char *)TN_NETWORK;
  av[ac++] = (char *)"--pontoond";
  av[ac++] = (char *)paths->pontoond_bin;
  av[ac++] = (char *)"--langc";
  av[ac++] = (char *)paths->langc_bin;
  av[ac++] = (char *)"--price-module";
  av[ac++] = (char *)paths->t1_wasm;
  av[ac++] = (char *)"--price-log";
  av[ac++] = (char *)paths->price_log;
  av[ac++] = (char *)"--count-log";
  av[ac++] = (char *)count_log;
  av[ac++] = (char *)"--port";
  av[ac++] = (char *)"0";
  av[ac++] = (char *)"--max-requests";
  av[ac++] = (char *)"4";
  av[ac] = NULL;
  if (!start_serve_proc(&srv, paths->serve_bin, av, NULL, NULL)) {
    tn_say(err, "FAIL: serve testnet: start langc-serve");
    tn_say(out, "serve testnet check 1 unpaid 402: not run");
    tn_say(out, "serve testnet check 2 verify refusal: not run");
    tn_say(out, "serve testnet check 3 paid call: not run");
    tn_say(out, "serve testnet check 4 replay refusal: not run");
    tn_say(out, "serve testnet count log: 0 of 1");
    tn_say(out, "serve testnet: 0 of %d", TESTNET_CHECKS);
    res->leak = out->leak || err->leak;
    return 0;
  }
  snprintf(want_url, sizeof want_url, "%s%s", srv.url, TN_TOOL_TARGET);
  /* C1: unpaid 402 */
  {
    HttpResp rep;
    uint64_t amt = 0;
    int sent = http_post_json_ms(srv.port, TN_TOOL_TARGET, NULL, "{}", 2, TN_IO_TIMEOUT_MS, &rep);
    int ok = sent && tn_parse_u64(cfg->offer.amount, &amt) && amt <= TN_SPEND_CAP && rep.hdr_response == NULL &&
             check_402_reply(&rep, &cfg->offer, want_url, "payment required");
    if (ok) {
      res->passed++;
      tn_say(out, "serve testnet check 1 unpaid 402: ok");
    } else {
      stopped = 1;
      tn_fail_check(out, err, 1, "unpaid 402", sent ? &rep : NULL);
    }
    http_resp_free(&rep);
  }
  /* C2: verify refusal */
  if (stopped) {
    tn_say(out, "serve testnet check 2 verify refusal: not run");
  } else {
    char c2_hdr[4096];
    char bogus_payer[X402_ADDRESS_LEN + 1];
    char bogus_sig[133];
    char seed[64];
    char c2_nonce[67];
    char vb_str[32];
    HttpResp rep;
    int built;
    int sent = 0;
    int ok = 0;
    memset(&rep, 0, sizeof rep);
    make_runtime_addr(bogus_payer, '2');
    if (tn_ascii_ieq(cfg->in.pay_to, bogus_payer)) make_runtime_addr(bogus_payer, '3');
    tn_make_bogus_sig(bogus_sig);
    snprintf(seed, sizeof seed, "pontoon-s19-c2-%lld-%ld", now, (long)getpid());
    tn_sha256_hex(seed, c2_nonce);
    snprintf(vb_str, sizeof vb_str, "%lld", now + 600);
    built = tn_make_b64_payment(c2_hdr, sizeof c2_hdr, X402_VERSION, "exact", cfg->offer.network, cfg->offer.asset,
                                cfg->offer.amount, cfg->offer.pay_to, X402_MAX_TIMEOUT_SECONDS, cfg->offer.eip712_name,
                                cfg->offer.eip712_version, NULL, bogus_payer, cfg->offer.pay_to, cfg->offer.amount, "0",
                                vb_str, c2_nonce, bogus_sig);
    if (built) {
      sent = http_post_json_ms(srv.port, TN_TOOL_TARGET, c2_hdr, "{}", 2, TN_IO_TIMEOUT_MS, &rep);
      ok = sent && tn_check_refusal(&rep);
    }
    if (ok) {
      res->passed++;
      tn_say(out, "serve testnet check 2 verify refusal: ok");
    } else {
      stopped = 1;
      tn_fail_check(out, err, 2, "verify refusal", sent ? &rep : NULL);
    }
    http_resp_free(&rep);
  }
  /* C3: paid call */
  if (stopped) {
    tn_say(out, "serve testnet check 3 paid call: not run");
  } else {
    HttpResp rep;
    int sent = http_post_json_ms(srv.port, TN_TOOL_TARGET, cfg->in.payment, "{}", 2, TN_IO_TIMEOUT_MS, &rep);
    int ok = sent && tn_check_payment_response(&rep, &cfg->offer) && tn_check_tool_body(&rep);
    if (ok) {
      res->passed++;
      tn_say(out, "serve testnet check 3 paid call: ok tx_format=ok amount=%s", cfg->offer.amount);
    } else {
      stopped = 1;
      tn_fail_check(out, err, 3, "paid call", sent ? &rep : NULL);
    }
    http_resp_free(&rep);
  }
  /* C4: replay refusal */
  if (stopped) {
    tn_say(out, "serve testnet check 4 replay refusal: not run");
  } else {
    HttpResp rep;
    int sent = http_post_json_ms(srv.port, TN_TOOL_TARGET, cfg->in.payment, "{}", 2, TN_IO_TIMEOUT_MS, &rep);
    int ok = sent && tn_check_refusal(&rep);
    if (!ok) {
      stopped = 1;
      tn_fail_check(out, err, 4, "replay refusal", sent ? &rep : NULL);
    }
    http_resp_free(&rep);
  }
  if (!stopped) {
    int refused_at = TN_REFUSED_NONE;
    int clog_ok;
    const char *at_s;
    srv_ok = wait_stub_exit(&srv, 10000, &srv_code) && srv_code == 0;
    kill_stub(&srv);
    clog_ok = tn_check_count_log_file(count_log, &cfg->offer, &refused_at);
    res->refused_at = refused_at;
    res->clog_ok = srv_ok && clog_ok;
    res->passed++;
    at_s = refused_at == TN_REFUSED_SETTLE ? "settle" : (refused_at == TN_REFUSED_VERIFY ? "verify" : "unknown");
    tn_say(out, "serve testnet check 4 replay refusal: ok refused_at=%s", at_s);
    if (!srv_ok) {
      tn_say(err, "FAIL: serve testnet: server did not exit 0");
    } else if (!clog_ok) {
      tn_say(err, "FAIL: serve testnet: count log");
    }
    tn_say(out, "serve testnet count log: %d of 1", res->clog_ok ? 1 : 0);
    tn_say(out, "serve testnet: %d of %d", res->passed, TESTNET_CHECKS);
  } else {
    char states[256];
    int st_rows = 0;
    if (srv.pid > 0) kill(srv.pid, SIGTERM);
    (void)wait_stub_exit(&srv, TN_IO_TIMEOUT_MS, &srv_code);
    kill_stub(&srv);
    if (tn_count_log_states(count_log, states, sizeof states, &st_rows)) {
      tn_say(out, "serve testnet: count log states: %s", states);
    }
    res->clog_ok = 0;
    tn_say(out, "serve testnet count log: 0 of 1");
    tn_say(out, "serve testnet: %d of %d", res->passed, TESTNET_CHECKS);
  }
  res->leak = out->leak || err->leak;
  return res->passed == TESTNET_CHECKS && res->clog_ok && !res->leak;
}

static int tn_make_402_resp(const X402Offer *offer, const char *url, const char *err_msg, HttpResp *r) {
  X402Challenge ch;
  const char *b64;
  size_t blen;
  memset(r, 0, sizeof *r);
  if (!x402_build_challenge(offer, url, NULL, err_msg, &ch)) return 0;
  b64 = ch.header + strlen("PAYMENT-REQUIRED: ");
  blen = ch.header_len - strlen("PAYMENT-REQUIRED: ") - 2;
  r->status = 402;
  snprintf(r->hdr_cache, sizeof r->hdr_cache, "no-store");
  r->body = malloc(ch.body_len + 1);
  r->hdr_required = malloc(blen + 1);
  if (r->body == NULL || r->hdr_required == NULL) {
    http_resp_free(r);
    return 0;
  }
  memcpy(r->body, ch.body, ch.body_len + 1);
  r->body_len = ch.body_len;
  memcpy(r->hdr_required, b64, blen);
  r->hdr_required[blen] = '\0';
  return 1;
}

static int tn_make_receipt_resp(const char *receipt_json, HttpResp *r) {
  char hdr[4096];
  size_t hlen = 0;
  memset(r, 0, sizeof *r);
  if (!x402_header_encode(receipt_json, strlen(receipt_json), hdr, sizeof hdr, &hlen)) return 0;
  r->status = 200;
  r->hdr_response = malloc(hlen + 1);
  if (r->hdr_response == NULL) {
    http_resp_free(r);
    return 0;
  }
  memcpy(r->hdr_response, hdr, hlen + 1);
  return 1;
}

static int tn_guard_check(const char *name, int ok) {
  if (!ok) fprintf(stderr, "FAIL: serve testnet guard: %s\n", name);
  return ok ? 1 : 0;
}

static int tn_run_guards(long long now, const char *pontoond_bin, const char *t1_wasm, const char *fixtures_dir) {
  static const char fac_ok[] = "https://facilitator.example/x402";
  static const char want_url[] = "http://127.0.0.1:8080/v1/tools/list-base";
  static const char log_good[] =
      "1\tPOST\t/v1/tools/list-base\tlist-base\t402\tchallenge\t0\n"
      "2\tPOST\t/v1/tools/list-base\tlist-base\t402\tverify_fail\t0\n"
      "3\tPOST\t/v1/tools/list-base\tlist-base\t200\tsettled\t1\n"
      "4\tPOST\t/v1/tools/list-base\tlist-base\t402\tverify_fail\t0\n";
  static const char log_settle_fail[] =
      "1\tPOST\t/v1/tools/list-base\tlist-base\t402\tchallenge\t0\n"
      "2\tPOST\t/v1/tools/list-base\tlist-base\t402\tverify_fail\t0\n"
      "3\tPOST\t/v1/tools/list-base\tlist-base\t200\tsettled\t1\n"
      "4\tPOST\t/v1/tools/list-base\tlist-base\t402\tsettle_fail\t0\n";
  static const char log_3rows[] =
      "1\tPOST\t/v1/tools/list-base\tlist-base\t402\tchallenge\t0\n"
      "2\tPOST\t/v1/tools/list-base\tlist-base\t402\tverify_fail\t0\n"
      "3\tPOST\t/v1/tools/list-base\tlist-base\t200\tsettled\t1\n";
  static const char log_over[] =
      "1\tPOST\t/v1/tools/list-base\tlist-base\t402\tchallenge\t0\n"
      "2\tPOST\t/v1/tools/list-base\tlist-base\t402\tverify_fail\t0\n"
      "3\tPOST\t/v1/tools/list-base\tlist-base\t200\tsettled\t5\n"
      "4\tPOST\t/v1/tools/list-base\tlist-base\t402\tverify_fail\t0\n";
  static const char log_r4_settled_402[] =
      "1\tPOST\t/v1/tools/list-base\tlist-base\t402\tchallenge\t0\n"
      "2\tPOST\t/v1/tools/list-base\tlist-base\t402\tverify_fail\t0\n"
      "3\tPOST\t/v1/tools/list-base\tlist-base\t200\tsettled\t1\n"
      "4\tPOST\t/v1/tools/list-base\tlist-base\t402\tsettled\t0\n";
  static const char log_r4_settled_200[] =
      "1\tPOST\t/v1/tools/list-base\tlist-base\t402\tchallenge\t0\n"
      "2\tPOST\t/v1/tools/list-base\tlist-base\t402\tverify_fail\t0\n"
      "3\tPOST\t/v1/tools/list-base\tlist-base\t200\tsettled\t1\n"
      "4\tPOST\t/v1/tools/list-base\tlist-base\t200\tsettled\t1\n";
  const X402Network *net_sep = x402_network_find(TN_NETWORK);
  const X402Network *net_main = x402_network_find("base");
  const X402ToolSpec *tool = x402_tool_find(TN_TOOL_NAME);
  char pay_to[X402_ADDRESS_LEN + 1];
  char payer[X402_ADDRESS_LEN + 1];
  char other_addr[X402_ADDRESS_LEN + 1];
  char alt_asset[X402_ADDRESS_LEN + 1];
  char good_sig[133];
  char tx64[67];
  char tx65[68];
  char tx63[66];
  char good_hdr[4096];
  char bad_hdr[4096];
  char log_leak[512];
  char nonce[67];
  char vb_ok[32];
  char va_fut[32];
  char vb_short[32];
  X402Offer off_sep;
  X402Offer off_main;
  X402Offer off_5c;
  X402Offer off_other;
  TnConfig cfg;
  TnInputs in;
  int passed = 0;
  if (net_sep == NULL || net_main == NULL || tool == NULL) return 0;
  make_runtime_addr(pay_to, '1');
  make_runtime_addr(payer, '2');
  make_runtime_addr(other_addr, '3');
  make_runtime_addr(alt_asset, '4');
  tn_make_good_sig(good_sig);
  tn_make_hex_fill(tx64, 64, 'a');
  tn_make_hex_fill(tx65, 65, 'a');
  tn_make_hex_fill(tx63, 63, 'a');
  if (x402_offer_init(&off_sep, net_sep, tool, pay_to, 1, NULL, NULL) != X402_OFFER_OK ||
      x402_offer_init(&off_main, net_main, tool, pay_to, 1, alt_asset, "USD Coin") != X402_OFFER_OK ||
      x402_offer_init(&off_5c, net_sep, tool, pay_to, 5, NULL, NULL) != X402_OFFER_OK ||
      x402_offer_init(&off_other, net_sep, tool, other_addr, 1, NULL, NULL) != X402_OFFER_OK) {
    return 0;
  }
  tn_sha256_hex("pontoon-s19-guard-nonce", nonce);
  snprintf(vb_ok, sizeof vb_ok, "%lld", now + 600);
  snprintf(va_fut, sizeof va_fut, "%lld", now + 10);
  snprintf(vb_short, sizeof vb_short, "%lld", now + 59);
  if (!tn_make_b64_payment(good_hdr, sizeof good_hdr, X402_VERSION, "exact", TN_CAIP2, net_sep->asset, off_sep.amount,
                           pay_to, X402_MAX_TIMEOUT_SECONDS, net_sep->eip712_name, net_sep->eip712_version, NULL, payer,
                           pay_to, off_sep.amount, "0", vb_ok, nonce, good_sig)) {
    return 0;
  }
  memset(&in, 0, sizeof in);
  in.pay_to = pay_to;
  in.facilitator = fac_ok;
  in.payment = good_hdr;
  in.network = TN_NETWORK;
  in.has_prices = 1;
  in.prices.cents[0] = 1;
  in.prices.cents[1] = 5;
  in.prices.cents[2] = 20;
  /* 1: baseline good inputs pass (both https:// and http://127.0.0.1) */
  {
    TnInputs t_http = in;
    t_http.facilitator = "http://127.0.0.1:8080/facilitator";
    passed += tn_guard_check("baseline", tn_preflight(&in, now, &cfg) == 0 && tn_preflight(&t_http, now, &cfg) == 0);
  }
  /* 2..22: preflight guards P1 to P21 */
  {
    TnInputs t = in;
    t.pay_to = NULL;
    passed += tn_guard_check("P1 pay_to absent", tn_preflight(&t, now, &cfg) == 1);
  }
  {
    TnInputs t = in;
    t.pay_to = "not-an-address";
    passed += tn_guard_check("P2 pay_to bad", tn_preflight(&t, now, &cfg) == 2);
  }
  {
    TnInputs t = in;
    t.facilitator = NULL;
    passed += tn_guard_check("P3 facilitator absent", tn_preflight(&t, now, &cfg) == 3);
  }
  {
    TnInputs t1 = in;
    TnInputs t2 = in;
    TnInputs t3 = in;
    t1.facilitator = "ftp://facilitator.example/x402";
    t2.facilitator = "https://user:pass@facilitator.example/x402";
    t3.facilitator = "https://facilitator.example/x402?k=1";
    passed += tn_guard_check("P4 facilitator url", tn_preflight(&t1, now, &cfg) == 4 &&
                                                       tn_preflight(&t2, now, &cfg) == 4 &&
                                                       tn_preflight(&t3, now, &cfg) == 4);
  }
  {
    TnInputs t_over = in;
    TnInputs t_none = in;
    TnInputs t_amend = in;
    TnInputs t_bad = in;
    char path_am[PRICES_PATH_MAX];
    char path_bad[PRICES_PATH_MAX];
    char perr[160];
    int ok_p5;
    t_over.prices.cents[0] = 2;
    t_none.has_prices = 0;
    snprintf(path_am, sizeof path_am, "%s/prices-amend.log", fixtures_dir);
    snprintf(path_bad, sizeof path_bad, "%s/prices-bad.log", fixtures_dir);
    t_amend.has_prices = prices_load(pontoond_bin, t1_wasm, path_am, &t_amend.prices, perr, sizeof perr);
    t_bad.has_prices = prices_load(pontoond_bin, t1_wasm, path_bad, &t_bad.prices, perr, sizeof perr);
    ok_p5 = tn_preflight(&t_over, now, &cfg) == 5 && tn_preflight(&t_none, now, &cfg) == 5 && t_amend.has_prices == 1 &&
            t_amend.prices.cents[0] == 2 && tn_preflight(&t_amend, now, &cfg) == 5 && t_bad.has_prices == 0 &&
            tn_preflight(&t_bad, now, &cfg) == 5;
    passed += tn_guard_check("P5 governed spend cap", ok_p5);
  }
  {
    TnInputs t = in;
    t.payment = NULL;
    passed += tn_guard_check("P6 payment absent", tn_preflight(&t, now, &cfg) == 6);
  }
  {
    static char huge_json[12304];
    static char huge[X402_HEADER_MAX + 64];
    char no_auth_hdr[512];
    size_t jlen = 0;
    size_t huge_len = 0;
    size_t hlen = 0;
    TnInputs t = in;
    int ok;
    t.payment = "not-base64!";
    ok = tn_preflight(&t, now, &cfg) == 7;
    if (ok && b64_decode(good_hdr, strlen(good_hdr), (unsigned char *)huge_json, sizeof huge_json - 1, &jlen) &&
        jlen > 0 && jlen < 12300) {
      memset(huge_json + jlen, ' ', 12300 - jlen);
      huge_json[12300] = '\0';
      ok = x402_header_encode(huge_json, 12300, huge, sizeof huge, &huge_len) && huge_len > X402_HEADER_MAX;
      t.payment = huge;
      ok = ok && tn_preflight(&t, now, &cfg) == 7;
    } else {
      ok = 0;
    }
    if (ok && x402_header_encode("{\"x402Version\":2,\"accepted\":{},\"payload\":{}}", 44, no_auth_hdr,
                                 sizeof no_auth_hdr, &hlen)) {
      t.payment = no_auth_hdr;
      ok = tn_preflight(&t, now, &cfg) == 7;
    } else {
      ok = 0;
    }
    passed += tn_guard_check("P7 payment decode and max", ok);
  }
  {
    TnInputs t = in;
    int ok = tn_make_b64_payment(bad_hdr, sizeof bad_hdr, X402_VERSION, "upto", TN_CAIP2, net_sep->asset,
                                 off_sep.amount, pay_to, X402_MAX_TIMEOUT_SECONDS, net_sep->eip712_name,
                                 net_sep->eip712_version, NULL, payer, pay_to, off_sep.amount, "0", vb_ok, nonce,
                                 good_sig);
    t.payment = bad_hdr;
    passed += tn_guard_check("P8 scheme", ok && tn_preflight(&t, now, &cfg) == 8);
  }
  {
    TnInputs t = in;
    TnInputs t_net = in;
    int ok = tn_make_b64_payment(bad_hdr, sizeof bad_hdr, X402_VERSION, "exact", net_main->caip2, net_sep->asset,
                                 off_sep.amount, pay_to, X402_MAX_TIMEOUT_SECONDS, net_sep->eip712_name,
                                 net_sep->eip712_version, NULL, payer, pay_to, off_sep.amount, "0", vb_ok, nonce,
                                 good_sig);
    t.payment = bad_hdr;
    t_net.network = "base";
    passed += tn_guard_check("P9 network lock", ok && tn_preflight(&t, now, &cfg) == 9 &&
                                                    tn_preflight(&t_net, now, &cfg) == 9);
  }
  {
    TnInputs t = in;
    int ok = tn_make_b64_payment(bad_hdr, sizeof bad_hdr, X402_VERSION, "exact", TN_CAIP2, alt_asset, off_sep.amount,
                                 pay_to, X402_MAX_TIMEOUT_SECONDS, net_sep->eip712_name, net_sep->eip712_version, NULL,
                                 payer, pay_to, off_sep.amount, "0", vb_ok, nonce, good_sig);
    t.payment = bad_hdr;
    passed += tn_guard_check("P10 asset", ok && tn_preflight(&t, now, &cfg) == 10);
  }
  {
    TnInputs t = in;
    int ok = tn_make_b64_payment(bad_hdr, sizeof bad_hdr, X402_VERSION, "exact", TN_CAIP2, net_sep->asset, "50000",
                                 pay_to, X402_MAX_TIMEOUT_SECONDS, net_sep->eip712_name, net_sep->eip712_version, NULL,
                                 payer, pay_to, off_sep.amount, "0", vb_ok, nonce, good_sig);
    t.payment = bad_hdr;
    passed += tn_guard_check("P11 accepted amount", ok && tn_preflight(&t, now, &cfg) == 11);
  }
  {
    TnInputs t = in;
    int ok = tn_make_b64_payment(bad_hdr, sizeof bad_hdr, X402_VERSION, "exact", TN_CAIP2, net_sep->asset,
                                 off_sep.amount, other_addr, X402_MAX_TIMEOUT_SECONDS, net_sep->eip712_name,
                                 net_sep->eip712_version, NULL, payer, pay_to, off_sep.amount, "0", vb_ok, nonce,
                                 good_sig);
    t.payment = bad_hdr;
    passed += tn_guard_check("P12 accepted payTo", ok && tn_preflight(&t, now, &cfg) == 12);
  }
  {
    TnInputs t = in;
    int ok = 1;
    ok = ok && tn_make_b64_payment(bad_hdr, sizeof bad_hdr, X402_VERSION, "exact", TN_CAIP2, net_sep->asset,
                                   off_sep.amount, pay_to, 30, net_sep->eip712_name, net_sep->eip712_version, NULL,
                                   payer, pay_to, off_sep.amount, "0", vb_ok, nonce, good_sig);
    t.payment = bad_hdr;
    ok = ok && tn_preflight(&t, now, &cfg) == 13;
    ok = ok && tn_make_b64_payment(bad_hdr, sizeof bad_hdr, X402_VERSION, "exact", TN_CAIP2, net_sep->asset,
                                   off_sep.amount, pay_to, X402_MAX_TIMEOUT_SECONDS, net_sep->eip712_name,
                                   net_sep->eip712_version, "permit2", payer, pay_to, off_sep.amount, "0", vb_ok, nonce,
                                   good_sig);
    t.payment = bad_hdr;
    ok = ok && tn_preflight(&t, now, &cfg) == 13;
    passed += tn_guard_check("P13 x402_payment_check", ok);
  }
  {
    TnInputs t = in;
    int ok = tn_make_b64_payment(bad_hdr, sizeof bad_hdr, X402_VERSION, "exact", TN_CAIP2, net_sep->asset,
                                 off_sep.amount, pay_to, X402_MAX_TIMEOUT_SECONDS, net_sep->eip712_name,
                                 net_sep->eip712_version, NULL, payer, other_addr, off_sep.amount, "0", vb_ok, nonce,
                                 good_sig);
    t.payment = bad_hdr;
    passed += tn_guard_check("P14 auth to", ok && tn_preflight(&t, now, &cfg) == 14);
  }
  {
    TnInputs t = in;
    int ok = tn_make_b64_payment(bad_hdr, sizeof bad_hdr, X402_VERSION, "exact", TN_CAIP2, net_sep->asset,
                                 off_sep.amount, pay_to, X402_MAX_TIMEOUT_SECONDS, net_sep->eip712_name,
                                 net_sep->eip712_version, NULL, "0x1234", pay_to, off_sep.amount, "0", vb_ok, nonce,
                                 good_sig);
    t.payment = bad_hdr;
    passed += tn_guard_check("P15 auth from", ok && tn_preflight(&t, now, &cfg) == 15);
  }
  {
    TnInputs t = in;
    int ok = tn_make_b64_payment(bad_hdr, sizeof bad_hdr, X402_VERSION, "exact", TN_CAIP2, net_sep->asset,
                                 off_sep.amount, pay_to, X402_MAX_TIMEOUT_SECONDS, net_sep->eip712_name,
                                 net_sep->eip712_version, NULL, pay_to, pay_to, off_sep.amount, "0", vb_ok, nonce,
                                 good_sig);
    t.payment = bad_hdr;
    passed += tn_guard_check("P16 auth from eq payTo", ok && tn_preflight(&t, now, &cfg) == 16);
  }
  {
    TnInputs t = in;
    int ok = tn_make_b64_payment(bad_hdr, sizeof bad_hdr, X402_VERSION, "exact", TN_CAIP2, net_sep->asset,
                                 off_sep.amount, pay_to, X402_MAX_TIMEOUT_SECONDS, net_sep->eip712_name,
                                 net_sep->eip712_version, NULL, payer, pay_to, "10001", "0", vb_ok, nonce, good_sig);
    t.payment = bad_hdr;
    passed += tn_guard_check("P17 auth value", ok && tn_preflight(&t, now, &cfg) == 17);
  }
  {
    TnInputs t = in;
    int ok = tn_make_b64_payment(bad_hdr, sizeof bad_hdr, X402_VERSION, "exact", TN_CAIP2, net_sep->asset,
                                 off_sep.amount, pay_to, X402_MAX_TIMEOUT_SECONDS, net_sep->eip712_name,
                                 net_sep->eip712_version, NULL, payer, pay_to, off_sep.amount, va_fut, vb_ok, nonce,
                                 good_sig);
    t.payment = bad_hdr;
    passed += tn_guard_check("P18 validAfter", ok && tn_preflight(&t, now, &cfg) == 18);
  }
  {
    TnInputs t = in;
    int ok = tn_make_b64_payment(bad_hdr, sizeof bad_hdr, X402_VERSION, "exact", TN_CAIP2, net_sep->asset,
                                 off_sep.amount, pay_to, X402_MAX_TIMEOUT_SECONDS, net_sep->eip712_name,
                                 net_sep->eip712_version, NULL, payer, pay_to, off_sep.amount, "0", vb_short, nonce,
                                 good_sig);
    t.payment = bad_hdr;
    passed += tn_guard_check("P19 validBefore", ok && tn_preflight(&t, now, &cfg) == 19);
  }
  {
    TnInputs t = in;
    int ok = tn_make_b64_payment(bad_hdr, sizeof bad_hdr, X402_VERSION, "exact", TN_CAIP2, net_sep->asset,
                                 off_sep.amount, pay_to, X402_MAX_TIMEOUT_SECONDS, net_sep->eip712_name,
                                 net_sep->eip712_version, NULL, payer, pay_to, off_sep.amount, "0", vb_ok, "0x1234",
                                 good_sig);
    t.payment = bad_hdr;
    passed += tn_guard_check("P20 nonce", ok && tn_preflight(&t, now, &cfg) == 20);
  }
  {
    TnInputs t = in;
    int ok = tn_make_b64_payment(bad_hdr, sizeof bad_hdr, X402_VERSION, "exact", TN_CAIP2, net_sep->asset,
                                 off_sep.amount, pay_to, X402_MAX_TIMEOUT_SECONDS, net_sep->eip712_name,
                                 net_sep->eip712_version, NULL, payer, pay_to, off_sep.amount, "0", vb_ok, nonce,
                                 "0x1234");
    t.payment = bad_hdr;
    passed += tn_guard_check("P21 signature", ok && tn_preflight(&t, now, &cfg) == 21);
  }
  /* 23..29: 7 reply cases */
  {
    HttpResp r_ok;
    HttpResp r_bad;
    int ok;
    memset(&r_ok, 0, sizeof r_ok);
    memset(&r_bad, 0, sizeof r_bad);
    ok = tn_make_402_resp(&off_sep, want_url, NULL, &r_ok) &&
         check_402_reply(&r_ok, &off_sep, want_url, "payment required") &&
         tn_make_402_resp(&off_main, want_url, NULL, &r_bad) &&
         !check_402_reply(&r_bad, &off_sep, want_url, "payment required");
    http_resp_free(&r_ok);
    http_resp_free(&r_bad);
    passed += tn_guard_check("402 wrong network", ok);
  }
  {
    HttpResp r_bad;
    int ok;
    memset(&r_bad, 0, sizeof r_bad);
    ok = tn_make_402_resp(&off_5c, want_url, NULL, &r_bad) &&
         !check_402_reply(&r_bad, &off_sep, want_url, "payment required");
    http_resp_free(&r_bad);
    passed += tn_guard_check("402 wrong amount", ok);
  }
  {
    HttpResp r_bad;
    int ok;
    memset(&r_bad, 0, sizeof r_bad);
    ok = tn_make_402_resp(&off_other, want_url, NULL, &r_bad) &&
         !check_402_reply(&r_bad, &off_sep, want_url, "payment required");
    http_resp_free(&r_bad);
    passed += tn_guard_check("402 wrong payTo", ok);
  }
  {
    HttpResp r_fac;
    HttpResp r_loc;
    HttpResp r_chal;
    int ok;
    memset(&r_fac, 0, sizeof r_fac);
    memset(&r_loc, 0, sizeof r_loc);
    memset(&r_chal, 0, sizeof r_chal);
    ok = tn_make_402_resp(&off_sep, want_url, "invalid_signature", &r_fac) && tn_check_refusal(&r_fac) &&
         tn_make_402_resp(&off_sep, want_url, "accepted_amount", &r_loc) && !tn_check_refusal(&r_loc) &&
         tn_make_402_resp(&off_sep, want_url, NULL, &r_chal) && !tn_check_refusal(&r_chal);
    http_resp_free(&r_fac);
    http_resp_free(&r_loc);
    http_resp_free(&r_chal);
    passed += tn_guard_check("refusal vs local fault", ok);
  }
  {
    char j_ok[512];
    char j_bad[512];
    HttpResp r_ok;
    HttpResp r_bad;
    int ok;
    memset(&r_ok, 0, sizeof r_ok);
    memset(&r_bad, 0, sizeof r_bad);
    snprintf(j_ok, sizeof j_ok, "{\"success\":true,\"transaction\":\"%s\",\"network\":\"%s\",\"payer\":\"%s\"}", tx64,
             TN_CAIP2, payer);
    snprintf(j_bad, sizeof j_bad, "{\"success\":false,\"transaction\":\"%s\",\"network\":\"%s\",\"payer\":\"%s\"}",
             tx64, TN_CAIP2, payer);
    ok = tn_make_receipt_resp(j_ok, &r_ok) && tn_check_payment_response(&r_ok, &off_sep) &&
         tn_make_receipt_resp(j_bad, &r_bad) && !tn_check_payment_response(&r_bad, &off_sep);
    http_resp_free(&r_ok);
    http_resp_free(&r_bad);
    passed += tn_guard_check("receipt success false", ok);
  }
  {
    char j_bad[512];
    HttpResp r_bad;
    int ok;
    memset(&r_bad, 0, sizeof r_bad);
    snprintf(j_bad, sizeof j_bad, "{\"success\":true,\"transaction\":\"%s\",\"network\":\"%s\",\"payer\":\"%s\"}", tx64,
             net_main->caip2, payer);
    ok = tn_make_receipt_resp(j_bad, &r_bad) && !tn_check_payment_response(&r_bad, &off_sep);
    http_resp_free(&r_bad);
    passed += tn_guard_check("receipt wrong network", ok);
  }
  {
    char j65[512];
    char j63[512];
    HttpResp r65;
    HttpResp r63;
    int ok;
    memset(&r65, 0, sizeof r65);
    memset(&r63, 0, sizeof r63);
    snprintf(j65, sizeof j65, "{\"success\":true,\"transaction\":\"%s\",\"network\":\"%s\",\"payer\":\"%s\"}", tx65,
             TN_CAIP2, payer);
    snprintf(j63, sizeof j63, "{\"success\":true,\"transaction\":\"%s\",\"network\":\"%s\",\"payer\":\"%s\"}", tx63,
             TN_CAIP2, payer);
    ok = tn_make_receipt_resp(j65, &r65) && !tn_check_payment_response(&r65, &off_sep) &&
         tn_make_receipt_resp(j63, &r63) && !tn_check_payment_response(&r63, &off_sep);
    http_resp_free(&r65);
    http_resp_free(&r63);
    passed += tn_guard_check("receipt tx length", ok);
  }
  /* 30..35: 6 count log cases */
  {
    int ra = TN_REFUSED_NONE;
    passed += tn_guard_check("log 3 rows", !tn_check_count_log_buf(log_3rows, sizeof log_3rows - 1, &off_sep, &ra));
  }
  {
    int ra = TN_REFUSED_NONE;
    passed += tn_guard_check("log overcap cents", !tn_check_count_log_buf(log_over, sizeof log_over - 1, &off_sep, &ra));
  }
  {
    int ra = TN_REFUSED_NONE;
    int ok = !tn_check_count_log_buf(log_r4_settled_402, sizeof log_r4_settled_402 - 1, &off_sep, &ra) &&
             !tn_check_count_log_buf(log_r4_settled_200, sizeof log_r4_settled_200 - 1, &off_sep, &ra);
    passed += tn_guard_check("log row 4 settled", ok);
  }
  {
    int ra = TN_REFUSED_NONE;
    int n = snprintf(log_leak, sizeof log_leak,
                     "1\tPOST\t/v1/tools/list-base\tlist-base\t402\tchallenge\t0\n"
                     "2\tPOST\t/v1/tools/list-base\tlist-base\t402\tverify_fail\t0\n"
                     "3\tPOST\t/v1/tools/list-base\t%s\t200\tsettled\t1\n"
                     "4\tPOST\t/v1/tools/list-base\tlist-base\t402\tverify_fail\t0\n",
                     pay_to);
    passed += tn_guard_check("log hex leak", n > 0 && !tn_check_count_log_buf(log_leak, (size_t)n, &off_sep, &ra));
  }
  {
    int ra = TN_REFUSED_NONE;
    int ok = tn_check_count_log_buf(log_settle_fail, sizeof log_settle_fail - 1, &off_sep, &ra) &&
             ra == TN_REFUSED_SETTLE;
    passed += tn_guard_check("log row 4 settle_fail", ok);
  }
  {
    int ra = TN_REFUSED_NONE;
    int ok = tn_check_count_log_buf(log_good, sizeof log_good - 1, &off_sep, &ra) && ra == TN_REFUSED_VERIFY;
    passed += tn_guard_check("log good", ok);
  }
  /* 36..37: 2 output redaction cases */
  {
    TnBuf cap1 = {0};
    TnBuf cap2 = {0};
    TnBuf cap3 = {0};
    TnBuf cap4 = {0};
    TnOut o1;
    TnOut o2;
    TnOut o3;
    TnOut o4;
    int ok;
    memset(&o1, 0, sizeof o1);
    memset(&o2, 0, sizeof o2);
    memset(&o3, 0, sizeof o3);
    memset(&o4, 0, sizeof o4);
    o1.cap = &cap1;
    o2.cap = &cap2;
    o3.cap = &cap3;
    o3.secret_payment = good_hdr;
    o4.cap = &cap4;
    o4.secret_fac = fac_ok;
    tn_say(&o1, "addr %s", pay_to);
    tn_say(&o2, "hex 0123456789abcdef");
    tn_say(&o3, "pay %.32s", good_hdr);
    tn_say(&o4, "url %s", fac_ok);
    ok = o1.leak == 1 && cap1.data != NULL && strcmp(cap1.data, "FAIL: serve testnet: redaction\n") == 0 &&
         o2.leak == 1 && cap2.data != NULL && strcmp(cap2.data, "FAIL: serve testnet: redaction\n") == 0 &&
         o3.leak == 1 && cap3.data != NULL && strcmp(cap3.data, "FAIL: serve testnet: redaction\n") == 0 &&
         o4.leak == 1 && cap4.data != NULL && strcmp(cap4.data, "FAIL: serve testnet: redaction\n") == 0;
    free(cap1.data);
    free(cap2.data);
    free(cap3.data);
    free(cap4.data);
    passed += tn_guard_check("tn_say redaction", ok);
  }
  {
    char hex40[41];
    memset(hex40, 'a', 40);
    hex40[40] = '\0';
    passed += tn_guard_check("tn_reason_safe",
                             tn_reason_safe("invalid_exact_evm_payload_signature") == 1 &&
                                 tn_reason_safe(hex40) == 0 && tn_reason_safe(pay_to) == 0);
  }
  return passed;
}

static int tn_check_stop_log_file(const char *path) {
  static const char want[] =
      "1\tPOST\t/v1/tools/list-base\tlist-base\t402\tchallenge\t0\n"
      "2\tPOST\t/v1/tools/list-base\tlist-base\t502\tupstream_err\t0\n";
  char *text = NULL;
  size_t len = 0;
  int ok = read_file_all(path, &text, &len) && len == sizeof want - 1 && memcmp(text, want, len) == 0 &&
           !tn_buf_has_leak(text, len);
  free(text);
  return ok;
}

static int tn_buf_clean(const TnBuf *b, const char *pay_to, const char *payer, const char *pay_hdr,
                        const char *stub_tx, const char *fac_url) {
  const char *s = (b != NULL && b->data != NULL) ? b->data : "";
  if (strstr(s, "0x") != NULL || strstr(s, "0X") != NULL) return 0;
  if (pay_to != NULL && pay_to[0] != '\0' && strstr(s, pay_to) != NULL) return 0;
  if (payer != NULL && payer[0] != '\0' && strstr(s, payer) != NULL) return 0;
  if (pay_hdr != NULL && pay_hdr[0] != '\0' && strstr(s, pay_hdr) != NULL) return 0;
  if (stub_tx != NULL && stub_tx[0] != '\0' && strstr(s, stub_tx) != NULL) return 0;
  if (fac_url != NULL && fac_url[0] != '\0' && strstr(s, fac_url) != NULL) return 0;
  return !tn_has_leak_pattern(s);
}

static int run_testnet(const char *serve_bin, const char *langc_bin, const char *pontoond_bin, const char *t1_wasm,
                       const char *price_log, const char *count_log) {
  TnPaths paths;
  TnInputs in;
  TnConfig cfg;
  TnOut out;
  TnOut err;
  TnResult res;
  char perr[160];
  int guard;
  long long now = (long long)time(NULL);
  memset(&out, 0, sizeof out);
  memset(&err, 0, sizeof err);
  memset(&in, 0, sizeof in);
  out.f = stdout;
  err.f = stderr;
  paths.serve_bin = serve_bin;
  paths.langc_bin = langc_bin;
  paths.pontoond_bin = pontoond_bin;
  paths.t1_wasm = t1_wasm;
  paths.price_log = price_log;
  in.pay_to = getenv("PONTOON_PAY_TO");
  in.facilitator = getenv("PONTOON_FACILITATOR_URL");
  in.payment = getenv("PONTOON_TESTNET_PAYMENT");
  in.network = TN_NETWORK;
  out.secret_payment = in.payment;
  out.secret_fac = in.facilitator;
  err.secret_payment = in.payment;
  err.secret_fac = in.facilitator;
  if (in.pay_to != NULL && in.pay_to[0] != '\0' && x402_address_ok(in.pay_to) && in.facilitator != NULL &&
      in.facilitator[0] != '\0' && x402_facilitator_url_ok(in.facilitator)) {
    in.has_prices = prices_load(pontoond_bin, t1_wasm, price_log, &in.prices, perr, sizeof perr);
  }
  guard = tn_preflight(&in, now, &cfg);
  if (guard != 0) {
    tn_say(&err, "FAIL: serve testnet: %s", tn_guard_text(guard));
    tn_say(&out, "serve testnet: 0 of %d", TESTNET_CHECKS);
    return 1;
  }
  return tn_run(&cfg, &paths, count_log, now, &out, &err, &res) ? 0 : 1;
}

static int run_testnet_selftest(const char *serve_bin, const char *langc_bin, const char *pontoond_bin,
                                const char *stub_bin, const char *t1_wasm, const char *fixtures_dir,
                                const char *count_log) {
  static const char want_live[] =
      "serve testnet check 1 unpaid 402: ok\n"
      "serve testnet check 2 verify refusal: ok\n"
      "serve testnet check 3 paid call: ok tx_format=ok amount=10000\n"
      "serve testnet check 4 replay refusal: ok refused_at=verify\n"
      "serve testnet count log: 1 of 1\n"
      "serve testnet: 4 of 4\n";
  const X402Network *net = x402_network_find(TN_NETWORK);
  const X402ToolSpec *tool = x402_tool_find(TN_TOOL_NAME);
  StubProc stub;
  TnPaths paths;
  X402Prices gen_prices;
  X402Offer offer;
  char path_gen[PRICES_PATH_MAX];
  char perr[160];
  char pay_to[X402_ADDRESS_LEN + 1];
  char payer[X402_ADDRESS_LEN + 1];
  char good_sig[133];
  char stub_url[128];
  char dead_url[128];
  char pay_hdr[4096];
  char st_nonce[67];
  char stub_tx[67];
  char vb_str[32];
  long long now = (long long)time(NULL);
  TnBuf cap_out1 = {0};
  TnBuf cap_err1 = {0};
  TnBuf cap_out2 = {0};
  TnBuf cap_err2 = {0};
  TnOut out1;
  TnOut err1;
  TnOut out2;
  TnOut err2;
  TnResult res1;
  TnResult res2;
  int self_n = 0;
  int stats_ok = 0;
  int clog_ok = 0;
  int stop_ok = 0;
  int guards = 0;
  int redact_ok = 0;
  int have_prices = 0;
  memset(&stub, 0, sizeof stub);
  stub.pid = -1;
  stub.out_fd = -1;
  memset(&out1, 0, sizeof out1);
  memset(&err1, 0, sizeof err1);
  memset(&out2, 0, sizeof out2);
  memset(&err2, 0, sizeof err2);
  memset(&res1, 0, sizeof res1);
  memset(&res2, 0, sizeof res2);
  memset(&gen_prices, 0, sizeof gen_prices);
  out1.cap = &cap_out1;
  err1.cap = &cap_err1;
  out2.cap = &cap_out2;
  err2.cap = &cap_err2;
  stub_url[0] = '\0';
  dead_url[0] = '\0';
  pay_hdr[0] = '\0';
  stub_tx[0] = '\0';
  make_runtime_addr(pay_to, '1');
  make_runtime_addr(payer, '2');
  tn_make_good_sig(good_sig);
  snprintf(path_gen, sizeof path_gen, "%s/prices-genesis.log", fixtures_dir);
  paths.serve_bin = serve_bin;
  paths.langc_bin = langc_bin;
  paths.pontoond_bin = pontoond_bin;
  paths.t1_wasm = t1_wasm;
  paths.price_log = path_gen;
  tn_sha256_hex("pontoon-s19-selftest-nonce-1", st_nonce);
  tn_sha256_hex(st_nonce, stub_tx);
  snprintf(vb_str, sizeof vb_str, "%lld", now + 600);
  have_prices = prices_load(pontoond_bin, t1_wasm, path_gen, &gen_prices, perr, sizeof perr);
  if (net != NULL && tool != NULL && have_prices &&
      x402_offer_init(&offer, net, tool, pay_to, gen_prices.cents[0], NULL, NULL) == X402_OFFER_OK &&
      tn_make_b64_payment(pay_hdr, sizeof pay_hdr, X402_VERSION, "exact", offer.network, offer.asset, offer.amount,
                          offer.pay_to, X402_MAX_TIMEOUT_SECONDS, offer.eip712_name, offer.eip712_version, NULL, payer,
                          offer.pay_to, offer.amount, "0", vb_str, st_nonce, good_sig) &&
      start_stub(&stub, stub_bin, NULL)) {
    TnInputs in1;
    TnConfig cfg1;
    int pre;
    int run_ok = 0;
    int stub_code = -1;
    int stub_exit_ok;
    snprintf(stub_url, sizeof stub_url, "%s", stub.url);
    memset(&in1, 0, sizeof in1);
    in1.pay_to = pay_to;
    in1.facilitator = stub_url;
    in1.payment = pay_hdr;
    in1.network = TN_NETWORK;
    in1.has_prices = 1;
    in1.prices = gen_prices;
    pre = tn_preflight(&in1, now, &cfg1);
    if (pre == 0) {
      run_ok = tn_run(&cfg1, &paths, count_log, now, &out1, &err1, &res1);
      if (run_ok && cap_out1.data != NULL && strcmp(cap_out1.data, want_live) == 0 && cap_err1.len == 0 &&
          !res1.leak) {
        self_n = TESTNET_CHECKS;
      } else {
        self_n = res1.passed < TESTNET_CHECKS ? res1.passed : TESTNET_CHECKS - 1;
      }
      clog_ok = res1.clog_ok;
    }
    stats_ok = check_stats(stub.port, 3, 1, 1);
    kill(stub.pid, SIGTERM);
    stub_exit_ok = wait_stub_exit(&stub, 10000, &stub_code) && stub_code == 0;
    kill_stub(&stub);
    stats_ok = stats_ok && stub_exit_ok;
  }
  /* Stop rule: facilitator on a closed loopback port stops after C2. */
  if (pay_hdr[0] != '\0' && have_prices) {
    unsigned closed_port = 0;
    size_t slen = strlen(count_log) + 6;
    char *stop_log = malloc(slen);
    if (stop_log != NULL && bind_closed_port(&closed_port)) {
      TnInputs in2;
      TnConfig cfg2;
      int run2;
      snprintf(stop_log, slen, "%s.stop", count_log);
      snprintf(dead_url, sizeof dead_url, "http://127.0.0.1:%u", closed_port);
      memset(&in2, 0, sizeof in2);
      in2.pay_to = pay_to;
      in2.facilitator = dead_url;
      in2.payment = pay_hdr;
      in2.network = TN_NETWORK;
      in2.has_prices = 1;
      in2.prices = gen_prices;
      if (tn_preflight(&in2, now, &cfg2) == 0) {
        run2 = tn_run(&cfg2, &paths, stop_log, now, &out2, &err2, &res2);
        stop_ok = !run2 && res2.passed == 1 && !res2.clog_ok && !res2.leak && cap_out2.data != NULL &&
                  strstr(cap_out2.data, "serve testnet check 1 unpaid 402: ok\n") != NULL &&
                  strstr(cap_out2.data, "serve testnet check 2 verify refusal: FAIL\n") != NULL &&
                  strstr(cap_out2.data, "serve testnet check 3 paid call: not run\n") != NULL &&
                  strstr(cap_out2.data, "serve testnet check 4 replay refusal: not run\n") != NULL &&
                  strstr(cap_out2.data, "serve testnet: count log states: challenge,upstream_err\n") != NULL &&
                  tn_check_stop_log_file(stop_log);
      }
      (void)unlink(stop_log);
    }
    free(stop_log);
  }
  guards = tn_run_guards(now, pontoond_bin, t1_wasm, fixtures_dir);
  redact_ok = !res1.leak && !res2.leak &&
              tn_buf_clean(&cap_out1, pay_to, payer, pay_hdr, stub_tx, stub_url) &&
              tn_buf_clean(&cap_err1, pay_to, payer, pay_hdr, stub_tx, stub_url) &&
              tn_buf_clean(&cap_out2, pay_to, payer, pay_hdr, stub_tx, dead_url) &&
              tn_buf_clean(&cap_err2, pay_to, payer, pay_hdr, stub_tx, dead_url);
  free(cap_out1.data);
  free(cap_err1.data);
  free(cap_out2.data);
  free(cap_err2.data);
  printf("serve testnet selftest: %d of %d\n", self_n, TESTNET_CHECKS);
  printf("serve testnet stub stats: %d of 1\n", stats_ok ? 1 : 0);
  printf("serve testnet count log: %d of 1\n", clog_ok ? 1 : 0);
  printf("serve testnet stop rule: %d of 1\n", stop_ok ? 1 : 0);
  printf("serve testnet guards: %d of %d\n", guards, TN_GUARD_CHECKS);
  printf("serve testnet redaction: %d of 1\n", redact_ok ? 1 : 0);
  return (self_n == TESTNET_CHECKS && stats_ok && clog_ok && stop_ok && guards == TN_GUARD_CHECKS && redact_ok) ? 0 : 1;
}

static int run_negative(const char *kind) {
  char pay_to[X402_ADDRESS_LEN + 1];
  X402Offer off;
  X402Challenge ch;
  make_runtime_addr(pay_to, '1');
  if (!make_offer(&off, "list-base", 1, pay_to)) return 2;

  if (strcmp(kind, "bad-402") == 0) {
    static const char url[] = "http://127.0.0.1:8080/v1/tools/list-base";
    HttpResp r;
    const char *b64;
    size_t blen;
    memset(&r, 0, sizeof r);
    if (!x402_build_challenge(&off, url, NULL, NULL, &ch)) return 2;
    b64 = ch.header + strlen("PAYMENT-REQUIRED: ");
    blen = ch.header_len - strlen("PAYMENT-REQUIRED: ") - 2;
    r.status = 402;
    snprintf(r.hdr_cache, sizeof r.hdr_cache, "no-store");
    r.body = malloc(ch.body_len + 1);
    r.hdr_required = malloc(blen + 1);
    if (r.body == NULL || r.hdr_required == NULL) {
      http_resp_free(&r);
      return 2;
    }
    memcpy(r.body, ch.body, ch.body_len + 1);
    r.body_len = ch.body_len;
    memcpy(r.hdr_required, b64, blen);
    r.hdr_required[blen] = '\0';
    if (!check_402_reply(&r, &off, url, "payment required")) {
      http_resp_free(&r);
      fprintf(stderr, "FAIL: serve negative bad-402: baseline failed\n");
      return 2;
    }
    r.hdr_required[0] = r.hdr_required[0] == 'A' ? 'B' : 'A';
    if (!check_402_reply(&r, &off, url, "payment required")) {
      http_resp_free(&r);
      fprintf(stderr, "FAIL: serve negative bad-402: PAYMENT-REQUIRED mismatch detected\n");
      return 1;
    }
    http_resp_free(&r);
    return 0;
  }

  if (strcmp(kind, "bad-replay") == 0) {
    static const char url[] = "http://127.0.0.1:8080/v1/tools/list-base";
    HttpResp good;
    HttpResp bad200;
    const char *b64;
    size_t blen;
    memset(&good, 0, sizeof good);
    memset(&bad200, 0, sizeof bad200);
    if (!x402_build_challenge(&off, url, NULL, "replay", &ch)) return 2;
    b64 = ch.header + strlen("PAYMENT-REQUIRED: ");
    blen = ch.header_len - strlen("PAYMENT-REQUIRED: ") - 2;
    good.status = 402;
    snprintf(good.hdr_cache, sizeof good.hdr_cache, "no-store");
    good.body = malloc(ch.body_len + 1);
    good.hdr_required = malloc(blen + 1);
    if (good.body == NULL || good.hdr_required == NULL) {
      http_resp_free(&good);
      return 2;
    }
    memcpy(good.body, ch.body, ch.body_len + 1);
    good.body_len = ch.body_len;
    memcpy(good.hdr_required, b64, blen);
    good.hdr_required[blen] = '\0';
    if (!check_402_reply(&good, &off, url, "replay")) {
      http_resp_free(&good);
      return 2;
    }
    http_resp_free(&good);
    bad200.status = 200;
    bad200.body = malloc(64);
    if (bad200.body == NULL) return 2;
    snprintf(bad200.body, 64, "{\"content\":[{\"type\":\"text\",\"text\":\"ok\"}],\"isError\":false}");
    bad200.body_len = strlen(bad200.body);
    if (!check_402_reply(&bad200, &off, url, "replay")) {
      http_resp_free(&bad200);
      fprintf(stderr, "FAIL: serve negative bad-replay: replay accepted instead of 402\n");
      return 1;
    }
    http_resp_free(&bad200);
    return 0;
  }

  if (strcmp(kind, "bad-path") == 0) {
    HttpResp blocked;
    HttpResp allowed;
    memset(&blocked, 0, sizeof blocked);
    memset(&allowed, 0, sizeof allowed);
    blocked.status = 400;
    blocked.body = malloc(64);
    allowed.status = 200;
    allowed.body = malloc(64);
    if (blocked.body == NULL || allowed.body == NULL) {
      http_resp_free(&blocked);
      http_resp_free(&allowed);
      return 2;
    }
    snprintf(blocked.body, 64, "{\"error\":\"host paths are refused\"}");
    blocked.body_len = strlen(blocked.body);
    snprintf(allowed.body, 64, "{\"content\":[{\"type\":\"text\",\"text\":\"ok\"}],\"isError\":false}");
    allowed.body_len = strlen(allowed.body);
    if (!check_path_blocked(&blocked, 0)) {
      http_resp_free(&blocked);
      http_resp_free(&allowed);
      return 2;
    }
    if (!check_path_blocked(&allowed, 0)) {
      http_resp_free(&blocked);
      http_resp_free(&allowed);
      fprintf(stderr, "FAIL: serve negative bad-path: host path regression detected\n");
      return 1;
    }
    http_resp_free(&blocked);
    http_resp_free(&allowed);
    return 0;
  }

  if (strcmp(kind, "testnet-mainnet") == 0) {
    const X402Network *net_sep = x402_network_find(TN_NETWORK);
    const X402Network *net_main = x402_network_find("base");
    char payer[X402_ADDRESS_LEN + 1];
    char good_sig[133];
    char good_hdr[4096];
    char bad_hdr[4096];
    char nonce[67];
    char vb_str[32];
    long long now = (long long)time(NULL);
    TnInputs in;
    TnConfig cfg;
    make_runtime_addr(payer, '2');
    tn_make_good_sig(good_sig);
    tn_sha256_hex("pontoon-s19-neg-mainnet", nonce);
    snprintf(vb_str, sizeof vb_str, "%lld", now + 600);
    memset(&in, 0, sizeof in);
    in.pay_to = pay_to;
    in.facilitator = "https://facilitator.example/x402";
    in.payment = good_hdr;
    in.network = TN_NETWORK;
    in.has_prices = 1;
    in.prices.cents[0] = 1;
    in.prices.cents[1] = 5;
    in.prices.cents[2] = 20;
    if (net_sep == NULL || net_main == NULL ||
        !tn_make_b64_payment(good_hdr, sizeof good_hdr, X402_VERSION, "exact", TN_CAIP2, net_sep->asset, off.amount,
                             pay_to, X402_MAX_TIMEOUT_SECONDS, net_sep->eip712_name, net_sep->eip712_version, NULL,
                             payer, pay_to, off.amount, "0", vb_str, nonce, good_sig) ||
        tn_preflight(&in, now, &cfg) != 0) {
      fprintf(stderr, "FAIL: serve negative testnet-mainnet: baseline unexpectedly failed\n");
      return 2;
    }
    if (!tn_make_b64_payment(bad_hdr, sizeof bad_hdr, X402_VERSION, "exact", net_main->caip2, net_sep->asset,
                             off.amount, pay_to, X402_MAX_TIMEOUT_SECONDS, net_sep->eip712_name,
                             net_sep->eip712_version, NULL, payer, pay_to, off.amount, "0", vb_str, nonce, good_sig)) {
      fprintf(stderr, "FAIL: serve negative testnet-mainnet: setup failed\n");
      return 2;
    }
    in.payment = bad_hdr;
    if (tn_preflight(&in, now, &cfg) == 9) {
      fprintf(stderr, "FAIL: serve negative testnet-mainnet: mainnet network detected\n");
      return 1;
    }
    fprintf(stderr, "FAIL: serve negative testnet-mainnet: defect was not caught\n");
    return 0;
  }

  if (strcmp(kind, "testnet-overcap") == 0) {
    const X402Network *net_sep = x402_network_find(TN_NETWORK);
    char payer[X402_ADDRESS_LEN + 1];
    char good_sig[133];
    char good_hdr[4096];
    char bad_hdr[4096];
    char nonce[67];
    char vb_str[32];
    long long now = (long long)time(NULL);
    TnInputs in;
    TnInputs in_gov;
    TnConfig cfg;
    make_runtime_addr(payer, '2');
    tn_make_good_sig(good_sig);
    tn_sha256_hex("pontoon-s19-neg-overcap", nonce);
    snprintf(vb_str, sizeof vb_str, "%lld", now + 600);
    memset(&in, 0, sizeof in);
    in.pay_to = pay_to;
    in.facilitator = "https://facilitator.example/x402";
    in.payment = good_hdr;
    in.network = TN_NETWORK;
    in.has_prices = 1;
    in.prices.cents[0] = 1;
    in.prices.cents[1] = 5;
    in.prices.cents[2] = 20;
    if (net_sep == NULL ||
        !tn_make_b64_payment(good_hdr, sizeof good_hdr, X402_VERSION, "exact", TN_CAIP2, net_sep->asset, off.amount,
                             pay_to, X402_MAX_TIMEOUT_SECONDS, net_sep->eip712_name, net_sep->eip712_version, NULL,
                             payer, pay_to, off.amount, "0", vb_str, nonce, good_sig) ||
        tn_preflight(&in, now, &cfg) != 0) {
      fprintf(stderr, "FAIL: serve negative testnet-overcap: baseline unexpectedly failed\n");
      return 2;
    }
    if (!tn_make_b64_payment(bad_hdr, sizeof bad_hdr, X402_VERSION, "exact", TN_CAIP2, net_sep->asset, off.amount,
                             pay_to, X402_MAX_TIMEOUT_SECONDS, net_sep->eip712_name, net_sep->eip712_version, NULL,
                             payer, pay_to, "10001", "0", vb_str, nonce, good_sig)) {
      fprintf(stderr, "FAIL: serve negative testnet-overcap: setup failed\n");
      return 2;
    }
    in_gov = in;
    in_gov.prices.cents[0] = 2;
    in.payment = bad_hdr;
    if (tn_preflight(&in_gov, now, &cfg) == 5 && tn_preflight(&in, now, &cfg) == 17) {
      fprintf(stderr, "FAIL: serve negative testnet-overcap: spend over the cap detected\n");
      return 1;
    }
    fprintf(stderr, "FAIL: serve negative testnet-overcap: defect was not caught\n");
    return 0;
  }

  if (strcmp(kind, "testnet-replay") == 0) {
    static const char good_log[] =
        "1\tPOST\t/v1/tools/list-base\tlist-base\t402\tchallenge\t0\n"
        "2\tPOST\t/v1/tools/list-base\tlist-base\t402\tverify_fail\t0\n"
        "3\tPOST\t/v1/tools/list-base\tlist-base\t200\tsettled\t1\n"
        "4\tPOST\t/v1/tools/list-base\tlist-base\t402\tverify_fail\t0\n";
    static const char bad_log_402[] =
        "1\tPOST\t/v1/tools/list-base\tlist-base\t402\tchallenge\t0\n"
        "2\tPOST\t/v1/tools/list-base\tlist-base\t402\tverify_fail\t0\n"
        "3\tPOST\t/v1/tools/list-base\tlist-base\t200\tsettled\t1\n"
        "4\tPOST\t/v1/tools/list-base\tlist-base\t402\tsettled\t0\n";
    static const char bad_log_200[] =
        "1\tPOST\t/v1/tools/list-base\tlist-base\t402\tchallenge\t0\n"
        "2\tPOST\t/v1/tools/list-base\tlist-base\t402\tverify_fail\t0\n"
        "3\tPOST\t/v1/tools/list-base\tlist-base\t200\tsettled\t1\n"
        "4\tPOST\t/v1/tools/list-base\tlist-base\t200\tsettled\t1\n";
    int ra = TN_REFUSED_NONE;
    if (!tn_check_count_log_buf(good_log, sizeof good_log - 1, &off, &ra)) {
      fprintf(stderr, "FAIL: serve negative testnet-replay: baseline unexpectedly failed\n");
      return 2;
    }
    if (!tn_check_count_log_buf(bad_log_402, sizeof bad_log_402 - 1, &off, &ra) &&
        !tn_check_count_log_buf(bad_log_200, sizeof bad_log_200 - 1, &off, &ra)) {
      fprintf(stderr, "FAIL: serve negative testnet-replay: replay accepted instead of 402\n");
      return 1;
    }
    fprintf(stderr, "FAIL: serve negative testnet-replay: defect was not caught\n");
    return 0;
  }

  if (strcmp(kind, "testnet-leak") == 0) {
    static const char good_log[] =
        "1\tPOST\t/v1/tools/list-base\tlist-base\t402\tchallenge\t0\n"
        "2\tPOST\t/v1/tools/list-base\tlist-base\t402\tverify_fail\t0\n"
        "3\tPOST\t/v1/tools/list-base\tlist-base\t200\tsettled\t1\n"
        "4\tPOST\t/v1/tools/list-base\tlist-base\t402\tverify_fail\t0\n";
    char bad_log[512];
    int n;
    int ra = TN_REFUSED_NONE;
    if (!tn_check_count_log_buf(good_log, sizeof good_log - 1, &off, &ra)) {
      fprintf(stderr, "FAIL: serve negative testnet-leak: baseline unexpectedly failed\n");
      return 2;
    }
    n = snprintf(bad_log, sizeof bad_log,
                 "1\tPOST\t/v1/tools/list-base\tlist-base\t402\tchallenge\t0\n"
                 "2\tPOST\t/v1/tools/list-base\tlist-base\t402\tverify_fail\t0\n"
                 "3\tPOST\t/v1/tools/list-base\t%s\t200\tsettled\t1\n"
                 "4\tPOST\t/v1/tools/list-base\tlist-base\t402\tverify_fail\t0\n",
                 pay_to);
    if (n <= 0 || (size_t)n >= sizeof bad_log) return 2;
    if (!tn_check_count_log_buf(bad_log, (size_t)n, &off, &ra)) {
      fprintf(stderr, "FAIL: serve negative testnet-leak: address in the count log detected\n");
      return 1;
    }
    fprintf(stderr, "FAIL: serve negative testnet-leak: defect was not caught\n");
    return 0;
  }

  fprintf(stderr,
          "usage: servetool --negative "
          "bad-402|bad-replay|bad-path|testnet-mainnet|testnet-overcap|testnet-replay|testnet-leak\n");
  return 2;
}

int main(int argc, char **argv) {
  signal(SIGPIPE, SIG_IGN);
  if ((argc == 2 && strcmp(argv[1], "mcp") == 0) ||
      (argc == 3 && strcmp(argv[1], "--kit") == 0 && strcmp(argv[2], "mcp") == 0)) {
    return run_mock_mcp_child();
  }
  if (argc == 2 && strcmp(argv[1], "--unit") == 0) {
    return run_unit();
  }
  if (argc == 3 && strcmp(argv[1], "--stub") == 0) {
    return run_stub(argv[2]);
  }
  if (argc == 5 && strcmp(argv[1], "--prices") == 0) {
    return run_prices(argv[2], argv[3], argv[4]);
  }
  if (argc == 10 && strcmp(argv[1], "--integration") == 0) {
    return run_integration(argv[0], argv[2], argv[3], argv[4], argv[5], argv[6], argv[7], argv[8], argv[9]);
  }
  if (argc == 8 && strcmp(argv[1], "--testnet") == 0) {
    return run_testnet(argv[2], argv[3], argv[4], argv[5], argv[6], argv[7]);
  }
  if (argc == 9 && strcmp(argv[1], "--testnet-selftest") == 0) {
    return run_testnet_selftest(argv[2], argv[3], argv[4], argv[5], argv[6], argv[7], argv[8]);
  }
  if (argc == 3 && strcmp(argv[1], "--negative") == 0) {
    return run_negative(argv[2]);
  }
  fprintf(stderr,
          "usage: servetool --unit | --stub X402STUB | --prices PONTOOND T1.wasm FIXTURES |\n"
          "       --integration SERVE LANGC PONTOOND X402STUB T1.wasm FIXTURES DOMAIN COUNT_LOG |\n"
          "       --testnet SERVE LANGC PONTOOND T1.wasm PRICE_LOG COUNT_LOG |\n"
          "       --testnet-selftest SERVE LANGC PONTOOND X402STUB T1.wasm FIXTURES COUNT_LOG |\n"
          "       --negative bad-402|bad-replay|bad-path|testnet-mainnet|testnet-overcap|testnet-replay|testnet-leak\n");
  return 2;
}
