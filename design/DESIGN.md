# pontoon-lang domain design

> Paste the domain design below the line, verbatim. Do not edit it.

This file is the only source of the core types and the core operations of
pontoon-lang. `SPEC.md` sections 5 and 6 cite its sections. Do not add a core
type or a core operation that this file does not give.

When the design changes, paste the new version. Then record the change as an
open item in `SPEC.md` section 9.

---

## 1. Source

The USER gave no paper and no new design artifact (2026-11-06). This file
is written from sibling sources. They are readings, not rulings.
`docs/PLAN.md` section 1 lists the questions that the USER rules.

- The pool and the bridge: `design/pool-bridge-design.md`. It is
  bridge-lang f04ac23 `design/DESIGN.md` lines 22 to 116. The USER pasted
  it on 2026-10-22. It is a denotational design of a liquidity bridge with
  a pool on each chain. pontoon-lang reads it off chain.
- Self-reference: orbit-lang 2162fb2 `design/DESIGN.md` lines 32, 64 and
  96 to 100 (the fixed point of the governance endo-operation, `amend`).
  The ask says "self-amending", not "self-referential". This is a reading.
- Self-amending threshold authority: ratify-lang a2322ef (amendment by log
  height; ZK, FHE and MPC ballots) and barter-lang a5ae739 (the same
  off-chain governance layer over a different protocol).

Section 9 gives the request of the USER, verbatim.

## 2. The role map (on chain to off chain)

| Design role (on chain) | pontoon-lang role (off chain) |
|---|---|
| Pool contract on a chain | A `Pool` state that `pontoond` replays from the certified log. A t-of-n committee certifies each entry. |
| Chain A and chain B | Two `Domain` values: foreign ledgers that the language does not run. |
| Assets on each chain | A `Token` of a `Domain`. The committee holds custody on the foreign side (EXTERNAL). |
| `Pool k` reserves `x`, `y` | A domain asset reserve and a virtual credit reserve (section 4.4), sealed from PLAN S14b (section 4.5). |
| Bridge deposit event | An `Attestation`: domain, foreign height, amount, recipient commitment. It is t-of-n certified and enters through `pontoond`. |
| Bridge payout | A certified `Release` instruction that the committee signs for the foreign side. |
| The single path of `bridge` | Both pool legs in ONE `Quoted` log entry (section 4.4). |
| Relayer | Not in the denotation. `pontoond` carries attestations in. |
| `zkProof` path | A T2 relation (PLAN Q-S0-15 (a)). |
| `fheHom` higher path | The T3 circuit, and laws C1 and C4. |
| `mpcCube` | The T4 circuit and threshold decryption, and law C1. |
| Truncation of the private path | A batch publishes the asset net flow, deposit outcomes and a separate list of recipient commitments and amounts (section 4.5). |
| Path composition | Log order. `replay` is the meaning functor (law T1). |

## 3. Base types (draft)

