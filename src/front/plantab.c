/* The tables of `langc base` and `langc law ID` (S16a, Q-S16-4 (a)). Each
   string is the cell of design/DESIGN.md, verbatim. A change of a row in
   design/DESIGN.md needs the same change here. */
#include <string.h>

#include "front/plantab.h"

static const PlanBase BASE_ROWS[] = {
  {"`Domain`", "A foreign ledger identifier. Decidable equality."},
  {"`Token`", "A token of a domain. Decidable equality."},
  {"`Amount`", "A natural number below 2^64. A set with decidable equality."},
  {"`Wide`", "A two-limb 128-bit value: the range of a product of two `Amount` values."},
  {"`Shares`", "The liquidity shares of one pool, below 2^64."},
  {"`Height`", "A log height. A bounded natural number."},
  {"`Nullifier`", "A one-time tag of an attestation."},
  {"`Key`, `Sig`", "A public key and a signature (opaque)."},
  {"`Hash`, `Commitment`, `Root`", "An abstract hash, a hiding commitment and a Merkle root (opaque)."},
  {"`Pool`", "Domain, token, asset reserve, credit reserve, total shares. Both reserves are at least 1. From PLAN S14b both reserves are `Sealed Amount`."},
  {"`Swap`", "One pool leg: the input, and the witnesses of section 4.2."},
  {"`Liquidity`", "One mint or burn: amounts, shares and the witnesses of section 4.3."},
  {"`Quote`", "Two `Swap` legs: the source leg and the destination leg (section 4.4). The floor is in the `Attestation`."},
  {"`Attestation`", "Domain, token, foreign height, amount, recipient commitment, nullifier, and the user intent: the destination domain, the destination token and the floor (PLAN Q-S7-2 (a))."},
  {"`Release`", "Domain, token, amount, recipient commitment."},
  {"`Move`", "One bridge transfer: the attestation, the state (`Attested`, or `Quoted` with the destination output) and the due height (section 4.4)."},
  {"`Batch`", "Moves that settle together. The public result gives the asset net flow, deposit outcomes and sorted releases (section 4.5)."},
  {"`MoveEnd`", "The result of a move: `released` or `refunded`, each with its `Release` (PLAN Q-S7-3 (a))."},
  {"`Outcome`", "The kernel test slot for the result of a move. The domain uses `MoveEnd`. The slot stays until S8 (PLAN Q-S7-3 (a))."},
  {"`Sealed A`", "A commitment, an FHE ciphertext or MPC shares that carry an `A`."},
  {"`Statement`, `Certificate`", "A statement over the log, and t of n committee signatures on it."},
  {"`Verdict A`", "`accept A` or `reject Reason`."},
  {"`Params`", "The governed parameters and the amendment rule as data (section 5)."},
  {"`Amendment`, `Ballot`", "A proposed new `Params`, and a member vote on it."},
  {"`Log`", "The certified, height-ordered list of entries."},
  {"`State`", "The pools, the moves and the nullifier set that `replay` gives."},
  {"`Word`", "A total 32-bit word for the crypto prelude only (PLAN Q-S0-25 (b)). A user program cannot name it (`REFUSE_WORD`, S8b)."}
};

