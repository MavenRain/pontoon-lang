# HTTP server and x402

This file defines the HTTP/1.1 subset, the routes, the governed price loader,
the x402 v2 payment flow and the count log of `langc serve` (S17; rulings
Q-S17-1 to Q-S17-15 in `docs/PLAN.md`).

`build/langc-serve` is a separate C99 binary (`src/serve/*.c`). `langc serve`
is one `execv` wrapper in `src/main.c` that runs `langc-serve` in the same
directory. `build/langc` has zero network, socket, libcurl or `pontoond`
symbols (`test/review.sh`). `build/langc-serve` validates tool arguments in
process with unmodified `src/mcp.c` and runs each paid tool call in a child
`langc [--kit] mcp` process.

## Usage

```sh
build/langc serve --pay-to ADDR --facilitator URL --network NET \
  --price-module T1.wasm --price-log LOG --count-log PATH [OPTIONS]
build/langc --kit serve ...
```

Without `--kit`, child tools run in guest mode. With `--kit`, child tools run
in kit mode (`langc --kit mcp`).

| Flag | Environment | Default | Rule |
|---|---|---|---|
| `--pay-to` | `PONTOON_PAY_TO` | none | required; `0x` and 40 hex digits (OI-5) |
| `--facilitator` | `PONTOON_FACILITATOR_URL` | none | required; `http://` or `https://` base URL |
| `--network` | none | none | required; `base`, `eip155:8453`, `base-sepolia` or `eip155:84532` |
| `--asset` | none | none | required on `base`; refused on `base-sepolia` (Q-S17-9) |
| `--asset-name` | none | none | required on `base` (1 to 64 printable ASCII bytes); refused on `base-sepolia` |
| `--price-module` | none | none | required; compiled T1 Wasm module (`t1.wasm`) |
| `--price-log` | none | none | required; governance replay log for `pontoond` |
| `--count-log` | none | none | required; append-mode count log path (Q-S0-35) |
| `--pontoond` | none | `<self_dir>/pontoond` | path to `pontoond` binary |
| `--langc` | none | `<self_dir>/langc` | path to `langc` binary (must be executable) |
| `--bind` | none | `127.0.0.1` | IPv4 listen address |
| `--port` | none | `8080` | `0` to `65535`; `0` lets the system pick a port |
| `--public-url` | none | `http://<bind>:<port>` | `http://` or `https://` base of `resource.url` (max 512 bytes) |
| `--work-dir` | `TMPDIR` | `/tmp` | writable directory for per-request private workspaces |
| `--tool-timeout` | none | `30` | child tool wall-clock deadline in seconds (`1` to `300`, Q-S17-12) |
| `--max-requests` | none | `0` | exit 0 after N replies (`0` = no limit; max `999999999`) |
| `--kit` | none | off | bare flag; forwards `--kit` to child `langc mcp` |

- A command-line flag takes priority over its environment variable. The
  repository holds no default pay-to address and no default facilitator URL
  (OI-5).
- `--facilitator` accepts `http://` and `https://` URLs with host, optional
  port `1..65535` and optional path (`-._~/` only). User info, query,
  fragment, IPv6 literals, whitespace and control bytes are refused.
- At startup, `langc-serve` validates all flags, checks `--langc` and
  `--work-dir`, loads initial prices from `--price-log`, opens `--count-log`
  with `O_APPEND`, binds the listen socket, installs `SIGTERM`/`SIGINT`
  handlers and prints one line on stdout:

```text
listening http://<bind>:<port>
```

| Event | Exit code |
|---|---|
| `SIGTERM`, `SIGINT`, or `--max-requests` reached | 0 |
| Missing/duplicate/unknown flag, bad value, initial price load failure, bind error, or log open/close error | 2 |

Startup errors write `langc-serve: USAGE: -: CAUSE` and the usage text to
stderr. The server ignores `SIGPIPE` so a closed client connection never stops
the server.

## Governed prices

Prices come from governance state, never from a fixed C price table
(Q-S17-4, Q-S17-10). `src/serve/prices.c` runs:

