# pontoon-lang plan

pontoon-lang is a Cubical TT language for one job: an off-chain liquidity
bridge with AMM pools, under an off-chain threshold authority that amends
itself. A t-of-n committee certifies each log entry. Deposits enter as
attestations from foreign ledgers. A move crosses two pools in one entry
and leaves as a certified release. Amounts stay sealed, and only the net
flow of a batch opens. A t-of-n amendment changes the parameters, and the
rule in force judges the new rule. The checker proves the law facts. A host
replays the log and checks the certificates. No program can have a runtime
error.

The design is `design/DESIGN.md`: the role map, the base types, the
operations, the governance layer, the laws, the four C programs and the
request, verbatim. The pool and bridge design is
`design/pool-bridge-design.md`. This file gives the readings of the
request, the route, the slices and the open questions. "design sec N" is
section N of `design/DESIGN.md`. A reading that is not ruled stays a
recommendation.

Status: S0 (seed): the tcc-wasm kit and this plan. Next: S1 (the USER rules
section 1.2).

## 1. Rulings and questions

### 1.1 Rulings

| Date | Ruling | Source |
|---|---|---|
| 2026-11-06 | Name: pontoon-lang. Repo MavenRain/pontoon-lang, private at creation. The USER makes it public. Not chosen: sluice-lang, ferry-lang. | USER, S0 |
| 2026-11-06 | T1 (primary): a Wasm module and a TinyCC C host `pontoond`, from the lang-template `hosts/tcc-wasm` kit (HEAD 5265a2a). Pool math, bridge moves, the amendment rule and log replay compile to one Wasm module. The ZK, FHE and MPC crypto is behind a fixed import ABI. Differential tests under node and wasmtime. | USER, S0 |
| 2026-11-06 | Extra targets (later slices): T2 ZK relation export (swap validity, the pool invariant, bridge move correctness, ballot eligibility); T3 FHE circuit (encrypted swap amounts, the slippage floor check, the amendment tally; TFHE, static depth bound, CKKS refused); T4 MPC circuit (Bristol Fashion, the joint quote computation and the threshold amendment tally); T5 JSON report (pool facts, governance facts, law counts, per-height verdicts). | USER, S0 |
| 2026-11-06 | Not chosen for T1: native C through TinyCC (a new host kit), a JS module (tcc-js), a ZK circuit as the primary target. | USER, S0 |
| 2026-11-06 | Bridge endpoints: attested foreign ledgers. Each side is a ledger that the language does not run. Deposits and withdrawals enter as t-of-n certified attestations through the C host. No on-chain code is generated. Domain and Attestation are base types. Custody trust rests on the committee. Not chosen: two governed ledgers only, attested + EVM settlement. | USER, S0 |
| 2026-11-06 | x402 route: `langc serve`, an HTTP server in C that tcc builds. It links libcurl for the facilitator verify and settle calls and runs behind a TLS proxy. Same tools as `langc mcp`, plus MCP streamable HTTP at `/mcp`. The repo ships `server.json`, `openapi.yaml`, `llms.txt` and `funding.json`. Stated as the default in the question; the USER did not change it. | USER, S0 |
| 2026-11-06 | Host: TinyCC. `langc`, `langc mcp`, `langc serve` and `pontoond` are C99 that TinyCC builds. | USER, S0 |
| 2026-11-06 | Each deploy, each registry submission, each AgentFund campaign and the payTo wallet are USER steps. The repo holds no wallet address that Claude made up. | USER, S0 |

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
  a5ae739:39). (b) One reason only, `reject`, with no code.
- Q-S0-2 R1 formers (section 3). (a) The barter classes: `Enc` is the
  identity cell monad with a sealed eliminator, and `open` is a law-only
  monad morphism `Enc -> Id` (barter a5ae739:41). (b) `Sealed` is an opaque
  base type with no former.
- Q-S0-3 R2 strength. FOR USER ATTENTION. The ask says "precisely what is
  needed". This is stronger than the "only" of gavel-lang and barter-lang:
  it runs both ways. (a) A two-way rule: each base name has at least one
  use in an example program AND each role of design sec 2 has a name, with
  a gate row in S21. "Needed" is relative to the example corpus. It is not
  a theorem. (b) The one-way rule of barter-lang: no name without a use.
- Q-S0-4 Role map. (a) Design sec 2 (same shape as barter a5ae739:42). (b)
  A variant that the USER names.
