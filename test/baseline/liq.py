"""Provider liquidity shares: addLiq and removeLiq.

Python counterpart of test/eval/liq.lang.
"""

from dataclasses import dataclass
from enum import Enum
from typing import Optional

U64_MAX = (1 << 64) - 1
BPS = 10_000


@dataclass(frozen=True)
class Domain:
    raw: int


@dataclass(frozen=True)
class Token:
    raw: int


@dataclass(frozen=True)
class Amount:
    raw: int


@dataclass(frozen=True)
class Shares:
    raw: int


@dataclass(frozen=True)
class Wide:
    raw: int


class Reason(Enum):
    OVER_CAP = 1
    BAD_WITNESS = 2
    BELOW_FLOOR = 3
    REUSED = 4
    SMALL_BATCH = 5
    STALE = 6
    BAD_STATE = 7
    NOT_DUE = 8
    BAD_SHARES = 9
    LAST_SHARE = 10
    BAD_CERT = 11
    BELOW_T_MIN = 12
    BAD_PRICE = 13
    BAD_CLOSE = 14
    NO_DOMAIN = 15


@dataclass(frozen=True)
class Pool:
    domain: Domain
    token: Token
    asset: Amount
    credit: Amount
    shares: Shares


@dataclass(frozen=True)
class PoolRule:
    keep: Amount
    cap: Amount


@dataclass(frozen=True)
class Liquidity:
    asset: Amount
    credit: Amount
    shares: Shares


@dataclass(frozen=True)
class Accept:
    pool: Pool


@dataclass(frozen=True)
class Reject:
    reason: Reason


Verdict = Accept | Reject


def am_add(a: Amount, b: Amount) -> Optional[Amount]:
    total = a.raw + b.raw
    return Amount(total) if total <= U64_MAX else None


def am_sub(a: Amount, b: Amount) -> Amount:
    return Amount(0 if a.raw < b.raw else a.raw - b.raw)


def sh_add(a: Shares, b: Shares) -> Optional[Shares]:
    total = a.raw + b.raw
    return Shares(total) if total <= U64_MAX else None


def sh_sub(a: Shares, b: Shares) -> Shares:
    return Shares(0 if a.raw < b.raw else a.raw - b.raw)


def sh_mul(s: Shares, a: Amount) -> Wide:
    return Wide(s.raw * a.raw)


def pr_make(g: Amount, cap: Amount) -> Optional[PoolRule]:
    return PoolRule(g, cap) if g.raw <= BPS else None


def pool_new(domain: Domain, token: Token, asset: Amount, credit: Amount) -> Pool:
    return Pool(domain, token, asset, credit, Shares(asset.raw))


def cap_ok(x: Amount, dx: Amount, cap: Amount) -> bool:
    nxt = am_add(x, dx)
    return nxt is not None and nxt.raw <= cap.raw


def add_liq(rule: PoolRule, pool: Pool, liq: Liquidity) -> Verdict:
    if not (
        cap_ok(pool.asset, liq.asset, rule.cap)
        and cap_ok(pool.credit, liq.credit, rule.cap)
    ):
        return Reject(Reason.OVER_CAP)
    new_shares = sh_add(pool.shares, liq.shares)
    if new_shares is None:
        return Reject(Reason.OVER_CAP)
    if not (
        sh_mul(liq.shares, pool.asset).raw <= sh_mul(pool.shares, liq.asset).raw
        and sh_mul(liq.shares, pool.credit).raw <= sh_mul(pool.shares, liq.credit).raw
    ):
        return Reject(Reason.BAD_SHARES)
    new_asset = am_add(pool.asset, liq.asset)
    new_credit = am_add(pool.credit, liq.credit)
    return Accept(
        Pool(
            pool.domain,
            pool.token,
            new_asset if new_asset is not None else pool.asset,
            new_credit if new_credit is not None else pool.credit,
            new_shares,
        )
    )


def remove_liq(pool: Pool, liq: Liquidity) -> Verdict:
    if pool.shares.raw <= liq.shares.raw:
        return Reject(Reason.LAST_SHARE)
    if not (
        sh_mul(pool.shares, liq.asset).raw <= sh_mul(liq.shares, pool.asset).raw
        and sh_mul(pool.shares, liq.credit).raw <= sh_mul(liq.shares, pool.credit).raw
    ):
        return Reject(Reason.BAD_SHARES)
    return Accept(
        Pool(
            pool.domain,
            pool.token,
            am_sub(pool.asset, liq.asset),
            am_sub(pool.credit, liq.credit),
            sh_sub(pool.shares, liq.shares),
        )
    )


def lq_why(v: Verdict) -> int:
    if isinstance(v, Accept):
        return 0
    return v.reason.value


def lq_a(v: Verdict) -> int:
    return v.pool.asset.raw if isinstance(v, Accept) else 0


def lq_c(v: Verdict) -> int:
    return v.pool.credit.raw if isinstance(v, Accept) else 0


def lq_s(v: Verdict) -> int:
    return v.pool.shares.raw if isinstance(v, Accept) else 0


def mk_p(a: int, c: int, s: int) -> Pool:
    return Pool(Domain(1), Token(2), Amount(a), Amount(c), Shares(s))


def mk_l(x: int, y: int, s: int) -> Liquidity:
    return Liquidity(Amount(x), Amount(y), Shares(s))


def add_on(cap: int, a: int, c: int, s: int, dx: int, dy: int, ds: int) -> Verdict:
    rule = pr_make(Amount(30), Amount(cap))
    if rule is None:
        return Reject(Reason.BAD_STATE)
    return add_liq(rule, mk_p(a, c, s), mk_l(dx, dy, ds))


def add_why(cap: int, a: int, c: int, s: int, dx: int, dy: int, ds: int) -> int:
    return lq_why(add_on(cap, a, c, s, dx, dy, ds))


def add_a(cap: int, a: int, c: int, s: int, dx: int, dy: int, ds: int) -> int:
    return lq_a(add_on(cap, a, c, s, dx, dy, ds))


def add_c(cap: int, a: int, c: int, s: int, dx: int, dy: int, ds: int) -> int:
    return lq_c(add_on(cap, a, c, s, dx, dy, ds))


def add_s(cap: int, a: int, c: int, s: int, dx: int, dy: int, ds: int) -> int:
    return lq_s(add_on(cap, a, c, s, dx, dy, ds))


def rm_why(a: int, c: int, s: int, ox: int, oy: int, ds: int) -> int:
    return lq_why(remove_liq(mk_p(a, c, s), mk_l(ox, oy, ds)))


def rm_a(a: int, c: int, s: int, ox: int, oy: int, ds: int) -> int:
    return lq_a(remove_liq(mk_p(a, c, s), mk_l(ox, oy, ds)))


def rm_c(a: int, c: int, s: int, ox: int, oy: int, ds: int) -> int:
    return lq_c(remove_liq(mk_p(a, c, s), mk_l(ox, oy, ds)))


def rm_s(a: int, c: int, s: int, ox: int, oy: int, ds: int) -> int:
    return lq_s(remove_liq(mk_p(a, c, s), mk_l(ox, oy, ds)))


def new_s(a: int) -> int:
    return pool_new(Domain(1), Token(2), Amount(a), Amount(7)).shares.raw


def main() -> None:
    rows = [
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
    ]
    for value in rows:
        print(value)


if __name__ == "__main__":
    main()
