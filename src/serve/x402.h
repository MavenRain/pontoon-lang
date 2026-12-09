/* The x402 version 2 wire part of `langc serve` (S17a; Q-S17-3, Q-S17-4,
   Q-S17-9 (a)): networks, the tool tiers, the offer of one paid call, the
   402 challenge, the local check of a PAYMENT-SIGNATURE header and the
   readers of the facilitator replies. Scheme `exact`, EIP-3009 only.
   The names agree with the PASS rows of the OI-1 check. */
#ifndef PONTOON_SERVE_X402_H
#define PONTOON_SERVE_X402_H

#include <stddef.h>
#include <stdint.h>

#define X402_VERSION 2
#define X402_NETWORK_COUNT 2
#define X402_TOOL_COUNT 11
#define X402_TIER_COUNT 3
/* One governed price is 1 to 20 cents. One cent is 10000 atomic units of
   a token with 6 decimals. */
#define X402_CENTS_MIN 1
#define X402_CENTS_MAX 20
#define X402_ATOMIC_PER_CENT 10000
#define X402_MAX_TIMEOUT_SECONDS 60
/* The largest PAYMENT-SIGNATURE header value, in bytes (16 KiB). */
#define X402_HEADER_MAX ((size_t)16384)
/* The largest facilitator reply body, in bytes (64 KiB). */
#define X402_REPLY_MAX ((size_t)65536)
/* The room for the 402 body and for its header line, with the NUL. */
#define X402_BODY_MAX ((size_t)4096)
#define X402_CHALLENGE_HEADER_MAX ((size_t)5504)
#define X402_URL_MAX ((size_t)255)
#define X402_ADDRESS_LEN 42
#define X402_NAME_MAX 65
#define X402_AMOUNT_MAX 24
#define X402_REASON_MAX 64
#define X402_TOKEN_MAX 128

typedef enum {
  X402_NET_BASE,
  X402_NET_BASE_SEPOLIA
} X402NetworkId;

typedef struct {
  X402NetworkId id;
  const char *name;           /* the short --network word */
  const char *caip2;          /* the CAIP-2 chain id */
  const char *asset;          /* the token contract, or NULL: no constant in the tree (Q-S17-9 (a)) */
  const char *eip712_name;    /* the EIP-712 domain name of the asset, or NULL as ASSET */
  const char *eip712_version; /* the EIP-712 domain version of the asset */
} X402Network;

size_t x402_network_count(void);
/* Each lookup gives NULL when there is no such entry. x402_network_find
   accepts the short word or the CAIP-2 id. */
const X402Network *x402_network_at(size_t idx);
const X402Network *x402_network_find(const char *name);

/* Returns 1 when TEXT is "0x" and 40 hex digits. There is no default
   address (OI-5). */
int x402_address_ok(const char *text);
/* Returns 1 when URL is `http://` or `https://`, a host of letters,
   digits, '-' and '.', an optional port 1 to 65535 and an optional path of
   letters, digits and "-._~/". User info, a query, a fragment, an IPv6
   literal, white space and control bytes are failures. */
int x402_facilitator_url_ok(const char *url);

typedef enum {
  X402_TIER_1,
  X402_TIER_2,
  X402_TIER_3
} X402Tier;

typedef struct {
  const char *name; /* the MCP tool name */
  X402Tier tier;    /* the entry of the governed price list */
} X402ToolSpec;

/* The governed price list: tier 1, tier 2, tier 3, in cents (Q-S17-4 (a)). */
typedef struct {
  uint64_t cents[X402_TIER_COUNT];
} X402Prices;

size_t x402_tool_count(void);
const X402ToolSpec *x402_tool_at(size_t idx);
const X402ToolSpec *x402_tool_find(const char *name);
/* Gives the price of TOOL in cents. Returns 0 when the entry of its tier
   is not 1 to 20. */
