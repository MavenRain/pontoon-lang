;; pontoond traps on out-of-bounds memory load (f 65532 -> trap, f 65528 -> 0).
(module (memory (export "memory") 1 1) (func (export "f") (param i64) (result i64) local.get 0 i32.wrap_i64 i64.load))
