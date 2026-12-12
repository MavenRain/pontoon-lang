# pontoon-lang

pontoon-lang is a Cubical TT language for an off-chain liquidity bridge with
AMM pools under a self-amending threshold authority. Attested deposits from
foreign ledgers cross pools governed by a division-free invariant, with sealed
reserves (`Sealed Amount`, `Q-S0-14 (b)`). Batch settlement publishes the
asset net flow, one outcome per deposit and a separate sorted list of
recipient commitments and amounts. Credit reserves, credit legs, quotes, prices and
genesis credits stay sealed (`Q-S1-9 (a)`, `Q-S24-1` to `Q-S24-3`).
A t-of-n committee certifies releases and amendments. All crypto
lives in the guest prelude over total 32-bit `Word` inside the Wasm module
(`REFUSE_WORD` for user programs, `Q-S0-25 (b)`); `pontoond` has zero crypto
code and zero host imports (`getentropy` seed input only in member mode,
`Q-S1-4 (a)`). The checker refuses any program that can have a runtime error.
It comes from lang-template with the tcc-wasm host. The license is MIT OR
Apache-2.0.

S24 DONE (`docs/PLAN.md` section 12). The project includes the
kernel (`15 type formers: 14 DONE, 1 PARTIAL`), total Wasm writer (`11` T1
entries in `domain/t1.lang`, `19` WRK party entries in `domain/wrk.lang`, `8`
sealed-settlement entries in `domain/seal.lang`), `27` base type rows (`32`
base names), `26` laws (`16 DISCHARGED, 5 ASSUMED, 2 AT TARGET, 3 EXTERNAL`),
`pontoond` C99 replay and TCP committee member mode (`Q-S1-1` to `Q-S1-10`),
T2 Noir (6 circuits), depth-checked T3 Radix-4 TFHE (5 circuits, static PBS
bound 40) and T4 Bristol Fashion (3 circuits) exporters, `langc mcp` (`11`
tools), `langc serve` x402 v2 (`13` routes), Agent Skill (`5` graded
examples), discovery and funding metadata (`server.json` `0.1.0`,
`openapi.yaml` `3.1.0`, `funding.json` `v1.1.1`, `llms.txt`), offline token
baseline (`OI-40`), offline `make demo` (`docs/DEMO.md`), 5
milestones (`docs/MILESTONES.md`), and the R2 minimality and role gate
(`32 of 32` base names verified, `0 waived`, `OI-41` closed; `13 of 13`
roles). The plan is `docs/PLAN.md`.

`batchSettle` checks the governed minimum size and a committee certificate.
Public outcomes give the nullifier, deposited amount and acceptance bit.
Each accepted move pays a separate sealed recipient. The guest sorts
releases by recipient and amount. T1 can replay the signed public batch
and apply its aggregate asset flow. See `design/DESIGN.md` section 4.5
for what a public ledger can still reveal.

## What an agent gets

- Compact proofs. The 2 evaluation programs `test/eval/pool.lang` and
  `test/eval/liq.lang` (42 rows) take 1711 estimated tokens (6842 bytes) in
  pontoon-lang. The same 2 programs take 3682 estimated tokens (14727 bytes,
  2.15x) in Python and 4401 estimated tokens (17603 bytes, 2.57x) in Rust,
  and 4 of 4 outputs are byte-equal (`make check-baseline`). These numbers
  are an offline estimate, `ceil(bytes / 4)`, and not a tokenizer count. The
  API route `make tokens` was not run (`OI-40`). See `docs/TOKEN-BASELINE.md`.
- Machine-readable diagnostics. `langc check --json` prints one JSON line
  with one of 71 diagnostic codes (27 `REFUSE_*` refusal codes), a fix hint
  and progress counts (`src/front/codes.c`).
- One canonical form. `langc fmt` gives one canonical text for each program;
  `langc fmt --check` verifies canonical form offline.
- Local and paid agent interfaces. `langc mcp` serves 11 authoring and export
  tools on stdio JSON-RPC 2.0 (MCP `2025-11-25`, `docs/MCP.md`). `langc serve`
  gives 13 HTTP routes behind x402 v2 (`$0.01 to $0.20 USDC on Base`,
  `docs/SERVE.md`). `skills/pontoon-lang/SKILL.md` teaches the language with
  5 graded examples.
