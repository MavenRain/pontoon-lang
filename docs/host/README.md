# TinyCC Wasm host kit

This kit compiles a small typed language to a WebAssembly MVP module.
One C99 program, `build/langc`, holds the parser, the checker, the
evaluator, the lowering to a first-order IR and the Wasm writer.
TinyCC builds it.

## Files

These files make the language and its Wasm target:

- the front end: `src/front/`, `src/ir.h`, `src/target.h`, `src/jsonin.{h,c}`,
  `src/mcp.{h,c}` and `src/main.c`
- the target files: `src/wasm.c` and its opcode list `src/wasmop.h`
- the host runner: `src/pontoond/` (`wasm_interp.h`, `wasm_interp.c`,
  `replay.h`, `replay.c`, `member.h`, `member.c`, `main.c`)
- the domain and its embed tool: `domain/` and `gen/`
- the examples: `examples/` (`examples/skill/` has the 5 graded examples
  of the skill and `kit.txt`)
- the skill: `skills/pontoon-lang/SKILL.md`
- the tests: `test/parse/`, `test/check/`, `test/eval/`, `test/ir/`,
  `test/notrap/`, `test/pontoond/`, `test/mcp/`, `test/skill/`,
  `test/review.sh`, `test/fronttool.c`, `test/pathtool.c`,
  `test/notraptool.c`, `test/mcptool.c` and `test/skilltool.c`
- the differential files: `test/grid.awk` and `test/run-wasm.mjs`. They
  run in the S3 gate (see "Gate").
- the build and gate files: `Makefile`, `test/gate.sh` and `PIN`
- the host docs: `docs/host/README.md`, `docs/host/CAPABILITY.md`,
  `docs/MCP.md` and `formers/tcc-wasm.md`

## Build

From the root of this repository:

```sh
make build
make check
make check-clang
```

`build` runs `tcc -run gen/embed.c` to copy `domain/domain.lang` into
`build/domain.c`. Then it builds `build/langc`, the test tools
(including `build/pontoond-test`) and `build/pontoond` with
`tcc -std=c99 -Wall -Werror`. The domain is part of
`build/langc`. `build/pontoond` links no crypto files.
`check-clang` compiles the same sources with
`cc -std=c99 -Wall -Wextra -Wswitch-enum -Werror -fsyntax-only`.
`check` does both steps, then runs `build/pontoond-test`, `test/gate.sh`,
`test/review.sh`, `build/fronttool` and `build/pathtool`.
The gate needs `node`, `wasm-validate`, `wasm-objdump`, `wat2wasm` and
`wasmtime` on the `PATH`.
`PIN` records the tool versions of the last GREEN gate.
The build and the gate need no network access.

## Source language

A program is a sequence of `def NAME : TYPE := TERM`. A line comment
starts with `--`. Lambdas are `fun (x : A) => t`. There is no text type.

In kit mode, names include types `Nat Flag Prod Sum Option List Path PathP I`, values
`flagYes flagNo pair first second inl inr either none some option nil cons
pure map bind fold unfold filter pack witness payload refl sym trans
transport cong`, Nat operations `natAdd natSub natDiv natMod natEq natLe`,
the divisor type `NonZero Nat` with `nonZero` and `nonZeroValue`, and the
Flag eliminator `flagIf b yes no`. `Type 0 : Type 1` is the universe
chain. `Sigma (x : A) B` and `(x : A) * B` are dependent pairs.
`FORMERS.md` gives the status of each former.

The compiler enforces these rules:

| Rule | Code | The compiler refuses |
|---|---|---|
| R1 | `REFUSE_BASE` | a `family` declaration in a program (kernel `REFUSE_DATA`) |
| R2 | `REFUSE_AXIOM` | an `axiom` declaration |
| R3 | `REFUSE_PARTIAL` | `def rec`, or a definition that refers to itself or to a later definition (kernel `REFUSE_REC`) |
| R4 | `REFUSE_NAME` | a core name, a domain name, a reserved name or a repeated name as a new definition |

## CLI

```sh
build/langc check [--json] PROG
build/langc eval PROG NAME [ARGS...]
build/langc ir PROG
build/langc abi PROG
build/langc build PROG -o OUT [--runtime]
build/langc fmt [--check] PROG
build/langc [--kit] report PROG
build/langc [--kit] t2 [-o DIR] NAME PROG
build/langc [--kit] t3 [-o DIR] [--depth-bound N] NAME PROG
build/langc [--kit] t4 [-o DIR] NAME PROG
build/langc explain CODE
build/langc base
build/langc law ID
build/langc [--kit] mcp
build/langc [--kit] serve [OPTIONS]
```

- `check` prints `ok`, or refuses the program.
- `check --json` prints one JSON line on stdout and nothing on stderr (see
  "JSON output").
- `eval` prints the normal form of `NAME`. Each argument is a decimal
  number. An entry has no trap (see "No traps").
- `ir` prints the first-order IR. It has one `func` for each entry.
- `abi` prints the name of each entry, one for each line.
- `build` writes the Wasm module to `OUT`. On this target, `--runtime`
  gives the same bytes.