int x402_tool_cents(const X402Prices *prices, const X402ToolSpec *tool, uint64_t *out_cents);
/* Gives CENTS * 10000. Returns 0 when CENTS is not 1 to 20. */
int x402_cents_to_atomic(uint64_t cents, uint64_t *out_atomic);

/* The offer of one paid call: the one PaymentRequirements object that the
   server accepts for it. */
typedef struct {
  const char *tool;                   /* the MCP tool name */
  const char *network;                /* the CAIP-2 chain id */
  const char *eip712_version;
  uint64_t cents;
  char amount[X402_AMOUNT_MAX];       /* decimal atomic units */
  char asset[X402_ADDRESS_LEN + 1];
  char pay_to[X402_ADDRESS_LEN + 1];
  char eip712_name[X402_NAME_MAX];
} X402Offer;

typedef enum {
  X402_OFFER_OK,
  X402_OFFER_BAD_INPUT,     /* a NULL network, tool or result */
  X402_OFFER_BAD_PAY_TO,    /* PAY_TO is not an address */
  X402_OFFER_BAD_CENTS,     /* CENTS is not 1 to 20 */
  X402_OFFER_ASSET_NEEDED,  /* Base: ASSET or ASSET_NAME is absent (Q-S17-9 (a)) */
  X402_OFFER_ASSET_FIXED,   /* Base Sepolia: the tree has the constants; an input is refused */
  X402_OFFER_BAD_ASSET,     /* ASSET is not an address */
  X402_OFFER_BAD_ASSET_NAME /* ASSET_NAME is not 1 to 64 bytes of printable ASCII */
} X402OfferStatus;

/* Fills OUT for TOOL at CENTS on NET. ASSET and ASSET_NAME are the start
   inputs `--asset` and `--asset-name`, or NULL. Base has no constants in
   the tree, thus the two inputs are necessary there. Base Sepolia uses
   its OI-1 constants and refuses an input. */
X402OfferStatus x402_offer_init(X402Offer *out, const X402Network *net, const X402ToolSpec *tool, const char *pay_to,
                                uint64_t cents, const char *asset, const char *asset_name);

/* One header field of a request. The texts have no NUL at the end. */
typedef struct {
  const char *name;
  size_t name_len;
  const char *value;
  size_t value_len;
} X402Header;

typedef enum {
  X402_HDR_NONE, /* no PAYMENT-SIGNATURE field */
  X402_HDR_ONE,  /* exactly one; *VAL and *LEN are its value */
  X402_HDR_DUP   /* two or more: the request is refused */
} X402HeaderPick;

/* Finds the PAYMENT-SIGNATURE field (ASCII letters in any case). *VAL is
   NULL and *LEN is 0 when the result is not X402_HDR_ONE. */
X402HeaderPick x402_select_payment_header(const X402Header *hdrs, size_t n_hdrs, const char **val, size_t *len);

/* Writes the PaymentRequirements object of OFFER (the item of `accepts`)
   to DST with a NUL and sets *OUT_LEN. Returns 0 when CAP is too small. */
int x402_requirements_json(const X402Offer *offer, char *dst, size_t cap, size_t *out_len);
/* Writes the PaymentRequired body of a 402 reply. DESCRIPTION can be NULL
   (then the text names the tool). ERROR_MSG can be NULL (then the text is
   "payment required"). The three texts can be untrusted: each byte that
   is not printable ASCII becomes '?'. */
int x402_required_json(const X402Offer *offer, const char *resource_url, const char *description,
                       const char *error_msg, char *dst, size_t cap, size_t *out_len);
/* Writes the Base64 value of a PAYMENT-REQUIRED or PAYMENT-RESPONSE header
   for the LEN bytes of JSON to DST with a NUL and sets *OUT_LEN. */
int x402_header_encode(const char *json, size_t len, char *dst, size_t cap, size_t *out_len);

/* The two parts of a 402 reply. HEADER is the full field line
   `PAYMENT-REQUIRED: <Base64 of BODY>` with its CR LF. */
typedef struct {
  size_t body_len;
  size_t header_len;
  char body[X402_BODY_MAX];
  char header[X402_CHALLENGE_HEADER_MAX];
} X402Challenge;