- Q-S0-5 Base types. (a) The list of design sec 3 (barter a5ae739:43). It
  adds `Wide` and `Batch` to the first draft. (b) The same list without
  `Batch`, if Q-S0-14 is (c).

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
  the law silently.
- Q-S0-7 Amount arithmetic. (a) No division: multiply, add, compare and
  select, with a static width rule. Reserves are under a `Params` cap of at
  most 2^64 - 1, and products are in a two-limb 128-bit `Wide`, so a
  multiply cannot overflow. A move past the cap is `reject over_cap`. Port
  gavel 86c2f30 and the barter total arithmetic (barter a5ae739:40).
  pontoon-lang differs from barter-lang: it multiplies two variables, not a
  variable by a public scalar. (b) Total division with a nonzero refinement.
- Q-S0-8 A decrease with no subtraction. Added at the hand build: the brief
  gives no way to lower a reserve. (a) The new reserve is a witness, and the
  test is `y' + dy = y` (design sec 4.2). (b) A total `sub : Amount ->
  Amount -> Verdict Amount`.
- Q-S0-9 Fee. barter-lang differs: it ruled no fee (barter a5ae739:48). A
  pool with no fee has no return for liquidity, so the fee is needed here.
  (a) A fee in basis points in `Params`, governed, kept in the pool, with
  its own two witness tests (design sec 4.2). (b) The fee inside the
  product test, as the brief said. This needs 142 bits at a cap of
  2^64 - 1, so it needs a cap near 2^57 or a third limb. (c) No fee in v1.
  With (a) or (b), a bridge move pays the fee on each leg.
- Q-S0-10 Liquidity shares. (a) `Shares` per pool. The first deposit sets
  shares to the asset amount (no square root). Later steps mint and burn by
  the cross-multiplied tests of design sec 4.3. Rounding favors the pool.
  (b) Committee-only liquidity, no shares in v1 (the bridge-lang reading).
- Q-S0-11 The second reserve. Added at the hand build: the brief does not
  say what a pool pairs. (a) A domain asset and a virtual credit reserve
  (bridge-lang `docs/PLAN.md` sec 4.4), so one credit unit links all pools.
  (b) Two assets on one domain, with no link between domains.

The bridge:

- Q-S0-12 The bridge move. (a) A state machine in the log (design sec 4.4):
  every transition is one entry, both pool legs are in ONE entry, a
  nullifier per attestation stops a double claim, and a timeout is a VALUE.
  (b) Release at once with no refund path. Refused: a lost release strands
  value. bridge-lang needs no refund because its claim cannot fail on chain.
- Q-S0-13 Foreign finality. (a) `Params` holds a finality depth per
  `Domain`. A foreign reorg past that depth is EXTERNAL: the committee
  attested in error, and the language has no rollback. (b) A rollback entry
  in the log.
- Q-S0-14 Privacy. (a) Design sec 4.5: public reserves, sealed amounts,
  batches, only the net flow opens, a `Params` minimum batch size. This plan
  states the leak. (b) Encrypted reserves and the quote under FHE. The
  128-bit multiply gives a deep circuit: a later slice, if the T3 depth
  bound holds. (c) Public amounts, private ballots only.
- Q-S0-15 The role of `zkProof`. (a) A T2 relation: swap validity, the pool
  test and move correctness (barter a5ae739:44). (b) t attestations of
  correct evaluation, no proof.
- Q-S0-16 Time (section 5). (a) Progress is log height. No wall clock
  (barter a5ae739:46). Foreign height is data inside an `Attestation`,
  never a clock. (b) Log height plus a certified wall-clock stamp.

Governance:

- Q-S0-17 Self-amendment (design sec 5). FOR USER ATTENTION: option (a)
  amends rules as data, not code. (a) The rule is data in `Params` in a
  closed form, `amend` reads the rule that it can change, a new rule
  applies from h + 1, law G1 is the orbit-lang fixed point, and one static
  floor t >= t_min is in the type of `Params` (barter a5ae739:47). (b) The
  same with no floor. (c) An amendment can carry new pontoon-lang code.
  Refused in v1: it needs a checked compiler in `pontoond`, or R0 is lost at
  amendment time.
- Q-S0-18 Governed `Params`. (a) The list of design sec 5. An amendment to
  a pool parameter applies from h + 1 and cannot change reserves or shares
  (law G5). (b) A shorter list that the USER names.
- Q-S0-19 Price list of `langc serve`. (a) Governed in `Params`, with a
  static range of $0.01 to $0.20 in the type of `Params`, `reject
  bad_price` outside it, and `langc serve` asks a local `pontoond` for the
  list at the log head (barter a5ae739:49, 77 and 78). (b) A deploy setting.
