# pontoon-lang notes for agents (DRAFT)

pontoon-lang is at S20 (`docs/PLAN.md` section 12; S21 is next). `langc`
checks and evaluates the domain types and the operations of `design/DESIGN.md`,
lowers the 10 T1 entries of `domain/t1.lang` to `t1.wasm`, the 19 WRK party
entries of `domain/wrk.lang` to `wrk.wasm` and the 8 sealed-settlement entries
of `domain/seal.lang` to `seal.wasm`, emits the T5 static JSON report
(`langc report`), exports the 6 T2 Noir relation circuits (`langc t2`), exports
depth-checked T3 Radix-4 TFHE circuits (`langc t3`: `swap`, `swap-floor`,
`swap-seal`, `swap-floor-seal`, `mask`), exports T4 Bristol Fashion circuits
(`langc t4`), explains diagnostic codes, base types and laws (`langc explain`,
`langc base`, `langc law`), and serves 11 authoring and export tools over stdio
MCP `2025-11-25` (`langc [--kit] mcp`, `docs/MCP.md`). The Agent Skill
`skills/pontoon-lang/SKILL.md` teaches the language with 5 graded examples
(`examples/skill/`). `pontoond` is the TinyCC
C99 host (`src/pontoond/`) with its own Wasm interpreter, log replay, T5
runtime JSON report (`pontoond replay --json`), and committee TCP member mode
(`pontoond member`; zero crypto code, zero host imports, `getentropy` only).

## When to use it

Use it for the rules of an off-chain liquidity bridge with AMM pools under a
self-amending threshold authority. The table in `README.md` names the
sibling languages for other jobs.

## Build and test

- Gate: `make check` in the repo root. Run it serially when you keep the
  log.
- Tests are in C (host) and in pontoon-lang (guest). Do not add a node,
  Python or shell test harness.

## Rules for changes

- `design/DESIGN.md` section 9 and `design/pool-bridge-design.md` are
  verbatim. Do not edit them.
- Do not add a core type or a core operation that `design/DESIGN.md` does
  not give.
- A question that is not ruled stays open in `docs/PLAN.md` section 1.2.
- Do not put a wallet address, a facilitator URL or a deploy secret in the
  repo.
- `build/sealworker` (`test/sealworker.c`) is the native member worker of the
  sealed settlement. Keep it out of `langc` and `pontoond`: `test/review.sh`
  fails when `sealworker` is named in `src/pontoond/` or linked into
  `pontoond`, or when `sealworker`, crypto or TFHE code is linked into `langc`.
- S14b2 did not change `domain/domain.lang`, `domain/t1.lang`,
  `domain/wrk.lang`, `test/t3tool.c` or `test/cryptotool.c`. `t1.wasm` and
  `wrk.wasm` stay byte-identical and `domain_law_defs` stays 69. The gate
  pins the sha256 of `wrk.wasm` and of `seal.wasm`: a change to
  `domain/wrk.lang` or `domain/seal.lang` must update the pin in
  `test/gate.sh`.

## Tools for agents

- `build/langc check --json PROG`: one JSON line on stdout with the
  refusal code, a fix hint and the progress counts. The exit status is 0
  for an accepted program and 1 for a refused program.
- `build/langc fmt [--check] PROG`: the canonical text on stdout. With
  `--check`, the exit status is 1 when the file is not canonical.
- `build/langc [--kit] report PROG`: one T5 static JSON report line on
  stdout (diagnostics, progress, 4-bucket law counts, domain constants and
  bounds, pool/governance def counts, entries; exit 0/1/2).
- `build/langc [--kit] t2 [-o DIR] NAME PROG`: exports one of the 6 T2 Noir
  relation circuits (`swap`, `attest`, `quote`, `relref`, `elig`, `share`)
  checked against the DL `dg*` definitions and globals (`main.nr` on stdout,
  or `DIR/main.nr` and `DIR/Nargo.toml` under `-o DIR`; exit 0/1/2).
- `build/langc [--kit] t3 [-o DIR] [--depth-bound N] NAME PROG`: exports a
  depth-checked T3 Radix-4 TFHE circuit (`swap`, `swap-floor`, `swap-seal`,
  `swap-floor-seal`, or `mask`, static PBS depth bound 40) checked against DL
  swap/floor/sealed-select/mask definitions (`NAME.t3` on stdout, or
  `DIR/NAME.t3` and `DIR/NAME.json` under `-o DIR`; exit 0/1/2).
- `build/langc [--kit] t4 [-o DIR] NAME PROG`: exports a pure `{AND, XOR,
  INV}` Bristol Fashion circuit (`quote`, `quote-leg`, or `tally`) for WRK
  authenticated garbling, checked against DL quote/governance definitions
  (`NAME.bristol` on stdout, or `DIR/NAME.bristol` and `DIR/NAME.json` under
  `-o DIR`; exit 0/1/2).
- `build/langc explain CODE`, `build/langc base`, and `build/langc law ID`:
  diagnostic code lookup (71 rows, `src/front/codes.c`), the 27 base types of
  `design/DESIGN.md` section 3, and the 26 laws of section 6 synced with
  `src/front/json.c` (`src/front/plantab.c`; exit 0/1/2).
- `build/langc [--kit] mcp`: local stdio JSON-RPC 2.0 MCP `2025-11-25` server
  exposing 11 tools (`check`, `fmt`, `explain`, `list-base`, `show-law`,
  `eval`, `report`, `build`, `t2`, `t3`, `t4`) with `path` xor inline `source`
  (`<source>`). See `docs/MCP.md`.
