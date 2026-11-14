// pontoon-lang S8c2b: the quote circuit (W/S8c2b-SURVEY.md sec 3). The
// relation is DL quote accept: the tests qtT1 to qtT9. The state is 2
// words (tag, out): (0, 0) for mvAttested. Heights and amounts that DL
// compares are u64. qtT7 and qtT8 are the two swap legs: swap_ok on (rs,
// ps, the source leg) and on (rd, pd, the destination leg). The one public
// input dig is the digest chain with tag 10 over the 37 inputs of DL
// dgQuote (N is odd: the last input pairs with 0, DL feZero). Every hash
// is hs_msg (t, x, y) = hash_2 ([t, hash_2 ([x, y])]), the domain hsMsg.
use poseidon::poseidon::bn254::hash_2;

global TAG_DIG: Field = 10;
global N: u32 = 37;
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
    rs_keep: u64,
    rs_cap: u64,
    rd_keep: u64,
    rd_cap: u64,
    s_domain: Field,
    s_token: Field,
    s_asset: u64,
    s_credit: u64,
    s_shares: Field,
    d_domain: Field,
    d_token: Field,
    d_asset: u64,
    d_credit: u64,
    d_shares: Field,
    a_domain: Field,
    a_token: Field,
    a_height: Field,
    a_amount: u64,
    a_to: Field,
    a_null: Field,
    a_dst_domain: Field,
    a_dst_token: Field,
    a_floor: u64,
    tag: Field,
    out: Field,
    due: u64,
    s_side: u64,
    s_in: u64,
    s_net: u64,
    s_out: u64,
    s_new: u64,
    d_side: u64,
    d_in: u64,
    d_net: u64,
    d_out: u64,
    d_new: u64,
    cur: u64,
) {
    // 1. The state is mvAttested, else badState.
    assert(tag == 0);
    assert(out == 0);
    // 2. cur < due, else stale.
    assert(cur < due);
    // 3. The pools are at the source and the destination of the attestation.
    assert(s_domain == a_domain);
    assert(s_token == a_token);
    assert(d_domain == a_dst_domain);
    assert(d_token == a_dst_token);
    // 4. The source leg is assetIn (side 0), the destination leg creditIn (side 1).
    assert(s_side == 0);
    assert(d_side == 1);
    // 5. The source input is the attested amount.
    assert(s_in == a_amount);
    // 6. The credit link (B2): the destination input is the source output.
    assert(d_in == s_out);
    // 7 and 8. The two swap legs.
    swap_ok(rs_keep, rs_cap, s_asset, s_credit, s_side, s_in, s_net, s_out, s_new);
    swap_ok(rd_keep, rd_cap, d_asset, d_credit, d_side, d_in, d_net, d_out, d_new);
    // 9. floor <= the destination output, else belowFloor.
    assert(a_floor <= d_out);
    assert(dg([rs_keep as Field, rs_cap as Field, rd_keep as Field, rd_cap as Field, s_domain, s_token, s_asset as Field, s_credit as Field, s_shares, d_domain, d_token, d_asset as Field, d_credit as Field, d_shares, a_domain, a_token, a_height, a_amount as Field, a_to, a_null, a_dst_domain, a_dst_token, a_floor as Field, tag, out, due as Field, s_side as Field, s_in as Field, s_net as Field, s_out as Field, s_new as Field, d_side as Field, d_in as Field, d_net as Field, d_out as Field, d_new as Field, cur as Field]) == dig);
}

// test/cryptotool.c T2_QUOTE_DIG: the chain on the t2_rows quote vector.
#[test]
fn test_dg() {
    assert(dg([5000, 100, 5000, 100, 1, 2, 30, 60, 7, 6, 7, 84, 35, 9, 1, 2, 3, 20, 5, 9, 6, 7, 12, 0, 0, 20, 0, 20, 10, 15, 45, 1, 15, 7, 14, 70, 11]) == 0x02da8ff701a9c5c8c63d61f4bfcea5704043d1eaa7760f642cdd381f30a9e0eb);
}
