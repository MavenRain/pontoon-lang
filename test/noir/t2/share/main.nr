// pontoon-lang S8c2b: the share circuit (W/S8c2b-SURVEY.md sec 3). The
// relation is the gavel stub, DL shStubT: w = id + 2 idx + 3 cm. The one
// public input dig is the digest chain with tag 13 over (id, idx, cm), DL
// dgShare. Every hash is hs_msg (t, x, y) = hash_2 ([t, hash_2 ([x, y])]),
// the domain hsMsg.
use poseidon::poseidon::bn254::hash_2;

global TAG_DIG: Field = 13;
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

fn main(dig: pub Field, id: Field, idx: Field, cm: Field, w: Field) {
    assert(w == id + 2 * idx + 3 * cm);
    assert(dg([id, idx, cm]) == dig);
}

// test/cryptotool.c T2_SHARE_DIG: the chain on (1, 2, 3).
#[test]
fn test_dg() {
    assert(dg([1, 2, 3]) == 0x2201ed753abb882cff63a97f357d1de79e192f662bf7fa8eeb650811533e06a6);
}
