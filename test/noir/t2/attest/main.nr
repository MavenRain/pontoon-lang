// pontoon-lang S8c2b: the attest circuit (W/S8c2b-SURVEY.md sec 3). The
// relation is DL attest accept, with DL atT2x in place of atT2 (the sorted
// nullifier tree, Q-S8c2b-2 (b)). 1. a_height + depth <= tip, else stale. 2.
// The low leaf hs_msg (14, low_value, low_next) with the path gives root,
// low_value < a_null, and a_null < low_next or low_next = 0, else reused
// (B4). The due height (DL atDue) is not an input. The one public input dig
// is the digest chain with tag 9 over the 14 inputs of DL dgAttest. Every
// hash is hs_msg (t, x, y) = hash_2 ([t, hash_2 ([x, y])]), the domain hsMsg.
use poseidon::poseidon::bn254::hash_2;

global TAG_DIG: Field = 9;
global TAG_LEAF: Field = 14;
global TAG_NODE: Field = 4;
global DEPTH: u32 = 4;
global N: u32 = 14;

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

// DL mkRoot, as the elig circuit. bits[i] is the index bit at level i (level
// 0 is the leaf). Bit 0: the current node is the left child. Bit 1: the
// current node is the right child.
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
    depth: u64,
    delay: Field,
    root: Field,
    a_domain: Field,
    a_token: Field,
    a_height: u64,
    a_amount: Field,
    a_to: Field,
    a_null: u64,
    a_dst_domain: Field,
    a_dst_token: Field,
    a_floor: Field,
    tip: u64,
    cur: Field,
    low_value: u64,
    low_next: u64,
    path: [Field; DEPTH],
    bits: [Field; DEPTH],
) {
    // 1. atT1: a sum that does not fit fails in u64, as DL htAdd gives no.
    assert(a_height + depth <= tip);
    // 2. atT2x: the low leaf is a slot of the tree, and a_null is strictly
    // between its values (low_next = 0: a_null is above the last value).
    let leaf = hs_msg(TAG_LEAF, low_value as Field, low_next as Field);
    assert(merkle_root(leaf, path, bits) == root);
    assert(low_value < a_null);
    assert((a_null < low_next) | (low_next == 0));
    assert(dg([depth as Field, delay, root, a_domain, a_token, a_height as Field, a_amount, a_to, a_null as Field, a_dst_domain, a_dst_token, a_floor, tip as Field, cur]) == dig);
}

// DL nfRoot4 on {3, 7, 12} (CT t2_nf_root): the slots (0, 3), (3, 7),
// (7, 12) and (12, 0), then slots 4 to 15 empty (0). z1, z2 and z3 are the
// nodes over empty slots at levels 1, 2 and 3.
#[test]
fn test_nf_root() {
    let s0 = hs_msg(TAG_LEAF, 0, 3);
    let s1 = hs_msg(TAG_LEAF, 3, 7);
    let s2 = hs_msg(TAG_LEAF, 7, 12);
    let s3 = hs_msg(TAG_LEAF, 12, 0);
    let z1 = hs_msg(TAG_NODE, 0, 0);
    let z2 = hs_msg(TAG_NODE, z1, z1);
    let z3 = hs_msg(TAG_NODE, z2, z2);
    let n = hs_msg(TAG_NODE, hs_msg(TAG_NODE, s0, s1), hs_msg(TAG_NODE, s2, s3));
    assert(hs_msg(TAG_NODE, hs_msg(TAG_NODE, n, z2), z3) == 0x133c3160edcc769e00063a9ae3230889000dd52cfbdae42a03ba3f110db1025a);
}

// test/cryptotool.c T2_ATTEST_DIG: the chain on the t2_rows attest vector.
#[test]
fn test_dg() {
    assert(dg([2, 5, 0x133c3160edcc769e00063a9ae3230889000dd52cfbdae42a03ba3f110db1025a, 1, 2, 3, 4, 5, 9, 6, 7, 8, 10, 11]) == 0x2827927e1005ca0f6f247e2bc082ab85453871bb41069bdb4fd57282ba2f4c6a);
}
