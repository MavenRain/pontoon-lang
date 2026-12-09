//! AMM pool swap step and P2 witness sweep.
//! Rust counterpart of test/eval/pool.lang.
#![allow(dead_code)]

const BPS: Amount = Amount(10_000);

#[derive(Clone, Copy, PartialEq, Eq)]
struct Domain(u64);

#[derive(Clone, Copy, PartialEq, Eq)]
struct Token(u64);

#[derive(Clone, Copy, PartialEq, Eq, PartialOrd, Ord)]
struct Amount(u64);

impl Amount {
    fn raw(self) -> u64 {
        self.0
    }

    fn checked_add(self, rhs: Self) -> Option<Self> {
        self.0.checked_add(rhs.0).map(Self)
    }

    fn mul_wide(self, rhs: Self) -> Wide {
        Wide(u128::from(self.0) * u128::from(rhs.0))
    }

    fn widen(self) -> Wide {
        Wide(u128::from(self.0))
    }
}

#[derive(Clone, Copy, PartialEq, Eq)]
struct Shares(u64);

#[derive(Clone, Copy, PartialEq, Eq, PartialOrd, Ord)]
struct Wide(u128);

impl Wide {
    fn checked_add(self, rhs: Self) -> Option<Self> {
        self.0.checked_add(rhs.0).map(Self)
    }
}

#[derive(Clone, Copy, PartialEq, Eq)]
enum Side {
    AssetIn,
    CreditIn,
}

#[derive(Clone, Copy, PartialEq, Eq)]
enum Reason {
    OverCap,
    BadWitness,
    BelowFloor,
    Reused,
    SmallBatch,
    Stale,
    BadState,
    NotDue,
    BadShares,
    LastShare,
    BadCert,
    BelowTMin,
    BadPrice,
    BadClose,
    NoDomain,
}

impl Reason {
    fn code(self) -> u64 {
        match self {
            Self::OverCap => 1,
            Self::BadWitness => 2,
            Self::BelowFloor => 3,
            Self::Reused => 4,
            Self::SmallBatch => 5,
            Self::Stale => 6,
            Self::BadState => 7,
            Self::NotDue => 8,
            Self::BadShares => 9,
            Self::LastShare => 10,
            Self::BadCert => 11,
            Self::BelowTMin => 12,
            Self::BadPrice => 13,
            Self::BadClose => 14,
            Self::NoDomain => 15,
        }
    }
}

#[derive(Clone, Copy)]
struct Pool {
    domain: Domain,
    token: Token,
    asset: Amount,
    credit: Amount,
    shares: Shares,
}

impl Pool {
    fn new(domain: Domain, token: Token, asset: Amount, credit: Amount, shares: Shares) -> Self {
        Self {
            domain,
            token,
            asset,
            credit,
            shares,
        }
    }

    fn side_x(self, side: Side) -> Amount {
        match side {
            Side::AssetIn => self.asset,
            Side::CreditIn => self.credit,
        }
    }

    fn side_y(self, side: Side) -> Amount {
        match side {
            Side::AssetIn => self.credit,
            Side::CreditIn => self.asset,
        }
    }

    fn place(self, side: Side, x2: Amount, y2: Amount) -> Self {
        match side {
            Side::AssetIn => Self::new(self.domain, self.token, x2, y2, self.shares),
            Side::CreditIn => Self::new(self.domain, self.token, y2, x2, self.shares),
        }
    }
}

#[derive(Clone, Copy)]
struct PoolRule {
    keep: Amount,
    cap: Amount,
}

impl PoolRule {
    fn make(keep: Amount, cap: Amount) -> Option<Self> {
        if keep <= BPS {
            Some(Self { keep, cap })
        } else {
            None
        }
    }
}

#[derive(Clone, Copy)]
struct Swap {
    side: Side,
    dx: Amount,
    net: Amount,
    out: Amount,
    new_y: Amount,
}

#[derive(Clone, Copy)]
enum Verdict<T> {
    Accept(T),
    Reject(Reason),
}