static const PlanLaw LAW_ROWS[] = {
  {"P1", PLAN_DISCHARGED, "A swap or a deposit gives `x' * y' >= x * y`.", "section 4.1; CHANGE from `design/pool-bridge-design.md` \"Pool and AMM invariant\""},
  {"P2", PLAN_DISCHARGED, "At most one witness passes the swap test, so `swap` is a function.", "section 4.2; bridge-lang `docs/PLAN.md` sec 4.2"},
  {"P3", PLAN_DISCHARGED, "The fee stays in the pool: the full input enters the reserve.", "section 4.2"},
  {"P4", PLAN_DISCHARGED, "Mint and burn round toward the pool (S8: `lawP4m`, `lawP4b`; PLAN Q-S8-4 (c)).", "section 4.3"},
  {"P5", PLAN_DISCHARGED, "No reachable reserve passes the cap, and each product fits `Wide`.", "section 4.2"},
  {"P6", PLAN_DISCHARGED, "Both reserves of each pool in the set are at least 1.", "sections 4.2 and 4.3; PLAN Q-S6-4 (b)"},
  {"B1", PLAN_DISCHARGED, "Both legs of a move are in one entry or in none (refl by the shape of the log). Until S8 the entry is the stand-in `Legs` (PLAN Q-S7-1 (a)).", "section 4.4; PLAN Q-S7-1 (a)"},
  {"B2", PLAN_DISCHARGED, "A move keeps the sum of the credit reserves.", "section 4.4; bridge-lang `docs/PLAN.md` sec 4.4"},
  {"B3", PLAN_DISCHARGED, "Each move state has a defined result at each height.", "section 4.4"},
  {"B4", PLAN_DISCHARGED, "A nullifier enters at most once; a reuse gives `reject reused`. Until S8 the set is the stand-in `NfSet`; the replay of S8 adds each nullifier (PLAN Q-S7-1 (a)).", "section 4.4; PLAN Q-S7-1 (a)"},
  {"B5", PLAN_DISCHARGED, "A move ends in `Released` or in `Refunded`, never in both. The domain names the end `MoveEnd` (`released`, `refunded`; PLAN Q-S7-3 (a)).", "section 4.4; PLAN Q-S7-3 (a)"},
  {"B6", PLAN_EXTERNAL, "Custody and foreign finality rest on the committee.", "USER ruling, 2026-11-06"},
  {"C1", PLAN_AT_TARGET, "`open` is a homomorphism for the sealed operations.", "`fheHom` and `mpcCube`"},
  {"C2", PLAN_AT_TARGET, "The T2 relation accepts exactly when the checker's test accepts.", "`zkProof`"},
  {"C3", PLAN_EXTERNAL, "A batch publishes the asset net flow, deposit outcomes and sorted releases. Each release gives an amount and a recipient commitment without a deposit key.", "section 4.5, PLAN Q-S1-9 (a) and Q-S24-1 to Q-S24-3"},
  {"C4", PLAN_ASSUMED, "A certified ciphertext is the T3 evaluation of the ciphertext before it.", "section 4.5; PLAN Q-S1-10 (a)"},
  {"Z1", PLAN_ASSUMED, "The T2 proof system is sound.", "`zkProof`"},
  {"M1", PLAN_ASSUMED, "The T4 protocol holds under its corruption model.", "`mpcCube`"},
  {"M2", PLAN_EXTERNAL, "The member links are private and authenticated.", "PLAN Q-S1-3 (a)"},
  {"M3", PLAN_ASSUMED, "The OS seed is uniform and fresh for each run.", "PLAN Q-S1-4 (a)"},
  {"T1", PLAN_DISCHARGED, "`replay` of two logs in sequence is the composition of their replays.", "\"Compositional system and TCM\""},
  {"G1", PLAN_DISCHARGED, "Fixed point: replay with the rule at each height equals the fold of `amend`.", "orbit-lang 2162fb2 lines 32, 96 to 100"},
  {"G2", PLAN_DISCHARGED, "No retroactive amendment: a rule certified at h applies from h + 1.", "ratify-lang a2322ef"},
  {"G3", PLAN_DISCHARGED, "Threshold floor: each reachable `Params` has t >= t_min.", "section 5"},
  {"G4", PLAN_ASSUMED, "A certificate needs t distinct members of the committee in force.", "ratify-lang, barter-lang"},
  {"G5", PLAN_DISCHARGED, "An amendment does not change reserves or shares. Exception: the pool close of S8 removes a pool from the set and pays out the residue (PLAN Q-S6-4 (b)).", "section 5"}
};

#define BASE_ROW_COUNT (sizeof BASE_ROWS / sizeof BASE_ROWS[0])
#define LAW_ROW_COUNT (sizeof LAW_ROWS / sizeof LAW_ROWS[0])

size_t plan_base_count(void) { return BASE_ROW_COUNT; }

const PlanBase *plan_base_at(size_t index) {
  return index < BASE_ROW_COUNT ? &BASE_ROWS[index] : NULL;
}

size_t plan_law_count(void) { return LAW_ROW_COUNT; }

const PlanLaw *plan_law_at(size_t index) {
  return index < LAW_ROW_COUNT ? &LAW_ROWS[index] : NULL;
}

const PlanLaw *plan_law_find(const char *id) {
  size_t i;
  for (i = 0; i < LAW_ROW_COUNT; i++) {
    if (strcmp(LAW_ROWS[i].id, id) == 0) return &LAW_ROWS[i];
  }
  return NULL;
}

const char *plan_bucket_name(PlanBucket bucket) {
  switch (bucket) {
    case PLAN_DISCHARGED: return "DISCHARGED";
    case PLAN_ASSUMED: return "ASSUMED";
    case PLAN_AT_TARGET: return "AT_TARGET";
    case PLAN_EXTERNAL: return "EXTERNAL";
  }
  return "";
}
