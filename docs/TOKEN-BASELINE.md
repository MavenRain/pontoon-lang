# Token baseline (S20)

This file compares the tokens of `test/eval/pool.lang` and
`test/eval/liq.lang` in pontoon-lang, Python, and Rust (`Q-S0-39 (a)`,
`Q-S20-0` to `Q-S20-4 (a)`). The numbers in this file are an offline
estimate: `ceil(bytes / 4)` of each file, labeled "estimate". An estimate is
a byte ratio, not a tokenizer count. The API route (`make tokens`:
`POST /v1/messages/count_tokens` with the newest Claude model) is in
`Makefile` and is not run in S20, because no API Console key is available
(`OI-40` in `docs/PLAN.md` section 13). `make check` verifies the 6 file
hashes and the estimate block in this file offline, with no key and no
network.

Status: 2026-12-09; offline estimate from `build/tokcount --estimate`;
equal outputs verified by `make check-baseline` (`token outputs: 4 of 4`);
API route not run (`OI-40`).

## The task

The corpus holds 2 unchanged kit-mode programs of `test/eval/` and their 42
rows in `test/eval/expect.txt` (`Q-S20-1 (a)`). The 3 programs of each task
implement the same domain rules and print the same lines in `expect.txt`
order:

| Program | Task | Rows | Eval entries |
| :--- | :--- | ---: | :--- |
| `pool` | AMM pool swap step (6 witness checks, fee bps, cap) and P2 witness sweep (`--kit`) | 18 | `buyWhy`, `buyA`, `buyC`, `sellWhy`, `sellA`, `sellC`, `ruleOk`, `p2Sweep` |
| `liq` | Provider liquidity mint and burn (`addLiq`, `removeLiq`, `poolNew`, share rounding, last-share guard; `--kit`) | 24 | `newS`, `addWhy`, `addA`, `addC`, `addS`, `rmWhy`, `rmA`, `rmC`, `rmS` |

## The files

- `test/eval/pool.lang` and `test/eval/liq.lang`: the pontoon-lang programs,
  unchanged, run with `--kit`. The count is of the `.lang` file only:
  `domain/domain.lang` is the pinned standard library of the language,
  parallel to the Python and Rust standard libraries (`Q-S20-1 (a)`).
- `test/baseline/pool.py` and `test/baseline/liq.py`: the same tasks in
  Python, with the standard library only, run as `python3 -I`.
- `test/baseline/rust/src/bin/pool.rs` and `test/baseline/rust/src/bin/liq.rs`:
  the same tasks in Rust, 1 crate (`pontoon-baseline`, edition 2021) with 2
  bins, `std` only, and 0 external dependencies. `Cargo.lock` pins the crate.

Each Python and each Rust program computes each output from the row arguments
under the domain rules and prints the outputs in `test/eval/expect.txt`
order. The lines must be equal, byte for byte, to `build/langc --kit eval`.
`make check-baseline` checks this offline and prints `token outputs: 4 of 4`.
`make tokens` runs `check-baseline` before it sends any request
(`Q-S20-3 (a)`).

## The method

- Estimate: `build/tokcount --estimate` reads the full text of each file,
  comments included. The estimate of a file is `ceil(bytes / 4)`, that is
  `(bytes + 3) / 4` in integers (`Q-S20-2 (a)`). It needs no key and no
  network. An estimate is not a tokenizer count: it has no model and no
  message frame.
- Request (the API route): `POST /v1/messages/count_tokens` with 1 user
  message. The message is the full text of 1 file, comments included. The
  reply is `{"input_tokens": N}`.
- Model (the API route): the model with the newest `created_at` in the reply
  of `GET /v1/models?limit=1000` on the run date.
- Frame (the API route): N includes the tokens of the message frame. Thus
  `make tokens` also counts a fixed 1-byte message, `x`. The net count of a
  file is N minus the count of that message.
- Ratios: each ratio divides 2 estimates now (2 net counts on the API route),
  half up, with 2 decimals. The first 4 lines give each Python file and each
  Rust file over the pontoon-lang file of the same program. The last 2 lines
  give the sum of each language over the sum of the 2 pontoon-lang files.
  Each file is a full alternative, thus the table has no total row.
- Hashes: the SHA-256 of each counted file. `make check` runs
  `build/tokcount --check docs/TOKEN-BASELINE.md`. Each hash in the table
  must be the hash of the file now. `make check` also compares the lines
  between the markers with the output of `build/tokcount --estimate`. Thus a
  changed program fails the gate until a new estimate block replaces the old
  one.

## The run

The offline estimate: from the repo root, with no key and no network:

```
build/tokcount --estimate
```

The output is the block between the markers below, byte for byte.