- Total replay and cryptographic targets. `build/langc --kit build` lowers
  `domain/t1.lang` (11 entries), `domain/wrk.lang` (19 entries) and
  `domain/seal.lang` (8 entries) into zero-import Wasm 1.0 modules replayed
  by `pontoond`, while `langc t2`, `langc t3` and `langc t4` export Noir,
  TFHE and Bristol Fashion circuits checked against `domain/domain.lang`.

## When to reach for pontoon-lang

| Use pontoon-lang when | Use something else when |
|---|---|
| You write the rules of an off-chain liquidity bridge with AMM pools under a threshold committee. | The bridge runs on chain (EVM): use bridge-lang. |
| Pool math must hold with no runtime error: no overflow, no division, no traps. | You need threshold governance only, with no pools: use ratify-lang. |
| Reserves and quotes stay sealed under T3/T4. Batches publish asset flow, deposit outcomes and sorted releases. | For private intent swaps without an AMM pool, use barter-lang. |
| Foreign ledgers enter as certified attestations and rules change by t-of-n amendment under the rule in force. | You run a sealed-bid auction: use gavel-lang. |
| You want zero-import total Wasm replay plus checked Noir, TFHE and Bristol Fashion circuit exports from one source. | You need an on-chain Solidity/Rust smart contract runtime or live key custody. |

## Demo

```sh
make demo
```

`make demo` is offline. It runs these commands and writes only below
`build/demo/`:

```sh
mkdir -p build/demo
build/langc --kit build domain/t1.lang -o build/demo/t1.wasm
build/pontoond replay build/demo/t1.wasm test/pontoond/demo.log
build/pontoond replay --json build/demo/t1.wasm test/pontoond/demo.log
```

`test/pontoond/demo.log` replays 12 entries across two domains (one pool on
each): two deposits attested, quoted across both pools and released, a third
deposit refunded at its deadline after missing its floor, a 2-of-3 amendment
at height 5 raising pool fees from 30 bps (`keep = 9970`) to 50 bps
(`keep = 9950`) and raising `t` from 2 to 3, and a fourth deposit settled
under the new 50 bps fee (`nf=4`, `rel=4`, `rel_amount=489`). Replaying
`test/pontoond/demo-reused.log` gives `reject reused` (exit 1). `docs/DEMO.md`
gives the walkthrough, expected outputs and limits (`OI-42`). To replay a
signed batch with the same Wasm module, run

```text
build/pontoond replay --json build/demo/t1.wasm test/pontoond/batch.log
```

## Tools

| Tool | Function |
|---|---|
| `langc check --json` | Checks a program. Prints one JSON line with one of 71 diagnostic codes (27 `REFUSE_*` codes), a fix hint and progress counts. |
| `langc fmt [--check]` | Prints the canonical text of a program, or exits 1 when non-canonical. |
| `langc [--kit] report` | Prints one T5 static JSON report line (diagnostics, progress, 4-bucket law counts, bounds, entries). |
| `langc [--kit] build` | Lowers `domain/t1.lang` (11 entries), `domain/wrk.lang` (19 entries) or `domain/seal.lang` (8 entries) to zero-import Wasm 1.0. |
| `langc [--kit] t2` | Exports one of 6 T2 Noir relation circuits (`swap`, `attest`, `quote`, `relref`, `elig`, `share`). |
| `langc [--kit] t3` | Exports one of 5 depth-checked T3 Radix-4 TFHE circuits (`swap`, `swap-floor`, `swap-seal`, `swap-floor-seal`, `mask`; bound 40). |
| `langc [--kit] t4` | Exports one of 3 pure `{AND, XOR, INV}` T4 Bristol Fashion circuits (`quote`, `quote-leg`, `tally`). |
| `langc explain`, `base`, `law` | Looks up any of the 71 diagnostic codes, 27 base type rows or 26 laws (`src/front/codes.c`, `src/front/plantab.c`). |
| `langc [--kit] mcp` | Local stdio JSON-RPC 2.0 MCP `2025-11-25` server with 11 tools (`docs/MCP.md`). |
| `langc [--kit] serve` | Starts `build/langc-serve`, serving the 11 tools over 13 HTTP routes behind x402 v2 (`docs/SERVE.md`). |
| `pontoond {call,replay,check,member}` | Zero-crypto C99 Wasm interpreter, log replay host (`replay --json` T5 report) and TCP committee member runner. |
| `build/mintool`, `metatool`, `skilltool`, `tokcount`, `sealworker` | Offline test verifiers for R2 minimality, S18 metadata, `SKILL.md`, token baseline and native T3 PBS (`test/`). Never linked into `langc` or `pontoond`. |

