# Demo

The demo is the offline replay of `docs/PLAN.md` section 8.5 (`Q-S21-6 (a)`).
One log (`test/pontoond/demo.log`) starts two domains with one AMM pool on
each, attests and settles two cross-pool deposits, refunds a third deposit
that misses its floor at its deadline, applies a t-of-n committee amendment
that raises both the pool fee and the threshold `t`, and settles a fourth
deposit under the new fee. A second log (`test/pontoond/demo-reused.log`)
reuses a nullifier and gives `reject reused`. `pontoond` replays each log on
the total zero-import Wasm module that `langc` builds from `domain/t1.lang`.

## Run it offline

The demo needs no network, no key and no external tool.

```sh
make demo
```

`make demo` runs these commands. It writes only below `build/demo/`.

```sh
mkdir -p build/demo
build/langc --kit build domain/t1.lang -o build/demo/t1.wasm
build/pontoond replay build/demo/t1.wasm test/pontoond/demo.log
build/pontoond replay --json build/demo/t1.wasm test/pontoond/demo.log
```

To see the reused-nullifier refusal (`reject reused`, exit 1), replay
`test/pontoond/demo-reused.log`:

```sh
build/pontoond replay build/demo/t1.wasm test/pontoond/demo-reused.log
```

## Trace walkthrough (`test/pontoond/demo.log`)

The log has 45 lines, 12 entries and 5 phases.

| Phase | Lines | Laws | What the log does |
|---|---|---|---|
| Genesis | 8-19 | P1, G3 | Sets 3 committee members, threshold `t = 2`, refund delay `3`, finality depth `5` on domains 1 and 2, fee `30` bps (`keep = 9970`, cap `1000000`), price `5`, and one pool `(1000, 1000, 1000)` on each domain. |
| Deposits 1 and 2 | 21-22, 24-27 | P1, P2, B1, B2, B4 | Attests two deposits of `100` at height `1` (nullifiers `101` and `102`, opposite directions, floor `80`). At height `2`, each crosses both pools in one `quote` entry and gets a `release` (`81` on domain 2 and `113` on domain 1). |
| Floor miss and refund | 23, 28 | B3, B5 | Attests deposit 3 (nullifier `103`, amount `100`, unreachable floor `150`, due height `4`) at height `1`. It stays unquoted and refunds `100` at its deadline height `4`. |
| Amendment | 30-41 | G1, G2, G3 | At height `5`, 2 of 3 committee members sign an amendment (`root = 9`, `height = 5`) raising pool fees from `30` bps (`keep = 9970`) to `50` bps (`keep = 9950`), raising threshold `t` from `2` to `3`, delay to `20`, and price to `7`. |
| Post-amendment move | 43-45 | P1, P2, B1, B2, G2 | At height `6`, attests deposit 4 (nullifier `104`, amount `300`, floor `190`). At height `7`, `quote` crosses both pools under `ssNext` with `keep = 9950` (`e = 298` and `233`, witnesses that fail under old `keep = 9970`), and releases `195` at height `8`. |

## Expected output

The first replay prints this line. It is field 4 of
`test/pontoond/expect.txt` line 14.

```text
accept at=5 pools=2 moves=0 nf=4 hold=1 pay=0 rel=4 pool_asset=2111 pool_credit=2000 pool_shares=2000 hold_shares=1000 pay_asset=0 pay_credit=0 rel_amount=489
```

The second replay prints one JSON line. It is byte-equal to
`test/pontoond/json/demo.json` line 1. These are its main fields:

| Field | Value |
|---|---|
| `schema` | `"pontoon-t5-replay-v1"` |
| `verdict` | `"accept"` |
| `pools.genesis` | 2 pools: domain 1 `(1000, 1000, 1000)` and domain 2 `(1000, 1000, 1000)` |
| `pools.final` | domain 1 `(1287, 781, 1000)` and domain 2 `(824, 1219, 1000)` |
| `pools.totals` | `pool_asset=2111`, `pool_credit=2000`, `pool_shares=2000`, `rel_amount=489` |
| `governance.ss_at` | `5` (`amendments: 1`) |
| `governance.cur` | `threshold=2`, `delay=3`, `batch_min=2`, `members=3`, `fee_bps=9970`, `prices=[5]` |
| `governance.next` | `threshold=3`, `delay=20`, `batch_min=2`, `members=3`, `fee_bps=9950`, `prices=[7]` |
| `laws` | `discharged=16`, `assumed=5`, `at_target=2`, `external=3`, `total=26` |
| `entries_total` | `12` (`entries_processed=12`, all 12 `verdicts` `"accept"`) |

`test/pontoond/demo-reused.log` exits `1` and prints `reject reused` (field
4 of `test/pontoond/expect.txt` line 15).

## Claim map (section 8.5 to JSON fields)

`test/gate.sh` compares `test/pontoond/json/demo.json` byte-for-byte against
`pontoond replay --json` and compares both `demo.log` and `demo-reused.log`
against `test/pontoond/expect.txt`.

| Law | Section 8.5 claim | Evidence in `test/pontoond/json/demo.json` |
|---|---|---|
| P1, P2, B1, B2 | Two domains, one pool on each; two deposits cross both pools in one entry each and release. | `pools.genesis` has domains 1 and 2; `verdicts[0..6]` accept both `attest`/`quote`/`release` moves; `pools.final` updates both pools (`1287/781` and `824/1219`). |
| B3, B5 | A third deposit misses its floor and refunds at its deadline. | `verdicts[2]` accepts `attest` at height 1 (floor `150`, delay `3`) and `verdicts[7]` accepts `refund` at deadline height `4`; `rel_amount` includes the `100` refund (`81 + 113 + 100 + 195 = 489`). |
| B4 | A reused nullifier gives `reject reused`. | `test/pontoond/demo-reused.log` replays the same genesis with nullifier `101` twice and exits `1` with `reject reused` (`test/pontoond/expect.txt` line 15). |
| G1, G2, G3 | A t-of-n amendment raises the fee and `t`; replay gives the same `Params` as the fold of `amend`. | `governance.ss_at` is `5`, `governance.amendments` is `1`, `governance.cur` keeps `threshold: 2` and `fee_bps: 9970`, `governance.next` holds `threshold: 3` and `fee_bps: 9950`, and `verdicts[9..11]` settle deposit 4 under `fee_bps: 9950`. |

## Signed batch replay

Use the module built above to check the public record.

```text
build/pontoond replay --json build/demo/t1.wasm test/pontoond/batch.log
```

The two deposits add 15 assets to the source pool. The independent
release rows pay 4 and 9. T1 verifies the signature threshold over the
same public data as `batchSettle`. Look for final asset balances of
1015 and 2987. Credit balances stay at 2000 and 4000. Shares stay at
100 and 200. The final counts show two nullifiers, two releases and
no pending moves. `parity` is `null` because the batch uses step replay.

## Limits and disclosures

The T1 demo (`test/pontoond/demo.log`) replays `attest`, `quote` and `release` as sequential plaintext entries. The separate `test/pontoond/batch.log` replays a signed batch in one T1 step. The `seal.wasm` checks still cover single moves.

`OI-42` remains open. T1 checks a threshold of committee signatures for each `amend` and `batch`. Plaintext `attest` and `release` entries have no per-entry certificate. Deposit 4 in `demo.log` uses the raised pool fee (`keep = 9950`). The report records `governance.next.threshold = 3`.

The demo is an offline replay of the T1 Wasm model on synthetic test keys. It
makes no network call and connects to no live chain. `docs/MILESTONES.md`
lists candidate work for later slices.