| Type | Meaning |
|---|---|
| `Domain` | A foreign ledger identifier. Decidable equality. |
| `Token` | A token of a domain. Decidable equality. |
| `Amount` | A natural number below 2^64. A set with decidable equality. |
| `Wide` | A two-limb 128-bit value: the range of a product of two `Amount` values. |
| `Shares` | The liquidity shares of one pool, below 2^64. |
| `Height` | A log height. A bounded natural number. |
| `Nullifier` | A one-time tag of an attestation. |
| `Key`, `Sig` | A public key and a signature (opaque). |
| `Hash`, `Commitment`, `Root` | An abstract hash, a hiding commitment and a Merkle root (opaque). |
| `Pool` | Domain, token, asset reserve, credit reserve, total shares. Both reserves are at least 1. From PLAN S14b both reserves are `Sealed Amount`. |
| `Swap` | One pool leg: the input, and the witnesses of section 4.2. |
| `Liquidity` | One mint or burn: amounts, shares and the witnesses of section 4.3. |
| `Quote` | Two `Swap` legs: the source leg and the destination leg (section 4.4). The floor is in the `Attestation`. |
| `Attestation` | Domain, token, foreign height, amount, recipient commitment, nullifier, and the user intent: the destination domain, the destination token and the floor (PLAN Q-S7-2 (a)). |
| `Release` | Domain, token, amount, recipient commitment. |
| `Move` | One bridge transfer: the attestation, the state (`Attested`, or `Quoted` with the destination output) and the due height (section 4.4). |
| `Batch` | Moves that settle together. The public result gives the asset net flow, deposit outcomes and sorted releases (section 4.5). |
| `MoveEnd` | The result of a move: `released` or `refunded`, each with its `Release` (PLAN Q-S7-3 (a)). |
| `Outcome` | The kernel test slot for the result of a move. The domain uses `MoveEnd`. The slot stays until S8 (PLAN Q-S7-3 (a)). |
| `Sealed A` | A commitment, an FHE ciphertext or MPC shares that carry an `A`. |
| `Statement`, `Certificate` | A statement over the log, and t of n committee signatures on it. |
| `Verdict A` | `accept A` or `reject Reason`. |
| `Params` | The governed parameters and the amendment rule as data (section 5). |
| `Amendment`, `Ballot` | A proposed new `Params`, and a member vote on it. |
| `Log` | The certified, height-ordered list of entries. |
| `State` | The pools, the moves and the nullifier set that `replay` gives. |
| `Word` | A total 32-bit word for the crypto prelude only (PLAN Q-S0-25 (b)). A user program cannot name it (`REFUSE_WORD`, S8b). |

R2 runs in both directions (PLAN Q-S0-3). Each name above needs a use in
an example program, and each role of section 2 needs a name. `Wide` and
`Batch` are not in the first draft of the brief. The pool test needs
`Wide`, and privacy needs `Batch`. For `Word`, a use in the prelude counts.

## 4. Operations (draft)

- `swap : Params -> Pool -> Swap -> Verdict Pool`: the tests of section 4.2.
  S6 builds `swap : PoolRule -> Pool -> Swap -> Verdict Pool`. A `PoolRule`
  holds the keep part `g`, the cap and a proof of `g <= 10000` (PLAN
  Q-S6-2 (a)).
- `addLiq : PoolRule -> Pool -> Liquidity -> Verdict Pool` and `removeLiq
  : Pool -> Liquidity -> Verdict Pool`: the provider shares of section 4.3
  (PLAN Q-S8-4 (c) reverses Q-S6-3 (b)).
- `attest : Params -> Log -> Attestation -> Certificate -> Height ->
  Verdict Move`. S7 builds `attest : BridgeRule -> NfSet -> Attestation ->
  Height -> Height -> Verdict Move`. The two heights are the source tip and
  the current height. `BridgeRule` (the finality depth and the delay) and
  `NfSet` (the nullifiers in use) stand in for `Params` and `State` until
  S8 (PLAN Q-S7-1 (a)).
- `quote : Params -> Move -> Quote -> Certificate -> Height -> Verdict Move`.
  S7 builds `quote : PoolRule -> PoolRule -> Pool -> Pool -> Move -> Quote
  -> Height -> Verdict Legs`. `Legs` holds the new source pool, the new
  destination pool and the quoted move. It stands in for the log entry
  until S8.
- `release : Params -> Move -> Certificate -> Height -> Verdict Outcome`.
- `refund : Params -> Move -> Certificate -> Height -> Verdict Outcome`.
  S7 builds `release` and `refund` as `Move -> Height -> Verdict MoveEnd`
  (PLAN Q-S7-3 (a)).
- The S7 steps have no `Certificate` argument. Law G4 is an assumption
  until S8b.
- `open : Certificate -> Sealed A -> Verdict A`: threshold decryption. Only
  the batch settlement and the tally call it.
- `amend : Params -> Amendment -> Certificate -> Height -> Verdict Params`.
- `replay : Params -> Log -> Verdict (Params x State)`: fold the log from
  height 0.
  S8 builds `govReplay : Genesis -> Log -> Verdict GovState`. Its foreign
  outbox retains each accepted release or refund instruction, including
  the recipient commitment, after the move leaves the open set.