- `fmt` prints the canonical text of `PROG` on stdout (see "Canonical
  text"). It does not write to `PROG`.
- `report` prints one T5 static JSON report line on stdout and nothing on
  stderr (see "JSON output").
- `t2` checks `PROG` as a standalone domain file, validates the DL `dg*`
  definition and globals for relation `NAME` (`swap`, `attest`, `quote`,
  `relref`, `elig`, `share`) against the exporter table (`src/front/t2.c`)
  and writes `main.nr` on stdout (or `DIR/main.nr` and `DIR/Nargo.toml`
  with `-o DIR`). Exit 0 on success, 1 on refusal or `T2_DRIFT` (empty
  stdout, no partial files), and 2 on usage or IO error. Directory exports
  prepare both files before replacing existing regular output files.
- `t3` checks `PROG` as a standalone domain file, validates the DL definitions
  (`bps`, `PoolRule.prOk`, `swap`, plus `qtLast` for `swap-floor` /
  `swap-floor-seal`, `sealPoolStep` for `swap-seal` / `swap-floor-seal`, and
  `maskDec` / `unmask` for `mask`) by FNV-1a structural fingerprints
  (`src/front/t3.c`), lowers circuit `NAME` (`swap`, `swap-floor`, `swap-seal`,
  `swap-floor-seal`, or `mask`) to the Radix-4 `MESSAGE_2_CARRY_2` block DAG,
  enforces `max_val < 16`, `max_noise <= 5`, and static `pbs_depth <= min(N,
  40)` (bound `40`, Q-S14-1 (a)), and writes `NAME.t3` on stdout (or
  `DIR/NAME.t3` and `DIR/NAME.json` with `-o DIR`). Directory exports serialize
  writers and prepare both files before replacing each output. Exit 0 on
  success, 1 on refusal, `REFUSE_DEPTH`, or `T3_DRIFT` (empty stdout, no
  partial files), and 2 on usage or IO error.
- `t4` checks `PROG` as a standalone domain file, validates the DL quote and
  governance definitions (`bps`, `PoolRule.prOk`, `swap`, `quote`, `tMin`,
  `Members` bound 16, `Ballot`, `Params.pmFloor`, `htLe`) by FNV-1a
  structural fingerprints (`src/front/t4.c`), lowers circuit `NAME`
  (`quote`, `quote-leg`, or `tally`) into pure `{AND, XOR, INV}` LSB-first
  COSIC Bristol Fashion for WRK authenticated garbling (Q-S15-1 (a)), and
  writes `NAME.bristol` on stdout or writes `DIR/NAME.bristol` and
  `DIR/NAME.json` with `-o DIR`. Directory exports serialize writers, prepare
  both files, and replace each file atomically. Readers can see a mixed
  pair during replacement and can check the circuit hash in the manifest.
  Exit 0 on success, 1 on refusal or `T4_DRIFT` (empty stdout, no partial
  files), and 2 on usage or IO error.
- `explain` prints `CODE: HINT (docs/host/README.md, SECTION)` for a code in
  `src/front/codes.c` (71 rows), appending `; kernel K` for the 7 mapped
  kernel codes. Exit 0 on a known code, 1 on an unknown code, 2 on usage.
- `base` prints the 27 base types of `design/DESIGN.md` section 3, one on
  each line (`src/front/plantab.c`). Takes no arguments; exit 0 or 2 on usage.
- `law` prints `ID [BUCKET]: STATEMENT (SOURCE)` for a law of
  `design/DESIGN.md` section 6 (26 rows, buckets synced with
  `src/front/json.c`: 16 DISCHARGED, 5 ASSUMED, 2 AT_TARGET, 3 EXTERNAL).
  Exit 0 on a known law, 1 on an unknown law, 2 on usage.
- `mcp` runs the local stdio JSON-RPC 2.0 MCP `2025-11-25` server exposing
  11 tools (`check`, `fmt`, `explain`, `list-base`, `show-law`, `eval`,
  `report`, `build`, `t2`, `t3`, `t4`), each program tool accepting `path`
  xor inline `source` (`<source>`). With `--kit`, program tools run in kit
  mode. Takes no extra arguments; exit 0 at EOF or 2 on usage or IO error
  (see `docs/MCP.md`).
- `serve` starts `build/langc-serve`, serving the 11 tools over 13 HTTP
  routes (`POST /v1/tools/*` and `POST /mcp`) behind x402 v2 (see
  `docs/SERVE.md`).

The exit status is 0 for success, 1 for a refused program and 2 for a
usage or IO error. A diagnostic on stderr has the form
`langc: CODE: DEF: message`.

### Refusal codes

The hint table `src/front/codes.c` has these 27 refusal codes:
`REFUSE_AXIOM`, `REFUSE_BASE`, `REFUSE_BOUND`, `REFUSE_CKKS`,
`REFUSE_CLOCK`, `REFUSE_CODE`, `REFUSE_DATA`, `REFUSE_DEPTH`, `REFUSE_DIV`,
`REFUSE_FLOOR`, `REFUSE_FORMER`, `REFUSE_HISTORY_WRITE`, `REFUSE_KIT`,
`REFUSE_LAW`, `REFUSE_LOWER`, `REFUSE_MAP`, `REFUSE_NAME`, `REFUSE_OPEN`,
`REFUSE_PARTIAL`, `REFUSE_RETRO`, `REFUSE_ROLLBACK`,
`REFUSE_RUNTIME_CLOSURE`, `REFUSE_RUNTIME_TREE`, `REFUSE_SIG`,
`REFUSE_STATE`, `REFUSE_UNSEAL` and `REFUSE_WORD`.

These codes have a hint, but the checker has no cause for them at this time:
`REFUSE_BOUND`, `REFUSE_CODE`, `REFUSE_RETRO` and `REFUSE_ROLLBACK`.

A mapped code replaces a kernel code. The diagnostic line of a mapped
code ends with the kernel code:
`langc: CODE: DEF: message (kernel K)`.
The mapped codes are `REFUSE_BASE` (kernel `REFUSE_DATA`), `REFUSE_CKKS`
(kernel `LEX_CHAR`), `REFUSE_CLOCK` (kernel `REFUSE_TIME`), `REFUSE_FORMER`
(kernel `REFUSE_CELL`), `REFUSE_OPEN` (kernel `REFUSE_LAW`),
`REFUSE_PARTIAL` (kernel `REFUSE_REC`) and `REFUSE_UNSEAL` (kernel
`REFUSE_LAW`).
A code that is its own kernel code has no such end.

### JSON output

`langc check --json PROG` prints one line on stdout:
`{"diagnostics":[...],"progress":{...}}`. The key order is fixed.

- `diagnostics` is empty for an accepted program. For a refused program
  it has one object with the keys `code`, `kernel`, `file`, `line`,
  `col`, `def`, `message` and `hint`, in this order. `kernel` is null
  when the kernel code is the code. `def` is null when the refusal has
  no definition. `hint` is the fixed hint of the code in
  `src/front/codes.c`.
- `progress` has the keys `parsed`, `typed`, `laws_discharged` and
  `laws_total`. A program that does not parse gives 0 for each count.
- The exit status is 0 for an accepted program and 1 for a refused
  program. In these 2 cases stderr is empty. For a usage error, an input IO
  error or a memory error, the exit status is 2 and stdout has no JSON.
  A failed output write also exits with 2; stdout may contain an
  incomplete line.

`langc [--kit] report PROG` (S12, T5 static JSON report, Q-S12-1 (a),
Q-S12-2 (a)) prints one JSON line on stdout with fixed top-level keys
`schema` (`"pontoon-t5-static-v1"`), `mode` (`"guest"` or `"kit"`), `ok`,
`diagnostics`, `progress`, `laws`, `pool`, `governance` and `entries`.

- `diagnostics` and `progress` follow `check --json`.
- `laws` holds the 4 Q-S0-40 bucket counts (`discharged` 16, `assumed` 5,
  `at_target` 2, `external` 3, `total` 26), live `domain_law_defs` (69
  when the domain checked, 0 on a parse error) and `buckets` (the law ID
  lists for each bucket).
- `pool` holds live `bps` (10000), host `list_bounds` (`pools`, `holdings`,
  `log_entries`) and `program_defs` (checked program defs touching pool or
  bridge families).
- `governance` holds live `t_min` (2), host `list_bounds` (`members`,
  `sigs`, `pool_rules`, `depths`, `prices`, `closes`) and `program_defs`
  (checked program defs touching governance families).
- `entries` lists each exported entry (`name`, `params`, `lists`,
  `out_words`) when `ok` is true, else `[]`.
- Exit status and stderr follow `check --json` (0 accept, 1 refuse with
  empty stderr, 2 usage/IO/OOM with no JSON).

### Canonical text

`langc fmt PROG` lexes and parses the program, then prints its canonical
text on stdout. It does not load the domain and it does not check the
program, thus it does not resolve names. It keeps each `--` comment.
The canonical text of a canonical text is the same text.

- `langc fmt --check PROG` prints nothing and exits with 0 when the file
  is canonical. If the file is not canonical, stderr has
  `PROG:LINE: not canonical` for the first line that is different, and
  the exit status is 1.
- The canonical text of a `Word` literal is `0x`, then 8 lower-case hex
  digits, then `w`: `31w` becomes `0x0000001fw`.
- A program that does not lex or parse gets its usual code (exit status
  1). `FMT_SIZE` (exit status 1) refuses a program whose canonical text
  is larger than the size limit of a program file.

### pontoond CLI

`build/pontoond` runs compiled Wasm modules and replays ASCII genesis and
log files on its own C99 Wasm interpreter (PLAN Q-S0-27 (a), Q-S11-1 (a) to
Q-S11-3 (a)). It contains zero crypto code and refuses any module that
declares an import section (Q-S0-25 (b), Q-S1-1 (a)).

```sh
build/pontoond call [--limit N] [--stats] MODULE.wasm ENTRY [ARGS...] [at:B:W,...] [out:N]
build/pontoond call [--limit N] [--stats] MODULE.wasm -
build/pontoond replay [--json] [--limit N] [--stats] [--step] MODULE.wasm LOG.txt
build/pontoond check MODULE.wasm
build/pontoond member MODULE.wasm PLAN --id I --n N --bind HOST:PORT [--peer J=HOST:PORT]... [--timeout-ms T] [--trace FILE] [--limit N]
```

- `call` runs one entry or batch lines from stdin in the `test/run-wasm.mjs`
  format, printing the status and optional out words or `trap` (exit 0;
  exit 2 on usage, IO, load or arity error).
- `replay` parses a line-oriented ASCII genesis and log file (`params`,
  `member`, `poolrule`, `depth`, `price`, `pool`, `holding`, then `attest`,
  `quote`, `release`, `refund`, `add`, `remove`, `amend ... end_amend` and
  `batch ... end_batch`). In text mode, logs with at most 16 entries,
  pools and holdings and no amendments or batches call `govReplayT1`.
  Other logs and `--step` use the compiled step entries. Law G2 selects
  the active parameters (`at <= ssAt` uses `cur`, `at > ssAt` uses
  `next`). Exit 0 prints `accept ...`, exit 1 prints `reject REASON` and
  exit 2 reports an IO, parse or load error on stderr. An external caller
  supplies quote witnesses (Q-S11-3 (a)).
- `replay --json` (S12, T5 runtime JSON report, Q-S12-1 (a) to Q-S12-3 (a))
  always runs step-by-step and verifies direct `govReplayT1` parity on
  eligible logs without amendments or batches unless `--step`
  is set (a parity mismatch exits with 2). It prints one JSON line on
  stdout with fixed top-level keys `schema` (`"pontoon-t5-replay-v1"`),
  `verdict` (`"accept"` or `"reject"`), `reason`, `rejected_stage` (`null`,
  `"genesis"`, `"entry"` or `"summary"`), `rejected_index`,
  `rejected_height`, `mode` (`"step"`), `parity` (`true` or `null`),
  `pools` (`genesis`, canonically sorted `final` and `totals`),
  `governance` (`ss_at`, `amendments`, `cur`, `next` and `counts`), `laws`
  (the 4 Q-S0-40 bucket counts: 16, 5, 2, 3, total 26), `entries_total`,
  `entries_processed` and `verdicts` (per-entry objects with `index`,
  `height`, `kind`, `epoch`, `verdict` and `reason`). A failed `amend`
  close rolls back atomically. Exit 0 on accept and exit 1 on reject print
  JSON on stdout and nothing on stderr (unless `--stats` is passed); exit 2
  prints no JSON.
- `check` decodes and validates all function bodies of `MODULE.wasm` against
  the 37-opcode subset of `src/wasmop.h`, fixed `min == max` memory and no
  imports (exit 0 with `ok ...`, exit 1 on a refused module, exit 2 on
  usage or IO error).
- `member` (S15c, PLAN Q-S1-3 (a), Q-S1-4 (a), Q-S15c-1 (a) to Q-S15c-3 (a),
  OI-33 CLOSED) runs one committee member (`2 <= N <= 5`, `0 <= I < N`,
  timeout `T` in `1..600000` ms, default `30000`). Without `--peer`, it binds
  (port `0` allowed), prints `port P`, and reads `N - 1` lines `J HOST:PORT`
  plus `go` on stdin. Member `I` dials `J < I` and accepts `J > I` with a
  bidirectional `HELLO` handshake and big-endian frames (`u32 BE` body length
  capped at 16 MiB, `u8` kind `HELLO`/`DATA`/`ABORT`/`DONE`, `u32 BE` round,
  `u64 BE` words). It always reads 32 bytes from OS `getentropy` (`seed 0..7`,
  allowed only as `call` inputs, wiped on exit, never expanded, hashed or
  printed by `pontoond`), runs the protocol-agnostic 12-opcode text plan VM
  (`set`, `copy`, `xor`, `idx2`, `pick`, `call`, `check`, `eq`, `send`, `recv`,
  `out`, `halt`) in-process on the loaded module, and writes raw sent frames to
  `--trace FILE` when set. Exit 0 after the `DONE` barrier prints buffered
  `out w..` lines; exit 1 sends `ABORT` to every live peer first; exit 2
  reports usage, IO, load or plan errors.
- Runtime limits (Q-S11-2 (a)): default step limit `50000000000` (`--limit 0`
  disables it), call depth 256, value stack 65536 slots, locals stack 262144
  words, control depth 4096 and memory 16384 pages (1 GiB).

### Signed public batches

Append the minimum batch size after the 16 key words in `params` or
after the statement height in `amend`. Omission in either text record
selects 2. An explicit value below 2 gives `smallBatch`. The JSON report
includes `batch_min` in both `governance.cur` and `governance.next`.
The existing amendment certificate covers the supplied root and height
(PLAN Q-S8b2-3). As for other parameters, the log producer must bind
the minimum to that root. T1 checks the floor and takes the root as input.

Use one block per batch, as in `test/pontoond/batch.log`.

```text
batch HEIGHT RUN SRC_DOMAIN SRC_TOKEN DST_DOMAIN DST_TOKEN
bt_move NULLIFIER ENTERED ACCEPTED
bt_release RECIPIENT AMOUNT
bt_sig KEY_16_WORDS SIGNATURE_24_WORDS
end_batch
```

Repeat each row kind as needed, in the order shown. Each list has a
limit of 16 rows. The guest minimum counts moves. A larger governed
minimum prevents settlement through this bounded entry. Supply the
moves in the order signed for this batch (`btMoves`). It can differ
from the order of the `attest` entries in the log. The `ENTERED` field
gives the signed input height `slmAt`.
It must be at or after attestation and at or before the batch height.
The batch height must precede the refund deadline. T1 reads the source
amount from the pending deposit. The public outcome contains only its
nullifier, that amount and the acceptance bit (0 or 1).

Supply one release per acceptance. Sort releases by unsigned recipient
encoding, then amount. Keep duplicates. Do not attach a release to a move.

T1 looks up each pending deposit and checks sequential batch runs (`run`
starts at 1 and increments by 1 per accepted batch: repeat gives `reused`,
skip gives `badState`), the two pool keys, distinct nullifiers, the entry
window, all public refund commitments and public move floors (`belowFloor`).
It rebuilds the same ordered input digest and public output digest as
`batchSettle` (tags 20 and 21), binding the active governance rules
(threshold, minimum, delay, committee members, pool fees and caps), public
pool shares and pre-batch asset balances. A threshold of current members
must sign this message for the given run. Replay verifies the signed result.
The committee remains responsible for the private quote computation.

Success adds the accepted deposits to the source asset balance, subject
to its cap, then subtracts the releases from the destination balance.
The second leg reads the updated balance if both keys match. The result
must leave a positive destination balance. Both sums must fit u64.
Credit and shares stay fixed. Accepted moves leave the pending set.
Refused moves remain refundable at the deadline. All nullifiers stay
used. Failed verification leaves the pre-step state intact.

## Entries

An entry is a top-level program definition whose declared type is `Nat`,
`Flag`, or a first-order function from `Nat` and `Flag` arguments to a
`Nat` or `Flag` result. `build` exports each entry by its name. Each
parameter and the result is an `i64`. Other definitions are not exported.
A program definition with more than 64 entry-typed parameters gets
`ENTRY_PARAMS` in `ir`, `abi`, `build` and `eval` (PLAN Q-S10b2-7 (a)).

`Nat` is an unsigned 64-bit integer. `natAdd` gives an `Option Nat`:
`none` on an overflow past 2^64 - 1. `natSub` stops at 0. The divisor of
`natDiv` and `natMod` is a `NonZero Nat`. `Flag` is 0 or 1.

## Compilation

Compilation is partial evaluation. The compiler normalizes the body of
each entry with the parameters as free variables. Types and universes erase.
Proof contents erase. A lambda stays only as the direct function argument of
`fold`, `unfold`, `map`, `bind`, `filter`, `either` or `option`. The
lowering puts its body into a loop or a branch. The lowering refuses two
programs with a HOST-LIMIT code (see `docs/CAPABILITY.md`):

- `REFUSE_RUNTIME_CLOSURE`: a function value must exist at run time.
- `REFUSE_RUNTIME_TREE`: a fold walks a tree that exists only at run time.

## No traps

No entry can trap (R0, `docs/PLAN.md` section 2). Each op of the IR is
total, and a value is one word with no trap flag. `natAdd` gives
`none` on an overflow. The divisor of `natDiv` and `natMod` is a
`NonZero Nat`, so the checker refuses a literal 0 with `REFUSE_PARTIAL`.
`langc eval` and the Wasm module give the same value for each entry.

The Wasm writer emits no trap form:

- No `unreachable`. A `SWITCH` on a constructor tag uses its last arm as
  the `br_table` default.
- No `memory.grow`. The memory minimum is equal to the maximum: the
  pages of the largest static heap bound of an entry.
- Each `div_u` and `rem_u` has a guard on its divisor.

`test/notraptool.c` reads each built module and refuses each of these
forms. The differential row runs each case on the module and compares
the result with the `langc eval` result. It runs node in the S3 gate.
A `trap` result on either side fails the gate.

The lowering lowers a value one time in a block. The blocks in that
block use the same result, but the two arms of a branch do not share
results.

The evaluation fuel (`EVAL_FUEL`) is a host limit, not a trap.

Decision record: `docs/PLAN.md` sections 1 and 2.

## Wasm layout

- The module has one memory of a fixed size and one mutable `i64` global,
  the heap pointer. The size is the pages of the largest heap bound of an
  entry (at least 1 page). `langc` adds the words of each heap block on the
  longest path of an entry. When an entry makes heap blocks in a loop with a
  run-time count, its heap use has no static bound: `langc ir` and `langc
  build` refuse it with `REFUSE_LOWER` (`heap use has no static bound`). A
  bound larger than 1 GiB gets the same refusal.
- Function 0 is the internal allocator `alloc (bytes : i32) -> i64`. It
  increases the heap pointer. It does not check the size, because the
  memory holds the heap bound of each entry.
- Function 1 + K is entry K. Each entry first sets the heap pointer to
  its heap base, so each call starts with an empty heap. The heap base of
  an old-form entry is 0.
- S10b (PLAN Q-S10b-1 (a)): a domain def on run-time arguments lowers to
  a helper function. The helpers follow the entries, and the module does
  not export them. A helper has one `i64` parameter for each open
  argument and one `i64` result, and it uses the heap pointer of its
  caller. A helper of `schnorrCheck` or `pairCheck` gives the tag word;
  the caller keeps the heap pointer over the call (PLAN Q-S10b-14 (a)).
  S10b2a (PLAN Q-S10b2-1 (a), Q-S10b2-8 (a) to Q-S10b2-14 (a)): a loop
  step helper takes the address of a caller-allocated accumulator slot
  (up to 256 words and depth 6, `ACC_SLOT_WORDS_MAX` and
  `ACC_NEST_DEPTH_MAX`), writes the new accumulator with `IR_STMT_PUT`,
  and resets the heap pointer at the call node; a module has at most 64
  helpers (`HELPERS_MAX`). S10b2b (PLAN Q-S10b2b-1 (a), Q-S10b2b-2 (a)):
  `vkFold` uses the loop form with `VkAcc`, `loop_lower` accepts a
  closed-spine list in a host entry (used by the 4-pair `pairLoop`),
  3-arg `builtin_spec` and `poseidon2` keep closed modulus/table keys with
  open data parameters so one helper serves all calls, and `pairStep` is a
  sealed helper (`HELPER_DEFS`, `SEALED_DEFS` 16 of 16).
- The writer gives each IR local a Wasm local by its live interval (PLAN
  Q-S10b-16 (a)).
- A `Flag` argument is true when it is not 0. The entry sets it to 1.
- A word is 8 bytes. A heap block holds the tag in word 0 and the word of
  field K in word 1 + K. Each op is total; a value is one word.
- A tag switch is nested blocks and `br_table`. The last arm is the
  default, so a tag out of range runs the last arm.
- The host form (S10a, PLAN Q-S10-1 (a)): a host-form entry stores its
  result in the out words. The T1 entries of `domain/t1.lang` have this
  form. Bytes 0 to 191 hold at most 24 out words (`IR_OUT_WORDS_MAX`,
  PLAN Q-S10b-3 (a)). The lists start at byte 192, in parameter order. A
  list with the bound B and elements of k words takes 8 (1 + B k) bytes:
  a count word, then at most B elements (PLAN Q-S10b-11 (a)). An element
  holds the words of its fields, at most 40 (`ENTRY_LIST_WORDS_MAX`, PLAN
  Q-S10b-9 (a)). When each list has k = 1 and B = 1024, list J starts at
  byte 192 + 8200 J. The heap base is after the last list.
- A host-form entry returns the status 0. It returns the status 1 when a
  list count is above the bound of its family: 16 for `Members`, `Sigs`,
  `G1s`, `G2s`, `G16Pubs`, `Pools`, `HoldingWire`, `LogWire`, `BatchWire`
  and `ReleaseWire`, 1024 for
  the other host lists (PLAN Q-S10b-10 (a), Q-S10b2-5 (a), Q-S10b2b-1 (a),
  Q-S10c-4 (a)). Non-host fold bounds in `LIST_BOUNDS` (`host = 0`, not
  host lists) are 1024 for `PoolSet`, 32 for `Holdings` and 16 for `Moves`,
  `Payouts`, `Releases` and `BatchOutcomes`.
  A family result
  starts with its constructor tag, followed by the field words. For
  example, an `Amount` result uses two words: tag 0 and the amount. A
  nested family includes a tag word when it has two or more
  constructors. Unused out words are set to 0.
- For `pairCheckT1` (`domain/t1.lang`), the host passes canonical BN254
  coordinates in `G1s` (16 words for each `Pt1`) and `G2s` (32 words for
  each point, stored as two `Fp2` fields `g2HeadX` and `g2HeadY`, X then
  Y, PLAN Q-S10b2-15 (a)). A count mismatch between `G1s` and `G2s` gives
  `Amount` 0 with status 0 in the guest language, and two empty lists
  give `Amount` 1 (yes, EIP-197, PLAN Q-S10b2-6 (a)).
- For `g16VerifyT1` (`domain/t1.lang`, PLAN Q-S10b2b-1 (a)), the host
  passes proof points `[A, C]` in `G1s` (byte 192), proof point `[B]` in
  `G2s` (byte 2248) and public inputs in `G16Pubs` (8 words for each `Fe`,
  bound 16, byte 6352) against the closed swap verification key from
  `test/crypto/t2.lang`. A wrong list count, a coordinate at or above `p`
  or a public input at or above `r` gives `Amount` 0 with status 0; a valid
  proof gives `Amount` 1.
- For `govReplayT1` (`domain/t1.lang`, PLAN Q-S10c-1 (a) to Q-S10c-4 (a)),
  the host passes 19 `Genesis` scalars (`ot`, `od`, 16 key words, `pmBatch`)
  and 7 host lists: `Members` (byte 192), `PoolWire` (byte 2248), `Depths`
  (byte 35024), `Prices` (byte 51416), `Pools` (5 words, bound 16, byte
  59616), `HoldingWire` (19 words, bound 16, byte 60264) and `LogWire` (29
  words, bound 16, byte 62704). `LogWire` encodes the 6 direct `Entry`
  kinds (`0` attest, `1` quote, `2` release, `3` refund, `4` add, `5`
  remove); `enAmend` stays in `govAmendT1`, and a tag of 6 or more or a
  bad `Side` rejects with `badWitness`. First-order `lwRev` and `elim_walk`
  preserve forward replay order. The result is `Verdict ReplaySummary` (15
  out words: verdict tag, `ssAt`, the 6 list counts and 7 totals for pool
  asset/credit/shares, holding shares, payout asset/credit and release
  amount; a u64 overflow in any summary total rejects with `overCap`; on
  reject, tag 1 and the `Reason`).
- `govAmendT1` now takes 42 scalars. Pass the current and proposed
  batch sizes after the original 40. The 10 list inputs keep their offsets.
  Both raw governance calls require the additional scalars.
- `batchReplayT1` takes 18 scalars in this order. Pass threshold, minimum,
  delay, previous batch run, run, height, source domain, source token,
  source asset, source fee, source cap, source shares, destination domain,
  destination token, destination asset, destination fee, destination cap
  and destination shares. Pass
  `Members` at byte 192, `Sigs` at 2248, `BatchWire` at 7376 and
  `ReleaseWire` at 9176. A move has 14 words, the 9 attestation fields
  followed by deadline, entry height, attestation log height, state and
  verdict bit. A release has two words, recipient then amount. Read three
  result words, the verdict tag and both asset balances on success,
  or tag 1 and the reason on refusal.
- A module with a host-form entry exports memory 0 as `memory`. An entry
  named `memory` gets `REFUSE_LOWER` (`the name memory clashes with the
  memory export of the host form`).
- A host-form entry reads a family value at run time with a bounded walk:
  a list with the bound B takes at most B + 1 nodes. Thus each loop of
  the module has a static count or a bound, and the module has no fuel
  (PLAN Q-S10-2 (a)).
- `langc build` refuses a function with more than 50000 Wasm locals
  (`WASM_LOCALS_MAX`) or with a body above 7654321 bytes
  (`WASM_BODY_BYTES_MAX`). These are engine limits of V8, not caps of the
  language (PLAN Q-S10b-16 (a)). The writer also refuses an IR that nests
  deeper than 2000 levels (`WASM_DEPTH_MAX`). Each refusal prints one
  line with the code `WASM_LOCALS`, `WASM_BODY` or `WASM_DEPTH`.
- A refused build exits with 1, prints 1 stderr line and leaves no output
  file (PLAN Q-S10b-17 (a)). A refused build does not remove an output
  path that starts with `/dev/` (PLAN Q-S10b-19 (b)).
- A read of the code is the proof of these sites, and no gate row covers
  them: the `OOM` line of `src/wasm.c` when there is no memory for the
  slots of the locals; the `/dev/` check of `src/main.c` (a user that is
  not root cannot remove a device node, thus a row cannot see the check);
  the `REFUSE_LOWER` of a helper with no static heap bound in
  `src/front/lower.c` (PLAN Q-S10b-21 (a)); and the four `return 0` of
  `src/wasm.c` after the switches of `emit_op`, `emit_expr`, `emit_stmt`
  and `flag_norm`. Each switch has an arm for each value of its enum,
  thus only a value outside the enum gets to the `return 0`.

## Domain slot

`domain/domain.lang` holds the families and the operations of the domain.
Only this file can declare a `family` (rule R1). `domain/README.md` tells
how to replace the sample domain.

## Gate

`make check` prints these lines when it is GREEN (`build/pontoond-test`,
`test/gate.sh`, `test/review.sh`, `build/fronttool`, `build/pathtool` and
`build/t3tool`):

| Line | What the gate does |
|---|---|
| `pontoond host regressions: passed` | `build/pontoond-test` (`test/pontoond/host.c`) checks Wasm section-count bounds, whole-module validation, type checks after a branch, i32 argument width, the operand stack limit, name/text parsing, void replay export refusal, >1024 nullifier chunking and T5 report regressions (parity mismatch, genesis reject, canonical pool sorting and atomic multi-close/duplicate-close rollback) |
| `examples: 40 checked, 0 failed` | `langc check` accepts each `examples/*.lang` file |
| `parse refusals: 19 checked` | each `test/parse` file fails with the code in `test/parse/expect.txt`; one file has 1100 nested parentheses |
| `check refusals: 200 checked` | Each `test/check` file fails with the code in `test/check/expect.txt`. Files in `test/check/kit.txt` use `--kit`. The `PATH_END` message shows both normal forms. |
| `kit-only refusals: 11 checked` | each `REFUSE_KIT` row refuses a kit item in guest mode only: `langc --kit check` accepts the file |
| `time hint: 1 checked` | a `REFUSE_CLOCK` refusal (kernel `REFUSE_TIME`) names the op-count form (`len r`, an `OpPos`) |
| `kernel suffix: 2 checked` | the diagnostic line of a mapped code ends with `(kernel K)` (`test/check/guest-list.lang`); the line of a code that is its own kernel code has no such end (`test/check/law-guest.lang`) |
| `json refusals: 219 checked` | For each row of `test/parse/expect.txt` and `test/check/expect.txt`, `langc check --json` exits with 1, writes the code and a hint to stdout, and leaves stderr empty. |
| `json lines: 8 checked` | for each row of `test/json/expect.txt`, the stdout of `langc check --json` is the file of the row in `test/json/`; 2 more rows (no program path, a file that does not exist) exit with 2 and give no JSON |
| `report lines: 13 checked` | for each row of `test/json/report-expect.txt`, `langc [--kit] report` matches its golden file in `test/json/` with empty stderr; 3 more rows (usage and missing file) exit with 2 and give no JSON |
| `report examples: 40 checked` | `langc report` accepts every `examples/*.lang` file with `pontoon-t5-static-v1`, `"ok":true` and empty stderr |
| `fmt idempotent: 46 checked` | for `domain/domain.lang`, each `examples/*.lang` file and each `test/crypto/*.lang` file, the `langc fmt` text is canonical: `langc fmt` gives the same text for it, and `langc fmt --check` accepts it |
| `fmt texts: 2 checked` | for each `test/fmt/X.canon`, the `langc fmt` text of `test/fmt/X.lang` is `X.canon`, and `langc fmt --check` accepts `X.canon` |
| `fmt not canonical: 1 checked` | `langc fmt --check test/fmt/check.lang` exits with 1 and prints `test/fmt/check.lang:3: not canonical` |
| `fmt usage: 1 checked` | an unknown `fmt` argument is a usage error (exit status 2) |
| `evals: 382 checked` | `langc eval` gives each result in `test/eval/expect.txt`. Cases include the sealed recipient, release order, duplicate payments, nullifiers, timing, state/rule binding, floors, digest and overflow in `test/eval/batch.lang`, `test/eval/t2-oi.lang` for OI-28 and OI-30, and `test/eval/t2-cap16.lang` for OI-29. |
| `t2 export: 6 circuits, 6 toml, 6 kit, 10 refusals` | `langc [--kit] t2 [-o DIR] NAME domain/domain.lang` exports all 6 circuits structurally equal to `test/noir/t2/*/main.nr` (via `test/noir/t2-strip.pl`) and byte-equal to `Nargo.toml`, with `--kit` parity and 10 usage/IO/refusal/drift checks |
| `t3 export: 5 circuits, 5 json, 5 kit, 30 refusals` | `langc [--kit] t3 [-o DIR] [--depth-bound N] NAME domain/domain.lang` exports `swap` (13583 PBS, depth 33), `swap-floor` (13647 PBS, depth 34), `swap-seal` (13967 PBS, depth 35), `swap-floor-seal` (14031 PBS, depth 36), and `mask` (144 PBS, depth 7) byte-equal to `test/t3/*.{t3,json}`, with `--kit` parity and 30 depth-refusal, bound-clamp, `bps`, drift, usage and IO checks |
| `s14b seal: maskDec 5/5, oi17 4/4, settle 8/8, guest-open 1/1 refused (checks 2/2)` | `domain/domain.lang` S14b/S23 domain checks: `maskDec`/`unmask`/`law def maskDecOk` normal and wraparound `refl` proofs, OI-17 `sealEnter`/`sealDueNoRefund` (`slmAt < slmDue`), `sealPoolRej`/`sealMoveRej`, `batchSettle` size-floor and certificate rejection, signed batch output acceptance, signed outcome and release mismatch rejection, and `batchSettleVal` asset-flow/release/refund rows, plus guest `REFUSE_OPEN` check |
| `t4 bristol: fa1 8/8, format refusals 6/6, quote-leg 120/120, quote 72/72, tally 120/120` | `build/t4tool check DIR` (`test/t4tool.c`, standalone C99, zero crypto) validates `test/t4/fa1.bristol` (8/8 full adder), 6 malformed Bristol refusals, manifest stats parity, and 312 clear-vs-Bristol 64/128-bit edge and stress vectors across `quote-leg`, `quote`, and `tally` |
| `t4 export: 3 circuits, 3 json, 3 sha256, 3 kit, 4 eval, 16 refusals` | `langc [--kit] t4 [-o DIR] NAME domain/domain.lang` exports `quote` (30,788 AND / 122,146 gates), `quote-leg` (15,489 AND / 61,266 gates), and `tally` (M=16 weighted, 2,128 AND / 6,557 gates) matching `test/t4/{quote,quote-leg,tally}.json` and `test/t4/sha256.txt`, with `--kit` parity, 4 end-to-end `langc --kit eval domain/t1.lang` `swapT1`/`quoteT1` agreement and perturbation-reject checks, dynamic `bps`/`tMin` exports, and 16 usage/IO/drift refusals |
| `wrk oracle: selftest ok, stageA 42/42 (14 cheat), stageB 31/31 (8 cheat)` | `build/wrktool oracle DIR` (`test/wrktool.c`, standalone C99, zero crypto) checks ChaCha20 RFC 8439 + `GF(2^128)` parity, full n-party WRK Stage A (`fa1` 8/8, `tally`/`quote-leg`/`quote` `n=2,3,5` + 14 cheating/honest twin rows including R5 echo equivocation) and Stage B (real KOS15 + `GF(2^128)` + cross-party `X` + WRK17 HaAND/LaAND + `2^-40` bucketing on `fa1`/`tally` `n=2,3,5` and `quote-leg`/`quote` `n=2,3` + 8 cheating/honest twin rows) |
| `wrk pontoond parity: 67421 rows, 0 mismatches` | `langc --kit build domain/wrk.lang` writes deterministic trap-free `wrk.wasm` (19 entries including `seedWordsW`, `wasm-validate`, `notraptool` and `pontoond check` pass); `build/pontoond call wrk.wasm -` agrees bit-for-bit with `build/wrktool gen-batch` across primitives (`gfMulW`, `macCheckW`, `ccHashStepW`, `hashRow3W`/`hashRow5W`, `kosCheckAccW`/`kosVerifyW`, `laAndSend5W`/`laAndRecv5W`, `seedWordsW`), range/zeroing checks, full `fa1` 8/8 (`n=2,3,4,5`) + cheats (including `evalRow5W` reject), full `tally` (`n=3,5`) + cheat, 64 sampled `quote` AND gates (`n=3,5`; 1,920 rows), and 10 OI-36 `mpcCertAllW` Schnorr rows |
| `wrk baseot: 4/4 BN254 Chou-Orlandi OTs ok, 1/1 half-A distinct, 7/7 bad inputs refused` | 3-round BN254 G1 Chou-Orlandi base OT (`otMulW`, `otRecvMsgW`, `otRecvKeyW`, `otSendKeysW`) on `build/pontoond` passes 4/4 key parity checks, `B = ((r+1)/2)*A` y-parity distinctness (`K0 != K1`), and 7 bad-input refusals (2 off-curve, `B = A` infinity, `b = 0` key/msg, `c = 2`, `k = r`) |
| `pontoond member: fa1 n=2 8/8, fa1 n=3 8/8, tally n=3 2/2, cheat 3/3, faults 7/7, non-repeat+peer+vm 4/4, cli-err 8/8` | live loopback TCP runs of `build/pontoond member` driven by `build/memberrun` (`test/memberrun.c`) and `build/wrktool plan` across `fa1` (`n=2,3` 8/8), `tally` (`n=3` `out 1` and `out 0`), 3 cheating-peer `ABORT` propagation rows (`bad-row`, `bad-out-mac`, `bad-echo` R5 pairwise garbler echo check; all `n` exit 1), 7 transport/framing fault refusals (`peer-closed`, `timeout`, `frame-cap`, `bad-hello`, `bad-round`, `bad-done-round`, `bad-abort`), `--trace` non-repeat across all 3 parties (`getentropy` -> `seedWordsW`), `--peer` CLI mode, overlapping `xor` and stale-inbox VM checks, and 8 exact-stderr exit-2 CLI/plan error checks |
| `seal wasm: 8/8 checks (kit check, abi 8 entries, wrk sha256, 2 equal builds, sha256, wasm-validate, notrap, pontoond check)` | `langc --kit check domain/seal.lang` prints `ok`; `langc --kit abi` prints the 8 entries `sealShareW`, `sealCombineW`, `sealPolyW`, `sealPackW`, `sealFlowW`, `sealMsgW`, `sealSigW` and `sealCertW` (0 exported helpers); `wrk.wasm` keeps sha256 `f0539783e18bbd7731c2a4a8c7a1ba0c426a8b0e82cc07e5a26336e34addc627`; 2 builds of `seal.wasm` give the same bytes with the pinned sha256 `8f6ef397d4f28edd263b373cf5398c8f130dd91ab5445b76d0a34bd3dbf8c943`; `wasm-validate`, `notraptool` and `pontoond check` accept the module |
| `seal pontoond parity: 134 rows, 0 mismatches` | `build/sealworker gen-batch IN WANT` (`test/sealworker.c`, the native C99 oracle) writes 134 rows for the 8 entries (37 unit rows and the 97 rows of one full 32-block `mask` run: 32 `sealCombineW`, 64 `sealPolyW`, 1 `sealPackW`); `build/pontoond call seal.wasm -` gives the same output for each row |
| `seal member: live n=5 1/1, cert replay 5/5, live n=3 1/1, cheat 4/4, cli-err 12/12` | `build/sealworker plan N I [FAULT]` (or `plan N want`) writes the 2-round plans of one sealed settlement; `build/memberrun` drives live loopback TCP runs of `build/pontoond member` with `seal.wasm`: n = 5 (3 partials open, 2 spare partials checked, t = 2 certificate) and n = 3; 5 `sealCertW` replay rows check the live certificate through `pontoond call seal.wasm -`; 4 cheat rows (`bad-digest`, `bad-partial` and `bad-sig` at n = 5, `bad-partial` at n = 3) end with a failed check and `ABORT` at each peer; 12 CLI errors exit 2 with empty stdout |
| `sealworker eval: mask 432 nodes, 144 real PBS, mux64 24 real PBS, shares 5x32 ok, m=37 ok` | `build/sealworker eval` (links `src/front/t3.c` and `src/crypto/tfhe.c`; never linked into `langc` or `pontoond`) checks the guards of the 7 read-only DAG accessors of `src/front/t3.h`, walks the full `mask` DAG (432 nodes, 144 real PBS) with 128-bit TFHE keys and gets `m = 37` as `t3_dag_eval_mask` does, verifies and combines 5x32 threshold partials (n = 5, t = 2), refuses a tampered spare partial, and runs an 8-block `mux64` sample (24 real PBS). `pontoond` stays zero-crypto (S14b2 makes zero edits in `src/pontoond/`), and law C4 stays ASSUMED (`docs/PLAN.md` section 1.22) |
| `builds: 1 checked` | `langc --kit build examples/functions.lang -o OUT` writes a module that `wasm-validate` accepts |
| `ir: 40 lowered` | `langc ir` lowers each `examples/*.lang` file in the mode that `examples/kit.txt` gives the file, and gives one `func` line for each `abi` line. `examples/functions.lang` gives at least one `func` line |
| `ir refusals: 8 checked` | `langc --kit check` accepts `test/ir/closure.lang`, `kmap.lang`, `tree.lang`, `spine.lang`, `lazy.lang`, `hop.lang`, `memhost.lang` and `entryparams.lang`, and `langc --kit ir` refuses each one with its code (exit 1). `memhost.lang` has an entry named `memory`; `entryparams.lang` has 65 `Nat` parameters (`ENTRY_PARAMS`) |
| `ir lowerings: 8 lowered` | `langc --kit check` accepts `test/ir/natops.lang`, `block.lang`, `wide.lang`, `base.lang`, `femul.lang`, `memnohost.lang`, `prkit.lang` and `hostlist.lang`, and `langc --kit ir` lowers each one (exit 0). The IR text of `natops.lang` and `block.lang` is `test/ir/natops.ir` and `test/ir/block.ir` |
| `notrap modules: 4 checked` | `langc build` writes the modules of `test/ir/natops.lang`, `test/ir/block.lang` and `examples/state-no-history.lang`, and `wasm-validate` accepts each one. `build/notraptool` (`test/notraptool.c`) accepts these three modules and the module of `examples/functions.lang`: no `unreachable`, no `memory.grow`, only the opcodes of `src/wasmop.h`, a divisor guard before each `i64.div_u` and `i64.rem_u`, and memory 0 with maximum = minimum. `build` lowers the `state` family of `examples/state-no-history.lang` as a plain family |
| `notrap bad rows: 7 checked` | `build/notraptool` refuses each module of `test/notrap/bad/` (`wat2wasm` makes it from its `.wat` file): exit 1 and the message of its line in `test/notrap/bad/expect.txt`. The 7 modules have `unreachable`, `memory.grow`, an `i64.div_u` and an `i64.rem_u` with no guard, a memory maximum above the minimum, a memory with no maximum, and `i32.add` (an opcode that is not in `src/wasmop.h`) |
| `spine evals: 10 checked` | `langc --kit eval` gives each eval of `test/ir/spine.lang` at 4 |
| `wasm: 46 modules valid` | all examples, `test/ir/natops.lang`, `test/ir/block.lang`, `test/ir/proof-trap.lang`, `test/ir/wide.lang`, `test/ir/base.lang` and `test/ir/femul.lang` pass validation and `build/notraptool` |
| `differential: 4310 cases, 0 mismatches` | node and `langc eval` agree on every grid case; a `trap` fails |
| `pontoond differential: 4310 cases, 0 mismatches` | `build/pontoond call` agrees with `langc eval` and node on every grid case and on the `pick` and `weq` ABI checks |
| `wasmtime oracle: 23 cases, 0 mismatches` | `wasmtime` agrees with `build/pontoond` and node on 23 small scalar cases including a high-bit u64 result (`entries`, `crypto`, `natops`, `block`, `wide`; not `t1.wasm`) |
| `t1 rows: 100 diff, 58 golden, 0 mismatches` | `langc --kit build domain/t1.lang` writes the T1 module. For each D row of `test/ir/t1-rows.txt`, node (`test/run-wasm.mjs`, the `at:B:W,...` list form and the `out:N` word count) and `langc eval` give the same status and out words. A G row compares node with the value of the row. |
| `pontoond t1: 158 rows, 0 mismatches` | `build/pontoond call` agrees with `langc eval` and golden values on all 158 rows of `test/ir/t1-rows.txt`. |
| `hostlist rows: 55 diff, 0 golden, 0 mismatches` | the same rows check for `test/ir/hostlist.lang` and `test/ir/hostlist-rows.txt`: `plIn` with list counts from 0 to 1025 (the status 1 above 1024, the heap after the list), `amOut`, `amIn`, `dpIn`, `dpPl`, `mbIn`, `g1In`, `g2In`, `pbIn`, `pzIn`, `hwIn` and `lwIn` |
| `pontoond hostlist: 55 rows, 0 mismatches` | `build/pontoond call` agrees with `langc eval` on all 55 rows of `test/ir/hostlist-rows.txt` |
| `pontoond checks: 2 valid, 6 bad` | `build/pontoond check` accepts `t1.wasm` and `hostlist.wasm`, refuses `test/pontoond/bad/{import,badop,memlimit}.wat`, and `call` traps on `div0`, `oob` and `loop` (`--limit 1000`) and rejects OOB `out:` reads |
| `pontoond replay: 41 logs, 49 runs` | `build/pontoond replay` checks all 41 logs in `test/pontoond/expect.txt`, including 8 with a second run under `--step`, amendments, signed batches, refunds, pool closes and a 17-entry log. It also checks 3 parse errors and 3 usage or IO errors. |
| `pontoond report: 27 golden, 5 error` | `build/pontoond replay --json` matches all 27 cases in `test/pontoond/json/expect.txt` with empty stderr. It also checks 3 bad logs and 2 usage or missing-file errors. |
| `crypto oracle: 621 rows, 0 mismatches` | `test/gate.sh` gives each row of `test/crypto/crypto.lang` to `build/cryptotool` and to `langc --kit eval`, and the two results agree (PLAN Q-S1-5 (a)) |
| `explain codes: 71 of 71` | `langc explain CODE` succeeds for every code row of `src/front/codes.c` (including mapped kernel notes) |
| `plan rows: 53 of 53, law buckets 16/5/2/3` | `langc base` (27 rows) and `langc law ID` (26 rows) match `design/DESIGN.md` sections 3 and 6, and the 26 law buckets match `src/front/json.c` (16/5/2/3) |
| `cli verbs: 6 of 6` | CLI checks for `explain` (valid, mapped kernel, unknown), `base` (27 lines), and `law` (valid, unknown) |
| `mcp names: 6/5/3` | `T2_NAMES` (6), `T3_NAMES` (5), and `T4_NAMES` (3) in `src/mcp.c` match the `tools/list` enums in `test/mcp/lifecycle.out` and the front tables in `src/front/t{2,3,4}.c` |
| `mcp rows: 12 passed` | `build/mcptool test/mcp/*.in` matches all 12 transcript files byte-for-byte with empty stderr and exit 0 (`docs/MCP.md`) |
| `mcp negatives: 4 of 4` | `build/mcptool` exits 1 on a changed `.out`, a missing `.out`, 0 arguments, and a `build/langc` wrapper that writes on stderr |
| `mcp tools: 11 of 11` | every one of the 11 exposed MCP tool names is exercised in `test/mcp/*.in` |
| `mcp builds: 2 of 2` | MCP `build` (`main` and `runtime`) writes Wasm bytes identical to `langc --kit build` |
| `mcp exports: 6 of 6` | MCP `t2`, `t3`, and `t4` stdout text and `out_dir` files match `langc --kit {t2,t3,t4}` |
| `mcp long line: 1 of 1` | a 1,048,577-byte line returns `-32700` with `id` `null`, and the next `ping` returns `{}` |
| `mcp arena line: 1 of 1` | a 300,001-array line that fills the 16 MiB request arena returns `-32603` with `id` `null`, and the next `ping` returns `{}` |
| `skill checks: 5 of 5` | each `examples/skill/*.lang` gives `ok` with exit 0 on `langc check` (`--kit` for the lines of `examples/skill/kit.txt`), and `langc fmt --check` accepts it |
| `skill quotes: 5 of 5` | `build/skilltool`: the program block of each example of `skills/pontoon-lang/SKILL.md` equals its file byte for byte |
| `skill outputs: 23 of 23` | `build/skilltool`: each command row of `skills/pontoon-lang/SKILL.md` gives its text block and the exit code of its sentence |
| `skill negatives: 5 of 5` | `build/skilltool` exits 1 with the correct `FAIL` lines on the 4 fixtures of `test/skill/` and on `SKILL.md` with N = 4 |
| `gate: 0 failures` | the sum of all failures of `test/gate.sh` |
| `review regressions: passed` | `test/review.sh` passes (including the zero-crypto/zero-TFHE/zero-T4/zero-WRK/zero-MCP/zero-jsonin checks on `pontoond`, zero-network/curl/`pontoond` checks on `langc`, no-`default:` switch checks on `src/pontoond`, `src/mcp.c`, and `src/main.c`, `src/mcp.c` zero calls into `src/main.c`, `getentropy`-only RNG check on `pontoond`, `domain/domain.lang` `open`-caller guard, and guest `maskDec`/`unmask` `REFUSE_OPEN` check) |
| `domain regressions: passed` | `build/fronttool` (the domain declaration, T2, T3 and T4 regressions) passes |
| `path regressions: passed` | `build/pathtool` (the path rows) passes |
| `t3 tfhe: 22 swap parity vectors (4 circuits), 10 mask vectors, 57 real PBS, shares 20 ok 10 refused, C1 maskDec ok` | `build/t3tool` (`test/t3tool.c`, `src/crypto/tfhe.{h,c}`; never linked into `langc` or `pontoond`) verifies 22 64/128-bit swap parity vectors across `swap`, `swap-floor`, `swap-seal` and `swap-floor-seal`, 10 `mask` vectors, 57 real 128-bit CGGI TFHE PBS (5:2 max-noise=5, 5-way AND, CMP/MERGE/LE/LT, NOT_BIT negacyclic tail, 4x4->8 multiply 15*15=225, `mux64` select LUTs, 8-bit wraparound `mask` Sklansky add), and (n=5, t=2) Shamir LWE threshold decryption shares over BN254 `Fr` including the law C1 differential `unmask (maskDec c r) == open c` |

The gate also checks the usage and IO exit codes, seven `eval` refusals and
the absence of em-dashes and en-dashes across the repository. It
checks memory 0 of the modules of `test/ir/natops.lang` and
`examples/functions.lang` (0 heap words): 1 page, minimum = maximum.

`langc --kit build` refuses `test/ir/deepnest.lang` (`WASM_DEPTH`),
`test/ir/manylocals.lang` (`WASM_LOCALS`) and `test/ir/bigbody.lang`
(`WASM_BODY`): each build exits with 1, prints 1 stderr line and leaves
no output file (PLAN Q-S10b-17 (a), Q-S10b-20 (c)).
`langc eval` refuses a Flag of 2 with `EVAL_ARGS` (`pick 2 4 9`). The doc
check of lang-template (`perl bin/doc-check.pl` with this repository as
the root) must report 0 problems.

The differential grid runs at S3. `test/grid.awk` makes cases from each
module's IR; node and `langc eval` must agree on every result.

## Known limits

- A `fold` over a bare `nil` cannot infer its type (`TYPE_INFER`). Use a
  definition with a declared `List` type.
- With no expected type, `either`, `map` and `cong` take the result type
  of the function at a fresh variable. A dependent result needs a
  declared type.
- A definition with a `List`, `Prod` or other non-scalar result is not an
  entry. `ir` and `abi` skip it. A host-form entry is the exception: its
  family result goes to the out words.
- An entry has at most 64 parameters (`ENTRY_PARAMS_MAX`). A program
  definition with more than 64 entry-typed parameters gets `ENTRY_PARAMS`
  (PLAN Q-S10b2-7 (a)).
- A host-form entry has at most 24 out words (PLAN Q-S10b-3 (a)).
  `quoteT1` (`Verdict Legs`) uses 23.
- A host list has at most B elements, the bound of its family: 16 for
  `Members`, `Sigs`, `G1s`, `G2s`, `G16Pubs`, `Pools`, `HoldingWire`,
  `LogWire`, `BatchWire` and `ReleaseWire`, 1024 for the other host lists. For a
  larger count the entry returns the status 1. An element has at most 40
  words.
- `langc build` refuses a function above 50000 Wasm locals or with a body
  above 7654321 bytes (engine limits of V8, PLAN Q-S10b-16 (a)).
- `langc eval` stops after 40000000 steps (`EVAL_FUEL`). The Wasm module
  has no step limit, so a large loop count can run on Wasm and stop in
  `eval`. The grid of `test/grid.awk` uses large values only for
  entries with no loop.
- The arena of `langc` stops at 2 GiB (1 GiB before S8b2; see
  `CAPABILITY.md`). The Wasm memory has a fixed size:
  minimum = maximum = the pages of the largest heap bound of an entry, at
  least 1 page. An entry with no static heap bound refuses
  (`REFUSE_LOWER`, `test/ir/spine.lang`).
- Source files are at most 1 MiB. `Nat` literals are at most
  18446744073709551615.
