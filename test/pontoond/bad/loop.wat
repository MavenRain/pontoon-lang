;; pontoond traps on the step limit (--limit 1000 f -> trap).
(module (func (export "f") (result i64) (loop $l br $l) i64.const 0))
