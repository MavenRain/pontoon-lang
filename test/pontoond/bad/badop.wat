;; pontoond refuses this module: i32.add (0x6A) is outside src/wasmop.h.
(module (func (export "g") (result i32) i32.const 1 i32.const 2 i32.add))