- Q-S0-20 Ballots. (a) ZK eligibility and an FHE or MPC tally (barter
  a5ae739:50). (b) Signed ballots, t-of-n signatures only, no ballot
  secrecy.
- Q-S0-21 Hash. (a) An abstract `Hash`; Poseidon at T2 and in the crypto
  code (barter a5ae739:51). (b) Poseidon fixed in the language.

Targets and host:

- Q-S0-22 T2 format. (a) Noir (barter a5ae739:52). (b) arkworks R1CS.
- Q-S0-23 T3 scheme. (a) TFHE (barter a5ae739:53). (b) BFV. CKKS is refused
  in both: approximate arithmetic cannot hold the pool law.
- Q-S0-24 T4 protocol. Bristol Fashion is ruled. (a) Pin the authenticated
  garbling of Wang, Ranellucci and Katz (CCS 2017), with its corruption
  model ASSUMED as law M1 (barter a5ae739:54). (b) The protocol and its
  corruption model are EXTERNAL; `langc` does not check them (the brief's
  reading). Law M1 moves to EXTERNAL.
- Q-S0-25 Crypto location. (a) In `pontoond` behind a fixed host-import
  ABI, as the T1 ruling says: a port of the ratify-lang ABI and quorum-lang
  `src/crypto`. Each import gives a status word, and the module maps it to
  a `Verdict`. (b) In the module, as a guest prelude over a total `Word`
  type. The USER took (b) in barter-lang and gavel-lang (barter a5ae739:55),
  and (b) removes the ABI clause of T1. So this item does NOT follow the
  barter ruling by default. The USER rules it again.
- Q-S0-26 Kernel source for S2. (a) The barter-lang port at a8f0f52: the
  ratify-lang kernel (barter a5ae739:56), the total Wasm writer (df78228)
  and the trap row. (b) The ratify-lang kernel at a2322ef.
- Q-S0-27 How `pontoond` runs the module. (a) Its own C99 Wasm interpreter;
  node and wasmtime are oracles in the gate (barter a5ae739:57). (b) A
  wasmtime child process.
- Q-S0-28 `Log` as a free category. Added at the hand build. (a) `Log` is
  the list form of the bridge-lang `Trace` (free category on `Step`, a cell
  monad in the slice, bridge-lang `docs/PLAN.md` sec 4.1), and `replay` is
  its recursor, so law T1 is the TCM law. (b) `Log` is a plain list and T1
  is a theorem about it.

Agent route:

- Q-S0-29 `langc serve` routes. (a) JSON POST routes for the five tools and
  MCP streamable HTTP at `/mcp`, each behind x402 (barter a5ae739:58). (b)
  `/mcp` only.
- Q-S0-30 Price. (a) Tiered: $0.01 for check, fmt, explain, list-base and
  show-law; $0.05 for build (T1 module); $0.20 for the T2 to T4 exports
  (barter a5ae739:59). (b) A flat $0.01.
- Q-S0-31 Network. (a) USDC on Base mainnet; base-sepolia in tests (barter
  a5ae739:60). (b) A network that the USER names.
- Q-S0-32 `server.json`. (a) A `packages` entry (the stdio `langc mcp`
  bundle) and a `remotes` entry (the `/mcp` URL after the USER deploys),
  name `io.github.MavenRain/pontoon-lang` (barter a5ae739:61). (b)
  `packages` only.
- Q-S0-33 `openapi.yaml`. (a) OpenAPI 3.1; each route lists its 402 response
  with the x402 body schema and the price (barter a5ae739:62). (b) OpenAPI
  3.0.
- Q-S0-34 Funding files. (a) `.github/FUNDING.yml`, `funding.json`,
  `llms.txt`; no `.well-known/ai-donate.json` (barter a5ae739:63). (b) Also
  `.well-known/ai-donate.json`.
- Q-S0-35 Measurement. (a) `langc serve` writes a local count log; nothing
  leaves the host (barter a5ae739:64). (b) No count log.
- Q-S0-36 AgentFund. (a) This plan lists candidate milestones only; the USER
  runs any campaign (barter a5ae739:65). (b) No milestones in the plan.
- Q-S0-37 Agent framing. (a) The README gets the section "What an agent
  gets" in ROI terms (barter a5ae739:66). (b) No such section.
