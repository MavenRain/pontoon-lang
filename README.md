# pontoon-lang

pontoon-lang is a Cubical TT language for an off-chain liquidity bridge with
AMM pools, under an off-chain threshold authority that amends itself.
Attested deposits from foreign ledgers, a pool law with no division, sealed
amounts, batches that open only the net flow, t-of-n certified releases and
t-of-n amendments. The checker refuses any program that can have a runtime
error. It comes from lang-template with the tcc-wasm host.

Status: S20 DONE (2026-12-09: token baseline `docs/TOKEN-BASELINE.md` and `build/tokcount` over `pool.lang` and `liq.lang`, 6 files, 42 rows, offline `ceil(bytes / 4)` estimate 2.15x Python and 2.57x Rust, `make check-baseline` 4 of 4, fail-closed `make tokens` not run under OI-40; S21 next). Prior: S16b DONE (Agent Skill `skills/pontoon-lang/SKILL.md` with 5 graded examples `examples/skill/g1-base.lang` to `g5-gov.lang` and `kit.txt`, C99 `build/skilltool` (`test/skilltool.c`) that compares each program block with its file and runs the 23 command rows against their text blocks and exit sentences, 3 negative fixtures in `test/skill/`, 4 gate count rows, 12 of 13 `make -B` mutant rows KILLED, OI-39 OPEN; S17 is next; also S16a DONE (`langc [--kit] mcp` local stdio JSON-RPC 2.0 server on MCP `2025-11-25` exposing 11 tools with `path` xor inline `source` `<source>`, CLI verbs `explain`, `base` and `law` backed by `src/front/codes.c` 71 rows and `src/front/plantab.c` 27 base + 26 law rows synced with `src/front/json.c`, C99 `build/mcptool` with 12 transcript rows, 11 gate count rows, 4 `test/review.sh` isolation guards and `docs/MCP.md`, keeping `t1.wasm`, `wrk.wasm`, `seal.wasm`, the 10 `test/t3/*` goldens and `domain_law_defs` 69 unchanged, OI-38 OPEN; also S14b2 DONE (sealed reserves part 2: `domain/seal.lang` lowers to `seal.wasm` with 8 share, combine, flow, message, signature and certificate entries, `src/front/t3.{h,c}` add 7 read-only DAG accessors with the 10 `test/t3/*` goldens unchanged, the native C99 member worker `build/sealworker` (`test/sealworker.c`, never linked into `langc` or `pontoond`) runs the full `mask` DAG with 144 real PBS and a `mux64` sample with 24 real PBS, the gate adds 134 `pontoond call` parity rows, live n = 5 and n = 3 member-mode settlement runs, 5 `sealCertW` replay rows and 4 cheat rows, `pontoond` stays zero-crypto, law C4 stays ASSUMED and OI-37 is OPEN; also S14b DONE: sealed reserves and masked decryption part 1: `langc t3` adds `swap-seal` depth 35, `swap-floor-seal` depth 36 and `mask` depth 7 under bound 40 with 6 new goldens, `domain/domain.lang` adds `maskDec`/`unmask`/`law def maskDecOk`, OI-17 `SealMove` + `sealDueNoRefund` and `SealSettle` + laws with `domain_law_defs` 68 -> 69 while keeping `t1.wasm` and `wrk.wasm` frozen, and `build/t3tool` checks 22 swap parity vectors across 4 circuits, 10 `mask` vectors, 57 real 128-bit TFHE PBS and the law C1 (n=5, t=2) share differential; also S15c DONE: the kernel, the total Wasm writer, `Wide`, the trap row, the R1 formers `Enc` and `open`, the base types of design sec 3, the pool swap with the laws P1, P2, P3, P5 and P6, the bridge move with the laws B1 to B5, the provider shares with the laws P1, P4, P5 and P6, governance with the laws T1, G1 to G3 and G5, the machine `Word` with the BN254 fields Fr and Fp and their C oracle, G1, Poseidon2, the Schnorr signature check, the `Key` and `Sig` records, the BN254 pairing with the C builtin `pairCheckC`, the Groth16 verifier `g16Verify` with its C check and the Noir circuits, ChaCha20 on `Word` and the MPC output checks `mpcCert` and `mpcCertAll`, the refusal codes of the plan with `langc check --json` and `langc fmt`, all 10 T1 entries of `domain/t1.lang` in one Wasm module with the host form, `build/pontoond` with its C99 Wasm interpreter with zero crypto code and zero host imports, log replay across amendments under law G2 and the small-module `wasmtime` gate oracle, the T5 JSON report on both `langc report` and `pontoond replay --json`, the T2 Noir relation exporter `langc t2` for all 6 circuits with DL Core cross-checks, the T3 TFHE circuit exporter and static depth checker `langc t3` with bound 40 plus `build/t3tool` Radix-4 parity, real 128-bit TFHE PBS and threshold decryption-share checks, the T4 Bristol Fashion circuit exporter `langc t4` for `quote`, `quote-leg`, and `tally` plus `build/t4tool` strict format validation and 64/128-bit differential parity, the separate WRK authenticated garbling party module `domain/wrk.lang` with Karatsuba `GF(2^128)` MACs, ChaCha20 garbling/evaluation, KOS15/LaAND steps, BN254 Chou-Orlandi base OT, OI-36 `mpcCertAll` unanimity, `seedWordsW` ChaCha20 seed expansion, and `build/wrktool` C99 + `pontoond` parity, and `pontoond member` live multi-process TCP mesh with always-on OS `getentropy`, 16 MiB BE framing, `ABORT`/`DONE` sync, and a protocol-agnostic plan VM)).
The plan is `docs/PLAN.md`.

## When to reach for pontoon-lang (DRAFT)

| Use pontoon-lang when | Use something else when |
|---|---|
| You write the rules of a liquidity bridge that runs off chain. | The bridge runs on chain (EVM): use bridge-lang. |
| Pool math must hold with no runtime error: no overflow, no division. | You need governance only, with no pools: use ratify-lang. |
| A committee certifies each step, and foreign ledgers enter as attestations. | You swap private intents with no pool: use barter-lang. |
| The rules must change by a t-of-n amendment, under the rule in force. | You run a sealed-bid auction: use gavel-lang. |

## Files

| Path | What |
|---|---|
| `design/DESIGN.md` | Role map, base types, operations, laws, the request. |
| `design/pool-bridge-design.md` | The pool and bridge design of the USER. |
| `docs/PLAN.md` | Readings, route, slices, open questions. |
| `docs/MCP.md` | MCP `2025-11-25` stdio server (`langc mcp`), 11 tools, errors, limits. |
| `docs/SERVE.md` | HTTP server (`langc serve`): routes, x402 version 2 payment flow, governed prices, limits, count log. |
| `docs/TOKEN-BASELINE.md` | Offline token baseline comparing `pool.lang` and `liq.lang` against Python and Rust (S20). |
| `server.json` | MCP Registry manifest (`2025-12-11`) for `io.github.MavenRain/pontoon-lang`. |
| `openapi.yaml` | OpenAPI 3.1.0 contract (JSON/YAML 1.2) for all 13 `langc serve` routes and x402 v2 402 replies. |
| `llms.txt` | Discovery index with repository-relative links to finished files. |
| `funding.json`, `.github/FUNDING.yml` | Funding metadata (`funding.json` `v1.1.1`, GitHub Sponsors channel only). |
| `skills/pontoon-lang/SKILL.md` | Agent Skill: 5 graded examples with commands, outputs and exit codes. |
| `examples/skill/` | The 5 graded example programs of the skill and `kit.txt`. |
| `AGENTS.md` | Notes for coding agents. |
| `SPEC.md`, `src/`, `test/` | The language and the kit. |

## Build and test

`make check` runs the gate.

## Tools

- `build/langc check --json PROG` prints one JSON line: the refusal code,
  a fix hint and the progress counts.
- `build/langc fmt [--check] PROG` prints the canonical text of a program.
  With `--check`, it tells you if the file is canonical.
- `build/langc [--kit] report PROG` prints one T5 static JSON report line:
  diagnostics, progress, 4-bucket Q-S0-40 law counts, domain constants and
  list bounds, pool/governance program def counts and exported entries.
- `build/langc [--kit] t2 [-o DIR] NAME PROG` exports the T2 Noir relation
  circuit (`swap`, `attest`, `quote`, `relref`, `elig` or `share`) after
  cross-checking the DL `dg*` digest definition and domain globals, writing
  `main.nr` on stdout or `DIR/main.nr` and `DIR/Nargo.toml` under `-o DIR`.
- `build/langc [--kit] t3 [-o DIR] [--depth-bound N] NAME PROG` exports the
  T3 Radix-4 TFHE circuit (`swap`, `swap-floor`, `swap-seal`, `swap-floor-seal`
  or `mask`) after validating DL swap, floor, sealed-select or mask definitions
  and enforcing static noise, plaintext and PBS depth bounds (default 40),
  writing `NAME.t3` on stdout or `DIR/NAME.t3` and `DIR/NAME.json` under `-o
  DIR`.
- `build/langc [--kit] t4 [-o DIR] NAME PROG` exports the T4 pure `{AND, XOR,
  INV}` Bristol Fashion Boolean circuit (`quote`, `quote-leg`, or `tally`) for
  WRK authenticated garbling after validating DL quote/governance definitions,
  writing `NAME.bristol` on stdout or `DIR/NAME.bristol` and `DIR/NAME.json`
  under `-o DIR`.
- `build/langc explain CODE`, `build/langc base`, and `build/langc law ID`
  print a diagnostic code hint and section (`src/front/codes.c`, 71 rows), the
  27 base types of `design/DESIGN.md` section 3, or a law of section 6 with
  its bucket (`src/front/plantab.c`, 26 rows synced with `src/front/json.c`).
- `build/langc [--kit] mcp` runs the local stdio JSON-RPC 2.0 MCP `2025-11-25`
  server exposing 11 tools (`check`, `fmt`, `explain`, `list-base`, `show-law`,
  `eval`, `report`, `build`, `t2`, `t3`, `t4`) with `path` xor inline `source`
  (`<source>`). See `docs/MCP.md`.
- `build/langc [--kit] serve --pay-to ADDR --facilitator URL --network NET
  --price-module T1.wasm --price-log LOG --count-log PATH` starts
  `build/langc-serve`, the HTTP server that gives the same 11 tools behind
  x402 version 2 (`POST /v1/tools/*` and `POST /mcp`). See `docs/SERVE.md`.
- `build/skilltool` (`test/skilltool.c`, a test tool) compares
  `skills/pontoon-lang/SKILL.md` with the files of `examples/skill/` and with
  the outputs and exit codes of `build/langc`.
- `build/metatool` (`test/metatool.c`, a test tool) checks `server.json`,
  `openapi.yaml`, `llms.txt`, `funding.json`, and `.github/FUNDING.yml`
  offline against the runtime x402 and MCP tables (`--unit`, `--check`,
  `--negative KIND`).
- `build/tokcount` (`test/tokcount.c`, a test tool) checks the SHA-256 hashes
  and offline `ceil(bytes / 4)` estimate block of `docs/TOKEN-BASELINE.md`
  (`make check`), and supports the fail-closed `make tokens` API route (not
  run in S20, OI-40; `make check-baseline` verifies 4 of 4 equal outputs
  across Python and Rust).
- `build/langc --kit build domain/wrk.lang -o OUT` compiles the separate WRK
  party Wasm module (19 per-row/per-step/per-OT/seed entries and OI-36
  `mpcCertAll` unanimity check) executed via `build/pontoond call OUT -` or
  `build/pontoond member` with zero crypto in `pontoond`.
- `build/langc --kit build domain/seal.lang -o OUT` compiles the separate
  sealed-settlement Wasm module (8 entries: share, combine, spare-partial,
  pack, flow, message, signature and certificate checks) executed via
  `build/pontoond call OUT -` or `build/pontoond member`.
- `build/sealworker {eval,gen-batch,plan}` (`test/sealworker.c`) is the native
  C99 member worker of the sealed settlement: it runs the real T3 PBS of the
  `mask` circuit, writes the parity rows for `seal.wasm`, and writes the member
  plans. It is a test tool and is never linked into `langc` or `pontoond`.
- `build/pontoond {call,replay,check,member}` runs compiled Wasm modules,
  replays ASCII genesis and log files, and runs live TCP committee members
  with always-on OS `getentropy` and a protocol-agnostic plan VM on its own
  C99 interpreter (zero crypto code, zero host imports). `replay --json` prints
  the T5 runtime JSON report with pool facts, governance facts, 4-bucket law
  counts and per-entry verdicts.

`docs/host/README.md` section "CLI" gives the codes, the JSON keys and the
exit status. `docs/MCP.md` specifies `langc mcp`, its 11 tools, reply shapes,
error codes and limits. `docs/SERVE.md` specifies `langc serve`, its routes,
the x402 payment flow, the count log, and the fail-closed `make check-testnet`
public test-network row (S19; tested offline in `make check` via
`build/servetool --testnet-selftest`; no live run is planned under
Q-S19-2 (c)). `server.json`, `openapi.yaml`,
`llms.txt`, `funding.json`, and `.github/FUNDING.yml` provide discovery and
funding metadata (S18), verified offline by `build/metatool`.
`docs/TOKEN-BASELINE.md` gives the S20 token comparison against Python and
Rust over `test/eval/pool.lang` and `test/eval/liq.lang` (6 files, 42 rows;
offline `ceil(bytes / 4)` estimate 2.15x Python and 2.57x Rust, not a
tokenizer count; `make check-baseline` verifies 4 of 4 outputs; `make tokens`
API route not run under OI-40).
`skills/pontoon-lang/SKILL.md` is the Agent Skill
for coding agents.

## License

MIT OR Apache-2.0. See `LICENSE-MIT` and `LICENSE-APACHE`.
