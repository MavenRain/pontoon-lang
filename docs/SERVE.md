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

Review guards in `test/review.sh`: `:157`/`:161` keep network, libcurl and
`pontoond` out of `build/langc`; `g1`/`g2` keep crypto and `pontoond` out of
`build/langc-serve` and require `curl_easy`; `g3` limits sockets and `curl_`
to the allow list; `g4` pins the 40-hex literal count to `1`; `g5` bans
`default:` arms across `src/serve`, `test/servetool.c` and `test/x402stub.c`.