## Files

| Path | What |
|---|---|
| `design/DESIGN.md` | Role map (13 roles), 27 base type rows (32 names), operations, 26 laws, verbatim request. |
| `design/pool-bridge-design.md` | Verbatim pool and bridge design of the USER. |
| `docs/PLAN.md` | Readings, route, slices, rulings and open items. |
| `AGENTS.md` | Notes for coding agents. |
| `SPEC.md`, `docs/STATUS.md`, `docs/VALIDATION.md` | Draft specification, status and validation notes. |
| `formers/FORMERS.md`, `formers/tcc-wasm.md` | Type formers and host status (15 formers: 14 DONE, 1 PARTIAL). |
| `docs/host/README.md` | Host kit CLI, 71 diagnostic codes and JSON keys. |
| `docs/DEMO.md` | Offline demo, signed batch example, expected outputs and limits (`OI-42`). |
| `docs/MILESTONES.md` | 5 candidate milestones (candidates only; the USER runs any campaign). |
| `docs/R2-MINIMALITY.md` | R2 base-name minimality table (Table A, 32 rows) and role map (Table B, 13 rows). |
| `docs/TOKEN-BASELINE.md` | Offline token estimate comparing `pool.lang` and `liq.lang` against Python and Rust (`OI-40`). |
| `docs/MCP.md` | MCP `2025-11-25` stdio server (`langc mcp`), 11 tools, errors and limits. |
| `docs/SERVE.md` | HTTP server (`langc serve`), 13 routes, x402 v2 flow, governed prices, limits, count log and `make check-testnet`. |
| `skills/pontoon-lang/SKILL.md` | Agent Skill: routing table, modes and 5 graded examples. |
| `examples/`, `examples/skill/` | Guest and kit example programs and the 5 graded skill examples. |
| `domain/` | `domain.lang` carriers/ops/laws, `t1.lang`, `wrk.lang` and `seal.lang`. |
| `server.json`, `openapi.yaml`, `llms.txt` | Discovery metadata (`server.json` `0.1.0`, OpenAPI `3.1.0`, repository-relative `llms.txt`). |
| `funding.json`, `.github/FUNDING.yml` | Funding metadata (`funding.json` `v1.1.1`, GitHub Sponsors channel only). |
| `src/`, `test/` | Compiler, runtime host, test tools and offline gate suites. |

## Build and test

- `make build` builds all 20 binaries with TinyCC.
- `make check` runs the full offline gate (`test/gate.sh`, `test/review.sh`,
  Clang strict syntax check, unit tests, metadata checks, R2 minimality and
  token baseline hash/estimate checks).
- `make demo` runs the offline section 8.5 replay demo (`docs/DEMO.md`).
- `make check-baseline` checks equal outputs across pontoon-lang, Python and
  Rust (requires `python3` and `cargo`, outside `make check`).
- `make check-testnet` and `make tokens` are fail-closed network targets for
  an operator with credentials (`docs/SERVE.md`, `docs/TOKEN-BASELINE.md`,
  outside `make check`).

## Funding

GitHub Sponsors is on for this repo (`.github/FUNDING.yml` and `funding.json`
`v1.1.1`, entity `MavenRain`, `github-sponsors` channel only, zero crypto
addresses). Candidate milestones are listed in `docs/MILESTONES.md`
(candidates only; the USER runs any campaign).

## License

MIT OR Apache-2.0. See `LICENSE-MIT` and `LICENSE-APACHE`.