fn sw_cap_ok(x: Amount, dx: Amount, cap: Amount) -> bool {
    x.checked_add(dx).is_some_and(|sum| sum <= cap)
}

fn sw_fee_lo_ok(dx: Amount, e: Amount, g: Amount) -> bool {
    e.mul_wide(BPS) <= dx.mul_wide(g)
}

fn sw_fee_hi_ok(dx: Amount, e: Amount, g: Amount) -> bool {
    e.mul_wide(BPS)
        .checked_add(BPS.widen())
        .is_some_and(|upper| dx.mul_wide(g) < upper)
}

fn sw_sum_ok(y: Amount, dy: Amount, y2: Amount) -> bool {
    y2.checked_add(dy).is_some_and(|sum| sum == y)
}

fn sw_prod_lo_ok(x: Amount, y: Amount, e: Amount, y2: Amount) -> bool {
    x.checked_add(e)
        .is_some_and(|xe| x.mul_wide(y) <= xe.mul_wide(y2))
}

fn sw_prod_hi_ok(x: Amount, y: Amount, e: Amount, y2: Amount) -> bool {
    x.checked_add(e)
        .and_then(|xe| x.mul_wide(y).checked_add(xe.widen()).map(|upper| (xe, upper)))
        .is_some_and(|(xe, upper)| xe.mul_wide(y2) < upper)
}

fn swap(rule: PoolRule, pool: Pool, sw: Swap) -> Verdict<Pool> {
    let x = pool.side_x(sw.side);
    let y = pool.side_y(sw.side);
    if !sw_cap_ok(x, sw.dx, rule.cap) {
        Verdict::Reject(Reason::OverCap)
    } else if !sw_fee_lo_ok(sw.dx, sw.net, rule.keep)
        || !sw_fee_hi_ok(sw.dx, sw.net, rule.keep)
        || !sw_sum_ok(y, sw.out, sw.new_y)
        || !sw_prod_lo_ok(x, y, sw.net, sw.new_y)
        || !sw_prod_hi_ok(x, y, sw.net, sw.new_y)
    {
        Verdict::Reject(Reason::BadWitness)
    } else {
        let placed_x = x.checked_add(sw.dx).unwrap_or(x);
        Verdict::Accept(pool.place(sw.side, placed_x, sw.new_y))
    }
}

fn mk_pool(a: u64, c: u64) -> Pool {
    Pool::new(Domain(1), Token(2), Amount(a), Amount(c), Shares(a))
}

fn step_on(
    side: Side,
    g: u64,
    cap: u64,
    a: u64,
    c: u64,
    dx: u64,
    e: u64,
    dy: u64,
    y2: u64,
) -> Verdict<Pool> {
    let sw = Swap {
        side,
        dx: Amount(dx),
        net: Amount(e),
        out: Amount(dy),
        new_y: Amount(y2),
    };
    PoolRule::make(Amount(g), Amount(cap))
        .map_or(Verdict::Reject(Reason::Stale), |rule| swap(rule, mk_pool(a, c), sw))
}

fn why(v: Verdict<Pool>) -> u64 {
    match v {
        Verdict::Accept(_) => 0,
        Verdict::Reject(reason) => reason.code(),
    }
}

fn new_a(v: Verdict<Pool>) -> u64 {
    match v {
        Verdict::Accept(pool) => pool.asset.raw(),
        Verdict::Reject(_) => 0,
    }
}

fn new_c(v: Verdict<Pool>) -> u64 {
    match v {
        Verdict::Accept(pool) => pool.credit.raw(),
        Verdict::Reject(_) => 0,
    }
}

fn buy_why(g: u64, cap: u64, a: u64, c: u64, dx: u64, e: u64, dy: u64, y2: u64) -> u64 {
    why(step_on(Side::AssetIn, g, cap, a, c, dx, e, dy, y2))
}

fn buy_a(g: u64, cap: u64, a: u64, c: u64, dx: u64, e: u64, dy: u64, y2: u64) -> u64 {
    new_a(step_on(Side::AssetIn, g, cap, a, c, dx, e, dy, y2))
}

