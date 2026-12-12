# pontoon-lang plan

pontoon-lang is a Cubical TT language for one job: an off-chain liquidity
bridge with AMM pools, under an off-chain threshold authority that amends
itself. Deposits enter as attestations from foreign ledgers. A move
crosses two pools. A t-of-n committee certifies the public result of
a batch. It contains the asset net flow, one outcome per deposit and
a separate sorted list of recipient commitments and amounts. The
private path keeps the reserves and the quote sealed. The rule in
force judges each t-of-n amendment. The checker proves the law facts. A host
replays the log and checks the certificates. No program can have a runtime
error.

The design is `design/DESIGN.md`: the role map, the base types, the
operations, the governance layer, the laws, the four C programs and the
request, verbatim. The pool and bridge design is
`design/pool-bridge-design.md`. This file gives the readings of the
request, the route, the slices and the open questions. "design sec N" is
section N of `design/DESIGN.md`. A reading that is not ruled stays a
recommendation.

**S24 DONE** (2026-12-11)

The guest seals a separate recipient, removes the quoted output from
public outcomes and certifies the sorted releases. T1 replays signed
batches under the governed minimum. See sections 1.27, 12 and 13.
OI-43 and OI-44 are CLOSED. OI-42 remains OPEN.

S23 DONE (2026-12-11, plan reopened by Q-S23-1 (a); Q-S23-1 to Q-S23-9 (a)): declare `family Batch`, add `Params.pmBatch` with floor 2 (`pmBatchFloor`) and `Amendment.adBatch`, replace single-move `sealSettle` with `batchSettle` (OI-41 CLOSED), remove the R2 waiver (32 of 32, 0 waived), record OI-43 (pairing leak, S24) and OI-44 (T1 batch-settlement record). Prior close record: S22 DONE (2026-12-10, plan closed; Q-S22-0 to Q-S22-6 (a)): records-only close across docs/PLAN.md, README.md, and AGENTS.md; all slices S0 to S21 DONE, S22 Close DONE, 619 of 622 tracked files frozen byte-equal to b440f5b, S21 close gate and 10/10 mutants reused plus S22 offline close verifier PASS; no repository plan work remains (outward publishing and operations belong to the USER). S21 DONE (2026-12-09): final README and AGENTS.md, offline demo, candidate milestones, and R2 minimality and role gate (`docs/R2-MINIMALITY.md`, `test/mintool.c`, `examples/govlog.lang`, `examples/wide-kit.lang`, `test/pontoond/demo.log`, `test/pontoond/demo-reused.log`, `test/pontoond/json/demo.json`, `docs/DEMO.md`, `docs/MILESTONES.md`, `README.md`, `AGENTS.md`, `llms.txt`, `test/metatool.c`, `Makefile`, `test/gate.sh`, `test/review.sh`; Q-S21-0 to Q-S21-11 (a), base `ceae65d`, OI-19 CLOSED, OI-41 OPEN, OI-42 OPEN). `build/mintool` verifies 31 of 32 base names (`Batch` waived OI-41) and 13 of 13 design section 2 roles (`r2 minimality: 31 of 32 (1 waived: OI-41); roles: 13 of 13`); `make demo` replays section 8.5 offline; `llms.txt` links `AGENTS.md` (dropped from `LLMS_DRAFTS`); 0 edits under `src/`, `domain/`, `skills/`, or `design/`. Next: S22 (Close). Prior: S20 DONE (2026-12-09): token comparison against Python and Rust (`test/eval/{pool,liq}.lang`, `test/baseline/{pool,liq}.py`, `test/baseline/rust/src/bin/{pool,liq}.rs`, `test/tokcount.c`, `docs/TOKEN-BASELINE.md`, Q-S0-39 (a), Q-S20-0 to Q-S20-4 (a), base `a65040f`, OI-40 OPEN). 6 files, 42 rows; offline `ceil(bytes / 4)` estimate 2.15x Python (3,682 over 1,711) and 2.57x Rust (4,401 over 1,711); `make check-baseline` `token outputs: 4 of 4`; `make check` offline (`token report hashes: 6 of 6`, `token estimate: passed`); 10 of 10 `make -B` mutants KILLED. Next: S21 (README and AGENTS final, the demo, candidate milestones, the R2 gate row). Prior: S16b DONE (2026-12-07): the Agent Skill and its driver (`skills/pontoon-lang/SKILL.md`, `examples/skill/`, `test/skilltool.c`, `test/skill/`, Q-S16-5 (a), Q-S16-6 (a), base `0e85fa9`, OI-39 OPEN). `skills/pontoon-lang/SKILL.md` (581 lines) has 5 graded examples G1 to G5 (`examples/skill/g1-base.lang`, `g2-pool.lang`, `g3-fix.lang`, `g4-bridge.lang`, `g5-gov.lang`; `examples/skill/kit.txt` names the examples that `check` with `--kit`) and 23 command rows, each with a text block and an exit sentence. The C99 driver `build/skilltool [PATH N]` (`test/skilltool.c`, 225 lines, a test tool, never linked into `langc` or `pontoond`) compares each program block with its file byte for byte, runs each command row, and compares the output with the text block and the exit code with the sentence (exit 0/1/2). The 3 negative fixtures (`test/skill/bad-exit.md`, `changed-output.md`, `bad-command.md`) and the count row N = 4 give exit 1 with the correct `FAIL` lines. The gate adds `skill checks: 5 of 5`, `skill quotes: 5 of 5`, `skill outputs: 23 of 23` and `skill negatives: 4 of 4`. 12 of 13 `make -B` mutant rows are KILLED; M7 (the last byte of an example file) is LIVE and is OI-39. `t1.wasm`, `wrk.wasm`, `seal.wasm`, the 10 `test/t3/*` goldens and `domain_law_defs` (69) stay unchanged, and S16b makes zero edits in `src/`. OI-39 is OPEN; S17 is NEXT. S16a DONE (2026-12-07): the MCP server and the CLI reference verbs (`src/jsonin.{h,c}`, `src/front/plantab.{h,c}`, `src/front/codes.c`, `src/mcp.{h,c}`, `docs/MCP.md`, Q-S16-1 (a) to Q-S16-4 (a), Q-S16-6 (a), base `601180a`, OI-38 OPEN). `langc [--kit] mcp` is a local stdio JSON-RPC 2.0 server on MCP `2025-11-25` with 11 tools (`path` xor inline `source`); `langc explain`, `langc base` and `langc law` read the 71-row `src/front/codes.c` and the 53-row `src/front/plantab.c` (27 base + 26 laws synced with `src/front/json.c`). The C99 harness `build/mcptool` runs 12 transcript rows; the gate adds 11 count rows and `test/review.sh` adds 4 isolation guards. `t1.wasm`, `wrk.wasm`, `seal.wasm`, the 10 `test/t3/*` goldens and `domain_law_defs` (69) stay unchanged. S14b2 DONE (2026-12-07): sealed reserves part 2, the sealed-settlement host entries and the native member worker (`domain/seal.lang`, `src/front/t3.{h,c}`, `test/sealworker.c`, Q-S14b2-1 (a) to Q-S14b2-4 (a), base `f9aeaf0`, law C4 stays ASSUMED, OI-37 OPEN). `domain/seal.lang` lowers to `build/seal.wasm` (9,336,579 B, sha256 `8f6ef397d4f28edd263b373cf5398c8f130dd91ab5445b76d0a34bd3dbf8c943`) with 8 entries and 0 exported helpers: `sealShareW`, `sealCombineW`, `sealPolyW`, `sealPackW`, `sealFlowW`, `sealMsgW`, `sealSigW` and `sealCertW`. `src/front/t3.{h,c}` add the `T3NodeOp` enum and 7 read-only DAG accessors (`t3_dag_node_count`, `t3_dag_node_op`, `t3_dag_node_a`, `t3_dag_node_b`, `t3_dag_node_imm`, `t3_dag_mask_inputs`, `t3_dag_mask_outputs`); the 10 `test/t3/*` goldens stay byte-identical. The native C99 member worker `build/sealworker` (`test/sealworker.c`, modes `eval`, `gen-batch` and `plan`; never linked into `pontoond` or `langc`) walks the full `mask` DAG (432 nodes, 144 real PBS) and an 8-block `mux64` sample (24 real PBS) with 128-bit TFHE keys, verifies and combines 5x32 threshold partials, and writes the plans of the live `pontoond member` settlement runs. `test/gate.sh` adds 4 blocks: `seal wasm` (8/8 checks), `seal pontoond parity` (134 rows), `seal member` (live n = 5 and n = 3 runs, 5 `sealCertW` replay rows, 4 cheat rows, 12 CLI errors) and `sealworker eval`. `test/review.sh` fails when `sealworker` is named in or linked into `pontoond`, or when `sealworker`, crypto or TFHE code is linked into `langc`. `t1.wasm` and `wrk.wasm` stay byte-identical, `domain_law_defs` stays 69, and S14b2 makes zero edits in `src/pontoond/`. 14/14 `make -B` mutants are KILLED. S16 is NEXT. S14b DONE (2026-12-06): sealed reserves, masked threshold decryption, sealed move state and sealed settlement (`src/front/t3.{h,c}`, `domain/domain.lang`, `test/t3tool.c`, Q-S0-14 (b), Q-S1-7 (a) to Q-S1-10 (a), Q-S14b-1 (a) to Q-S14b-3 (a), OI-15/OI-17/OI-18 CLOSED, OI-16 stays OPEN) ship 3 new Radix-4 `MESSAGE_2_CARRY_2` T3 circuits under static depth bound 40 (headroom 4): `swap-seal` (depth 35, 13967 PBS, 34071 nodes, dag_hash `7b06f7fc16887a71`), `swap-floor-seal` (depth 36, 14031 PBS, 34294 nodes, dag_hash `d073afe455bad5c9`, both updating the in-side reserve with full input `s1 = x + dx` per law P3 and keeping old reserves via `mux64` on reject per Q-S1-8 (a)), and `mask` (depth 7, 144 PBS, 432 nodes, dag_hash `976eb0bceab17ac4`, `add64 c r` mod 2^64, `bps`-independent) with 6 new goldens in `test/t3/` while keeping `test/t3/{swap,swap-floor}.{t3,json}` byte-identical. `domain/domain.lang` adds `amAddMod`, `amSubMod`, `Masked`, `maskDec`, `unmask` and `law def maskDecOk` immediately after `mpcCert` (Q-S15-2 (a) pin; `domain_law_defs` 68 -> 69 in 9 T5 JSON goldens; buckets stay 16/5/2/3 = 26) plus `SealPool`, `SealMove` (with type-level OI-17 proof field `slmDueOk : slmAt < slmDue` and `sealDueNoRefund`), `SealOutcome` (no `Reason`), `AssetFlow`, `SealSettle`, `dgSealSettle` (tag 16), `dgSealOutput` (tag 17), and `sealSettle` (verifying the committee certificate over the attestation, settlement height and output digest, then checking that digest against the opened outcome and release amount while keeping `slpCredit` sealed) with plain `Path` laws (`sealSel0`, `sealSel1`, `sealPoolRej`, `sealMoveRej`, `sealSettleCert`, `sealSettleSrc`, `sealSettleDst`). `t1.wasm` (22,837,464 B, sha1 `391306b4925e59323645fc420a3ef27d83aa8d1d`) and `wrk.wasm` (10,591,144 B, sha1 `58c2d0ba5a18537791e813b011e59767b5fdac62`) stay byte-identical; `pontoond` stays zero-crypto and `getentropy`-only. `build/t3tool` checks 22 swap parity vectors across 4 circuits, 10 `mask` vectors, 57 real 128-bit CGGI TFHE PBS (including `mux64` select and 8-bit wraparound `mask` Sklansky add), and (n=5, t=2) Shamir LWE shares (20 ok / 10 refused) verifying law C1 `unmask (maskDec c r) == open c`; `test/gate.sh` prints `t3 export: 5 circuits, 5 json, 5 kit, 30 refusals` and `s14b seal: maskDec 5/5, oi17 4/4, settle 8/8, guest-open 1/1 refused (checks 2/2)`; `test/review.sh` guards `open` callers and guest `REFUSE_OPEN`; 14/14 `make -B` mutants are KILLED. S15c DONE (2026-12-05): `pontoond` member mode (`src/pontoond/member.{h,c}`, Q-S1-3 (a), Q-S1-4 (a), Q-S15c-1 (a) to Q-S15c-3 (a), OI-33 CLOSED, OI-15 stays OPEN) ships TCP mesh (`I` dials `J < I`, accepts `J > I`, bidirectional HELLO), big-endian length-prefixed framing (16 MiB cap, `HELLO`/`DATA`/`ABORT`/`DONE`, `SO_RCVTIMEO`/`SO_SNDTIMEO`, `ABORT` to all live peers before exit 1, `DONE` barrier on `halt`), always-on 32-byte OS `getentropy` seed (`seed 0..7` passed only into module calls, never expanded, hashed or printed by `pontoond`), `--trace FILE` raw frame capture, and a protocol-agnostic 12-opcode plan VM (`set`, `copy`, `xor`, `idx2`, `pick`, `call`, `check`, `eq`, `send`, `recv`, `out`, `halt`) calling loaded Wasm entries in-process with zero crypto code and zero host imports. `domain/wrk.lang` adds `seedWordsW` (`sdExpand` stream tag 1, 19 host-form entries; `wrk.wasm` 10,591,144 bytes, sha1 `58c2d0ba5a18537791e813b011e59767b5fdac62`, 29 funcs, 20 exports, 1284 pages, deterministic, `wasm-validate`/`notraptool`/`pontoond check` pass); `t1.wasm` (`22837464` bytes, sha1 `391306b4925e59323645fc420a3ef27d83aa8d1d`) and all 24 T5 JSON goldens stay unchanged. `build/wrktool plan` emits full Stage A R1..R7 plans over Stage B `F_pre` shares; `build/memberrun` drives live multi-process loopback TCP runs in `test/gate.sh` (`fa1` `n=2` and `n=3` 8/8, `tally` `n=3` 2/2, cheating peer `ABORT` 3/3 including R5 pairwise garbler echo check, 7 transport/framing fault refusals, 3-party non-repeat trace diff, `--peer` CLI mode, VM overlap/inbox checks, 8 exit-2 checks) and `test/review.sh` adds the `src/pontoond` RNG ban (`getentropy` only). S15b DONE (2026-12-04): T4 part 2 WRK authenticated garbling party program (Q-S0-24 (a), Q-S0-25 (b), Q-S1-2 (a), Q-S1-4 (a), law M1, Q-S15b-1 (a) to Q-S15b-4 (a), OI-36 CLOSED) ships as a separate Wasm module `domain/wrk.lang` (`build/langc --kit build domain/wrk.lang -o OUT`, 18 host-form entries, 10,552,995 bytes, sha1 `79146acf8959de4d1985c7646e16af965a212e3a`, 28 funcs, 19 exports, 1284 pages, `wasm-validate` and 0 trap paths via `notraptool`, deterministic bytes) with non-law WRK families/defs and OI-36 `mpcCertAll` appended at the end of `domain/domain.lang` (guarded in guest mode with `REFUSE_WORD` in `src/front/check.c`, 75 WRK names, 5 `test/check/wrk-*.lang` rows) and standalone zero-crypto C99 differential oracle `build/wrktool` (`test/wrktool.c`, never linked into `pontoond`). `t1.wasm` (`22837464` bytes, sha1 `391306b4925e59323645fc420a3ef27d83aa8d1d`, pinned by SHA-256 in `test/gate.sh`) and all 24 T5 JSON goldens (`domain_law_defs = 68`, buckets 16/5/2/3) stay byte-for-byte unchanged. Every entry fits within `ENTRY_PARAMS_MAX` (64) and `IR_OUT_WORDS_MAX` (24) for `pontoond call wrk.wasm -` batch execution with zero `langc`/`pontoond` cap raises and zero crypto in `pontoond`: Karatsuba `gfMul128` mod `x^128 + x^7 + x^2 + x + 1` (12,457 steps), ChaCha20 `ccBlockOf` garble/eval/sponge-hash, pairwise MAC checks, KOS15/LaAND steps, BN254 G1 `ptMulC` Chou-Orlandi base OT (per-OT entries amortized once per epoch, binding `p1Y` parity and validating canonical scalars/non-infinity points), and OI-36 dual-mode `mpcCertAll` (n-of-n distinct-member unanimity with `n >= tMin` and canonical `feLt o (modM frMod)`, keeping t-of-n `mpcCert` unchanged). `test/gate.sh` adds `wrk oracle: selftest ok, stageA 42/42 (14 cheat), stageB 31/31 (8 cheat)`, `wrk pontoond parity: 67417 rows, 0 mismatches` (`fa1` 8/8 `n=2,3,4,5`, full `tally` `n=3,5`, 64 sampled `quote` AND gates `n=3,5` = 1,920 rows, primitives, range/zeroing/cheating rejects, 10 real Schnorr `mpcCertAllW` rows), and `wrk baseot: 4/4 BN254 Chou-Orlandi OTs ok, 1/1 half-A distinct, 7/7 bad inputs refused`; `test/review.sh` extends the `pontoond` zero-crypto guard; 7 of 7 `make -B` mutants are KILLED. OI-36 is CLOSED; OI-15 stays open. S15c (`pontoond` member mode TCP links and OS seed) is next. S15 DONE (2026-12-04): T4 Bristol Fashion Boolean circuits for WRK authenticated garbling (Q-S0-24 (a), Q-S1-7 (a), Q-S0-20 (a), Q-S15-1 (a) to Q-S15-3 (a)) ship on `build/langc [--kit] t4 [-o DIR] NAME PROG` (`src/front/t4.{h,c}`, `src/front/codes.c`, `src/main.c`, `Makefile`) and `build/t4tool` (`test/t4tool.c`; zero crypto, never linked into `pontoond`) with `domain/domain.lang`, `t1.wasm` (22837464 bytes, sha1 `391306b4925e59323645fc420a3ef27d83aa8d1d`), and all 24 T5 JSON goldens unchanged. `langc t4` validates checked Core terms (`bps`, `PoolRule.prOk`, `swap`, `quote`, `tMin`, `Members` bound 16, `Ballot`, `Params.pmFloor`, `htLe`) by FNV-1a structural fingerprints without invoking the evaluator (refusing drift with exit 1 `T4_DRIFT`), lowers `quote` (2-leg joint quote + credit link B2 + slippage floor `qtT9`, 64/128-bit non-restoring division: 30,788 AND / 88,927 XOR / 2,431 INV / 122,146 gates / 122,786 wires / AND-depth 9,799 / 3,156,123 B), `quote-leg` (single-leg swap witness: 15,489 AND / 44,594 XOR / 1,183 INV / 61,266 gates / 61,587 wires / AND-depth 4,930 / 1,534,453 B), and `tally` (M=16 64-bit weighted amendment tally with `t >= tMin` and exact 68-bit sum: 2,128 AND / 4,220 XOR / 209 INV / 6,557 gates / 7,661 wires / AND-depth 72 / 147,605 B) into pure `{AND, XOR, INV}` LSB-first COSIC Bristol Fashion, and writes `NAME.bristol` on stdout or writes `DIR/NAME.bristol` and `DIR/NAME.json` (`pontoon-t4-bristol-v1`) under `-o DIR` using serialized writers and atomic per-file replacement. Compact goldens in `test/t4/` (`{quote,quote-leg,tally}.json`, `sha256.txt`, `fa1.bristol`) pin every emitted byte. `test/gate.sh` adds `t4 bristol: fa1 8/8, format refusals 6/6, quote-leg 120/120, quote 72/72, tally 120/120` and `t4 export: 3 circuits, 3 json, 3 sha256, 3 kit, 4 eval, 16 refusals` (including end-to-end `langc --kit eval domain/t1.lang` `swapT1`/`quoteT1` agreement and perturbation rejects), `test/review.sh` bans Bristol/WRK/T4 in `pontoond`, `build/fronttool` adds T4 IO-preserve/drift rows, and 14 of 14 `make -B` mutants are KILLED. OI-18 is pinned and deferred to S14b (Q-S15-2 (a)); OI-15 stays open. S15b (WRK party program) is next. S14 DONE (2026-12-03): T3 TFHE circuit export, static depth/noise checking, and threshold decryption-share verification (Q-S0-23 (a), Q-S1-1 (a), Q-S1-6 (a), Q-S1-10 (a), Q-S14-1 (a) to Q-S14-3 (a)) ship on `build/langc [--kit] t3 [-o DIR] [--depth-bound N] NAME PROG` (`src/front/t3.{h,c}`, `src/front/codes.c`, `src/main.c`, `Makefile`) and `build/t3tool` (`src/crypto/tfhe.{h,c}`, `test/t3tool.c`; never linked into `langc` or `pontoond`) with `t1.wasm` unchanged (22837464 bytes, sha1 `391306b4925e59323645fc420a3ef27d83aa8d1d`). `langc t3` validates checked Core terms of `bps`, `PoolRule.prOk`, `swCapT`..`swProdHiT`, `swT1`..`swT6`, `swap`, `swTail2`..`swTail6`, and (for `swap-floor`) `qtT9`/`qtLast`/`belowFloor` without running the evaluator (refusing drift with exit 1 `T3_DRIFT`), lowers to the Radix-4 `MESSAGE_2_CARRY_2` block DAG (`V1_4_PARAM_MESSAGE_2_CARRY_2_KS_PBS_TUNIFORM_2M128`, 5:2 Dadda multiply, Sklansky parallel-prefix add, binary-tree compare, 5-way AND) with static `max_val < 16`, `max_noise <= 5`, and `pbs_depth <= min(N, 40)` checks (refusing violations with exit 1 `REFUSE_DEPTH`), and writes `NAME.t3` on stdout or writes `DIR/NAME.t3` and `DIR/NAME.json` under `-o DIR` (`swap`: 13583 PBS, depth 33; `swap-floor`: 13647 PBS, depth 34; OI-14 CLOSED at 40). `t2 share` / `shStubT` stays unchanged until S14b (OI-6/OI-18); `build/t3tool` checks 22 64/128-bit swap parity vectors across both circuits, 39 real 128-bit TFHE PBS (5:2 max-noise=5, 5-way AND, CMP/MERGE/LE/LT, NOT_BIT negacyclic tail, 4x4->8 multiply 15*15=225), and (n=5, t=2) Shamir LWE threshold decryption shares over BN254 `Fr` (10/10 3-of-5 subsets, 5-of-5, signed flood noise, 7 refusals). `test/gate.sh` adds `t3 export: 2 circuits, 2 json, 2 kit, 18 refusals`, `test/review.sh` extends the `pontoond` zero-crypto guard to ban TFHE symbols/links, `build/fronttool` adds T3 IO-preserve/depth/drift rows, and 14 of 14 `make -B` mutants are KILLED. OI-15 stays open with measured swap timing data. S15 (T4 Bristol circuits) is next. S13 DONE (2026-12-03): T2 Noir relation export (Q-S0-15 (a), Q-S0-22 (a), Q-S1-1 (a), Q-S13-1 (a) to Q-S13-4 (a)) ships on `build/langc [--kit] t2 [-o DIR] NAME PROG` (`src/front/t2.{h,c}`, `src/front/codes.c`, `src/main.c`, `Makefile`) for all 6 relations (`swap`, `attest`, `quote`, `relref`, `elig`, `share`) over clear witnesses (OI-20 deferred to S14b) with `t1.wasm` unchanged (22837464 bytes, sha1 `391306b4925e59323645fc420a3ef27d83aa8d1d`). The exporter checks `PROG` as a standalone domain file, walks the checked Core term of `dgSwap`..`dgShare` without running the evaluator (OI-31), extracts `TAG_DIG`, `N` (handling the odd-count `feZero` pad), wrapper kinds, and full parameter and projection paths, cross-checks them against the relation tables (refusing mismatches with exit 1 `T2_DRIFT`), reads domain globals (`B` from `bps`, `TAG_LEAF`/`TAG_NODE`/`TAG_*` from `nfLeaf`/`nfNode`/`mkNode`/`bl*`, attest `DEPTH` 4 from `nfRoot4`), and writes `main.nr` on stdout or `DIR/main.nr` plus `DIR/Nargo.toml` under `-o DIR` (exit 0 ok, 1 refused/drift, 2 usage/IO). `test/gate.sh` checks all 6 circuits structurally against `test/noir/t2/*/main.nr` via `test/noir/t2-strip.pl`, byte-compares all 6 `Nargo.toml` files, verifies `--kit` parity and 10 usage/IO/refusal/drift rows (`t2 export: 6 circuits, 6 toml, 6 kit, 10 refusals`); no `nargo` or `snarkjs` runs in the gate. OI-28 closes as a stated nonzero-nullifier precondition with 2 eval rows (`test/eval/t2-oi.lang`); OI-29 narrows with 3 `nfRoot4` capacity rows (`test/eval/t2-cap16.lang`, cap 15 stated); OI-30 narrows with 11 `atT2`/`atT2x` agreement rows (`test/eval/t2-oi.lang`, `evals: 330 checked`). 13 of 13 `make -B` mutants are KILLED. OI-15 stays open. S14 (T3 TFHE circuit) is next. S12 DONE (2026-12-03): T5 JSON report (Q-S0-40 (a), Q-S12-1 (a) to Q-S12-4 (a)) ships on both `build/langc [--kit] report PROG` (`src/front/json.{h,c}`, `src/main.c`) and `build/pontoond replay --json [--step] MODULE.wasm LOG.txt` (`src/pontoond/{replay.h,replay.c,main.c}`) with zero third-party JSON libraries, zero crypto code or host imports in `pontoond`, and `domain/t1.lang` unchanged (`t1.wasm` stays 22837464 bytes, sha1 `391306b4925e59323645fc420a3ef27d83aa8d1d`). `langc report` emits single-line fixed-key JSON (`pontoon-t5-static-v1`) with check diagnostics, progress, the 4 Q-S0-40 law buckets (16 discharged, 5 assumed, 2 at_target, 3 external, total 26, plus live `domain_law_defs` 68 counted from checked `Machine`), live domain constants (`bps` 10000, `t_min` 2) and `LIST_BOUNDS`, pool/governance program def counts, and exported entries. `pontoond replay --json` emits single-line fixed-key JSON (`pontoon-t5-replay-v1`) with genesis and canonically sorted final pools, totals, governance `cur`/`next` params, `ss_at`, `amendments`, counts, the 4 Q-S0-40 law buckets, and per-entry verdicts (`index`, `height`, `kind`, `epoch`, `verdict`, `reason`), with atomic `amend` rollback on failed closes and direct `govReplayT1` parity verification on non-amend logs of at most 16 entries, pools and holdings unless `--step` is passed. The gate adds `report lines: 13 checked`, `report examples: 37 checked`, `pontoond replay: 13 logs, 19 runs` (adding `genesis-reject.log`) and `pontoond report: 14 golden, 5 error`, plus 5 C report regressions in `test/pontoond/host.c`; 18 of 18 mutants are KILLED. OI-15 stays open. S13 (T2 relation export) is next. S11 DONE (2026-12-03): `build/pontoond` (`src/pontoond/` with `wasm_interp.{h,c}`, `replay.{h,c}` and `main.c`) runs compiled Wasm modules on its own C99 interpreter and replays ASCII genesis and log files (Q-S0-27 (a), Q-S0-25 (b), Q-S1-1 (a), Q-S10-2 (a), Q-S11-1 (a) to Q-S11-4 (a)). `pontoond` has zero crypto code and zero crypto host imports (Section 2 Import is refused; `test/review.sh` enforces zero crypto refs, link inputs, `nm` symbols and `default:` switch arms). It implements the exact 37-opcode subset of `src/wasmop.h` with lazy pre-decoded bytecode, static validation, aligned u64 linear memory, and default caps (50B steps with `--limit N`, 256 call depth, 65536 value stack, 262144 locals, 4096 control depth, 16384 pages = 1 GiB). `pontoond replay` uses `govReplayT1` directly for non-amend logs of at most 16 entries, pools and holdings, and hybrid step-by-step T1 dispatch (`attestT1`, `quoteT1`, `releaseT1`, `refundT1`, `govAmendT1`, 1-entry `govReplayT1` for `add`/`remove`) across `amend` boundaries under law G2 with `domain/t1.lang` unchanged (`t1.wasm` stays 22837464 bytes). External callers supply quote witnesses (OI-13 closed for pre-S14b). OI-15 data (OI-15 stays open): TinyCC `pontoond` runs all 143 `t1-rows.txt` rows in 403.86 s at 133.9 MiB RSS (12.0x lower than `node` 1605.9 MiB; `govReplayT1` 62 rows in 0.13 s / 62.8 MiB, `pairCheckT1` max 1.34B steps, `g16VerifyT1` valid 4-pair proof 8.72B steps in 68.1-71.9 s / 102.2 MiB, `mpcCertT1` / `govAmendT1` 422M steps), all 55 `hostlist` rows in 0.01 s / 2.64 MiB and all 4010 differential cases in 1.13 s / 2.66 MiB with 0 mismatches and 0 traps. The gate adds `pontoond` parity on all 4210 cases, 2 valid and 6 bad module/trap checks, 12 replay logs (17 runs) and a 22-case `wasmtime` 48.0.1 oracle on small scalar modules only (never `t1.wasm`); 19 of 19 mutants are KILLED. S12 (T5 JSON report) is next. S10c DONE (2026-12-02): `langc build` lowers `govReplayT1` of `domain/t1.lang` to the T1 module (Q-S10-3 (a), Q-S10c-1 (a) to Q-S10c-4 (a)). `domain/domain.lang` adds the host wire lists `HoldingWire` (19 words, flat so `Key` is at depth 1 and `Fe` stays at depth 3 within `HOST_NEST_DEPTH` 3) and `LogWire` (29 words, 6 non-amend `Entry` kinds: `enAttest`, `enQuote`, `enRelease`, `enRefund`, `enAdd`, `enRemove`; `enAmend` stays in `govAmendT1`; tag 6 or above and bad `Side` reject `badWitness`) and `ReplaySummary` (14 fields; `Verdict ReplaySummary` uses 15 out words within `ENTRY_OUT_WORDS_MAX` 24; u64 overflow in any summary total rejects `overCap`). `LIST_BOUNDS` (`src/front/check.c`) adds an explicit `host` flag with `Pools`, `HoldingWire` and `LogWire` at bound 16 (`host = 1`) and the non-host fold bounds `Holdings` 32, `Moves` 16, `Payouts` 16 and `Releases` 16 (`host = 0`). First-order `lwRev` and `elim_walk` preserve forward replay order with no cap raise (`SEAL_MAX` stays 16 of 16, `HELPERS_MAX` 23 of 64). The T1 module is 22837464 bytes (+116835 bytes vs S10b2b, 34 functions, 1305 memory pages = 81.56 MiB, `govReplayT1` 4054 Wasm locals, 116794 B body, 408905 heap words plus 66424 B host region = 51 pages; OI-15 data; OI-15 stays open). The gate has 8 ir refusals, 98 diff and 45 golden t1 rows, 55 hostlist rows and 621 C oracle rows; 18 of 18 mutants are KILLED. S11 (`pontoond`) is next. S10b2b DONE (2026-12-02): `langc build` lowers `g16VerifyT1` of `domain/t1.lang` to the T1 module (Q-S10b2-3 (a), Q-S10b2b-1 (a)). `G16Pubs` is a host list with bound 16 (`LIST_BOUNDS`, 8 words for each `Fe`). `g16VerifyT1` takes proof `[A, C]` in `G1s`, `[B]` in `G2s`, publics in `G16Pubs` and the closed swap vk from `test/crypto/t2.lang`, checks list counts and canonical bounds (`< p`, `< r`) and returns `Amount` 1 (yes) or 0 (no). `vkFold` walks `G16Pubs` with `VkAcc` in `LOOP_DEFS` (`ptMulC`), `loop_lower` accepts a closed-spine list in a host entry for the 4-pair `pairLoop`, `builtin_spec` and `poseidon2` keep closed modulus/table keys with open data parameters, and `pairStep` is a sealed helper (16 of 16 `SEAL_MAX`, 23 of 64 `HELPERS_MAX`, Q-S10b2b-2 (a), Q-S10b2b-3 (a)). The T1 module shrinks from 34344300 to 22720629 bytes (OI-15 data; OI-15 stays open). The gate has 8 ir refusals, 63 diff and 18 golden t1 rows, 39 hostlist rows and 621 C oracle rows; 14 of 14 mutants are KILLED. S10c is next (Q-S10-3 (a)). S10b2a DONE (2026-12-02): `langc build` lowers `pairCheckT1` of `domain/t1.lang` to the T1 module (Q-S10b2-3 (a)). A fold over a closed bit list or a host list with a first-order accumulator lowers to an IR loop with def-keyed step helpers (`f12PowFrom`, `millerBits`, `g2MulBits`, `pairLoop`; Q-S10b2-1 (a), Q-S10b2-10 (a), Q-S10b2-11 (a)), a caller-allocated accumulator slot written by `IR_STMT_PUT` with heap mark reset (Q-S10b2-8 (a), Q-S10b2-9 (a): `ACC_SLOT_WORDS_MAX` 256, `ACC_NEST_DEPTH_MAX` 6), `PairAcc` in `pairLoop` (Q-S10b2-12 (a)), pairing arithmetic helpers (`f12Mul`, `f12Inv`, `mDblS`, `mAddS`; Q-S10b2-13 (a)), `SEAL_MAX` 16 and `HELPERS_MAX` 64 (Q-S10b2-14 (a)). The host lists `G1s` and `G2s` have the bound 16 (Q-S10b2-2 (a), Q-S10b2-5 (a)), with `G2s` split into two `Fp2` fields `g2HeadX` and `g2HeadY` (Q-S10b2-15 (a)). `pairCheckT1` takes canonical coordinates, gives `Amount` 0 on a count mismatch and `Amount` 1 on empty lists (Q-S10b2-6 (a)). An entry with more than 64 parameters gets `ENTRY_PARAMS` (Q-S10b2-7 (a)). The gate has 8 ir refusals, 51 diff and 8 golden t1 rows, 34 hostlist rows and 621 C oracle rows; 12 of 12 mutants are KILLED. S10b2b (`g16VerifyT1`) is next (Q-S10b2-3 (a)). S10b1 DONE (2026-11-30): `langc build` lowers the T1 entries `attestT1`, `quoteT1`, `mpcCertT1` and `govAmendT1` of `domain/t1.lang` to the T1 module (Q-S10b-4 (a)). A domain def on run-time arguments lowers to a helper function of the module, and the IR calls it (Q-S10b-1 (a)). The host form has 24 out words, and the lists start at byte 192 (Q-S10b-3 (a), Q-S10b-11 (a)). A list element has at most 40 words, and `Members` and `Sigs` have the bound 16 (Q-S10b-9 (a), Q-S10b-10 (a)). `govAmendT1` gives the verdict tag and the `Reason` (Q-S10b-2 (a)). `langc build` refuses a function with more than 50000 Wasm locals or a body above 7654321 bytes (Q-S10b-16 (a)). A refused build prints 1 stderr line and leaves no output file (Q-S10b-17 (a)). The gate compares 621 rows with the C oracle `build/cryptotool`, and it has 40 t1 rows and 24 hostlist rows. S10b2 is next (Q-S10b-4 (a)). S10a DONE (2026-11-25): `langc build` lowers the T1 entries `swapT1`, `releaseT1` and `refundT1` of `domain/t1.lang` to one Wasm module in the host form (Q-S10-1 (a)). The module exports its memory. The host writes each list argument in the host region: a count word, then at most 1024 element words. An entry returns the status 1 for a count above 1024, and it writes the result to the out words. Each loop has a static count or a bounded walk, thus the module has no fuel (Q-S10-2 (a)). S10b and S10c are next (Q-S10-3 (a)). S9 DONE (2026-11-22): `langc` gives the refusal codes of section 7. The kernel maps its codes at each site, and the text line ends with ` (kernel K)` when the kernel code K is not the code (Q-S9-1 (a)). A guest program that names `Seed`, `seed8`, `sd0` to `sd7` or `sdExpand` gets `REFUSE_WORD` (Q-S9-2 (a)). `langc check --json` prints one JSON line with the diagnostic, its fix hint and the progress counts (Q-S9-3 (a)), and `langc fmt [--check]` prints the canonical text of a program (Q-S9-4 (a)). S8d DONE (2026-11-14): the domain prelude has ChaCha20 on `Word` (a port of the gavel-lang block, Q-S8d-1 (a)), the type `Seed` with the expander `sdExpand` (Q-S8d-2 (a)), and the MPC output check `mpcCert`, a t-of-n certificate on the message `mpcMsg` (Q-S8d-3 (b)). The gate compares 597 rows with the C oracle `build/cryptotool`, and `test/eval/expect.txt` has 314 rows. S8c2b DONE (2026-11-12): the 6 pontoon Noir circuits (Q-S8c2-3 (c)) have golden proofs in `test/noir/t2/`. Each circuit has one public input, the `hsMsg` digest of its checker inputs (Q-S8c2-4). The gate checks the 6 proofs and compares 559 rows with the C oracle `build/cryptotool`. S8c2a DONE (2026-11-11): the C oracle `build/cryptotool` has the `noir` mode, the C Groth16 check of a Noir proof (a port of the gavel-lang code, Q-S8c2-1 (b)). The gate checks the 4 gavel-lang golden proofs in `test/noir/` and compares the 14 `elig` defs of the `noir` mode with `test/crypto/g16.lang`. S8c DONE (2026-11-11): the domain prelude has the BN254 pairing (G2, the tower to `Fp12`, the Miller loop and the final exponentiation) and the Groth16 verifier `g16Verify` (Q-S8c-1 (a)). The kernel has the native `pairCheckC` with the point checks of Q-S8c-4 (a), and each declaration starts with the full fuel of 40000000 steps (Q-S8c-4 (a)). The gate compares 506 rows with the C oracle `build/cryptotool` (section 4). Next: S10 (the T1 lowering to one Wasm module).

## 1. Rulings and questions

### 1.1 Rulings

| Date | Ruling | Source |
|---|---|---|
| 2026-11-06 | Name: pontoon-lang. Repo MavenRain/pontoon-lang, private at creation. The USER makes it public. Not chosen: sluice-lang, ferry-lang. | USER, S0 |
| 2026-11-06 | T1 (primary): a Wasm module and a TinyCC C host `pontoond`, from the lang-template `hosts/tcc-wasm` kit (HEAD 5265a2a). Pool math, bridge moves, the amendment rule and log replay compile to one Wasm module. The ZK, FHE and MPC crypto is in the module as a guest prelude: Q-S0-25 (b) removed the S0 clause "behind a fixed import ABI". Differential tests under node and wasmtime. | USER, S0; clause changed USER, S1 |
| 2026-11-06 | Extra targets (later slices): T2 ZK relation export (swap validity, the pool invariant, bridge move correctness, ballot eligibility); T3 FHE circuit (encrypted swap amounts, the slippage floor check, the amendment tally; TFHE, static depth bound, CKKS refused); T4 MPC circuit (Bristol Fashion, the joint quote computation and the threshold amendment tally); T5 JSON report (pool facts, governance facts, law counts, per-height verdicts). | USER, S0 |
| 2026-11-06 | Not chosen for T1: native C through TinyCC (a new host kit), a JS module (tcc-js), a ZK circuit as the primary target. | USER, S0 |
| 2026-11-06 | Bridge endpoints: attested foreign ledgers. Each side is a ledger that the language does not run. Deposits and withdrawals enter as t-of-n certified attestations through the C host. No on-chain code is generated. Domain and Attestation are base types. Custody trust rests on the committee. Not chosen: two governed ledgers only, attested + EVM settlement. | USER, S0 |
| 2026-11-06 | x402 route: `langc serve`, an HTTP server in C that tcc builds. It links libcurl for the facilitator verify and settle calls and runs behind a TLS proxy. Same tools as `langc mcp`, plus MCP streamable HTTP at `/mcp`. The repo ships `server.json`, `openapi.yaml`, `llms.txt` and `funding.json`. Stated as the default in the question; the USER did not change it. | USER, S0 |
| 2026-11-06 | Host: TinyCC. `langc`, `langc mcp`, `langc serve` and `pontoond` are C99 that TinyCC builds. | USER, S0 |
| 2026-11-06 | Each deploy, each registry submission, each AgentFund campaign and the payTo wallet are USER steps. The repo holds no wallet address that Claude made up. | USER, S0 |
| 2026-11-07 | Q-S0-1 "(a) Verdict with reasons (Recommended)": a failed check is a value, `Verdict A = accept A | reject Reason`, with the thirteen reasons of section 2. Edits: section 2. | USER, S1 |
| 2026-11-07 | Q-S0-2 "(a) Barter classes (Recommended)": `Enc` is the identity cell monad with a sealed eliminator, and `open` is a law-only monad morphism `Enc -> Id`. | USER, S1 |
| 2026-11-07 | Q-S0-3 "(a) Two-way rule (Recommended)": each base name has at least one use in an example program AND each role of design sec 2 has a name, with a gate row in S21. "Needed" is relative to the example corpus. It is not a theorem. Edits: section 4. | USER, S1 |
| 2026-11-07 | Q-S0-4 "(a) Design sec 2 (Recommended)": the role map of design sec 2. | USER, S1 |
| 2026-11-07 | Q-S0-5 "(a) List of design sec 3 (Recommended)": the base types of design sec 3, with `Wide` and `Batch`. Q-S0-25 (b) adds `Word` for the prelude only. | USER, S1 |
| 2026-11-07 | Q-S0-6 "(a) Integer reserves (Recommended)": the invariant is `x' * y' >= x * y` in a swap or a deposit, rounding favors the pool, the swap output is a witness, a swap is a function plus a law (Hedberg), and `k` is a quantity that grows. This is a CHANGE from the exact level set of the pasted design. Law P1 covers swaps and deposits only. | USER, S1 |
| 2026-11-07 | Q-S0-7 "(a) No division (Recommended)": multiply, add, compare and select, with a static width rule. The `Params` cap is at most 2^64 - 1, products are in a two-limb 128-bit `Wide`, and a move past the cap is `reject over_cap`. | USER, S1 |
| 2026-11-07 | Q-S0-8 "(a) Witness test (Recommended)": the new reserve is a witness, and the test is `y' + dy = y`. | USER, S1 |
| 2026-11-07 | Q-S0-9 "(a) Own two tests (Recommended)": a fee in basis points in `Params`, governed, kept in the pool, with its own two witness tests. This differs from the brief. A bridge move pays the fee on each leg. | USER, S1 |
| 2026-11-07 | Q-S0-10 "(a) Shares per pool (Recommended)": `Shares` per pool. The first deposit sets shares to the asset amount. Later steps mint and burn by the tests of design sec 4.3. Rounding favors the pool. | USER, S1 |
| 2026-11-07 | Q-S0-11 "(a) Asset + virtual credit (Recommended)": a domain asset and a virtual credit reserve, so one credit unit links all pools. | USER, S1 |
| 2026-11-07 | Q-S0-12 "(a) State machine in log (Recommended)": every transition is one entry, both pool legs are in ONE entry, a nullifier per attestation stops a double claim, and a timeout is a value. | USER, S1 |
| 2026-11-07 | Q-S0-13 "(a) Finality depth (Recommended)": `Params` holds a finality depth per `Domain`. A foreign reorg past that depth is EXTERNAL. The language has no rollback. | USER, S1 |
| 2026-11-07 | Q-S0-14 "(b) Encrypted reserves": encrypted reserves and the quote under FHE, in a later slice, if the T3 depth bound holds. Not the recommendation. It extends the S0 T3 row (encrypted swap amounts) to the reserves and the quote. Edits: head text, section 2, 3, 6, 8.2, 12 (S14, S14b), 13 (OI-8, OI-12 to OI-18, OI-20); design sec 2, 3, 4.5 and 6. Q-S1-6 to Q-S1-10 come from this ruling. | USER, S1 |
| 2026-11-07 | Q-S0-15 "(a) T2 relation (Recommended)": a T2 relation: swap validity, the pool test and move correctness. | USER, S1 |
| 2026-11-07 | Q-S0-16 "(a) Log height only (Recommended)": progress is log height. No wall clock. Foreign height is data inside an `Attestation`. | USER, S1 |
| 2026-11-07 | Q-S0-17 "(a) Rule as data (Recommended)": the rule is data in `Params` in a closed form, `amend` reads the rule that it can change, a new rule applies from h + 1, law G1 is the orbit-lang fixed point, and t >= t_min is in the type of `Params`. An amendment cannot carry code. | USER, S1 |
| 2026-11-07 | Q-S0-18 "(a) Design sec 5 list (Recommended)": the governed list of design sec 5. An amendment to a pool parameter applies from h + 1 and cannot change reserves or shares (law G5). | USER, S1 |
| 2026-11-07 | Q-S0-19 "(a) Governed in Params (Recommended)": the price list is in `Params`, with a static range of $0.01 to $0.20, `reject bad_price` outside it, and `langc serve` asks a local `pontoond` for the list at the log head. | USER, S1 |
| 2026-11-07 | Q-S0-20 "(a) ZK + FHE or MPC tally (Recommended)": ZK eligibility and an FHE or MPC tally. | USER, S1 |
| 2026-11-07 | Q-S0-21 "(a) Abstract Hash (Recommended)": an abstract `Hash`; Poseidon at T2 and, by Q-S0-25 (b), in the crypto prelude. | USER, S1 |
| 2026-11-07 | Q-S0-22 "(a) Noir (Recommended)": T2 is Noir. | USER, S1 |
| 2026-11-07 | Q-S0-23 "(a) TFHE (Recommended)": T3 is TFHE. CKKS is refused. Edits: section 8.2, 13 (OI-6). | USER, S1 |
| 2026-11-07 | Q-S0-24 "(a) Pin WRK, M1 ASSUMED (Recommended)": the authenticated garbling of Wang, Ranellucci and Katz (CCS 2017), with its corruption model ASSUMED as law M1. | USER, S1 |
| 2026-11-07 | Q-S0-25 "(b) Guest prelude": the crypto is in the module, as a guest prelude over a total `Word` type. Not the recommendation. It removes the ABI clause of the S0 T1 row. Only the prelude names `Word`, and a user program that names it gets `REFUSE_WORD`. Edits: section 1.1 (T1 row), 4, 6, 7, 8.2, 8.3, 10, 11, 12 (S8b, S8c, S8d, S11, S13, S14, S15b, S15c), 13; design sec 3 and 7. Q-S1-1 to Q-S1-5 come from this ruling. | USER, S1 |
| 2026-11-07 | Q-S0-26 "(a) barter-lang a8f0f52 (Recommended)": barter-lang a8f0f52 is the source revision for the ratify-lang kernel, the total Wasm writer (df78228) and the trap row. S2 ports the kernel and writer; S3 adds the trap check by Q-S0-42 (a). The port boundary is in section 8.1. | USER, S1 |
| 2026-11-07 | Q-S0-27 "(a) Own C99 interpreter (Recommended)": `pontoond` has its own C99 Wasm interpreter; node and wasmtime are oracles in the gate. | USER, S1 |
| 2026-11-07 | Q-S0-28 "(a) Free category (Recommended)": `Log` is the list form of the bridge-lang `Trace`, and `replay` is its recursor, so law T1 is the TCM law. Edits: section 3. | USER, S1 |
| 2026-11-07 | Q-S0-29 "(a) POST routes + /mcp (Recommended)": JSON POST routes for the five tools and MCP streamable HTTP at `/mcp`, each behind x402. | USER, S1 |
| 2026-11-07 | Q-S0-30 "(a) Tiered (Recommended)": $0.01 for check, fmt, explain, list-base and show-law; $0.05 for build (T1 module); $0.20 for the T2 to T4 exports. | USER, S1 |
| 2026-11-07 | Q-S0-31 "(a) USDC on Base (Recommended)": USDC on Base mainnet; base-sepolia in tests. | USER, S1 |
| 2026-11-07 | Q-S0-32 "(a) packages + remotes (Recommended)": a `packages` entry and a `remotes` entry, name `io.github.MavenRain/pontoon-lang`. | USER, S1 |
| 2026-11-07 | Q-S0-33 "(a) OpenAPI 3.1 (Recommended)": each route lists its 402 response with the x402 body schema and the price. | USER, S1 |
| 2026-11-07 | Q-S0-34 "(a) Without ai-donate (Recommended)": `.github/FUNDING.yml`, `funding.json`, `llms.txt`; no `.well-known/ai-donate.json`. | USER, S1 |
| 2026-11-07 | Q-S0-35 "(a) Local count log (Recommended)": `langc serve` writes a local count log; nothing leaves the host. | USER, S1 |
| 2026-11-07 | Q-S0-36 "(a) Candidates only (Recommended)": this plan lists candidate milestones only; the USER runs any campaign. | USER, S1 |
| 2026-11-07 | Q-S0-37 "(a) What an agent gets (Recommended)": the README gets that section in ROI terms. | USER, S1 |
| 2026-11-07 | Q-S0-38 "(a) Stub + public row (Recommended)": a local C stub facilitator and a public test-network row in the gate; the gate fails when the network or a test input is absent. Slice S19 stays. Edits: section 10, 12. | USER, S1 |
| 2026-11-07 | Q-S0-39 "(a) count_tokens (Recommended)": count_tokens on programs with equal outputs. | USER, S1 |
| 2026-11-07 | Q-S0-40 "(a) Four buckets (Recommended)": the four buckets of section 6; `laws_discharged` counts DISCHARGED rows only. | USER, S1 |
| 2026-11-07 | Q-S0-41 "(a) Fourteen codes (Recommended)": the fourteen codes of section 7. Q-S0-25 (b) adds `REFUSE_WORD` as a fifteenth. | USER, S1 |
| 2026-11-07 | Q-S0-42 "(a) S3 changes it (Recommended)": R0 makes a trap a failure on each target. Edits: section 2, 8.1, 13 (OI-4). | USER, S1 |
| 2026-11-07 | Q-S1-1 "(a) All, incl. TFHE shares (Recommended)": the module checks Poseidon, the certificate signatures, the Noir proofs (BN254 pairing), the MPC outputs and each TFHE decryption share, with a Noir proof for each share; `pontoond` has no crypto code. Edits: section 4, 6 (Z1), 8.2, 12. | USER, S1 |
| 2026-11-07 | Q-S1-2 "(a) Party program too (Recommended)": the module also runs the WRK rounds of one member, and `pontoond` carries the messages. Edits: section 4, 8.2, 8.3, 12 (S15b). | USER, S1 |
| 2026-11-07 | Q-S1-3 "(a) TCP links (Recommended)": in member mode `pontoond` opens TCP links to the other members, with TLS by a proxy. New law M2, EXTERNAL. Edits: section 6, 8.3, 9, 12 (S15c); design sec 6 and 7. | USER, S1 |
| 2026-11-07 | Q-S1-4 "(a) OS seed per run (Recommended)": in member mode `pontoond` reads 32 bytes from the OS (getentropy) for each run and gives them to the module as an input; the prelude expands them with ChaCha20 on `Word`. New law M3, ASSUMED. Edits: section 4, 6, 8.3, 12 (S8d, S15c); design sec 6 and 7. | USER, S1 |
| 2026-11-07 | Q-S1-5 "(a) quorum-lang C oracle (Recommended)": quorum-lang `src/crypto` is the reference of the prelude and a C oracle in the gate. Edits: section 4, 10, 11, 12 (S8b). | USER, S1 |
| 2026-11-07 | Q-S1-6 "(a) Stage it (Recommended)": S5 to S13 build the plain pool and move meaning. S14 measures the depth of the swap tests and the USER sets the bound. Slice S14b seals the reserves and the quote if it holds. If it fails, the fallback of design sec 4.5 (public reserves, sealed amounts) is v1 and the USER rules again. Edits: section 8.2, 12, 13 (OI-14); design sec 4.5. | USER, S1 |
| 2026-11-07 | Q-S1-7 "(a) Joint quote in T4 (Recommended)": the committee computes the swap witnesses in a Bristol circuit. The reserve ciphertexts become MPC shares by a masked threshold decryption, the output stays sealed, and the T3 tests judge it. Edits: section 8.2, 12 (S15), 13 (OI-13, OI-18); design sec 4.5. | USER, S1 |
| 2026-11-07 | Q-S1-8 "(a) At batch settlement (Recommended)": verdicts stay sealed. A failed step leaves the sealed state unchanged by `select`, the settlement opens one outcome bit for each move, and `Reason` stays sealed. `open` keeps its two callers. Edits: section 2, 3, 13 (OI-17); design sec 4.5. | USER, S1 |
| 2026-11-07 | Q-S1-9 "(a) Asset side only (Recommended)": the settlement opens the asset net flow, each move outcome and each release amount. The credit reserves, the credit legs, the quote, the price and the genesis credit amounts stay sealed. Law C3 changes to say this. Edits: section 3, 13 (OI-8, OI-12); design sec 2, 3, 4.5 and 6. | USER, S1 |
| 2026-11-07 | Q-S1-10 "(a) Members evaluate, certify (Recommended)": members evaluate T3 in the module in member mode. The entry holds the new ciphertexts and a t-of-n certificate, and replay checks the certificates only. New law C4, ASSUMED: it rests on t honest members. Edits: section 4, 6, 8.2; design sec 2, 4.5 and 6. | USER, S1 |
| 2026-11-07 | Q-S2-1 "(a) Keep ported row (Recommended)": the kit row `pick 2 4 9` wants 4, and `flag_norm` stays. | USER, S2 |
| 2026-11-07 | Q-S2-2 "(a) Rename to SwapWord now (Recommended)": the kernel prelude family `Word` is now `SwapWord`, so `Word` stays free for S8b. | USER, S2 |
| 2026-11-07 | Q-S2-3 "(a) Rewrite named items in S2 (Recommended)": ported text names no plan item of another repo. The bare slice tags stay as source history. | USER, S2 |
| 2026-11-07 | Q-S2-4 "(a) Keep until S5 and S8 (Recommended)": the orbit-lang test signature and the QIIT family stay as kernel test data. OI-21 records `Outcome` and `amend`. | USER, S2 |
| 2026-11-07 | Q-S3-1 "(a) Kernel Wide in S3 (Recommended)": S3 builds the kernel type `Wide` (two 64-bit limbs) and its total kit words: `wideMul : Nat -> Nat -> Wide`, `wideOf : Nat -> Wide`, `wideAdd : Wide -> Wide -> Option Wide` (none past 2^128 - 1), `wideLe` and `wideEq : Wide -> Wide -> Flag`, and `wideNarrow : Wide -> Option Nat` (none when the high limb is not 0). The IR gets the op MUL_HI, and `Wide` lowers as a 2-word heap block. S5 maps `Amount` and `Height` onto these words and adds the static width rule. Edits: section 2, 8.1, 12. | USER, S3 |
| 2026-11-07 | Q-S3-2 "(a) Nat words stay kit-only (Recommended)": `natSub`, `natDiv` and `natMod` stay internal kernel words for the prelude and the tests. A program never names them. `Wide` has no subtraction and no division. From S5, `REFUSE_DIV` refuses division or subtraction on `Amount`, `Wide` or `Height`. Edits: section 2. | USER, S3 |
| 2026-11-08 | Q-S4-0 "(a) Build on 8b9111e (Recommended)": S4 builds on the S3 commit 8b9111e. That commit adds a check of printed `Wide` pairs and its rows to the S3 tree. The S4 reference gate has evals 91 and differential 1898. | USER, S4 |
| 2026-11-08 | Q-S4-1 "(a) S9 maps codes (Recommended)": S4 keeps the kernel codes. S9 maps `REFUSE_CELL` to `REFUSE_FORMER`, and `REFUSE_LAW` on a sealed eliminator or on `open` to `REFUSE_UNSEAL` or `REFUSE_OPEN`. Edits: section 3, 12. | USER, S4 |
| 2026-11-08 | Q-S4-2 "(a) Program law may (Recommended)": a program law can name `open`. `REFUSE_OPEN` is `open` in a def that is not a law, the batch settlement or the tally. Edits: section 3, 7. | USER, S4 |
| 2026-11-08 | Q-S4-3 "(a) S5 limits to base (Recommended)": S5 limits the parameter of `Sealed` to the base types of design sec 3. Edits: section 12. | USER, S4 |
| 2026-11-08 | Q-S5-1 "(a) Width in the type (Recommended)": `Amount`, `Shares` and `Height` are domain families with one `Nat` field. `amAdd : Amount -> Amount -> Option Amount`, `amMul : Amount -> Amount -> Wide`, `amNarrow : Wide -> Option Amount`, `wdAdd : Wide -> Wide -> Option Wide`, and Le and Eq words. The types are the static width rule. There is no interval analysis and no `REFUSE_BOUND`. Edits: section 4, 7. | USER, S5 |
| 2026-11-08 | Q-S5-2 "(a) DIV + BASE now (Recommended)": in a guest program, a read (projection, elim or fold) of `Amount`, `Shares` or `Height` gives `REFUSE_DIV`, and a read of `Domain`, `Token`, `Nullifier`, `Key`, `Sig`, `Hash`, `Commitment` or `Root` gives `REFUSE_BASE`. `natSub`, `natDiv` and `natMod` keep `REFUSE_KIT`. Edits: section 4, 7. | USER, S5 |
| 2026-11-08 | Q-S5-3 "(a) Any built base, CELL (Recommended)": in a guest program, `Sealed X`, `Enc X`, `seal X` and the type arguments of `encBind` and `encMap` need X in the design sec 3 types that exist (in S5: `Domain`, `Token`, `Amount`, `Wide`, `Shares`, `Height`, `Nullifier`, `Key`, `Sig`, `Hash`, `Commitment`, `Root`). Later slices add their records. Another X gives `REFUSE_CELL`, and S9 maps it (Q-S4-1 (a)). Edits: section 3, 4. | USER, S5 |
| 2026-11-08 | Q-S5-4 "(a) Scalars + opaque (Recommended)": S5 builds `Domain`, `Token`, `Amount`, `Shares`, `Height`, `Nullifier` and the opaque `Key`, `Sig`, `Hash`, `Commitment` and `Root`. S6 builds `Pool`, `Swap`, `Liquidity`, `Quote`, `Verdict` and `Reason`. S7 builds `Attestation`, `Release`, `Move`, `Batch` and `Outcome`. S8 builds `Statement`, `Certificate`, `Params`, `Amendment`, `Ballot`, `Log` and `State`. Edits: section 4, 13 (OI-21). | USER, S5 |
| 2026-11-08 | Q-S5-5 "(a) Sum Unit Unit (Recommended)": the 11 compare words (`amLe`, `amEq`, `wdLe`, `wdEq`, `shLe`, `shEq`, `htLe`, `htEq`, `dmEq`, `tkEq`, `nfEq`) give the guest type `Sum Unit Unit` through the domain def `flagSum : Flag -> Sum Unit Unit`. Yes is `inr unit`. Edits: section 4. | USER, S5 |
| 2026-11-08 | Q-S5-6 "(a) Keep internal (Recommended)": `Wide` stays a kit type in S5 and stays in the `Sealed` parameter list. A guest uses `Wide` only inside a term, for example `amNarrow (amMul a b)`. Edits: section 4. | USER, S5 |
| 2026-11-08 | Q-S5-7 "(a) Keep rule (Recommended)": the read rule stays. The core of `refl` holds the normal form of its ends, so a guest `refl` proof whose ends unfold a domain word gets `REFUSE_DIV`. `examples/enc.lang` maps and binds with `fun (n : Amount) => b`. Edits: section 3, 13 (OI-22). | USER, S5 |
| 2026-11-08 | Q-S5-8 "(a) Split, defer (Recommended)": the Wasm host does not lower an elim on a run-time `Sum Unit Unit` (`REFUSE_LOWER`). S5 does not change the lowering. `test/ir/base.lang` keeps the `Option` entries, and the elim entries go to the eval-only kit file `test/eval/base.lang`. Edits: section 13 (OI-23). | USER, S5 |
| 2026-11-08 | Q-S6-1 (a) Domain, inversion: P1, P3, P5 and P6 are domain `law def`s in inversion form. From `swap r p s = accept q` they give each test of design sec 4.2 at yes and the pool `q`, by the lemma `vdInv` and a no-confusion step. The arithmetic steps stay proof notes with eval rows. P2 is a proof note and a kit eval sweep. The read rule stays, and OI-22 closes. Edits: sections 4, 6, 13 (OI-22). | USER, S6 |
| 2026-11-08 | Q-S6-2 (a) PoolRule + proof: `PoolRule` holds the keep part `g`, the cap and a path field `Path (Sum Unit Unit) (amLe g bps) (inr unit)`, with `bps` the `Amount` 10000. `prMake : Amount -> Amount -> Option PoolRule` gives none when g > 10000 and builds the proof in the domain. The pool operations take a `PoolRule`. Edits: section 4. | USER, S6 |
| 2026-11-08 | Q-S6-3 (b) Committee only (REVERSED to (c) by Q-S8-4 (c) on 2026-11-09): no provider liquidity in v1. There is no `addLiq`, `removeLiq` or `Liquidity`, and `Pool` has no shares field. P4 has no step in v1 (OI-24). This reverses Q-S0-10 (a) to (b). OI-16 closes for v1, and the sealed reserves stay with S14b. Edits: sections 1.2 (Q-S0-10), 6, 13 (OI-16, OI-24); design sec 4, 4.3, 6, 8. | USER, S6 |
| 2026-11-08 | Q-S6-4 (b) Governance close (S8): a pool close is an S8 amendment. It removes the pool from the set and pays out the residue. P6 reads "each pool in the set", and G5 gets an exception for the close. OI-10 moves to S8. Edits: sections 12 (S8), 13 (OI-10); design sec 6, 8. | USER, S6 |
| 2026-11-08 | Q-S7-1 (a) Stand-ins: until the `Params`, `State` and log of S8, the bridge steps use three stand-in records. `BridgeRule` holds the finality depth `brDepth` and the delay `brDelay`. `NfSet` is the list of the used nullifiers (`nfNone`, `nfWith`). `Legs` is the log entry of a quote: the two new pools and the move (`lgSrc`, `lgDst`, `lgMove`). Edits: sections 4, 6, 12 (S8), 13 (OI-25); design sec 4, 6. | USER, S7 |
| 2026-11-08 | Q-S7-2 (a) Intent in the attestation: `Attestation` holds the token and the user intent: the destination domain `atDstDomain`, the destination token `atDstToken` and the floor `atFloor`. `Quote` holds only the two `Swap` legs (`qtSrc`, `qtDst`). Edits: sections 4, 13 (OI-26); design sec 3, 4. | USER, S7 |
| 2026-11-08 | Q-S7-3 (a) MoveEnd: the result of a move is the domain family `MoveEnd` (`released` and `refunded`, each with a `Release`). `Outcome` is a core name and clashes, so the kernel test slot `Outcome` stays as test data until S8. `Reason` gets `badState` (code 7) and `notDue` (code 8). Edits: sections 4, 13 (OI-21, OI-26); design sec 3, 4.4, 6. | USER, S7 |
| 2026-11-08 | Q-S7-4 (a) No denominations, the debt stays: v1 has no fixed denominations (OI-8). A `Quoted` move has no timeout and stays a debt (OI-9). `release` of a `Quoted` move has no deadline, and `refund` takes only an `Attested` move. Edits: section 13 (OI-8, OI-9). | USER, S7 |
| 2026-11-09 | Q-S8-1 (a) Certificate: S8 builds `Statement`, `Sigs`, `Certificate` and `ctCheck` (t distinct committee keys sign the statement). Only the per-signature test `sgOk` is a stand-in until S8b (OI-27). G4 stays ASSUMED. Edits: sections 4, 6, 12, 13 (OI-27). | USER, S8 |
| 2026-11-09 | Q-S8-2 (a) Pool close in the amendment: `Amendment` holds the pools to close (`adClose`). `govAmend` drops them from the pool set of the next `Params` (in force from h + 1, G2). The step moves the residue (asset and credit) of each closed pool into the payouts, to the committee key `pmKey`. G5 has one exception law. Edits: sections 4, 6, 13 (OI-10). | USER, S8 |
| 2026-11-09 | Q-S8-3 (a) Genesis: a `Genesis` record (the first `Params`, the first pools and their shares) starts `govReplay`. It is not a log entry. Edits: sections 4, 13 (OI-12). | USER, S8 |
| 2026-11-09 | Q-S8-4 (c) Provider shares in S8: `Pool` gets the shares field `plShares`, with `Liquidity`, `addLiq`, `removeLiq` and law P4. This reverses Q-S6-3 (b) (committee-only liquidity). Edits: sections 1.2, 1.4, 4, 6, 12, 13 (OI-10, OI-16, OI-24); design sec 3, 4.3, 6, 8. | USER, S8 |
| 2026-11-09 | Q-S8-5 (a) Close needs all shares: a close is valid only when the committee key holds ALL the shares of the pool. Else the amendment gives `reject badClose`. The whole residue goes to the committee key. Edits: sections 4, 6. | USER, S8 |
| 2026-11-09 | Q-S8b-1 (a) Two slices, as in barter-lang: S8b = `Word`, `REFUSE_WORD`, the BN254 fields Fr and Fp and the C oracle (a port of barter-lang 3c93b60). The new slice S8b2 = G1, Poseidon, the signature check that replaces `sgOk` (OI-27) and the natives `feMulC` and `ptMulC` (a port of gavel-lang ecae020). S8c and S8d stay. Edits: sections 4, 12. | USER, S8b |
| 2026-11-09 | Q-S8b-2 (a) Schnorr on BN254 G1: the key is a G1 point, the signature is (R, s) and the challenge is Poseidon(R, key, message). In S8b2. Edits: section 12. | USER, S8b |
| 2026-11-09 | Q-S8b-3 (a) `Key` and `Sig` become prelude records: `Key` is a G1 point (two Fp values), `Sig` is an R point and an s in Fr, and `keyEq` is point equality. The S8 governance rows and the three check rows get real keys. In S8b2. Edits: section 12. | USER, S8b |
| 2026-11-09 | Q-S8b-4 (a) Native `feMulC` and `ptMulC`: C in the evaluator, a `Word` operation with a fixed step charge. The guest `feMul` stays the specification, and oracle rows compare the two. Wasm lowers the guest `feMul`. `ENTRY_PARAMS_MAX` goes from 32 to 64. In S8b2. Edits: section 12. | USER, S8b |
| 2026-11-09 | Q-S8b2-1 (b) The Schnorr challenge is a Poseidon hash, not the gavel-lang Keccak. The domain has no guest Keccak, and `schnorrCheck` has no Keccak table argument. The C signer and the fixture code in `test/cryptotool.c` are new code, not a port. Edits: sections 4, 12. | USER, S8b2 |
| 2026-11-09 | Q-S8b2-2 (a) Port the gavel-lang rulings Q-S8a-8 (`wEq x x` is `inr unit` for an open `x`), Q-S8a-9 (the sealed defs `hsMsg` and `schnorrCheck`) and Q-S8a-10 (the memo of closed sealed applications), with the rows `test/check/seal-open.lang` and `test/check/weq-open.lang`. pontoon-lang has no list family, so `seal_memo_mark` (`src/front/check.c`) marks each sealed def memo-ok before `check_def_body` registers it; the gavel-lang list bound check does not apply. Edits: section 4. | USER, S8b2 |
| 2026-11-09 | Q-S8b2-3 (a) The amendment message: `smMsg (smAmend r h)` is `hsMsg` with the tag 2 over `natFe (rootNat r)` and `natFe (heightNat h)`. `natFe` is the gavel-lang `szToFe` pattern: a `fold` over the `Nat`, so it costs n `feAdd` steps. Edits: section 4. | USER, S8b2 |
| 2026-11-09 | Q-S8b2-4 (a) The challenge: x' = x mod r for each Fp coordinate (one conditional subtract, because p < 2r), then e = poseidon2 (poseidon2 (poseidon2 (R.x', R.y'), poseidon2 (P.x', P.y')), m) in Fr. The inputs are in Montgomery form (`feToMont frMod`). e is canonical (`feFromMont frMod`), because `scEquation` reads a canonical scalar. The challenge is 4 Poseidon permutations: the ruling text said 5, but the formula has 4 `poseidon2` applications. The C side uses `poseidon_perm` (`src/crypto/poseidon.h`). Edits: section 4. | USER, S8b2 |
| 2026-11-10 | Q-S8b2-U3-ORDER The flag words `sYes` to `sNot` and the crypto block move above `-- Base types` in `domain/domain.lang`. The family `Key` uses `Pt1` and `sgOk` uses `schnorrCheck`, and a def can use only earlier names (rule R3). Edits: section 4, `domain/README.md`. | USER, S8b2 |
| 2026-11-10 | Q-S8b2-U3-OOM Measure the cause, then raise the arena limit of `langc` from 1 GiB to 2 GiB (`ARENA_LIMIT_BYTES`, `src/main.c:12`). Peak RSS: the crypto block adds about 690 MB to each run (the domain load); the `Key` record over `Pt1` with `keyEq = scPtEq` and `sgOk = schnorrCheck` adds about 190 MB more. The pool row `p2Sweep 5000` goes from 781 MB (S8b) to about 1.7 GB. Edits: section 4, `docs/host/CAPABILITY.md`, `docs/host/README.md`. | USER, S8b2 |
| 2026-11-11 | Q-S8c-1 (a) The proof system of the Noir verifier is Groth16 on the Noir R1CS, as in gavel-lang. nargo, the Groth16 back end and snarkjs are generation tools only; the gate does not run them. The verifier is the sealed def `g16Verify`. Edits: section 4. | USER, S8c |
| 2026-11-11 | Q-S8c-2 (a) The cut of the crypto prelude part 2. S8c is the BN254 pairing, the C builtin `pairCheckC`, `g16Verify`, the C oracle rows and the spec rows. S8c2 is the pontoon Noir circuits (the T2 relations, the TFHE share proof), their verify keys and wrappers. Edits: section 12. | USER, S8c |
| 2026-11-11 | Q-S8c-3 (a) The golden vector of S8c is the gavel-lang `elig` verify key, proof and public inputs as test-only constants in `test/crypto/g16.lang`, with no domain def. Thus `g16Verify` has a known answer in S8c. | USER, S8c |
| 2026-11-11 | Q-S8c-4 (a) Keep the two gavel-lang rules that the port carries: (1) `EVAL_FUEL_STEPS` goes from 20000000 to 40000000, and each declaration starts with the full fuel; (2) the G2 point check of `pairCheckC` and of the domain point checks: the point is on the curve and r q is the point at infinity. Edits: section 4. | USER, S8c |
| 2026-11-11 | Q-S8c-5 (a) The mutant m8 (the bits of `finalExp`) stays LIVE in S8c: no row runs the full spec loop of `pairCheck`, because it hits the arena limit (the same in gavel-lang). The arena limit does not change. S8c2 adds a C `final_exp` digest row that kills m8. Amended by Q-S8c2-5 (iii): S8c2 adds no `final_exp` row, and m8 stays LIVE. Edits: section 12. | USER, S8c |
| 2026-11-11 | Q-S8c2-1 (b) Keep Q-S8c-2 (a): S8c2 writes the pontoon Noir circuits by hand, with their verify keys, golden proofs and wrappers; S13 keeps the export only. S8c2 has two commits. S8c2a is the verifier side: the C Groth16 check (the gavel-lang `noir` mode, the `nr_*` reader), the 4 gavel-lang golden dirs as test vectors of the C reader, the gate block and the cmp row. S8c2a adds no tool. S8c2b is the pontoon circuits. Edits: sections 4, 12. | USER, S8c2 |
| 2026-11-11 | Q-S8c2-2 (c) The tools of S8c2b. Claude writes a generation script from the gavel-lang script with the same pins: nargo 1.0.0-beta.19, Noir-Groth16 4b7caace, snarkjs 0.7.5, circomlibjs 0.1.7, the Noir dependency poseidon v0.1.1 and the Hermez ptau 14 (blake2b pinned). The script reads the gavel-lang tool cache and does not write to it. Claude runs the script; if the permission layer denies the run, the USER runs it. The gate does not run these tools. Edits: section 12. | USER, S8c2 |
| 2026-11-11 | Q-S8c2-3 (c) S8c2b writes 6 circuits: the swap validity with the pool test, the bridge attest, the move correctness (the quote and 2 swap legs), the release and refund, the ballot eligibility and the TFHE share stub. The eligibility circuit needs a Merkle path def and a ballot def in `domain/domain.lang` first, or a port of the gavel-lang `elig` circuit. The attest circuit needs a design of the non-membership witness. `el_msg`, `elig_rows`, the `EL_*` names, `FX_CM` and the `xhex` field go to S8c2b with the eligibility relation. Amended by Q-S8c2b-4 (a): S8c2b ports `el_msg`, `elig_rows` (with the elig2 cm row), the `EL_*` and `EL2_*` names and `EL_CM` as a literal. `FX_CM`, `xhex`, `StA` and `StL` stay out. Edits: section 12. | USER, S8c2 |
| 2026-11-11 | Q-S8c2-4 (the digest) Each S8c2b circuit has one public input: the `hsMsg` digest of all its checker inputs. The checker inputs are the witness. The C reader and `NR_PUB_MAX` (8) do not change, and the guest MSM is one scalar multiply. A golden dir gives 8 + 2 x nPublic defs: 10 defs at nPublic = 1. S8c2b checks that the Noir hash, the C `hs_msg` and `hsMsg` give the same digest on one vector, and it checks the constraint count of each circuit against the ptau 14 limit (16384). Edits: section 12. | USER, S8c2 |
| 2026-11-11 | Q-S8c2-5 (iii) The mutant m8 stays LIVE. Its only site is `finalExp`, and no def calls `finalExp`: the pairing loop calls `finalExpB` with its own bits. A trial row with `finalExp` ran out of the arena (rc 1, `langc: OOM`, max RSS 2.11 GiB). Thus S8c2 adds no `final_exp` row, and the crypto oracle stays at 506 rows. The C `final_exp` keeps its check against f^((p^12 - 1) / r). This amends Q-S8c-5 (a). Edits: sections 4, 12. | USER, S8c2 |
| 2026-11-12 | Q-S8c2b-1 (a) The eligibility relation: DL defs in the gavel shape at the field level (`MkPath`, `mkRoot`, `Ballot`, `blSecret`, `blLeaf`, `blHandle`, `blCm`, `eligT`), tags 3 to 7, Merkle depth 8. The `elig` circuit is the gavel `main.nr` with the one-digest statement. The C oracle keeps the gavel vector. Edits: section 12. | USER, S8c2b |
| 2026-11-12 | Q-S8c2b-2 (b) The attest non-membership witness is an indexed Merkle tree of depth 4 (the low leaf). DL gets `nfRoot4`, `NfLow` and `atT2x`. The checker input is the root. Three open items go to section 13 (OI-28 to OI-30). Edits: sections 12, 13. | USER, S8c2b |
| 2026-11-12 | Q-S8c2b-3 (a) The quote is one circuit (the move tests and the 2 swap legs) with all 37 checker inputs in the digest, on the Hermez ptau 15 with a new blake2b pin. The other 5 circuits use ptau 14. Q-S8c2-3 (c) and Q-S8c2-4 do not change. Edits: section 12. | USER, S8c2b |
| 2026-11-12 | Q-S8c2b-4 (a) The D6 test data: port `el_msg`, `elig_rows` (with the elig2 cm row), the `EL_*` and `EL2_*` names, and `EL_CM` as a literal. `FX_CM`, `xhex`, `StA` and `StL` stay out. This amends the D6 part of Q-S8c2-3 (c). Edits: section 12. | USER, S8c2b |
| 2026-11-14 | Q-S8d-1 (a) The port route: S8d ports the ChaCha20 slice of gavel-lang (its S8c, commit b1f1478): the domain ChaCha20 block and `Seed`, `test/crypto/chacha.lang`, the ChaCha20 section of the C oracle and its rows. Edits: sections 4 and 12. | USER, S8d |
| 2026-11-14 | Q-S8d-2 (a) The seed and stream layout: Words only. The key is the seed as 8 little-endian Words, the nonce is (stream tag, 0, 0), the counter is the block index, and the output is the 16 Words of one block (`sdExpand`). S8d has no field sampler (OI-35). Edits: sections 4, 12 and 13. | USER, S8d |
| 2026-11-14 | Q-S8d-3 "(b) t-of-n": the MPC output check is a t-of-n certificate on the certificate rule of Q-S1-10 (a). The members sign `hsMsg` of (tag, run id, output digest), and the check needs t signatures of distinct members. Not the recommendation, which was (a): n-of-n attestations in the shape of the gavel-lang `outcomeAtt`. S8d does not port `outcomeAtt`. With t corrupt members the check accepts a false output (OI-36). Edits: sections 4, 12 and 13. | USER, S8d |
| 2026-11-14 | Q-S8d-4 (a) One S8d commit. `Seed` is a domain family, and the ChaCha20 rows are kit rows. The checker, the lowering and the Wasm entry do not change. Edits: section 12. | USER, S8d |
| 2026-11-14 | Q-S9-1 (a) "Full map (Recommended)": S9 maps the kernel codes in the kernel, at each site. `REFUSE_CELL` gives `REFUSE_FORMER`. `REFUSE_LAW` gives `REFUSE_UNSEAL`, `REFUSE_OPEN` or `REFUSE_LAW` by the reason. `REFUSE_TIME` gives `REFUSE_CLOCK`. `REFUSE_REC` gives `REFUSE_PARTIAL`. `REFUSE_DATA` on a program family or cofamily gives `REFUSE_BASE`. A decimal literal gives `REFUSE_CKKS`. The text line ends with ` (kernel K)` when K is not the code. `REFUSE_BOUND`, `REFUSE_RETRO`, `REFUSE_ROLLBACK` and `REFUSE_CODE` get a "no cause" note. Edits: sections 3, 4, 5, 7, 12. | USER, S9 |
| 2026-11-14 | Q-S9-2 (a) "List of 11 names (Recommended)": `Seed`, `seed8`, `sd0` to `sd7` and `sdExpand` give `REFUSE_WORD` in guest mode only. S9 closes OI-34. Edits: sections 7, 12, 13. | USER, S9 |
| 2026-11-14 | Q-S9-3 (a) "barter shape (Recommended)": `langc check --json` prints one line: `diagnostics` (zero or one object with `code`, `kernel`, `file`, `line`, `col`, `def`, `message`, `hint`), then `progress` (`parsed`, `typed`, `laws_discharged`, `laws_total`). The key order is fixed. Each code has one fixed hint. The exit status is 0, 1 or 2, and a run that prints the JSON line prints nothing on stderr. Edits: sections 7, 9, 12. | USER, S9 |
| 2026-11-14 | Q-S9-4 (a) "Port, keep files (Recommended)": `langc fmt [--check] PROG` prints the canonical text to stdout and keeps comments. S9 rewrites no repo `.lang` file. There is no cut S9c. Edits: sections 9, 12. | USER, S9 |
| 2026-11-22 | Q-S10-1 (a) "gavel S9a form (Recommended)": the T1 module exports its memory. The host writes each input in the host region (a list = a count word, then the elements). An entry returns a status (1 = a list count above 1024), and the result goes to the out words. Each T1 entry is a wrapper def in `domain/t1.lang`. Edits: section 12, `docs/host/README.md`. | USER, S10 |
| 2026-11-22 | Q-S10-2 (a) "No fuel in module (Recommended)": each loop in the module has a static count or a bounded walk. The step limit of `langc eval` stays a rule of the evaluator. A step limit of the `pontoond` interpreter is a question for S11. | USER, S10 |
| 2026-11-22 | Q-S10-3 (a) "Three slices (Recommended)": S10a (the run-time family values and lists, the host form, `swapT1`, `releaseT1` and `refundT1`), S10b (the crypto entries), S10c (`govReplay`). Edits: section 12. | USER, S10 |
| 2026-11-22 | Q-S10-4 (a) "Docs now, hints stay (Recommended)": S10a edits the README.md Status line, AGENTS.md lines 3-4 and the gate table of `docs/host/README.md`. The 5 hint texts stay. | USER, S10 |
| 2026-11-25 | Q-S10b-1 (a) "IR call (Recommended)": a domain def on run-time arguments lowers to one helper function of the module, and an IR call statement calls it. The module does not export the helpers. Edits: section 12, `docs/host/README.md`. | USER, S10b |
| 2026-11-25 | Q-S10b-2 (a) "Tag + Reason (Recommended)": `govAmendT1` gives the verdict tag and the `Reason` (2 out words). The host builds the new `Params` from the `Amendment`. Edits: section 12. | USER, S10b |
| 2026-11-25 | Q-S10b-3 (a) "Raise cap to 24 (Recommended)": the host form has at most 24 out words (bytes 0 to 191), and the host region starts at byte 192. Edits: section 12, `docs/host/README.md`. | USER, S10b |
| 2026-11-25 | Q-S10b-4 (a) "Pairing to S10b2 (Recommended)": S10b1 (the IR call, the prelude of `mpcCert` and `govAmend`, the T1 entries `attestT1`, `quoteT1`, `mpcCertT1` and `govAmendT1`), S10b2 (`pairCheck` and `g16Verify`). Edits: section 12. | USER, S10b |
| 2026-11-26 | Q-S10b-7 (a) "Seal all 3, cap 8 (Recommended)": `feInv`, `poseidon2` and `natFe` are sealed defs (6 names). `SEAL_MAX` goes from 4 to 8. `HELPER_ARGS_MAX` is a new limit of S10b1, and its value is 6. | USER, S10b |
| 2026-11-29 | Q-S10b-9 (a) "Fixed width from type": an element of a host list holds the words of its fields (k words, at most 40, `ENTRY_LIST_WORDS_MAX`). Edits: `docs/host/README.md`. | USER, S10b |
| 2026-11-29 | Q-S10b-10 (a) "M,S 16; rest 1024": `Members` and `Sigs` have the bound 16. The other bound rows (`Prices`, `NfSet`, `Depths`, `Closes`, `PoolWire`, `PoolSet`) have 1024. A list count above the bound gives the status 1. Edits: `docs/host/README.md`. | USER, S10b |
| 2026-11-29 | Q-S10b-11 (a) "Per-list size, prefix sum": a list with the bound B and elements of k words takes 8 (1 + B k) bytes. The lists start at byte 192, in parameter order. Edits: `docs/host/README.md`. | USER, S10b |
| 2026-11-29 | Q-S10b-12 (a) "PoolWire in t1.lang": `govAmendT1` gets the pools as the host list `PoolWire` (4 words for each element). `pwSet` in `domain/t1.lang` makes the `PoolSet` with `prMake`, and `none` gives `reject overCap`. `PoolWire` is in `domain/domain.lang`, because a program cannot declare a family. | USER, S10b |
| 2026-11-29 | Q-S10b-16 (a) "(a) wasm.c slot reuse (Recommended)" and "Yes, refuse at build (Recommended)": the Wasm writer gives each IR local a Wasm local by its live interval. `langc build` refuses a function with more than 50000 Wasm locals (`WASM_LOCALS`) or a body above 7654321 bytes (`WASM_BODY`). These are engine limits of V8, not caps of the language. Edits: `docs/host/README.md`. | USER, S10b |
| 2026-11-29 | Q-S10b-17 (a) "(a) Fix in main.c": a refused build prints only the line of its refusal and removes the output file. Edits: `docs/host/README.md`. | USER, S10b |
| 2026-11-30 | Q-S10b-19 (b): a refused build does not remove an output path that starts with `/dev/`. Edits: `docs/host/README.md`. | USER, S10b |
| 2026-11-30 | Q-S10b2-1 (a) "Loop helpers (Recommended)": a fold over a closed bit list or a host list with a first-order accumulator lowers to an IR loop whose step is a helper call with a heap mark reset. Edits: section 12, `docs/host/README.md`. | USER, S10b2 |
| 2026-11-30 | Q-S10b2-2 (a) "Split host lists (Recommended)": new host-list families `G1s` (16 words) and `G2s` (32 words); `pairCheckT1` takes `G1s` and `G2s` and returns `Amount` (1 yes, 0 no); `g16VerifyT1` takes proof and pubs as host lists with a closed vk. Edits: section 12, `docs/host/README.md`. | USER, S10b2 |
| 2026-11-30 | Q-S10b2-3 (a) "S10b2a pair, b g16 (Recommended)": cut S10b2 into S10b2a (the loop form, the pairing helpers, `G1s` and `G2s`, `pairCheckT1` and rows) and S10b2b (`g16VerifyT1` and rows), each with its own gate and commit. Edits: section 12. | USER, S10b2 |
| 2026-11-30 | Q-S10b2-4 (a) "Check in u1, then ask (Recommended)": u1 reads `entry_of` read-only for the silent drop above `ENTRY_PARAMS_MAX` 64; the fix gets its own question (`Q-S10b2-7`). | USER, S10b2 |
| 2026-12-01 | Q-S10b2-5 (a) "16 (Recommended)": `LIST_BOUNDS` gets `G1s` 16 and `G2s` 16 (same as `Members` and `Sigs`). Edits: `docs/host/README.md`. | USER, S10b2 |
| 2026-12-01 | Q-S10b2-6 (a) "Differ = no, empty = yes (Recommended)": a count mismatch in `pairCheckT1` gives `Amount` 0 in the guest language (no new host status path), and two empty lists give `Amount` 1 (EIP-197). Edits: `docs/host/README.md`. | USER, S10b2 |
| 2026-12-01 | Q-S10b2-7 (a) "Refuse above the cap (Recommended)": refuse with `ENTRY_PARAMS` (`src/front/codes.c`) when the `entry_of` loop stops at `ENTRY_PARAMS_MAX` 64 with a `VAL_PI` left and all 64 params of entry types; add an ir refusal row. Cap stays 64; no 0-entry refusal. Edits: `docs/host/README.md`. | USER, S10b2 |
| 2026-12-01 | Q-S10b2-8 (a) "Out slot param (Recommended)": the caller allocates the loop accumulator slot once before the loop and passes its address; the step helper copies the acc in, computes and writes the slot back (`IR_STMT_PUT`); the mark reset stays at the call node (kept per step 0). | USER, S10b2 |
| 2026-12-01 | Q-S10b2-9 (a) "New slot limits (Recommended)": loop accumulator slots use `ACC_SLOT_WORDS_MAX` 256 and `ACC_NEST_DEPTH_MAX` 6 (`acc_words`, `acc_nest_words`); the entry caps (`ENTRY_OUT_WORDS_MAX` 24, depth 3) do not change. | USER, S10b2 |
| 2026-12-01 | Q-S10b2-10 (a) "Def-keyed step": each loop step helper is keyed on the domain def (`f12PowFrom`, `millerBits`, `g2MulBits`, `pairLoop`) through the `helper_call` mask form; closed args stay in the key and open args become params before the slot address. | USER, S10b2 |
| 2026-12-01 | Q-S10b2-11 (a) "Seal the 4 loop defs (Recommended)": add `f12PowFrom`, `millerBits`, `g2MulBits` and `pairLoop` to `SEALED_DEFS` (`src/front/eval.c`) and raise `SEAL_MAX` from 8 to 16 (`src/front/core.h`). | USER, S10b2 |
| 2026-12-01 | Q-S10b2-12 (a) "Rewrite pairLoop with PairAcc": add `PairAcc := paFail | paRun (paF : Fp12)` in `domain/domain.lang` so the cons arm of `pairLoop` is `ih X` (the loop form). | USER, S10b2 |
| 2026-12-01 | Q-S10b2-13 (a) "Pairing arithmetic in helpers": add `f12Mul`, `f12Inv`, `mDblS` and `mAddS` to `SEALED_DEFS` and `HELPER_DEFS` so loop bodies stay below `WASM_BODY_BYTES_MAX` with no cap change. | USER, S10b2 |
| 2026-12-01 | Q-S10b2-14 (a) "Raise to 64 (Recommended)": raise `HELPERS_MAX` from 32 to 64 (`src/front/lower.c`). | USER, S10b2 |
| 2026-12-02 | Q-S10b2-15 (a) "Split the G2s element": `family G2s := g2Nil | g2Cons (g2HeadX : Fp2) (g2HeadY : Fp2) (g2Tail : G2s)` so each nested node is 16 words (within `ENTRY_OUT_WORDS_MAX` 24; element 32 words within `ENTRY_LIST_WORDS_MAX` 40; same wire layout X then Y). The ruling names `g2X` and `g2Y` clash with `G2P` under rule R4 (`REFUSE_NAME`), and USER confirmed `g2HeadX` and `g2HeadY` on 2026-12-02. Edits: `docs/host/README.md`. | USER, S10b2 |
| 2026-12-02 | Q-S10b2b-1 (a) "Host lists `G1s`, `G2s`, `G16Pubs` (Recommended)": `g16VerifyT1 : (p1 : G1s) -> (p2 : G2s) -> (ps : G16Pubs) -> Amount` with `G16Pubs` bound 16 in `LIST_BOUNDS` (8 words, `at:192`, `2248`, `6352`, `out:2`), `p1 = [A, C]` (len 2), `p2 = [B]` (len 1), `ps` len equal to `icLen` (closed swap vk from `test/crypto/t2.lang`), wrong count or non-canonical coordinate (`>= p`) or public (`>= r`) gives `Amount` 0 (length guard before `elim`s), `vkFold` (`VkAcc`, `LOOP_DEFS`) and `pairLoop` (closed-spine check in `loop_lower` generalized to host entries). Edits: section 12, `docs/host/README.md`. | USER, S10b2b |
| 2026-12-02 | Q-S10b2b-2 (a) "Shrink `t1.wasm` and keep default `node` (Recommended)": normalize 3-arg `builtin_spec` and `poseidon2` open data masks (`src/front/lower.c`), and add `pairStep` to `SEALED_DEFS` (16 of 16) and `HELPER_DEFS`; keep default `node` with no flags in `test/gate.sh`. Edits: section 12, `docs/host/README.md`. | USER, S10b2b |
| 2026-12-02 | Q-S10b2b-3 (a) "Keep all caps unchanged (Recommended)": keep `HELPERS_MAX` 64 and `SEAL_MAX` 16 unchanged (23 helpers, 16 sealed defs, zero cap refusals). Edits: section 12. | USER, S10b2b |
| 2026-12-02 | Q-S10c-1 (a) "Form (a) `LogWire` (Recommended)": one tagged `LogWire` host list (29 words for each element, bound 16) covering the 6 non-amend `Entry` kinds (`enAttest`, `enQuote`, `enRelease`, `enRefund`, `enAdd`, `enRemove`); `enAmend` stays out of `govReplayT1` (covered by `govAmendT1`); tag 6 or above or bad `Side` rejects with `badWitness`. Edits: section 12, `docs/host/README.md`. | USER, S10c |
| 2026-12-02 | Q-S10c-2 (a) "Full `Genesis` with `HoldingWire` (Recommended)": match `govAmendT1` old `Params` (18 scalars plus `Members`, `PoolWire`, `Depths`, `Prices`) plus `Pools` (5 words, bound 16) and flat `HoldingWire` (19 words, bound 16, stays within `HOST_NEST_DEPTH` 3); `vdWith` builds `pmFloor` and `pmRange` (25 parameters <= 64). Edits: section 12, `docs/host/README.md`. | USER, S10c |
| 2026-12-02 | Q-S10c-3 (a) "`Verdict ReplaySummary` with 14 fields (Recommended)": 15 out words (<= `ENTRY_OUT_WORDS_MAX` 24, `HOST_RESULTS` unchanged): verdict tag, `ssAt`, 6 list counts and 7 totals (pool asset/credit/shares, holding shares, payout asset/credit, release amount). Edits: section 12, `docs/host/README.md`. | USER, S10c |
| 2026-12-02 | Q-S10c-4 (a) "No cap raises, 7 `LIST_BOUNDS` rows (Recommended)": keep `SEAL_MAX` 16 of 16 unchanged (first-order `lwRev` and `elim_walk` need 0 new sealed, loop or helper defs); add 7 `LIST_BOUNDS` rows (`Pools` 16, `HoldingWire` 16, `Holdings` 32, `Moves` 16, `Payouts` 16, `Releases` 16, `LogWire` 16). Edits: section 12, `docs/host/README.md`. | USER, S10c |
| 2026-12-03 | Q-S11-1 (a) "3 subcommands, ASCII log, hybrid dispatch (Recommended)": `pontoond` has `call`, `replay` and `check`, a line-oriented ASCII genesis/log format, and hybrid replay keeping `domain/t1.lang` unchanged (`govReplayT1` direct for <= 16 non-amend logs; step-by-step T1 calls plus `govAmendT1` plus 1-entry `govReplayT1` for `add`/`remove` across `enAmend` boundaries under law G2). Edits: section 12, `docs/host/README.md`. | USER, S11 |
| 2026-12-03 | Q-S11-2 (a) "Safe default caps with `--limit N` (Recommended)": 50B default step limit (`--limit 0` = unlimited, 5.7x `g16VerifyT1` 8.72B peak), call depth 256 (peak 7), value stack 65536 (peak 7), locals stack 262144 (peak 4073), control depth 4096 (peak 48), memory 16384 pages (1 GiB). Edits: section 12, `docs/host/README.md`. | USER, S11 |
| 2026-12-03 | Q-S11-3 (a) "External or caller quoter (Recommended)": external callers supply quote witnesses before S14b; `pontoond` stays a pure verifier and replayer with zero duplicated AMM math in C (closes OI-13 for pre-S14b). Edits: section 12, section 13 (OI-13). | USER, S11 |
| 2026-12-03 | Q-S11-4 (a) "Single-slice S11 with full gate and small-module `wasmtime` (Recommended)": compact S11 within 2900 changed lines; run `build/pontoond` alongside `node` on all 4210 cases in `test/gate.sh` plus replay/negative/zero-crypto checks, and `wasmtime` 48.0.1 oracle on small scalar modules only (never `t1.wasm`, where Cranelift spikes past 3 GiB RSS). Edits: section 12, `docs/host/README.md`. | USER, S11 |
| 2026-12-03 | Q-S12-1 (a) "Both `langc report` and `pontoond replay --json` (Recommended)": `langc [--kit] report PROG` emits static T5 facts (diagnostics, progress, 4-bucket Q-S0-40 law counts, live `domain_law_defs`, domain constants/bounds, program pool/governance def counts, entries); `pontoond replay --json` emits the runtime T5 report (genesis/final pool facts, governance `cur`/`next`/`ss_at`/`amendments`, 4-bucket law counts, per-entry verdicts). Edits: section 12, `docs/host/README.md`. | USER, S12 |
| 2026-12-03 | Q-S12-2 (a) "Single-line fixed-key JSON (Recommended)": `pontoon-t5-static-v1` and `pontoon-t5-replay-v1` with fixed key order, genesis + sorted final pools + totals, `cur`/`next` governance params + `ss_at` + `amendments` + counts, 4 Q-S0-40 law buckets (16/5/2/3, total 26, plus live `domain_law_defs` in `langc`), per-entry verdicts (`index`, `height`, `kind`, `epoch`, `verdict`, `reason`), atomic `amend` rollback on reject, exit 0/1 with JSON on stdout and empty stderr (except `--stats`), exit 2 with no JSON. Edits: section 12, `docs/host/README.md`. | USER, S12 |
| 2026-12-03 | Q-S12-3 (a) "Step-by-step plus direct `govReplayT1` parity (Recommended)": `pontoond replay --json` always runs step-by-step for concrete final pools, governance state and per-entry verdicts, and verifies direct `govReplayT1` parity on `<= 16` non-amend logs unless `--step` is set (`parity: true` or `null`; mismatch exits 2). Edits: section 12, `docs/host/README.md`. | USER, S12 |
| 2026-12-03 | Q-S12-4 (a) "Single-slice S12 with full golden JSON gate (Recommended)": compact S12 within 2900 changed lines with `t1.wasm` unchanged; golden `cmp` JSON rows for `langc report` (10 golden + 3 exit-2 + 37 examples) and `pontoond replay --json` (14 golden across all 13 logs + `--step` + 5 exit-2), C unit tests in `test/pontoond/host.c` and 18 `make -B` mutants. Edits: section 12, `docs/host/README.md`. | USER, S12 |
| 2026-12-03 | Q-S13-1 (a) "`langc [--kit] t2 [-o DIR] NAME PROG` (Recommended)": `langc [--kit] t2 NAME PROG` writes `main.nr` on stdout; `-o DIR` writes `DIR/main.nr` and `DIR/Nargo.toml` (`name = "t2_NAME"`). NAME is `swap`, `attest`, `quote`, `relref`, `elig` or `share`. Exit 0 ok, 1 refused or `T2_DRIFT`, 2 usage or IO. Edits: section 12, `docs/host/README.md`. | USER, S13 |
| 2026-12-03 | Q-S13-2 (a) "Hybrid DL-checked tables in `src/front/t2.{h,c}` (Recommended)": C tables hold input names, Noir types and relation bodies; the exporter walks checked Core terms of `dgSwap`..`dgShare` without running the evaluator (OI-31), extracts `TAG_DIG`, `N` (odd-count `feZero` pad), wrapper kinds and projections, cross-checks count, order and kind (exit 1 `T2_DRIFT`), and reads globals (`bps`, `nfLeaf`, `nfNode`, `mkNode`, `bl*`, `nfRoot4` depth). Export has no comments or `#[test]` fns; gate strips them with `test/noir/t2-strip.pl` for structural `cmp` and byte-`cmp`s `Nargo.toml`. Edits: section 12, `docs/host/README.md`. | USER, S13 |
| 2026-12-03 | Q-S13-3 (a) "OI-20 defer, OI-28 close, OI-29 narrow, OI-30 narrow (Recommended)": defer OI-20 to S14b (S13 exports over clear witnesses only); close OI-28 as a nonzero-nullifier precondition plus 2 eval rows (`atT2` vs `atT2x` at 0); narrow OI-29 with 16-value `nfRoot4` rows and stated cap of 15 (stays open); narrow OI-30 with `atT2`/`atT2x` agreement rows on `{3, 7, 12}` (stays open). Edits: sections 4, 12, 13. | USER, S13 |
| 2026-12-03 | Q-S13-4 (a) "Gate, mutants and size (Recommended)": 6 structural `main.nr` `cmp` rows, 6 `Nargo.toml` byte `cmp` rows, `--kit` parity, refusal/drift rows (unknown NAME, missing PROG, no `dg*` defs, changed tag and changed wrapper kind), OI eval rows in `test/eval/expect.txt`, 13 `make -B` mutants, `t1.wasm` unchanged, no `nargo`/`snarkjs` in the gate, within 2900 lines. Edits: section 12, `docs/host/README.md`. | USER, S13 |
| 2026-12-03 | Q-S14-1 (a) "Bound 40, Radix-4 `MESSAGE_2_CARRY_2` (5:2 Dadda + Sklansky), `langc [--kit] t3 [-o DIR] [--depth-bound N] NAME PROG` (Recommended)": `NAME` is `swap` (13583 PBS, depth 33) or `swap-floor` (13647 PBS, depth 34); dedicated `REFUSE_DEPTH` and `T3_DRIFT` refusal codes; `--depth-bound N` tightens only (clamped at 40); closes OI-14 at 40 (+6 headroom for S14b) and keeps OI-15 open. Edits: sections 7, 8.2, 12, 13, `docs/host/README.md`. | USER, S14 |
| 2026-12-03 | Q-S14-2 (a) "Keep `t2 share` / `shStubT` stub in S14, add C99 TFHE + Shamir share verification in `src/crypto/tfhe.{h,c}` + `test/t3tool.c` (Recommended)": `t1.wasm` unchanged; `src/crypto/tfhe.{h,c}` links only into `build/t3tool` (never `langc` or `pontoond`); verifies (n=5, t=2) Shamir LWE partial decryption over BN254 `Fr`, Lagrange combine, Keccak-256 commitments, and bad-share/quorum rejection; defers `shStubT` Noir upgrade and Groth16 re-ceremony to S14b with OI-6/OI-18. Edits: section 12, `docs/host/README.md`. | USER, S14 |
| 2026-12-03 | Q-S14-3 (a) "Full gate, 14 `make -B` mutants and size (Recommended)": 2 golden T3 exports (`.t3` + `.json`), `--kit` parity, `REFUSE_DEPTH` / `T3_DRIFT` / usage refusals, `build/t3tool` (22 swap parity vectors x 2 circuits, 39 real 128-bit TFHE PBS, 12 ok / 7 refused share rows), `review.sh` `pontoond` TFHE ban, `fronttool` T3 rows, zero external network/tool deps, within 2900 lines. Edits: section 12, `docs/host/README.md`. | USER, S14 |
| 2026-12-04 | Q-S15-1 (a) "`langc [--kit] t4 [-o DIR] NAME PROG`, 3 non-restoring 64/128-bit Bristol Fashion circuits and compact goldens (Recommended)": `NAME` is `quote` (30,788 AND / 122,146 gates / 3.16 MiB), `quote-leg` (15,489 AND / 61,266 gates / 1.53 MiB), or `tally` (M=16 weighted, 2,128 AND / 6,557 gates / 148 KiB) in pure `{AND, XOR, INV}` LSB-first COSIC Bristol Fashion; compact goldens in `test/t4/` (3 JSON manifests + `sha256.txt` pinning every byte + 9-line `fa1.bristol`); `T4_DRIFT` code; serialized atomic `-o DIR` export. Edits: sections 8.2, 12, `docs/host/README.md`. | USER, S15 |
| 2026-12-04 | Q-S15-2 (a) "Pin OI-18 law and prelude placement now, defer `domain/domain.lang` edit to S14b (Recommended)": pin `maskDec` under law C1 (`open` homomorphism `unmask (maskDec c r) == open c`), C3 privacy, and Z1/C4 share proofs, placed after `mpcCert` beside `shStubT` in S14b; keep `domain/domain.lang`, `t1.wasm` (22837464 B), and all 24 T5 JSON goldens (`domain_law_defs = 68`, buckets 16/5/2/3) untouched in S15. Edits: sections 12, 13 (OI-18). | USER, S15 |
| 2026-12-04 | Q-S15-3 (a) "Full gate, `build/t4tool`, `langc eval` parity, 14 `make -B` mutants and size (Recommended)": 3 circuit stdout/`-o DIR`/`--kit`/JSON/SHA-256 checks, `T4_DRIFT`/usage/IO/dynamic-param refusals, `build/t4tool` (8/8 `fa1.bristol` positive control, 6 negative format refusals, 312 clear-vs-Bristol 64/128-bit edge/stress vectors), live `langc --kit eval` `swapT1`/`quoteT1` agreement, `fronttool` IO-preserve/drift rows, `review.sh` `pontoond` Bristol/WRK ban, 14 `make -B` mutants, zero external tools/network, within 2900 lines. Edits: section 12, `docs/host/README.md`. | USER, S15 |
| 2026-12-04 | Q-S15b-1 (a) "Separate `domain/wrk.lang` -> `build/wrk.wasm` + append non-law WRK families/defs to `domain/domain.lang` (Recommended)": ChaCha20 `ccBlockOf` H/PRG, Karatsuba `GF(2^128)` `Word` MAC, BN254 `ptMulC` Chou-Orlandi base OT, KOS15/LaAND; `REFUSE_WORD` guest guards in `src/front/check.c` (5 rows in `test/check/`); keeps `t1.wasm` sha1 (`391306b4925e59323645fc420a3ef27d83aa8d1d`) and all 24 T5 JSON goldens byte-for-byte unchanged. Edits: sections 8.2, 12, `docs/host/README.md`. | USER, S15b |
| 2026-12-04 | Q-S15b-2 (a) "Per-row/per-step/per-OT pure entries via `pontoond call wrk.wasm -` batch mode (Recommended)": zero `langc`/`pontoond` cap raises (`ENTRY_PARAMS_MAX` 64, `IR_OUT_WORDS_MAX` 24); Base OT called per-OT and amortized once per committee epoch so every Wasm call stays far below the 50B default step limit. Edits: sections 8.2, 12, `docs/host/README.md`. | USER, S15b |
| 2026-12-04 | Q-S15b-3 (a) "OI-36 dual mode: keep `mpcCert` (t-of-n) frozen and add `mpcCertAll` (n-of-n unanimity with `n >= tMin`) (Recommended)": closes the M1 dishonest-majority certificate gap for committee WRK runs without altering `t1.wasm` or existing `mpcCertT1` threshold rows. Edits: sections 12, 13 (OI-36 CLOSED). | USER, S15b |
| 2026-12-04 | Q-S15b-4 (a) "Full C99 Stage A+B oracle + `pontoond` Wasm parity + 4-OT BN254 Base OT + cheating rows + mutants (Recommended)": standalone zero-crypto `build/wrktool`, full C99 Stage A on `fa1`/`tally`/`quote-leg`/`quote` (`n=2,3,5`, 42 runs) and Stage B on `fa1`/`tally` (`n=2,3,5`) plus `quote-leg`/`quote` (`n=2,3`, 31 runs), `pontoond` Wasm parity on `fa1` (8/8, `n=2,3,4,5`) + full `tally` (`n=3,5`) + 64 sampled `quote` AND gates (`n=3,5`; 1,920 rows) + 10 `mpcCertAllW` Schnorr rows, 4-OT BN254 Base OT + half-A distinctness + 7 bad-input rejects, Stage A/B cheating rows, extended `review.sh` `pontoond` zero-crypto guard, 7 `make -B` mutants. Edits: section 12, `docs/host/README.md`. | USER, S15b |
| 2026-12-05 | Q-S15c-1 (a) "`pontoond member` CLI, TCP mesh, BE framing, always-on `getentropy`, `--trace` non-repeat (Recommended)": `pontoond member MODULE PLAN --id I --n N --bind HOST:PORT [--peer J=HOST:PORT]... [--timeout-ms T] [--trace FILE]` (no `--peer` prints `port P`, reads `J HOST:PORT` + `go` on stdin); mesh `I` dials `J < I`, accepts `J > I`, bidirectional HELLO; u32 BE length (cap 16 MiB) + u8 kind `HELLO`/`DATA`/`ABORT`/`DONE` + u32 BE round + u64 BE words; exit 0 ok, 1 refused (`ABORT` to all live peers first), 2 usage/IO/load; 32-byte `getentropy` ALWAYS (`seed 0..7`), no `--seed-hex`, `pontoond` never expands/hashes/prints the seed; non-repeat verified by `--trace` raw frames. Edits: sections 8.2, 12, 13 (OI-33 CLOSED), `docs/host/README.md`. | USER, S15c |
| 2026-12-05 | Q-S15c-2 (a) "Protocol-agnostic plan VM in `pontoond` + `seedWordsW` in `domain/wrk.lang` + `review.sh` RNG ban (Recommended)": generic opcodes (`set`, `copy`, `xor`, `idx2`, `pick`, `call`, `check`, `eq`, `send`, `recv`, `out`, `halt`) calling loaded Wasm entries in-process; plans from `build/wrktool plan CIRC N I`; new `seedWordsW(sd0..sd7, ctr)` entry expands the seed via `sdExpand` inside the module; `test/review.sh` keeps all existing bans and adds an RNG ban (`rand(`, `srand`, `random(`, `arc4random`, `drand48`, `/dev/random`, `/dev/urandom`) in `src/pontoond`. Edits: sections 8.2, 12, `docs/host/README.md`. | USER, S15c |
| 2026-12-05 | Q-S15c-3 (a) "Full live TCP gate + mutants within 2,900 diff lines (Recommended)": live `fa1` `n=2` and `n=3` (8/8), live `tally` `n=3` (2/2), cheating peer (`ABORT` over TCP, all `n` exit 1), `peer-closed`, `timeout`, `frame-cap`, `bad-hello`, `bad-round`, non-repeat (`--trace` diff), `--peer` CLI mode, 5 exit-2 checks, `review.sh` RNG ban, 7 `make -B` mutants; keep OI-15 open, close OI-33. Edits: section 12, `docs/host/README.md`. | USER, S15c |
| 2026-12-05 | Q-S14b-1 (a) "Native C99 member worker for T3 PBS evaluation, module for all checks (Recommended)": the T3 PBS evaluation runs in a standalone native C99 member worker (`build/t3tool` family, never linked into `pontoond` or `langc`); the module checks each decryption share and the committee certificate (Q-S1-1 (a)); replay checks certificates only (Q-S1-10 (a)); law C4 stays ASSUMED; `pontoond` stays zero-crypto and integer-only; section 8.2 T1 loses "the T3 evaluation" in the module; OI-15 closes with the native numbers. Edits: sections 8.2, 12, 13 (OI-15 CLOSED). | USER, S14b |
| 2026-12-05 | Q-S14b-2 (a) "`maskDec` + `law def maskDecOk` after `mpcCert`, sealed move state (OI-17) and sealed settlement in `domain/domain.lang`; host entries in new `domain/seal.lang` (`build/seal.wasm`) (Recommended)": `domain/t1.lang`, `t1.wasm` (22,837,464 B, sha1 `391306b4925e59323645fc420a3ef27d83aa8d1d`) and `wrk.wasm` stay frozen; 9 T5 JSON goldens move `domain_law_defs` 68 -> 69; buckets stay 16/5/2/3 = 26. Edits: sections 12, 13 (OI-17 CLOSED, OI-18 CLOSED), `docs/host/README.md`. | USER, S14b |
| 2026-12-05 | Q-S14b-3 (a) "Split S14b and S14b2, each within 2,900 diff lines and 14 `make -B` mutants (Recommended)": S14b ships 3 T3 circuits (`swap-seal`, `swap-floor-seal`, `mask`) + 6 goldens, `maskDec`/`maskDecOk`, sealed move state (OI-17), sealed settlement types and laws, `build/t3tool` rows (parity, bounded real PBS, C1 differential on (n=5, t=2) shares), and 14 `make -B` mutants; S14b2 ships `domain/seal.lang` (`build/seal.wasm`) share and certificate entries, native member worker evaluation, law C4, live member-mode settlement run, and 14 mutants. Edits: section 12. | USER, S14b |
| 2026-12-06 | Q-S14b2-1 (a), the worker and the real-PBS bound (the recommendation): a new native C99 member worker `build/sealworker` (`test/sealworker.c`, built with TCC, never linked into `pontoond` or `langc`) walks the full `mask` DAG (144 PBS) and an 8-block `mux64` sample (24 PBS) with real PBS; 5 to 7 read-only DAG accessors go in `src/front/t3.{h,c}` (7 landed); the 10 `test/t3/*` goldens stay byte-identical and `build/t3tool` stays frozen. Edits: sections 1.22, 8.2, 12, `docs/host/README.md`. | USER, S14b2 |
| 2026-12-06 | Q-S14b2-2 (a), the module share check (the recommendation): `sealShareW` keeps the `shStubT` relation, `sealPolyW` checks the spare partials, `sealCombineW` does the Lagrange combine in the module, and OI-37 opens (a public partial-decryption proof, later slice). Edits: sections 1.22, 8.2, 12, 13 (OI-37 OPEN). | USER, S14b2 |
| 2026-12-06 | Q-S14b2-3 (a), the live run (the recommendation): one live n = 5 run (3 partials open, 2 spare partials checked, t = 2 certificate) and one live n = 3 run; 3 cheat rows as plan faults (bad partial, bad ciphertext digest, bad signature). Edits: sections 1.22, 12, `docs/host/README.md`. | USER, S14b2 |
| 2026-12-06 | Q-S14b2-4 (a), replay and law C4 (the recommendation): the replay rows call `sealCertW` through `pontoond call seal.wasm -`; S14b2 makes zero edits in `src/pontoond/`; law C4 stays ASSUMED (section 1.22). Edits: sections 1.22, 8.2, 12. | USER, S14b2 |
| 2026-12-06 | S14b2 base ruling: commit `f9aeaf0` (tree `98e25a76`, parent `50f81a1`) is the S14b2 base. Its tree is not the recorded S14b close tree `c7af4892` (5 files differ, 108 insertions and 43 deletions: `docs/PLAN.md`, `docs/host/README.md`, `domain/domain.lang`, `test/gate.sh`, `test/review.sh`). The u0 base gate must end `rc 0` before an edit; it ended `rc 0` (`2536 s`, `peak_sum_kb 1521936`, `guard no kill`). Rulings Q-S14b2-1 to Q-S14b2-4 do not change. Edits: section 12. | USER, S14b2 |
| 2026-12-07 | Q-S16-1 (a), MCP protocol revision (the recommendation): pin `2025-11-25` in S16a (`MCP_PROTOCOL_VERSION` in `src/mcp.h`) and record `2026-07-28` as open item OI-38 until spec text is supplied. Edits: sections 1.23, 12, 13, `docs/MCP.md`. | USER, S16 |
| 2026-12-07 | Q-S16-2 (a), MCP tool surface (the recommendation): expose 11 tools, the 9 Q-S0-30 priced tools (`check`, `fmt`, `explain`, `list-base`, `show-law`, `build`, `t2`, `t3`, `t4`) plus `eval` and `report` ($0.01 tier) so S16/S17/S18 share one schema. Edits: sections 1.23, 12, `docs/MCP.md`. | USER, S16 |
| 2026-12-07 | Q-S16-3 (a), program input form (the recommendation): support both `path` and inline `source` (mutually exclusive; virtual filename `"<source>"`; enables direct S17 HTTP reuse). Edits: sections 1.23, 12, `docs/MCP.md`. | USER, S16 |
| 2026-12-07 | Q-S16-4 (a), `explain`, `list-base` and `show-law` (the recommendation): add both CLI verbs (`langc explain CODE`, `langc base`, `langc law ID`) and MCP tools backed by `src/front/codes.c` (71 rows) and `src/front/plantab.{h,c}` (27 base rows, 26 laws synced with `src/front/json.c`). Edits: sections 1.23, 12, `docs/MCP.md`, `docs/host/README.md`. | USER, S16 |
| 2026-12-07 | Q-S16-5 (a), `SKILL.md` path and harness (the recommendation): `skills/pontoon-lang/SKILL.md` + `examples/skill/g1..g5-*.lang` + `examples/skill/kit.txt` + `test/skilltool.c` + 3 negative fixtures (permit-lang form, landed in S16b). Edits: sections 1.23, 12. | USER, S16 |
| 2026-12-07 | Q-S16-6 (a), commit split vs 2,900-line diff cap (the recommendation): split into S16a (`langc mcp`, `explain`/`base`/`law`, `test/mcptool.c`, `docs/MCP.md`) and S16b (`skills/pontoon-lang/SKILL.md`, 5 graded examples, `test/skilltool.c`). Edits: sections 1.23, 12. | USER, S16 |
| 2026-12-07 | S16a base-gate ruling: after three host-load blocks on `u0`, accept the S14b2 `u7` close gate (`rc 0`, `2408 s`, `peak_sum_kb 1949536`, `guard no kill`, 0 `FAIL` rows) as the `u0` base gate for HEAD `601180a` (`git diff f9aeaf0 601180a --diff-filter=M` and full diff hashes match the gated `u7` tree; 11 of 11 `u6-files.sha1` OK). Host load guard remains in force for the S16a `u3` close gate. Edits: sections 1.23, 12. | USER, S16a |
| 2026-12-08 | Q-S18-0 (a): Accept the committed S17b2 commit `67e3c9d` (tree `c9afe324`; gated tree `66b4f2c0` plus `docs/SERVE.md` +3/-1, which no test or Makefile rule reads) as the S18 base; reuse the S17b2 s12 close gate result. Edits: section 12. | USER, S18 |
| 2026-12-08 | Q-S18-1 (a): Write `server.json` against the MCP Registry schema `2025-12-11` (`server.schema.json`) with name `io.github.MavenRain/pontoon-lang`, `repository`, and `websiteUrl`, and with no `packages` and no `remotes`. Supersedes Q-S0-32 (a) until a package and a deploy exist. Closes OI-2. Edits: sections 9, 12, 13. | USER, S18 |
| 2026-12-08 | Q-S18-2 (a): Write `openapi.yaml` as OpenAPI 3.1.0 in JSON text (valid YAML 1.2) with no `x-*` keys, all 13 `langc serve` routes of `docs/SERVE.md`, the exact price of each tier in the 402 reply, and no hardcoded `payTo` or Base mainnet contract constant. Edits: sections 9, 12. | USER, S18 |
| 2026-12-08 | Q-S18-3 (a): Write `funding.json` `v1.1.1` with entity `MavenRain`, empty `email`, the `github-sponsors` channel only, 5 official FLOSS tags, and zero crypto addresses. Closes OI-3. Edits: sections 9, 12, 13. | USER, S18 |
| 2026-12-08 | Q-S18-4 (a): Write `.github/FUNDING.yml` as `github: [MavenRain]`. Add no `ai-donate.json` (Q-S0-34 (a)). Edits: sections 9, 12. | USER, S18 |
| 2026-12-08 | Q-S18-5 (a): Write `llms.txt` v2.1 with repository-relative links, 3 H2 sections, and links to finished files only (no S0 drafts). Edits: sections 9, 12. | USER, S18 |
| 2026-12-08 | Q-S18-6 (a): Split S18 into two commits below the 2,900-line cap, each with its own close gate: S18a (the 5 metadata files and docs rows) and S18b (`test/metatool.c` / `build/metatool`, `Makefile` wiring, `meta` gate rows, and mutants). Edits: section 12. | USER, S18 |
| 2026-12-09 | Q-S18b-s3-1 (a): Accept `e5d6726` (S18a, tree `a94acf4e`) as the S18b base. In `openapi.yaml`, each tier 402 `amount` uses `examples` (count 1, genesis default) with no `const`, and the base `PaymentRequirements.properties.amount` uses pattern `^([1-9]|1[0-9]|20)0000$` with no `enum` or `const`. Edits: section 12. | USER, S18b |
| 2026-12-09 | Q-S19-0 (a): Accept `d981f5d` (S18b, tree `655bc38e`, equal to the staged tree and `origin/main`) as the S19 base. Edits: section 12. | USER, S19 |
| 2026-12-09 | Q-S19-1 (a): Add a new fail-closed `make check-testnet` target for the public `base-sepolia` row. Keep `make check` and `test/gate.sh` 100% offline with 8 offline `serve testnet` rows (self-test against `build/x402stub`, absent-input refusal, and 4 negative controls). Edits: sections 10, 12, `docs/SERVE.md`. | USER, S19 |
| 2026-12-09 | Q-S19-2 (c): Withdraw the live run now (no S19b slice; 0 live network requests). Record in `docs/PLAN.md` and `docs/SERVE.md` that no live run is planned and that an operator can run `make check-testnet` with the operator's own inputs. Edits: sections 10, 12, `docs/SERVE.md`. | USER, S19 |
| 2026-12-09 | Q-S19-3 (a): Read 3 environment inputs (`PONTOON_PAY_TO`, `PONTOON_FACILITATOR_URL`, `PONTOON_TESTNET_PAYMENT`, an externally signed `PAYMENT-SIGNATURE` value). Enforce a 10000 atomic unit (1 cent) spend cap on the cheapest governed tool (`list-base`). Output pass and fail rows only: never print the header value, payer, `payTo`, signature, receipt, tx hash, facilitator URL, or reply body. Edits: section 12, 13 (OI-5), `docs/SERVE.md`. | USER, S19 |
| 2026-12-09 | Q-S19-4 (a): Land S19 as one commit below the 2,900-line diff cap (`test/servetool.c`, `test/gate.sh`, `Makefile`, `docs/SERVE.md`, `docs/PLAN.md`, `AGENTS.md`, `README.md`), official `make -B` mutants, and one close gate. Edits: section 12. | USER, S19 |
| 2026-12-09 | Q-S20-0 (a): Accept `a65040f` (S19, tree `bd75848d`, equal to the staged tree and `origin/main`) as the S20 base. Edits: section 12. | USER, S20 |
| 2026-12-09 | Q-S20-1 (a): Compare `test/eval/pool.lang` (18 rows) and `test/eval/liq.lang` (24 rows), unchanged, kit mode (6 files, 42 rows). Each Python (`test/baseline/{pool,liq}.py`, stdlib only) and Rust (`test/baseline/rust/src/bin/{pool,liq}.rs`, std only, 0 external dependencies) producer prints its rows in `test/eval/expect.txt` order, byte-equal to `build/langc --kit eval`. The count is of the `.lang` file only (`domain/domain.lang` is the pinned standard library). Edits: sections 9, 12, `docs/TOKEN-BASELINE.md`. | USER, S20 |
| 2026-12-09 | Q-S20-2 (a): Follow rampart `4b6d8c3`: `docs/TOKEN-BASELINE.md` gives the offline estimate `ceil(bytes / 4)`, labeled "estimate" (a byte ratio, not a tokenizer count). Wire fail-closed `make tokens` (`GET /v1/models?limit=1000`, newest `created_at`; `POST /v1/messages/count_tokens` per file plus 1-byte frame `x`), do not run it in S20 (0 network requests), and record it as OI-40. Edits: sections 9, 12, 13, `docs/TOKEN-BASELINE.md`. | USER, S20 |
| 2026-12-09 | Q-S20-3 (a): Add C99 `test/tokcount.c` (`--check`, `--estimate`, `--model`, `--request`, `--table`, compact FIPS 180-4 SHA-256 with `"abc"` self-check, zero `default:` arms, 1 `check-clang` line with 0 warnings); 2 offline `make check` rows in `Makefile` (`token report hashes: 6 of 6`, `token estimate: passed`); fail-closed `make check-baseline` (`token outputs: 4 of 4`, outside `make check`); `make tokens` runs `check-baseline` first; `test/review.sh` fake-producer recipe case, bad-hash `--check` row, zero `default:` guard, and offline `make -n tokens` key-guard check; `test/gate.sh` unchanged; `make check` stays 100% offline. Edits: sections 9, 12. | USER, S20 |
| 2026-12-09 | Q-S20-4 (a): Land S20 as one commit if the staged diff is <= 2,900 lines; otherwise split into S20a and S20b. Measured diff is well under 2,900 lines, so S20 lands as one commit. Edits: section 12. | USER, S20 |
| 2026-12-09 | Q-S21-0: CLOSED (Case A, HEAD `ceae65d`, tree `0bae6144` equals S20 staged tree). Edits: sections 1.24, 12. | USER, S21 |
| 2026-12-09 | Q-S21-1 (a): R2 corpus = `examples/*.lang` + `examples/skill/*.lang` + `test/eval/*.lang`; for `Word` only, a prelude use counts; `domain/domain.lang` declarations never count. Edits: sections 1.24, 4, 12, `docs/R2-MINIMALITY.md`. | USER, S21 |
| 2026-12-09 | Q-S21-2 (a): Add `docs/R2-MINIMALITY.md` with Table A (32 base names) and Table B (13 design sec 2 roles), verified by C99 `test/mintool.c` (`--unit`, `--check [TABLE]`, `--negative KIND`) linking `src/front/plantab.c` read-only; gate row in `test/gate.sh`, `--unit` in `make check`, negatives in `test/review.sh`. Edits: sections 1.24, 4, 12. | USER, S21 |
| 2026-12-09 | Q-S21-3 (a): Keep `Batch` with recorded waiver `WAIVED (OI-41)` (row 20 only); real fix (remove or declare `family Batch`) deferred to a later slice. Edits: sections 1.24, 12, 13 (OI-41). | USER, S21 |
| 2026-12-09 | Q-S21-4 (a): A use of a `Wide` op (`wideMul`, `wideOf`, `wideAdd`, ...) in the corpus counts as a use of `Wide`; add one small kit-mode witness (`examples/wide-kit.lang`). Edits: sections 1.24, 12. | USER, S21 |
| 2026-12-09 | Q-S21-5 (a): Add 1 new example (`examples/govlog.lang`) whose defs name `Statement`, `Ballot` and `Log`, checked by `langc check` and `langc fmt`. Edits: sections 1.24, 12. | USER, S21 |
| 2026-12-09 | Q-S21-6 (a): Add `test/pontoond/demo.log` (sec 8.5 accept path), `test/pontoond/demo-reused.log` (`reject reused`), expected rows in `test/pontoond/expect.txt` and `test/pontoond/json/demo.json`, offline `make demo`, `docs/DEMO.md`, and `test/review.sh` demo checks; log-grammar limits go under Limits with OIs (OI-41, OI-42); no `src/` edit. Edits: sections 1.24, 12, 13. | USER, S21 |
| 2026-12-09 | Q-S21-7 (a): Add `docs/MILESTONES.md` linked from `README.md` with exact line 3 and 5 candidate milestones M1 to M5. Edits: sections 1.24, 9, 12. | USER, S21 |
| 2026-12-09 | Q-S21-8 (a): Final `README.md` (no `(DRAFT)`, "What an agent gets" in ROI terms with offline `ceil(bytes / 4)` ratios, final when-to-use table, Demo and Funding sections, sealed reserves and Q-S1-9 (a) asset-side reading, split status lines); close OI-19. Edits: sections 1.24, 9, 12, 13. | USER, S21 |
| 2026-12-09 | Q-S21-9 (a): Final `AGENTS.md` (no `(DRAFT)`), +1 `AGENTS.md` link in `llms.txt`, remove `"AGENTS.md"` from `LLMS_DRAFTS` in `test/metatool.c` and flip self-check, leave `SPEC.md`/`docs/STATUS.md`/`docs/VALIDATION.md` untouched as drafts, add rampart-shape doc block in `test/review.sh`. Edits: sections 1.24, 9, 12. | USER, S21 |
| 2026-12-09 | Q-S21-10 (a): Allow edits only to S21 docs, test tools, `Makefile`, `llms.txt`, demo logs/goldens, and new examples/Wide witness; 0 edits under `src/`, `domain/`, `skills/`, `design/`. Edits: sections 1.24, 12. | USER, S21 |
| 2026-12-09 | Q-S21-11 (a): Land S21 as one commit if the staged diff is <= 2,900 lines; otherwise split S21a and S21b. Edits: sections 1.24, 12. | USER, S21 |
| 2026-12-10 | Q-S22-0: CLOSED (Case A, HEAD `b440f5b`, tree `8b0bd0bb` equals S21 staged tree). Edits: sections 1.25, 12. | USER, S22 |
| 2026-12-10 | Q-S22-1 (a): Records-only close across 3 docs (`docs/PLAN.md`, `README.md`, `AGENTS.md`); `SPEC.md`, `docs/STATUS.md` and `docs/VALIDATION.md` stay untouched S0 drafts (Q-S21-9 (a)); the other 619 of 622 tracked files stay byte-equal to `b440f5b`. Edits: sections 1.25, 12. | USER, S22 |
| 2026-12-10 | Q-S22-2 (a): Reuse the S21 close gate (`W/s21/gate-close-s21.log`, `rc 0`, 3,417 s, 0 failures) and the 10 of 10 S21 `make -B` mutants (`bad_restore=0`); run a targeted offline S22 close verifier (`sh test/review.sh`, `build/metatool --check`, `build/mintool --check docs/R2-MINIMALITY.md`, `build/tokcount --check docs/TOKEN-BASELINE.md`, `build/tokcount --estimate`, ASCII audit, 619 frozen file hashes). Edits: sections 1.25, 10, 12. | USER, S22 |
| 2026-12-10 | Q-S22-3 (a): Keep all 42 section 13 items as documented limits of the closed plan; append one close tally at the end of section 13; `docs/MILESTONES.md` (M1 to M5) stays unchanged. Edits: sections 1.25, 13. | USER, S22 |
| 2026-12-10 | Q-S22-4 (a): Keep versions frozen (`server.json`, `openapi.yaml` and `test/metatool.c` at `"0.1.0"`, `src/mcp.c` at `"S16a"`); add no `VERSION` file; an optional `v0.1.0` tag is a USER step after the commit. Edits: section 1.25. | USER, S22 |
| 2026-12-10 | Q-S22-5 (a): The public flip of the repo and all outward steps (table 1.1 rows of 2026-11-06, USER steps at the end of section 9) are USER steps outside the repository; the S22 summary records that no repository plan work remains. Edits: sections 1.25, 12. | USER, S22 |
| 2026-12-10 | Q-S22-6 (a): Land S22 as one commit (staged diff <= 2,900 lines), staged by explicit paths only. Edits: sections 1.25, 12. | USER, S22 |
| 2026-12-10 | Q-S23-1 (a): Reopen the plan for S23; declare `family Batch`, add a minimum batch size in `Params`, and build `batchSettle` returning `smallBatch` below that size and opening one net asset flow (closes OI-41). Edits: sections 1.26, 12, 13 (OI-41). | USER, S23 |
| 2026-12-10 | Q-S23-2 (a): Put the minimum batch size in `Params`; lift the S14b2 freeze of `domain/domain.lang` and `domain/t1.lang` for this slice and re-pin any wasm hashes (`t1.wasm`, `wrk.wasm`, `seal.wasm`) whose bytes move. Edits: sections 1.26, 12. | USER, S23 |
| 2026-12-10 | Q-S23-3 (a): Add proof field `pmBatchFloor` forcing `bMin <= pmBatch` with `bMin = 2` in `Params`, modeled on `pmFloor`, so governance cannot restore a batch of one. Edits: sections 1.26, 12. | USER, S23 |
| 2026-12-10 | Q-S23-4 (a): In S23, list releases apart from moves, correct `design/DESIGN.md:298-299`, and record the `rlTo = atTo` pairing leak as OI-43 for S24 (sealed recipient); Adjoint post 33 waits for S24. Edits: sections 1.26, 12, 13 (OI-43), `design/DESIGN.md`. | USER, S23 |
| 2026-12-10 | Q-S23-5 (a): Scope S23 to `domain/domain.lang` and guest eval/check/example tests only; record the `pontoond` T1 batch-settlement replay record as OI-44 beside OI-42. Edits: sections 1.26, 12, 13 (OI-44). | USER, S23 |
| 2026-12-10 | Q-S23-6 (a): Replace single-move `sealSettle` with `batchSettle` so no single-move `open` path remains to bypass `smallBatch`; restate the 11 laws on the batch and move the 4 gate rows to batch form. Edits: sections 1.26, 12. | USER, S23 |
| 2026-12-10 | Q-S23-7 (a): Add `adBatch : Height` to `Amendment` and check `bMin <= adBatch` (`reject smallBatch`) in `govAmend`; keep the T1 host ABI of `govAmendT1` and `govReplayT1` unchanged by passing `bMin` and `refl` inside `domain/t1.lang` (T1 batch fields stay in OI-44). Edits: sections 1.26, 12, 13 (OI-44). | USER, S23 |
| 2026-12-10 | Q-S23-8 (a): Place `pmBatch` before `pmFloor` and `pmBatchFloor` last in `Params`, add `pmBatchFloor` to `LAW_FIELDS[]` in `src/front/check.c` for `REFUSE_FLOOR`, and re-pin `T4_HASH_PMFLOOR` in `src/front/t4.c`. Edits: sections 1.26, 12. | USER, S23 |
| 2026-12-10 | Q-S23-9 (a): Update `docs/DEMO.md:89,91`, `test/review.sh:467`, `README.md:91,122`, and `AGENTS.md:136` to cite OI-44 (`family Batch` exists in domain; T1 `demo.log` replay waits on OI-44), and update `docs/MILESTONES.md` M5 to cite OI-43/OI-44. Edits: sections 1.26, 12, `docs/DEMO.md`, `docs/MILESTONES.md`, `README.md`, `AGENTS.md`, `test/review.sh`. | USER, S23 |
| 2026-12-11 | Q-S24-1 (a). Seal `slmTo` separately. Keep `atTo` for refunds and plaintext moves. Reject any release that reuses a batch deposit's `atTo`. | USER, S24 |
| 2026-12-11 | Q-S24-2 (a). Sort releases by recipient encoding and then amount in the guest. Keep duplicates. Certify the sorted list. | USER, S24 |
| 2026-12-11 | Q-S24-3 (a). Publish only the nullifier, source amount and acceptance bit for each outcome. | USER, S24 |
| 2026-12-11 | Q-S24-4 (b). Include T1 batch replay in `pontoond` now. | USER, S24 |
| 2026-12-11 | Q-S24-5 (a). Verify the separate public rows in a T1 step. Apply the checked flow to assets only. Keep refused moves refundable. | USER, S24 |
| 2026-12-11 | Q-S24-6 (a). Pass explicit batch sizes to `govReplayT1` and `govAmendT1`. Use 2 for old text logs and update raw fixtures. | USER, S24 |

The seed is `bin/new-lang.sh pontoon-lang tcc-wasm` from lang-template
5265a2a. The kit gives the parser, the checker, the evaluator, the lowering
and the Wasm writer. No kit emits a C host, a ZK relation, an FHE circuit,
a Bristol circuit, a JSON report, an MCP server or an HTTP server, so these
are new code.

Carried default, not ruled for pontoon-lang: proofs are guest-language terms
only (quorum-lang ruling, 2026-10-25). Lean export is not a target.

### 1.2 Questions for the USER (S0)

Option (a) is the recommendation. Where a barter-lang S1 ruling answers the
same question, option (a) is that ruling, cited as `barter a5ae739:<line>`
(barter-lang `docs/PLAN.md` at a5ae739), unless the item says why not. Three
items are FOR USER ATTENTION: Q-S0-3, Q-S0-6 and Q-S0-17.

Readings of the request:

- Q-S0-1 R0 failures (section 2). (a) A failed check is a value: `Verdict A
  = accept A | reject Reason`, with the reasons of section 2 (barter
  a5ae739:39). (b) One reason only, `reject`, with no code. RULED (a).
- Q-S0-2 R1 formers (section 3). (a) The barter classes: `Enc` is the
  identity cell monad with a sealed eliminator, and `open` is a law-only
  monad morphism `Enc -> Id` (barter a5ae739:41). (b) `Sealed` is an opaque
  base type with no former. RULED (a).
- Q-S0-3 R2 strength. FOR USER ATTENTION. The ask says "precisely what is
  needed". This is stronger than the "only" of gavel-lang and barter-lang:
  it runs both ways. (a) A two-way rule: each base name has at least one
  use in an example program AND each role of design sec 2 has a name, with
  a gate row in S21. "Needed" is relative to the example corpus. It is not
  a theorem. (b) The one-way rule of barter-lang: no name without a use.
  RULED (a).
- Q-S0-4 Role map. (a) Design sec 2 (same shape as barter a5ae739:42). (b)
  A variant that the USER names. RULED (a).
- Q-S0-5 Base types. (a) The list of design sec 3 (barter a5ae739:43). It
  adds `Wide` and `Batch` to the first draft. (b) The same list without
  `Batch`, if Q-S0-14 is (c). RULED (a).

The pool:

- Q-S0-6 The pool invariant. FOR USER ATTENTION. (a) Integer reserves. The
  invariant is `x' * y' >= x * y` (the product never falls in a swap or a
  deposit), rounding always favors the pool, the swap output is a WITNESS
  checked by the division-free test, a swap is a function plus a law
  (Hedberg), and `k` is a quantity that grows, not an index. THIS IS A
  CHANGE from the pasted design, which keeps the exact level set
  `x * y = k`. The reason: integer reserves cannot stay on that level set.
  (b) Exact rationals. Refused: denominators grow without bound, so there
  is no static size bound. (c) Fixed-point reals. Refused: rounding breaks
  the law silently. RULED (a).
- Q-S0-7 Amount arithmetic. (a) No division: multiply, add, compare and
  select, with a static width rule. Reserves are under a `Params` cap of at
  most 2^64 - 1, and products are in a two-limb 128-bit `Wide`, so a
  multiply cannot overflow. A move past the cap is `reject over_cap`. Port
  gavel 86c2f30 and the barter total arithmetic (barter a5ae739:40).
  pontoon-lang differs from barter-lang: it multiplies two variables, not a
  variable by a public scalar. (b) Total division with a nonzero refinement.
  RULED (a).
- Q-S0-8 A decrease with no subtraction. Added at the hand build: the brief
  gives no way to lower a reserve. (a) The new reserve is a witness, and the
  test is `y' + dy = y` (design sec 4.2). (b) A total `sub : Amount ->
  Amount -> Verdict Amount`. RULED (a).
- Q-S0-9 Fee. barter-lang differs: it ruled no fee (barter a5ae739:48). A
  pool with no fee has no return for liquidity, so the fee is needed here.
  (a) A fee in basis points in `Params`, governed, kept in the pool, with
  its own two witness tests (design sec 4.2). (b) The fee inside the
  product test, as the brief said. This needs 142 bits at a cap of
  2^64 - 1, so it needs a cap near 2^57 or a third limb. (c) No fee in v1.
  With (a) or (b), a bridge move pays the fee on each leg. RULED (a).
- Q-S0-10 Liquidity shares. (a) `Shares` per pool. The first deposit sets
  shares to the asset amount (no square root). Later steps mint and burn by
  the cross-multiplied tests of design sec 4.3. Rounding favors the pool.
  (b) Committee-only liquidity, no shares in v1 (the bridge-lang reading).
  RULED (a).
  Reversed to (b) by Q-S6-3 (b) on 2026-11-08: committee-only liquidity in
  v1.
  Reversed again by Q-S8-4 (c) on 2026-11-09: provider shares are in S8, as
  in (a).
- Q-S0-11 The second reserve. Added at the hand build: the brief does not
  say what a pool pairs. (a) A domain asset and a virtual credit reserve
  (bridge-lang `docs/PLAN.md` sec 4.4), so one credit unit links all pools.
  (b) Two assets on one domain, with no link between domains. RULED (a).

The bridge:

- Q-S0-12 The bridge move. (a) A state machine in the log (design sec 4.4):
  every transition is one entry, both pool legs are in ONE entry, a
  nullifier per attestation stops a double claim, and a timeout is a VALUE.
  (b) Release at once with no refund path. Refused: a lost release strands
  value. bridge-lang needs no refund because its claim cannot fail on chain.
  RULED (a).
- Q-S0-13 Foreign finality. (a) `Params` holds a finality depth per
  `Domain`. A foreign reorg past that depth is EXTERNAL: the committee
  attested in error, and the language has no rollback. (b) A rollback entry
  in the log. RULED (a).
- Q-S0-14 Privacy. (a) Design sec 4.5: public reserves, sealed amounts,
  batches, only the net flow opens, a `Params` minimum batch size. This plan
  states the leak. (b) Encrypted reserves and the quote under FHE. The
  128-bit multiply gives a deep circuit: a later slice, if the T3 depth
  bound holds. (c) Public amounts, private ballots only. RULED (b).
- Q-S0-15 The role of `zkProof`. (a) A T2 relation: swap validity, the pool
  test and move correctness (barter a5ae739:44). (b) t attestations of
  correct evaluation, no proof. RULED (a).
- Q-S0-16 Time (section 5). (a) Progress is log height. No wall clock
  (barter a5ae739:46). Foreign height is data inside an `Attestation`,
  never a clock. (b) Log height plus a certified wall-clock stamp. RULED (a).

Governance:

- Q-S0-17 Self-amendment (design sec 5). FOR USER ATTENTION: option (a)
  amends rules as data, not code. (a) The rule is data in `Params` in a
  closed form, `amend` reads the rule that it can change, a new rule
  applies from h + 1, law G1 is the orbit-lang fixed point, and one static
  floor t >= t_min is in the type of `Params` (barter a5ae739:47). (b) The
  same with no floor. (c) An amendment can carry new pontoon-lang code.
  Refused in v1: it needs a checked compiler in `pontoond`, or R0 is lost at
  amendment time. RULED (a).
- Q-S0-18 Governed `Params`. (a) The list of design sec 5. An amendment to
  a pool parameter applies from h + 1 and cannot change reserves or shares
  (law G5). (b) A shorter list that the USER names. RULED (a).
- Q-S0-19 Price list of `langc serve`. (a) Governed in `Params`, with a
  static range of $0.01 to $0.20 in the type of `Params`, `reject
  bad_price` outside it, and `langc serve` asks a local `pontoond` for the
  list at the log head (barter a5ae739:49, 77 and 78). (b) A deploy setting.
  RULED (a).
- Q-S0-20 Ballots. (a) ZK eligibility and an FHE or MPC tally (barter
  a5ae739:50). (b) Signed ballots, t-of-n signatures only, no ballot
  secrecy. RULED (a).
- Q-S0-21 Hash. (a) An abstract `Hash`; Poseidon at T2 and in the crypto
  code (barter a5ae739:51). (b) Poseidon fixed in the language. RULED (a).

Targets and host:

- Q-S0-22 T2 format. (a) Noir (barter a5ae739:52). (b) arkworks R1CS.
  RULED (a).
- Q-S0-23 T3 scheme. (a) TFHE (barter a5ae739:53). (b) BFV. CKKS is refused
  in both: approximate arithmetic cannot hold the pool law. RULED (a).
- Q-S0-24 T4 protocol. Bristol Fashion is ruled. (a) Pin the authenticated
  garbling of Wang, Ranellucci and Katz (CCS 2017), with its corruption
  model ASSUMED as law M1 (barter a5ae739:54). (b) The protocol and its
  corruption model are EXTERNAL; `langc` does not check them (the brief's
  reading). Law M1 moves to EXTERNAL. RULED (a).
- Q-S0-25 Crypto location. (a) In `pontoond` behind a fixed host-import
  ABI, as the T1 ruling says: a port of the ratify-lang ABI and quorum-lang
  `src/crypto`. Each import gives a status word, and the module maps it to
  a `Verdict`. (b) In the module, as a guest prelude over a total `Word`
  type. The USER took (b) in barter-lang and gavel-lang (barter a5ae739:55),
  and (b) removes the ABI clause of T1. So this item does NOT follow the
  barter ruling by default. The USER rules it again. RULED (b).
- Q-S0-26 Kernel source for S2. (a) The barter-lang port at a8f0f52: the
  ratify-lang kernel (barter a5ae739:56), the total Wasm writer (df78228)
  and the trap row. (b) The ratify-lang kernel at a2322ef. RULED (a).
- Q-S0-27 How `pontoond` runs the module. (a) Its own C99 Wasm interpreter;
  node and wasmtime are oracles in the gate (barter a5ae739:57). (b) A
  wasmtime child process. RULED (a).
- Q-S0-28 `Log` as a free category. Added at the hand build. (a) `Log` is
  the list form of the bridge-lang `Trace` (free category on `Step`, a cell
  monad in the slice, bridge-lang `docs/PLAN.md` sec 4.1), and `replay` is
  its recursor, so law T1 is the TCM law. (b) `Log` is a plain list and T1
  is a theorem about it. RULED (a).

Agent route:

- Q-S0-29 `langc serve` routes. (a) JSON POST routes for the five tools and
  MCP streamable HTTP at `/mcp`, each behind x402 (barter a5ae739:58). (b)
  `/mcp` only. RULED (a).
- Q-S0-30 Price. (a) Tiered: $0.01 for check, fmt, explain, list-base and
  show-law; $0.05 for build (T1 module); $0.20 for the T2 to T4 exports
  (barter a5ae739:59). (b) A flat $0.01. RULED (a).
- Q-S0-31 Network. (a) USDC on Base mainnet; base-sepolia in tests (barter
  a5ae739:60). (b) A network that the USER names. RULED (a).
- Q-S0-32 `server.json`. (a) A `packages` entry (the stdio `langc mcp`
  bundle) and a `remotes` entry (the `/mcp` URL after the USER deploys),
  name `io.github.MavenRain/pontoon-lang` (barter a5ae739:61). (b)
  `packages` only. RULED (a).
- Q-S0-33 `openapi.yaml`. (a) OpenAPI 3.1; each route lists its 402 response
  with the x402 body schema and the price (barter a5ae739:62). (b) OpenAPI
  3.0. RULED (a).
- Q-S0-34 Funding files. (a) `.github/FUNDING.yml`, `funding.json`,
  `llms.txt`; no `.well-known/ai-donate.json` (barter a5ae739:63). (b) Also
  `.well-known/ai-donate.json`. RULED (a).
- Q-S0-35 Measurement. (a) `langc serve` writes a local count log; nothing
  leaves the host (barter a5ae739:64). (b) No count log. RULED (a).
- Q-S0-36 AgentFund. (a) This plan lists candidate milestones only; the USER
  runs any campaign (barter a5ae739:65). (b) No milestones in the plan.
  RULED (a).
- Q-S0-37 Agent framing. (a) The README gets the section "What an agent
  gets" in ROI terms (barter a5ae739:66). (b) No such section. RULED (a).
- Q-S0-38 x402 test network. (a) A local C stub facilitator, and also a
  public test-network facilitator row in the gate; the gate fails when the
  network or a test input is absent (barter a5ae739:67). (b) The local stub
  only. RULED (a).
- Q-S0-39 Token comparison. (a) count_tokens on programs with equal outputs
  (barter a5ae739:68). (b) A word count. RULED (a).
- Q-S0-40 Law buckets. (a) The four buckets of section 6; `laws_discharged`
  counts DISCHARGED rows only (barter a5ae739:69). (b) Three buckets.
  RULED (a).
- Q-S0-41 Refusal codes. (a) The fourteen codes of section 7 (barter
  a5ae739:70 ruled the first twelve). (b) One generic code with a text.
  RULED (a).
- Q-S0-42 The kit row "a trap is equal to a trap". (a) S3 changes it: R0
  makes a trap a failure on each target (barter a5ae739:71, done at barter
  a8f0f52). (b) Keep the row until S10 (T1). RULED (a).

S1 follow-ups (from the rulings that are not (a)):

- Q-S1-1 (from Q-S0-25 (b)) Module check set. (a) The module checks
  Poseidon, the certificate signatures, the Noir proofs (BN254 pairing), the
  MPC outputs and each TFHE decryption share, with a Noir proof for each
  share; `pontoond` has no crypto code. (b) The same without the share
  checks. RULED (a).
- Q-S1-2 (from Q-S0-25 (b)) MPC party program. (a) The module also runs the
  WRK rounds of one member, and `pontoond` carries the messages. (b) The
  module checks the MPC outputs only. RULED (a).
- Q-S1-3 (from Q-S1-2 (a)) Member links. (a) In member mode `pontoond` opens
  TCP links to the other members, with TLS by a proxy. (b) Each member talks
  only to the operator, who relays the messages. RULED (a).
- Q-S1-4 (from Q-S0-25 (b)) Randomness. (a) In member mode `pontoond` reads
  32 bytes from the OS (getentropy) for each run and gives them to the
  module as an input; the prelude expands them with ChaCha20 on `Word`. (b)
  One host import `random_bytes`. RULED (a).
- Q-S1-5 (from Q-S0-25 (b)) Prelude reference. (a) quorum-lang `src/crypto`
  is the reference and a C oracle in the gate. (b) Known-answer vectors
  only. RULED (a).
- Q-S1-6 (from Q-S0-14 (b)) Stage and fallback. (a) S5 to S13 build the plain
  meaning, S14 measures the depth and the USER sets the bound, and S14b seals
  the reserves and the quote if it holds. If it fails, the fallback of design
  sec 4.5 is v1 and the USER rules again. (b) Sealed from S5, with no
  fallback. RULED (a).
- Q-S1-7 (from Q-S0-14 (b)) Witness source. (a) A joint quote in T4, on
  shares from a masked threshold decryption. (b) A division circuit in T3.
  RULED (a).
- Q-S1-8 (from Q-S0-14 (b)) When a verdict opens. (a) At batch settlement,
  one outcome bit for each move, with `Reason` sealed. (b) At each step, as a
  third caller of `open`. RULED (a).
- Q-S1-9 (from Q-S0-14 (b)) What law C3 opens. FOR USER ATTENTION: the asset
  reserve is the custody balance on the foreign ledger, and a running sum of
  credit net flows from genesis gives the credit reserve. (a) The asset side
  only. (b) C3 as written, both sides. RULED (a).
- Q-S1-10 (from Q-S0-14 (b) and Q-S0-25 (b)) Who evaluates T3. (a) Members
  evaluate and certify, replay checks the certificates, and law C4 is
  ASSUMED. (b) Replay evaluates T3 again at each host. RULED (a).

### 1.3 Questions for the USER (S5)

Option (a) is the recommendation. The USER ruled each item on 2026-11-08
(table 1.1).

- Q-S5-1 The form of `Amount`, `Shares` and `Height`. (a) The width is in the
  type: families with one `Nat` field, total words that give `Option`, and
  `amMul` into `Wide`. There is no interval analysis. RULED (a).
- Q-S5-2 The code of a read. (a) A read of `Amount`, `Shares` or `Height` in a
  guest program gives `REFUSE_DIV`. A read of the other eight S5 types gives
  `REFUSE_BASE`. RULED (a).
- Q-S5-3 The parameter list of `Sealed`. (a) Each base type of design sec 3
  that exists. Another type gives `REFUSE_CELL`. RULED (a).
- Q-S5-4 The scope of S5. (a) The scalar types and the opaque types. The
  records wait for S6, S7 and S8. RULED (a).
- Q-S5-5 The guest type of a compare word. (a) `Sum Unit Unit` through the
  domain def `flagSum`. RULED (a).
- Q-S5-6 Is `Wide` a guest type? (a) No: it stays a kit type, and a guest uses
  it only inside a term. RULED (a).
- Q-S5-7 A guest `refl` proof whose ends unfold a domain word gets
  `REFUSE_DIV`. (a) Keep the read rule and record OI-22. RULED (a).
- Q-S5-8 An elim on a run-time `Sum Unit Unit` does not lower. (a) Split the
  kit files, keep the lowering for S6 and record OI-23. RULED (a).

### 1.4 Questions for the USER (S6)

The USER ruled each item on 2026-11-08 (table 1.1).

- Q-S6-1 The place and form of the laws P1 to P6 (OI-22). (a) Domain `law
  def`s in inversion form, with the arithmetic steps as proof notes and
  eval rows. RULED (a).
- Q-S6-2 The fee and the cap before the `Params` of S8. (a) A `PoolRule`
  record with a proof of `g <= 10000`, and `prMake`. RULED (a).
- Q-S6-3 The credit side of a liquidity step (OI-16). (b) Committee only:
  no provider liquidity in v1. RULED (b).
  Reversed to (c) by Q-S8-4 (c) on 2026-11-09: provider shares are in S8.
- Q-S6-4 The close of a pool (OI-10). (b) A governance close in S8. RULED
  (b).

### 1.5 Questions for the USER (S7)

The USER ruled each item on 2026-11-08 (table 1.1). No item is open.

- Q-S7-1 The bridge parameters, the nullifier set and the log entry of a
  quote before the `Params`, `State` and log of S8. (a) The stand-in
  records `BridgeRule`, `NfSet` and `Legs`. RULED (a).
- Q-S7-2 The place of the user intent (the destination and the floor).
  (a) Fields of `Attestation`; `Quote` holds only the two legs. RULED (a).
- Q-S7-3 The result of a move (OI-21). (a) The domain family `MoveEnd`;
  the kernel slot `Outcome` stays until S8. RULED (a).
- Q-S7-4 Denominations and the `Quoted` debt (OI-8, OI-9). (a) No
  denominations; a `Quoted` move stays a debt. RULED (a).

### 1.6 Questions for the USER (S8)

The USER ruled each item on 2026-11-09 (table 1.1). No item is open. The
defaults D1 to D6 of the S8 survey stand (not asked; section 4).

- Q-S8-1 The certificate of an amendment. (a) `Statement`, `Sigs`,
  `Certificate` and `ctCheck` in S8; the per-signature test is a stand-in
  until S8b. RULED (a).
- Q-S8-2 The place of the pool close (Q-S6-4 (b)). (a) A field of
  `Amendment`; the residue goes to the payouts. RULED (a).
- Q-S8-3 The genesis pools (OI-12). (a) A `Genesis` record that starts
  the replay, not a log entry. RULED (a).
- Q-S8-4 The provider shares (OI-24). (c) In S8; this reverses Q-S6-3
  (b). RULED (c).
- Q-S8-5 A close of a pool with provider shares. (a) Valid only when the
  committee key holds all the shares. RULED (a).

### 1.7 Questions for the USER (S8b)

The USER ruled each item on 2026-11-09 (table 1.1). No item is open.

- Q-S8b-1 The split of the crypto prelude part 1. (a) Two slices, as in
  barter-lang: S8b and a new slice S8b2. RULED (a).
- Q-S8b-2 The signature scheme. (a) Schnorr on BN254 G1, with a
  Poseidon challenge. RULED (a).
- Q-S8b-3 The `Key` and `Sig` types. (a) Prelude records over G1 and Fr.
  RULED (a).
- Q-S8b-4 The cost of the field and curve multiply in `langc eval`. (a)
  Native `feMulC` and `ptMulC`; the guest `feMul` is the specification.
  RULED (a).

### 1.8 Questions for the USER (S8b2)

The USER ruled each item on 2026-11-09 or 2026-11-10 (table 1.1). No item
is open.

- Q-S8b2-1 The hash of the Schnorr challenge. (b) Poseidon, with no guest
  Keccak. RULED (b).
- Q-S8b2-2 The gavel-lang rulings for the seal, the memo and `wEq x x`.
  (a) Port them. RULED (a).
- Q-S8b2-3 The amendment message. (a) `hsMsg` with the tag 2 over
  `natFe`. RULED (a).
- Q-S8b2-4 The challenge layout. (a) x mod r, then the `poseidon2` tree,
  with e canonical. RULED (a).
- Q-S8b2-U3-ORDER The place of the crypto block. The flag words and the
  crypto block go above the base types (rule R3). RULED.
- Q-S8b2-U3-OOM The arena limit after the crypto block. Measure the
  cause, then set the limit to 2 GiB. RULED.

### 1.9 Questions for the USER (S8c)

The USER ruled each item on 2026-11-11 (table 1.1). No item is open.

- Q-S8c-1 The proof system of the Noir verifier. (a) Groth16 on the Noir
  R1CS, as in gavel-lang. RULED (a).
- Q-S8c-2 The cut. (a) S8c is the pairing, `pairCheckC`, `g16Verify` and
  the oracle; S8c2 is the pontoon circuits and the share proof. RULED (a).
- Q-S8c-3 The golden vector of S8c. (a) The gavel-lang `elig` vector as
  test-only constants in `test/crypto/g16.lang`. RULED (a).
- Q-S8c-4 The two gavel-lang rules that the port carries: the fuel of
  40000000 steps for each declaration and the G2 point check. (a) Keep
  both. RULED (a).
- Q-S8c-5 The mutant m8 (the bits of `finalExp`) is LIVE: no row runs the
  full spec loop of `pairCheck` under the arena limit. (a) Accept it in
  S8c; S8c2 adds a C `final_exp` digest row. RULED (a). Amended by
  Q-S8c2-5 (iii): S8c2 adds no `final_exp` row, and m8 stays LIVE.

### 1.10 Questions for the USER (S8c2)

The USER ruled each item on 2026-11-11 (table 1.1). No item is open.

- Q-S8c2-1 The cut of S8c2. (b) Keep Q-S8c-2 (a): S8c2 also writes the
  pontoon circuits by hand; cut S8c2a (the verifier side) and S8c2b (the
  circuits). RULED (b).
- Q-S8c2-2 The tools of S8c2b. (c) Claude writes and runs the generation
  script with the gavel-lang pins. RULED (c).
- Q-S8c2-3 The circuits of S8c2b. (c) 6 circuits: swap, attest, quote,
  release and refund, ballot eligibility, the share stub. RULED (c).
- Q-S8c2-4 The statement of a circuit: one public input, the `hsMsg`
  digest of all its checker inputs. RULED.
- Q-S8c2-5 The mutant m8: a `finalExp` row runs out of the arena. (iii)
  m8 stays LIVE. RULED (iii).

### 1.11 Questions for the USER (S8c2b)

The USER ruled each item on 2026-11-12 (table 1.1). No item is open.

- Q-S8c2b-1 The eligibility relation. (a) DL defs in the gavel shape at
  the field level, Merkle depth 8. RULED (a).
- Q-S8c2b-2 The attest non-membership witness. (b) An indexed Merkle
  tree of depth 4 (the low leaf). RULED (b).
- Q-S8c2b-3 The quote circuit. (a) One circuit with all 37 checker
  inputs, on the Hermez ptau 15. RULED (a).
- Q-S8c2b-4 The D6 test data. (a) Port `el_msg`, `elig_rows`, the
  `EL_*` and `EL2_*` names and `EL_CM` only. RULED (a).

### 1.12 Questions for the USER (S8d)

The USER ruled each item on 2026-11-14 (table 1.1). No item is open.

- Q-S8d-1 The port route of ChaCha20 and the seed. (a) Port the
  gavel-lang block, its kit rows and its C oracle rows. RULED (a).
- Q-S8d-2 The seed and stream layout. (a) Words only: one block of 16
  Words for each seed, stream tag and block index. RULED (a).
- Q-S8d-3 The MPC output check. (a) n-of-n attestations (the
  recommendation). (b) A t-of-n certificate on the rule of Q-S1-10 (a).
  RULED (b).
- Q-S8d-4 The commit shape and the checker. (a) One commit, kit rows,
  no checker change. RULED (a).

### 1.13 Questions for the USER (S9)

The USER ruled each item on 2026-11-14 (table 1.1). No item is open.

- Q-S9-1 The scope of the map. (a) The full map with the kernel suffix
  and the 4 "no cause" notes. (b) Only the map of Q-S4-1 (a) (`CELL`,
  and the split of `LAW`), with the kernel suffix; the other section 7
  codes get a note. (c) The map of Q-S4-1 (a) in the JSON only; the
  text line keeps the kernel codes. RULED (a).
- Q-S9-2 The rule of OI-34. (a) The list of 11 names. (b) The list and
  the ChaCha names. (c) The type rule. RULED (a).
- Q-S9-3 The JSON shape. (a) The barter shape. (b) The tranche shape
  with spans and fix edits. RULED (a).
- Q-S9-4 The scope of fmt. (a) The port; no repo file changes. (b) The
  port, then a cut S9c that rewrites the repo `.lang` files. (c) No
  comments in the output. RULED (a).

### 1.14 Questions for the USER (S10)

The USER ruled each item on 2026-11-22 (table 1.1). No item is open.
S10a note: `quoteT1` (`Verdict Legs`, 23 out words) does not fit the 8
out words of the host form, thus it goes to S10b.

- Q-S10-1 The T1 input and result form. (a) The gavel-lang S9a form:
  memory export, host region, a list as a count word and its elements,
  a status result (1 = a list count above 1024), out words, wrapper defs
  in `domain/t1.lang`. (b) Scalars only: no list, thus no replay in the
  module. (c) The permit-lang form: a state region with a data section.
  RULED (a).
- Q-S10-2 The fuel on Wasm. (a) No fuel in the module: each loop has a
  static count or a bounded walk, and a step limit of the interpreter is
  a question of S11. (b) A step counter in the module that gives a
  status at 0. RULED (a).
- Q-S10-3 The cut. (a) Three slices S10a, S10b and S10c. (b) Two slices:
  S10a with the replay shape, then the crypto. (c) One slice. RULED (a).
- Q-S10-4 The S9-close items. (a) S10a edits the README.md Status line,
  AGENTS.md lines 3-4 and the gate table of `docs/host/README.md`, and
  the 5 hint texts stay. (b) S10a edits only the gate table. (c) No doc
  edit in S10. RULED (a).

### 1.15 Questions for the USER (S10b)

The USER ruled each item from 2026-11-25 to 2026-12-02. Table 1.1 has
the items that change the language or the host form. No item is open.
An item with no option list gives only the option that the USER chose.
The comments in `src` use the names of the rulings: 6a is Q-S10b-6, 7a
is Q-S10b-7, 9a is Q-S10b-9 to Q-S10b-12, 11a is Q-S10b-14, 13a is
Q-S10b-16, and 14a is Q-S10b-17.

- Q-S10b-1 The crypto in Wasm. (a) A call in the IR: one module function
  for each prelude def. (b) Inline, with an arena reset for each entry
  and a higher depth limit. (c) Host imports (a change of the plan
  rules). RULED (a).
- Q-S10b-2 The result of `govAmend`. (a) The verdict tag and the `Reason`
  (2 words); the host builds the new `Params`. (b) A list out region (a
  change of the ABI of Q-S10-1 (a)). (c) `govAmend` goes to S10c with
  `govReplay`. RULED (a).
- Q-S10b-3 `attest` (13 out words) and `quote` (23) against the cap 8.
  (a) `IR_OUT_WORDS_MAX` 24, and the host region moves from byte 64. (b)
  Wrappers that give a smaller family. (c) Both stay refused. RULED (a).
- Q-S10b-4 The cut. (a) S10b1 = the call, the prelude of `mpcCert` and
  `govAmend`, and the 4 entries; S10b2 = `pairCheck` and `g16Verify`. (b)
  One slice. (c) S10b1 = the call with `attest` and `quote` only. RULED
  (a).
- Q-S10b-5 A stuck `elim` with a function motive over a spine with one
  shared tail. RULED (a): an IR IF with a value result for each bit; a
  fresh local carries the value.
- Q-S10b-6 `natFe` on a run-time `Nat`. RULED (a): `feToMont frMod (fe lo
  hi 0 0 0 0 0 0)`, with an equality row against the guest fold.
- Q-S10b-7 The sealed defs. RULED (a): `feInv`, `poseidon2` and `natFe`
  are sealed (6 names); `SEAL_MAX` 8 and `HELPER_ARGS_MAX` 6.
- Q-S10b-8 The unit of the entries. (a) First `attestT1` and `quoteT1`,
  then the list form with elements of more than 1 word, then `mpcCertT1`
  and `govAmendT1`. (b) One unit for the 4 entries. (c) Only `attestT1`
  and `quoteT1`. RULED (a).
- Q-S10b-9 The width of a list element. (a) A fixed width from the type:
  the words of the fields, at most 40. (b) A width word in the list
  header. RULED (a).
- Q-S10b-10 The list bounds. (a) `Members` 16, `Sigs` 16, the other lists
  1024. (b) `Members` 64, `Sigs` 64. (c) `Members` 16, `Sigs` 16, the
  other lists 256. RULED (a).
- Q-S10b-11 The list region. (a) 8 (1 + B k) bytes for each list, in
  parameter order from byte 192. (b) One stride for all lists. RULED (a).
- Q-S10b-12 The pool wire. (a) The host list `PoolWire` in
  `domain/t1.lang` and a guest fold to `PoolSet` (`none` =
  `reject overCap`); `PoolWire` goes to `domain/domain.lang` only if a
  probe shows a refusal. (b) `PoolWire` in `domain/domain.lang` next to
  `PoolSet`. RULED (a). A program cannot declare a family, thus
  `PoolWire` is in `domain/domain.lang`.
- Q-S10b-13 The heap of `mpcCertT1` and `govAmendT1`. (a) A heap mark and
  reset at a helper call with a scalar result. (b) `IR_HEAP_WORDS_MAX`
  2^32. (c) Defer the 2 entries. (d) Smaller bounds. RULED (a). No helper
  has a scalar result, thus Q-S10b-14 gives the form.
- Q-S10b-14 The helpers with a flag result. RULED (a): a helper of
  `schnorrCheck` or `pairCheck` gives the tag word, and the caller keeps
  the heap pointer over the call. Copy-out and a defer were not chosen.
- Q-S10b-15 The walk of `ctCount`. (a) `ctCount` takes `e` apart as an
  `Fe` before its walk. (b) A lowering change for a sealed helper on open
  arguments. (c) Copy-out. (d) Defer the 2 entries. RULED (a).
- Q-S10b-16 The count of Wasm locals. (a) Slot reuse in the Wasm writer,
  and a refusal at build above the engine limits. (b) A reuse rule in the
  lowering. (c) A refusal only. (d) A split into helpers. RULED (a).
- Q-S10b-17 The refused build. RULED (a): `src/main.c` prints no empty
  diagnostic line, and it removes the output file.
- Q-S10b-18 The module size limit of `test/notraptool.c`. RULED (a):
  `MODULE_MAX` 64 MiB, a limit of a test tool, not a cap of the language.
- Q-S10b-19 An output path below `/dev/`. (a) Remove each refused output.
  (b) No remove when the path starts with `/dev/`. (c) Write the module
  to memory first, then make one write to the file. RULED (b).
- Q-S10b-20 The proof of the 2 engine limits. (a) A limit run with a
  temporary edit. (b) Test builds with small limits. (c) Real fixtures
  that reach the limits. RULED (c).
- Q-S10b-21 The proof of the heap refusal of a helper in
  `src/front/lower.c`. RULED (a): a read of the code is the proof; no
  gate row.
- Q-S10b2-1 The loop form for pairing folds. (a) Lower a fold over a
  closed bit list or host list with a first-order acc to an IR loop with
  step helpers and heap mark reset. RULED (a).
- Q-S10b2-2 The entry form of `pairCheckT1` and `g16VerifyT1`. (a) Split
  host lists `G1s` and `G2s` for `pairCheckT1` (`Amount` result), proof
  and pubs host lists with a closed vk for `g16VerifyT1`. RULED (a).
- Q-S10b2-3 The S10b2 cut. (a) S10b2a = loop form, pairing helpers, `G1s`
  and `G2s`, `pairCheckT1` and rows; S10b2b = `g16VerifyT1` and rows.
  RULED (a).
- Q-S10b2-4 The silent drop above `ENTRY_PARAMS_MAX` 64 (probe B3). (a)
  Check `entry_of` read-only in u1, then ask. RULED (a).
- Q-S10b2-5 The bound of `G1s` and `G2s`. (a) 16 (`LIST_BOUNDS`, same as
  `Members` and `Sigs`). RULED (a).
- Q-S10b2-6 The count rule of `pairCheckT1`. (a) Differ gives `Amount` 0
  in the guest language; two empty lists give `Amount` 1 (EIP-197). RULED
  (a).
- Q-S10b2-7 The B3 fix in `entry_of`. (a) Refuse with `ENTRY_PARAMS`
  above 64 entry-typed parameters; cap stays 64; no 0-entry refusal.
  RULED (a).
- Q-S10b2-8 The accumulator form of a loop step helper. (a) Out-slot
  address parameter (`IR_STMT_PUT`), copy-in, write-back and mark reset
  at the call node. RULED (a).
- Q-S10b2-9 The limits of the loop accumulator slot. (a) Separate slot
  limits `ACC_SLOT_WORDS_MAX` 256 and `ACC_NEST_DEPTH_MAX` 6; entry caps
  do not change. RULED (a).
- Q-S10b2-10 The key of a loop step helper. (a) Def-keyed step through
  the `helper_call` mask form. RULED (a).
- Q-S10b2-11 Keeping the 4 loop defs as `OP_DEF_APP` at lowering. (a)
  Seal `f12PowFrom`, `millerBits`, `g2MulBits` and `pairLoop` and raise
  `SEAL_MAX` from 8 to 16. RULED (a).
- Q-S10b2-12 The `pairLoop` cons arm. (a) Rewrite `pairLoop` with
  `PairAcc` so the cons arm is `ih X`. RULED (a).
- Q-S10b2-13 The loop body size against `WASM_BODY_BYTES_MAX`. (a) Put
  `f12Mul`, `f12Inv`, `mDblS` and `mAddS` in `SEALED_DEFS` and
  `HELPER_DEFS`; no cap change. RULED (a).
- Q-S10b2-14 The helper count cap. (a) Raise `HELPERS_MAX` from 32 to 64.
  RULED (a).
- Q-S10b2-15 `Pt2` (32 words) above `ENTRY_OUT_WORDS_MAX` 24 in
  `host_sum`. (a) Split the `G2s` element into two `Fp2` fields (16 words
  each, same wire X then Y); names `g2HeadX` and `g2HeadY` confirmed by
  USER because `g2X` and `g2Y` clash with `G2P` (rule R4). RULED (a).
- Q-S10b2b-1 Entry form, bounds and checks of `g16VerifyT1`. (a) Host lists
  `(p1 : G1s) -> (p2 : G2s) -> (ps : G16Pubs) -> Amount` (`G16Pubs` bound
  16 in `LIST_BOUNDS`, `p1 = [A, C]` len 2, `p2 = [B]` len 1, closed swap
  vk, canonical `< p` and `< r` checks, `Amount` 0 on mismatch, `vkFold`
  loop with `VkAcc`, closed-spine `pairLoop` in host entries). RULED (a).
- Q-S10b2b-2 Handling `t1.wasm` size, helper count and `node` peak RSS near
  4.0 GB. (a) Deduplicate 3-arg `builtin_spec` and `poseidon2` data masks,
  make `pairStep` a sealed helper (16 of 16), and keep default `node` with
  no flags in `test/gate.sh`. RULED (a).
- Q-S10b2b-3 Compiler caps and Part 2 start. (a) Keep `HELPERS_MAX` 64 and
  `SEAL_MAX` 16 unchanged (23 helpers, 16 sealed defs). RULED (a).

### 1.16 Questions for the USER (S10c)

The USER ruled each item on 2026-12-02 (table 1.1). No item is open.

- Q-S10c-1 Entry form, `Entry` kinds and `LogWire` bound for `govReplayT1`.
  (a) Form (a): one tagged `LogWire` host list (29 words for each element,
  bound 16) covering the 6 non-amend `Entry` kinds (`enAttest`, `enQuote`,
  `enRelease`, `enRefund`, `enAdd`, `enRemove`); `enAmend` stays out of
  `govReplayT1` (covered by `govAmendT1`); tag 6 or above or bad `Side`
  rejects with `badWitness`. RULED (a).
- Q-S10c-2 Genesis parameter form (`Holdings` nests `Holding` -> `Key` ->
  `Pt1` -> `Fe` at depth 4 > `HOST_NEST_DEPTH` 3). (a) Full
  `Genesis` matching `govAmendT1` old `Params` (18 scalars plus `Members`,
  `PoolWire`, `Depths`, `Prices`) plus `Pools` (5 words, bound 16) and flat
  `HoldingWire` (19 words, bound 16, depth 3); `vdWith` builds `pmFloor`
  and `pmRange` (25 parameters <= 64). RULED (a).
- Q-S10c-3 Result form of `govReplayT1` within `ENTRY_OUT_WORDS_MAX` 24.
  (a) `Verdict ReplaySummary` with 14 fields (15 out words: verdict tag,
  `ssAt`, 6 list counts and 7 totals for pool asset/credit/shares, holding
  shares, payout asset/credit and release amount). RULED (a).
- Q-S10c-4 Compiler caps and `LIST_BOUNDS` for `govReplayT1`. (a) Keep
  `SEAL_MAX` 16 of 16 unchanged (first-order `lwRev` and `elim_walk` need 0
  new sealed, loop or helper defs); add 7 `LIST_BOUNDS` rows (`Pools` 16,
  `HoldingWire` 16, `Holdings` 32, `Moves` 16, `Payouts` 16, `Releases` 16,
  `LogWire` 16). RULED (a).
- Q-S11-1 `pontoond` CLI, genesis/log format and `enAmend` dispatch. (a) 3
  subcommands (`call`, `replay`, `check`), line-oriented ASCII log, hybrid
  dispatch keeping `domain/t1.lang` unchanged (`govReplayT1` direct for <= 16
  non-amend logs; step-by-step T1 calls plus `govAmendT1` plus 1-entry
  `govReplayT1` for `add`/`remove` across `enAmend` boundaries under law G2).
  RULED (a).
- Q-S11-2 Interpreter step limit (Q-S10-2) and runtime caps. (a) 50B default
  step limit with `--limit N` (`0` = unlimited), call depth 256, value stack
  65536, locals 262144, control depth 4096 and memory 16384 pages (1 GiB).
  RULED (a).
- Q-S11-3 Quoter vs `pontoond` before S14b (OI-13). (a) External or caller
  quoter supplies quote witnesses; `pontoond` stays a pure verifier and
  replayer with zero duplicated AMM math in C. RULED (a).
- Q-S11-4 Gate integration, `wasmtime` oracle and diff budget. (a) Single
  slice within 2900 changed lines; run `build/pontoond` alongside `node` on all
  4210 cases plus replay/negative/zero-crypto checks, and `wasmtime` 48.0.1
  oracle on small scalar modules only (never `t1.wasm`). RULED (a).

### 1.17 Questions for the USER (S13)

The USER ruled each item on 2026-12-03 (table 1.1). No item is open.

- Q-S13-1 CLI shape for T2 relation export. (a) `langc [--kit] t2 NAME PROG`
  writes `main.nr` on stdout; `langc [--kit] t2 -o DIR NAME PROG` writes
  `DIR/main.nr` and `DIR/Nargo.toml` (`name = "t2_NAME"`). NAME is one of
  `swap`, `attest`, `quote`, `relref`, `elig`, `share`. Exit 0 ok, 1 refused
  or `T2_DRIFT`, 2 usage or IO. RULED (a).
- Q-S13-2 Export strategy and golden parity. (a) Hybrid DL-checked tables in
  `src/front/t2.{h,c}`: C tables keep input names, Noir types and relation
  bodies; the exporter inspects checked Core terms of `dgSwap`..`dgShare`
  without calling the evaluator (OI-31), extracts `TAG_DIG`, `N` (with the
  `feZero` odd-count pad), wrapper kinds, and full parameter and projection
  paths, rejects any drift
  against the table with exit 1 (`T2_DRIFT`), and extracts domain globals
  (`bps`, `nfLeaf`, `nfNode`, `mkNode`, `bl*`, `nfRoot4` depth). The export
  has no comments and no `#[test]` fns; the gate strips them from the golden
  `main.nr` with `test/noir/t2-strip.pl` for structural `cmp` and byte-`cmp`s
  `Nargo.toml`. RULED (a).
- Q-S13-3 Open items OI-20 and OI-28 to OI-30. (a) Defer OI-20 to S14b (S13
  exports clear-witness relations only); close OI-28 as a nonzero-nullifier
  precondition with 2 eval rows (`atT2` vs `atT2x` at 0); narrow OI-29 with
  16-value `nfRoot4` rows and stated cap of 15 (stays open); narrow OI-30 with
  `atT2`/`atT2x` agreement rows on `{3, 7, 12}` (stays open). RULED (a).
- Q-S13-4 Gate rows, mutants and diff budget. (a) 6 structural `main.nr` `cmp`
  rows, 6 `Nargo.toml` byte `cmp` rows, `--kit` parity, usage/IO/refusal/drift
  rows, OI eval rows in `test/eval/expect.txt`, 13 `make -B` mutants,
  `t1.wasm` unchanged, no `nargo`/`snarkjs` in `test/gate.sh`, within 2900
  lines. RULED (a).

### 1.18 Questions for the USER (S14)

Option (a) is the recommendation. The USER ruled each item on 2026-12-03
(table 1.1).

- Q-S14-1 T3 CLI, Radix-4 circuit format, and static PBS depth bound (OI-14,
  Q-S1-6 (a)). (a) Static bound 40, Radix-4 `MESSAGE_2_CARRY_2` (5:2 Dadda +
  Sklansky), `langc [--kit] t3 [-o DIR] [--depth-bound N] NAME PROG` (`NAME`
  = `swap` | `swap-floor`), dedicated `REFUSE_DEPTH` and `T3_DRIFT`; accepts
  `swap` (33) and `swap-floor` (34) with +6 headroom for S14b; OI-14 closed
  at 40, OI-15 stays open. (b) Bound 48. (c) Bound 34. (d) Bound 24 (fallback
  to design sec 4.5). RULED (a).
- Q-S14-2 Scope of the TFHE decryption-share check in S14 vs S14b (Q-S1-1
  (a)). (a) Keep `t2 share` / `shStubT` unchanged in S14 (`t1.wasm`
  untouched); add minimal `src/crypto/tfhe.{h,c}` and `test/t3tool.c` (never
  linked into `pontoond` or `langc`) verifying (n=5, t=2) Shamir LWE partial
  decryption, Lagrange combine, commitment binding, and bad-share/quorum
  rejection; defer `shStubT` Noir upgrade to S14b with OI-6/OI-18. (b) Defer
  all share-check C code to S14b. (c) Replace `shStubT` now. RULED (a).
- Q-S14-3 Gate integration, mutants, and diff budget. (a) Full gate with 2
  golden T3 exports (`.t3` + `.json`), `--kit` parity, `REFUSE_DEPTH` /
  `T3_DRIFT` / usage refusals, `build/t3tool` (22 parity vectors x 2 circuits,
  39 real TFHE PBS, 12 ok / 7 refused share rows), `review.sh` `pontoond` TFHE
  ban, 14 `make -B` mutants, zero external tools, within 2900 lines. (b)
  Plaintext-DAG-only gate without real TFHE ciphertexts. RULED (a).

### 1.19 Questions for the USER (S15)

Option (a) is the recommendation. The USER ruled each item on 2026-12-04
(table 1.1).

- Q-S15-1 T4 CLI, circuit set and widths, non-restoring vs restoring division,
  and Bristol Fashion golden strategy. (a) `langc [--kit] t4 [-o DIR] NAME
  PROG` with 3 64/128-bit non-restoring pure `{AND, XOR, INV}` LSB-first
  circuits (`quote` 30,788 AND / 122,146 gates / 3.16 MiB, `quote-leg` 15,489
  AND / 61,266 gates / 1.53 MiB, `tally` M=16 weighted 2,128 AND / 6,557 gates
  / 148 KiB) and compact goldens in `test/t4/` (3 JSON manifests + `sha256.txt`
  + 9-line `fa1.bristol`). (b) Two circuits only (`quote` and `tally`). (c)
  Restoring division (+30.7% ANDs). (d) Unweighted `tally-unit` plus 16-bit raw
  goldens. RULED (a).
- Q-S15-2 OI-18 masked threshold decryption law and prelude placement, and
  `domain/domain.lang` / `t1.wasm` invariance in S15. (a) Pin the law (C1
  `open` homomorphism `unmask (maskDec c r) == open c`, C3 privacy, Z1/C4 share
  proofs) and prelude placement (after `mpcCert` beside `shStubT`) in
  `docs/PLAN.md`, deferring the `domain/domain.lang` edit to S14b so
  `domain/domain.lang`, `t1.wasm` (22837464 B), and all 24 T5 JSON goldens stay
  untouched in S15. (b) Add `maskDec` and `maskDecOk` to `domain/domain.lang`
  now. (c) Defer OI-18 without pinning. RULED (a).
- Q-S15-3 Gate integration, `build/t4tool`, `langc eval` agreement, `review.sh`
  `pontoond` zero-crypto guard, 14 `make -B` mutants, and diff budget. (a) Full
  gate (3 circuit stdout/`-o DIR`/`--kit`/JSON/SHA-256 checks, `T4_DRIFT` /
  usage / IO / dynamic `bps` & `tMin` rows, `build/t4tool` 8/8 `fa1` + 6 format
  refusals + 312 clear-vs-Bristol parity vectors, live `langc --kit eval`
  `swapT1`/`quoteT1` parity, `fronttool` T4 rows, `review.sh` Bristol/WRK ban,
  14 `make -B` mutants, zero external deps, within 2900 lines). (b) Skip live
  `langc eval` rows. (c) Export-only goldens without `build/t4tool`. RULED (a).

### 1.20 Questions for the USER (S15b)

Option (a) is the recommendation. The USER ruled each item on 2026-12-04
(table 1.1).

- Q-S15b-1 WRK primitives and module split. (a) Separate `domain/wrk.lang` ->
  `build/wrk.wasm` plus non-law WRK families/defs (`Blk128`, `gfMul128`,
  ChaCha20 `ccBlockOf` garble/eval/hash, KOS15/LaAND steps, BN254 `ptMulC`
  Chou-Orlandi base OT) appended to `domain/domain.lang` with `REFUSE_WORD`
  guest guards, keeping `t1.wasm` and all 24 T5 JSON goldens unchanged. (b) Add
  WRK entries into `domain/t1.lang`. (c) Reuse only existing `domain.lang`
  types without WRK families. RULED (a).
- Q-S15b-2 Engine limits (round message I/O and Base OT step budget). (a)
  Per-row/per-step/per-OT pure entries via `pontoond call wrk.wasm -` batch
  mode (zero `langc`/`pontoond` cap raises; Base OT called per-OT and amortized
  once per epoch so every call stays far below 50B steps). (b) New bulk
  linear-memory I/O path in `langc` and `pontoond`. (c) Add a fixed-base
  precomputed `G` table for Base OT. RULED (a).
- Q-S15b-3 OI-36 (`mpcCert` t-of-n vs law M1 dishonest majority). (a) Dual
  mode: keep `mpcCert` (t-of-n, `t1.wasm` frozen) and add `mpcCertAll` (n-of-n
  distinct-member unanimity with `n >= tMin`) in `domain/domain.lang` and
  `domain/wrk.lang`. (b) Replace `mpcCert` with n-of-n unanimity. (c) Keep
  t-of-n only and document the narrowed scope. RULED (a).
- Q-S15b-4 Gate integration and diff budget. (a) Standalone zero-crypto
  `build/wrktool` (full C99 Stage A on `fa1`/`tally`/`quote-leg`/`quote` for
  `n=2,3,5` and Stage B on `fa1`/`tally` for `n=2,3,5` plus `quote-leg`/`quote`
  for `n=2,3`), `pontoond` Wasm batch parity on `fa1` (8/8, `n=2,3,4,5`) + full
  `tally` (`n=3,5`) + 64 sampled `quote` AND gates (`n=3,5`; 1,920 rows) + 10
  `mpcCertAllW` Schnorr rows, 4-OT BN254 Base OT parity + half-A distinctness +
  7 bad-input rejects, Stage A/B cheating refusal rows, extended `review.sh`
  `pontoond` zero-crypto guard, `make -B` mutants. (b) Full 30,788-AND `quote`
  in `pontoond`. (c) Stage A Wasm parity only. RULED (a).
- Q-S15c-1 Member mode CLI, framing and `getentropy`. (a) `pontoond member
  MODULE PLAN --id I --n N --bind HOST:PORT [--peer J=HOST:PORT]...
  [--timeout-ms T] [--trace FILE]` (no `--peer` binds port 0, prints `port P`,
  reads `J HOST:PORT` lines and `go` on stdin); mesh `I` dials `J < I` and
  accepts `J > I` with bidirectional HELLO; u32 BE length (16 MiB cap), u8 kind
  (`HELLO`/`DATA`/`ABORT`/`DONE`), u32 BE round, u64 BE words; exit 0/1/2 with
  `ABORT` to live peers before exit 1; always-on 32-byte `getentropy` (`seed
  0..7`, no `--seed-hex`); non-repeat checked by `--trace` raw frames. (b) Add
  a `--seed-hex` test flag. RULED (a).
- Q-S15c-2 Zero-crypto round sequencing boundary. (a) Protocol-agnostic plan VM
  in `pontoond` (`set`, `copy`, `xor`, `idx2`, `pick`, `call`, `check`, `eq`,
  `send`, `recv`, `out`, `halt`) executing loaded Wasm entries in-process, with
  plans from `build/wrktool plan CIRC N I`, new `seedWordsW(sd0..sd7, ctr)` in
  `domain/wrk.lang` (`sdExpand` inside the module), and an added `review.sh`
  RNG ban in `src/pontoond`. (b) External orchestrator calling `pontoond` over
  stdio. (c) Module-driven rounds with bulk linear-memory I/O. RULED (a).
- Q-S15c-3 Live TCP gate scope. (a) Full gate: live `fa1` `n=2,3` (8/8), live
  `tally` `n=3` (2/2), cheating peer (`ABORT`, all `n` exit 1), `peer-closed`,
  `timeout`, `frame-cap`, `bad-hello`, `bad-round`, non-repeat, `--peer` CLI
  mode, `review.sh` RNG ban, `make -B` mutants (cap 2,900 diff lines). (b) `fa1`
  only live, deferring `tally` `n=3`. RULED (a).

### 1.21 Questions for the USER (S14b)

Option (a) is the recommendation. The USER ruled each item on 2026-12-05
(table 1.1).

- Q-S14b-1 OI-15: where the T3 PBS evaluation runs. (a) Native C99 member
  worker (`build/t3tool` family, never linked into `pontoond` or `langc`) runs
  T3 PBS evaluation; the module checks each decryption share and the committee
  certificate (Q-S1-1 (a)); replay checks certificates only (Q-S1-10 (a)); law
  C4 stays ASSUMED; `pontoond` stays zero-crypto and integer-only; section 8.2
  T1 drops "the T3 evaluation" in the module; OI-15 closes with the native
  numbers. (b) Integer NTT PBS as guest code on `pontoond` (~25-38 h/swap).
  (c) Defer S14b to the design sec 4.5 fallback. RULED (a).
- Q-S14b-2 Placement of `maskDec`, `maskDecOk`, sealed move state (OI-17),
  sealed settlement, and new host entries. (a) `maskDec` + `law def maskDecOk`
  in `domain/domain.lang` immediately after `mpcCert` (Q-S15-2 (a) pin), with
  sealed move state (OI-17) and sealed settlement in `domain/domain.lang`; host
  entries in a new module `domain/seal.lang` (`build/seal.wasm`); `domain/t1.lang`
  and `t1.wasm` stay frozen; 9 T5 JSON goldens move `domain_law_defs` 68 -> 69;
  buckets stay 16/5/2/3 = 26. (b) Entries in `domain/t1.lang` (`t1.wasm`
  changes). (c) Plain `def` `maskDecOk` in `domain/seal.lang`. RULED (a).
- Q-S14b-3 Gate scope, mutants, and diff budget. (a) Split: S14b = 3 T3
  circuits (`swap-seal`, `swap-floor-seal`, `mask`) + 6 goldens, `maskDec` /
  `maskDecOk`, sealed move state, sealed settlement types and laws, `t3tool`
  rows (parity vectors, bounded real PBS, C1 differential on (n=5, t=2) shares),
  14 `make -B` mutants, 2,900 diff lines; S14b2 = `domain/seal.lang`
  (`build/seal.wasm`) share and certificate entries, native member worker
  evaluation, law C4, live member-mode settlement run, 14 mutants, 2,900 lines.
  (b) Single slice with 4,500-line cap. (c) Single slice with reduced gate.
  RULED (a).

### 1.22 Questions for the USER (S14b2)

Option (a) is the recommendation. The USER ruled each item on 2026-12-06
(table 1.1). S14b2 is sealed reserves part 2 (the second half of Q-S14b-3 (a)).

- Q-S14b2-1 The worker and the real-PBS bound. (a) A new native C99 member
  worker `build/sealworker` (`test/sealworker.c`, never linked into `pontoond`
  or `langc`) walks the full `mask` DAG (144 PBS) and an 8-block `mux64`
  sample (24 PBS) through 5 to 7 read-only DAG accessors in
  `src/front/t3.{h,c}`; the 10 `test/t3/*` goldens stay byte-identical and
  `build/t3tool` stays frozen. (b) The same worker with the full `mux64`
  (240 PBS). (c) argv subcommands in `build/t3tool` with the bound of (a).
  RULED (a).
- Q-S14b2-2 The module share check. (a) `sealShareW` keeps the `shStubT`
  relation, `sealPolyW` checks the spare partials, `sealCombineW` does the
  Lagrange combine in the module, and OI-37 opens for a public
  partial-decryption proof. (b) Upgrade the T2 `share` Noir circuit now (this
  needs a split slice S14b3). (c) No share entry, certificate only. RULED (a).
- Q-S14b2-3 The live run. (a) One live n = 5 run (3 partials open, 2 spare
  partials checked, t = 2 certificate) and one n = 3 run, with 3 cheat rows as
  plan faults (bad partial, bad ciphertext digest, bad signature). (b) n = 3
  only. (c) n = 5 only. RULED (a).
- Q-S14b2-4 Replay and law C4. (a) The replay rows call `sealCertW` through
  `pontoond call seal.wasm -`, S14b2 makes zero edits in `src/pontoond/`, and
  law C4 stays ASSUMED. (b) A new sealed-settlement record in `pontoond replay`
  (edits `src/pontoond/replay.c`). RULED (a).

The landed artifacts (base `f9aeaf0`, table 1.1):

- `domain/seal.lang` (198 lines) lowers to `build/seal.wasm` (9,336,579 B,
  sha256 `8f6ef397d4f28edd263b373cf5398c8f130dd91ab5445b76d0a34bd3dbf8c943`,
  pinned in `test/gate.sh`). It has 8 entries and 0 exported helpers:
  1. `sealShareW` (32 `Word` in, 2 words out): the share is canonical and the
     `shStubT` relation holds.
  2. `sealCombineW` (29 `Word` in, 2 words out): the Lagrange combine at 0 in
     Fr (12 `feMulC`, 0 `feInv`), the signed lift and the phase decode. A
     decoded value of 16 or more is refused (`badWitness`).
  3. `sealPolyW` (36 `Word` in, 2 words out): the cross-multiplied degree-2
     check of a spare partial (12 `feMulC`, 0 `feInv`).
  4. `sealPackW` (32 `Nat` in, 2 words out): each block is at most 3; the 32
     radix-4 blocks pack into the 64-bit masked value `m`.
  5. `sealFlowW` (18 `Nat` in, 7 words out): `slpMatch`, the OI-17 due test
     `slmDueTest`, the sum of the additive mask shares `r_0` to `r_4` mod 2^64,
     `amSubMod m r`, and the `AssetFlow` (release amount 0 on a refused move).
  6. `sealMsgW` (13 `Nat` in, 9 words out): the message
     `mpcMsg run (dgSealSettle at att (dgSealOutput ok out))`.
  7. `sealSigW` (48 `Word` in, 2 words out): one signature (`schnorrCheck`)
     on a canonical message.
  8. `sealCertW` (2 words out): the t-of-n certificate (`mpcCert`,
     `t >= tMin = 2`) on the same digest.
- `src/front/t3.{h,c}` add the `T3NodeOp` enum and 7 read-only DAG accessors:
  `t3_dag_node_count`, `t3_dag_node_op`, `t3_dag_node_a`, `t3_dag_node_b`,
  `t3_dag_node_imm`, `t3_dag_mask_inputs` and `t3_dag_mask_outputs`. A NULL
  DAG or an index that is not less than `t3_dag_node_count` reads as the
  trivial zero node. The 10 `test/t3/*` goldens stay byte-identical.
- `test/sealworker.c` (1240 lines, C99) builds `build/sealworker` (`Makefile`
  variable `SEAL_WORKER`). It links `src/front/t3.c`, `src/front/base.c`,
  `src/crypto/tfhe.c` and the crypto sources. It is never linked into `langc`
  or `pontoond`. `eval` walks the `mask` DAG (432 nodes, 144 real PBS) with
  128-bit TFHE keys, verifies and combines 5x32 threshold partials (n = 5,
  t = 2), refuses a tampered spare partial, and runs the 8-block `mux64`
  sample (24 real PBS). `gen-batch` writes 134 parity rows for the 8 entries.
  `plan` writes the 2-round `pontoond member` plans of one sealed settlement
  (n from 3 to 5; faults `bad-partial`, `bad-digest`, `bad-sig`).
- `test/gate.sh` adds 4 blocks (`seal wasm`, `seal pontoond parity`,
  `seal member`, `sealworker eval`; `docs/host/README.md` section "Gate").
  `test/review.sh` adds the isolation guards: no `sealworker` text in
  `src/pontoond/`, no `sealworker` in a `PONTOOND*` Makefile line or in the
  symbols of `build/pontoond`, and no `sealworker`, crypto, TFHE or Poseidon
  code in the `langc` link lines or symbols.
- 14 of 14 `make -B` mutants are KILLED: M1 to M8 (`domain/seal.lang`) by
  behavior rows with the sha256 pin off, M9 and M10 (`src/front/t3.c`) by
  `sealworker eval` with the 10 goldens unchanged, and M11 to M14
  (`test/sealworker.c`) by `sealworker eval` or a `seal member` cheat row.

Law C4 stays ASSUMED (Q-S14b2-4 (a)). The T3 evaluation runs in the native
worker, not in the module. The module checks the shares, the spare partials,
the combine, the output digest and the t-of-n certificate. It does not check
that a certified ciphertext is the T3 evaluation. Replay checks certificates
only (Q-S1-10 (a)). S14b2 makes zero edits in `src/pontoond/`, so `pontoond`
stays zero-crypto and `pontoond replay` has no sealed-settlement record. C4
thus rests on t honest members as before.

OI-37 is OPEN (Q-S14b2-2 (a)): a public proof of a correct partial decryption
(section 13).

### 1.23 Questions for the USER (S16)

Option (a) is the recommendation. The USER ruled each item on 2026-12-07
(table 1.1).

- Q-S16-1 Protocol revision. (a) Pin `2025-11-25` in S16a and record
  `2026-07-28` as open item OI-38 until spec text is supplied. (b) Supply
  `2026-07-28` spec pages now and serve both. RULED (a).
- Q-S16-2 Tool surface. (a) Expose 11 tools: the 9 Q-S0-30 priced tools
  (`check`, `fmt`, `explain`, `list-base`, `show-law`, `build`, `t2`, `t3`,
  `t4`) plus `eval` and `report` ($0.01 tier) so S16/S17/S18 share one
  schema. (b) Only the 9 Q-S0-30 priced tools. (c) Authoring tools only.
  (d) Permit-lang 7 tools. RULED (a).
- Q-S16-3 Program input form. (a) Support both `path` and inline `source`
  (mutually exclusive; virtual filename `"<source>"`; enables direct S17
  HTTP reuse). (b) `path` only. (c) Inline `source` only. RULED (a).
- Q-S16-4 `explain`, `list-base` and `show-law`. (a) Add both CLI verbs
  (`langc explain CODE`, `langc base`, `langc law ID`) and MCP tools backed
  by `src/front/codes.c` (71 rows) and `src/front/plantab.{h,c}` (27 base
  rows, 26 laws synced with `src/front/json.c`). (b) MCP tools only.
  RULED (a).
- Q-S16-5 `SKILL.md` path and harness. (a) `skills/pontoon-lang/SKILL.md` +
  `examples/skill/g1..g5-*.lang` + `examples/skill/kit.txt` +
  `test/skilltool.c` + 3 negative fixtures (permit-lang form). (b) Root
  `SKILL.md` with the same harness. RULED (a).
- Q-S16-6 Commit split vs 2,900-line diff cap. (a) Split into S16a
  (`langc mcp`, `explain`/`base`/`law`, `test/mcptool.c`, `docs/MCP.md`)
  and S16b (`skills/pontoon-lang/SKILL.md`, 5 graded examples,
  `test/skilltool.c`). (b) Single trimmed S16 commit. RULED (a).

Base-gate note (USER ruling, 2026-12-07): after three host-load blocks on
`u0`, the S14b2 `u7` close gate (`rc 0`, `2408 s`, `peak_sum_kb 1949536`,
`guard no kill`, 0 `FAIL` rows) stands as the `u0` base gate for HEAD
`601180a` (tracked and full diff hashes match `u7`; 11 of 11
`u6-files.sha1` OK).

### 1.24 Questions for the USER (S21)

Option (a) is the recommendation. The USER ruled every item option (a) on
2026-12-09 (table 1.1).

- Q-S21-0 Base commit. Case A verified (HEAD `ceae65d`, tree `0bae6144` =
  S20 staged tree). CLOSED.
- Q-S21-1 R2 corpus. (a) `examples/*.lang` + `examples/skill/*.lang` +
  `test/eval/*.lang`; for `Word` only, a prelude use counts;
  `domain/domain.lang` declarations never count. RULED (a).
- Q-S21-2 R2 table and verifier. (a) `docs/R2-MINIMALITY.md` with Table A
  (32 base names) and Table B (13 design sec 2 roles), checked by C99
  `test/mintool.c` (`--unit`, `--check [TABLE]`, `--negative KIND`) linking
  `src/front/plantab.c` read-only; gate row in `test/gate.sh`, `--unit` in
  `make check`, negatives in `test/review.sh`. RULED (a).
- Q-S21-3 `Batch` row. (a) Keep `Batch` with recorded waiver `WAIVED
  (OI-41)` (row 20 only); real fix deferred. RULED (a).
- Q-S21-4 `Wide` witness. (a) A use of a `Wide` op counts as a use of
  `Wide`; add one small kit-mode witness (`examples/wide-kit.lang`). RULED
  (a).
- Q-S21-5 Unused domain names (`Statement`, `Ballot`, `Log`). (a) Add 1 new
  example (`examples/govlog.lang`) checked by `langc check` and `langc fmt`.
  RULED (a).
- Q-S21-6 Demo (`docs/PLAN.md` sec 8.5). (a) Add `test/pontoond/demo.log`,
  `test/pontoond/demo-reused.log`, expected rows in `test/pontoond/expect.txt`
  and `test/pontoond/json/demo.json`, offline `make demo`, `docs/DEMO.md`,
  and `test/review.sh` demo checks; log-grammar limits disclosed with OIs
  (`OI-41`, `OI-42`); no `src/` edit. RULED (a).
- Q-S21-7 Candidate milestones. (a) Add `docs/MILESTONES.md` linked from
  `README.md`, exact line 3, 5 candidates M1 to M5. RULED (a).
- Q-S21-8 Final `README.md`. (a) Remove `(DRAFT)`, add "What an agent gets"
  in ROI terms, final when-to-use table, Demo and Funding sections, fix line
  6 (sealed reserves and `Q-S1-9 (a)` asset-side reading), split status line,
  close `OI-19`. RULED (a).
- Q-S21-9 Final `AGENTS.md`, `llms.txt`, `test/metatool.c`, and doc review
  block. (a) Remove `(DRAFT)` from `AGENTS.md`, add 1 `AGENTS.md` link in
  `llms.txt`, remove `"AGENTS.md"` from `LLMS_DRAFTS` and flip self-check in
  `test/metatool.c`, keep `SPEC.md`/`docs/STATUS.md`/`docs/VALIDATION.md` as
  untouched drafts, add rampart-shape doc block in `test/review.sh`. RULED
  (a).
- Q-S21-10 File scope. (a) Allow edits only to S21 docs, test tools,
  `Makefile`, `llms.txt`, demo logs/goldens, and new examples/Wide witness;
  0 edits under `src/`, `domain/`, `skills/`, `design/`. RULED (a).
- Q-S21-11 Commit split. (a) One commit if staged diff <= 2,900 lines; else
  split S21a and S21b. RULED (a).

### 1.25 S22 close rulings (2026-12-10)

Option (a) is the recommendation. The USER ruled every item option (a) on
2026-12-10 (table 1.1).

- Q-S22-0 Base commit. Case A verified (HEAD `b440f5b`, tree `8b0bd0bb` =
  S21 staged tree). CLOSED.
- Q-S22-1 Close scope. (a) Records-only close across 3 docs: `docs/PLAN.md`,
  `README.md` and `AGENTS.md`. `SPEC.md`, `docs/STATUS.md` and
  `docs/VALIDATION.md` stay untouched S0 drafts (Q-S21-9 (a)). The other 619
  of 622 tracked files stay byte-equal to `b440f5b`. RULED (a).
- Q-S22-2 Close verification. (a) Reuse the S21 close gate (`rc 0`, 3,417 s,
  0 failures) and the 10 of 10 S21 `make -B` mutants; run a targeted offline
  close verifier (`sh test/review.sh`, `build/metatool --check`,
  `build/mintool --check docs/R2-MINIMALITY.md`, `build/tokcount --check
  docs/TOKEN-BASELINE.md`, `build/tokcount --estimate`, ASCII audit, 619
  frozen file hashes). 0 recompilation. RULED (a).
- Q-S22-3 Open items. (a) Keep all 42 section 13 items as documented limits
  of the closed plan; append one close tally at the end of section 13;
  `docs/MILESTONES.md` stays unchanged. RULED (a).
- Q-S22-4 Versions. (a) Keep `server.json`, `openapi.yaml` and
  `test/metatool.c` at `"0.1.0"` and `src/mcp.c` at `"S16a"`; add no
  `VERSION` file; an optional `v0.1.0` tag is a USER step after the commit.
  RULED (a).
- Q-S22-5 Outward steps. (a) The public flip of the repo, each deploy, the
  TLS proxies, each registry submission, the payTo wallet, the facilitator
  account and any AgentFund campaign are USER steps outside the repository.
  RULED (a).
- Q-S22-6 Commit. (a) One commit (staged diff <= 2,900 lines), staged by
  explicit paths only. RULED (a).

### 1.26 S23 rulings (2026-12-10)

Origin: The Adjoint post 33 (draft, not published) reported that law C3 opens
"the asset net flow of a batch" while the code settled one move (`OI-41`,
`Q-S21-3 (a)`). Option (a) was the recommendation in each question; the USER
ruled every item option (a) on 2026-12-10 (table 1.1).

- Q-S23-1 Route for OI-41. (a) Declare `family Batch`, add a minimum batch size
  in `Params`, and build `batchSettle` returning `smallBatch` below that size
  and opening one net asset flow. RULED (a).
- Q-S23-2 Batch size and the S14b2 freeze. (a) Add `pmBatch` to `Params`, lift
  the S14b2 freeze of `domain/domain.lang` and `domain/t1.lang` for this slice,
  edit the construction sites, and re-pin `t1.wasm` (also `wrk.wasm` and
  `seal.wasm` if their bytes move). RULED (a).
- Q-S23-3 Size floor. (a) Add proof field `pmBatchFloor` forcing
  `bMin <= pmBatch` (`bMin = 2`), modeled on `pmFloor`, so `Params` cannot be
  built with a minimum below 2 and governance cannot bring back a batch of one.
  RULED (a).
- Q-S23-4 Pairing. (a) Own slice S24: S23 builds the batch as ruled, lists
  releases apart from moves, records the `rlTo = atTo` pairing leak as `OI-43`,
  and corrects `design/DESIGN.md:298-299`; S24 then seals the recipient; post
  33 waits for S24. RULED (a).
- Q-S23-5 T1 depth. (a) Domain and guest tests only: batch settlement in
  `domain/domain.lang`, eval/check tests in the guest language and one example;
  the `pontoond` T1 batch-settlement replay record becomes `OI-44` beside
  `OI-42`. RULED (a).
- Q-S23-6 Single-move `sealSettle`. (a) Replace `sealSettle`: `batchSettle`
  becomes the only def that opens a move, and only after the size test; the
  single-move def goes, its 11 laws are restated on the batch, and the 4 gate
  rows move to batch form. RULED (a).
- Q-S23-7 `Amendment` and `govAmend`. (a) Add `adBatch : Height` to `Amendment`
  and check `bMin <= adBatch` (`reject smallBatch`) in `govAmend`; keep the
  40/18-scalar T1 host ABIs of `govAmendT1` and `govReplayT1` unchanged by
  passing `bMin` and `refl` inside `domain/t1.lang` (T1 batch fields stay in
  `OI-44`). RULED (a).
- Q-S23-8 C edits in `src/front/check.c` and `src/front/t4.c`. (a) Place
  `pmBatch` before `pmFloor` and `pmBatchFloor` last in `Params`, add
  `pmBatchFloor` to `LAW_FIELDS[]` in `src/front/check.c` for `REFUSE_FLOOR`,
  and re-pin `T4_HASH_PMFLOOR` in `src/front/t4.c`. RULED (a).
- Q-S23-9 `docs/DEMO.md`, `test/review.sh` and `docs/MILESTONES.md`
  disclosures. (a) Update `docs/DEMO.md:89,91`, `test/review.sh:467`,
  `README.md:91,122`, and `AGENTS.md:136` to cite `OI-44` (`family Batch`
  exists in domain; T1 `demo.log` replay waits on `OI-44`), and update
  `docs/MILESTONES.md` M5 to cite `OI-43`/`OI-44`. RULED (a).

### 1.27 S24 rulings (2026-12-11)

- Q-S24-1. Add `slmTo : Sealed Commitment` to `SealMove`. Keep `atTo`
  for refunds and plaintext moves. Reject reuse of any batch deposit's
  `atTo` as a release recipient, including a refused deposit. RULED (a).
- Q-S24-2. All releases share the destination pool. The guest sorts by
  recipient commitment encoding, then amount. It retains duplicates and
  checks the certificate against this order. RULED (a).
- Q-S24-3. Each public outcome gives the nullifier, public source amount
  for the flow proof, and acceptance bit. Drop `Move` and the quoted
  output. RULED (a).
- Q-S24-4. Include T1 batch replay in S24. RULED (b).
- Q-S24-5. Use step replay as for amendments. The guest Wasm verifies
  separate outcome and release rows against the same committee digest.
  Apply the checked aggregate asset flow to both pools. Leave credit
  and shares unchanged. Remove accepted moves from the pending set and
  keep refused moves available for refund. RULED (a).
- Q-S24-6. Extend `govReplayT1` and `govAmendT1` with explicit batch
  sizes. Default to 2 for old text logs. Update raw ABI fixtures. RULED (a).

## 2. The reading of R0: no runtime error

R0 says that langc accepts no program that can lead to a runtime error. The
reading ports permit-lang, ratify-lang, gavel-lang and barter-lang: every
function is total, and every failure in the domain is a value.

- A failed proof check, a bad decryption share, a stale attestation, a
  reused nullifier, a quote below the floor and a move past the reserve cap
  are each a `reject Reason` of `Verdict`. None is a trap.
- Reasons (Q-S0-1 (a)), thirteen: `bad_proof`, `bad_share`, `bad_cert`,
  `bad_witness`, `stale`, `reused`, `below_floor`, `over_cap`, `small_batch`,
  `bad_state`, `last_share`, `below_t_min`, `bad_price`.
- From S14b a test on a sealed reserve gives a sealed bit. A failed step
  leaves the sealed state unchanged by `select`, `Reason` stays sealed, and
  the batch settlement opens one outcome bit for each move (Q-S1-8 (a)).
- Arithmetic on `Amount`, `Wide` and `Height` is total (Q-S0-7). No
  division and no subtraction (Q-S0-8).
- Host input that does not decode is a `reject`, never a trap (permit-lang
  `test/notraptool.c` precedent).
- The kernel words of `Wide` are total: a product of two 64-bit values
  always fits, and `wideAdd` and `wideNarrow` give `none` past their range
  (Q-S3-1 (a)). The Nat words `natSub`, `natDiv` and `natMod` are kit words
  only. A program never names them (Q-S3-2 (a)).
- The gate has no trap row "a trap is equal to a trap". A `trap` line on
  either side of the differential is a failure (S3, Q-S0-42 (a)).

## 3. The reading of R1

R1 admits only cell monads and their duals, as Cubical TT represents them.
S4 ports the barter-lang table where the words are the same (Q-S0-2).

- `Enc` is the identity cell monad with a sealed eliminator. Its carrier is
  `Sealed A`. A user program cannot eliminate it.
- `open` is a law-only monad morphism `Enc -> Id`. Law C1 states that it is
  a homomorphism. Only the batch settlement and the tally call it, after a
  certificate (Q-S1-8 (a)). A batch publishes the asset net flow, each
  move outcome and a separate sorted list of recipient commitments and
  amounts (Q-S1-9 (a), Q-S24-1 to Q-S24-3).
- `Verdict` and `Outcome` are sums, not formers.
- `Log` is a former: the list form of the bridge-lang `Trace` (Q-S0-28 (a)).
- A former outside the R1 table gives `REFUSE_FORMER`.

S4 (2026-11-08) builds `Enc` and `open` in `domain/domain.lang` over the
law-only rule of the kernel: `sealed family Sealed (A : Type 0) := seal
(sealOf : A)`, `Enc A` is `Sealed A`, `encBind` and `encMap` are the bind
and the map, `open` is a `law def`, and the laws `openSeal` and `openBind`
are paths (law C1 in the kernel). A program def that eliminates `Sealed`
or names `open` and is not a law gives `REFUSE_LAW` (Q-S4-1 (a)). From
S9 the code is `REFUSE_UNSEAL` for the eliminator and `REFUSE_OPEN` for
the name `open`, each with the kernel code `REFUSE_LAW` (Q-S9-1 (a)). A
program law can name `open` (Q-S4-2 (a)). `Log` is not in S4: its
recursor `replay` and law T1 are in S8. The rows: `examples/enc.lang`,
`test/check/unseal-wrong.lang`, `test/check/open-wrong.lang` and two eval
rows.

S5 (2026-11-08) limits the parameter of `Sealed` (Q-S5-3 (a)). In a guest
program, `Sealed X`, `Enc X`, `seal X` and the type arguments of `encBind` and
`encMap` need X in the base types of design sec 3 that exist. In S5 these are
`Domain`, `Token`, `Amount`, `Wide`, `Shares`, `Height`, `Nullifier`, `Key`,
`Sig`, `Hash`, `Commitment` and `Root`. Later slices add their records.
Another X gives `REFUSE_CELL` in the kernel, and from S9 the code is
`REFUSE_FORMER` (Q-S4-1 (a), Q-S9-1 (a)). The
`examples/enc.lang` rows now seal an `Amount`, and they map and bind with `fun
(n : Amount) => b` (Q-S5-7 (a)). The rows: `test/check/enc-type-option.lang`
and `test/check/enc-seal-size.lang`.

## 4. The base signature (R2)

R2 admits precisely what the pool, the bridge and the governance need: the
base types of design sec 3 and the operations of design sec 4 (Q-S0-3,
Q-S0-5). The role map is design sec 2 (Q-S0-4). A base type outside that
list gives `REFUSE_BASE`. By Q-S0-3 (a), a gate row in S21 fails on a base
name with no use in the example corpus, and on a role with no name. For
`Word`, a use in the prelude counts. S21 (`Q-S21-1 (a)` to `Q-S21-5 (a)`)
implements this gate row with `docs/R2-MINIMALITY.md` (Table A 32 base names,
Table B 13 roles) and `build/mintool` (`test/mintool.c`; `r2 minimality: 31
of 32 (1 waived: OI-41); roles: 13 of 13`).

The crypto prelude (Q-S0-25 (b)) is pontoon-lang guest terms in the Wasm
module, checked by the kernel and lowered by langc. It is over a new total
type `Word`: wrapping 32-bit add, sub, mul, mulhi, and, or, xor, not, shifts,
rotates and compare, with no division. Only the prelude names `Word`; a user
program that names it gets `REFUSE_WORD`. The prelude gives the BN254 field
and curve, Poseidon for `Hash` (Q-S0-21 (a)), the certificate signature
check, the BN254 pairing and the Noir verifier (Q-S0-15 (a), Q-S0-22 (a)),
the TFHE share check with a Noir proof for each share (Q-S1-1 (a)), the T3
evaluation in member mode (Q-S1-10 (a)), the MPC output check, the WRK rounds
of one member (Q-S1-2 (a)) and ChaCha20 over the run seed (Q-S1-4 (a)).
quorum-lang `src/crypto` is the reference and a C oracle in the gate
(Q-S1-5 (a)). `pontoond` has no crypto code.

S8b (Q-S8b-1 (a)) adds part 1 of the prelude. The kernel has the type
`Word` and its operations, with the literal forms `7w` and `0x...w`; the
lexer refuses a literal above 32 bits. The domain has the BN254 fields
Fr and Fp: `Fe` is 8 Words, the multiply is Montgomery CIOS, and `feInv`
uses the bits of r - 2 and p - 2. The C oracle `build/cryptotool` is a
byte copy of quorum-lang `src/crypto` (Q-S1-5 (a)); `langc` does not link
it. The gate compares each row of `test/crypto/crypto.lang` with the
oracle.

S8b2 (Q-S8b-2 (a) to Q-S8b-4 (a), Q-S8b2-1 (b), Q-S8b2-2 (a) to
Q-S8b2-4 (a)) adds the BN254 curve G1 (`Pt1`), Poseidon on Fr, the
Schnorr check `schnorrCheck` and the message words. `Key` is `keyOf
(keyPt : Pt1)` and `Sig` is `sigOf (sgR : Pt1) (sgS : Fe)` (Q-S8b-3 (a)).
`keyEq` is `scPtEq` and `sgOk` is `schnorrCheck`. The flag words `sYes`
to `sNot` and the crypto block come before `-- Base types` (rule R3,
Q-S8b2-U3-ORDER). The kernel has the C builtins `feMulC` and `ptMulC`
(Q-S8b-4 (a)) and the sealed defs `hsMsg` and `schnorrCheck` with their
memo (Q-S8b2-2 (a)). The fixtures `fxKey1` to `fxKey4` and the
signatures `fxAmK1R` to `fxAmK3S` come from `build/cryptotool fixtures`
(S8d adds `fxMpK1R` to `fxMpK3S`). The gate compares 479 oracle rows.

The costs of S8b2:

- `natFe` is unary: n `feAdd` steps. That is fine for `rootOf 9` and
  `heightOf 5` in the rows, but a root `Nat` near 2^64 does not end.
- Time: the domain load makes a `langc check` run take about 1.9 s (0.4 s
  before S8b2). `amWhy` costs about 1 s for each row.
- Memory: the crypto block adds about 690 MB to each `langc` run, so the
  arena limit is 2 GiB (Q-S8b2-U3-OOM, `docs/host/CAPABILITY.md`).

S8c (Q-S8c-1 (a) to Q-S8c-5 (a)) adds the BN254 pairing: G2 (`Pt2`) over
Fp2, the tower to `Fp12`, the Miller loop and the final exponentiation.
These guest defs are the spec. The kernel has the C builtin `pairCheckC`
(the fast path) with the point checks of Q-S8c-4 (a). The Groth16
verifier `g16Verify` is a sealed def (Q-S8c-1 (a), Q-S8b2-2 (a)).
`test/crypto/g16.lang` holds the gavel-lang `elig` verify key, proof and
public inputs as test-only constants (Q-S8c-3 (a)). Each declaration
starts with the full fuel of 40000000 steps (Q-S8c-4 (a)). The gate
compares 506 oracle rows. No row runs the full spec loop of `pairCheck`
under the arena limit, and no def calls `finalExp`: the mutant m8 stays
LIVE, and S8c2 adds no `final_exp` row (Q-S8c-5 (a), Q-S8c2-5 (iii)).

S8c2a (Q-S8c2-1 (b)) adds the C Groth16 check of a Noir proof: the
`noir` mode of `build/cryptotool`, a port of the gavel-lang `nr_*` reader
and check. `test/noir/` holds the 4 gavel-lang golden dirs (`elig`,
`elig2`, `outcome`, `share`) as byte copies: test vectors of the C
reader, not pontoon relations. The gate checks the 4 golden proofs and
compares the 14 `elig` defs of the `noir` mode with the 14 `elig` defs of
`test/crypto/g16.lang`. S8c2b (Q-S8c2-3 (c), Q-S8c2-4) adds the 6
pontoon circuits in `test/noir/t2/` and their defs in
`test/crypto/t2.lang` (section 12).

S8d (Q-S8d-1 (a) to Q-S8d-4 (a)) adds part 3 of the prelude. ChaCha20
on `Word` is a port of the gavel-lang block: the quarter round `ccQr`,
the double round `ccDbl`, the 10 double rounds `ccRn10`, the state add
`ccAdd` and the block `ccBlock`. `Seed` is a domain family: the
ChaCha20 key is the seed as 8 little-endian Words. `sdExpand` gives
the 16 Words of one block. The nonce is (stream tag, 0, 0) and the
counter is the block index (Q-S8d-2 (a)). No host code gives a seed
before S15c (Q-S1-4 (a), OI-33). The MPC output check is `mpcCert m t
r o c`: `htLe t (ctCount m (mpcMsg r o) c)`. It is a t-of-n
certificate on the rule of Q-S1-10 (a): t signatures of distinct
members of `m` (Q-S8d-3 (b), OI-36). `mpcMsg r o` is `hsMsg` of the
tag 15, the run id `r` and the output digest `o`. The run id has the
type `Height`. There is one signature scheme, the Schnorr check
`sgOk`. Thus `sgOk`, `csHas` and `ctCount` take the message as an
`Fe`, not the `Statement`, and `ctCheck` gives them `smMsg s`. The C
oracle has the ChaCha20 code with the RFC 8439 test vectors, and it
prints the rows of `test/crypto/chacha.lang`. The gate compares 597
oracle rows.

S5 (2026-11-08) builds the scalar base types in `domain/domain.lang` (Q-S5-4
(a)). `Domain`, `Token`, `Amount`, `Shares`, `Height`, `Nullifier`, `Key`,
`Sig`, `Hash`, `Commitment` and `Root` are families with one `Nat` field
(constructor `xOf`, field `xNat`). The width is in the type (Q-S5-1 (a)): each
word is total and gives `Option` past the width. The words are `amLe`, `amEq`,
`amAdd : Amount -> Amount -> Option Amount`, `amWide`, `amMul : Amount ->
Amount -> Wide`, `amNarrow : Wide -> Option Amount`, `wdAdd`, `wdLe`, `wdEq`,
`shLe`, `shEq`, `shAdd`, `shWide`, `htLe`, `htEq`, `htAdd`, `dmEq`, `tkEq` and
`nfEq`. `Key`, `Sig`, `Hash`, `Commitment` and `Root` are opaque: they have no
word. The 11 compare words give `Sum Unit Unit` through the domain def
`flagSum : Flag -> Sum Unit Unit`, and yes is `inr unit` (Q-S5-5 (a)). `Wide`
stays a kit type: a guest uses it only inside a term, for example `amNarrow
(amMul a b)` (Q-S5-6 (a)). S5 adds no law: the laws P1 to P6 are in S6.

The read rule (Q-S5-2 (a)): in a guest program def, a projection, an elim or a
fold of an S5 family gives `REFUSE_DIV` for `Amount`, `Shares` and `Height`,
and `REFUSE_BASE` for the other eight. The rule applies when the file is a
program and the checker is in guest mode. `domain/domain.lang` and kit mode
are exempt, so the domain words read the field. `natSub`, `natDiv` and
`natMod` keep `REFUSE_KIT`. Section 3 has the parameter list of `Sealed`
(Q-S5-3 (a)). The rows: `examples/base.lang` (it names each S5 type and word
and seals an `Amount`), the `test/check` rows `read-amount`, `read-height`,
`read-shares`, `read-token` and `read-key`, the kit file `test/ir/base.lang`
(the differential and the eval rows; S6 moved to it the compare entries of
the S5 kit file `test/eval/base.lang`, OI-23).

S6 adds the section "Pool (S6, design sec 4.2)" to `domain/domain.lang`.
`Side` has `assetIn` and `creditIn`. `Swap` has the fields `swSide`,
`swIn`, `swNet`, `swOut` and `swNew` (dx, e, dy and y' of design sec 4.2).
`Pool` has `plDomain`, `plToken`, `plAsset` and `plCredit` (S8 adds the
shares field `plShares`, Q-S8-4 (c)). `bps` is the `Amount` 10000. `PoolRule` has `prKeep`
(g), `prCap` and the path field `prOk : Path (Sum Unit Unit) (amLe prKeep
bps) (inr unit)` (Q-S6-2 (a)). The field can depend on an earlier field,
so there is no Sigma. `prMake : Amount -> Amount -> Option PoolRule` gives
none when g > 10000. `Reason` has the `reject` names of the design
(`overCap`, `badWitness`, `belowFloor`, `reused`, `smallBatch`, `stale`).
S6 uses `overCap` and `badWitness`. Then come `Verdict A`, `sYes`, `sNo`,
`sAnd`, `sOr`, `sNot` and `vdCheck`.

A run-time `swap` test is a chain of named tails. `swX` and `swY` orient
the reserves by the side. The test words `swCapT`, `swFeeLoT`, `swFeeHiT`,
`swSumT`, `swProdLoT` and `swProdHiT` give the tests `swT1` to `swT6` on
(r, p, s). `swap` is test 1 (the outermost test, `reject overCap`), then
the tails `swTail2` to `swTail6` (tests 2 to 6, `reject badWitness`).
`swPool` gives the new pool (x + dx and y', oriented back by the side).
Test 3 is `sNot (wdLe (e*B + B) (dx*g))`. Test 6 is `sNot (wdLe (x*y +
(x+e)) ((x+e)*y'))`. An add that does not fit gives no. After test 1 this
cannot occur, because each sum fits `Wide`.

The S6 rows: `examples/pool.lang` (a guest program: it names the S6
types, calls `swap` and `prMake`, and uses `lawP3` by application), the
kit file `test/eval/pool.lang` and its 18 eval rows, and the `test/check`
rows `pool-refl.lang` (`REFUSE_DIV`, OI-22) and `pool-forge.lang`
(`PATH_END`: a guest `PoolRule` with a forged proof). The eval rows:
accept on both sides, the cap edge (1100 ok, 1099 `overCap`), each
`badWitness` test alone, `ruleOk` at 10000 and 10001, and `p2Sweep` at g
9970, 5000 and 10000. The kit eval file is under `test/`, not in
`examples/`. The reason: the ir and wasm sections of `test/gate.sh` lower
each `examples/*.lang` file, and the pool kit entries use an elim at
`Verdict`, `Pool` and `Reason` (domain families), which gives
`REFUSE_LOWER`. S5 did the same with its kit eval file (OI-23).

S7 adds the bridge move of design sec 4.4 to `domain/domain.lang`, after
the pool section. The families: `BridgeRule` (`brDepth`, `brDelay`) and
`NfSet` (`nfNone`, and `nfWith` with `nsHead` and `nsTail`), the
stand-ins of Q-S7-1 (a); `Attestation` (`atDomain`, `atToken`,
`atHeight`, `atAmount`, `atTo`, `atNull`, and the intent fields
`atDstDomain`, `atDstToken` and `atFloor` of Q-S7-2 (a)); `Release`
(`rlDomain`, `rlToken`, `rlAmount`, `rlTo`); `Quote` (`qtSrc`, `qtDst`:
the two `Swap` legs); `MoveState` (`mvAttested`, and `mvQuoted` with the
destination output `mvOut`); `Move` (`mvAtt`, `mvState`, `mvDue`);
`MoveEnd` (`released` with `meRel`, `refunded` with `meRef`, Q-S7-3 (a));
and `Legs` (`lgSrc`, `lgDst`, `lgMove`), the stand-in log entry. `Reason`
gets the arms `badState` (code 7) and `notDue` (code 8) at the end.

The four steps:

- `attest : BridgeRule -> NfSet -> Attestation -> Height -> Height ->
  Verdict Move`. The two heights are the source tip and the current
  height. Under the S8c2b/S13 indexed Merkle witness (`atT2x` over `nfRoot4`,
  Q-S13-3 (a)), nullifiers are nonzero (OI-28 precondition: slot 0 uses 0 as
  sentinel) and `nfRoot4` caps capacity at 15 nonzero nullifiers in its 16
  slots (OI-29).
- `quote : PoolRule -> PoolRule -> Pool -> Pool -> Move -> Quote -> Height
  -> Verdict Legs`. It runs the `swap` of each leg.
- `release : Move -> Height -> Verdict MoveEnd` (a `Quoted` move only).
- `refund : Move -> Height -> Verdict MoveEnd` (an `Attested` move only,
  at or after its due height).

Each step is a chain of named tails, as `swap` is. `vdBind` binds a
`Verdict`: a `reject` stops the chain. The words: `nfIn` (a nullifier is
in the set), `atT1`, `atT2`, `atDue`, `atTail2` and `attest`; `qtT1` to
`qtT6`, `sdIn`, `qtT9`, `qtMove`, `vdBind`, `qtLast`, `qtDstK`, `qtTail2`
to `qtTail7` and `quote`; `rlRel`, `rfRel`, `release` and `refund`.
Design sec 4.4 gives the tests of each step in chain order and the reason
of each test. There is no `Certificate` argument: G4 is an assumption
until S8b2.

The S7 rows: `examples/bridge.lang` (a guest program over the S7 types
and steps), the kit file `test/eval/bridge.lang` and its 56 eval rows, the
`test/check` row `bridge-refl.lang` (`REFUSE_DIV`, as `pool-refl.lang`),
and `test/eval/pool.lang`, where `why` has 8 arms (one for each `Reason`).
The eval rows test the reasons of the steps (for example `attWhy` and
`rfA`), the floor edge (`qFloor`), the due height edges (`qA`, `rfA`) and
the credit sum of B2 (`preCredit`, `qCredit`).

From S9 a guest use of a law name that is not `open` keeps the code
`REFUSE_LAW` (Q-S9-1 (a)).
A guest use of a law with an `Empty` codomain gives `REFUSE_LAW`: a guest
def that uses a law needs a `Path` or a `Trunc1` codomain. Thus `once` in
`examples/bridge.lang` applies `emptyElim (Path (Verdict MoveEnd) (release
m h1) (refund m h2))` to `lawB5`.

S8 adds two sections to `domain/domain.lang`.

The provider shares (Q-S8-4 (c), design sec 4.3): `Pool` gets its fifth
field `plShares`. `Liquidity` has `lqAsset`, `lqCredit` and `lqShares`.
The steps `addLiq : PoolRule -> Pool -> Liquidity -> Verdict Pool` and
`removeLiq : Pool -> Liquidity -> Verdict Pool` use the division-free
tests of design sec 4.3. `Reason` gets `badShares` (code 9, a failed share
test) and `lastShare` (code 10, OI-10).

The governance (Q-S8-1 (a), Q-S8-2 (a), Q-S8-3 (a), Q-S8-5 (a) and the
defaults D1 to D6): `Members`, `Statement` (`smAmend`: the root and the
height of an amendment), `Sigs`, `Certificate` (`ctStmt`, `ctSigs`),
`Prices`, `Depths`, `PoolSpec`, `PoolSet`, `Closes`, `Params`,
`Amendment`, `Pools`, `Moves`, `Holding`, `Holdings`, `Payout`,
`Payouts`, `Releases`, `GovState`, `Genesis`, `Entry` and `Log` (`logNil`, `logCons`
and `logApp`). `Params` has two proof fields: `pmFloor` (`htLe tMin pmT`
at yes, law G3) and `pmRange` (each price in its range, Q-S0-19 (a)).
`Amendment` holds the next parameters, the pools to close (`adClose`) and
the root (`adRoot`). The state record is `GovState`, not `State`: the
checker owns the name `State` (the state form and the history rule).
`GovState` holds the `Params` in force (`ssCur`), the next `Params`
(`ssNext`), the height of the last amendment (`ssAt`), the pools, the
open moves by nullifier, the `NfSet`, the share holdings, the payouts and
the foreign release instructions (`ssRel`). Release and refund retain the
complete instruction before removing the move. Other entries preserve this
outbox. The recipient remains a `Commitment`, separate from a payout key.
`Entry` has an arm for each step: attest, quote, release, refund, add and
remove liquidity, and amend. `Reason` gets `badCert` (11), `belowTMin`
(12), `badPrice` (13), `badClose` (14, Q-S8-5 (a)) and `noDomain` (15, a
domain with no finality depth).

The steps:

- `ctCheck : Members -> Height -> Statement -> Certificate -> Sum Unit
  Unit`: t distinct committee keys sign the statement. The per-signature
  test `sgOk` is the Schnorr check `schnorrCheck` (S8b2, Q-S8b-2 (a)).
- `govAmend : Params -> Amendment -> Certificate -> Height -> Verdict
  Params`. The kernel prelude has `amend`, so the domain step is
  `govAmend` (default D1, OI-21).
- `gsCur` reads the `Params` in force at a height (G2). `gsAmend` applies
  `govAmend`, then closes the pools of `adClose` with `gsCloses` and
  `gsClose1`. A close needs the committee key `pmKey` to hold all the
  shares of the pool, and the residue goes to the payouts.
- `govStep`, `rpGo` and `govReplay : Genesis -> Log -> Verdict GovState`.
  `gsStart` makes the first state from `Genesis`. The first reject
  rejects the replay.
- `gsQuote` uses the source swap's updated pool for the destination leg
  when both legs name the same domain and token. It retains the final
  destination pool, so neither leg overwrites the other's reserve update.

The S7 stand-ins (OI-25): `BridgeRule` is a read of `Params` (the depth
of the domain in `pmDepths`, and `pmDelay` as the refund deadline). The
replay adds each accepted nullifier to `ssNf` with `nfWith`. `Legs` stays
only as the result type of `quote`, so the S7 laws hold.

The S8 rows: `examples/liq.lang` and `examples/gov.lang`, the kit files
`test/eval/liq.lang` (24 eval rows) and `test/eval/gov.lang` (51 eval
rows), and the `test/check` rows `floor-params.lang` (`pmT` 1 is below
`tMin` 2) and `floor-range.lang` (a price tier 0). Each floor row gives
`REFUSE_FLOOR`: the field check of `pmFloor` or `pmRange` in a `paramsOf`
term fails. The floor rows are kit rows (`test/check/kit.txt`), because
`Height` is `heightOf Nat` and a `Nat` literal is a kit item. The checker
has no `REFUSE_BOUND` pass, so S8 has no bound rows.

## 5. Time

Progress is log height (Q-S0-16). A refund deadline is a height. A foreign
height is data inside an `Attestation`, compared to the finality depth of
its domain. There is no wall clock; a program that names one gives
`REFUSE_CLOCK`.

S7 note: the time rule of the checker is lexical. A binder with a time
name (`now`, `block`, `timestamp`, `time`, `clock` or `epoch`) gives
`REFUSE_TIME` (`src/front/check.c`). From S9 the code is `REFUSE_CLOCK`,
and the text line ends with ` (kernel REFUSE_TIME)` (Q-S9-1 (a)). Thus
the bridge binders are `cur`
(the current height) and `tip` (the source tip). The due height of a move
stays a `Height`.

## 6. Laws and obligations

The laws are design sec 6. Buckets (Q-S0-40):

| Bucket | Laws | Count |
|---|---|---|
| DISCHARGED (the checker proves it) | P1, P2, P3, P4 (S8, Q-S8-4 (c)), P5, P6, B1, B2, B3, B4, B5, T1, G1, G2, G3, G5 | 16 |
| ASSUMED (a stated assumption) | G4 (signature unforgeability), Z1 (soundness of the Noir proofs, with the TFHE share proof; Q-S1-1 (a)), M1 (WRK security; Q-S0-24 (a)), M3 (the OS seed is uniform and fresh for each run; Q-S1-4 (a); the domain names are `Seed` and `sdExpand`, S8d), C4 (a certified ciphertext is the T3 evaluation: t honest members; Q-S1-10 (a)) | 5 |
| AT TARGET (the target shows it; differential tests) | C1 (`open` is a homomorphism at T3 and T4), C2 (the T2 relation agrees with the checker) | 2 |
| EXTERNAL (outside langc) | B6 (custody and foreign finality), C3 (privacy as indistinguishability), M2 (private, authenticated member links: the TLS proxy of each member; Q-S1-3 (a)) | 3 |

Proof notes. P1: `e <= dx` because `g <= B`, so `(x + dx) * y' >= (x + e) *
y' >= x * y`. P2: the fee tests fix `e`, and the two product tests fix `y'`
as the least solution. P6: `x * y >= 1` forces `y' >= 1`, and `s < S` keeps
a burn below the reserve. B1: both legs are in one entry, so atomicity is
refl. B2: the source leg gives `c`, the destination leg takes `c`. G1: by
induction on the log. G2, G3: by the type of `Params` and the height order.
B4: by the replay of the nullifier set. P1 to P6 are proved on the plain
meaning. From S14b a sealed run holds them by C1 and C4.

S6 (Q-S6-1 (a)): the laws P1, P3, P5 and P6 are domain `law def`s in
inversion form. `vdInvF` and `vdInvV` (the lemma `vdInv`) and `vdNoConf`
(the no-confusion step) peel the tails of `swap` (`swAt2` to `swAt7`).
`swOk1` to `swOk6` give each test at yes, and `swPoolOk` gives `q = swPool
p s`. `lawP1` is tests 2 and 5 at yes, `lawP3` is `q = swPool p s`,
`lawP5` is tests 1 and 4 at yes, and `lawP6` is test 5 at yes. Each named
law has its proof note as a comment. The arithmetic steps above stay
proof notes, with eval rows in `test/eval/pool.lang`. P2: the proof note
above and the kit sweep `p2Sweep` (x and y in 1 to 4, dx in 0 to 4, each
witness in 0 to 4). 80 of 80 cases have exactly one witness that passes,
at g 9970, 5000 and 10000. P4: the S8 note below.

S7 (Q-S7-1 (a)): the laws B1 to B5 are domain `law def`s, and each one
closes in the kernel. `vdBindInv` inverts `vdBind`. `qtAt2` to `qtAt7`
peel the tails of `quote`, and `qtLastOk` gives `l = legsOf a b (qtMove m
q)`. From `quote rs rd ps pd m q cur = accept Legs l`:

- B1: `lawB1s` gives `swap rs ps (qtSrc q) = accept Pool (lgSrc l)`, and
  `lawB1d` gives `swap rd pd (qtDst q) = accept Pool (lgDst l)`. Thus the
  one `Legs` entry holds both legs.
- B2: `lawB2` gives the link test `qtT6 q` at yes: the input of the
  destination leg is the output of the source leg. The credit sum is a
  proof note. Test 4 of the source leg (`swT4`, y' + dy = y) and `lawP3`
  on the destination leg (the full input enters the reserve) keep the sum
  of the credit reserves. Eval rows: `preCredit 150 => 2000` and `qCredit
  150 => 2000`.
- `lawB5q`: an accepted quote has `cur < due` (`qtT2 m cur` at yes).

The other laws:

- B3: `lawB3` is the forward form. An `Attested` move at `due <= cur`
  refunds: `refund (moveOf a mvAttested d) cur = accept MoveEnd (refunded
  (rfRel a))`. The backward form is a proof note: each step word is total,
  so each move state has a result at each height.
- B4: `lawB4` gives `atT2 s a` at yes from an accepted `attest`: the
  nullifier is not in the set. `lawB4r` is the forward form: when test 1
  is at yes and the nullifier is in the set, `attest` gives `reject
  reused`. S8 adds the replay form (`govB4`, OI-25).
- B5: `lawB5` gives `Empty` from an accepted `release m h1` and an
  accepted `refund m h2`, because `release` takes only a `Quoted` move and
  `refund` takes only an `Attested` move. Across steps, a proof note: a
  quote needs `cur < due` (`lawB5q`), a refund needs `due <= cur`, and the
  heights of the log grow. Thus a move that can refund cannot get a quote,
  and a quoted move cannot refund.

S8: the laws are domain `law def`s, and each one closes in the kernel.

- P1, P4, P5 and P6 for the provider shares (Q-S8-4 (c)): `lawP1d` (a
  deposit does not decrease x * y), `lawP5d` (both new reserves are at
  most the cap), `lawP4m` and `lawP4b` (the mint and the burn round toward
  the pool) and `lawP6b` (`s < S`: the last share cannot leave, OI-10).
- T1: `govT1` gives `rpGo (logApp a b) s` as the replay of `a`, then the
  replay of `b` from the state that `a` gives. Induction on `a`.
- G1: `govG1c` (an accepted amendment has a certificate of t keys of the
  `Params` in force), `govG1t` (the new `Params` has the threshold of the
  amendment) and `govG1p` (its pool set has no closed pool). G1 is in the
  `govAmend` form: one amendment, not a fold over the amendments.
- G2: `govG2c` and `govG2n` (the `Params` in force at a height `h` is
  `ssCur` when `h <= ssAt`, else `ssNext`) and `govG2s` (a certificate at
  such an `h` is checked against the old committee). The `htLe` path is a
  hypothesis, because the domain has no `htLeRefl`.
- G3: `govG3` gives `tMin <= t` for each `Params` (`pmFloor`, by the
  type). The check rows `floor-params.lang` and `floor-range.lang` give
  `REFUSE_FLOOR` (section 7).
- G4 stays ASSUMED (Q-S8-1 (a)). Since S8b2, `sgOk` is the Schnorr check,
  and unforgeability rests on the discrete log in BN254 G1.
- G5: `govG5` gives `Kept` (`gsKept`): an accepted amendment with no close
  (`adKeep`) keeps the pools, the moves, the nullifiers and the holdings.
  The close exception is on `gsClose1` (one pool), not on the list
  `gsCloses`. `govG5m`: an accepted close keeps the moves and the
  nullifiers (`CloseKept`). `govG5s`: for the pool that `pzFind` finds,
  the test `gcOk` is at yes, thus the committee key holds all its shares
  (Q-S8-5 (a)).
- B4 in the replay form: `govB4` (an accepted attest entry adds its
  nullifier to `ssNf`). The second half is the eval row `atWhy 1 4 4 7 =>
  4` of `test/eval/gov.lang` (a second attest of that nullifier gives
  `reused`), not a law.

## 7. Refusals

Sixteen codes: the fourteen of Q-S0-41 (a), `REFUSE_WORD` (Q-S0-25 (b)), and
`REFUSE_DEPTH` (Q-S14-1 (a)). `langc check --json` gives each with a fix hint.

| Code | Cause |
|---|---|
| `REFUSE_PARTIAL` | A function that is not total. |
| `REFUSE_FORMER` | A former outside the R1 table. |
| `REFUSE_BASE` | A base type outside design sec 3. |
| `REFUSE_DIV` | Division or subtraction on `Amount`, `Wide` or `Height`. |
| `REFUSE_BOUND` | An arithmetic bound obligation that is not discharged. S9: a hint and no cause in `src/` (Q-S9-1 (a)). |
| `REFUSE_OPEN` | `open` in a def that is not a law, the batch settlement or the tally (Q-S4-2 (a)). |
| `REFUSE_UNSEAL` | A sealed eliminator in a user program. |
| `REFUSE_CLOCK` | A wall clock. |
| `REFUSE_RETRO` | An amendment that applies at or before its own height. S9: a hint and no cause in `src/` (Q-S9-1 (a)). |
| `REFUSE_FLOOR` | A `Params` value with t below t_min, pmBatch below bMin, or a price outside its range. |
| `REFUSE_CKKS` | Approximate arithmetic. |
| `REFUSE_LAW` | A stated DISCHARGED law that the checker cannot prove. |
| `REFUSE_ROLLBACK` | A log entry that undoes a certified entry. S9: a hint and no cause in `src/` (Q-S9-1 (a)). |
| `REFUSE_CODE` | An amendment that carries code. S9: a hint and no cause in `src/` (Q-S9-1 (a)). |
| `REFUSE_WORD` | A user program that names `Word` or a `Word` operation (Q-S0-25 (b)). In the checker since S8b. |
| `REFUSE_DEPTH` | A T3 TFHE circuit whose static PBS depth exceeds `T3_DEPTH_BOUND` (40, Q-S14-1 (a), OI-14) or the tighter `--depth-bound N` flag, or whose block noise/plaintext bound fails. |

From S5, `REFUSE_DIV` (in S5, a read of `Amount`, `Shares` or `Height`) and
`REFUSE_BASE` (a read of the other eight S5 types) are checker codes (Q-S5-2
(a)). `REFUSE_CELL` stays a kernel code, and S9 maps it (Q-S4-1 (a)). From S8,
`REFUSE_FLOOR` is a checker code: a field check of `pmFloor`, `pmRange`, or
(from S23) `pmBatchFloor` in a `paramsOf` term fails (section 4).

S9 (Q-S9-1 (a)) maps the kernel codes. The map is in the kernel, at each
site. The text line of a refusal ends with ` (kernel K)` when the kernel
code K is not the code.

| Kernel code | Code | When |
|---|---|---|
| `REFUSE_CELL` | `REFUSE_FORMER` | Each site. |
| `REFUSE_LAW` | `REFUSE_UNSEAL` | A sealed eliminator. |
| `REFUSE_LAW` | `REFUSE_OPEN` | The name `open`. |
| `REFUSE_LAW` | `REFUSE_LAW` | The other reasons. |
| `REFUSE_TIME` | `REFUSE_CLOCK` | A binder with a time name (section 5). |
| `REFUSE_REC` | `REFUSE_PARTIAL` | Each site. |
| `REFUSE_DATA` | `REFUSE_BASE` | On a program family or cofamily. |
| `LEX_CHAR` | `REFUSE_CKKS` | A decimal literal. |

Each of the 7 rows with 2 different codes has a test row. In guest mode
the names `Seed`, `seed8`, `sd0` to `sd7` and `sdExpand` give
`REFUSE_WORD` (Q-S9-2 (a), OI-34). S15b (Q-S15b-1 (a)) adds the 75 WRK
`Word`-backed domain families, constructors, fields and defs
(`Blk128`..`wrkOtSendKeys` in `src/front/check.c:seed_word`, raising the
guest `REFUSE_WORD` domain list from 11 to 86 names, covered by 5
`test/check/wrk-*.lang` rows).

S9 notes: `REFUSE_BOUND`, `REFUSE_RETRO`, `REFUSE_ROLLBACK` and
`REFUSE_CODE` have a fix hint and no cause. No site in `src/` gives them
at S9.

`langc check --json PROG` (Q-S9-3 (a)) prints one line on stdout:
`{"diagnostics":[...],"progress":{...}}`. The key order is fixed.
`diagnostics` is empty for an accepted program. For a refused program it
has one object with the keys `code`, `kernel`, `file`, `line`, `col`,
`def`, `message` and `hint`. `kernel` is null when the kernel code is
the code, and `def` is null when the refusal has no definition.
`progress` has the keys `parsed`, `typed`, `laws_discharged` and
`laws_total`. The exit status is 0 for an accepted program, 1 for a
refused program, and 2 for a usage error, an input IO error or a memory error.
With status 2, stdout has no JSON.
An output write error also exits with 2 and may leave an incomplete line.

The hint rule: each code has one fixed hint, and the hint does not change
with the site. The table of `src/front/codes.c` has 27 `REFUSE_` rows,
and each row has the hint of its code. `docs/host/README.md` has the
codes, the JSON form and the canonical text of `langc fmt`.

## 8. Route

### 8.1 Kernel

S2 ports the barter-lang kernel and total Wasm writer at a8f0f52
(Q-S0-26 (a)) onto the tcc-wasm kit. The trap check in that source revision
is a separate gate change: barter-lang a8f0f52 adds it in `test/gate.sh`.
S3 (DONE) makes arithmetic total (Q-S0-7 (a)) and changes the trap row so a
trap on either target fails (Q-S0-42 (a)).

S2 (DONE) took the a8f0f52 tree on the kernel paths: `src/`, `test/`,
`domain/`, `examples/`, `formers/`, `docs/host/` and the Makefile. The total
kernel arithmetic comes with the port. S3 (DONE) added the kernel type `Wide`
and its kit words (Q-S3-1 (a)), the IR op `MUL_HI` and the trap row. The kit
row "a trap is equal to a trap" is gone (OI-4). The kernel has 16
refusal codes of its own. Section 7 lists the 16 domain codes, and
`REFUSE_LAW` and `REFUSE_PARTIAL` are in both. The kernel family of adjacent
swaps is `SwapWord` (Q-S2-2 (a)).

### 8.2 The five targets

- T1: one Wasm module (the kit writer) for the pool math, the moves, amend
  and replay, run by `pontoond` on its own C99 interpreter (Q-S0-27 (a)). The
  crypto is in the module: the prelude of section 4 (Q-S0-25 (b),
  Q-S1-1 (a)). `pontoond` has no crypto code and no crypto import. In member
  mode the separate WRK module (`domain/wrk.lang`) runs the WRK rounds of one
  member (Q-S1-2 (a)), while a native C99 member worker runs the T3 PBS
  evaluation and the module checks each decryption share and certificate
  (Q-S14b-1 (a), OI-15 CLOSED).
- T2: a ZK relation export in Noir (Q-S0-15 (a), Q-S0-22 (a)), and the TFHE
  share relation (Q-S1-1 (a)).
- T3: a TFHE circuit with a static depth bound (Q-S0-23 (a)). S14 measures
  the depth of the swap tests (`swap` depth 33 / 13583 PBS; `swap-floor`
  depth 34 / 13647 PBS under Radix-4 `MESSAGE_2_CARRY_2` 5:2 Dadda +
  Sklansky), and the USER sets the bound to 40 (Q-S1-6 (a), Q-S14-1 (a),
  OI-14 closed). S14b adds the sealed reserve updates (`swap-seal` depth 35 /
  13967 PBS / 34071 nodes; `swap-floor-seal` depth 36 / 14031 PBS / 34294
  nodes, headroom 4 under bound 40; full input `s1 = x + dx` per law P3, old
  reserves kept on reject via `mux64` per Q-S1-8 (a)) and masked threshold
  decryption add (`mask` depth 7 / 144 PBS / 432 nodes, `add64 c r` mod 2^64,
  OI-18 CLOSED) (Q-S0-14 (b), Q-S14b-2 (a), Q-S14b-3 (a)). A native C99 member
  worker evaluates T3 PBS and members certify the result (Q-S1-10 (a),
  Q-S14b-1 (a)); replay checks certificates only. From S14b2 the module
  `domain/seal.lang` (`build/seal.wasm`, 8 entries) checks each decryption
  share by the `shStubT` relation (`sealShareW`) and each spare partial by a
  degree-2 check (`sealPolyW`), combines the partials (`sealCombineW`) and
  checks the certificate (`sealCertW`); the native worker `build/sealworker`
  runs the real PBS (Q-S14b2-1 (a) to Q-S14b2-4 (a), section 1.22). The Noir
  proof of a decryption share (Q-S1-1 (a)) is OI-37, and law C4 stays ASSUMED.
- T4: Bristol Fashion circuits for the joint quote (Q-S1-7 (a)) and the
  amendment tally (Q-S0-20 (a)), for the WRK protocol (Q-S0-24 (a), M1). S15
  ships `langc [--kit] t4 [-o DIR] NAME PROG` and `build/t4tool` for `quote`
  (2-leg joint quote + credit link B2 + slippage floor `qtT9`, 64/128-bit
  non-restoring division: 30,788 AND / 122,146 gates), `quote-leg` (single-leg
  swap witness: 15,489 AND / 61,266 gates), and `tally` (M=16 weighted tally
  with `t >= tMin`: 2,128 AND / 6,557 gates) in pure `{AND, XOR, INV}`
  LSB-first COSIC Bristol Fashion (Q-S15-1 (a) to Q-S15-3 (a)). S15b ships the
  separate WRK party module `domain/wrk.lang` (`build/wrk.wasm`, 18 entries,
  per-row/per-step/per-OT batch calls via `pontoond call wrk.wasm -`, zero
  crypto in `pontoond`) and `build/wrktool` (Q-S1-2 (a), Q-S15b-1 (a) to
  Q-S15b-4 (a), OI-36 dual-mode `mpcCertAll`). S15c adds `seedWordsW` (19th
  entry of `domain/wrk.lang`, `sdExpand` stream tag 1 inside the module),
  `build/wrktool plan`, `build/memberrun`, and `pontoond member` (TCP mesh,
  16 MiB length-prefixed framing, always-on `getentropy`, protocol-agnostic
  plan VM, zero crypto in `pontoond`; Q-S1-3 (a), Q-S1-4 (a), Q-S15c-1 (a) to
  Q-S15c-3 (a), OI-33 CLOSED).
- T5: a JSON report: pool facts, governance facts, law counts, the verdict
  at each height.

### 8.3 Four C programs

`langc`, `langc mcp`, `langc serve` and `pontoond`, as design sec 7. Keep
them separate: `langc mcp` and `langc serve` are for agents that WRITE
pontoon-lang; `pontoond` runs a compiled module. In member mode `pontoond`
opens TCP links to the other members, with TLS by a proxy (Q-S1-3 (a)), and
reads a 32-byte OS seed for each run (Q-S1-4 (a)).

### 8.4 The x402 route

`langc serve` gives the `langc mcp` tools over HTTP (Q-S0-29) at the prices
of Q-S0-30 on the network of Q-S0-31. A request with no payment gets a 402
response with the price. `langc serve` calls the facilitator verify and
settle routes through libcurl. The facilitator URL and the payTo address
are USER inputs; `langc serve` does not start without them (OI-5). The x402
shape follows mandate-lang `docs/VALIDATION.md` "The x402 route (S8)". Field
names are checked against the x402 text in S17 (OI-1).

S17 result (S17b2): `build/langc-serve` gives the 11 tools of `langc mcp`
on `POST /v1/tools/*` and on `POST /mcp`. A paid call follows the order of
the mandate-lang shape: read the governed price, send a 402 response with
the price if the request has no payment, verify the payment with the
facilitator, run the tool, then settle the payment. The properties are: a
request that is refused before the tool runs pays nothing; a tool process
that fails or does not reply in time gets no settle call; a refused settle
call gets no tool result; only a settled call gets a `PAYMENT-RESPONSE`
header. `docs/SERVE.md` specifies the routes, the limits and the count log.

### 8.5 The demo

Two domains, one pool on each. Two deposits are attested and settle in a
batch: each crosses both pools in one entry, and each gets a certified
release. A third deposit misses its floor and refunds at its deadline. A
reused nullifier gives `reject reused`. Then a t-of-n amendment raises the
fee and t, and the next move needs the new t. `pontoond` replays the log and
gives the same `Params` as the fold of `amend` (G1).

## 9. Agent adoption

Each item of the pasted block (design sec 9.2) maps to a slice. USER marks
an outward step that the USER does.

| Pasted item | Where |
|---|---|
| One canonical form per operation, `langc fmt` | S9 (DONE) |
| `langc check --json`, fix hints, progress counts (parsed, typed, laws discharged) | S9 (DONE) |
| `SKILL.md` with 3 to 5 graded examples | S16 |
| An MCP server in TinyCC (`langc mcp`) | S16 |
| `AGENTS.md` and a README table on when to use the language | S0 DRAFT, S21 final (DONE, Q-S21-8 (a), Q-S21-9 (a)) |
| Token-count comparison against Python and Rust | S20 (DONE, Q-S0-39 (a), Q-S20-0 to Q-S20-4 (a), `docs/TOKEN-BASELINE.md`; offline estimate 2.15x Python / 2.57x Rust; API route OI-40) |
| MCP server entry in the public registries | S18a `server.json` (DONE, Q-S18-1 (a)); submission USER |
| An OpenAPI description | S18a `openapi.yaml` (DONE, Q-S18-2 (a)) |
| The price in the 402 response | S17 (Q-S0-30) |
| Sec 1: MCP tools and x402 endpoints, price $0.01 to $0.20 | S16, S17 |
| Sec 1: Agent Skills | S16 |
| Sec 2: FUNDING.yml, funding.json, llms.txt, ai-donate.json | S18a (DONE, Q-S0-34, Q-S18-3 to Q-S18-5; no ai-donate.json) |
| Sec 2: AGENTS.md or Skills in the repo | S16, S21 (DONE, `AGENTS.md` final and linked from `llms.txt`) |
| Sec 3: AgentFund milestones | S21 candidates (DONE, Q-S0-36, Q-S21-7 (a), `docs/MILESTONES.md`); campaign USER |
| Sec 3: human channels (GitHub Sponsors) | Sponsor flag at the seed; channels USER |
| Sec 4: frame the value in agent terms | S21 (DONE, Q-S0-37, Q-S21-8 (a), `README.md` "What an agent gets") |
| Start 1: funding metadata | S18a (DONE) |
| Start 2: one capability as MCP tool or x402 endpoint | S16, S17 |
| Start 3: a short Skill | S16 |
| Start 4: list the tool in discovery surfaces | S18a files (DONE); listing USER |
| Start 5: measure agent traffic and payments | S17 count log (Q-S0-35); reading USER |

USER steps: each deploy of `langc serve`, the TLS proxy of `langc serve` and
of each member, each registry submission, the payTo wallet, the facilitator
account, any AgentFund
campaign, and the public flip of the repo.

## 10. Tests

The dev-language rule (USER ruling 2026-10-09) holds. Unit and integration
tests are in C (host) and in pontoon-lang (guest). The x402 test uses a C
client against a local `langc serve` and a stub facilitator in C, and a
public test-network row (Q-S0-38 (a)). Each prelude operation has a row
against the quorum-lang C oracle (Q-S1-5 (a)).
No new node, Python or shell harness. The kit's node differential stays.
`make check` is the gate; logs that are kept come from a serial run.

S22 close verification (records only, Q-S22-2 (a)): S22 changes only
`docs/PLAN.md`, `README.md` and `AGENTS.md`, so it reuses the S21 close gate
on tree `8b0bd0bb` (`W/s21/gate-close-s21.log`, `rc 0`, 3,417 s, 0 failures)
and the 10 of 10 S21 `make -B` mutants (`bad_restore=0`). The S22 offline
close verifier ran `sh test/review.sh`, `build/metatool --check`,
`build/mintool --check docs/R2-MINIMALITY.md`, `build/tokcount --check
docs/TOKEN-BASELINE.md` and `build/tokcount --estimate`, a pure-ASCII audit
of the 3 docs, and a hash check of the 619 frozen files (619 of 619 OK). All
rows passed.

## 11. Port sources

| Source | What |
|---|---|
| bridge-lang f04ac23 | The pool and bridge design; the Hedberg, integer invariant, liquidity and credit readings. |
| barter-lang a5ae739, df78228, a8f0f52 | The S0 shape, the S1 rulings, the kernel and total Wasm writer, the R0 trap row, the crypto prelude slices. |
| gavel-lang d71bd96, 86c2f30 | The earlier S1 rulings, total arithmetic, the crypto prelude. |
| orbit-lang 2162fb2 | Self-reference as a fixed point (law G1). |
| ratify-lang a2322ef | Self-amendment by height, the kernel (through the barter-lang port, Q-S0-26 (a)). Not its host-import crypto ABI (Q-S0-25 (b)). |
| quorum-lang | `src/crypto`: the prelude reference and C oracle (Q-S1-5 (a)), the FHE and MPC tally. |
| permit-lang | The R0 no-trap reading, `REFUSE_PARTIAL`, `test/notraptool.c`, `langc mcp`, `check --json`, `SKILL.md`, the token comparison. |
| mandate-lang | The x402 shape. |

## 12. Slices

| Slice | Work | State |
|---|---|---|
| S0 | Seed from the kit, design, this plan, README and AGENTS drafts | DONE |
| S1 | The USER rules section 1.2 | DONE |
| S2 | Port the kernel and total Wasm writer; leave the separate trap check for S3 (Q-S0-26 (a), section 8.1) | DONE |
| S3 | Total arithmetic with `Wide`, the trap row (Q-S0-7, Q-S0-42) | DONE |
| S4 | R1 formers, `Enc` and `open` (Q-S0-2) | DONE |
| S5 | Base types of design sec 3; the parameter of `Sealed` (Q-S4-3 (a)) | DONE |
| S6 | Pool operations and laws P1 to P6 | DONE |
| S7 | The bridge move and laws B1 to B5 | DONE |
| S8 | Governance and provider shares: `Params`, `govAmend`, `govReplay`, laws T1, G1 to G3, G5 with the close exception (Q-S8-2 (a), Q-S8-5 (a), OI-10); the provider shares and laws P1, P4, P5, P6 for a deposit and a burn (Q-S8-4 (c), OI-24); `Genesis` (Q-S8-3 (a), OI-12); the S7 stand-ins move into `Params`, `GovState` and the log (OI-25) | DONE |
| S8b | The crypto prelude part 1, first commit (Q-S0-25 (b), Q-S8b-1 (a)): `Word` and `REFUSE_WORD`, the BN254 fields Fr and Fp, the C oracle rows (Q-S1-5 (a)) | DONE |
| S8b2 | The crypto prelude part 1, second commit (Q-S8b-1 (a)): G1, Poseidon (Q-S0-21 (a)), the Schnorr signature check that replaces `sgOk` (Q-S8b-2 (a), OI-27), the `Key` and `Sig` records (Q-S8b-3 (a)), the natives `feMulC` and `ptMulC` (Q-S8b-4 (a)) | DONE |
| S8c | The crypto prelude part 2 (Q-S1-1 (a), Q-S8c-2 (a)): the BN254 pairing, the C builtin `pairCheckC` (Q-S8c-4 (a)), the Groth16 verifier `g16Verify` (Q-S8c-1 (a)) with the gavel-lang `elig` vector (Q-S8c-3 (a)), the C oracle rows | DONE |
| S8c2a | The crypto prelude part 2, second commit, the verifier side (Q-S8c-2 (a), Q-S8c2-1 (b)): the C Groth16 check (the gavel-lang `noir` mode, the `nr_*` reader), the 4 gavel-lang golden dirs in `test/noir/`, the gate block and the cmp row; the mutants n1 to n7 are KILLED, m8 stays LIVE (Q-S8c2-5 (iii)) | DONE |
| S8c2b | The crypto prelude part 2, third commit (Q-S8c2-1 (b)): the 6 pontoon Noir circuits (Q-S8c2-3 (c)) with the digest statement (Q-S8c2-4), their verify keys, golden proofs and wrappers, the generation tools (Q-S8c2-2 (c)); the plan is below this table | DONE |
| S8d | The crypto prelude part 3 (Q-S8d-1 (a) to Q-S8d-4 (a)): ChaCha20 on `Word`, `Seed` and `sdExpand` (Q-S1-4 (a)), the MPC output check `mpcCert` (Q-S1-1 (a), Q-S8d-3 (b)); the plan is below this table | DONE |
| S9 | Refusal codes (the kernel code map, Q-S4-1 (a), Q-S9-1 (a)), the 11 seed names (Q-S9-2 (a)), `check --json` (Q-S9-3 (a)), `langc fmt` (Q-S9-4 (a)); the plan is below this table | DONE |
| S10a | T1 lowering, part 1 (Q-S10-1 (a) to Q-S10-4 (a)): the run-time `elim` of a family value, the bounded walk, the lists of the host form with the bound 1024 and the status 1, the out words, the memory export, the T1 entries `swapT1`, `releaseT1` and `refundT1` of `domain/t1.lang`, the t1 and hostlist rows | DONE |
| S10b1 | T1 lowering, part 2, first commit (Q-S10b-1 to Q-S10b-21): the IR call and the helper functions (Q-S10b-1 (a)), the prelude of `mpcCert` and `govAmend` in Wasm, 24 out words and the host region at byte 192 (Q-S10b-3 (a)), the host lists with elements of k words and their bounds (Q-S10b-9 (a) to Q-S10b-11 (a)), the T1 entries `attestT1`, `quoteT1`, `mpcCertT1` and `govAmendT1` (Q-S10b-2 (a), Q-S10b-4 (a)), the slot reuse and the engine limits (Q-S10b-16 (a)), the refused build with no output file (Q-S10b-17 (a), Q-S10b-19 (b)), the t1 and hostlist rows | DONE |
| S10b2a | T1 lowering, part 2, second commit (Q-S10b2-1 to Q-S10b2-15): the loop form with out-slot step helpers (`IR_STMT_PUT`, `ACC_SLOT_WORDS_MAX` 256, `ACC_NEST_DEPTH_MAX` 6, `SEAL_MAX` 16, `HELPERS_MAX` 64), `PairAcc` in `pairLoop`, the pairing arithmetic helpers (`f12Mul`, `f12Inv`, `mDblS`, `mAddS`), the c9 closed-spine fix, `G1s` and `G2s` (bound 16, split `Fp2` fields `g2HeadX` and `g2HeadY`), `pairCheckG` (form (2r) after `htInc`, canonical check before `feToMont`) and `pairCheckT1`, the `ENTRY_PARAMS` refusal above 64 parameters, the t1/hostlist/ir refusal rows | DONE |
| S10b2b | T1 lowering, part 2, third commit (Q-S10b2-3 (a), Q-S10b2b-1 to Q-S10b2b-3): `g16VerifyT1` in Wasm (`G16Pubs` bound 16, `vkFold` with `VkAcc` and `ptMulC`, closed-spine `pairLoop`, closed swap vk, helper-mask deduplication and `pairStep` helper, rows) | DONE |
| S10c | T1 lowering, part 3 (Q-S10-3 (a), Q-S10c-1 to Q-S10c-4): `govReplayT1` in Wasm (`HoldingWire` bound 16, `LogWire` bound 16 for 6 non-amend `Entry` kinds, `Verdict ReplaySummary` 15 out words, 7 `LIST_BOUNDS` rows, first-order `lwRev` and `elim_walk`, no cap raises, rows and mutants) | DONE |
| S11 | `pontoond`: C99 Wasm interpreter, log replay (Q-S0-27 (a), Q-S11-1 to Q-S11-4). No crypto code and no host imports (Q-S0-25 (b), Q-S1-1 (a)) | DONE |
| S12 | T5 JSON report (Q-S0-40 (a), Q-S12-1 to Q-S12-4): `langc [--kit] report PROG` (`pontoon-t5-static-v1`) and `pontoond replay --json` (`pontoon-t5-replay-v1`) with atomic `amend` rollback and direct `govReplayT1` parity check | DONE |
| S13 | T2 relation export (Q-S0-15 (a), Q-S0-22 (a), Q-S1-1 (a), Q-S13-1 to Q-S13-4): `langc [--kit] t2 [-o DIR] NAME PROG` for all 6 circuits (`swap`, `attest`, `quote`, `relref`, `elig`, `share`) with DL Core cross-checks, `t2-strip.pl` structural parity, OI-28 closed and OI-29/OI-30 narrowed | DONE |
| S14 | T3 TFHE circuit export, static depth bound 40 (OI-14 closed), Radix-4 `MESSAGE_2_CARRY_2` parity, real 128-bit TFHE PBS and (n=5, t=2) Shamir decryption-share checks (`langc t3`, `build/t3tool`), OI-15 swap timing data (Q-S1-6 (a), Q-S14-1 to Q-S14-3) | DONE |
| S15 | T4 Bristol Fashion circuits (`langc t4`, `build/t4tool`): 64/128-bit non-restoring `quote` (30,788 AND) and `quote-leg` (15,489 AND, Q-S1-7 (a)), M=16 weighted `tally` (2,128 AND, Q-S0-20 (a)), OI-18 pinned for S14b (Q-S15-1 to Q-S15-3) | DONE |
| S15b | T4 part 2: WRK party module `domain/wrk.lang` (`wrk.wasm`, 18 entries: `gfMul128`, ChaCha20 garble/eval/hash, KOS15/LaAND, BN254 Chou-Orlandi base OT, OI-36 `mpcCertAll`), `build/wrktool` C99 + `pontoond` parity (67,417 rows, 0 mismatches), `t1.wasm` unchanged (Q-S1-2 (a), Q-S15b-1 to Q-S15b-4, OI-36 CLOSED) | DONE |
| S15c | `pontoond` member mode: TCP mesh (Q-S1-3 (a)), always-on OS `getentropy` seed via `seedWordsW` (Q-S1-4 (a), OI-33 CLOSED), protocol-agnostic plan VM, live multi-process WRK runs (`fa1` `n=2,3` 8/8, `tally` `n=3` 2/2, cheating `ABORT`, faults, non-repeat; Q-S15c-1 to Q-S15c-3) | DONE |
| S14b | Sealed reserves and masked decryption part 1 (Q-S0-14 (b), Q-S1-7 (a) to Q-S1-9 (a), Q-S14b-1 to Q-S14b-3, OI-15/OI-17/OI-18 CLOSED, OI-16 OPEN): 3 new T3 circuits (`swap-seal` depth 35, `swap-floor-seal` depth 36, `mask` depth 7) + 6 goldens, `maskDec`/`law def maskDecOk` (`domain_law_defs` 68 -> 69, `t1.wasm`/`wrk.wasm` frozen), OI-17 `SealMove` + `sealDueNoRefund`, `SealSettle` + laws, `t3tool` parity + 57 real PBS + C1 (n=5, t=2) share differential, 14 `make -B` mutants | DONE |
| S14b2 | Sealed reserves part 2 (Q-S14b-1 (a) to Q-S14b-3 (a), Q-S14b2-1 (a) to Q-S14b2-4 (a), base `f9aeaf0`, OI-37 OPEN, law C4 stays ASSUMED): `domain/seal.lang` (`build/seal.wasm`, 8 share, combine, flow, message, signature and certificate entries), 7 read-only T3 DAG accessors, native C99 member worker `build/sealworker` (full `mask` DAG with 144 real PBS, `mux64` sample with 24 real PBS), 134 `pontoond call` parity rows, live member-mode settlement runs (n = 5 and n = 3, 5 `sealCertW` replay rows, 4 cheat rows), 14 `make -B` mutants | DONE |
| S16a | `langc [--kit] mcp` stdio JSON-RPC 2.0 server (`2025-11-25`, 11 tools, `path` xor `source` with `<source>`, `src/mcp.{h,c}`, `src/jsonin.{h,c}`), CLI verbs `explain`, `base`, `law` (`src/front/codes.c` 71 rows, `src/front/plantab.{h,c}` 27 base + 26 laws synced with `src/front/json.c`), `build/mcptool` (`test/mcptool.c`, 12 rows in `test/mcp/*.{in,out}`), 11 gate rows, 4 `test/review.sh` isolation guards, `docs/MCP.md` (Q-S16-1 (a) to Q-S16-4 (a), Q-S16-6 (a), OI-38 OPEN; base `601180a`, S14b2 `u7` close gate accepted as `u0`) | DONE |
| S16b | `skills/pontoon-lang/SKILL.md`, 5 graded examples (`examples/skill/g1..g5-*.lang`, `kit.txt`), `build/skilltool` (`test/skilltool.c`) and 3 negative fixtures (Q-S16-5 (a), Q-S16-6 (a)); 4 gate count lines (`skill negatives: 4 of 4`); 12 of 13 `make -B` mutant rows KILLED, OI-39 OPEN | DONE |
| S17 | `langc serve` and x402 with the C stub facilitator: S17a1 (x402 version 2 wire layer), S17a2 (facilitator client and governed price loader), S17b1 (`build/langc-serve`), S17b2 (integration and negative gate rows, `docs/SERVE.md`); Q-S17-1 to Q-S17-15 | DONE |
| S18 | `server.json`, `openapi.yaml`, `llms.txt`, `funding.json`, `.github/FUNDING.yml` (Q-S18-0 to Q-S18-6 (a), Q-S18b-s3-1 (a)): S18a (the 5 metadata files, offline schema cross-check PASS, OI-2 and OI-3 CLOSED) and S18b (`test/metatool.c` / `build/metatool`, `Makefile` wiring, 6 `meta` gate rows, 18 of 18 `make -B` mutants KILLED) | DONE |
| S19 | The public test-network row (Q-S0-38 (a), Q-S19-0 to Q-S19-4 (a), Q-S19-2 (c)): `build/servetool --testnet` and fail-closed `make check-testnet` (4 live checks on `POST /v1/tools/list-base` over direct libcurl HTTPS on `base-sepolia` only, governed spend cap 10000 atomic units / 1 cent via `pontoond replay`, 21 preflight input checks, pass/fail rows only with redaction); `build/servetool --testnet-selftest` against `build/x402stub`, 4 new `--negative` kinds (`testnet-mainnet`, `testnet-overcap`, `testnet-replay`, `testnet-leak`), and 8 offline `serve testnet` rows in `test/gate.sh`; 14 of 14 `make -B` mutants KILLED; live run WITHDRAWN now (no S19b; operator-only, `docs/SERVE.md`); zero edits under `src/` | DONE |
| S20 | Token comparison against Python and Rust (Q-S0-39 (a), Q-S20-0 to Q-S20-4 (a)): `test/eval/{pool,liq}.lang` (unchanged, kit mode, 42 rows, 6,842 B, 1,711 est), stdlib `test/baseline/{pool,liq}.py` (14,727 B, 3,682 est, 2.15x), std-only 0-dep `test/baseline/rust/` (`pool.rs`, `liq.rs`, 17,603 B, 4,401 est, 2.57x), C99 `test/tokcount.c` (`build/tokcount`, compact FIPS 180-4 SHA-256 with `"abc"` self-check, 0 `default:` arms, 0 Clang warnings), `docs/TOKEN-BASELINE.md` (offline `ceil(bytes / 4)` estimate, OI-40 for live `make tokens`), 2 offline `make check` rows (`token report hashes: 6 of 6`, `token estimate: passed`), fail-closed `make check-baseline` (`token outputs: 4 of 4`) and `make tokens` (not run), `test/review.sh` S20 checks, `test/gate.sh` unchanged; 10 of 10 `make -B` mutants KILLED; zero edits under `src/` or `domain/` | DONE |
| S21 | README and AGENTS final, the demo, candidate milestones, the R2 gate row (`Q-S21-0` to `Q-S21-11 (a)`): `docs/R2-MINIMALITY.md` (Table A 32 base names, Table B 13 roles), C99 `test/mintool.c` (`build/mintool`, `--unit`, `--check`, 5 `--negative` kinds; `r2 minimality: 31 of 32 (1 waived: OI-41); roles: 13 of 13`), `examples/govlog.lang` (`Statement`/`Ballot`/`Log`), `examples/wide-kit.lang` (`Wide` ops), `test/pontoond/demo.log` + `demo-reused.log` + `json/demo.json`, offline `make demo`, `docs/DEMO.md`, `docs/MILESTONES.md`, final `README.md` and `AGENTS.md` (OI-19 CLOSED), `llms.txt` + `test/metatool.c` flip, `test/review.sh` doc/demo/mintool block; 10 of 10 `make -B` mutants KILLED; zero edits under `src/`, `domain/`, `skills/`, or `design/` | DONE |
| S22 | Close (records only, Q-S22-0 to Q-S22-6 (a)): lead status, rulings sec 1.1 and 1.25, close verification note sec 10, sec 12 S22 DONE and summary, sec 13 42-item close tally, final README.md and AGENTS.md status lines; 619 of 622 tracked files frozen byte-equal to b440f5b; S21 gate and 10/10 mutants reused plus offline close verifier | DONE |
| S23 | The `Batch` carrier and batch settlement (plan reopened by Q-S23-1 (a); Q-S23-1 to Q-S23-9 (a)): `Params.pmBatch` + `pmBatchFloor` (`bMin = 2`), `Amendment.adBatch`, `family SealMoves`, `family Batch`, `family BatchSettle`, `batchSettle` replacing single-move `sealSettle`, restated + new batch laws (`domain_law_defs` stays 69), guest eval/check/example tests, R2 minimality 32 of 32 (0 waived; OI-41 CLOSED), OI-43 and OI-44 recorded | DONE |
| S24 | Sealed recipient, minimal public outcomes, sorted releases and signed T1 batch replay with governed sizes (Q-S24-1 to Q-S24-6, OI-43 and OI-44 CLOSED) | DONE |

The S8c2b plan (Q-S8c2-1 (b) to Q-S8c2-4, Q-S8c2b-1 to Q-S8c2b-4), DONE
2026-11-12:

- The circuits: S8c2b wrote 6 Noir circuits by hand: `swap` (the swap
  validity with the pool test), `attest` (the bridge attest), `quote`
  (the move correctness: the quote and 2 swap legs, Q-S8c2b-3 (a)),
  `relref` (the release and refund), `elig` (the ballot eligibility,
  Q-S8c2b-1 (a)) and `share` (the TFHE share stub). `test/noir/t2/`
  holds one golden dir of 7 files for each circuit.
- The statement: each circuit has one public input, the `hsMsg` digest
  of all its checker inputs (Q-S8c2-4). The checker inputs are the
  witness. `build/cryptotool noir NAME DIR` prints 10 defs for each t2
  dir, and the gate compares them with the defs of
  `test/crypto/t2.lang`.
- The digest rows (USER ruling route (a), 2026-11-12): the evaluator
  cannot evaluate a full digest chain (OI-31). Thus each row checks one
  chain link (one `hsMsg` with literal `Word` args), and the C oracle
  prints each link. The full-chain rows of `dgElig`, `dgShare` and
  `dgAttest` go to the slice of OI-31.
- The tools (Q-S8c2-2 (c)): the generation script used the gavel-lang
  pins: nargo 1.0.0-beta.19 (the release tarball), Noir-Groth16
  4b7caace (Noir to R1CS), snarkjs 0.7.5 and circomlibjs 0.1.7, the Noir
  dependency poseidon v0.1.1 and one phase-2 contribution. The script
  read the gavel-lang tool cache and did not write to it. The script
  is not in the repo, and the gate does not run it.
- The constraint counts: `share` 2218, `elig` 15578, `swap` 9969,
  `attest` 14038 and `relref` 8007 on the Hermez ptau 14 (limit 16384);
  `quote` 27833 on the Hermez ptau 15 (limit 32768, a new blake2b pin,
  Q-S8c2b-3 (a)).
- The domain defs: `domain/domain.lang` got the Merkle path and ballot
  defs (`MkPath`, `mkRoot`, `Ballot`, `blSecret`, `blLeaf`, `blHandle`,
  `blCm`, `eligT`, Q-S8c2b-1 (a)) and the indexed Merkle tree of the
  attest witness (`nfRoot4`, `NfLow`, `atT2x`, depth 4, Q-S8c2b-2 (b)).
- The test data (Q-S8c2b-4 (a)): the C oracle got `el_msg`,
  `elig_rows` (with the elig2 cm row), the `EL_*` and `EL2_*` names and
  `EL_CM` as a literal. `FX_CM`, `xhex`, `StA` and `StL` stayed out.
- The gate: the crypto oracle compares 559 rows (506 before S8c2b) with
  0 mismatches, `test/eval/expect.txt` has 307 rows (299 before), and
  the 6 golden proofs pass.
- The mutants: 8 of 8 KILLED. The arena limit kills q6 (the `nfIns`
  order) at `t2ElRootRow`; no value row kills it (OI-32).

The S8d plan (Q-S8d-1 (a) to Q-S8d-4 (a)), DONE 2026-11-14:

- ChaCha20 (Q-S8d-1 (a)): a port of the gavel-lang block to
  `domain/domain.lang`, before `-- Base types` (rule R3). The kit rows
  are in `test/crypto/chacha.lang`. The C oracle got the ChaCha20
  section and 34 rows.
- The seed (Q-S8d-2 (a)): `Seed` and `sdExpand`, Words only. The host
  seed entry, the refusal of a user use and a field sampler are open
  items (OI-33, OI-34, OI-35).
- The MPC output check (Q-S8d-3 (b)): `mpcMsg` and `mpcCert`
  (section 4). The C oracle got one digest row of the message (one
  `hsMsg` link with literal args, OI-31) and 3 signature rows.
  `test/eval/expect.txt` got 7 `mpOk` rows: 2 accept rows, and one
  reject row each for t - 1 signatures, a wrong output digest, a wrong
  run id, a repeated signer and a key outside the committee. The gap
  to law M1 is OI-36.
- The shape (Q-S8d-4 (a)): one commit. The checker, the lowering and
  the Wasm entry did not change.
- The gate: the crypto oracle compares 597 rows (559 before S8d) with
  0 mismatches, and `test/eval/expect.txt` has 314 rows (307 before).
  The full serial gate took 12136 s. The machine ran other work at the
  same time.
- The mutants: 8 of 8 KILLED, each by a value row. c1 to c5 change
  ChaCha20: a rotation count in `ccQr`, a diagonal index in `ccDbl`, 9
  double rounds in `ccRn10`, a constant word in `ccBlockOf`, and no add
  of the input state in `ccBlock`. c6 changes the order of the counter
  and the tag in `sdExpand`. c7 and c8 change the count in `mpcCert`:
  c7 accepts t - 1 signers, and c8 counts a repeated signer two times.
  No mutant needs the arena limit (compare OI-32).

The S9 plan (Q-S9-1 (a) to Q-S9-4 (a)), DONE 2026-11-22:

- The code map (Q-S9-1 (a)): the kernel gives the code of section 7 at
  each site, and the text line ends with ` (kernel K)` when the kernel
  code K is not the code. The test rows have the 7 pairs of section 7.
  4 codes have a hint and no cause.
- The seed names (Q-S9-2 (a)): the 11 names give `REFUSE_WORD` in guest
  mode. `test/check/expect.txt` has 5 rows for them. OI-34 is CLOSED.
- `langc check --json` (Q-S9-3 (a)): one JSON line (section 7). The
  gate has 212 json refusal rows (the 19 parse rows and the 193 check
  rows) and 8 json line rows (the 6 rows of `test/json/expect.txt` and
  2 usage rows).
- `langc fmt [--check]` (Q-S9-4 (a)): the canonical text on stdout, with
  each comment. The gate has 43 idempotent rows, 2 text rows, 1 row for
  a text that is not canonical and 1 usage row. S9 rewrites no repo
  `.lang` file.
- The row counts: `test/parse/expect.txt` has 19 rows (18 before S9),
  and `test/check/expect.txt` has 193 rows (179 before).
- The gate: the full serial gate has 0 failures. It checks 212 json
  refusal rows, 8 json line rows and 47 fmt rows (43, 2, 1 and 1). As
  before S9, the crypto oracle compares 597 rows with 0 mismatches and
  the differential has 4010 cases with 0 mismatches. The gate took
  4981 s. The machine ran other work at the same time.
- The mutants: 20 of 20 KILLED. Each mutant is one edit of one C file.
  M1 to M6 change the code map: the code of the cons-list site, the
  code of `open`, the code of a sealed elimination, the read of the
  body, the kernel suffix of the text line and the kernel field of the
  JSON line. M7 to M9 change the seed name check. M10 to M15 change the
  JSON line: the key order, the escape of the double quote, 2 counts,
  a hint, and a text line in JSON mode. M16 to M19 change `langc fmt`:
  a comment, a necessary parenthesis, the exit code of `--check` and
  the digits of a word. The rows of the build kill these 19 mutants.
  Only `build/fronttool` kills M11 and M17. M20 changes the dump of
  `test/fronttool.c`: the dump does not go to the right child of an
  application. M20 was LIVE, because the row `fmt_dump` compares two
  dumps from the same function. S9 adds the row `dump_differs` to
  `test/fronttool.c`, and this row kills M20.

The S10b2a summary (Q-S10b2-1 to Q-S10b2-15), DONE 2026-12-02:

- u2 (loop form): `loop_lower` in `src/front/lower.c` lowers a fold over a
  closed bit list or a host list with a first-order accumulator in a
  caller-allocated slot (`IR_STMT_PUT` in `src/ir.h` and `src/wasm.c`;
  Q-S10b2-8 (a), Q-S10b2-9 (a)). The c9 fix lets `closed_count` count a
  list whose spine is closed even when its element fields are run-time
  values outside a host entry. `SEALED_DEFS` gains `f12PowFrom`,
  `millerBits`, `g2MulBits`, `pairLoop`, `f12Mul`, `f12Inv`, `mDblS` and
  `mAddS` (`SEAL_MAX` 16; Q-S10b2-11 (a), Q-S10b2-13 (a)), `HELPER_DEFS`
  gains the 4 arithmetic defs, and `HELPERS_MAX` is 64 (Q-S10b2-14 (a)).
  `PairAcc` rewrites `pairLoop` to the `ih X` form (Q-S10b2-12 (a)).
- u3 (host lists, `pairCheckT1`, B3 refusal): `domain/domain.lang` adds
  `G1s` and `G2s` (`g2HeadX` and `g2HeadY`, Q-S10b2-15 (a); `LIST_BOUNDS`
  16 each, Q-S10b2-5 (a)) and places `g1Len`, `g2Len`, `g2At`, `pairFe`,
  `pairStep`, `pairFold` and `pairCheckG` after `htInc` because they use
  `Height` (form (2r): a right fold over `G1s` with `elim_walk` only, no
  new IR node). `pairStep` checks canonical bounds (`feBelowMod` and
  `p2Below`) before `feToMont` and binds `q` and each converted `Fe` with
  `elim` so `g2At` and each `feToMont` run once per step. `pairCheckT1`
  in `domain/t1.lang` returns `Amount` 1 (yes) or 0 (no) with count
  mismatch 0 and empty 1 (Q-S10b2-6 (a)). `entry_of` returns -1 above
  `ENTRY_PARAMS_MAX` 64, and `lower_program` and `eval_command` refuse
  with `ENTRY_PARAMS` (`src/front/codes.c`, Q-S10b2-7 (a)).
- u4 and u5 (rows and mutants): `test/ir/entryparams.lang` adds the 8th
  ir refusal row (`ENTRY_PARAMS`); `test/ir/hostlist.lang` and
  `test/ir/hostlist-rows.txt` add `g1In` and `g2In` (10 D rows, 34 diff
  total); `test/ir/t1-rows.txt` adds 19 `pairCheckT1` rows (11 D and 8 G,
  51 diff and 8 golden total). 12 of 12 mutants are KILLED (`make -B`
  each): M1 and M2 (`G1s` and `G2s` bounds in `check.c`), M3 and M4
  (`ENTRY_PARAMS` in `check.c` and `lower.c`), M5 (`ACC_NEST_DEPTH_MAX`),
  M6 (`HELPERS_MAX`), M7 (`IR_STMT_PUT` offset in `wasm.c`), and M8 to
  M12 (`pairCheckG` count check, `pairStep` canonical range check,
  `g1Valid`/`g2ValidB`, infinity skip, and `g2At` in `domain.lang`). The
  T1 module with `pairCheckT1` is 34344300 bytes (OI-15 data; OI-15 stays
  open).

The S10b2b summary (Q-S10b2b-1 to Q-S10b2b-3), DONE 2026-12-02:

- u1 (C, domain and `domain/t1.lang`): `LIST_BOUNDS` in `src/front/check.c`
  adds `G16Pubs` at bound 16 (8 words for each `Fe`; Q-S10b2b-1 (a)).
  `SEALED_DEFS` in `src/front/eval.c` adds `vkFold` and `pairStep` (16 of
  16 within `SEAL_MAX`, Q-S10b2b-3 (a)). `src/front/lower.c` adds
  `{"vkFold", "VkAcc"}` to `LOOP_DEFS`, generalizes the `loop_lower`
  closed-spine count to host entries so the 4-pair `PairList` lowers to
  `pairLoop`, adds `pairStep` to `HELPER_DEFS`, and keeps closed
  modulus/table keys with open data parameters for 3-arg `builtin_spec` and
  `poseidon2` (Q-S10b2b-2 (a)). `domain/domain.lang` adds `VkAcc`, `icLen`,
  `icAt`, `vkFold` and `g16VerifyG` (with length guard `g1Len == 2` and
  `g2Len == 1` before the `elim`s so strict `eval` stays fast, canonical
  `< p` and `< r` checks, `ptMulC` in `vkFold`, and `pairLoop`).
  `domain/t1.lang` adds the closed swap vk constants from
  `test/crypto/t2.lang` and `g16VerifyT1` returning `Amount` 1 or 0.
- u2 and u3 (rows and mutants): `test/ir/hostlist.lang` and
  `test/ir/hostlist-rows.txt` add `pbIn` (5 D rows, 39 diff total);
  `test/ir/t1-rows.txt` adds 22 `g16VerifyT1` rows (12 D and 10 G, 63 diff
  and 18 golden total; G rows pin ground truth for the valid swap proof,
  wrong public input, `+ r` and `+ p` non-canonical inputs, off-curve A,
  swapped `[C, A]` and extra list elements). 14 of 14 mutants are KILLED
  (`make -B` each): M1 (`G16Pubs` bound 17 in `check.c`), M2 and M3
  (`builtin_spec` and `poseidon2` mask guards in `lower.c`), M4
  (`loop_lower` closed-spine guard), M5 and M6 (`vkFold` in `SEALED_DEFS`
  and `LOOP_DEFS`), M7 to M9 (`vkFold` `< r`, `htEq` and `icAt` in
  `domain.lang`), and M10 to M14 (`p1Canon a`, `p2Canon b`, `p1Canon c`,
  `A` negation and length guard in `g16VerifyG`).
- Size and RSS (OI-15 data; OI-15 stays open): the T1 module with
  `g16VerifyT1` is 22720629 bytes (33 functions, 23 of 64 helpers, 1305
  memory pages = 81.56 MiB, max 395 Wasm locals with `pairCheckT1` reduced
  from 14537 to 89 locals), shrinking by 11.62 MB vs S10b2a and running the
  full 81-row `t1` suite under default `node` well below the 4.0 GB guard.

The S10c summary (Q-S10c-1 to Q-S10c-4), DONE 2026-12-02:

- u1 (C, domain and `domain/t1.lang`): `LIST_BOUNDS` in `src/front/check.c`
  adds an explicit `host` column and 7 rows: host lists `Pools` (5 words,
  bound 16), `HoldingWire` (19 words, bound 16) and `LogWire` (29 words,
  bound 16) with `host = 1`, and non-host fold bounds `Holdings` (32: 16
  genesis plus 16 `enAdd`), `Moves` (16), `Payouts` (16) and `Releases`
  (16) with `host = 0` (Q-S10c-4 (a)). No cap changes (`SEAL_MAX` stays 16
  of 16, `HELPERS_MAX` 23 of 64, `HOST_NEST_DEPTH` 3). `domain/domain.lang`
  adds `HoldingWire` (flat so `Key` is at depth 1 and `Fe` stays at depth 3
  within `HOST_NEST_DEPTH` 3, Q-S10c-2 (a)), `LogWire` (tagged wire row for
  the 6 non-amend `Entry` kinds, Q-S10c-1 (a)), and `ReplaySummary` (14
  fields; `Verdict ReplaySummary` = 15 out words within
  `ENTRY_OUT_WORDS_MAX` 24, Q-S10c-3 (a)). `domain/t1.lang` adds `amNone`,
  `shNone`, `hwSet`, `lwApp`, `lwRev`, `lwStep`, `rpWire`, `rsSummary`
  (checked u64 totals rejecting `overCap` on overflow) and `govReplayT1`
  (25 parameters <= 64, `vdWith` builds `pmFloor` and `pmRange`,
  first-order `lwRev` plus `elim_walk` preserves forward replay order and
  avoids `gsAmend`/`gsCloses`).
- u2 and u3 (rows and mutants): `test/ir/hostlist.lang` and
  `test/ir/hostlist-rows.txt` add `pzIn`, `hwIn` and `lwIn` with trailing
  field checks and 2-element high-bit `Word` rows (16 D rows, 55 diff
  total); `test/ir/t1-rows.txt` adds 62 `govReplayT1` rows (35 D and 27 G,
  98 diff and 45 golden total; G rows pin exact ground truth for the full
  5-step lifecycle, refund, same-pool quote, bad tag, bad `Side` legs,
  genesis `overCap`/`belowTMin`/`badPrice`, reused nullifier, reversed
  order, 32 holdings, 16 moves, 16 payouts, 8 releases, summary `overCap`
  overflow on genesis pools and releases, 16 pools, asymmetric
  domain/token/tip/liquidity lifecycle, `badShares`/`lastShare`/`noDomain`
  and `addLiq` `overCap` rejections, 16-holding `enRemove` with high-bit
  `Word` limbs and over-bound status 1). `test/review.sh` checks that
  fold-only `Releases` (`host = 0`) is not exported as a host list. 18 of
  18 mutants are KILLED (`make -B` each): M1 to M7 (all 7 `LIST_BOUNDS`
  rows in `check.c`), M8 (`lwRev` in `rpWire`), M9 to M12 (`natLe n1 1`,
  `natLe n6 1`, bad tag default and tag 2/3 dispatch in `lwStep`), M13 to
  M15 (`overCap`, `belowTMin` and `badPrice` guards in `govReplayT1`), M16
  (`hwSet`), and M17 to M18 (`plAsset` and `rlAmount` totals in
  `rsSummary`).
- Size and RSS (OI-15 data; OI-15 stays open): the T1 module with
  `govReplayT1` is 22837464 bytes (+116835 bytes vs S10b2b, 34 functions,
  10 entries, 23 of 64 helpers, 1305 memory pages = 81.56 MiB with 0 added
  pages; `govReplayT1` alone has 4054 Wasm locals, 116794 B body and
  408905 heap words plus 66424 B host region = 51 pages).

The S11 summary (Q-S11-1 to Q-S11-4), DONE 2026-12-03:

- u1 (`src/pontoond/` and `Makefile`): `wasm_interp.{h,c}` implements the
  exact 37-opcode subset of `src/wasmop.h` with whole-module validated
  pre-decoded 8-byte bytecode, static type and stack validation, aligned u64
  little-endian linear memory, unconditional Section 2 Import refusal, fixed
  `min == max` memory check, zero `default:` switch arms, and Q-S11-2 (a)
  caps (50B default steps with `--limit N`, 256 call depth, 65536 value
  stack, 262144 locals, 4096 control depth, 16384 pages = 1 GiB).
  `replay.{h,c}` parses line-oriented ASCII genesis/log files
  and runs direct `govReplayT1` (<= 16 non-amend entries/pools/holdings) or
  hybrid step-by-step T1 dispatch (`attestT1` with 1024-item nullifier
  chunking, `quoteT1`, `releaseT1`, `refundT1`, `govAmendT1`, 1-entry
  `govReplayT1` for `add`/`remove`) across `amend` boundaries under law G2
  with `domain/t1.lang` unchanged (`t1.wasm` stays 22837464 bytes; Q-S11-1 (a),
  Q-S11-3 (a)). `main.c` provides `call`, `replay` (`--step`) and `check`.
  Builds cleanly under TinyCC `-std=c99 -Wall -Werror` and clang
  `-Wall -Wextra -Wswitch-enum -Werror` with zero crypto code and zero crypto
  host imports.
- u2 and u3 (gate, oracle, fixtures and mutants): `test/gate.sh` runs
  `build/pontoond call` alongside `node` on all 4010 differential grid cases
  plus 2 ABI checks, all 143 `t1-rows.txt` rows and all 55
  `hostlist-rows.txt` rows (4210 cases, 0 mismatches, 0 traps), runs a
  23-case `wasmtime` 48.0.1 oracle on small scalar modules only (never
  `t1.wasm`), validates `t1.wasm` and `hostlist.wasm` plus 6 bad/trap WAT
  controls in `test/pontoond/bad/`, and replays 12 fixtures (17 runs with
  direct vs `--step` parity, real-cert law G2 amendments, pool closes,
  checked u64 summary overflow and a 17-entry log) plus parse/usage/IO exit-2
  checks. `test/pontoond/host.c` covers section-count bounds, whole-module
  validation, Wasm type checks after a branch, i32 argument width, the operand
  stack limit, name and text parsing, void replay export refusal and >1024
  nullifier chunking. `test/review.sh` enforces zero crypto refs, zero crypto
  link inputs, zero crypto `nm` symbols and zero `default:` arms on `pontoond`.
  19 of 19 `make -B` mutants are KILLED (M1 to M19 across `wasm_interp.c`,
  `replay.c`, `main.c` and `test/review.sh`).
- Interpreter timing and RSS (OI-15 data; OI-15 stays open): TinyCC
  `pontoond` runs all 143 `t1-rows.txt` rows in 403.86 s wall (335.55 s
  exec, 33.68B steps) at 133.9 MiB RSS (12.0x lower than `node` 1605.9 MiB);
  per-entry peaks: `govReplayT1` 62 rows in 0.13 s / 62.8 MiB (515k max
  steps), `pairCheckT1` 46.26 s / 99.9 MiB (1.34B max steps), `g16VerifyT1`
  single valid 4-pair proof 68.1-71.9 s / 102.2 MiB (8.72B max steps),
  `mpcCertT1` 18.28 s / 160.0 MiB (422M max steps), `govAmendT1` 8.68 s /
  131.2 MiB (422M max steps); `hostlist` 55 rows 0.01 s / 2.64 MiB;
  differential grid 4010 cases 1.13 s / 2.66 MiB. `wasmtime` 48.0.1 runs
  small scalar modules in 0.00 s / 7.78 MiB RSS, but spikes to 3.04 GiB RSS
  (6.21 GiB footprint) on 22.84 MB `t1.wasm`.

The S12 summary (Q-S12-1 to Q-S12-4), DONE 2026-12-03:

- u1 (`src/front/json.{h,c}`, `src/main.c`, `src/pontoond/{replay.h,replay.c,main.c}`, `test/pontoond/host.c`):
  `langc [--kit] report PROG` emits deterministic single-line JSON
  (`pontoon-t5-static-v1`) reusing `check_program_progress`, `json_string`
  and `put_diag_array`, reading `bps` (10000) and `tMin` (2) directly from
  checked `Core` bodies without consuming fuel, reading `LIST_BOUNDS` via
  `family_bound`, counting live `domain_law_defs` (68) and pool/governance
  program defs, and listing exported entries via `entry_of`.
  `pontoond replay --json [--step] MODULE.wasm LOG.txt` emits deterministic
  single-line JSON (`pontoon-t5-replay-v1`) via `replay_run_report` and
  `replay_write_json`: genesis pools, `(domain, token)`-sorted final pools,
  totals, governance `cur`/`next` params, `ss_at`, `amendments`, counts, the
  4 Q-S0-40 law buckets (16/5/2/3, total 26) and per-entry verdicts
  (`index`, `height`, `kind`, `epoch`, `verdict`, `reason`), with atomic
  `amend` close rollback and direct `govReplayT1` parity checks on `<= 16`
  non-amend logs unless `--step` is set. `domain/domain.lang` and
  `domain/t1.lang` stay unchanged (`t1.wasm` stays 22837464 bytes, sha1
  `391306b4925e59323645fc420a3ef27d83aa8d1d`). `test/pontoond/host.c` adds 5
  report regressions (parity mismatch, genesis reject, canonical pool
  sorting, atomic multi-close rollback and duplicate-close rollback).
- u2 and u3 (fixtures, gate and mutants): `test/json/report-expect.txt` and
  10 golden `test/json/report-*.json` files cover `examples/{base,pool,bridge,liq,gov}.lang`,
  `domain/t1.lang` (`--kit`), and 4 parse/check refusals; `test/gate.sh`
  checks all 10 golden files, 3 usage/IO exit-2 rows (`report lines: 13 checked`)
  and all 37 `examples/*.lang` (`report examples: 37 checked`).
  `test/pontoond/genesis-reject.log` (`belowTMin`) joins `test/pontoond/expect.txt`
  (`pontoond replay: 13 logs, 19 runs`), and `test/pontoond/json/` holds 14
  golden JSON files covering all 13 logs plus `--step` (`parity: null`) and
  5 exit-2 error checks (`pontoond report: 14 golden, 5 error`). `test/review.sh`
  passes with zero crypto refs/links/symbols and zero `default:` arms in
  `src/pontoond/`. 18 of 18 `make -B` mutants (M1 to M18 across
  `src/front/json.c`, `src/main.c`, `src/pontoond/replay.c` and
  `src/pontoond/main.c`) are KILLED. OI-15 stays open.

The S13 summary (Q-S13-1 to Q-S13-4), DONE 2026-12-03:

- u1 (`src/front/t2.{h,c}`, `src/front/codes.c`, `src/main.c`, `Makefile`,
  `test/noir/t2-strip.pl`): `langc [--kit] t2 [-o DIR] NAME PROG` checks
  `PROG` as a standalone domain file, walks checked Core terms of
  `dgSwap`..`dgShare` without running the evaluator (OI-31), extracts
  `TAG_DIG`, `N` (with the `feZero` odd-count pad), wrapper kinds, and full
  parameter and projection paths, cross-checks them against the 6 C relation tables
  (exiting 1 with `T2_DRIFT` on any mismatch), reads domain globals (`B`
  from `bps`, `TAG_LEAF`/`TAG_NODE`/`TAG_*` from `nfLeaf`/`nfNode`/`mkNode`/
  `bl*`, attest `DEPTH` 4 from `nfRoot4`), and emits `main.nr` (on stdout or
  into `DIR/main.nr` with `DIR/Nargo.toml` under `-o DIR`; exit 0 ok, 1
  refused/drift, 2 usage/IO). Builds cleanly under TinyCC and clang with
  `domain/t1.lang` and `t1.wasm` unchanged (22837464 bytes, sha1
  `391306b4925e59323645fc420a3ef27d83aa8d1d`).
- u2, u3 and u4 (gate, OI eval rows and mutants): `test/gate.sh` checks all
  6 circuits structurally against `test/noir/t2/*/main.nr` via
  `test/noir/t2-strip.pl`, byte-compares all 6 `Nargo.toml` files, checks
  `--kit` parity across all 6 relations and runs 10 usage/IO/refusal/drift
  checks (`t2 export: 6 circuits, 6 toml, 6 kit, 10 refusals`, no `nargo` or
  `snarkjs` in the gate). The C front-end regressions exercise digest input
  source drift and preservation of previous output on an IO error.
  `test/eval/t2-oi.lang` (13 rows: OI-28 at 0,
  OI-30 at 1, 3, 5, 12, 15 on `{3, 7, 12}`) and `test/eval/t2-cap16.lang`
  (3 rows: OI-29 `nfRoot4` on 16 vs 17 vs 15 values, separated to stay well
  under the 2 GiB evaluator arena of OI-31) expand `test/eval/expect.txt`
  from 314 to 330 rows. `domain/domain.lang` records the OI-28 precondition
  and OI-29 capacity comment on `BridgeRule`. 13 of 13 `make -B` mutants
  (M1 to M13 across `src/front/t2.c`, `src/main.c` and
  `test/noir/t2-strip.pl`) are KILLED. OI-15 stays open.

The S14 summary (Q-S14-1 to Q-S14-3), DONE 2026-12-03:

- u1 (`src/front/t3.{h,c}`, `src/front/codes.c`, `src/main.c`, `Makefile`,
  `src/crypto/tfhe.{h,c}`, `test/t3tool.c`): `langc [--kit] t3 [-o DIR]
  [--depth-bound N] NAME PROG` (`NAME` = `swap` | `swap-floor`) checks `PROG`
  as a standalone domain file, validates checked Core definitions (`bps`,
  `PoolRule.prOk`, `swCapT`..`swProdHiT`, `swT1`..`swT6`, `swap`,
  `swTail2`..`swTail6`, and for `swap-floor` `qtT9`/`qtLast`/`belowFloor`)
  without invoking the evaluator (exit 1 `T3_DRIFT` on mismatch), lowers the
  circuit into the Radix-4 `MESSAGE_2_CARRY_2` block DAG (`V1_4_PARAM_MESSAGE_2_CARRY_2_KS_PBS_TUNIFORM_2M128`,
  5:2 Dadda multiply, Sklansky parallel-prefix add, binary-tree compare,
  5-way AND) while statically checking `max_val < 16`, `max_noise <= 5`, and
  `pbs_depth <= min(N, 40)` (exit 1 `REFUSE_DEPTH` on violation), and emits
  deterministic `NAME.t3` IR (plus a `NAME.json` manifest under `-o
  DIR`). `swap` has 13583 PBS / depth 33 (`dag_hash` `b29d26dc17849687`);
  `swap-floor` has 13647 PBS / depth 34 (`dag_hash` `4872fc57f2b5a873`).
  `src/crypto/tfhe.{h,c}` implements minimal 128-bit CGGI PBS and (n=5, t=2)
  Shamir LWE threshold decryption shares over BN254 `Fr` with Keccak-256
  commitments; it links only into `build/t3tool` (never `langc` or
  `pontoond`). `t1.wasm` is unchanged (`22837464` bytes, sha1
  `391306b4925e59323645fc420a3ef27d83aa8d1d`).
- u2 to u5 (gate, `t3tool`, `fronttool`, `review.sh`, mutants): `test/gate.sh`
  checks both golden `.t3` and `.json` exports, `--kit` parity, and 18
  depth/clamp/drift/usage/IO rows (`t3 export: 2 circuits, 2 json, 2 kit, 18
  refusals`). `build/t3tool` checks 22 64/128-bit swap parity vectors across
  both circuits (including 64-bit overflows and 128-bit edges), 39 real
  128-bit TFHE PBS (max-noise 5:2 compressor, 5-way AND, CMP/MERGE/LE/LT,
  NOT_BIT negacyclic tail, 4x4->8 multiply 15*15=225), and (n=5, t=2) Shamir
  share checks (10/10 3-of-5 subsets, 5-of-5, signed flood noise, 7 refusals;
  `t3 tfhe: 22 swap parity vectors (2 circuits), 39 real PBS, shares 12 ok 7
  refused`; ~30 s, 117 MiB RSS under `tcc`). `test/fronttool.c` adds T3
  IO-preserve, depth, and drift regressions; `test/review.sh` extends the
  `pontoond` zero-crypto guard to ban TFHE refs/links/symbols. 14 of 14
  `make -B` mutants (M1 to M14 across `src/front/t3.c`, `src/crypto/tfhe.c`
  and `src/main.c`) are KILLED. OI-14 is CLOSED at 40; OI-15 stays OPEN.

The S15 summary (Q-S15-1 to Q-S15-3), DONE 2026-12-04:

- u1 (`src/front/t4.{h,c}`, `src/front/codes.c`, `src/main.c`, `Makefile`,
  `test/t4tool.c`, `test/t4/`): `langc [--kit] t4 [-o DIR] NAME PROG` (`NAME`
  = `quote` | `quote-leg` | `tally`) checks `PROG` as a standalone domain file,
  validates checked Core definitions by FNV-1a structural fingerprints (`bps`,
  `PoolRule.prOk`, `swap`, `quote`, `tMin`, `Members` bound 16, `Ballot`,
  `Params.pmFloor`, `htLe`) without running the evaluator (exit 1 `T4_DRIFT` on
  mismatch), lowers to pure `{AND, XOR, INV}` LSB-first COSIC Bristol Fashion
  (strict SSA topological wire order, non-restoring division + Dadda 3:2/2:2
  multiply with 1-AND Free-XOR adders; exact 68-bit tally tree; zero-masked
  reject outputs), and streams `NAME.bristol` on stdout or installs
  `DIR/NAME.bristol` and `DIR/NAME.json` (`pontoon-t4-bristol-v1`) under `-o
  DIR` with serialized writers and atomic per-file replacement (`flock` +
  `mkdtemp` + backup/rollback). Measured sizes: `quote` 30,788
  AND / 88,927 XOR / 2,431 INV / 122,146 gates / 122,786 wires / AND-depth
  9,799 / 3,156,123 B (non-restoring saves 23.5% ANDs vs restoring 40,240 AND);
  `quote-leg` 15,489 AND / 44,594 XOR / 1,183 INV / 61,266 gates / 61,587 wires
  / AND-depth 4,930 / 1,534,453 B (saves 23.4% vs restoring 20,215 AND);
  `tally` (M=16, 64-bit weights, `tMin=2`) 2,128 AND / 4,220 XOR / 209 INV /
  6,557 gates / 7,661 wires / AND-depth 72 / 147,605 B. Compact goldens in
  `test/t4/` (`{quote,quote-leg,tally}.json`, `sha256.txt`, `fa1.bristol`) pin
  every emitted byte within the diff budget. `domain/domain.lang`, `t1.wasm`
  (`22837464` bytes, sha1 `391306b4925e59323645fc420a3ef27d83aa8d1d`), and all
  24 T5 JSON goldens remain unchanged.
- u2 to u5 (gate, `t4tool`, `fronttool`, `review.sh`, mutants): `test/gate.sh`
  verifies all 3 circuits (stdout vs `-o DIR`, golden JSON, SHA-256 byte pins,
  `--kit` parity), dynamic `bps = 10001` and `tMin = 3` exports, 4 end-to-end
  `build/t4tool` + `langc --kit eval domain/t1.lang` `swapT1`/`quoteT1`
  agreement and perturbation-reject rows, and 16 usage/IO/drift refusals (`t4
  export: 3 circuits, 3 json, 3 sha256, 3 kit, 4 eval, 16 refusals`).
  `build/t4tool` (standalone C99, zero crypto) checks `test/t4/fa1.bristol`
  (8/8 positive control), 6 negative Bristol format refusals, manifest parity,
  and 312 clear-vs-Bristol 64/128-bit edge and stress vectors (`t4 bristol:
  fa1 8/8, format refusals 6/6, quote-leg 120/120, quote 72/72, tally
  120/120`). `test/fronttool.c` adds T4 IO-preserve and 8 `T4_DRIFT`
  regressions; `test/review.sh` extends the `pontoond` zero-crypto guard to ban
  Bristol/WRK/T4 refs/links/symbols. 14 of 14 `make -B` mutants (M1 to M14
  across `src/front/t4.c`, `src/main.c` and `test/t4tool.c`) are KILLED. OI-18
  is pinned and deferred to S14b (Q-S15-2 (a)); OI-15 stays OPEN.

The S15b summary (Q-S15b-1 to Q-S15b-4), DONE 2026-12-04:

- u1 (`domain/domain.lang`, `domain/wrk.lang`, `src/front/check.c`,
  `test/check/`): appended OI-36 `mbDistinct`/`mpcCertAll` (n-of-n
  distinct-member unanimity with `n >= tMin` and canonical `feLt o (modM frMod)`,
  keeping `mpcCert` unchanged) and non-law WRK families/defs (`Blk128` with
  R4-prefixed `blk0`..`blk3`, `ClAcc`, `WrkPair`, `WrkRow3/5`, `WrkEval3/5`,
  Karatsuba `gfMul128` mod `x^128 + x^7 + x^2 + x + 1` measured at 12,457 Wasm
  steps / 81 us, ChaCha20 `ccBlockOf` garble/eval/sponge-hash with zeroed
  unused slots, KOS15/LaAND steps with disjoint word-20 bit pad and zeroed
  unused slots, BN254 G1 `ptMulC` + `scValid` + `wrkScalarOk` Chou-Orlandi base
  OT binding `p1Y` parity and rejecting infinity/equal keys) at the end of
  `domain/domain.lang` (zero `law def`s). Extended `seed_word` in
  `src/front/check.c` with all 75 WRK `Word`-backed items (`REFUSE_WORD` in
  guest mode; 5 new rows in `test/check/wrk-*.lang` and `test/check/expect.txt`).
  Added separate `domain/wrk.lang` exporting 18 range-checked host-form entries
  (`Verdict A` / `Amount`, all within `ENTRY_PARAMS_MAX` 64 and
  `IR_OUT_WORDS_MAX` 24, zero compiler/interpreter cap raises) compiling to
  deterministic trap-free `wrk.wasm` (10,552,995 B, sha1
  `79146acf8959de4d1985c7646e16af965a212e3a`, 28 funcs, 19 exports, 1284 pages,
  `wasm-validate`, `notraptool` and `pontoond check` PASS). Verified `t1.wasm`
  (`22837464` B, sha1 `391306b4925e59323645fc420a3ef27d83aa8d1d`, pinned by
  SHA-256 in `test/gate.sh`) and all 24 T5 JSON goldens (`domain_law_defs = 68`,
  buckets 16/5/2/3) stay byte-for-byte unchanged.
- u2 to u5 (`test/wrktool.c`, `Makefile`, `test/gate.sh`, `test/review.sh`,
  mutants): added standalone zero-crypto C99 `build/wrktool` (never linked into
  `pontoond`) implementing full n-party WRK Stage A (7 explicit rounds, free
  XOR/INV, R5 echo check, all-party authenticated output opening) and Stage B
  (KOS15 correlated OT extension + `GF(2^128)` check + cross-party `X` check +
  WRK17 HaAND/LaAND + `2^-40` bucketing `B=40/5/4`, `B=3` threshold `280000`).
  `test/gate.sh` checks `wrk.wasm` determinism/`wasm-validate`/`notraptool`/
  `pontoond check`, `wrk oracle: selftest ok, stageA 42/42 (14 cheat), stageB
  31/31 (8 cheat)` (Stage A on `fa1`/`tally`/`quote-leg`/`quote` `n=2,3,5` + 14
  twins; Stage B on `fa1`/`tally` `n=2,3,5` and `quote-leg`/`quote` `n=2,3` + 8
  twins), `wrk pontoond parity: 67417 rows, 0 mismatches` (primitives,
  `hashRow3W`/`hashRow5W`, range and unused-slot zeroing checks, full `fa1` 8/8
  `n=2,3,4,5` + cheats including `evalRow5W` reject, full `tally` `n=3,5` +
  cheat, 64 sampled `quote` AND gates `n=3,5` = 1,920 rows, 10 real Schnorr
  `mpcCertAllW` rows), and `wrk baseot: 4/4 BN254 Chou-Orlandi OTs ok, 1/1
  half-A distinct, 7/7 bad inputs refused`. `test/review.sh` extends the
  `pontoond` zero-crypto guard (source, scoped `Makefile`, and full `nm`
  including static symbols) with WRK patterns. 7 of 7 `make -B` mutants (M1 to
  M7 across `domain/domain.lang` and `src/front/check.c`) are KILLED. OI-36 is
  CLOSED (Q-S15b-3 (a)); OI-15 stays OPEN.

The S15c summary (Q-S15c-1 to Q-S15c-3), DONE 2026-12-05:
- Base gate (`u0`, serial `make -B check` on `8cd03a4` under the 4 GB guard):
  `2191 s`, `rc 0`, `peak_sum_kb 1763968` (`peak_one_kb 1762112`, `node`),
  `guard no kill`, `gc_state` before equal to after.
- u1 to u2 (`domain/wrk.lang`): measured Stage A/B per-round bytes and entry
  calls for `fa1` (`n=2,3`) and `tally` (`n=3`), wrote the text plan spec, and
  added `seedWordsW` (`sdExpand` stream tag 1, 9 `Word` -> `Verdict CcSt`, 17
  out words). Rebuilt `wrk.wasm`: `10,591,144` bytes, sha1
  `58c2d0ba5a18537791e813b011e59767b5fdac62` (29 funcs, 20 exports, 1284 pages,
  deterministic, `wasm-validate`, `notraptool` and `pontoond check` PASS).
  `t1.wasm` (`22,837,464` B, sha1 `391306b4925e59323645fc420a3ef27d83aa8d1d`)
  and all 24 T5 JSON goldens stay byte-for-byte unchanged.
- u3 to u5 (`src/pontoond/member.{h,c}`, `src/pontoond/main.c`, `Makefile`,
  `test/wrktool.c`, `test/memberrun.c`, `test/gate.sh`, `test/review.sh`,
  mutants): implemented `pontoond member` (TCP mesh `I` dials `J < I` / accepts
  `J > I`, bidirectional HELLO, 16 MiB BE framing with `HELLO`/`DATA`/`ABORT`/
  `DONE`, always-on 32-byte `getentropy` wiped on exit and allowed only as `s:k`
  in `call`, `--trace FILE` raw frame capture, 12-opcode protocol-agnostic plan
  VM, zero crypto and zero `default:` arms), `build/wrktool plan` (full Stage A
  R1..R7 over Stage B `F_pre`, plus 4 `seedWordsW` parity vectors -> `67421`
  batch rows), `build/memberrun` launcher/fault harness, and `test/review.sh`
  RNG ban. Live loopback `tally` `n=3` (149k..162k plan lines, ~6.7 MB/party,
  full R1..R7) runs in `~4.5 s` at `~79 MB` max child RSS. Gate prints
  `pontoond member: fa1 n=2 8/8, fa1 n=3 8/8, tally n=3 2/2, cheat 3/3, faults
  7/7, non-repeat+peer+vm 4/4, cli-err 8/8`. 7 of 7 `make -B` mutants (`M1` seed
  not wired, `M2` ABORT not sent, `M3` frame cap off, `M4` round check off,
  `M5` pick wrong, `M6` check skipped, `M7` RNG ban) are KILLED with restore
  sha1 verified. OI-33 is CLOSED; OI-15 stays OPEN.

The S14b summary (Q-S14b-1 to Q-S14b-3), DONE 2026-12-06:
- Base gate (`u0`, serial `make -B check` on `50f81a1` under the 4 GB guard):
  `2263 s`, `rc 0`, `peak_sum_kb 1779360` (`peak_one_kb 1776976`, `node`),
  `guard no kill`, `gc_state` before equal to after.
- u1 (probe in `W/s14b/probe/r`, R untouched): measured all 3 new T3 circuits
  (`swap-seal` depth 35 / 13967 PBS / 34071 nodes; `swap-floor-seal` depth 36 /
  14031 PBS / 34294 nodes; `mask` depth 7 / 144 PBS / 432 nodes; headroom 4
  under bound 40; fixed s3 probe `xe` -> `s1` per law P3), verified `t1.wasm`
  (`391306b4925e59323645fc420a3ef27d83aa8d1d`) and `wrk.wasm`
  (`58c2d0ba5a18537791e813b011e59767b5fdac62`) stay byte-identical with
  `domain_law_defs` 68 -> 69 and buckets 16/5/2/3 = 26, and fixed the OI-17
  `SealMove` / `SealSettle` family shapes (`slp*`, `slm*`, `slo*`, `saf*`,
  `sls*`).
- u2 to u3 (`src/front/t3.{h,c}`, `domain/domain.lang`, 6 new `test/t3/*`
  goldens, 9 `test/json/report-*.json` goldens): added `swap-seal`,
  `swap-floor-seal`, and `mask` to `langc t3` (pinning `maskDec`, `unmask`, and
  `sealPoolStep` by FNV-1a fingerprint; output wiring hashed on new circuits
  while keeping S14 `swap.{t3,json}` and `swap-floor.{t3,json}` byte-identical;
  `t3_dag_eval` extended with `out_asset`/`out_credit` and `t3_dag_eval_mask`
  added), added `amAddMod`/`amSubMod`/`Masked`/`maskDec`/`unmask`/`law def
  maskDecOk` after `mpcCert` and `SealPool`/`SealMove`/`SealOutcome`/`AssetFlow`
  /`SealSettle`/`sealSettle` plus 8 plain `Path` laws after `mpcCertAll`.
- u4 to u5 (`test/t3tool.c`, `test/gate.sh`, `test/review.sh`, 14 `make -B`
  mutants): `build/t3tool` prints `t3 tfhe: 22 swap parity vectors (4 circuits),
  10 mask vectors, 57 real PBS, shares 20 ok 10 refused, C1 maskDec ok`;
  `test/gate.sh` prints `t3 export: 5 circuits, 5 json, 5 kit, 30 refusals` and
  `s14b seal: maskDec 5/5, oi17 4/4, settle 8/8, guest-open 1/1 refused (checks
  2/2)`; `test/review.sh` extends the `pontoond` zero-crypto ban, verifies
  `open` callers in `domain/domain.lang`, and verifies guest `REFUSE_OPEN` on
  `maskDec`/`unmask`. 14 of 14 `make -B` mutants (M1 to M11 in `src/front/t3.c`
  and M12 to M14 in `domain/domain.lang`) are KILLED with restore sha1 verified.
  OI-15, OI-17, and OI-18 are CLOSED; OI-16 stays OPEN; S14b2 is NEXT.

The S14b2 summary (Q-S14b2-1 to Q-S14b2-4), DONE 2026-12-07:
- Base gate (`u0`, serial `make -B check` on `f9aeaf0` under the 4 GB guard):
  `2536 s`, `rc 0`, `peak_sum_kb 1521936` (`node`), `guard no kill`, 0 `FAIL`
  rows.
- u1 (probe in `W/s14b2/probe/r`, R untouched): `domain/seal.lang` with 8
  entries and 0 exported helpers; `seal.wasm` is 9,336,579 B (`pontoond check`
  prints `ok funcs=22 exports=9 globals=1 pages=2186 max_ctrl=34`). Measured
  call times on `pontoond`: `sealCombineW` about 1.4 ms, `sealPolyW` about
  1.6 ms, `sealSigW` about 1.50 s, `sealMsgW` about 1.88 s, `sealCertW` about
  9.1 s for 5 signatures.
- u2 to u3 (`domain/seal.lang`, `src/front/t3.{h,c}`, `test/sealworker.c`,
  `Makefile`): the 8 entries, the `T3NodeOp` enum and the 7 read-only DAG
  accessors, and `build/sealworker` (`eval`, `gen-batch`, `plan`). `t1.wasm`
  (sha1 `391306b4925e59323645fc420a3ef27d83aa8d1d`) and `wrk.wasm` (sha1
  `58c2d0ba5a18537791e813b011e59767b5fdac62`) stay byte-identical, the 10
  `test/t3/*` goldens stay byte-identical, and `domain_law_defs` stays 69.
  `sealworker eval` runs 144 real PBS on `mask` and 24 real PBS on `mux64` in
  about 68 s; the live n = 5 settlement run takes about 21 s and the n = 3 run
  about 12 s.
- u4 to u5 (`test/gate.sh`, `test/review.sh`, 14 `make -B` mutants): the gate
  prints `seal wasm: 8/8 checks`, `seal pontoond parity: 134 rows, 0
  mismatches`, `seal member: live n=5 1/1, cert replay 5/5, live n=3 1/1,
  cheat 4/4, cli-err 12/12` and `sealworker eval: mask 432 nodes, 144 real
  PBS, mux64 24 real PBS, shares 5x32 ok, m=37 ok`. `test/review.sh` keeps
  `sealworker` out of `pontoond` and keeps `sealworker`, crypto and TFHE code
  out of `langc`. 14 of 14 mutants (M1 to M8 in `domain/seal.lang`, M9 and M10
  in `src/front/t3.c`, M11 to M14 in `test/sealworker.c`) are KILLED with
  restore sha1 verified. Law C4 stays ASSUMED; OI-37 is OPEN; S16 is NEXT.

The S16a summary (Q-S16-1 (a) to Q-S16-4 (a), Q-S16-6 (a)):
- Base gate (`u0`, USER ruling 2026-12-07): after three host-load blocks,
  the S14b2 `u7` close gate (`rc 0`, `2408 s`, `peak_sum_kb 1949536`,
  `guard no kill`, 0 `FAIL` rows) stands as the base gate for HEAD `601180a`
  (tracked and full diff hashes match `u7`; 11 of 11 `u6-files.sha1` OK).
- u1 (`src/jsonin.{h,c}`, `src/front/plantab.{h,c}`, `src/front/codes.c`,
  `src/front/json.h`, `src/mcp.{h,c}`, `src/main.c`, `Makefile`): strict
  RFC 8259 JSON reader (`JSON_DEPTH_MAX` 64, duplicate keys rejected),
  53-row `plantab` (27 base + 26 laws synced with `src/front/json.c`),
  71-row `codes.c` lookup with section and mapped kernel metadata, CLI
  verbs `explain`, `base`, `law` and `mcp`, and the 11-tool MCP `2025-11-25`
  stdio server (`path` xor `source` with `<source>`, `MCP_LINE_MAX_BYTES`
  1 MiB, `MCP_ARENA_LIMIT_BYTES` 16 MiB). TinyCC and Clang ASan+UBSan
  outputs match byte-for-byte.
- u2 (`test/mcptool.c`, `test/mcp/*.{in,out}`, `test/gate.sh`,
  `test/review.sh`, `docs/MCP.md`, `docs/PLAN.md`, `docs/host/README.md`,
  `AGENTS.md`, `README.md`): C99 `build/mcptool` harness, 12 transcript
  rows (61 request and 61 reply lines), 11 gate count rows, and 4
  `test/review.sh` isolation guards (`langc` zero network/curl/`pontoond`,
  `pontoond` zero MCP/`jsonin`, zero `default:` arms in `src/mcp.c` and
  `src/main.c`, `src/mcp.c` calls no function of `src/main.c`). `t1.wasm`,
  `wrk.wasm`, `seal.wasm`, the 10 `test/t3/*` goldens, and `domain_law_defs`
  (69) stay unchanged. OI-38 is OPEN; S16b is NEXT.

The S16b summary (Q-S16-5 (a), Q-S16-6 (a)):
- Base: HEAD `0e85fa9` (S16a, USER ruling 2026-12-07); the base gate `u0`
  is PASS.
- u2 (`examples/skill/g1-base.lang`, `g2-pool.lang`, `g3-fix.lang`,
  `g4-bridge.lang`, `g5-gov.lang`, `kit.txt`): 5 graded examples, 128
  lines. `kit.txt` names the examples that `check` with `--kit`.
- u3 (`test/skilltool.c`, `Makefile`, `skills/pontoon-lang/SKILL.md`): the
  C99 driver `build/skilltool [PATH N]` (exit 0/1/2) compares
  each program block with its file byte for byte, runs each command row,
  and compares the output with the text block and the exit code with the
  sentence. `SKILL.md` has 5 examples and 23 command rows.
- u4 (`test/skill/bad-exit.md`, `changed-output.md`, `bad-command.md`,
  `test/gate.sh`): 3 negative fixtures and the gate block `# skill rows:`
  with the count lines `skill checks: 5 of 5`, `skill quotes: 5 of 5`,
  `skill outputs: 23 of 23` and `skill negatives: 4 of 4` (3 fixtures and
  the count row N = 4, added in u5 for mutant M6).
- The review added `test/skill/bad-fence.md` to reject malformed closing
  fences in program and output blocks. The gate now reports `skill
  negatives: 5 of 5`.
- u5 (`docs/PLAN.md`, `docs/host/README.md`, `AGENTS.md`, `README.md`,
  `test/gate.sh`): docs and 13 `make -B` mutant rows against the skill
  block, each with restore sha1 verified. M1 (no exit compare), M2 (no
  output compare), M3 (`same_as_block` returns 1), M4 (program block
  compared for G1 only), M5 (no command character check), M6 (no example
  count check), M8 (`skill_negative` ignores the exit code), M9 (the
  checks loop ignores the `check` result) and M10a to M10d (data: 1 output
  line, 1 exit sentence, 1 byte of `g4-bridge.lang`, 1 example file moved
  out) are KILLED. M7 (the last byte of an example file is not compared)
  is LIVE. `t1.wasm`, `wrk.wasm`, `seal.wasm`, the 10 `test/t3/*` goldens,
  and `domain_law_defs` (69) stay unchanged. OI-39 is OPEN; S17 is NEXT.

The S17a1 summary (Q-S17-3 (a), Q-S17-4 (a), Q-S17-9 (a), split ruling s4-cap (a)):
- Base: HEAD `1a6cbf8` (S16b); the base gate `u0` is PASS (2,022 s,
  1,908 guard samples, peak RSS 2,185,440 KB, 0 failures).
- Wire layer (`src/serve/b64.{h,c}`, `src/serve/x402.{h,c}`,
  `test/servetool.c`, `test/x402stub.c`, `Makefile`, `test/gate.sh`,
  `test/review.sh`): standard Base64 encoder/decoder, x402 version 2
  scheme `exact` (EIP-3009 only) network/tool-tier/offer/challenge/header
  and reply parsers, independent C99 stub facilitator `build/x402stub`
  (self-contained SHA-256, 256-entry spent table, trigger signatures
  `0xbad*`, `0xfailsettle*`, `0xhttp500*`, `0xexactcap*`, `0xovercap*`),
  and `build/servetool --unit` (`serve unit: 6 of 6`). Base Sepolia uses
  its OI-1 PASS constants and refuses `--asset`/`--asset-name` overrides
  (`X402_OFFER_ASSET_FIXED`); Base mainnet requires `--asset` and
  `--asset-name` (zero mainnet address constant in the tree, review guard
  g4 count = 1, guard g5 zero `default:` arms).
- Mutants (`make -B` in R, restore sha1 verified): M1, M2, M3, M4
  (`payTo`, `network`, `asset`), M5, and M10 are all KILLED by
  `serve unit: 6 of 6`. `t1.wasm`, `wrk.wasm`, `seal.wasm`, the 10
  `test/t3/*` goldens, `domain_law_defs` (69), `src/main.c`, `src/mcp.c`,
  and `src/pontoond/` stay unchanged. S17a2 (libcurl facilitator client,
  governed price loader, `serve stub`/`serve prices` gate rows) is NEXT.

The S17a2 summary (Q-S17-3 (a), Q-S17-4 (a), Q-S17-10, split ruling s4-cap (a)):
- Base: HEAD `3fb747a` (S17a1); the S17a1 close gate is PASS (1,998 s,
  1,886 guard samples, peak RSS 1,956,816 KB, 0 failures).
- Facilitator client (`x402_verify` and `x402_settle` in
  `src/serve/x402.{h,c}`): a libcurl POST to `/verify` and `/settle`,
  protocols `http` and `https` only, no redirects, 30 s timeout, 64 KiB
  reply cap, HTTP 200 required. The `network` of a `/settle` reply must
  equal the network of the offer. Only `build/servetool` links libcurl.
- Governed prices (`src/serve/prices.{h,c}`): the price list is
  `governance.next.prices` of `pontoond replay --json` (child process,
  10 s timeout, 64 KiB output cap, verdict `accept` required, exactly 3
  prices, each from 1 to 20). A stat cache loads the list again when the
  log file changes. An error or a missing log gives no price (no stale
  price).
- Gate rows: `build/servetool --stub build/x402stub`
  (`serve stub: 10 of 10`) and `build/servetool --prices`
  (`serve prices: 6 of 6`, the 4 logs of `test/serve/`). Review guard g3
  permits socket calls and `curl_` names only in `src/serve/`,
  `src/pontoond/member.c`, `test/memberrun.c`, `test/x402stub.c`, and
  `test/servetool.c`.
- Mutants (`make -B` in R, restore sha1 verified): M6, M7a, M7b,
  `M_settle_net`, M8, M9, `M_cur_not_next`, and M11 are all KILLED.
  `t1.wasm`, `wrk.wasm`, `seal.wasm`, the 10 `test/t3/*` goldens,
  `domain_law_defs` (69), `src/main.c`, `src/mcp.c`, and `src/pontoond/`
  stay unchanged. S17b (`langc serve` HTTP server and `docs/SERVE.md`) is
  NEXT.

The S17b1 summary (Q-S17-1 (a), Q-S17-11 (a) to Q-S17-15 (a)):
- Base: HEAD `034cd76` (S17a2); the S17a2 close gate is PASS (3,823 s,
  3,163 guard samples, peak RSS 2,355,344 KB, 0 failures).
- `build/langc-serve` (`src/serve/{serve,http,child}.{h,c}`) is the HTTP
  server of `langc serve`. It is a separate binary: `src/main.c` has only
  one `serve` row, which starts it with `execv`. The server runs each tool
  as a child `langc mcp` process, thus `src/mcp.c` and the `langc` guards
  stay unchanged.
- Limits: an 8 MiB reply cap, with output files as Base64 in
  `result.files` (Q-S17-11 (a)), and `--tool-timeout` from 1 to 300 s,
  default 30 s (Q-S17-12 (a)). `x402_settle_raw` gives the
  `PAYMENT-RESPONSE` value with no change (Q-S17-13 (a)). A `path`, `out`,
  or `out_dir` key is refused at no cost: JSON-RPC `-32602` on `/mcp` and
  HTTP 400 on `/v1/tools/*` (Q-S17-14 (a)).
- Gate row: `serve unit: 10 of 10` (4 new checks for the HTTP layer, the
  argument normalization, the count log, and sibling binary lookup through
  `PATH`). Review guards g1 (Makefile
  inputs) and g2 (`nm build/langc-serve`) keep `src/main.c`, the crypto
  layer, the seal worker, and pontoond out of `build/langc-serve`.
- Split (Q-S17-15 (a)): S17b2 (the `--integration` and `--negative` gate
  rows, `docs/SERVE.md`, and the mutant run) is NEXT.

The S17b2 summary (Q-S17-15 (a)):
- Base: HEAD `9618165` (S17b1; `make check` passed with 0 gate failures,
  10 of 10 serve unit checks, 10 of 10 facilitator stub checks, and
  6 of 6 governed price checks).
- `test/servetool.c` has 2 new modes. `--integration` starts
  `build/langc-serve` and `build/x402stub` on loopback ports and sends the
  requests as an HTTP client. `--negative KIND` (`bad-402`, `bad-replay`,
  `bad-path`) is a control: each kind must exit 1.
- Gate rows: `serve startup: 7 of 7`, `serve routes: 13 of 13`,
  `serve http: 9 of 9`, `serve x402: 12 of 12`, `serve mcp: 6 of 6`,
  `serve count log: 2 of 2`, and `serve negatives: 3 of 3`.
- `docs/SERVE.md` specifies `langc serve`: the flags, the governed prices,
  the routes, the HTTP/1.1 subset, the x402 version 2 payment flow, the
  count log, and the test tools.
- Mutants M12 to M25: 15 of 15 `make -B` rows KILLED.
- S17 is complete. S18 (`server.json`, `openapi.yaml`, `llms.txt`,
  `funding.json`, `.github/FUNDING.yml`) is split into S18a and S18b
  (Q-S18-6 (a)).

The S18a summary (Q-S18-0 (a) to Q-S18-6 (a)):
- Base: HEAD `67e3c9d` (S17b2; tree `c9afe324`, Q-S18-0 (a)).
- `server.json` (12 lines): MCP Registry schema `2025-12-11`
  (`server.schema.json`), name `io.github.MavenRain/pontoon-lang`,
  `repository` and `websiteUrl`, no `packages`, no `remotes` (Q-S18-1 (a),
  OI-2 CLOSED).
- `openapi.yaml` (1,997 lines): OpenAPI 3.1.0 as JSON text (valid YAML 1.2),
  all 13 `langc serve` routes of `docs/SERVE.md` (`GET /health`, `POST /mcp`,
  and 11 `POST /v1/tools/*`), governed x402 v2 402 tier schemas (`10000`,
  `50000`, `200000` genesis defaults; governed 1 to 20 cents), `files` array
  on `ToolResult`, `additionalProperties: false` and host-path refusal
  (`path`, `out`, `out_dir`), 0 `x-*` keys, no hardcoded `payTo` and no Base
  mainnet contract constant (Q-S18-2 (a), Q-S17-9 (a), OI-5).
- `llms.txt` (28 lines): v2.1 shape with 3 H2 sections and 14
  repository-relative links to finished files only, zero S0 drafts
  (Q-S18-5 (a)).
- `funding.json` (61 lines): schema `v1.1.1`, entity `MavenRain`, empty
  `email`, `github-sponsors` channel only, 5 official FLOSS tags
  (`cryptography`, `finance`, `programming`, `developer-tools`, `server`),
  zero crypto addresses (Q-S18-3 (a), OI-3 CLOSED).
- `.github/FUNDING.yml` (1 line): `github: [MavenRain]`. No `ai-donate.json`
  (Q-S18-4 (a), Q-S0-34 (a)).
- Offline schema cross-check (`W/s18/schema-check.py` against local schema
  copies): PASS on `server.json`, `funding.json`, `floss-project-tags.txt`,
  `openapi.yaml` (2025-09-15 and 2022-10-07 Draft 2020-12 schemas, JSON/YAML
  1.2 identity, 77 embedded schemas, 255 resolved `$ref` pointers, 0 `x-*`
  keys, OI-5 scan, 3 negative self-tests, and 26 live-shaped payload checks).
- Review correction: genesis tier amounts are schema examples, so every
  governed price from 1 to 20 cents remains valid. Schema validation accepts
  all 60 challenges emitted by the C payment code (20 prices for each tier).
- Zero edits to C sources, `Makefile`, `test/`, `domain/`, `skills/`,
  `docs/MCP.md`, or `docs/SERVE.md`.
- Split (Q-S18-6 (a)): S18b (`test/metatool.c` / `build/metatool`, `Makefile`
  wiring, `meta` gate rows, and mutants) follows below.

The S18b summary (Q-S18-6 (a), Q-S18b-s3-1 (a)):
- Base: HEAD `e5d6726` (S18a; tree `a94acf4e`, Q-S18b-s3-1 (a)).
- Ruling Q-S18b-s3-1 (a): tier `402` amounts in `openapi.yaml` use `examples`
  (count 1, equal to the genesis default) with no `const`; the base
  `PaymentRequirements.properties.amount` uses pattern
  `^([1-9]|1[0-9]|20)0000$` with no `enum` or `const`.
- `test/metatool.c` (`build/metatool`, C99, 0 Clang `-Wextra -Wswitch-enum
  -Werror` diagnostics, linked with `$(SERVE) src/jsonin.c src/front/base.c
  -lcurl` for runtime tables only; 0 `default:` arms, 0 `socket`/`curl_`
  calls, 0 `0x` 40-hex literals): offline verifier for `server.json`,
  `openapi.yaml`, `llms.txt`, `funding.json`, and `.github/FUNDING.yml`
  coupled to `src/serve/x402.c`, `src/serve/x402.h`, `src/serve/http.h`,
  and `src/mcp.h`.
- Modes and gate rows (`test/gate.sh`, 6 `meta` rows):
  - `build/metatool --unit`: `meta unit: 6 passed` (`text`, `patterns`,
    `oi5`, `ref`, `llms`, `fundyml`).
  - `build/metatool --check`: `meta server: 1 of 1`, `meta openapi: 13 of 13`,
    `meta llms: 1 of 1`, `meta funding: 1 of 1`.
  - `build/metatool --negative KIND`: `meta negatives: 5 of 5`
    (`bad-server`, `bad-openapi-price`, `bad-llms-link`,
    `bad-funding-channel`, `bad-oi5-address` mutating the built-in Base
    Sepolia USDC contract; each exits 1 with `FAIL: meta negative KIND: `
    on stderr and empty stdout).
- `Makefile`: `META_TOOL`, `build/metatool` rule, `build:` and `check:`
  prerequisites, `check-clang` syntax row, and `build/metatool --unit` and
  `build/metatool --check` in `check:`. `test/review.sh` g1 to g5 stay green.
- Mutants M01 to M18: 18 of 18 `make -B` rows KILLED against the extracted
  `test/gate.sh` S18b block (covering all 6 `meta` gate rows, Q-S18b-s3-1
  Tier 2 `"const": "50000"` regression, base amount `enum`, Tier 2 extra
  example, `src/serve/x402.c` runtime tier drift, `x-*` extension, dangling
  `$ref`, `additionalProperties`, host-path refusal, `llms.txt` S0 draft
  and route-count facts, `funding.json` plan amount and escaped OI-5
  address, `.github/FUNDING.yml` comment OI-5 address, and gate fail-closed
  row/exit checks).
- S18 is complete.

The S19 summary (Q-S19-0 to Q-S19-4 (a), Q-S19-2 (c)):
- Base: HEAD `d981f5d` (S18b; tree `655bc38e`, Q-S19-0 (a)). Zero edits under `src/`, `domain/`, `skills/`, or the S18 metadata files.
- `test/servetool.c`:
  - `--testnet SERVE LANGC PONTOOND T1.wasm PRICE_LOG COUNT_LOG`: reads `PONTOON_PAY_TO`, `PONTOON_FACILITATOR_URL`, `PONTOON_TESTNET_PAYMENT`; runs 21 preflight checks before the first request (presence, `x402_address_ok`, `x402_facilitator_url_ok`, fixed `base-sepolia` / `eip155:84532` network lock, governed offer price `<= 10000` atomic via `pontoond replay`, `X402_HEADER_MAX`, Base64 JSON + `x402_payment_check`, EIP-3009 authorization fields, signature length); runs 4 checks on `POST /v1/tools/list-base` (`unpaid 402`, `verify refusal`, `paid call`, `replay refusal`) with stop-on-first-failure, count-log check (`cents` `0, 0, 1, 0`), and redaction guard (`FAIL: serve testnet: redaction`).
  - `--testnet-selftest SERVE LANGC PONTOOND X402STUB T1.wasm FIXTURES COUNT_LOG`: runs the same code path against `build/x402stub`, plus stub stats (`3, 1, 1`), stop rule against a closed loopback port, 37 guard checks (including live `prices-amend.log` overcap and `prices-bad.log` refusal), and output redaction check.
  - 4 new `--negative` kinds (`testnet-mainnet`, `testnet-overcap`, `testnet-replay`, `testnet-leak`). Zero `default:` arms (`g5`), 40-hex literal count stays 1 (`g4`), 0 Clang `-Wextra -Wswitch-enum -Werror` diagnostics.
- `Makefile`: `.PHONY` fail-closed `check-testnet` target building `build/t1-testnet.wasm` and running `build/servetool --testnet`. Not in `make check`.
- `test/gate.sh`: 8 offline `serve testnet` rows (`serve testnet selftest: 4 of 4`, `serve testnet stub stats: 1 of 1`, `serve testnet count log: 1 of 1`, `serve testnet stop rule: 1 of 1`, `serve testnet guards: 37 of 37`, `serve testnet redaction: 1 of 1`, `serve testnet absent input: 1 of 1`, `serve testnet negatives: 4 of 4`).
- `docs/SERVE.md`, `AGENTS.md`, `README.md`: document `make check-testnet`, the 3 inputs, the 1 cent cap, direct libcurl HTTPS with no `Authorization` header, the payment value shape, redaction, and the withdrawn live run (Q-S19-2 (c): no live run is planned; no S19b; an operator can run it with the operator's own inputs).
- Mutants M01 to M14: 14 of 14 `make -B` rows KILLED against the extracted `test/gate.sh` S19 block and fail-closed `make check-testnet` check, 0 bad restores (sha256 verified), covering governed and authorization spend caps, network lock, every input check class (`pay_to`, facilitator URL, `X402_HEADER_MAX`, `x402_payment_check`, `validBefore`, signature length), redaction (payment value printed and guard disabled), self-test pass path, `testnet-replay`, and fail-closed `check-testnet`.
- S19 is complete (0 live network requests; live run withdrawn under Q-S19-2 (c)).

The S20 summary (Q-S0-39 (a), Q-S20-0 to Q-S20-4 (a)):
- Base: HEAD `a65040f` (S19; tree `bd75848d`, Q-S20-0 (a)). Zero edits under `src/`, `domain/`, `test/eval/`, `test/gate.sh`, `skills/`, or the S18 metadata files.
- Corpus and baselines (`Q-S20-1 (a)`): `test/eval/pool.lang` (4,335 B, 1,084 est, 18 rows) and `test/eval/liq.lang` (2,507 B, 627 est, 24 rows), unchanged, kit mode (`domain/domain.lang` is the pinned standard library). Python baselines `test/baseline/pool.py` (303 lines, 7,671 B, 1,918 est, 1.77x) and `test/baseline/liq.py` (274 lines, 7,056 B, 1,764 est, 2.81x), stdlib only, `python3 -I`. Rust baseline crate `test/baseline/rust/` (`pontoon-baseline`, edition 2021, 0 dependencies, `Cargo.lock`, `.gitignore` line `test/baseline/rust/target/`): `src/bin/pool.rs` (359 lines, 9,228 B, 2,307 est, 2.13x) and `src/bin/liq.rs` (310 lines, 8,375 B, 2,094 est, 3.34x), passing user Rust hooks with 0 warnings. Sum estimates: Python 3,682 over 1,711 (2.15x), Rust 4,401 over 1,711 (2.57x).
- `test/tokcount.c`: C99 `build/tokcount` (`--check`, `--estimate`, `--model`, `--request`, `--table`), compact FIPS 180-4 SHA-256 with `"abc"` self-check, zero `default:` arms, zero socket/curl names, 1 `check-clang` line with 0 warnings.
- `Makefile` and `docs/TOKEN-BASELINE.md`: 2 offline `make check` rows (`token report hashes: 6 of 6`, `token estimate: passed`); fail-closed `make check-baseline` (`token outputs: 4 of 4`, outside `make check`); fail-closed `make tokens` (`GET /v1/models?limit=1000`, `POST /v1/messages/count_tokens`, not run in S20, 0 network requests, recorded as OI-40).
- `test/review.sh`: offline fake-producer recipe case for `check-baseline` (0 Python, Rust, or network), bad-hash `--check` row (`5 of 6`), zero `default:` arm check on `test/tokcount.c`, and offline `make -n tokens` check for the `ANTHROPIC_API_KEY` fail-closed guard.
- Mutants M01 to M10: 10 of 10 official `make -B` mutants KILLED (`bad_restore=0`, sha256 verified), covering Python and Rust producer output drift (`make check-baseline`), `.lang` byte drift (`tokcount --check`), estimate block drift (`token estimate`), broken `--check` hash compare (`test/review.sh`), broken SHA-256 `"abc"` self-check (`tokcount --check`), broken `ceil(bytes / 4)` rounding (`token estimate`), added `default:` arm (`test/review.sh`), removed `ANTHROPIC_API_KEY` guard (`test/review.sh`, offline with 0 network requests), and weakened `check-baseline` comparator (`test/review.sh`).
- Single commit under Q-S20-4 (a) (staged diff well below the 2,900-line cap).
- S20 is complete (0 network requests; API route recorded as OI-40). S21 (README and AGENTS final, the demo, candidate milestones, the R2 gate row) is NEXT.

The S21 summary (Q-S21-0 to Q-S21-11 (a)):
- Base: HEAD `ceae65d` (S20; tree `0bae6144`, Q-S21-0). Zero edits under `src/`, `domain/`, `skills/`, or `design/`.
- R2 minimality and role map (`Q-S21-1 (a)` to `Q-S21-5 (a)`): added `examples/govlog.lang` (guest mode, naming `Statement`, `Ballot` and `Log`), `examples/wide-kit.lang` (kit mode, listed in `examples/kit.txt`, exercising `wideMul`/`wideOf`/`wideAdd`/`wideLe`/`wideEq`/`wideNarrow`), `docs/R2-MINIMALITY.md` (Table A 32 base names in `src/front/plantab.c` order, row 20 `Batch` waived under `OI-41`; Table B 13 design section 2 roles), and C99 `test/mintool.c` (`build/mintool`, linking `src/front/plantab.c` read-only, 0 `default:` arms, 0 Clang warnings; `--unit` 7 passed in `make check`, `--check` `r2 minimality: 31 of 32 (1 waived: OI-41); roles: 13 of 13` in `test/gate.sh`, 5 `--negative` kinds in `test/review.sh`).
- Offline demo (`Q-S21-6 (a)`): added `test/pontoond/demo.log` (12 entries covering two domains/pools, two settled cross-pool moves, an unquoted floor-miss refund at deadline, a 2-of-3 amendment raising pool fees from 30 to 50 bps and `t` from 2 to 3, and a post-amendment move under the raised fee), `test/pontoond/demo-reused.log` (`reject reused`), expected rows in `test/pontoond/expect.txt` and `test/pontoond/json/demo.json`, offline `make demo` (outside `make check`), and `docs/DEMO.md` (disclosing `OI-41` and `OI-42`).
- Candidate milestones, final README/AGENTS, metadata and review (`Q-S21-7 (a)` to `Q-S21-9 (a)`): added `docs/MILESTONES.md` (exact line 3, 5 candidates M1 to M5), finalized `README.md` (removed `(DRAFT)`, added "What an agent gets" in ROI terms with offline `ceil(bytes / 4)` ratios 2.15x Python / 2.57x Rust, Demo and Funding sections, fixed sealed reserves and `Q-S1-9 (a)` asset-side reading, split status line, closed `OI-19`), finalized `AGENTS.md` (removed `(DRAFT)`), linked `AGENTS.md` in `llms.txt`, dropped `"AGENTS.md"` from `LLMS_DRAFTS` and flipped the self-check in `test/metatool.c`, and added the rampart-shape doc/demo/mintool block to `test/review.sh`.
- Mutants M01 to M10: 10 of 10 official `make -B` mutants KILLED (`bad_restore=0`, sha256 verified).
- S21 is complete (single commit under Q-S21-11 (a); 0 network requests). S22 (Close) is NEXT.

The S22 summary (Q-S22-0 to Q-S22-6 (a)):
- Base: HEAD `b440f5b` (S21; tree `8b0bd0bb`, Q-S22-0). Records-only close (Q-S22-1 (a)): edits to `docs/PLAN.md`, `README.md` and `AGENTS.md` only; the other 619 of 622 tracked files stay byte-equal to `b440f5b`; `SPEC.md`, `docs/STATUS.md` and `docs/VALIDATION.md` stay untouched S0 drafts.
- Verification (Q-S22-2 (a)): the S21 close gate (`rc 0`, 3,417 s, 0 failures) and the 10 of 10 S21 `make -B` mutants are reused; the targeted S22 offline close verifier passed (section 10). 0 recompilation, 0 network requests.
- Open items (Q-S22-3 (a)): all 42 section 13 items stay as documented limits of the closed plan (close tally at the end of section 13); candidate follow-up milestones M1 to M5 are in `docs/MILESTONES.md`. Versions stay frozen (Q-S22-4 (a)).
- Commit (Q-S22-6 (a)): one commit under the 2,900-line cap, staged by explicit paths only.
- Close (Q-S22-5 (a)): the plan is closed. No repository plan work remains. The public flip of the repo, each deploy of `langc serve`, the TLS proxies, each registry submission, the payTo wallet, the facilitator account and any AgentFund campaign are USER steps (table 1.1 rows of 2026-11-06 and the USER steps at the end of section 9).

## 13. Open items

- OI-1 CLOSED (S17a1, Q-S17-3 (a), Q-S17-9 (a)). Checked against the x402
  v2 specification (`W/s17/u1-oi1-check.md`: 54 PASS, 2 DIFF, 4 ABSENT).
  Base Sepolia USDC constants are in the tree; Base mainnet requires
  `--asset` and `--asset-name` at start; `extra.assetTransferMethod`
  other than `eip3009` is refused.
- OI-2 CLOSED (S18a, Q-S18-1 (a)). Pinned to the `2025-12-11` MCP Registry
  schema (`server.schema.json`, verified offline against the local schema
  copy); `server.json` has `repository` and `websiteUrl`, no `packages` and
  no `remotes`.
- OI-3 CLOSED (S18a, Q-S18-3 (a)). Pinned to the `v1.1.1` `funding.json`
  schema (verified offline against the local schema copy and official
  `floss-project-tags.txt`); `funding.json` has the `github-sponsors`
  channel only and zero crypto addresses.
- OI-4 CLOSED (S3). The kit row "a trap is equal to a trap" is gone. By
  Q-S0-42 (a), a trap line on either side of the differential is a failure.
- OI-5 The facilitator URL and the payTo address are USER inputs. No default
  address in the repo. S18a: the 5 metadata files hold zero hardcoded `payTo`
  values, zero wallet addresses, and no Base mainnet asset constant
  (`openapi.yaml` names only the built-in Base Sepolia test USDC address of
  `src/serve/x402.c`). S18b: `build/metatool` enforces OI-5 across all 5
  metadata files (including JSON-escaped strings and YAML comments) and
  tests it with `--negative bad-oi5-address`. S19: `make check-testnet` reads
  `PONTOON_PAY_TO`, `PONTOON_FACILITATOR_URL`, and `PONTOON_TESTNET_PAYMENT`
  from the environment at run time; the repository has no default and stores
  zero secrets.
- OI-6 Committee key generation (DKG), with the TFHE keys of Q-S0-23 (a):
  EXTERNAL or a USER step.
- OI-7 The share of each member of a batch: a pro-rata split multiplies two
  sealed values. Check the T3 depth bound, or use a witness with a T2 proof.
- OI-8 A public foreign ledger shows each deposit amount. Fixed denominations
  would hide more, as in bridge-lang. A question for S7. The asset reserve is
  the custody balance on the foreign ledger, so a public ledger shows it
  whatever the log seals (Q-S1-9 (a)).
  Q-S7-4 (a): CLOSED for v1. v1 has no fixed denominations, so a public
  foreign ledger shows each deposit amount.
- OI-9 A `Quoted` move has no timeout, because a swap has no exact inverse.
  If the foreign side cannot pay, the debt stays open. The way out is
  EXTERNAL in v1. A question for S7.
  Q-S7-4 (a): CLOSED for v1. A `Quoted` move has no timeout and stays a
  debt. `release` of a `Quoted` move has no deadline, and `refund` takes
  only an `Attested` move. The way out stays EXTERNAL.
- OI-10 The last share cannot leave a pool (`reject last_share`). A closing
  step for a pool is a question for S6.
  Q-S6-4 (b): a pool close is an S8 amendment. It removes the pool from the
  set and pays out the residue. OI-10 moves to S8 (section 12).
  CLOSED in S8 (Q-S8-4 (c), Q-S8-5 (a)): `removeLiq` gives `reject
  lastShare` when the burn takes the last share (law `lawP6b`), and a close
  needs the committee key to hold all the shares of the pool.
- OI-11 `doc-check.pl` was not run at S0 (gavel, ratify and barter S0
  precedent).
- OI-12 The genesis pools: the first reserves and the first credit amounts
  come from a genesis entry. Its shape is a question for S8. From S14b the
  genesis credit amounts are sealed (Q-S1-9 (a)).
  CLOSED in S8 (Q-S8-3 (a)): a `Genesis` record starts `govReplay`. It is
  not a log entry.
- OI-13 A quote needs a witness that the language cannot compute (no
  division). `pontoond` or a quoter computes it, and the checker's tests
  judge it. Which one does so before S14b is a question for S11. From S14b
  the joint quote of T4 computes it (Q-S1-7 (a)).
  CLOSED for pre-S14b in S11 (Q-S11-3 (a)): an external or caller quoter
  supplies quote witnesses; `pontoond` stays a pure verifier and replayer
  with zero duplicated AMM math in C.
- OI-14 The T3 depth bound has no number. S14 measures the depth of the swap
  tests, and the USER sets the bound (Q-S1-6 (a)).
  CLOSED in S14 (Q-S14-1 (a), 2026-12-03): `T3_DEPTH_BOUND = 40`. Measured
  Radix-4 `MESSAGE_2_CARRY_2` (5:2 Dadda + Sklansky) depths: `swap` 33 (13583
  PBS), `swap-floor` 34 (13647 PBS); clear `PoolRule` 31-32 (10191-10255 PBS);
  Ripple add 79-82; Boolean gate-bootstrapping 36-37 AND-depth / 77-78
  boot-depth (84k-109k 2-input gates). Bound 40 leaves +6 headroom for S14b.
- OI-15 Run time. Q-S0-14 (b), Q-S0-25 (b) and Q-S0-27 (a) together put TFHE
  evaluation in guest code on the C99 interpreter. There is no measured time.
  S14 measures one swap, and the USER sees that time before S14b.
  S14 data (OI-15 stays OPEN pending a USER ruling before S14b): 100-PBS
  probes on Apple M2 Pro (arm64, load 4.7) measure `33.794 ms/PBS` native
  `cc -O2 -ffp-contract=off -fno-builtin-sin -fno-builtin-cos` (RSS 174 MiB,
  117 MiB without duplicate BSK) and `266.003 ms/PBS` native `tcc`. Charter
  O4 measured `74.5 - 91.8 ms/PBS` (budget `138 ms`) under Wasm `node` JIT.
  `pontoond` has 37 integer-only opcodes (`src/wasmop.h`, zero `f64`, zero
  data section) so f64-FFT Wasm PBS cannot run on `pontoond` today; scaling
  ~0.9-1.0B Wasm steps/PBS by `pontoond`'s measured 100M steps/s interpreter
  rate gives ~9-10 s/PBS. Sequential 1-swap estimates (10191-13647 PBS):
  5.7-7.7 min native `cc -O2` (1 core; ~45-60 s on 8 cores), 45-61 min native
  `tcc`, 13-21 min Wasm `node` JIT, ~25-38 h `pontoond` interpreter (est.).
  CLOSED in S14b (Q-S14b-1 (a), 2026-12-05): a standalone native C99 member
  worker (`build/t3tool` family, never linked into `pontoond` or `langc`) runs
  T3 PBS evaluation at the measured native `cc -O2` rate (`33.794 ms/PBS`,
  ~45-60 s on 8 cores per sealed swap); the Wasm module checks each decryption
  share and committee certificate (Q-S1-1 (a)), replay checks certificates only
  (Q-S1-10 (a)), law C4 stays ASSUMED, `pontoond` stays zero-crypto and
  integer-only, and section 8.2 T1 drops in-module T3 evaluation (wired in
  S14b2).
- OI-16 `Shares` and `Liquidity` under sealed reserves: the mint and burn
  tests read `x`, `y` and `S`, and a provider must learn `s`. How a provider
  supplies the credit side is open too. A question for S6 and S14b.
  Q-S6-3 (b): CLOSED for v1. v1 has no provider liquidity, so there is no
  mint or burn under sealed reserves. The sealed reserves stay with S14b.
  Q-S8-4 (c): S8 adds the provider shares with open reserves. The mint and
  burn under sealed reserves, and the credit side of a provider, stay open
  for S14b. Stays OPEN after S14b (S14b seals `swap` and `quote` only; mint
  and burn stay on open reserves).
- OI-17 Sealed move state. By Q-S1-8 (a), `Attested` or `Quoted` is a sealed
  bit until the settlement, so a refund deadline must come after it. A
  question for S7 and S14b.
  CLOSED in S14b (Q-S14b-2 (a), 2026-12-06): `domain/domain.lang` defines
  `SealMove` with `slmQuoted : Sealed Amount`, `slmOut : Sealed Amount`,
  `slmDue : Height`, `slmAt : Height`, and proof field `slmDueOk : Path (Sum
  Unit Unit) (slmDueTest slmDue slmAt) (inr unit)` enforcing `slmAt < slmDue`
  at the type level (`sealEnter` rejects `due <= at` with `stale`,
  `sealDueNoRefund` proves `refund` at `slmAt` returns `reject MoveEnd
  notDue`, and `sealSettle` opens one outcome bit plus accepted release amount
  only after `mpcCert`, preserving B5 and keeping `Reason` and `slpCredit`
  sealed).
- OI-18 The masked threshold decryption of Q-S1-7 (a) needs a law and a place
  in the prelude. A question for S15.
  PINNED and DEFERRED to S14b (Q-S15-2 (a), 2026-12-04): `maskDec` maps a
  sealed `Amount` ciphertext and fresh committee mask `r` (from `Seed` /
  `sdExpand`, law M3) to a public masked opening `m = x XOR r` (or `(x + r) mod
  2^64`) plus party shares of `r`. Correctness is governed by law C1 (`open`
  homomorphism: `unmask (maskDec c r) == open c`, checked by differential test
  at the T3/T4 boundary), privacy by law C3 (external indistinguishability of
  `m` under fresh `r`), and partial-decryption share validity by laws Z1 and C4
  (each member's masked partial decryption carries a T2 `share` proof); zero
  new law buckets are added (buckets stay 16/5/2/3 = 26). Prelude placement:
  add `maskDec` and `law def maskDecOk` in the crypto prelude of
  `domain/domain.lang` immediately after `mpcCert` (beside `Seed`/`sdExpand`
  and the upgraded `shStubT`) in S14b, keeping `domain/domain.lang`, `t1.wasm`,
  and all 24 T5 JSON goldens untouched in S15.
  CLOSED in S14b (Q-S14b-2 (a), 2026-12-06): added `amAddMod`, `amSubMod`,
  `Masked`, `maskDec`, `unmask`, and `law def maskDecOk` immediately after
  `mpcCert` in `domain/domain.lang` (`domain_law_defs` 68 -> 69 in 9 T5 JSON
  goldens, buckets stay 16/5/2/3 = 26, `t1.wasm` and `wrk.wasm` byte-identical,
  guest unsealing refused with `REFUSE_OPEN`), exported as the separate T3
  circuit `mask` (depth 7, 144 PBS, 432 nodes, pinning `maskDec` and `unmask`),
  and verified by `build/t3tool` C1 differential on real 128-bit TFHE
  ciphertexts and (n=5, t=2) Shamir LWE shares.
- OI-19 CLOSED (S21, Q-S21-8 (a), Q-S21-9 (a), 2026-12-09). Checked final
  `README.md` and `AGENTS.md` against `Q-S0-14 (b)`, `Q-S0-25 (b)` and
  `Q-S1-1` to `Q-S1-10`: removed `(DRAFT)`, stated sealed reserves (`Sealed
  Amount`), the asset-side opening rule of `Q-S1-9 (a)` (credit reserves,
  credit legs, quotes, prices and genesis credits stay sealed), the guest
  crypto prelude over `Word`, zero crypto/imports in `pontoond`, and
  member-evaluated T3 PBS (`build/sealworker`, law C4 ASSUMED).
- OI-20 The T2 prover over sealed values. Q-S0-15 (a) makes swap validity a T2
  relation. From S14b its witnesses are sealed, so the party that can prove
  it is open. DEFERRED to S14b in S13 (Q-S13-3 (a)): S13 exports T2 relations
  over clear witnesses only.
- OI-21 Kernel test names. The orbit-lang test signature has `Outcome` and
  `amend`, and the design has both names (design sec 3, S8). S5 and S8 settle
  them when they add those names (Q-S2-4 (a)).
  Q-S5-4 (a): S7, not S5, adds `Outcome` and settles that name.
  CLOSED in S7 (Q-S7-3 (a)). `Outcome` is a core name and clashes, so the
  domain names the result of a move `MoveEnd` (`released`, `refunded`).
  S8 (default D1): `amend` is a kernel prelude def, so the domain step is
  `govAmend`. The kernel test slots `Outcome` and `amend` stay as test data.
- OI-22 A guest `refl` proof over a domain word (Q-S5-7 (a)). The core of
  `refl` holds the normal form of its ends. A guest `refl` proof whose ends
  unfold a domain word (for example `amLe a b`) reads an S5 field, so it gets
  `REFUSE_DIV`. The S6 laws P1 to P6 decide it.
  CLOSED in S6 (Q-S6-1 (a)). The read rule stays. P1, P3, P5 and P6 are
  domain `law def`s, and a guest uses them by application. The reach of the
  rule: the checker refuses a guest `refl` over a domain word when the
  normal form of its ends keeps a read of an open `Amount`, `Shares` or
  `Height`. Row `test/check/pool-refl.lang` (`REFUSE_DIV`): `refl` at `Path
  (Verdict Pool) (swap r P S) (swap r P S)` with an open `PoolRule` r, a
  closed pool P and a closed swap S. Test 1 compares x + dx with the cap of
  r, so the normal form keeps a stuck read of an open `Amount`. A closed
  `refl` evaluates the domain words, and the check gives ok: `capRefusal`
  in `examples/pool.lang` is the same swap with the closed rule `prMake bps
  bps`. It computes to `some (reject Pool overCap)`, and its normal form
  has no read. This is not a leak: a guest gets only the value that the
  domain words compute. A guest cannot name `Nat` (`REFUSE_KIT`), so a
  guest row cannot use `Path Nat ...`.
- OI-23 A branch on `Sum Unit Unit` in Wasm (Q-S5-8 (a)). The Wasm host does
  not lower an elim on a run-time `Sum Unit Unit` (`REFUSE_LOWER`); a closed
  elim folds. S5 put the compare entries in the eval-only kit file
  `test/eval/base.lang`. S6 lowers a branch on `Sum Unit Unit` before a pool
  program needs Wasm.
  CLOSED in S6. `src/front/lower.c` lowers an elim at `Sum` (`sum_elim`):
  a switch on the tag word of the scrutinee (0 is `inl`, 1 is `inr`), and
  each case gets the payload, as `either` does. A run-time `Sum` is a heap
  block (a tag and a payload), so the flag of `flagSum` lowers to an `if`
  that makes the tag block, and the elim switches on the tag. An elim at
  `Unit` or at a domain family still gives `REFUSE_LOWER`. The 4 compare
  entries (`amCheck`, `amMulFull`, `tkSame`, `nfSame`) moved to the end of
  `test/ir/base.lang`, their eval rows name `test/ir/base`, and
  `test/eval/base.lang` is deleted. The S6 kit eval file is
  `test/eval/pool.lang` (section 4).
- OI-24 Provider liquidity and law P4 (Q-S6-3 (b)). v1 has no mint or
  burn: there is no `addLiq`, `removeLiq` or `Liquidity`, and `Pool` has no
  shares field. P4 keeps its row in section 6: the law comes with the slice
  that adds provider shares. Which slice does that is a question for S8.
  CLOSED in S8 (Q-S8-4 (c)): `addLiq`, `removeLiq`, `Liquidity` and
  `plShares`, with the laws `lawP4m` and `lawP4b` (section 6).
- OI-25 The S7 stand-ins (Q-S7-1 (a)). The bridge steps take `BridgeRule`
  (the finality depth and the delay) and `NfSet` (the used nullifiers), and
  `quote` gives `Legs` (the log entry of a quote). S8 moves them into
  `Params`, `State` and the log, and the replay adds the nullifier of each
  accepted attestation (`nfWith`). Until S8, law B4 holds for the set that
  the caller gives.
  CLOSED in S8: `BridgeRule` is a read of `Params`, `ssNf` of `GovState`
  holds the used nullifiers (`govB4`), and the log entry is `Entry`.
- OI-26 The design sec 3 change of S7 (Q-S7-2 (a), Q-S7-3 (a)).
  `Attestation` holds the user intent (`atDstDomain`, `atDstToken`,
  `atFloor`), `Quote` holds only the two `Swap` legs, and sec 3 has the new
  row `MoveEnd`. `design/pool-bridge-design.md` stays verbatim. The slices
  that read a quote or a move (the S8 log, the S11 replay, S14b and the S15
  joint quote) use the sec 3 shape.
- OI-27 The signature stand-in (Q-S8-1 (a)). `ctCheck` counts t distinct
  committee keys on the statement, but its per-signature test `sgOk` is a
  stand-in. CLOSED in S8b2: `sgOk` is `schnorrCheck` (Q-S8b-2 (a)),
  over the records `Key` and `Sig` (Q-S8b-3 (a)). G4 stays ASSUMED
  (signature unforgeability).
- OI-28 Nullifier 0 in the attest tree (Q-S8c2b-2 (b)). The DL test
  `atT2` accepts n = 0 when 0 is not in the set, but the indexed tree
  rejects it, because 0 is the sentinel leaf. The S8c2b vectors use
  n > 0. CLOSED in S13 (Q-S13-3 (a)): nullifiers are nonzero as a stated
  precondition (section 4 and `BridgeRule` comment); `test/eval/t2-oi.lang`
  fixes `t2Old0` (`atT2` on 0: `inr unit`) and `t2Nf0` (`atT2x` on 0:
  `inl unit`) with no circuit or `t1.wasm` change.
- OI-29 The capacity of `nfRoot4` (Q-S8c2b-2 (b)). The tree has depth 4,
  thus it holds 15 nullifiers and the sentinel. NARROWED in S13
  (Q-S13-3 (a)): the 15-nullifier capacity cap is stated in section 4 and on
  `BridgeRule`, and `test/eval/t2-cap16.lang` fixes what `nfRoot4` produces
  for 16 values (`t2Cap16` matches the 16-value root `inr unit`, `t2Cap17`
  gives the same root `inr unit` showing slot 16 and above are truncated, and
  `t2Cap15` differs `inl unit` because slot 15 changes from `(15, 0)` to
  `(15, 16)`). Stays open for a deeper tree.
- OI-30 No law links `atT2` and `atT2x` (Q-S8c2b-2 (b)). NARROWED in S13
  (Q-S13-3 (a)): `test/eval/t2-oi.lang` adds 11 `atT2`/`atT2x` agreement rows
  on `{3, 7, 12}` covering below (1), equal (3 at both adjacent slots, 12),
  between (5) and above (15), alongside 7 and 9 in `test/crypto/t2.lang`.
  Stays open for a proof.
- OI-31 The evaluator arena (the later slice F5, not S8c2b). The
  evaluator can fill the 2 GiB arena (in about 4 s) when an `hsMsg`
  result that the same run evaluates goes into another `hsMsg`. The
  result depends on the values. A link with literal `Word` args
  computes (rc 0, 3 s). The probable cause is unshared thunks in an
  evaluated `hsMsg` result (not proved). Thus the S8c2b digest rows are
  link rows (route (a)). F5 fixes the evaluator and adds back the
  full-chain rows of `dgElig`, `dgShare` and `dgAttest`.
- OI-32 The S8c2b mutant q6 (USER, 2026-11-12). q6 flips the order in
  `nfIns` (`natLe n h` to `natLe h n`). Each row then stops with OOM
  (the arena limit) at `t2ElRootRow`. Thus the arena limit kills q6, not
  a value row. Find why a flipped `nfIns` order makes `t2ElRootRow` fill
  the arena, and add a value row that kills q6. Do it with OI-31.
- OI-33 CLOSED (S15c, Q-S1-4 (a), Q-S15c-1 (a), Q-S15c-2 (a), 2026-12-05).
  In `pontoond member` mode (`src/pontoond/member.c`), `pontoond` always reads
  32 bytes from OS `getentropy`, converts them to 8 `Word` inputs (`seed 0..7`),
  and allows them only as `call` inputs (which WRK plans pass only into
  `seedWordsW`, `sdExpand` stream tag 1 inside `domain/wrk.lang`). `pontoond`
  never expands, hashes or prints the seed, wipes the seed and VM/Wasm state
  before exit, and `test/review.sh` bans all other randomness sources in
  `src/pontoond`. Non-repeat is verified via `--trace` in `test/gate.sh`.
- OI-34 CLOSED (S9, Q-S9-2 (a)). `REFUSE_WORD` for `Seed` and
  `sdExpand` (Q-S8d-4 (a)): in guest mode a program that names `Seed`,
  `seed8`, `sd0` to `sd7` or `sdExpand` gets `REFUSE_WORD`, as for
  `Word` (section 4). `test/check/expect.txt` has 5 rows for these
  names.
- OI-35 A field sampler (Q-S8d-2 (a)). `sdExpand` gives Words only. No
  def makes a uniform `Fe` from the stream. Add it in the slice that
  needs it.
- OI-36 CLOSED (S15b, Q-S15b-3 (a), 2026-12-04). Dual mode: `mpcCert` stays
  unchanged as the t-of-n threshold certificate (keeping `t1.wasm` frozen,
  holding under `< t` corrupt as in Q-S1-10 (a)), and `mpcCertAll` in
  `domain/domain.lang` + `mpcCertAllW` in `domain/wrk.lang` enforces n-of-n
  distinct-member unanimity (`n >= tMin`) and canonical `feLt o (modM frMod)`
  on `mpcMsg r o`, closing the law M1 dishonest-majority certificate gap for
  committee WRK runs (10 real Schnorr accept/reject rows in `test/gate.sh`).
- OI-37 OPEN (S14b2, Q-S14b2-2 (a), 2026-12-06). A public proof of a correct
  partial decryption. `sealShareW` keeps the `shStubT` relation, and
  `sealPolyW` checks only that the spare partials agree with the opened
  partials (n = 5: 3 opened, 2 spare). With n = 3 there is no spare partial,
  and a bad partial shows only when `sealCombineW` decodes a value of 16 or
  more. The upgrade of the T2 `share` Noir circuit (Q-S1-1 (a)) is for a later
  slice. Law C4 stays ASSUMED until then (section 1.22).
- OI-38 OPEN (S16a, Q-S16-1 (a), 2026-12-07). MCP protocol revision
  `2026-07-28`. `langc mcp` pins `2025-11-25` (`MCP_PROTOCOL_VERSION` in
  `src/mcp.h`). Update or negotiate `2026-07-28` when its spec text is
  supplied.
- OI-39 OPEN (S16b, Q-S16-5 (a), 2026-12-07). The last byte of an example
  file has no negative row. A `build/skilltool` that does not compare the
  last newline of the program file passes the skill rows (mutant M7). A
  fixture whose program block and file differ in the last byte only
  closes it.
- OI-40 OPEN (S20, Q-S0-39 (a), Q-S20-2 (a), 2026-12-09). Live Anthropic
  `count_tokens` API run for `docs/TOKEN-BASELINE.md`. `make tokens` is
  wired (`GET /v1/models?limit=1000`, newest `created_at`;
  `POST /v1/messages/count_tokens` per file plus 1-byte frame `x`) and
  fails closed without `ANTHROPIC_API_KEY`. It was not run in S20 because no
  API Console key is available; `docs/TOKEN-BASELINE.md` holds the offline
  `ceil(bytes / 4)` estimate until an operator runs `make tokens` with an
  API key and updates the table (and removes the 2 estimate-compare lines in
  `Makefile` `check:`).
- OI-41 CLOSED (S23, Q-S23-1 (a) to Q-S23-9 (a), 2026-12-11). The `Batch`
  carrier. S23 added `bMin = 2`, `Params.pmBatch` and `pmBatchFloor` (checked
  for `REFUSE_FLOOR` in `src/front/check.c`), `Amendment.adBatch` (checked in
  `govAmend`), `family SealMoves`, `family Batch`, `family BatchOutcome`,
  `family BatchOutcomes`, `family BatchSettle`, and `batchSettle` replacing
  single-move `sealSettle` in `domain/domain.lang` (with batch laws L1 to L5,
  keeping `domain_law_defs = 69`), added `examples/batch.lang`,
  `test/eval/batch.lang`, and `test/check/floor-batch.lang`, and removed the
  row 20 waiver in `docs/R2-MINIMALITY.md` and `test/mintool.c`
  (`r2 minimality: 32 of 32 (0 waived)`, 13 of 13 roles). S24 closed the
  public pairing and replay items below.
- OI-42 OPEN (S21, Q-S21-6 (a), 2026-12-09). T1 checks signatures for
  amendments and batches. Individual plaintext `attest` and `release`
  entries still have no committee certificate. The fourth deposit in
  `test/pontoond/demo.log` uses the higher fee. The report shows
  `governance.next.threshold = 3` but the move has no signature check.
- OI-43 CLOSED (S24, Q-S24-1 to Q-S24-3). The batch opens a separate
  `slmTo` for each acceptance. A release that reuses any deposit's
  `atTo` gives `badWitness`. Each outcome carries only the nullifier,
  source amount and bit. The guest sorts releases by recipient encoding
  and amount, including duplicates. The certificate binds both lists.
  `batchFinishBag` proves multiset preservation for every commuting
  fold. `batchSettlePublic` proves freshness and order for every
  accepted batch. `batchOutcomePrivacy` and `dgBatchPrivate` state what
  the two projections omit. `rlSortSwap` and `rlSortPrefix` cover adjacent
  exchanges with the key comparisons checked by paths. The guest tests
  swap two distinct payouts under the same certificate. Public amounts,
  floors, timing or a single acceptance can still identify a transfer.
- OI-44 CLOSED (S24, Q-S24-4 to Q-S24-6). T1 verifies a public batch
  against pending deposits, the active committee and the governed
  minimum. `batchReplayT1` checks both sums and returns the resulting
  asset balances. `pontoond` keeps refused moves pending and retains
  every nullifier. The raw governance exports carry the batch sizes.
  The text format and the limit of 16 rows per batch list are in
  `docs/host/README.md`.

Close tally (S22, Q-S22-3 (a), 2026-12-10): 42 items in total. 24 are
CLOSED. 7 are OPEN: OI-16, OI-37, OI-38, OI-39, OI-40, OI-41 and OI-42. 11
are standing, narrowed or deferred: OI-5, OI-6, OI-7, OI-11, OI-20, OI-26,
OI-29, OI-30, OI-31, OI-32 and OI-35. All 42 items stay as documented limits
of the closed plan. `docs/MILESTONES.md` gives candidate follow-up milestones
M1 to M5.

S23 closed OI-41 and added OI-43 and OI-44. S24 closed both new items.

S24 tally. Of 44 items, 27 are CLOSED. The 6 OPEN items are OI-16, OI-37,
OI-38, OI-39, OI-40 and OI-42. The 11 standing, narrowed or deferred
items are OI-5, OI-6, OI-7, OI-11, OI-20, OI-26, OI-29, OI-30, OI-31,
OI-32 and OI-35.
