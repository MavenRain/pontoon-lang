//! Provider liquidity shares: addLiq and removeLiq.
//! Rust counterpart of test/eval/liq.lang.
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

    fn saturating_sub(self, rhs: Self) -> Self {
        Self(self.0.saturating_sub(rhs.0))
    }
}

#[derive(Clone, Copy, PartialEq, Eq, PartialOrd, Ord)]
struct Shares(u64);

impl Shares {
    fn raw(self) -> u64 {
        self.0
    }

    fn checked_add(self, rhs: Self) -> Option<Self> {
        self.0.checked_add(rhs.0).map(Self)
    }

    fn saturating_sub(self, rhs: Self) -> Self {
        Self(self.0.saturating_sub(rhs.0))
    }

    fn mul_amount(self, rhs: Amount) -> Wide {
        Wide(u128::from(self.0) * u128::from(rhs.raw()))
    }
}

#[derive(Clone, Copy, PartialEq, Eq, PartialOrd, Ord)]
struct Wide(u128);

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

    fn fresh(domain: Domain, token: Token, asset: Amount, credit: Amount) -> Self {
        Self::new(domain, token, asset, credit, Shares(asset.raw()))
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
struct Liquidity {
    asset: Amount,
    credit: Amount,
    shares: Shares,
}

#[derive(Clone, Copy)]
enum Verdict<T> {
    Accept(T),
    Reject(Reason),
}

fn cap_ok(x: Amount, dx: Amount, cap: Amount) -> bool {
    x.checked_add(dx).is_some_and(|sum| sum <= cap)
}

fn add_liq(rule: PoolRule, pool: Pool, liq: Liquidity) -> Verdict<Pool> {
    if !cap_ok(pool.asset, liq.asset, rule.cap) || !cap_ok(pool.credit, liq.credit, rule.cap) {
        Verdict::Reject(Reason::OverCap)
    } else {
        pool.shares
            .checked_add(liq.shares)
            .map_or(Verdict::Reject(Reason::OverCap), |new_shares| {
                if liq.shares.mul_amount(pool.asset) <= pool.shares.mul_amount(liq.asset)
                    && liq.shares.mul_amount(pool.credit) <= pool.shares.mul_amount(liq.credit)
                {
                    let new_asset = pool.asset.checked_add(liq.asset).unwrap_or(pool.asset);
                    let new_credit = pool.credit.checked_add(liq.credit).unwrap_or(pool.credit);
                    Verdict::Accept(Pool::new(
                        pool.domain,
                        pool.token,
                        new_asset,
                        new_credit,
                        new_shares,
                    ))
                } else {
                    Verdict::Reject(Reason::BadShares)
                }
            })
    }
}

fn remove_liq(pool: Pool, liq: Liquidity) -> Verdict<Pool> {
    if pool.shares <= liq.shares {
        Verdict::Reject(Reason::LastShare)
    } else if pool.shares.mul_amount(liq.asset) <= liq.shares.mul_amount(pool.asset)
        && pool.shares.mul_amount(liq.credit) <= liq.shares.mul_amount(pool.credit)
    {
        Verdict::Accept(Pool::new(
            pool.domain,
            pool.token,
            pool.asset.saturating_sub(liq.asset),
            pool.credit.saturating_sub(liq.credit),
            pool.shares.saturating_sub(liq.shares),
        ))
    } else {
        Verdict::Reject(Reason::BadShares)
    }
}

fn lq_why(v: Verdict<Pool>) -> u64 {
    match v {
        Verdict::Accept(_) => 0,
        Verdict::Reject(reason) => reason.code(),
    }
}

fn lq_a(v: Verdict<Pool>) -> u64 {
    match v {
        Verdict::Accept(pool) => pool.asset.raw(),
        Verdict::Reject(_) => 0,
    }
}

fn lq_c(v: Verdict<Pool>) -> u64 {
    match v {
        Verdict::Accept(pool) => pool.credit.raw(),
        Verdict::Reject(_) => 0,
    }
}

fn lq_s(v: Verdict<Pool>) -> u64 {
    match v {
        Verdict::Accept(pool) => pool.shares.raw(),
        Verdict::Reject(_) => 0,
    }
}

fn mk_p(a: u64, c: u64, s: u64) -> Pool {
    Pool::new(Domain(1), Token(2), Amount(a), Amount(c), Shares(s))
}

fn mk_l(x: u64, y: u64, s: u64) -> Liquidity {
    Liquidity {
        asset: Amount(x),
        credit: Amount(y),
        shares: Shares(s),
    }
}

fn add_on(cap: u64, a: u64, c: u64, s: u64, dx: u64, dy: u64, ds: u64) -> Verdict<Pool> {
    PoolRule::make(Amount(30), Amount(cap)).map_or(
        Verdict::Reject(Reason::BadState),
        |rule| add_liq(rule, mk_p(a, c, s), mk_l(dx, dy, ds)),
    )
}

fn add_why(cap: u64, a: u64, c: u64, s: u64, dx: u64, dy: u64, ds: u64) -> u64 {
    lq_why(add_on(cap, a, c, s, dx, dy, ds))
}

fn add_a(cap: u64, a: u64, c: u64, s: u64, dx: u64, dy: u64, ds: u64) -> u64 {
    lq_a(add_on(cap, a, c, s, dx, dy, ds))
}

fn add_c(cap: u64, a: u64, c: u64, s: u64, dx: u64, dy: u64, ds: u64) -> u64 {
    lq_c(add_on(cap, a, c, s, dx, dy, ds))
}

fn add_s(cap: u64, a: u64, c: u64, s: u64, dx: u64, dy: u64, ds: u64) -> u64 {
    lq_s(add_on(cap, a, c, s, dx, dy, ds))
}

fn rm_why(a: u64, c: u64, s: u64, ox: u64, oy: u64, ds: u64) -> u64 {
    lq_why(remove_liq(mk_p(a, c, s), mk_l(ox, oy, ds)))
}

fn rm_a(a: u64, c: u64, s: u64, ox: u64, oy: u64, ds: u64) -> u64 {
    lq_a(remove_liq(mk_p(a, c, s), mk_l(ox, oy, ds)))
}

fn rm_c(a: u64, c: u64, s: u64, ox: u64, oy: u64, ds: u64) -> u64 {
    lq_c(remove_liq(mk_p(a, c, s), mk_l(ox, oy, ds)))
}

fn rm_s(a: u64, c: u64, s: u64, ox: u64, oy: u64, ds: u64) -> u64 {
    lq_s(remove_liq(mk_p(a, c, s), mk_l(ox, oy, ds)))
}

fn new_s(a: u64) -> u64 {
    Pool::fresh(Domain(1), Token(2), Amount(a), Amount(7))
        .shares
        .raw()
}

fn main() {
    let rows = [
        new_s(500),
        add_why(100000, 1000, 2000, 1000, 100, 200, 100),
        add_a(100000, 1000, 2000, 1000, 100, 200, 100),
        add_c(100000, 1000, 2000, 1000, 100, 200, 100),
        add_s(100000, 1000, 2000, 1000, 100, 200, 100),
        add_why(100000, 1000, 2000, 1000, 100, 200, 101),
        add_why(100000, 1000, 2000, 1000, 100, 199, 100),
        add_why(1050, 1000, 2000, 1000, 100, 200, 100),
        add_why(2100, 1000, 2000, 1000, 100, 200, 100),
        add_why(100000, 1000, 2000, 1000, 101, 202, 100),
        add_a(100000, 1000, 2000, 1000, 101, 202, 100),
        add_s(100000, 1000, 2000, 1000, 101, 202, 100),
        rm_why(1000, 2000, 1000, 100, 200, 100),
        rm_a(1000, 2000, 1000, 100, 200, 100),
        rm_c(1000, 2000, 1000, 100, 200, 100),
        rm_s(1000, 2000, 1000, 100, 200, 100),
        rm_why(1000, 2000, 1000, 101, 200, 100),
        rm_why(1000, 2000, 1000, 100, 201, 100),
        rm_why(1000, 2000, 1000, 1000, 2000, 1000),
        rm_why(1000, 2000, 1000, 999, 1998, 999),
        rm_a(1000, 2000, 1000, 999, 1998, 999),
        rm_c(1000, 2000, 1000, 999, 1998, 999),
        rm_s(1000, 2000, 1000, 999, 1998, 999),
        rm_a(1000, 2000, 1000, 99, 199, 100),
    ];
    rows.iter().for_each(|value| println!("{value}"));
}
