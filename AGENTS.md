# pontoon-lang notes for agents

pontoon-lang is at S24 DONE (`docs/PLAN.md` section 12). `langc`
checks and evaluates the domain types and operations of `design/DESIGN.md`
(27 base rows / 32 base names and 26 laws: 16 DISCHARGED, 5 ASSUMED,
2 AT TARGET, 3 EXTERNAL), lowers the 11 T1 entries of `domain/t1.lang` to
`t1.wasm`, the 19 WRK party entries of `domain/wrk.lang` to `wrk.wasm` and
the 8 sealed-settlement entries of `domain/seal.lang` to `seal.wasm`, emits
the T5 static JSON report (`langc report`), exports 6 T2 Noir relation
circuits (`langc t2`), exports 5 depth-checked T3 Radix-4 TFHE circuits
(`langc t3`: `swap`, `swap-floor`, `swap-seal`, `swap-floor-seal`, `mask`;
static PBS depth bound 40), exports 3 T4 Bristol Fashion circuits (`langc t4`:
`quote`, `quote-leg`, `tally`), explains diagnostic codes, base types and laws
(`langc explain`, `langc base`, `langc law`: 71 codes, 27 `REFUSE_*` codes,
27 base rows, 26 laws), and serves 11 authoring and export tools over stdio
MCP `2025-11-25` (`langc [--kit] mcp`, `docs/MCP.md`). The Agent Skill
`skills/pontoon-lang/SKILL.md` teaches the language with 5 graded examples
(`examples/skill/`). `pontoond` is the TinyCC C99 host (`src/pontoond/`) with
its own Wasm interpreter, log replay, T5 runtime JSON report (`pontoond replay
--json`), and committee TCP member mode (`pontoond member`; zero crypto code,
zero host imports, OS `getentropy` seed only in member mode).

## Architecture invariants (`Q-S0-14 (b)`, `Q-S0-25 (b)`, `Q-S1-1` to `Q-S1-10`)

- Crypto lives in the guest prelude over total 32-bit `Word` inside the Wasm
  module (`REFUSE_WORD` for user programs). `pontoond` has zero crypto code
  and zero host imports (`getentropy` seed input only in member mode; ChaCha20
  expansion in the prelude).
- Reserves are `Sealed Amount` (`Q-S0-14 (b)`). Verdicts stay sealed and
  failed steps leave sealed state unchanged by branchless select (`Reason`
  never opens, `Q-S1-8 (a)`). Batch settlement publishes the asset net flow,
  outcomes by deposit and a separate sorted list of recipient commitments
  and amounts. Credit reserves, credit legs, quotes, prices and genesis
  credit amounts stay sealed (`Q-S1-9 (a)`, `Q-S24-1` to `Q-S24-3`).
- Members evaluate T3 PBS via `build/sealworker` (`test/sealworker.c`, a test
  tool never linked into `langc` or `pontoond`) and certify outputs with
  t-of-n certificates (`law C4 ASSUMED`, `OI-37`).

## When to use it

Use it for the rules of an off-chain liquidity bridge with AMM pools under a
self-amending threshold authority. The table in `README.md` names the
sibling languages for other jobs.

## Build and test

- Build: `make build` builds all 20 binaries with TinyCC (`make -j 2`).
- Gate: `make check` in the repo root runs the full offline gate (zero
  network calls). Run it serially when you keep the log.
- Demo: `make demo` runs the offline section 8.5 replay (`docs/DEMO.md`, not
  in `make check`).
- Tests are in C (host) and in pontoon-lang (guest). Do not add a node,
  Python or shell test harness. (The S20 baseline producers in
  `test/baseline/` are counted comparison subjects only, run outside
  `make check` by `make check-baseline`.)

## Rules for changes

- Keep `slmTo` sealed until batch settlement. Keep `atTo` for plaintext
  transfers and refunds. Never put a release amount or recipient in a
  public outcome. Sort the separate release list by recipient and amount.
- T1 replays batches and amendments in steps. The guest checks the
  committee certificate and asset flow. Keep the raw T1 rows, the
  `t1.wasm` pin and the replay fixtures in sync when the ABI changes.
- `design/DESIGN.md` section 9 and `design/pool-bridge-design.md` are
  verbatim. Do not edit them.
- Do not add a core type or a core operation that `design/DESIGN.md` does
  not give.
- A question that is not ruled stays open in `docs/PLAN.md` section 1.
- Do not put a wallet address, a facilitator URL or a deploy secret in the
  repo.
- `build/sealworker` (`test/sealworker.c`) is the native member worker of the
  sealed settlement. Keep it out of `langc` and `pontoond`: `test/review.sh`
  fails when `sealworker` is named in `src/pontoond/` or linked into
  `pontoond`, or when `sealworker`, crypto or TFHE code is linked into `langc`.
- `domain_law_defs` is 69. `test/gate.sh` pins the sha256 of `wrk.wasm` and
  of `seal.wasm`: a change to `domain/wrk.lang` or `domain/seal.lang` must
  update the pin in `test/gate.sh`.
- `SPEC.md`, `docs/STATUS.md` and `docs/VALIDATION.md` remain S0 drafts and
  must not be linked from `llms.txt` (`LLMS_DRAFTS` in `test/metatool.c`).