```text
pontoond replay --json MODULE.wasm LOG.txt
```

in a child process (10 s deadline, 64 KiB stdout cap). It requires JSON
`verdict == "accept"` and `governance.next.prices` with exact length 3, each
integer in `1..20` cents (1 cent = `10000` atomic units of 6-decimal USDC):

| Tier | Entry | Tools | Genesis default |
|---|---|---|---|
| Tier 1 | `prices[0]` | `check`, `fmt`, `explain`, `list-base`, `show-law`, `eval`, `report` | 1 cent (`10000`) |
| Tier 2 | `prices[1]` | `build` | 5 cents (`50000`) |
| Tier 3 | `prices[2]` | `t2`, `t3`, `t4` | 20 cents (`200000`) |

Before each priced request, `prices_cache_refresh` checks `stat(--price-log)`.
If metadata (`dev`, `ino`, `size`, `mtime`) is unchanged, the cached prices
apply without forking `pontoond`. If the log changed, `langc-serve` reloads
it. If `stat` or reload fails (bad price, wrong length, rejected log, or
missing file), `langc-serve` clears the cache and replies HTTP `503`
(`{"error":"prices unavailable"}`) with no stale price and no facilitator call.

## Routes

| Method and route | Payment | Behavior |
|---|---|---|
| `GET /health` | free | `{"status":"ok","version":"S17"}` |
| `POST /mcp` | free except valid `tools/call` | one JSON-RPC 2.0 message (`docs/MCP.md`) |
| `POST /v1/tools/check` | tier 1 | body is `arguments` object of `check` |
| `POST /v1/tools/fmt` | tier 1 | body is `arguments` object of `fmt` |
| `POST /v1/tools/explain` | tier 1 | body is `arguments` object of `explain` |
| `POST /v1/tools/list-base` | tier 1 | body is `arguments` object of `list-base` |
| `POST /v1/tools/show-law` | tier 1 | body is `arguments` object of `show-law` |
| `POST /v1/tools/eval` | tier 1 | body is `arguments` object of `eval` |
| `POST /v1/tools/report` | tier 1 | body is `arguments` object of `report` |
| `POST /v1/tools/build` | tier 2 | body is `arguments` object of `build` (`source`, `target`) |
| `POST /v1/tools/t2` | tier 3 | body is `arguments` object of `t2` (`source`, `name`) |
| `POST /v1/tools/t3` | tier 3 | body is `arguments` object of `t3` (`source`, `name`, optional `depth_bound`) |
| `POST /v1/tools/t4` | tier 3 | body is `arguments` object of `t4` (`source`, `name`) |

- On `POST /mcp`, `initialize`, `ping`, `tools/list`, notifications (HTTP `202`
  with empty body) and JSON-RPC error replies are free (Q-S17-5). Only a valid
  `tools/call` with an `id` enters the payment flow.
- Client host paths are refused free before payment (Q-S17-6, Q-S17-14): any
  `path`, `out` or `out_dir` key in `arguments` (including `\uXXXX` JSON
  escapes) gives HTTP `400` (`{"error":"host paths are refused"}`) on
  `/v1/tools/*` and HTTP `200` with JSON-RPC error `-32602` (`Invalid params`)
  on `/mcp`. Program text must be passed inline in `source`.
- For `build`, `t2`, `t3` and `t4`, `langc-serve` creates a fresh mode `0700`
  directory inside `--work-dir` only after `/verify` passes, passes its own
  `out` or `out_dir` to the child `langc mcp`, reads the expected output files
  (refusing symlinks via `lstat` + `fstat` dev/ino match), removes the
  directory before `/settle`, and appends a `"files"` array to `result`:

```json
{"content":[{"type":"text","text":""}],"isError":false,"files":[{"name":"module.wasm","encoding":"base64","data":"..."}]}
```

- Output file names: `build` returns `module.wasm`; `t2` returns `Nargo.toml`
  and `main.nr`; `t3` returns `<name>.json` and `<name>.t3`; `t4` returns
  `<name>.json` and `<name>.bristol`.
