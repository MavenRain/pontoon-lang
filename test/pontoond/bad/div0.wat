;; pontoond traps on division by zero (f 10 0 -> trap, f 10 2 -> 5).
(module (func (export "f") (param i64 i64) (result i64) local.get 0 local.get 1 i64.div_u))