- Q-S0-38 x402 test network. (a) A local C stub facilitator, and also a
  public test-network facilitator row in the gate; the gate fails when the
  network or a test input is absent (barter a5ae739:67). (b) The local stub
  only.
- Q-S0-39 Token comparison. (a) count_tokens on programs with equal outputs
  (barter a5ae739:68). (b) A word count.
- Q-S0-40 Law buckets. (a) The four buckets of section 6; `laws_discharged`
  counts DISCHARGED rows only (barter a5ae739:69). (b) Three buckets.
- Q-S0-41 Refusal codes. (a) The fourteen codes of section 7 (barter
  a5ae739:70 ruled the first twelve). (b) One generic code with a text.
- Q-S0-42 The kit row "a trap is equal to a trap". (a) S3 changes it: R0
  makes a trap a failure on each target (barter a5ae739:71, done at barter
  a8f0f52). (b) Keep the row until S10 (T1).

## 2. The reading of R0: no runtime error

R0 says that langc accepts no program that can lead to a runtime error. The
reading ports permit-lang, ratify-lang, gavel-lang and barter-lang: every
function is total, and every failure in the domain is a value.

- A failed proof check, a bad decryption share, a stale attestation, a
  reused nullifier, a quote below the floor and a move past the reserve cap
  are each a `reject Reason` of `Verdict`. None is a trap.
- Reasons (draft): `bad_proof`, `bad_share`, `bad_cert`, `bad_witness`,
  `stale`, `reused`, `below_floor`, `over_cap`, `small_batch`, `bad_state`,
  `last_share`, `below_t_min`, `bad_price`.
- Arithmetic on `Amount`, `Wide` and `Height` is total (Q-S0-7). No
  division and no subtraction (Q-S0-8).
- Host input that does not decode is a `reject`, never a trap (permit-lang
  `test/notraptool.c` precedent).
- The kit row "a trap is equal to a trap" changes (Q-S0-42, OI-4).

## 3. The reading of R1

R1 admits only cell monads and their duals, as Cubical TT represents them.
S4 ports the barter-lang table where the words are the same (Q-S0-2).

- `Enc` is the identity cell monad with a sealed eliminator. Its carrier is
  `Sealed A`. A user program cannot eliminate it.
- `open` is a law-only monad morphism `Enc -> Id`. Law C1 states that it is
  a homomorphism. Only the batch settlement and the tally call it, after a
  certificate.
- `Verdict` and `Outcome` are sums, not formers.
- `Log` is a former only if Q-S0-28 is (a).
- A former outside the R1 table gives `REFUSE_FORMER`.

## 4. The base signature (R2)

R2 admits precisely what the pool, the bridge and the governance need: the
base types of design sec 3 and the operations of design sec 4 (Q-S0-3,
Q-S0-5). The role map is design sec 2 (Q-S0-4). A base type outside that
list gives `REFUSE_BASE`. With Q-S0-3 (a), a gate row in S21 fails on a base
name with no use in the example corpus, and on a role with no name.

## 5. Time

Progress is log height (Q-S0-16). A refund deadline is a height. A foreign
height is data inside an `Attestation`, compared to the finality depth of
its domain. There is no wall clock; a program that names one gives
`REFUSE_CLOCK`.

## 6. Laws and obligations

The laws are design sec 6. Buckets (Q-S0-40):

| Bucket | Laws | Count |
|---|---|---|
| DISCHARGED (the checker proves it) | P1, P2, P3, P4, P5, P6, B1, B2, B3, B4, B5, T1, G1, G2, G3, G5 | 16 |
| ASSUMED (a crypto assumption, stated) | G4 (signature unforgeability), Z1 (proof soundness), M1 (if Q-S0-24 (a)) | 3 |
| AT TARGET (the target shows it; differential tests) | C1 (`open` is a homomorphism at T3 and T4), C2 (the T2 relation agrees with the checker) | 2 |
| EXTERNAL (outside langc) | B6 (custody and foreign finality), C3 (privacy as indistinguishability) | 2 |

Proof notes. P1: `e <= dx` because `g <= B`, so `(x + dx) * y' >= (x + e) *
y' >= x * y`. P2: the fee tests fix `e`, and the two product tests fix `y'`
as the least solution. P6: `x * y >= 1` forces `y' >= 1`, and `s < S` keeps
a burn below the reserve. B1: both legs are in one entry, so atomicity is
refl. B2: the source leg gives `c`, the destination leg takes `c`. G1: by
induction on the log. G2, G3: by the type of `Params` and the height order.
B4: by the replay of the nullifier set.