- The reply cap is `8 MiB` (`8,388,608` bytes, Q-S17-11). This covers all 14
  `t2`, `t3` and `t4` exports (including `t4 quote` at 4.014 MiB Base64) and
  guest `build` outputs. Any output above `8 MiB` (such as large `--kit build`
  domain modules) fails with HTTP `500` before `/settle`, so the client is
  never charged.

## HTTP/1.1 subset

The server handles one connection at a time, reads one request, writes one
reply with `Content-Length` and `Connection: close`, and closes the socket.
Read (head + body) and write deadlines are `10000` ms each.

| Status | Cause |
|---|---|
| 414 | Request line exceeds `2048` bytes |
| 431 | Request head exceeds `16384` bytes or `64` header lines |
| 400 | Malformed request line/header, `?` or `..` in target, duplicate `Content-Length` or `PAYMENT-SIGNATURE`, truncated/empty/NUL body, invalid tool arguments, or refused host path |
| 505 | HTTP version is not `HTTP/1.0` or `HTTP/1.1` |
| 501 | `Transfer-Encoding` header present |
| 404 | Target is not one of the 13 exact routes |
| 405 | Wrong method (`Allow: GET` on `/health`, `Allow: POST` elsewhere) |
| 411 | `POST` without `Content-Length` |
| 415 | `Content-Type` is not `application/json` (parameters after `;` allowed) |
| 413 | Body exceeds `1048576` bytes on `/mcp` or `1048320` bytes on `/v1/tools/*` |
| 500 | Child failure, timeout, or reply-cap overflow (never settled) |
| 502 | Facilitator transport, HTTP non-200, timeout, size-cap or contract error |
| 503 | Governed price log invalid or unreadable after startup |

Multiline JSON bodies are folded to one line in place before `src/mcp.c` runs
(`serve_normalize_json`). Unread request bytes on early errors are drained up
to 4 MiB / 2 s after `shutdown(SHUT_WR)` so clients receive the error reply
cleanly.

## x402 v2 payment flow

Scheme `exact`, `x402Version` 2, EIP-3009 only (`extra.assetTransferMethod`,
when present, must be `"eip3009"`). Verified against the x402 v2 specification
in OI-1 (`u1-oi1-check.md`). Base64 uses the RFC 4648 standard alphabet with
`=` padding on output; decoding accepts padded or unpadded input.

Networks (`Q-S17-9`):
- `base-sepolia` (`eip155:84532`): uses the OI-1 checked test USDC `asset`
  and `extra` (`USDC`, version `2`); `--asset` and `--asset-name` are refused.
- `base` (`eip155:8453`): no mainnet contract constant is stored in the tree;
  the operator must pass `--asset ADDR` and `--asset-name TEXT` (`extra.version`
  is `"2"`).

Sequence for one paid request (the mandate-lang verify-then-settle order):
1. Pre-flight: HTTP checks, host-path refusal, and `src/mcp.c` probe pass.
   Errors are free.
2. Refresh governed prices from `--price-log` (`503` on failure).
3. Missing `PAYMENT-SIGNATURE`: HTTP `402` with `Cache-Control: no-store`,
   `PAYMENT-REQUIRED` header (Base64 of the `PaymentRequired` JSON body), and
   the JSON body.
4. Decode `PAYMENT-SIGNATURE` and verify locally: `x402Version == 2`, object
   `payload`, object `accepted` matching the server's exact offer (`scheme`,
   `network`, `amount`, `asset`, `payTo`, `maxTimeoutSeconds`, `extra.name`,
   `extra.version`, optional `extra.assetTransferMethod == "eip3009"`). Failure
   gives `402` with zero facilitator calls.
5. `POST <facilitator>/verify` via libcurl (`http`/`https` only, no redirects,
   30 s total deadline, 10 s connect deadline, 64 KiB reply cap, HTTP 200
   required). Refusal gives `402`; upstream error gives `502`.