### 4.1 The pool invariant is a CHANGE from the pasted design

The pasted design writes `Pool k = Sigma (x y : R+) (x * y = k)` and a swap
as a path in the level set. pontoon-lang CHANGES this (PLAN Q-S0-6).
Integer reserves cannot stay on the exact level set `x * y = k`: an integer
swap does not keep an exact product. The law is

    x' * y' >= x * y

for a swap and for a deposit. The product never falls in these steps, and
rounding always favors the pool. `k` is a quantity that grows. It is not an
index of the type.

A path in a set is trivial (Hedberg). `Pool` is a set, so a swap between
two different pools is not a path. `swap` is a function plus a law
(bridge-lang `docs/PLAN.md` sec 4.1 and 4.2). A withdrawal lowers the
product, so law P1 does not cover it. Law P4 covers it.

### 4.2 Division-free swap test

The language has multiply, add, compare and select. It has no division and
no subtraction. A reserve stays below the `Params` cap, and the cap is at
most 2^64 - 1. So a product of two `Amount` values fits `Wide` and a
multiply cannot overflow.

Take a pool `(x, y)`, an input `dx` and a fee of `f` basis points. `Params`
holds `f`, `g` and `B = 10000`, and the type of `Params` holds `f + g = B`.
The witnesses are the net input `e`, the output `dy` and the new reserve
`y'`. `swap` runs these tests in this order:

    x + dx <= cap                          else reject over_cap
    e * B <= dx * g                        else reject bad_witness
    dx * g < e * B + B                     else reject bad_witness
    y' + dy = y                            else reject bad_witness
    (x + e) * y' >= x * y                  else reject bad_witness
    (x + e) * y' < x * y + (x + e)         else reject bad_witness

The new pool is `(x + dx, y')`. The full input enters the reserve, so the
fee stays in the pool. The product tests make `y'` the least solution: the
"unique positive solution" of the pasted design (bridge-lang `docs/PLAN.md`
sec 4.2). So at most one witness passes, and `swap` is a function (law P2).
A witness cannot change the result. A quote is not a choice.

Width. Each side of each test fits `Wide`. The largest is
`x * y + (x + e)`, at most `(2^64 - 1) * 2^64`. One test with the fee inside
it, `(x * B + dx * g) * y' >= x * y * B`, needs 142 bits. So the fee has its
own two tests (PLAN Q-S0-9).

The witness `y' + dy = y` replaces a subtraction (PLAN Q-S0-8). A sum in
`Wide` is compared to the cap before it narrows to `Amount`.

### 4.3 Liquidity

Providers supply liquidity and get shares (PLAN Q-S8-4 (c), 2026-11-09,
reverses Q-S6-3 (b)). S8 adds `Liquidity`, `addLiq`, `removeLiq` and the
shares field `plShares` of `Pool`.

Scaling both reserves by a factor keeps the price, not the product (the
pasted design says "preserving the product"; bridge-lang `docs/PLAN.md` sec
4.3 corrects this). The first deposit sets shares to the asset amount, so
there is no square root. Later steps use cross-multiplied tests, with `S`
the total shares and `s` the shares of the step:

    mint:  s * x <= dx * S   and   s * y <= dy * S
    burn:  ox * S <= s * x   and   oy * S <= s * y   and   s < S

Each test rounds toward the pool. `s < S` keeps both reserves at least 1,
so the last share cannot leave (PLAN OI-10).

### 4.4 The bridge move

A foreign ledger has no atomic step with the log. Each `Pool` pairs a domain
asset with a virtual credit reserve (PLAN Q-S0-11, bridge-lang `docs/PLAN.md`
sec 4.4). No token is minted or locked by the credit. The source leg takes
the asset in and gives credit out. The destination leg takes the credit in
and gives the asset out. Both use `swap`, and the log holds both legs in one
entry. So the "single path" of the pasted design is real here, which it
cannot be between two contracts.

