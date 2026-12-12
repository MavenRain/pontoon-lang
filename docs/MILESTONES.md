# Candidate milestones

These milestones are candidates only; the USER runs any campaign.

Each candidate below gives its scope, the open item that it closes, the
deliverable and the acceptance command. No candidate is funded or
scheduled. No candidate is a part of `make check` today. The open items
(`OI-20`, `OI-37`, `OI-38`, `OI-40`, `OI-42`, `OI-43`, `OI-44`) are in `docs/PLAN.md`
section 13.

## M1: Live API token counts

- Scope and open item: closes `OI-40` (`docs/TOKEN-BASELINE.md`).
- Deliverable: run the live Anthropic `count_tokens` route on the 6 counted
  files (`test/eval/{pool,liq}.lang`, `test/baseline/{pool,liq}.py`,
  `test/baseline/rust/src/bin/{pool,liq}.rs`) and the 1-byte frame message.
  Replace the offline `ceil(bytes / 4)` estimate block of
  `docs/TOKEN-BASELINE.md` with dated model-counted totals and ratios.
  Remove the 2 estimate-compare lines of the `check` target in `Makefile`.
- Acceptance command: `ANTHROPIC_API_KEY=... make tokens` (this needs the
  network), then `make check` (`token report hashes: 6 of 6`) and
  `make check-baseline` (`token outputs: 4 of 4`).

## M2: Live x402 public test-network run

- Scope and open item: runs the fail-closed public `base-sepolia` check of
  `docs/SERVE.md` (withdrawn from S19 under `Q-S19-2 (c)`).
- Deliverable: run one live `base-sepolia` x402 v2 payment verification and
  settlement on `POST /v1/tools/list-base` (1 cent cap) using a receiver
  address, facilitator URL and signed payment header that the USER supplies.
  Record the date and sanitized pass/fail rows in `docs/SERVE.md` and
  `docs/PLAN.md` section 10. Record zero secrets.
- Acceptance command:
  `PONTOON_PAY_TO=... PONTOON_FACILITATOR_URL=... PONTOON_TESTNET_PAYMENT=... make check-testnet`
  (this needs the network) exits 0, writes `build/testnet-count.tsv` with
  cents `0, 0, 1, 0`, and leaves 0 secrets in git.

## M3: T2 prover over sealed values

- Scope and open item: closes `OI-20` (`docs/PLAN.md` section 13).
- Deliverable: extend the T2 Noir relation exporter (`src/front/t2.c`) and
  the domain digest definitions (`domain/domain.lang`) so swap and move
  validity proofs bind directly to sealed reserve commitments under the
  S14b sealed-reserve layout rather than plaintext reserve openings. Add
  golden circuits under `test/noir/t2/` and parity checks in `test/gate.sh`.
- Acceptance command: `make check` passes all T2 structural parity rows
  (`langc --kit t2`) and the updated `domain_law_defs` and golden checks.

## M4: Public proof of correct threshold decryption

- Scope and open item: closes `OI-37` (`docs/PLAN.md` section 13; moves
  law C4 from `ASSUMED` toward discharged).
- Deliverable: replace the `shStubT` stand-in in `domain/seal.lang`
  (`sealShareW`) and the T2 `share` Noir circuit (`Q-S1-1 (a)`) with a
  public ZK proof that each committee member's TFHE partial decryption
  matches its committed key share and ciphertext, working for any `n >= t`.
  Update `test/sealworker.c`, `test/gate.sh`, and `src/front/plantab.c`.
- Acceptance command: `make check` passes all `seal wasm`, `seal member`,
  `sealworker eval`, and T2 `share` rows, including rejecting a bad partial
  decryption at `n = 3` without relying on spare partials.

## M5: Batch recipient unlinkability, T1 batch replay, or the MCP protocol revision

- Scope and open item: closes `OI-43` (slice S24) and/or `OI-44` (beside
  `OI-42`), or closes `OI-38` (`docs/PLAN.md` section 13). (`OI-41` is closed
  in S23: `domain/domain.lang` declares `family Batch` and `batchSettle`, and
  `build/mintool --check docs/R2-MINIMALITY.md` prints
  `r2 minimality: 32 of 32 (0 waived); roles: 13 of 13`.)
- Deliverable: either (1) seal the release recipient and give `bsReleases` an
  order independent of deposit order, accounting for the amount link through
  `mvQuoted out` in each public outcome (`OI-43`, slice S24), and/or wire a
  batch-settlement replay record and `pmBatch`/`adBatch` wire scalars (plus
  per-move `Certificate` checks for `OI-42`) into `domain/t1.lang` and
  `src/pontoond/replay.c` (`OI-44`); or (2) update or negotiate
  `MCP_PROTOCOL_VERSION` `2026-07-28` in `src/mcp.{h,c}`, `test/mcptool.c`,
  `docs/MCP.md`, and `test/gate.sh` once the specification text is supplied.
- Acceptance command: for `OI-43`/`OI-44`, `make check` passes the sealed
  recipient / T1 batch replay rows and `build/mintool --check docs/R2-MINIMALITY.md`
  prints `r2 minimality: 32 of 32 (0 waived); roles: 13 of 13`; for `OI-38`,
  `build/mcptool --transport` and `make check` pass the updated MCP protocol
  rows.
