# R2 Minimality and Role Map Table

This document records the R2 minimality check for all 32 base names in the 27 base rows of `design/DESIGN.md` section 3 (`src/front/plantab.c`) and the role check for all 13 roles of `design/DESIGN.md` section 2 (`Q-S0-3 (a)`, `Q-S21-1 (a)` to `Q-S21-5 (a)`).

The offline C99 verifier `build/mintool --check docs/R2-MINIMALITY.md` links `src/front/plantab.c` read-only and verifies Table A and Table B against the rules below.

## Rules

- **Corpus (`Q-S21-1 (a)`):** Permitted witness files are `examples/*.lang`, `examples/skill/*.lang`, and `test/eval/*.lang` (no `..`, no leading `/`, no nested subdirectories outside `examples/skill/`). For `Word` only, a prelude use in `domain/domain.lang` also counts (`docs/PLAN.md` section 4); declarations in `domain/domain.lang` never count for any other name.
- **Table A, base names (`Q-S21-2 (a)`):** The 32 rows must match the compiled-in base names extracted from `src/front/plantab.c` (`plan_base_at`) in exact order (taking the leading identifier of each backticked type in the Type column, so `Sealed A` yields `Sealed`, `Verdict A` yields `Verdict`, and the `Attested` constructor in the `Move` Meaning column is excluded). Each non-waived row cites `FILE:DEF` in the corpus, and the signature or body of `def DEF` in `FILE` (after stripping `--` comments and excluding `DEF` itself) must contain a direct identifier token equal to the row name.
- **Wide ops (`Q-S21-4 (a)`):** For `Wide` (row 4, a kit type under `Q-S5-6 (a)`), a direct token use of a `Wide` operation (`wideOf`, `wideMul`, `wideAdd`, `wideEq`, `wideLe`, `wideNarrow`, `wdAdd`, `wdEq`, `wdLe`, `amWide`, `amMul`, `amNarrow`, `shWide`, `shMul`) in the corpus witness def counts as a use of `Wide`.
- **Waiver guard (`Q-S21-3 (a)`, closed in S23 under `Q-S23-1 (a)`):** Zero waivers are permitted. Row 20 (`Batch`) is witnessed by `examples/batch.lang:batchPass` (`OI-41` closed in S23). Any row carrying `WAIVED` fails verification.
- **Table B, design section 2 roles (`Q-S21-2 (a)`):** The 13 rows must match the left cells of `design/DESIGN.md` section 2 (between `## 2.` and `## 3.`) in exact order. Each entry in `Name` is paired with a `Kind` (`base`, `op`, `target`, or `external`): `base` must be one of the 32 compiled-in base names; `op` must be a `def`, `law def`, or `family` declared in `domain/domain.lang`; `target` must be `T2`, `T3`, or `T4`; `external` must be `pontoond` and is allowed only on the `Relayer` row. Path composition maps to base type `Log` and domain op `govReplay` (design section 4 `replay`).

## Table A

| # | Name | Witness |
|---:|---|---|
| 1 | `Domain` | `examples/base.lang:dmSame` |
| 2 | `Token` | `examples/base.lang:tkSame` |
| 3 | `Amount` | `examples/base.lang:amCheck` |
| 4 | `Wide` | `examples/wide-kit.lang:wideMulNarrow` |
| 5 | `Shares` | `examples/base.lang:shCheck` |
| 6 | `Height` | `examples/base.lang:htCheck` |
| 7 | `Nullifier` | `examples/base.lang:nfSame` |
| 8 | `Key` | `examples/base.lang:keyPass` |
| 9 | `Sig` | `examples/base.lang:sigPass` |
| 10 | `Hash` | `examples/base.lang:hashPass` |
| 11 | `Commitment` | `examples/base.lang:commitmentPass` |
| 12 | `Root` | `examples/base.lang:rootPass` |
| 13 | `Pool` | `examples/bridge.lang:legs` |
| 14 | `Swap` | `examples/bridge.lang:legs` |
| 15 | `Liquidity` | `examples/liq.lang:mint` |
| 16 | `Quote` | `examples/bridge.lang:srcLeg` |
| 17 | `Attestation` | `examples/bridge.lang:deposit` |
| 18 | `Release` | `examples/bridge.lang:paid` |
| 19 | `Move` | `examples/bridge.lang:deposit` |
| 20 | `Batch` | `examples/batch.lang:batchPass` |
| 21 | `MoveEnd` | `examples/bridge.lang:pay` |
| 22 | `Outcome` | `examples/oneuse.lang:outcomeSet` |
| 23 | `Sealed` | `examples/base.lang:sealAmount` |
| 24 | `Statement` | `examples/govlog.lang:stmtPass` |
| 25 | `Certificate` | `examples/skill/g5-gov.lang:gCert` |
| 26 | `Verdict` | `examples/bridge.lang:deposit` |
| 27 | `Params` | `examples/skill/g5-gov.lang:gPar` |
| 28 | `Amendment` | `examples/skill/g5-gov.lang:gAm` |
| 29 | `Ballot` | `examples/govlog.lang:ballotPass` |
| 30 | `Log` | `examples/govlog.lang:logJoin` |
| 31 | `State` | `examples/history-bind.lang:bump` |
| 32 | `Word` | `examples/crypto.lang:wadd` |

## Table B

| # | Role | Name | Kind |
|---:|---|---|---|
| 1 | Pool contract on a chain | `Pool` | base |
| 2 | Chain A and chain B | `Domain` | base |
| 3 | Assets on each chain | `Token` | base |
| 4 | `Pool k` reserves `x`, `y` | `Pool` | base |
| 5 | Bridge deposit event | `Attestation` | base |
| 6 | Bridge payout | `Release` | base |
| 7 | The single path of `bridge` | `Quote`, `quote` | base, op |
| 8 | Relayer | `pontoond` | external |
| 9 | `zkProof` path | `T2` | target |
| 10 | `fheHom` higher path | `T3` | target |
| 11 | `mpcCube` | `T4` | target |
| 12 | Truncation of the private path | `Batch` | base |
| 13 | Path composition | `Log`, `govReplay` | base, op |
