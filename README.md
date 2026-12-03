# pontoon-lang

pontoon-lang is a Cubical TT language for an off-chain liquidity bridge with
AMM pools, under an off-chain threshold authority that amends itself.
Attested deposits from foreign ledgers, a pool law with no division, sealed
amounts, batches that open only the net flow, t-of-n certified releases and
t-of-n amendments. The checker refuses any program that can have a runtime
error. It comes from lang-template with the tcc-wasm host.

Status: S10c DONE (the kernel, the total Wasm writer, `Wide`, the trap row, the R1 formers `Enc` and `open`, the base types of design sec 3, the pool swap with the laws P1, P2, P3, P5 and P6, the bridge move with the laws B1 to B5, the provider shares with the laws P1, P4, P5 and P6, governance with the laws T1, G1 to G3 and G5, the machine `Word` with the BN254 fields Fr and Fp and their C oracle, G1, Poseidon2, the Schnorr signature check, the `Key` and `Sig` records, the BN254 pairing with the C builtin `pairCheckC`, the Groth16 verifier `g16Verify` with its C check and the Noir circuits, ChaCha20 on `Word` and the MPC output check `mpcCert`, the refusal codes of the plan with `langc check --json` and `langc fmt`, the T1 entries `swapT1`, `releaseT1` and `refundT1` in one Wasm module with the host form, the T1 entries `attestT1`, `quoteT1`, `mpcCertT1` and `govAmendT1` with the crypto helpers, `pairCheckT1` with the loop helpers, the host lists `G1s` and `G2s` and the `ENTRY_PARAMS` refusal, `g16VerifyT1` with the host list `G16Pubs`, the `vkFold` loop helper and helper-mask deduplication, and `govReplayT1` with the host wire lists `HoldingWire` and `LogWire`, `Verdict ReplaySummary` and bounded first-order replay).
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
| `AGENTS.md` | Notes for coding agents. |
| `SPEC.md`, `src/`, `test/` | The language and the kit. |

## Build and test

`make check` runs the gate.

## Tools

- `build/langc check --json PROG` prints one JSON line: the refusal code,
  a fix hint and the progress counts.
- `build/langc fmt [--check] PROG` prints the canonical text of a program.
  With `--check`, it tells you if the file is canonical.

`docs/host/README.md` section "CLI" gives the codes, the JSON keys and the
exit status.

## License

MIT OR Apache-2.0. See `LICENSE-MIT` and `LICENSE-APACHE`.
