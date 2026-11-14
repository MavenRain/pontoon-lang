// pontoon-lang S8c2b: the relref circuit (W/S8c2b-SURVEY.md sec 3). The
// relation is DL release accept (mode 0: state mvQuoted, any height) or DL
// refund accept (mode 1: state mvAttested and due <= cur). The state is 2
// words (tag, out): (0, 0) for mvAttested, (1, out) for mvQuoted out. The
// one public input dig is the digest chain with tag 11 over the 14 inputs
// of DL dgRelref. Every hash is hs_msg (t, x, y) =
// hash_2 ([t, hash_2 ([x, y])]), the domain hsMsg.
use poseidon::poseidon::bn254::hash_2;

global TAG_DIG: Field = 11;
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

fn main(
    dig: pub Field,
    mode: Field,
    a_domain: Field,
    a_token: Field,
    a_height: Field,
    a_amount: Field,
    a_to: Field,
    a_null: Field,
    a_dst_domain: Field,
    a_dst_token: Field,
    a_floor: Field,
    tag: Field,
    out: Field,
    due: u64,
    cur: u64,
) {
    assert(mode * (mode - 1) == 0);
    assert(tag * (tag - 1) == 0);
    // mvAttested is the word pair (0, 0).
    assert((1 - tag) * out == 0);
    if mode == 0 {
        // release: mvQuoted out, else badState.
        assert(tag == 1);
    } else {
        // refund: mvAttested (else badState) and due <= cur (else notDue).
        assert(tag == 0);
        assert(due <= cur);
    }
    assert(dg([mode, a_domain, a_token, a_height, a_amount, a_to, a_null, a_dst_domain, a_dst_token, a_floor, tag, out, due as Field, cur as Field]) == dig);
}

// test/cryptotool.c T2_RELREF_DIG: the chain on the t2_rows relref vector.
#[test]
fn test_dg() {
    assert(dg([0, 1, 2, 3, 20, 5, 9, 6, 7, 12, 1, 14, 20, 11]) == 0x0e35964b7cd3a54cb66cbb36353a243bfcc14270a7fef20fa2556f0dbc03631b);
}
