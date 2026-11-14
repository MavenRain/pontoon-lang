// pontoon-lang S8c2b: the swap circuit (W/S8c2b-SURVEY.md sec 3). The
// relation is DL swap accept: the PoolRule invariant prOk (keep <= B) and
// the six tests swT1 to swT6 of design sec 4.2 (fn swap_ok). Amounts are
// u64 (an add that does not fit fails, as DL amAdd gives no); products are
// u128 (DL Wide). side 0 orients (x, y) = (asset, credit), side 1 (credit, asset).
// The one public input dig is the digest chain with tag 8 over the 12
// inputs of DL dgSwap. Every hash is hs_msg (t, x, y) =
// hash_2 ([t, hash_2 ([x, y])]), the domain hsMsg.
use poseidon::poseidon::bn254::hash_2;

global TAG_DIG: Field = 8;
global N: u32 = 12;
global B: u128 = 10000;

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

// swap_ok: DL swap accept, the PoolRule invariant prOk (keep <= B) and the
// six tests swT1 to swT6 of design sec 4.2. The swap circuit calls it once,
// the quote circuit twice (qtT7 and qtT8). side 0 orients (x, y) =
// (asset, credit), side 1 (credit, asset).
fn swap_ok(keep: u64, cap: u64, asset: u64, credit: u64, side: u64, dx: u64, e: u64, dy: u64, y2: u64) {
    // PoolRule prOk: keep <= B.
    assert((keep as u128) <= B);
    assert(side <= 1);
    let x = if side == 0 { asset } else { credit };
    let y = if side == 0 { credit } else { asset };
    // 1. x + dx <= cap.
    assert(x + dx <= cap);
    // 2. e B <= dx g.
    let fee = (dx as u128) * (keep as u128);
    assert((e as u128) * B <= fee);
    // 3. dx g < e B + B.
    assert(fee < (e as u128) * B + B);
    // 4. y' + dy = y.
    assert(y2 + dy == y);
    // 5. (x + e) y' >= x y.
    let xe = x + e;
    let lhs = (xe as u128) * (y2 as u128);
    let xy = (x as u128) * (y as u128);
    assert(xy <= lhs);
    // 6. (x + e) y' < x y + (x + e).
    assert(lhs < xy + (xe as u128));
}

fn main(
    dig: pub Field,
    keep: u64,
    cap: u64,
    domain: Field,
    token: Field,
    asset: u64,
    credit: u64,
    shares: Field,
    side: u64,
    dx: u64,
    e: u64,
    dy: u64,
    y2: u64,
) {
    swap_ok(keep, cap, asset, credit, side, dx, e, dy, y2);
    assert(dg([keep as Field, cap as Field, domain, token, asset as Field, credit as Field, shares, side as Field, dx as Field, e as Field, dy as Field, y2 as Field]) == dig);
}

// test/cryptotool.c T2_SWAP_DIG: the chain on the t2_rows swap vector.
#[test]
fn test_dg() {
    assert(dg([5000, 100, 1, 2, 30, 60, 7, 0, 20, 10, 15, 45]) == 0x033334cb582735b5ce88689ad254bce554eb08e792a05aa271956a4a97471153);
}
