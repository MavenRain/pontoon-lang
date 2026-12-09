"""AMM pool swap step and P2 witness sweep.

Python counterpart of test/eval/pool.lang.
"""

from dataclasses import dataclass
from enum import Enum
from typing import Optional

U64_MAX = (1 << 64) - 1
U128_MAX = (1 << 128) - 1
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


class Side(Enum):
    ASSET_IN = 0
    CREDIT_IN = 1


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
class Swap:
    side: Side
    dx: Amount
    net: Amount
    out: Amount
    new_y: Amount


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


def am_mul(a: Amount, b: Amount) -> Wide:
    return Wide(a.raw * b.raw)


def am_wide(a: Amount) -> Wide:
    return Wide(a.raw)


def wd_add(v: Wide, w: Wide) -> Optional[Wide]:
    total = v.raw + w.raw
    return Wide(total) if total <= U128_MAX else None


def pr_make(g: Amount, cap: Amount) -> Optional[PoolRule]:
    return PoolRule(g, cap) if g.raw <= BPS else None


def sw_x(pool: Pool, side: Side) -> Amount:
    return pool.asset if side is Side.ASSET_IN else pool.credit


def sw_y(pool: Pool, side: Side) -> Amount:
    return pool.credit if side is Side.ASSET_IN else pool.asset


def sw_cap_ok(x: Amount, dx: Amount, cap: Amount) -> bool:
    nxt = am_add(x, dx)
    return nxt is not None and nxt.raw <= cap.raw


def sw_fee_lo_ok(dx: Amount, e: Amount, g: Amount) -> bool:
    return am_mul(e, Amount(BPS)).raw <= am_mul(dx, g).raw


def sw_fee_hi_ok(dx: Amount, e: Amount, g: Amount) -> bool:
    upper = wd_add(am_mul(e, Amount(BPS)), am_wide(Amount(BPS)))
    return upper is not None and am_mul(dx, g).raw < upper.raw


def sw_sum_ok(y: Amount, dy: Amount, y2: Amount) -> bool:
    total = am_add(y2, dy)
    return total is not None and total.raw == y.raw


def sw_prod_lo_ok(x: Amount, y: Amount, e: Amount, y2: Amount) -> bool:
    xe = am_add(x, e)
    return xe is not None and am_mul(x, y).raw <= am_mul(xe, y2).raw


def sw_prod_hi_ok(x: Amount, y: Amount, e: Amount, y2: Amount) -> bool:
    xe = am_add(x, e)
    if xe is None:
        return False
    upper = wd_add(am_mul(x, y), am_wide(xe))
    return upper is not None and am_mul(xe, y2).raw < upper.raw


def sw_place(pool: Pool, side: Side, x2: Amount, y2: Amount) -> Pool:
    if side is Side.ASSET_IN:
        return Pool(pool.domain, pool.token, x2, y2, pool.shares)
    return Pool(pool.domain, pool.token, y2, x2, pool.shares)


def swap(rule: PoolRule, pool: Pool, sw: Swap) -> Verdict:
    x = sw_x(pool, sw.side)
    y = sw_y(pool, sw.side)
    if not sw_cap_ok(x, sw.dx, rule.cap):
        return Reject(Reason.OVER_CAP)
    if not sw_fee_lo_ok(sw.dx, sw.net, rule.keep):
        return Reject(Reason.BAD_WITNESS)
    if not sw_fee_hi_ok(sw.dx, sw.net, rule.keep):
        return Reject(Reason.BAD_WITNESS)
    if not sw_sum_ok(y, sw.out, sw.new_y):
        return Reject(Reason.BAD_WITNESS)
    if not sw_prod_lo_ok(x, y, sw.net, sw.new_y):
        return Reject(Reason.BAD_WITNESS)
    if not sw_prod_hi_ok(x, y, sw.net, sw.new_y):
        return Reject(Reason.BAD_WITNESS)
    x2 = am_add(x, sw.dx)
    placed_x = x2 if x2 is not None else x
    return Accept(sw_place(pool, sw.side, placed_x, sw.new_y))


def mk_pool(a: int, c: int) -> Pool:
    return Pool(Domain(1), Token(2), Amount(a), Amount(c), Shares(a))


def step_on(
    side: Side,
    g: int,
    cap: int,
    a: int,
    c: int,
    dx: int,
    e: int,
    dy: int,
    y2: int,
) -> Verdict:
    rule = pr_make(Amount(g), Amount(cap))
    if rule is None:
        return Reject(Reason.STALE)
    sw = Swap(side, Amount(dx), Amount(e), Amount(dy), Amount(y2))
    return swap(rule, mk_pool(a, c), sw)


def why(v: Verdict) -> int:
    if isinstance(v, Accept):
        return 0
    return v.reason.value


def new_a(v: Verdict) -> int:
    return v.pool.asset.raw if isinstance(v, Accept) else 0


def new_c(v: Verdict) -> int:
    return v.pool.credit.raw if isinstance(v, Accept) else 0


def buy_why(g: int, cap: int, a: int, c: int, dx: int, e: int, dy: int, y2: int) -> int:
    return why(step_on(Side.ASSET_IN, g, cap, a, c, dx, e, dy, y2))


def buy_a(g: int, cap: int, a: int, c: int, dx: int, e: int, dy: int, y2: int) -> int:
    return new_a(step_on(Side.ASSET_IN, g, cap, a, c, dx, e, dy, y2))


def buy_c(g: int, cap: int, a: int, c: int, dx: int, e: int, dy: int, y2: int) -> int:
    return new_c(step_on(Side.ASSET_IN, g, cap, a, c, dx, e, dy, y2))


def sell_why(g: int, cap: int, a: int, c: int, dx: int, e: int, dy: int, y2: int) -> int:
    return why(step_on(Side.CREDIT_IN, g, cap, a, c, dx, e, dy, y2))


def sell_a(g: int, cap: int, a: int, c: int, dx: int, e: int, dy: int, y2: int) -> int:
    return new_a(step_on(Side.CREDIT_IN, g, cap, a, c, dx, e, dy, y2))


def sell_c(g: int, cap: int, a: int, c: int, dx: int, e: int, dy: int, y2: int) -> int:
    return new_c(step_on(Side.CREDIT_IN, g, cap, a, c, dx, e, dy, y2))


def rule_ok(g: int, cap: int) -> int:
    return 1 if pr_make(Amount(g), Amount(cap)) is not None else 0


def wits(rule: PoolRule, pool: Pool, dx: Amount) -> int:
    count = 0
    for e in range(5):
        for dy in range(5):
            for y2 in range(5):
                sw = Swap(Side.ASSET_IN, dx, Amount(e), Amount(dy), Amount(y2))
                if isinstance(swap(rule, pool, sw), Accept):
                    count += 1
    return count


def p2_sweep(g: int) -> int:
    rule = pr_make(Amount(g), Amount(1000))
    if rule is None:
        return 0
    total = 0
    for x in range(1, 5):
        for y in range(1, 5):
            pool = Pool(Domain(1), Token(2), Amount(x), Amount(y), Shares(1))
            for dx in range(5):
                if wits(rule, pool, Amount(dx)) == 1:
                    total += 1
    return total


def main() -> None:
    rows = [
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
    ]
    for value in rows:
        print(value)


if __name__ == "__main__":
    main()
