# pontoon-lang notes for agents (DRAFT)

pontoon-lang is at S0: the kit and the plan. The domain types and the
operations of `design/DESIGN.md` are not built yet.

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

## Tools for agents (planned)

- `langc check --json`: refusal codes, fix hints, progress counts (S9).
- `langc fmt`: the canonical printer (S9).
- `langc mcp`: an MCP server over stdio for authoring (S16).
- `langc serve`: the same tools over HTTP behind x402 (S17).
- `SKILL.md`: graded examples (S16).

## Funding

GitHub Sponsors is on for this repo. `funding.json` and `llms.txt` come in
S18.
