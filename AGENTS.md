# pontoon-lang notes for agents (DRAFT)

pontoon-lang is at S11 (`docs/PLAN.md` section 12). `langc` checks and
evaluates the domain types and the operations of `design/DESIGN.md`, and
lowers the 10 T1 entries of `domain/t1.lang` to one Wasm module. `pontoond`
is the TinyCC C99 host (`src/pontoond/`) with its own Wasm interpreter and
log replay (zero crypto code, zero host imports).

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
- `build/pontoond {call,replay,check}`: C99 Wasm interpreter and log replay
  host (zero crypto code, zero host imports).
- `docs/host/README.md` section "CLI" gives the codes and the JSON keys.

## Tools for agents (planned)

- `langc mcp`: an MCP server over stdio for authoring (S16).
- `langc serve`: the same tools over HTTP behind x402 (S17).
- `SKILL.md`: graded examples (S16).

## Funding

GitHub Sponsors is on for this repo. `funding.json` and `llms.txt` come in
S18.