fn buy_c(g: u64, cap: u64, a: u64, c: u64, dx: u64, e: u64, dy: u64, y2: u64) -> u64 {
    new_c(step_on(Side::AssetIn, g, cap, a, c, dx, e, dy, y2))
}

fn sell_why(g: u64, cap: u64, a: u64, c: u64, dx: u64, e: u64, dy: u64, y2: u64) -> u64 {
    why(step_on(Side::CreditIn, g, cap, a, c, dx, e, dy, y2))
}

fn sell_a(g: u64, cap: u64, a: u64, c: u64, dx: u64, e: u64, dy: u64, y2: u64) -> u64 {
    new_a(step_on(Side::CreditIn, g, cap, a, c, dx, e, dy, y2))
}

fn sell_c(g: u64, cap: u64, a: u64, c: u64, dx: u64, e: u64, dy: u64, y2: u64) -> u64 {
    new_c(step_on(Side::CreditIn, g, cap, a, c, dx, e, dy, y2))
}

fn rule_ok(g: u64, cap: u64) -> u64 {
    if PoolRule::make(Amount(g), Amount(cap)).is_some() {
        1
    } else {
        0
    }
}

fn is_accept(v: Verdict<Pool>) -> bool {
    match v {
        Verdict::Accept(_) => true,
        Verdict::Reject(_) => false,
    }
}

fn wits(rule: PoolRule, pool: Pool, dx: Amount) -> u64 {
    (0u64..=4).fold(0u64, |acc_e, e| {
        (0u64..=4).fold(acc_e, |acc_dy, dy| {
            (0u64..=4).fold(acc_dy, |acc, y2| {
                let sw = Swap {
                    side: Side::AssetIn,
                    dx,
                    net: Amount(e),
                    out: Amount(dy),
                    new_y: Amount(y2),
                };
                if is_accept(swap(rule, pool, sw)) {
                    acc.saturating_add(1)
                } else {
                    acc
                }
            })
        })
    })
}

fn p2_sweep(g: u64) -> u64 {
    PoolRule::make(Amount(g), Amount(1000)).map_or(0, |rule| {
        (1u64..=4).fold(0u64, |acc_x, x| {
            (1u64..=4).fold(acc_x, |acc_y, y| {
                let pool = Pool::new(Domain(1), Token(2), Amount(x), Amount(y), Shares(1));
                (0u64..=4).fold(acc_y, |acc, dx| {
                    if wits(rule, pool, Amount(dx)) == 1 {
                        acc.saturating_add(1)
                    } else {
                        acc
                    }
                })
            })
        })
    })
}

fn main() {
    let rows = [
        buy_why(9970, 1000000, 1000, 1000, 100, 99, 90, 910),
        buy_a(9970, 1000000, 1000, 1000, 100, 99, 90, 910),
        buy_c(9970, 1000000, 1000, 1000, 100, 99, 90, 910),
        sell_why(9970, 1000000, 1000, 2000, 100, 99, 47, 953),
        sell_a(9970, 1000000, 1000, 2000, 100, 99, 47, 953),
        sell_c(9970, 1000000, 1000, 2000, 100, 99, 47, 953),
        buy_why(9970, 1100, 1000, 1000, 100, 99, 90, 910),
        buy_why(9970, 1099, 1000, 1000, 100, 99, 90, 910),
        buy_why(9970, 1000000, 1000, 1000, 100, 100, 90, 910),
        buy_why(9970, 1000000, 1000, 1000, 100, 98, 90, 910),
        buy_why(9970, 1000000, 1000, 1000, 100, 99, 91, 910),
        buy_why(9970, 1000000, 1000, 1000, 100, 99, 91, 909),
        buy_why(9970, 1000000, 1000, 1000, 100, 99, 89, 911),
        rule_ok(10000, 5),
        rule_ok(10001, 5),
        p2_sweep(9970),
        p2_sweep(5000),
        p2_sweep(10000),
    ];
    rows.iter().for_each(|value| println!("{value}"));
}
