;; pontoond refuses this module: an import section is forbidden (Q-S0-25 (b)).
(module (import "env" "f" (func)) (func (export "g") (result i64) i64.const 0))