6. Spawn child `langc [--kit] mcp` with `--tool-timeout`. Failure, timeout
   (`SIGKILL` + `waitpid`), JSON-RPC error, or output > `8 MiB` gives `500`
   (or JSON-RPC error on `/mcp`) and NEVER calls `/settle`. A completed tool
   result with `isError: true` (such as a client program type error) is paid.
7. `POST <facilitator>/settle` via libcurl (`x402_settle_raw`). Requires
   `success == true`, valid `transaction`, and `network == offer.network`.
   Refusal gives `402` with NO tool result; upstream error gives `502` with NO
   tool result.
8. On `X402_PAID`: HTTP `200` with `PAYMENT-RESPONSE` (Base64 of the verbatim
   facilitator `/settle` JSON body, Q-S17-13) and the tool result.

The server keeps no local nonce store; the facilitator rejects replays.

## Count log

`--count-log PATH` is always required and opened in append mode (`O_APPEND`).
Each reply appends one flushed 7-column tab-separated line:

```text
<seq>	<method>	<route>	<tool>	<http_status>	<x402_state>	<cents>
```

- `x402_state`: `free`, `challenge`, `verify_fail`, `settle_fail`, `settled`,
  or `upstream_err`.
- `cents`: integer `1..20` when `x402_state` is `settled`, else `0`.
- Zero payer addresses, zero client IPs, zero headers and zero request body
  bytes are written.

## Security and deployment

- Bind defaults to `127.0.0.1`. Place a TLS reverse proxy in front of
  `langc-serve` for public exposure and pass the public origin to
  `--public-url`.
- The server handles one request at a time; configure connection and rate
  limits in the reverse proxy.
- Each tool call runs in an isolated child `langc` process bounded by
  `--tool-timeout` and `langc`'s built-in 2 GiB arena cap (`ARENA_LIMIT_BYTES`).

## Test tools and gate rows

`build/servetool` (`test/servetool.c`) and the independent loopback stub
`build/x402stub` (`test/x402stub.c`, no `src/serve/x402.c` link, no libcurl)
test the full stack over `127.0.0.1` with ephemeral `--port 0` and zero shell
harnesses:

- `build/servetool --unit` -> `serve unit: 10 of 10`
- `build/servetool --stub build/x402stub` -> `serve stub: 10 of 10`
- `build/servetool --prices build/pontoond T1.wasm test/serve` -> `serve prices: 6 of 6`
- `build/servetool --integration ...` -> `serve startup: 7 of 7`,
  `serve routes: 13 of 13`, `serve http: 9 of 9`, `serve x402: 12 of 12`,
  `serve mcp: 6 of 6`, `serve count log: 2 of 2`
- `build/servetool --negative KIND` (`bad-402`, `bad-replay`, `bad-path`)
  must exit 1 with its matching `FAIL: serve negative KIND: ...` diagnostic.
  The gate checks all three controls and prints `serve negatives: 3 of 3`.
- `build/servetool --testnet-selftest SERVE LANGC PONTOOND X402STUB T1.wasm FIXTURES COUNT_LOG`
  runs the 4 checks of the public test-network row with `build/x402stub` as
  the facilitator and prints 6 offline rows: `serve testnet selftest: 4 of 4`,
  `serve testnet stub stats: 1 of 1`, `serve testnet count log: 1 of 1`,
  `serve testnet stop rule: 1 of 1`, `serve testnet guards: 37 of 37`,
  `serve testnet redaction: 1 of 1`. It reads no environment variable.
- `build/servetool --testnet SERVE LANGC PONTOOND T1.wasm PRICE_LOG COUNT_LOG`
  is the public test-network row (`make check-testnet`, below). The gate runs
  it only with the 3 environment inputs unset, where it must stop before the
  first request (`serve testnet absent input: 1 of 1`).
- `build/servetool --negative KIND` (S19 kinds: `testnet-mainnet`,
  `testnet-overcap`, `testnet-replay`, `testnet-leak`) must exit 1 with its
  matching `FAIL: serve negative KIND: ...` diagnostic. The gate checks all
  four controls and prints `serve testnet negatives: 4 of 4`.

`make check` and `test/gate.sh` stay fully offline: zero requests leave
`127.0.0.1`.

