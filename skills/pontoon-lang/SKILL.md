---
name: pontoon-lang
description: Write, check and repair pontoon-lang programs (a Cubical TT language for an off-chain liquidity bridge with AMM pools under a self-amending threshold authority) with the langc checker. Use it when the task is division-free pool math, a two-leg bridge move, sealed reserves, or a t-of-n governed parameter amendment.
---

# pontoon-lang

## Routing rule

Use pontoon-lang when the task is the rules of a liquidity bridge that
runs off chain: pool math with no overflow and no division, a bridge move
with two pool legs, a sealed amount, or a parameter amendment that t of n
committee members certify. The examples are the base types and the guest
words (G1), a pool step with an open law (G2), a refusal and its fix (G3),
a bridge move with its laws (G4) and a governed amendment in the kit mode
(G5). The checker refuses each program that can have a runtime error. Use
something else for a bridge that runs on chain (bridge-lang), for
governance with no pools (ratify-lang), for a swap of private intents with
no pool (barter-lang), for a sealed-bid auction (gavel-lang) and for
general-purpose code. The README table (README.md:13-20, "When to reach
for pontoon-lang") gives the yes and no rows.

## The loop

1. Write FILE.lang: one `def NAME : TYPE := TERM` for each value. A guest
   file uses only the base types and the domain words. A kit item (the
   type `Nat`, a Nat literal) needs the kit mode: `langc --kit` checks the
   file. G1 to G4 are guest files. G5 is a kit file
   (examples/skill/kit.txt).
2. Run `build/langc check --json FILE.lang` (`build/langc --kit check
   --json FILE.lang` for a kit file). It writes one JSON line on stdout,
   with the `diagnostics` array and the `progress` object. Exit 0: the
   checker accepts the file. Exit 1: the checker refuses the file. Exit 2:
   there is no JSON line, and stderr has a text diagnostic such as `IO` or
   `USAGE`.
3. For each diagnostic, `build/langc explain CODE` gives one line: the
   code, the repair and its section of docs/host/README.md. Change the
   file, then do step 2 again.
4. Run `build/langc fmt --check FILE.lang`. No output and exit 0: the text
   is canonical. Else it writes `FILE.lang:LINE: not canonical` on stderr
   and exits 1. Then write the output of `build/langc fmt FILE.lang` to a
   new file, and replace FILE.lang with it.
5. Use the other verbs on a file that the checker accepts. `build/langc
   --kit eval FILE.lang NAME ARGS` gives the value of the def NAME (G5).
   `build/langc report FILE.lang` gives the T5 JSON report (G4). `t2`,
   `t3` and `t4` write the T2 Noir relation, the T3 TFHE circuit and the
   T4 Bristol Fashion circuit of a domain operation.

The command `build/langc mcp` gives the same verbs to an agent as a Model
Context Protocol server on stdin and stdout (docs/MCP.md). Its 11 tools
are `check`, `fmt`, `explain`, `list-base`, `show-law`, `eval`, `report`,
`build`, `t2`, `t3` and `t4`. The command `build/langc --kit mcp` runs the
server in the kit mode.

## Verbs

The command `build/langc` with no argument writes a USAGE line and the
usage text on stderr, and exits with code 2:

```text
langc: USAGE: -: expected a command and a program path
usage: langc [--kit] check [--json] PROG
       langc [--kit] eval PROG NAME [ARGS...]
       langc [--kit] ir PROG
       langc [--kit] abi PROG [--text]
       langc [--kit] build PROG -o OUT [--runtime]
       langc fmt [--check] PROG
       langc [--kit] report PROG
       langc [--kit] t2 [-o DIR] NAME PROG
       langc [--kit] t3 [-o DIR] [--depth-bound N] NAME PROG
       langc [--kit] t4 [-o DIR] NAME PROG
       langc explain CODE
       langc base
       langc law ID
       langc [--kit] mcp
       langc [--kit] serve [OPTIONS]
--kit: the kit mode, the trusted test scope of the kit gate
```

- `check [--json] PROG`: check PROG. Text: `ok` on stdout, or one line on
  stderr.
- `eval PROG NAME [ARGS...]`: the value of the def NAME with the arguments
  ARGS.
- `fmt [--check] PROG`: print the canonical text of PROG. With `--check`,
  no output and exit 0 when PROG is canonical.
- `explain CODE`: one line on the diagnostic code CODE.
- `base`: one line for each of the 27 rows of the base types (G1).
- `law ID`: one line `ID [STATUS]: STATEMENT` for the law ID (G2, G4). The
  26 laws are P1 to P6, B1 to B6, T1, G1 to G5, Z1, M1 to M3 and C1 to C4.
  STATUS is `DISCHARGED`, `ASSUMED`, `AT_TARGET` or `EXTERNAL`.
- `report PROG`: the T5 JSON report on one line (G4).
- `t2 [-o DIR] NAME PROG`: the T2 Noir relation NAME (`swap`, `attest`,
  `quote`, `relref`, `elig` or `share`).
- `t3 [-o DIR] [--depth-bound N] NAME PROG`: the T3 TFHE circuit NAME
  (`swap`, `swap-floor`, `swap-seal`, `swap-floor-seal` or `mask`) and its
  static depth check.
- `t4 [-o DIR] NAME PROG`: the T4 Bristol Fashion circuit NAME (`quote`,
  `quote-leg` or `tally`).
- `ir`, `abi` and `build`: the back end and the Wasm target
  (docs/host/README.md). This skill does not use them.
- `mcp`: the MCP server (docs/MCP.md).
- `serve [OPTIONS]`: the HTTP and x402 v2 server (docs/SERVE.md).

## Guest mode and kit mode

- The guest mode is the default. A guest file can use only the base types
  and the domain words. The checker refuses a kit item (the type `Nat`, a
  Nat literal) with `REFUSE_KIT` (G5).
- Use `--kit` when checking or evaluating a kit file. `fmt` reads the
  syntax in either mode. The kit mode is the trusted test scope of the
  kit gate. The file examples/skill/kit.txt lists the kit examples.
- A guest file cannot read the value of an `Amount`, a `Shares` or a
  `Height`. An elim, a fold or a projection on one of these gives
  `REFUSE_DIV` (G3). Use the domain words.
- The canonical text has one binder for each arrow (`(a : Amount) -> (b :
  Amount) -> Option Amount`) and one blank line between two defs. A def
  that is wider than 100 columns breaks after `:=`, and its body goes on
  a new line with 2 spaces.
- Do not use `amend` as a def name. The checker refuses it with
  `REFUSE_SIG`.

## Base types and domain words

The command `build/langc base` gives the 27 rows of the base types (G1).
The examples use these words:

- `Amount`: `amLe`, `amEq`, `amAdd`, `amMul`, `amNarrow` and `amWide`.
  `amAdd` and `amNarrow` give an `Option Amount`. `amMul` gives a `Wide`,
  and `wdLe` compares two `Wide` values.
- `Shares`: `shLe` and `shAdd`. `Height`: `htLe` and `htAdd`.
- `Sealed A`: `seal A a` seals the value `a`. A program cannot open it.
- Pool: `prMake` gives an `Option PoolRule`, `poolNew` gives a `Pool`,
  `swapOf` gives a `Swap` (its direction is `assetIn` or `creditIn`), and
  `swap` gives a `Verdict Pool`.
- Bridge: `bridgeRuleOf`, `nfWith`, `attest`, `quoteOf`, `quote`,
  `release` and `refund`. A move ends in a `MoveEnd`.
- A `Verdict A` is `accept A value` for a value of type `A`, or
  `reject A reason` for a value of type `Reason`. Read it with `elim`.
- A law is a function. `lawP3 r p s q h` gives the path that the law P3
  states, from the proof `h` of its premise.

## Refusal codes

A refusal is a diagnostic whose code starts with `REFUSE_`. For each
code, `build/langc explain CODE` gives one line with the repair. These
are the lines of 13 of the codes:

```text
REFUSE_KIT: Use this form only in a kit file with --kit. (docs/host/README.md, Refusal codes)
REFUSE_DIV: Use the operations of the domain on this word. Do not read its value. (docs/host/README.md, Refusal codes)
REFUSE_WORD: Use the words of the domain. A program cannot use the machine Word type, its operations or its literals. (docs/host/README.md, Refusal codes)
REFUSE_SIG: Make the type agree with the signature that the domain declares. (docs/host/README.md, Refusal codes)
REFUSE_NAME: Use a different name. The domain keeps this name. (docs/host/README.md, Refusal codes)
REFUSE_PARTIAL: Use fold or unfold. A program cannot use def rec or a forward name. (docs/host/README.md, Refusal codes; kernel REFUSE_REC)
REFUSE_AXIOM: Remove the axiom. Give a def with a proof. (docs/host/README.md, Refusal codes)
REFUSE_DATA: Remove the law def. Only domain/domain.lang can declare a law def. (docs/host/README.md, Refusal codes)
REFUSE_OPEN: Use open only in a law def of domain/domain.lang. (docs/host/README.md, Refusal codes; kernel REFUSE_LAW)
REFUSE_UNSEAL: Use a sealed value only in a law def of domain/domain.lang. (docs/host/README.md, Refusal codes; kernel REFUSE_LAW)
REFUSE_CLOCK: Count operations. A program cannot read a clock. (docs/host/README.md, Refusal codes; kernel REFUSE_TIME)
REFUSE_CKKS: Use a Nat literal. A program has no real numbers. (docs/host/README.md, Refusal codes; kernel LEX_CHAR)
REFUSE_RUNTIME_CLOSURE: Give a first-order value. The runtime cannot return a closure. (docs/host/README.md, Refusal codes)
```

## Examples

The examples go from easy to hard. Run each command from the repository
root. The block below each command is its stdout and its stderr. The gate
(test/skilltool.c) runs each command and compares the output and the exit
code with the text.

### G1

The base types and the guest words. The file is a guest file, so no
command uses `--kit`. Each def gives its arguments to a domain word:
`amLe` and `shLe` compare, `amAdd` and `htAdd` add, and `amNarrow (amMul a
b)` multiplies into a `Wide` and then narrows the product. `keyPass` and
`rootPass` pass an opaque value on, and `sealAmount` seals an `Amount`.
The JSON line of `check --json` counts 9 parsed and 9 typed defs. The
`fmt --check` command gives no output, so the text is canonical. The
`base` verb gives the 27 rows of the base types.

File: examples/skill/g1-base.lang

```lang
-- G1 (S16b): base types and guest domain words. A guest uses domain words
-- on Amount, Shares and Height, and passes opaque values on without
-- reading them.
def amCheck : (a : Amount) -> (b : Amount) -> Sum Unit Unit :=
  fun (a : Amount) (b : Amount) => amLe a b

def amSum : (a : Amount) -> (b : Amount) -> Option Amount :=
  fun (a : Amount) (b : Amount) => amAdd a b

def amProd : (a : Amount) -> (b : Amount) -> Option Amount :=
  fun (a : Amount) (b : Amount) => amNarrow (amMul a b)

def amWideLe : (a : Amount) -> (b : Amount) -> Sum Unit Unit :=
  fun (a : Amount) (b : Amount) => wdLe (amMul a a) (amWide b)

def shCheck : (a : Shares) -> (b : Shares) -> Sum Unit Unit :=
  fun (a : Shares) (b : Shares) => shLe a b

def htSum : (a : Height) -> (b : Height) -> Option Height :=
  fun (a : Height) (b : Height) => htAdd a b

def keyPass : (k : Key) -> Key := fun (k : Key) => k

def rootPass : (r : Root) -> Root := fun (r : Root) => r

def sealAmount : (a : Amount) -> Sealed Amount := fun (a : Amount) => seal Amount a
```

`build/langc check examples/skill/g1-base.lang` gives:

```text
ok
```

The exit code is 0.

`build/langc check --json examples/skill/g1-base.lang` gives:

```text
{"diagnostics":[],"progress":{"parsed":9,"typed":9,"laws_discharged":0,"laws_total":0}}
```

The exit code is 0.

`build/langc fmt --check examples/skill/g1-base.lang` gives:

```text
```

The exit code is 0.

`build/langc base` gives:

```text
`Domain`: A foreign ledger identifier. Decidable equality.
`Token`: A token of a domain. Decidable equality.
`Amount`: A natural number below 2^64. A set with decidable equality.
`Wide`: A two-limb 128-bit value: the range of a product of two `Amount` values.
`Shares`: The liquidity shares of one pool, below 2^64.
`Height`: A log height. A bounded natural number.
`Nullifier`: A one-time tag of an attestation.
`Key`, `Sig`: A public key and a signature (opaque).
`Hash`, `Commitment`, `Root`: An abstract hash, a hiding commitment and a Merkle root (opaque).
`Pool`: Domain, token, asset reserve, credit reserve, total shares. Both reserves are at least 1. From PLAN S14b both reserves are `Sealed Amount`.
`Swap`: One pool leg: the input, and the witnesses of section 4.2.
`Liquidity`: One mint or burn: amounts, shares and the witnesses of section 4.3.
`Quote`: Two `Swap` legs: the source leg and the destination leg (section 4.4). The floor is in the `Attestation`.
`Attestation`: Domain, token, foreign height, amount, recipient commitment, nullifier, and the user intent: the destination domain, the destination token and the floor (PLAN Q-S7-2 (a)).
`Release`: Domain, token, amount, recipient commitment.
`Move`: One bridge transfer: the attestation, the state (`Attested`, or `Quoted` with the destination output) and the due height (section 4.4).
`Batch`: Moves that settle together. The public result gives the asset net flow, deposit outcomes and sorted releases (section 4.5).
`MoveEnd`: The result of a move: `released` or `refunded`, each with its `Release` (PLAN Q-S7-3 (a)).
`Outcome`: The kernel test slot for the result of a move. The domain uses `MoveEnd`. The slot stays until S8 (PLAN Q-S7-3 (a)).
`Sealed A`: A commitment, an FHE ciphertext or MPC shares that carry an `A`.
`Statement`, `Certificate`: A statement over the log, and t of n committee signatures on it.
`Verdict A`: `accept A` or `reject Reason`.
`Params`: The governed parameters and the amendment rule as data (section 5).
`Amendment`, `Ballot`: A proposed new `Params`, and a member vote on it.
`Log`: The certified, height-ordered list of entries.
`State`: The pools, the moves and the nullifier set that `replay` gives.
`Word`: A total 32-bit word for the crypto prelude only (PLAN Q-S0-25 (b)). A user program cannot name it (`REFUSE_WORD`, S8b).
```

The exit code is 0.

### G2

A pool step. `rule` gets an `Option PoolRule` from `prMake`. `pool` builds
a `Pool`, and `buy` and `sell` build a `Swap` for each direction. `step`
calls `swap`, which gives a `Verdict Pool`, and `done` reads the verdict
with `elim`. `feeStays` applies the open law P3 by its name `lawP3`, and
`law P3` gives its statement. `capRefusal` proves by `refl` that the
computed result is `some (reject Pool overCap)`. The file
applies 1 law, and the `progress` object gives `laws_discharged` 1 and
`laws_total` 1.

File: examples/skill/g2-pool.lang

```lang
-- G2 (S16b): pool step in guest mode. A guest gets a PoolRule from prMake,
-- builds a Pool and a Swap, calls swap and applies an open pool law.
def rule : (g : Amount) -> (cap : Amount) -> Option PoolRule :=
  fun (g : Amount) (cap : Amount) => prMake g cap

def pool : (d : Domain) -> (t : Token) -> (a : Amount) -> (c : Amount) -> Pool :=
  fun (d : Domain) (t : Token) (a : Amount) (c : Amount) => poolNew d t a c

def buy : (dx : Amount) -> (e : Amount) -> (dy : Amount) -> (y2 : Amount) -> Swap :=
  fun (dx : Amount) (e : Amount) (dy : Amount) (y2 : Amount) => swapOf assetIn dx e dy y2

def sell : (dx : Amount) -> (e : Amount) -> (dy : Amount) -> (y2 : Amount) -> Swap :=
  fun (dx : Amount) (e : Amount) (dy : Amount) (y2 : Amount) => swapOf creditIn dx e dy y2

def step : (g : Amount) -> (cap : Amount) -> (p : Pool) -> (s : Swap) -> Option (Verdict Pool) :=
  fun (g : Amount) (cap : Amount) (p : Pool) (s : Swap) => map (fun (r : PoolRule) => swap r p s) (prMake g cap)

def done : (v : Verdict Pool) -> Sum Unit Unit :=
  fun (v : Verdict Pool) => elim (fun (t : Verdict Pool) => Sum Unit Unit) (fun (q : Pool) => inr unit) (fun (w : Reason) => inl unit) v

def feeStays : (r : PoolRule) -> (p : Pool) -> (s : Swap) -> (q : Pool) -> Path (Verdict Pool) (swap r p s) (accept Pool q) -> Path Pool q (swPool p s) :=
  fun (r : PoolRule) (p : Pool) (s : Swap) (q : Pool) (h : Path (Verdict Pool) (swap r p s) (accept Pool q)) => lawP3 r p s q h

-- A closed refl over swap checks in guest mode: x + dx is 20000, above the
-- cap 10000, so swap returns overCap.
def capRefusal : (d : Domain) -> (t : Token) -> Path (Option (Verdict Pool)) (map (fun (r : PoolRule) => swap r (poolNew d t bps bps) (swapOf assetIn bps bps bps bps)) (prMake bps bps)) (some (reject Pool overCap)) :=
  fun (d : Domain) (t : Token) => refl
```

`build/langc check examples/skill/g2-pool.lang` gives:

```text
ok
```

The exit code is 0.

`build/langc check --json examples/skill/g2-pool.lang` gives:

```text
{"diagnostics":[],"progress":{"parsed":8,"typed":8,"laws_discharged":1,"laws_total":1}}
```

The exit code is 0.

`build/langc law P3` gives:

```text
P3 [DISCHARGED]: The fee stays in the pool: the full input enters the reserve. (section 4.2)
```

The exit code is 0.

`build/langc fmt --check examples/skill/g2-pool.lang` gives:

```text
```

The exit code is 0.

### G3

A refusal and its fix. The file test/check/read-amount.lang has one def,
`f`. It reads its `Amount` with the projection `amountNat` and builds the
value again with `amountOf`. In the guest mode, `check --json` refuses it
with `REFUSE_DIV` and exits with code 1. The diagnostic has the code, the
file, the line, the def, the message and a hint. `explain REFUSE_DIV`
gives the repair: use the domain words, and do not read the value. The
file below is the fix: `f` passes the value on, and the other defs use
`amAdd`, `amLe`, `amEq`, `shAdd` and `htLe`. The kit mode accepts the
first file: `--kit` is the trusted test scope of the kit gate.

File: examples/skill/g3-fix.lang

```lang
-- G3 (S16b): fix for REFUSE_DIV (test/check/read-amount.lang). A guest
-- program must not read Amount, Shares or Height with a projection. Pass
-- the value on or use the domain words instead.
def f : (a : Amount) -> Amount := fun (a : Amount) => a

def addAmount : (a : Amount) -> (b : Amount) -> Option Amount :=
  fun (a : Amount) (b : Amount) => amAdd a b

def orderAmount : (a : Amount) -> (b : Amount) -> Sum Unit Unit :=
  fun (a : Amount) (b : Amount) => amLe a b

def sameAmount : (a : Amount) -> (b : Amount) -> Sum Unit Unit :=
  fun (a : Amount) (b : Amount) => amEq a b

def addShares : (a : Shares) -> (b : Shares) -> Option Shares :=
  fun (a : Shares) (b : Shares) => shAdd a b

def orderHeight : (a : Height) -> (b : Height) -> Sum Unit Unit :=
  fun (a : Height) (b : Height) => htLe a b
```

`build/langc check --json test/check/read-amount.lang` gives:

```text
{"diagnostics":[{"code":"REFUSE_DIV","kernel":null,"file":"test/check/read-amount.lang","line":2,"col":1,"def":"f","message":"f reads Amount, Shares or Height by an elim, a fold or a projection; a program uses only the domain words (amLe, amAdd, amMul, amNarrow and the like); Q-S5-2 (a)","hint":"Use the operations of the domain on this word. Do not read its value."}],"progress":{"parsed":1,"typed":0,"laws_discharged":0,"laws_total":0}}
```

The exit code is 1.

`build/langc explain REFUSE_DIV` gives:

```text
REFUSE_DIV: Use the operations of the domain on this word. Do not read its value. (docs/host/README.md, Refusal codes)
```

The exit code is 0.

`build/langc check examples/skill/g3-fix.lang` gives:

```text
ok
```

The exit code is 0.

`build/langc --kit check test/check/read-amount.lang` gives:

```text
ok
```

The exit code is 0.

`build/langc fmt --check examples/skill/g3-fix.lang` gives:

```text
```

The exit code is 0.

### G4

A bridge move. `rule` builds a `BridgeRule`, and `seen` adds a nullifier
to an `NfSet`. `deposit` calls `attest`, `legs` calls `quote` on the two
pool legs, `pay` calls `release` and `back` calls `refund`. Each of these
gives a `Verdict`. `paid` reads a `MoveEnd` with `elim`: each end carries
a `Release`. `srcLeg` applies `lawB1s`: the source leg of an accepted
quote is an accepted swap. `once` applies the law B5: a move cannot end in
a release and in a refund, so `emptyElim` closes the case. The `report`
verb gives the T5 JSON report on one line: the mode, the `progress`
object, the 26 laws in their 4 buckets, and the list bounds.

File: examples/skill/g4-bridge.lang

```lang
-- G4 (S16b): bridge move in guest mode. A guest calls attest, quote,
-- release and refund and applies open bridge laws by name.
def rule : (d : Height) -> (w : Height) -> BridgeRule :=
  fun (d : Height) (w : Height) => bridgeRuleOf d w

def seen : (n : Nullifier) -> (s : NfSet) -> NfSet := fun (n : Nullifier) (s : NfSet) => nfWith n s

def deposit : (b : BridgeRule) -> (s : NfSet) -> (a : Attestation) -> (tip : Height) -> (cur : Height) -> Verdict Move :=
  fun (b : BridgeRule) (s : NfSet) (a : Attestation) (tip : Height) (cur : Height) => attest b s a tip cur

def legs : (rs : PoolRule) -> (rd : PoolRule) -> (ps : Pool) -> (pd : Pool) -> (m : Move) -> (x : Swap) -> (y : Swap) -> (cur : Height) -> Verdict Legs :=
  fun (rs : PoolRule) (rd : PoolRule) (ps : Pool) (pd : Pool) (m : Move) (x : Swap) (y : Swap) (cur : Height) => quote rs rd ps pd m (quoteOf x y) cur

def pay : (m : Move) -> (cur : Height) -> Verdict MoveEnd :=
  fun (m : Move) (cur : Height) => release m cur

def back : (m : Move) -> (cur : Height) -> Verdict MoveEnd :=
  fun (m : Move) (cur : Height) => refund m cur

def paid : (e : MoveEnd) -> Release :=
  fun (e : MoveEnd) => elim (fun (t : MoveEnd) => Release) (fun (r : Release) => r) (fun (r : Release) => r) e

def srcLeg : (rs : PoolRule) -> (rd : PoolRule) -> (ps : Pool) -> (pd : Pool) -> (m : Move) -> (q : Quote) -> (cur : Height) -> (l : Legs) -> Path (Verdict Legs) (quote rs rd ps pd m q cur) (accept Legs l) -> Path (Verdict Pool) (swap rs ps (qtSrc q)) (accept Pool (lgSrc l)) :=
  fun (rs : PoolRule) (rd : PoolRule) (ps : Pool) (pd : Pool) (m : Move) (q : Quote) (cur : Height) (l : Legs) (h : Path (Verdict Legs) (quote rs rd ps pd m q cur) (accept Legs l)) => lawB1s rs rd ps pd m q cur l h

def once : (m : Move) -> (h1 : Height) -> (h2 : Height) -> (e1 : MoveEnd) -> (e2 : MoveEnd) -> Path (Verdict MoveEnd) (release m h1) (accept MoveEnd e1) -> Path (Verdict MoveEnd) (refund m h2) (accept MoveEnd e2) -> Path (Verdict MoveEnd) (release m h1) (refund m h2) :=
  fun (m : Move) (h1 : Height) (h2 : Height) (e1 : MoveEnd) (e2 : MoveEnd) (x : Path (Verdict MoveEnd) (release m h1) (accept MoveEnd e1)) (y : Path (Verdict MoveEnd) (refund m h2) (accept MoveEnd e2)) => emptyElim (Path (Verdict MoveEnd) (release m h1) (refund m h2)) (lawB5 m h1 h2 e1 e2 x y)
```

`build/langc check examples/skill/g4-bridge.lang` gives:

```text
ok
```

The exit code is 0.

`build/langc law B5` gives:

```text
B5 [DISCHARGED]: A move ends in `Released` or in `Refunded`, never in both. The domain names the end `MoveEnd` (`released`, `refunded`; PLAN Q-S7-3 (a)). (section 4.4; PLAN Q-S7-3 (a))
```

The exit code is 0.

`build/langc report examples/skill/g4-bridge.lang` gives:

```text
{"schema":"pontoon-t5-static-v1","mode":"guest","ok":true,"diagnostics":[],"progress":{"parsed":9,"typed":9,"laws_discharged":2,"laws_total":2},"laws":{"discharged":16,"assumed":5,"at_target":2,"external":3,"total":26,"domain_law_defs":69,"buckets":{"discharged":["P1","P2","P3","P4","P5","P6","B1","B2","B3","B4","B5","T1","G1","G2","G3","G5"],"assumed":["G4","Z1","M1","M3","C4"],"at_target":["C1","C2"],"external":["B6","C3","M2"]}},"pool":{"bps":10000,"list_bounds":{"pools":16,"holdings":16,"log_entries":16},"program_defs":9},"governance":{"t_min":2,"list_bounds":{"members":16,"sigs":16,"pool_rules":1024,"depths":1024,"prices":1024,"closes":1024},"program_defs":0},"entries":[]}
```

The exit code is 0.

`build/langc fmt --check examples/skill/g4-bridge.lang` gives:

```text
```

The exit code is 0.

### G5

A governed amendment. The file is a kit file (examples/skill/kit.txt), so
use `--kit` to check and evaluate it. `gPar` is a `Params` value with 3
members. `gAm t` is an amendment that puts `t` in the `pmT` field of the
next `Params`, and `gCert` is a certificate with 2 signatures. `nextT t`
replays a log that has this one amendment, and gives the `pmT` field of
the next `Params`. `nextT 3` is `3`: the replay accepts the amendment.
`nextT 1` is `0`: the replay rejects the amendment, and `gOn` gives `0`
for a `reject`. In the guest mode, `check` refuses the file with
`REFUSE_KIT`, because `Nat` is a kit item.

File: examples/skill/g5-gov.lang

```lang
-- G5 (S16b): governance amendment in kit mode. This file uses Nat literals
-- and base constructors, so guest mode refuses it with REFUSE_KIT.
def gOn : (GovState -> Nat) -> Verdict GovState -> Nat :=
  fun (f : GovState -> Nat) (v : Verdict GovState) => elim (fun (t : Verdict GovState) => Nat) (fun (s : GovState) => f s) (fun (w : Reason) => 0) v

def gMem : Members := mbCons (keyOf fxKey1) (mbCons (keyOf fxKey2) (mbCons (keyOf fxKey3) mbNil))

def gRule : PoolRule := poolRuleOf (amountOf 30) (amountOf 100000) refl

def gSet : PoolSet := psCons (poolSpecOf (domainOf 1) (tokenOf 2) gRule) psNil

def gDep : Depths := dpCons (domainOf 1) (heightOf 6) dpNil

def gPar : Params :=
  paramsOf gMem (heightOf 2) gSet gDep (heightOf 10) (pcCons (amountOf 5) pcNil) (keyOf fxKey1) (heightOf 2) refl refl refl

def gPool : Pool := poolOf (domainOf 1) (tokenOf 2) (amountOf 1000) (amountOf 2000) (sharesOf 1000)

def gGen : Genesis := genesisOf gPar (pzCons gPool pzNil) hzNil

def gAm : (t : Nat) -> Amendment :=
  fun (t : Nat) => amendmentOf gMem (heightOf t) gSet gDep (heightOf 10) (pcCons (amountOf 5) pcNil) (keyOf fxKey1) (heightOf 2) clNil (rootOf 9)

def gCert : Certificate :=
  certificateOf (smAmend (rootOf 9) (heightOf 5)) (csCons (keyOf fxKey1) (sigOf fxAmK1R fxAmK1S) (csCons (keyOf fxKey2) (sigOf fxAmK2R fxAmK2S) csNil))

def nextT : (t : Nat) -> Nat :=
  fun (t : Nat) => gOn (fun (s : GovState) => heightNat (pmT (ssNext s))) (govReplay gGen (logCons (enAmend (gAm t) gCert (heightOf 5)) logNil))
```

`build/langc --kit check examples/skill/g5-gov.lang` gives:

```text
ok
```

The exit code is 0.

`build/langc --kit eval examples/skill/g5-gov.lang nextT 3` gives:

```text
3
```

The exit code is 0.

`build/langc --kit eval examples/skill/g5-gov.lang nextT 1` gives:

```text
0
```

The exit code is 0.

`build/langc check examples/skill/g5-gov.lang` gives:

```text
langc: REFUSE_KIT: gOn: Nat is a kit item outside the base span; only the kit mode langc --kit admits it
```

The exit code is 1.

`build/langc explain REFUSE_KIT` gives:

```text
REFUSE_KIT: Use this form only in a kit file with --kit. (docs/host/README.md, Refusal codes)
```

The exit code is 0.

`build/langc fmt --check examples/skill/g5-gov.lang` gives:

```text
```

The exit code is 0.