The offline equal-output check (requires `python3` and `cargo`, no key and no
network):

```
make check-baseline
```

The API route (not run; it needs an API Console key, `OI-40`): from the repo
root, outside the sandbox, with `ANTHROPIC_API_KEY` set:

```
make tokens
```

The rule does these 6 steps:

1. It checks that `ANTHROPIC_API_KEY` is set and that `curl` is present.
2. It runs `make check-baseline` (builds the Rust crate with `RUST_BUILD`, by
   default `cargo build -j 2`, and checks that all 4 producers match
   `build/langc --kit eval`).
3. It gets the model list (`GET /v1/models?limit=1000`) and selects the model
   (`build/tokcount --model`).
4. It builds 7 request bodies with `build/tokcount --request` (1 for the
   frame message `x` and 1 for each of the 6 counted files).
5. It sends 7 `POST /v1/messages/count_tokens` requests and keeps each reply
   in `build/tokens/`.
6. It writes the table with `build/tokcount --table build/tokens`.

Now the lines between the markers below come from `build/tokcount
--estimate`. On the API route, step 6 replaces them.

## The table

Model: none (an offline estimate). Date: 2026-12-09.

<!-- tokcount begin -->
| file | bytes | estimate | sha256 |
| :--- | ---: | ---: | :--- |
| test/eval/pool.lang | 4335 | 1084 | 4f929898d12a0aed73a34f768d49b7564d0cbf7056679739b069b9ff2010ccd1 |
| test/baseline/pool.py | 7671 | 1918 | 544d6b800900accbaedfb7a6814a176f9312dca6fbb145d0a8cefb34cfaf9fd8 |
| test/baseline/rust/src/bin/pool.rs | 9228 | 2307 | 1a2ab4c6b31313c83af9fc378be37c06b69fcf9bf7820207bf46339ad2bfe880 |
| test/eval/liq.lang | 2507 | 627 | b27edfb0bdaf22b9e5df53bdc0690948f77df0645213331a91c0c7ac29c8e213 |
| test/baseline/liq.py | 7056 | 1764 | 209ff27c39a9075e5a5d65ea3dbaa3857230d0602b6a9ff0ab5c9dba7d8143a5 |
| test/baseline/rust/src/bin/liq.rs | 8375 | 2094 | 3076a8a3695d4c5f2c06891194e872ae7af1d000729aca599164c34da3149d24 |

estimate: ceil(bytes / 4) of each file; this is not a tokenizer count.

ratio of the estimates (test/baseline/pool.py over test/eval/pool.lang): 1.77
ratio of the estimates (test/baseline/rust/src/bin/pool.rs over test/eval/pool.lang): 2.13
ratio of the estimates (test/baseline/liq.py over test/eval/liq.lang): 2.81
ratio of the estimates (test/baseline/rust/src/bin/liq.rs over test/eval/liq.lang): 3.34
ratio of the estimates (the 2 Python files over the 2 pontoon-lang files): 2.15
ratio of the estimates (the 2 Rust files over the 2 pontoon-lang files): 2.57
<!-- tokcount end -->

Result: for the 2 programs together, the 2 pontoon-lang files take 1711
estimated tokens (6842 bytes), the 2 Python files take 3682 estimated tokens
(14727 bytes, 2.15 times the pontoon-lang estimate), and the 2 Rust files
take 4401 estimated tokens (17603 bytes, 2.57 times the pontoon-lang
estimate).

## Notes

- Versions: `make check-baseline` records the tool versions in
  `build/tokens/versions.txt` (on 2026-12-09: `Python 3.15.2`,
  `rustc 1.96.0-nightly (cf7da0b72 2026-03-30)`,
  `cargo 1.96.0-nightly (e84cb639e 2026-03-21)`). The estimate itself uses no
  tool version; it reads only the bytes of the files.
- A `make tokens` run that replaces the estimate block must also remove the 2
  estimate-compare lines in `Makefile` (`check:` after
  `build/tokcount --check`).
- Domain-library parity: `test/eval/pool.lang` and `test/eval/liq.lang` run
  with `--kit` against the pinned `domain/domain.lang` (`Nat` 64-bit checked
  addition and saturating subtraction, `Wide` 128-bit checked addition and
  product, `PoolRule`, `Pool`, `Swap`, `Liquidity`, `Verdict`, `Reason`).
  Each Python and Rust file carries its own domain types and functions so
  each file stands alone as a full alternative.
- `#![allow(dead_code)]`: each Rust bin uses `#![allow(dead_code)]` for
  domain-parity fields and `Reason` variants that the file does not read, so
  `cargo build -j 2` finishes with 0 warnings. The Python files keep the same
  fields and variants.