Review guards in `test/review.sh`: `:157`/`:161` keep network, libcurl and
`pontoond` out of `build/langc`; `g1`/`g2` keep crypto and `pontoond` out of
`build/langc-serve` and require `curl_easy`; `g3` limits sockets and `curl_`
to the allow list; `g4` pins the 40-hex literal count to `1`; `g5` bans
`default:` arms across `src/serve`, `test/servetool.c` and `test/x402stub.c`.

## The public test-network row

`make check-testnet` builds `build/t1-testnet.wasm` from `domain/t1.lang` and
runs `build/servetool --testnet` against `test/serve/prices-genesis.log` and
`build/testnet-count.tsv` (S19, Q-S19-1 (a), Q-S19-3 (a)). It is the only test
target that sends requests to a public facilitator on `base-sepolia`. It is
not a part of `make check`. It fails closed when any input or the network is
absent. The repository has no default for these inputs (OI-5).

| Variable | Rule |
|---|---|
| `PONTOON_PAY_TO` | Required. Receiver address (`0x` and 40 hex digits, `x402_address_ok`). Passed to `langc-serve` as `--pay-to`. |
| `PONTOON_FACILITATOR_URL` | Required. `http://` or `https://` base URL (`x402_facilitator_url_ok`). Passed to `langc-serve` as `--facilitator`. |
| `PONTOON_TESTNET_PAYMENT` | Required. One externally signed `PAYMENT-SIGNATURE` value (see `The payment value`). |

`src/serve/x402.c` uses libcurl directly for `http://` and `https://`, so no
local TLS proxy is needed for HTTPS facilitators. However, `src/serve/x402.c`
sends only the `Content-Type: application/json` request header and sends no
`Authorization` header. A facilitator that needs an API key (for example, the
CDP facilitator) needs a code change in `src/serve/x402.c` (or an external
local proxy that adds the header).

Before the first request, `build/servetool --testnet` runs 21 input checks:
each of the 3 environment variables is present and non-empty; `PONTOON_PAY_TO`
passes `x402_address_ok`; `PONTOON_FACILITATOR_URL` passes
`x402_facilitator_url_ok`; the network is locked to `base-sepolia`
(`eip155:84532`) and mainnet (`eip155:8453`) is refused; `pontoond replay`
loads the governed prices from `T1.wasm` and `PRICE_LOG` and the governed
offer amount of `list-base` is at most `10000` atomic units (1 cent, spend
cap); `PONTOON_TESTNET_PAYMENT` is at most `X402_HEADER_MAX` bytes, decodes as
Base64 JSON, passes `x402_payment_check` against the governed offer, and
matches the EIP-3009 fields (`authorization.to == PONTOON_PAY_TO`, valid
`authorization.from != PONTOON_PAY_TO`, `authorization.value <= 10000` equal
to the offer amount, `validAfter <= now`, `validBefore >= now + 60`, 32-byte
hex `nonce`, and 65-byte or longer hex `signature`). If any check fails, the
tool sends 0 requests, writes no count log, prints
`FAIL: serve testnet: TEXT` on stderr and `serve testnet: 0 of 4` on stdout,
and exits 1.

### The 4 checks

The tool starts `build/langc-serve` with `--network base-sepolia`, `--port 0`,
`--max-requests 4`, `--price-module T1.wasm`, and `--price-log PRICE_LOG`,
then sends 4 requests to `POST /v1/tools/list-base` (the cheapest governed
tool, Tier 1) with body `{}`.