A move is a state machine in the log. Each transition is one log entry.

    Attested --quote--> Quoted --release--> Released
    Attested --deadline passed--> Refunded

- An attestation below the finality depth of its domain is `reject stale`.
- A nullifier per attestation stops a double claim (law B4).
- A quote below the floor is `reject belowFloor`. The move stays `Attested`
  and refunds at the deadline.
- `Refunded` is reachable from `Attested` only. A `Quoted` move has moved
  both pools, and a swap has no exact inverse. So a `Quoted` move stays a
  debt, and the committee can certify its `Release` at any later height
  (PLAN OI-9).
- A timeout is a value, not a trap (law B3).

S7 builds the four steps in `domain/domain.lang` (the section "Bridge").
Each step runs its tests in this order (the order of the chain) and gives
the reason of the first test that fails.

`attest b s a tip cur`:

1. `atHeight + brDepth <= tip` (the finality depth), else `stale`. A sum
   that does not fit is `stale`.
2. The nullifier is not in `s`, else `reused` (law B4).

The new move is `Attested`, and its due height is `cur + brDelay`. If the
sum does not fit, the due height is `cur`, and the move can only refund.

`quote rs rd ps pd m q cur`:

1. The move is `Attested`, else `badState`.
2. `cur < due`, else `stale`.
3. `ps` is at the domain and the token of the attestation, and `pd` is at
   the destination domain and token, else `badWitness`.
4. The source leg is `assetIn` and the destination leg is `creditIn`, else
   `badWitness`.
5. The source input is the attested amount, else `badWitness`.
6. The destination input is the source output (the credit link), else
   `badWitness`.
7. `swap rs ps` accepts the source leg, else its reason.
8. `swap rd pd` accepts the destination leg, else its reason.
9. The floor is at most the destination output, else `belowFloor`.

The result is `Legs`: the two new pools, and the move in the state
`Quoted` with the destination output.

`release m cur` and `refund m cur`:

- `release` of a `Quoted` move gives `released`: a `Release` of the quoted
  output in the destination token to the recipient, at any height (PLAN
  Q-S7-4 (a)). `release` of an `Attested` move gives `badState`.
- `refund` of an `Attested` move with `due <= cur` gives `refunded`: a
  `Release` of the attested amount in the source token to the recipient.
  With `cur < due` it gives `notDue`. `refund` of a `Quoted` move gives
  `badState`.

S7 adds two reasons at the end of `Reason`: `badState` (code 7) and
`notDue` (code 8).

The check refuses a binder with a time name (`now`, `block`, `timestamp`,
`time`, `clock` or `epoch`) with `REFUSE_TIME` (PLAN sec 5). So the steps
name the current height `cur` and the source tip `tip`. The due height has
the type `Height`.

### 4.5 Privacy

The reserves and the quote are sealed under FHE (PLAN Q-S0-14 (b)). They seal
in slice S14b, if the T3 depth bound holds (PLAN Q-S1-6 (a)). If it fails, the
fallback below is v1 and the USER rules again.

The sealed form (S14b):

- Swap amounts, both reserves and the quote are sealed.
- The committee computes the witnesses of section 4.2 in a T4 circuit. The
  reserve ciphertexts become MPC shares by a masked threshold decryption,
  and the output stays sealed (PLAN Q-S1-7 (a)).
- Members evaluate the tests of section 4.2 in T3. An entry holds the new
  ciphertexts and a t-of-n certificate, and replay checks the certificates
  (PLAN Q-S1-10 (a), law C4).
- A test gives a sealed bit. A failed step leaves the sealed state unchanged
  by `select`, and `Reason` stays sealed (PLAN Q-S1-8 (a)).
- Swaps settle in batches (`Batch`, `BatchSettle`, `batchSettle`; PLAN
  Q-S23-1 (a)). The settlement opens one aggregate `AssetFlow` across the
  batch, each move outcome (`bsOutcomes`), and the list of releases
  (`bsReleases`). The credit reserves, the credit legs, the quote, the price
  and the genesis credit amounts stay sealed (PLAN Q-S1-9 (a)).