/* Returns 0, with the two lengths 0, when the body does not fit. */
int x402_build_challenge(const X402Offer *offer, const char *resource_url, const char *description,
                         const char *error_msg, X402Challenge *out);

/* Writes the body of a facilitator call: {"x402Version":2,
   "paymentPayload":PAYMENT_JSON,"paymentRequirements":<the offer>}.
   PAYMENT_JSON is text from x402_payment_check. */
int x402_facilitator_body(const char *payment_json, size_t payment_len, const X402Offer *offer, char *dst, size_t cap,
                          size_t *out_len);

/* The local check of a PAYMENT-SIGNATURE value before a facilitator call.
   Decodes the HEADER_LEN bytes to JSON text in DECODED_JSON with a NUL and
   sets *DECODED_LEN. Returns 1 when the text is strict JSON, an object
   with the integer x402Version 2, an object `payload`, and an object
   `accepted` equal to OFFER in `scheme`, `network`, `amount`, `asset`,
   `payTo`, `maxTimeoutSeconds`, `extra.name` and `extra.version`; an
   `extra.assetTransferMethod` must be "eip3009". On 0, REASON gets one
   word: bad_header, bad_base64, bad_json, bad_version, bad_payload,
   bad_accepted, accepted_scheme, accepted_network, accepted_amount,
   accepted_asset, accepted_pay_to, accepted_timeout, accepted_extra or
   transfer_method. */
int x402_payment_check(const char *header_val, size_t header_len, const X402Offer *offer, char *decoded_json,
                       size_t decoded_cap, size_t *decoded_len, char *reason, size_t reason_cap);

typedef enum {
  X402_PAID,    /* /verify: isValid true. /settle: success true. */
  X402_REFUSED, /* the facilitator said no; REASON is its reason, or "" */
  X402_UPSTREAM /* no valid facilitator reply; REASON is the cause */
} X402Result;

typedef struct {
  X402Result result;
  char reason[X402_REASON_MAX];     /* letters, digits and "_.:- " only */
  char transaction[X402_TOKEN_MAX]; /* /settle, X402_PAID: the transaction text */
  char network[X402_TOKEN_MAX];     /* /settle, X402_PAID: the CAIP-2 id of the reply */
} X402Reply;

/* The readers of a facilitator reply body with HTTP status 200. The
   causes of X402_UPSTREAM are bad_json (not one JSON object, or more than
   X402_REPLY_MAX bytes) and contract (the flag is not a boolean; or
   `success` is true without a `transaction` and a `network` of 1 to 127
   letters, digits and "_.:-"). The reason members are optional. */
X402Result x402_verify_parse(const char *body, size_t len, X402Reply *out);
X402Result x402_settle_parse(const char *body, size_t len, X402Reply *out);


/* Calls POST <BASE_URL>/verify or /settle with libcurl (Q-S17-2 (a)):
   http and https only, no redirects, 30 s total deadline, 64 KiB reply
   cap, HTTP 200 required. For /settle, X402_PAID also requires reply.network
   to equal OFFER->network (mismatch gives X402_UPSTREAM with reason "network").
   PAYMENT_JSON is text from x402_payment_check. */
X402Result x402_verify(const char *base_url, const char *payment_json, size_t payment_len, const X402Offer *offer,
                       X402Reply *out);
X402Result x402_settle(const char *base_url, const char *payment_json, size_t payment_len, const X402Offer *offer,
                       X402Reply *out);
/* Same as x402_settle, and when X402_PAID copies the verbatim facilitator
   /settle reply JSON body into RAW_DST (with NUL) and sets *RAW_LEN for
   PAYMENT-RESPONSE encoding (Q-S17-13 (a)). */
X402Result x402_settle_raw(const char *base_url, const char *payment_json, size_t payment_len, const X402Offer *offer,
                           X402Reply *out, char *raw_dst, size_t raw_cap, size_t *raw_len);

#endif
