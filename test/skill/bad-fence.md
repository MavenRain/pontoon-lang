### G1

File: test/check/read-amount.lang

```lang
-- S5 (Q-S5-2 (a)): a guest program reads Amount by a projection.
def f : (a : Amount) -> Amount := fun (a : Amount) => amountOf (amountNat a)
```

`build/langc --kit check test/check/read-amount.lang` gives:

```text
ok
```extra

The exit code is 0.

### G2

File: test/check/read-amount.lang

```lang
-- S5 (Q-S5-2 (a)): a guest program reads Amount by a projection.
def f : (a : Amount) -> Amount := fun (a : Amount) => amountOf (amountNat a)
```extra