- `build/pontoond {call,replay,check,member}`: C99 Wasm interpreter, log replay
  host, and TCP committee member runner (zero crypto code, zero host imports,
  `getentropy` only). `replay --json` emits the T5 runtime JSON report (pool
  facts, governance facts, law counts, per-entry verdicts; exit 0/1/2).
- `build/sealworker {eval,gen-batch,plan}` (`test/sealworker.c`): native C99
  member worker of the sealed settlement (real T3 PBS of `mask`, parity rows
  for `seal.wasm`, member plans; exit 0/1/2). A test tool, never linked into
  `langc` or `pontoond`.
- `build/skilltool [PATH N]` (`test/skilltool.c`): compares each program
  block of `skills/pontoon-lang/SKILL.md` with its file in `examples/skill/`,
  runs each command row, and compares the output and the exit code (exit
  0/1/2). A test tool, never linked into `langc` or `pontoond`.
- `build/servetool --unit` (`test/servetool.c`) and `build/x402stub`
  (`test/x402stub.c`): C99 test harness and independent stub facilitator
  for the x402 version 2 wire layer (`src/serve/b64.{h,c}`,
  `src/serve/x402.{h,c}`, S17a1). Test tools, never linked into `langc`
  or `pontoond`.
- `build/servetool --stub build/x402stub` runs the libcurl facilitator
  client (`x402_verify`, `x402_settle`) against the stub on a loopback
  port. `build/servetool --prices build/pontoond T1.wasm test/serve` runs
  the governed price loader (`src/serve/prices.{h,c}`) on the 4 logs of
  `test/serve/` (S17a2).
- `build/langc-serve` (`src/serve/{serve,http,child}.{h,c}`, S17b1): the
  HTTP server of `langc serve`. `langc serve` starts it with `execv`. It
  runs each tool as a child `langc mcp` process. Only `build/servetool`,
  `build/langc-serve`, and `build/metatool` (via `$(SERVE)` for the x402
  runtime tables; `test/metatool.c` has zero network or `curl_` calls)
  link libcurl.
- `langc serve` (S17): the 11 `langc mcp` tools over HTTP behind x402
  version 2, on `POST /v1/tools/*` and `POST /mcp`. `docs/SERVE.md`
  specifies the flags, the routes, the payment flow, the limits, and the
  count log.
- `build/servetool --integration ...` starts `build/langc-serve` and
  `build/x402stub` on loopback ports and gives 6 count rows.
  `build/servetool --negative KIND` is a control that must exit 1 (S17b2,
  extended in S19 with `testnet-mainnet`, `testnet-overcap`, `testnet-replay`,
  `testnet-leak`).
- `build/servetool --testnet-selftest ...` and `test/gate.sh` (S19, Q-S19-1
  to Q-S19-4) run 8 offline `serve testnet` rows against `build/x402stub`.
  `make check-testnet` (`build/servetool --testnet ...`) is the fail-closed
  public `base-sepolia` row (3 env inputs, 1 cent cap, redacted pass/fail
  rows only, not in `make check`). No live run is planned (Q-S19-2 (c)); an
  operator can run it with the operator's own inputs (`docs/SERVE.md`).
- `build/tokcount {--check DOC,--estimate,--model FILE,--request MODEL [FILE],--table DIR}`
  (`test/tokcount.c`, S20, Q-S0-39 (a), Q-S20-0 to Q-S20-4 (a)): offline token
  baseline verifier and API helper for `docs/TOKEN-BASELINE.md` (6 files:
  `test/eval/{pool,liq}.lang`, `test/baseline/{pool,liq}.py`,
  `test/baseline/rust/src/bin/{pool,liq}.rs`, 42 rows; compact FIPS 180-4
  SHA-256 with `"abc"` self-check). `make check` runs `--check` and
  `--estimate` compare offline (`token report hashes: 6 of 6`, `token
  estimate: passed`). `make check-baseline` checks equal outputs (`token
  outputs: 4 of 4`, needs `python3` and `cargo`, outside `make check`).
  `make tokens` is the fail-closed API route (`ANTHROPIC_API_KEY` required,
  not run in S20, OI-40). Test tool, never linked into `langc` or `pontoond`.
- `docs/host/README.md` section "CLI" gives the codes and the JSON keys.
  `docs/MCP.md` specifies `langc mcp`, its 11 tools, errors, and limits.
  `skills/pontoon-lang/SKILL.md` is the Agent Skill: 5 graded examples with
  their commands, outputs and exit codes.

## Discovery and funding metadata (S18)

- `server.json` (MCP Registry schema `2025-12-11`,
  `io.github.MavenRain/pontoon-lang`, `repository` and `websiteUrl`, no
  `packages` or `remotes`), `openapi.yaml` (OpenAPI 3.1.0 as JSON text, all
  13 `langc serve` routes with governed x402 v2 tier prices and zero
  hardcoded `payTo`), and `llms.txt` (repository-relative links to finished
  files only).
- `build/metatool` (`test/metatool.c`, S18b): offline C99 verifier for all 5
  metadata files (`--unit`, `--check`, `--negative KIND`), coupled to the
  runtime x402 and MCP tables and run by `make check` and `test/gate.sh`
  (6 `meta` rows). Test tool, never linked into `langc` or `pontoond`.

## Funding

GitHub Sponsors is on for this repo (`.github/FUNDING.yml` and `funding.json`
`v1.1.1`, entity `MavenRain`, `github-sponsors` channel only, zero crypto
addresses).