## 7. Refusals

Fourteen codes (Q-S0-41). `langc check --json` gives each with a fix hint.

| Code | Cause |
|---|---|
| `REFUSE_PARTIAL` | A function that is not total. |
| `REFUSE_FORMER` | A former outside the R1 table. |
| `REFUSE_BASE` | A base type outside design sec 3. |
| `REFUSE_DIV` | Division or subtraction on `Amount`, `Wide` or `Height`. |
| `REFUSE_BOUND` | An arithmetic bound obligation that is not discharged. |
| `REFUSE_OPEN` | `open` outside the batch settlement or the tally. |
| `REFUSE_UNSEAL` | A sealed eliminator in a user program. |
| `REFUSE_CLOCK` | A wall clock. |
| `REFUSE_RETRO` | An amendment that applies at or before its own height. |
| `REFUSE_FLOOR` | A `Params` value with t below t_min, or a price outside its range. |
| `REFUSE_CKKS` | Approximate arithmetic. |
| `REFUSE_LAW` | A stated DISCHARGED law that the checker cannot prove. |
| `REFUSE_ROLLBACK` | A log entry that undoes a certified entry. |
| `REFUSE_CODE` | An amendment that carries code. |

## 8. Route

### 8.1 Kernel

S2 ports a Cubical TT kernel (Q-S0-26) onto the tcc-wasm kit. S3 makes
arithmetic total (Q-S0-7) and changes the trap row (Q-S0-42).

### 8.2 The five targets

- T1: one Wasm module (the kit writer) for the pool math, the moves, amend
  and replay, run by `pontoond` (Q-S0-27). Crypto per Q-S0-25.
- T2: a ZK relation export (Q-S0-15, Q-S0-22).
- T3: an FHE circuit with a static depth bound (Q-S0-23).
- T4: a Bristol Fashion circuit (Q-S0-24).
- T5: a JSON report: pool facts, governance facts, law counts, the verdict
  at each height.

### 8.3 Four C programs

`langc`, `langc mcp`, `langc serve` and `pontoond`, as design sec 7. Keep
them separate: `langc mcp` and `langc serve` are for agents that WRITE
pontoon-lang; `pontoond` runs a compiled module.

### 8.4 The x402 route

`langc serve` gives the `langc mcp` tools over HTTP (Q-S0-29) at the prices
of Q-S0-30 on the network of Q-S0-31. A request with no payment gets a 402
response with the price. `langc serve` calls the facilitator verify and
settle routes through libcurl. The facilitator URL and the payTo address
are USER inputs; `langc serve` does not start without them (OI-5). The x402
shape follows mandate-lang `docs/VALIDATION.md` "The x402 route (S8)". Field
names are checked against the x402 text in S17 (OI-1).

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
| One canonical form per operation, `langc fmt` | S9 |
| `langc check --json`, fix hints, progress counts (parsed, typed, laws discharged) | S9 |
| `SKILL.md` with 3 to 5 graded examples | S16 |
| An MCP server in TinyCC (`langc mcp`) | S16 |
| `AGENTS.md` and a README table on when to use the language | S0 DRAFT, S21 final |
| Token-count comparison against Python and Rust | S20 (Q-S0-39) |
| MCP server entry in the public registries | S18 `server.json` (Q-S0-32); submission USER |
| An OpenAPI description | S18 `openapi.yaml` (Q-S0-33) |
| The price in the 402 response | S17 (Q-S0-30) |
| Sec 1: MCP tools and x402 endpoints, price $0.01 to $0.20 | S16, S17 |
| Sec 1: Agent Skills | S16 |
| Sec 2: FUNDING.yml, funding.json, llms.txt, ai-donate.json | S18 (Q-S0-34) |
| Sec 2: AGENTS.md or Skills in the repo | S16, S21 |
| Sec 3: AgentFund milestones | S21 candidates (Q-S0-36); campaign USER |
| Sec 3: human channels (GitHub Sponsors) | Sponsor flag at the seed; channels USER |
| Sec 4: frame the value in agent terms | S21 (Q-S0-37) |
| Start 1: funding metadata | S18 |
| Start 2: one capability as MCP tool or x402 endpoint | S16, S17 |
| Start 3: a short Skill | S16 |
| Start 4: list the tool in discovery surfaces | S18 files; listing USER |
| Start 5: measure agent traffic and payments | S17 count log (Q-S0-35); reading USER |

USER steps: each deploy of `langc serve`, the TLS proxy, each registry
submission, the payTo wallet, the facilitator account, any AgentFund
campaign, and the public flip of the repo.

