;; pontoond refuses this module: the memory maximum (2) is not the minimum (1).
(module (memory 1 2) (func (export "g") (result i64) i64.const 0))
