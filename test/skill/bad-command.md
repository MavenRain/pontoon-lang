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

`build/langc base; true` gives:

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
`law P3` gives its statement. `capRefusal` is a closed `refl`: the checker
computes the swap, and the result is `reject Pool overCap`. The file
applies 1 law, and the `progress` object gives `laws_discharged` 1 and
`laws_total` 1.

File: examples/skill/missing.lang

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