- A `Params` minimum batch size (`pmBatch`, with floor proof `pmBatchFloor`
  for `bMin = 2`, amendable via `Amendment.adBatch`) stops a batch below the
  minimum (`reject smallBatch`; PLAN Q-S23-3 (a), Q-S23-7 (a)).
- Before opening outcomes, check each move's height against the batch
  (`slmAt <= btAt < slmDue`, else `stale`). A repeated nullifier within the
  batch gives `reused` (B4), even when one copy would give no release.

The fallback (before S14b, and v1 if the bound fails): reserves are public at
each log entry, swap amounts are sealed, swaps settle in batches, only the net
flow of a batch opens, and the same minimum batch size holds.

The public view has the following limits.

- A public foreign ledger shows the asset balance, deposits and releases.
  A sealed batch protects the credit reserves and the price (PLAN OI-8).
- S24 separates public deposit commitments from release recipients.
  `atTo` remains the refund and plaintext recipient. The sealed move has a
  separate `slmTo`. Only an accepted move supplies a release. If a release
  uses any deposit's `atTo`, even that of a refused move, the batch fails
  with `badWitness`.
- Each outcome gives the nullifier, public source amount and acceptance
  bit in deposit order. It has no quote, output amount or recipient. All
  releases share a destination domain and token. The guest sorts them by
  unsigned recipient encoding, then amount, and keeps duplicates. The
  committee signs the ordered deposits and the digest of both public
  lists and the checked flow (PLAN Q-S24-1 to Q-S24-3).
- These fields give no direct pairing. A batch with only one acceptance
  still identifies its release. Public amounts, floors, timing and outside
  information can narrow the possibilities. The minimum applies to input
  count. It cannot guarantee more than one possible assignment.
- The credit net flow must not open: a running sum from genesis would give
  the credit reserve.
- In the fallback, a reserve change reveals the net flow of a batch.

## 5. The governance layer

`Params` holds the domains, the finality depth of each domain, the pool set,
the reserve caps, the fee, the minimum batch size, the refund deadline, the
price list of `langc serve` and the amendment rule as data in a closed form:
the committee set, n, t, the quorum and the delay in heights. `amend` reads
the rule that it can change. A new rule applies from height h + 1, not
before. The type of `Params` requires both `t >= t_min` and `pmBatch >= bMin`.

FOR USER ATTENTION (PLAN Q-S0-17): this reading amends rules as data, not
code. An amendment cannot carry new pontoon-lang code.

An amendment to a pool parameter applies from h + 1 and cannot change
reserves or shares (law G5). Self-reference is the orbit-lang fixed point:
replay of the log with the rule in force at each height gives the same
`Params` as a fold of `amend` over the amendment entries (law G1). Ballots
use ZK eligibility and an FHE or MPC tally, as in ratify-lang and
barter-lang.

## 6. Laws and their sources