## Tools for agents

- `build/langc check --json PROG`: one JSON line on stdout with one of 71
  diagnostic codes (27 `REFUSE_*` codes), a fix hint and progress counts
  (exit 0 accepted, 1 refused, 2 usage/IO).
- `build/langc fmt [--check] PROG`: canonical text on stdout (`--check` exits
  1 when non-canonical).
- `build/langc [--kit] report PROG`: one T5 static JSON report line on stdout.
- `build/langc [--kit] t2 [-o DIR] NAME PROG`: exports one of 6 T2 Noir
  relation circuits (`swap`, `attest`, `quote`, `relref`, `elig`, `share`).
- `build/langc [--kit] t3 [-o DIR] [--depth-bound N] NAME PROG`: exports one
  of 5 depth-checked T3 Radix-4 TFHE circuits (`swap`, `swap-floor`,
  `swap-seal`, `swap-floor-seal`, `mask`; default bound 40).
- `build/langc [--kit] t4 [-o DIR] NAME PROG`: exports one of 3 pure
  `{AND, XOR, INV}` Bristol Fashion circuits (`quote`, `quote-leg`, `tally`).
- `build/langc explain CODE`, `build/langc base`, and `build/langc law ID`:
  71 codes, 27 base rows, 26 laws (`src/front/codes.c`, `src/front/plantab.c`).
- `build/langc [--kit] mcp`: local stdio JSON-RPC 2.0 MCP `2025-11-25`, 11
  tools with `path` xor inline `source` (`<source>`). See `docs/MCP.md`.
- `build/langc [--kit] serve`: starts `build/langc-serve`, serving the 11
  tools over 13 HTTP routes (`POST /v1/tools/*` and `POST /mcp`) behind x402
  v2 (`$0.01 to $0.20 USDC on Base`). Only `build/servetool`,
  `build/langc-serve` and `build/metatool` link libcurl. See `docs/SERVE.md`.
- `build/pontoond {call,replay,check,member}`: C99 Wasm interpreter, log
  replay host (`replay --json` T5 runtime report) and TCP committee member
  runner.
- `build/mintool {--unit,--check [TABLE],--negative KIND}` (`test/mintool.c`,
  S21): offline C99 verifier for `docs/R2-MINIMALITY.md` linking
  `src/front/plantab.c` read-only. Checks all 32 base names in Table A
  (`32 of 32`, `0 waived`, `OI-41` closed) and all 13 design section
  2 roles in Table B (`13 of 13`). Run by `make check` (`--unit`),
  `test/gate.sh` (`--check`), and `test/review.sh` (5 negatives). Test tool,
  never linked into `langc` or `pontoond`.
- `build/sealworker {eval,gen-batch,plan}` (`test/sealworker.c`): native C99
  member worker of sealed settlement (real T3 PBS of `mask`). Test tool,
  never linked into `langc` or `pontoond`.
- `build/skilltool [PATH N]` (`test/skilltool.c`): verifies
  `skills/pontoon-lang/SKILL.md` against `examples/skill/` and `build/langc`.
- `build/servetool` (`test/servetool.c`) and `build/x402stub`
  (`test/x402stub.c`): offline x402 v2 harness (`--unit`, `--stub`,
  `--prices`, `--integration`, `--testnet-selftest`, `--negative KIND`).
  `make check-testnet` (`--testnet`) is the fail-closed public `base-sepolia`
  row (3 env inputs, 1 cent cap, redacted pass/fail only, outside `make
  check`, no live run planned under `Q-S19-2 (c)`).
- `build/tokcount {--check DOC,--estimate,--model FILE,--request MODEL [FILE],--table DIR}`
  (`test/tokcount.c`, S20): offline token baseline verifier for
  `docs/TOKEN-BASELINE.md` (6 files, 42 rows, `2.15x` Python / `2.57x` Rust
  offline `ceil(bytes / 4)` estimate; `make check-baseline` verifies `4 of 4`
  outputs; `make tokens` not run, `OI-40`). Test tool, never linked into
  `langc` or `pontoond`.
- `build/metatool {--unit,--check,--negative KIND}` (`test/metatool.c`, S18b,
  updated S21): offline C99 verifier for all 5 metadata files.

## Discovery and funding metadata

- `server.json` (MCP Registry schema `2025-12-11`, version `0.1.0`,
  `io.github.MavenRain/pontoon-lang`, `repository` and `websiteUrl`, no
  `packages` or `remotes`), `openapi.yaml` (OpenAPI `3.1.0` as JSON text, all
  13 `langc serve` routes with governed x402 v2 tier prices and zero
  hardcoded `payTo`), and `llms.txt` (repository-relative links to finished
  files only, including `README.md` and `AGENTS.md`).
- `docs/DEMO.md` covers the offline section 8.5 replay and signed batch.
  `OI-42` remains open for individual plaintext moves.
  `docs/MILESTONES.md` records M5 and the remaining candidates. The
  USER runs any campaign.

## Funding

GitHub Sponsors is on for this repo (`.github/FUNDING.yml` and `funding.json`
`v1.1.1`, entity `MavenRain`, `github-sponsors` channel only, zero crypto
addresses).
