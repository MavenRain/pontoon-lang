# pontoon-lang notes for agents (DRAFT)

pontoon-lang is at S14b (`docs/PLAN.md` section 12; S14b2 is next). `langc`
checks and evaluates the domain types and the operations of `design/DESIGN.md`,
lowers the 10 T1 entries of `domain/t1.lang` to `t1.wasm` and the 19 WRK party
entries of `domain/wrk.lang` to `wrk.wasm`, emits the T5 static JSON report
(`langc report`), exports the 6 T2 Noir relation circuits (`langc t2`), exports
depth-checked T3 Radix-4 TFHE circuits (`langc t3`: `swap`, `swap-floor`,
`swap-seal`, `swap-floor-seal`, `mask`) and exports T4 Bristol Fashion circuits
(`langc t4`). `pontoond` is the TinyCC C99 host (`src/pontoond/`) with its own
Wasm interpreter, log replay, T5 runtime JSON report (`pontoond replay
--json`), and committee TCP member mode (`pontoond member`; zero crypto code,
zero host imports, `getentropy` only).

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
- `build/pontoond {call,replay,check,member}`: C99 Wasm interpreter, log replay
  host, and TCP committee member runner (zero crypto code, zero host imports,
  `getentropy` only). `replay --json` emits the T5 runtime JSON report (pool
  facts, governance facts, law counts, per-entry verdicts; exit 0/1/2).
- `docs/host/README.md` section "CLI" gives the codes and the JSON keys.

## Tools for agents (planned)

- `langc mcp`: an MCP server over stdio for authoring (S16).
- `langc serve`: the same tools over HTTP behind x402 (S17).
- `SKILL.md`: graded examples (S16).

## Funding

GitHub Sponsors is on for this repo. `funding.json` and `llms.txt` come in
S18.