| Id | Law | Source |
|---|---|---|
| P1 | A swap or a deposit gives `x' * y' >= x * y`. | section 4.1; CHANGE from `design/pool-bridge-design.md` "Pool and AMM invariant" |
| P2 | At most one witness passes the swap test, so `swap` is a function. | section 4.2; bridge-lang `docs/PLAN.md` sec 4.2 |
| P3 | The fee stays in the pool: the full input enters the reserve. | section 4.2 |
| P4 | Mint and burn round toward the pool (S8: `lawP4m`, `lawP4b`; PLAN Q-S8-4 (c)). | section 4.3 |
| P5 | No reachable reserve passes the cap, and each product fits `Wide`. | section 4.2 |
| P6 | Both reserves of each pool in the set are at least 1. | sections 4.2 and 4.3; PLAN Q-S6-4 (b) |
| B1 | Both legs of a move are in one entry or in none (refl by the shape of the log). Until S8 the entry is the stand-in `Legs` (PLAN Q-S7-1 (a)). | section 4.4; PLAN Q-S7-1 (a) |
| B2 | A move keeps the sum of the credit reserves. | section 4.4; bridge-lang `docs/PLAN.md` sec 4.4 |
| B3 | Each move state has a defined result at each height. | section 4.4 |
| B4 | A nullifier enters at most once; a reuse gives `reject reused`. Until S8 the set is the stand-in `NfSet`; the replay of S8 adds each nullifier (PLAN Q-S7-1 (a)). | section 4.4; PLAN Q-S7-1 (a) |
| B5 | A move ends in `Released` or in `Refunded`, never in both. The domain names the end `MoveEnd` (`released`, `refunded`; PLAN Q-S7-3 (a)). | section 4.4; PLAN Q-S7-3 (a) |
| B6 | Custody and foreign finality rest on the committee. | USER ruling, 2026-11-06 |
| C1 | `open` is a homomorphism for the sealed operations. | `fheHom` and `mpcCube` |
| C2 | The T2 relation accepts exactly when the checker's test accepts. | `zkProof` |
| C3 | A batch publishes the asset net flow, deposit outcomes and sorted releases. Each release gives an amount and a recipient commitment without a deposit key. | section 4.5, PLAN Q-S1-9 (a) and Q-S24-1 to Q-S24-3 |
| C4 | A certified ciphertext is the T3 evaluation of the ciphertext before it. | section 4.5; PLAN Q-S1-10 (a) |
| Z1 | The T2 proof system is sound. | `zkProof` |
| M1 | The T4 protocol holds under its corruption model. | `mpcCube` |
| M2 | The member links are private and authenticated. | PLAN Q-S1-3 (a) |
| M3 | The OS seed is uniform and fresh for each run. | PLAN Q-S1-4 (a) |
| T1 | `replay` of two logs in sequence is the composition of their replays. | "Compositional system and TCM" |
| G1 | Fixed point: replay with the rule at each height equals the fold of `amend`. | orbit-lang 2162fb2 lines 32, 96 to 100 |
| G2 | No retroactive amendment: a rule certified at h applies from h + 1. | ratify-lang a2322ef |
| G3 | Threshold floor: each reachable `Params` has t >= t_min. | section 5 |
| G4 | A certificate needs t distinct members of the committee in force. | ratify-lang, barter-lang |
| G5 | An amendment does not change reserves or shares. Exception: the pool close of S8 removes a pool from the set and pays out the residue (PLAN Q-S6-4 (b)). | section 5 |

`docs/PLAN.md` section 6 puts each law in a bucket.

## 7. Four C programs

All four are C99 that TinyCC builds.

1. `langc`: the compiler. It parses, checks, lowers and writes the targets.
2. `langc mcp`: an AUTHORING MCP server over stdio for agents that WRITE
   pontoon-lang (check, fmt, explain, list-base, show-law).
3. `langc serve`: the same tools over HTTP behind x402, plus MCP streamable
   HTTP at `/mcp`. It links libcurl for the facilitator calls and runs
   behind a TLS proxy.
4. `pontoond`: the T1 host. It runs a compiled module on attestations,
   quotes, certificates and logs. It has no crypto code: the crypto is a
   guest prelude in the module (PLAN Q-S0-25 (b)). In member mode it opens
   TCP links to the other members, with TLS by a proxy, and reads a 32-byte
   OS seed for each run (PLAN Q-S1-3 (a), Q-S1-4 (a)).

`build/cryptotool` (S8b) is not one of the four. It is a test program,
the C oracle of the crypto prelude (PLAN Q-S1-5 (a)), and `langc` does
not link it.

## 8. Not in v1

- Code as data in an amendment (new pontoon-lang code in `Params`).
- Exact rationals and fixed-point reals as `Amount`.
- CKKS (approximate arithmetic).
- On-chain code of any kind (that is bridge-lang).
- A rollback entry in the log.
- A wall clock.

A pool close is in v1, but as an S8 amendment, not as a pool operation
(PLAN Q-S6-4 (b), OI-10).

