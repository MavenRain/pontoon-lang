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

int main(int argc, char **argv) {
  signal(SIGPIPE, SIG_IGN);
  if (argc == 2 && strcmp(argv[1], "--unit") == 0) {
    return run_unit();
  }
  if (argc == 3 && strcmp(argv[1], "--stub") == 0) {
    return run_stub(argv[2]);
  }
  if (argc == 5 && strcmp(argv[1], "--prices") == 0) {
    return run_prices(argv[2], argv[3], argv[4]);
  }
  fprintf(stderr, "usage: servetool --unit | --stub X402STUB | --prices PONTOOND MODULE.wasm FIXTURES_DIR\n");
  return 2;
}