## 10. Tests

The dev-language rule (USER ruling 2026-10-09) holds. Unit and integration
tests are in C (host) and in pontoon-lang (guest). The x402 test uses a C
client against a local `langc serve` and a stub facilitator in C (Q-S0-38).
No new node, Python or shell harness. The kit's node differential stays.
`make check` is the gate; logs that are kept come from a serial run.

## 11. Port sources

| Source | What |
|---|---|
| bridge-lang f04ac23 | The pool and bridge design; the Hedberg, integer invariant, liquidity and credit readings. |
| barter-lang a5ae739, df78228, a8f0f52 | The S0 shape, the S1 rulings, the kernel and total Wasm writer, the R0 trap row. |
| gavel-lang d71bd96, 86c2f30 | The earlier S1 rulings, total arithmetic. |
| orbit-lang 2162fb2 | Self-reference as a fixed point (law G1). |
| ratify-lang a2322ef | Self-amendment by height, the host-import crypto ABI, the kernel. |
| quorum-lang | `src/crypto`, the FHE and MPC tally. |
| permit-lang | The R0 no-trap reading, `REFUSE_PARTIAL`, `test/notraptool.c`, `langc mcp`, `check --json`, `SKILL.md`, the token comparison. |
| mandate-lang | The x402 shape. |

## 12. Slices

| Slice | Work | State |
|---|---|---|
| S0 | Seed from the kit, design, this plan, README and AGENTS drafts | DONE |
| S1 | The USER rules section 1.2 | NEXT |
| S2 | Port the kernel (Q-S0-26) | |
| S3 | Total arithmetic with `Wide`, the trap row (Q-S0-7, Q-S0-42) | |
| S4 | R1 formers, `Enc` and `open` (Q-S0-2) | |
| S5 | Base types of design sec 3 | |
| S6 | Pool operations and laws P1 to P6 | |
| S7 | The bridge move and laws B1 to B5 | |
| S8 | Governance: `Params`, `amend`, `replay`, laws T1, G1 to G3, G5 | |
| S9 | Refusal codes, `check --json`, `langc fmt` | |
| S10 | T1 lowering to one Wasm module | |
| S11 | `pontoond`: interpreter, log replay, crypto (Q-S0-25, Q-S0-27) | |
| S12 | T5 JSON report | |
| S13 | T2 relation export | |
| S14 | T3 FHE circuit | |
| S15 | T4 Bristol circuit | |
| S16 | `langc mcp` and `SKILL.md` | |
| S17 | `langc serve` and x402 with the C stub facilitator | |
| S18 | `server.json`, `openapi.yaml`, `llms.txt`, `funding.json`, `.github/FUNDING.yml` | |
| S19 | The public test-network row (if Q-S0-38 (a)) | |
| S20 | Token comparison against Python and Rust | |
| S21 | README and AGENTS final, the demo, candidate milestones, the R2 gate row | |
| S22 | Close | |

## 13. Open items

- OI-1 The field names of the x402 402 body and of the facilitator routes.
  Check them against the x402 text in S17. Do not guess.
- OI-2 The `server.json` schema of the MCP Registry. Check it in S18.
- OI-3 The `funding.json` schema. Check it in S18.
- OI-4 The kit row "a trap is equal to a trap" (Q-S0-42).
- OI-5 The facilitator URL and the payTo address are USER inputs. No default
  address in the repo.
- OI-6 Committee key generation (DKG): EXTERNAL or a USER step.
- OI-7 The share of each member of a batch: a pro-rata split multiplies two
  sealed values. Check the T3 depth bound, or use a witness with a T2 proof.
- OI-8 A public foreign ledger shows each deposit amount. Fixed denominations
  would hide more, as in bridge-lang. A question for S7.
- OI-9 A `Quoted` move has no timeout, because a swap has no exact inverse.
  If the foreign side cannot pay, the debt stays open. The way out is
  EXTERNAL in v1. A question for S7.
- OI-10 The last share cannot leave a pool (`reject last_share`). A closing
  step for a pool is a question for S6.
- OI-11 `doc-check.pl` was not run at S0 (gavel, ratify and barter S0
  precedent).
- OI-12 The genesis pools: the first reserves and the first credit amounts
  come from a genesis entry. Its shape is a question for S8.
- OI-13 A quote needs a witness that the language cannot compute (no
  division). `pontoond` or a quoter computes it, and the checker's tests
  judge it. Which one does so is a question for S11.