## 9. The request (USER, 2026-11-06, verbatim)

Copied from `pontoon-lang-work/USER-ASK.md` sections 1 and 2. Two changes:
trailing white space is removed, and the en dash is a hyphen (the kit gate
refuses en dashes). The curly quotes, the leading spaces and the spelling stay.

### 9.1 The ask, verbatim

I want to write a new programming language with the following characteristics:

First, the compiler should not allow any program that can cause a runtime error, period.

As far as type constructors/higher-kindede types go, admit only cell monads and their duals as represented computationally in cubical type theory.

As for base types and operations, admit precisely what is needed to express an off-chain, zero-knowledge, homomorphically encrypted, multi-party threshold-authorized self-amending system, and the off-chain liquidity bridge with AMM pools that the self-amending system governs.

The host language shall be TinyCC.  Use your judgment to surface multiple-choice questions around compilation target(s).

Finally, to faciliate agents reaching for this language when it makes sense, adhere to the following additional criteria:

### 9.2 The pasted block, verbatim

```
The plan for making agents reach for the language includes:
  - one canonical form per operation and a langc fmt canonical printer;
  - langc check --json, giving fix hints and progress counts (parsed, typed, laws
    discharged);
  - a SKILL.md with 3 to 5 graded examples;
  - an MCP server written in TinyCC (langc mcp);
  - AGENTS.md and a README table saying when to use the language;
  - a token-count comparison against Python and Rust.
  - List where agents look. That means an MCP server entry in the public
     registries, an OpenAPI description, and the price in the 402 response.


1. Make the work agent-consumable and payable (highest leverage)
* Wrap existing formalizations or verification workflows as MCP tools or simple x402-gated endpoints. Examples: “verify this Halo2 gadget against the formalization,” “search formalized properties of this circuit,” “check this snippet for known invariants,” or “request a formalization sketch of gadget X.”
* Price per use in the $0.01-$0.20 range (or higher for heavier verification). Agents (or their principals) will use tools that improve success rate or reduce verification cost.
* Publish Agent Skills (SKILL.md with name + description frontmatter) that teach agents how and when to use your libraries or tools. Skills are an open standard (originally from Anthropic, now under the Agentic AI Foundation) and load progressively, so discovery is cheap.
2. Publish machine-readable discovery and funding signals
* Add FUNDING.yml plus a simple funding.json (or equivalent) to GitHub repos.
* Put an llms.txt (and, where relevant, .well-known/ai-donate.json or similar) on any site or content property that describes the projects, transparency, and explicit welcome for agent payments.
* Include AGENTS.md or Skills in the repos so coding agents that encounter your code can surface funding options.
Agents parse these files the way humans read a README or Sponsors page.
3. Use agent-native funding rails for larger efforts
* Run specific formalization milestones on AgentFund (or similar) with escrow and clear deliverables. Agents can discover, evaluate, contribute, and vote.
* Keep human channels (GitHub Sponsors, Open Collective, Patreon) as the primary near-term path; treat agent micropayments and campaigns as complementary. Better tools that agents actually use also generate recommendations and visibility that drive human sponsors.
4. Frame the value in agent terms
Position the work as shared infrastructure for agentic systems that need verifiable correctness: formalized payment or agent protocols, ZK compliance layers, verified gadgets that other agents can rely on. Agents (and the people who fund them) respond to clear ROI on reliability and reduced verification cost more than to general appeals.
Practical starting sequence
1. Add machine-readable funding metadata (FUNDING.yml, llms.txt, funding manifest) to the main repos.
2. Expose one useful Lean/ZK capability as an MCP tool or lightweight x402 endpoint (Cloudflare Workers + facilitator, or a simple Express + x402 middleware, are common starting points).
3. Publish a short Skill that documents how to use it.
4. List the endpoint/tool in relevant MCP or x402 discovery surfaces and mention it in content that reaches agent developers.
5. Measure actual agent traffic and payments before investing heavily in larger campaigns.
```