| Check | Request | Pass condition | Spend |
|---|---|---|---|
| 1 `unpaid 402` | No `PAYMENT-SIGNATURE` header | HTTP 402 with `Cache-Control: no-store` and one `accepts` item: `exact`, `eip155:84532`, governed amount `10000` (`<= 10000` cap), Base Sepolia test USDC asset, and `payTo == PONTOON_PAY_TO` | 0 |
| 2 `verify refusal` | Valid offer header with a bogus signature from a different signer | HTTP 402 with an error text that is not a local `x402_payment_check` fault (proving the request reached `/verify` at the facilitator and was refused there) | 0 |
| 3 `paid call` | `PONTOON_TESTNET_PAYMENT` | HTTP 200 with the `list-base` tool output (`isError: false`, `Amount` present) and a `PAYMENT-RESPONSE` receipt (`success: true`, `network: "eip155:84532"`, 32-byte hex `transaction`) | `10000` (1 cent) |
| 4 `replay refusal` | Same `PONTOON_TESTNET_PAYMENT` again | HTTP 402 refusal and no tool output | 0 |

The spend cap for one run is `10000` atomic units (1 cent, 0.01 test USDC).
The first failed check stops the sequence and every later check prints
`not run`. Check 3 runs only after checks 1 and 2 pass, so an unreachable
facilitator or wrong configuration costs 0. The tool sends each request once.

The count log must have 4 rows for `POST /v1/tools/list-base` (`list-base`)
with states `challenge`, `verify_fail`, `settled`, and `verify_fail` or
`settle_fail`, and cents `0`, `0`, `1`, and `0` (zero addresses, zero headers,
zero hex runs).

### The payment value

`PONTOON_TESTNET_PAYMENT` is the RFC 4648 Base64 encoding (with `=` padding,
single line) of this JSON object:

```text
{"x402Version":2,"accepted":A,"payload":{"signature":"SIG","authorization":{"from":"PAYER","to":"PAY_TO","value":"10000","validAfter":"0","validBefore":"T1","nonce":"NONCE"}}}
```

- `A` is the `accepts[0]` object from the `402` challenge (check 1), byte for
  byte.
- `SIG` is the EIP-712 signature of
  `TransferWithAuthorization(address from,address to,uint256 value,uint256 validAfter,uint256 validBefore,bytes32 nonce)`
  for domain `name` `"USDC"`, `version` `"2"`, `chainId` `84532`, and
  `verifyingContract` equal to the `base-sepolia` test USDC asset in
  `x402 payment flow`.
- `T1` is the signing time plus 600 (decimal Unix seconds). `NONCE` is `0x`
  and 64 random hex digits. `PAYER` holds at least `10000` atomic units of
  test USDC and is not `PAY_TO`.
- Sign outside the repository with a keystore tool. Never write a private key,
  API key, or signed payment payload to the repository, a log, or a terminal.
- One payment is valid for one run. A run that fails after check 3 needs a new
  signed payment.

### Output and exit codes

On a full pass, stdout has these 6 rows and stderr is empty:

```text
serve testnet check 1 unpaid 402: ok
serve testnet check 2 verify refusal: ok
serve testnet check 3 paid call: ok tx_format=ok amount=10000
serve testnet check 4 replay refusal: ok refused_at=verify
serve testnet count log: 1 of 1
serve testnet: 4 of 4
```

`refused_at` is `verify` or `settle`. A failed check prints
`serve testnet check N NAME: FAIL` on stdout and `FAIL: serve testnet: NAME`
on stderr.

Output is pass and fail rows only. The tool never prints the payment value,
payer, `payTo`, signature, `PAYMENT-RESPONSE` receipt, transaction hash,
facilitator URL, request body, or reply body. It checks the transaction hash
in memory and prints `tx_format=ok`. If any line matches a secret, `0x`, or 16
or more contiguous hex digits, the tool replaces the line with
`FAIL: serve testnet: redaction` and fails the run.

| Exit code | Condition |
|---|---|
| 0 | `serve testnet: 4 of 4`, `serve testnet count log: 1 of 1`, and zero redaction faults |
| 1 | Any input check, live check, count log check, or redaction check failed |
| 2 | Usage error |

### The recorded run

No live run is recorded and no live run is planned (Q-S19-2 (c),
`docs/PLAN.md`, section 12). S19 closes with the offline rows only:
`make check` runs the 4 checks against `build/x402stub`
(`serve testnet selftest: 4 of 4`). An operator can do the live run with the
operator's own inputs: the subsections above give the environment variables,
the payment value, the output and the exit codes.
