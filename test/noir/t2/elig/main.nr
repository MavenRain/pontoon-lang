// pontoon-lang S8c2b: the eligibility circuit (W/S8c2b-SURVEY.md secs 1
// and 4). It is the gavel S8b elig circuit (test/noir/elig) with the digest
// statement: the one public input dig is the digest chain with tag 12 over
// (root_s, hu, cm), DL dgElig, thus root_s, hu and cm are witness here.
// DL eligT: rho_u = blRho, auc_id = blId, a_u = blWeight, tx = blVote.
// Every hash is hs_msg (t, x, y) = hash_2 ([t, hash_2 ([x, y])]), the domain
// hsMsg.
use poseidon::poseidon::bn254::hash_2;

global TAG_DIG: Field = 12;
global TAG_LEAF: Field = 3;
global TAG_NODE: Field = 4;
global TAG_HANDLE: Field = 5;
global TAG_COMMIT: Field = 6;
global TAG_SECRET: Field = 7;
global DEPTH: u32 = 8;
global N: u32 = 3;

fn hs_msg(t: Field, x: Field, y: Field) -> Field {
    hash_2([t, hash_2([x, y])])
}

// The digest chain (survey sec 4): d1 = hs_msg (tag, v1, v2), then
// d(i+1) = hs_msg (d(i), v(2i+1), v(2i+2)); an odd last input pairs with 0.
fn dg(v: [Field; N]) -> Field {
    let mut d = TAG_DIG;
    for i in 0..N / 2 {
        d = hs_msg(d, v[2 * i], v[2 * i + 1]);
    }
    if N % 2 == 1 {
        d = hs_msg(d, v[N - 1], 0);
    }
    d
}

// bits[i] is the index bit at level i (level 0 is the leaf). Bit 0: the
// current node is the left child. Bit 1: the current node is the right child.
fn merkle_root(leaf: Field, path: [Field; DEPTH], bits: [Field; DEPTH]) -> Field {
    let mut cur = leaf;
    for i in 0..DEPTH {
        let b = bits[i];
        assert(b * (1 - b) == 0);
        let sib = path[i];
        let left = cur + b * (sib - cur);
        let right = sib + b * (cur - sib);
        cur = hs_msg(TAG_NODE, left, right);
    }
    cur
}

fn main(
    dig: pub Field,
    root_s: Field,
    hu: Field,
    cm: Field,
    rho_u: Field,
    auc_id: Field,
    a_u: Field,
    path: [Field; DEPTH],
    bits: [Field; DEPTH],
    tx: Field,
) {
    let c_u = hs_msg(TAG_SECRET, rho_u, 0);
    let leaf = hs_msg(TAG_LEAF, a_u, c_u);
    assert(merkle_root(leaf, path, bits) == root_s);
    assert(hs_msg(TAG_HANDLE, rho_u, auc_id) == hu);
    assert(hs_msg(TAG_COMMIT, tx, c_u) == cm);
    assert(dg([root_s, hu, cm]) == dig);
}

// The domain KAT (test/cryptotool.c PS_KAT): circomlib Poseidon([1, 2]).
#[test]
fn test_poseidon_kat() {
    assert(hash_2([1, 2]) == 0x115cc0f5e7d690413df64c6b9662e9cf2a3617f2743245519e19607a4417189a);
}
