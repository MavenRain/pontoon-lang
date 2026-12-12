#!/bin/sh
# Regression checks for the staged compiler review.
set -eu
tmp=$(mktemp -d "${TMPDIR:-/tmp}/lang-review.XXXXXX")
trap 'rm -rf "$tmp"' EXIT HUP INT TERM

cat >"$tmp/capture.lang" <<'EOF'
def keep : Nat -> Nat -> Nat := fun x y => x
def value : Unit -> Nat -> Nat -> Nat := fun u y => keep y
EOF
normal=$(build/langc --kit eval "$tmp/capture.lang" value)
printf 'def value : Unit -> Nat -> Nat -> Nat := %s\ndef answer : Nat := value unit 4 9\n' "$normal" >"$tmp/roundtrip.lang"
test "$(build/langc --kit eval "$tmp/roundtrip.lang" answer)" = 4

# Reducing a closure can expose a constructor with the binder's old name.
cat >"$tmp/constructor.lang" <<'EOF'
def constant : Unit -> Flag := fun u => flagYes
def value : Unit -> Flag := fun flagYes => constant flagYes
EOF
normal=$(build/langc --kit eval "$tmp/constructor.lang" value)
printf 'def value : Unit -> Flag := %s\ndef answer : Nat := flagIf (value unit) 1 2\n' "$normal" >"$tmp/roundtrip.lang"
test "$(build/langc --kit eval "$tmp/roundtrip.lang" answer)" = 1

# A generated eta binder must also print as a source identifier.
printf 'def value : Unit -> Nat -> Nat -> Option Nat := fun u => natAdd\n' >"$tmp/eta.lang"
normal=$(build/langc --kit eval "$tmp/eta.lang" value)
printf 'def value : Unit -> Nat -> Nat -> Option Nat := %s\ndef answer : Option Nat := value unit 4 9\n' "$normal" >"$tmp/roundtrip.lang"
test "$(build/langc --kit eval "$tmp/roundtrip.lang" answer)" = 13

# More than 64 live binders used to read past the printer's name table.
awk 'BEGIN {
  printf "def value : "; for (i = 0; i < 70; i++) printf "Unit -> ";
  printf "Unit := fun "; for (i = 0; i < 70; i++) printf "u%d ", i;
  print "=> u69"
}' >"$tmp/binders.lang"
awk 'BEGIN {
  for (i = 0; i < 70; i++) printf "fun u%d => ", i;
  print "u69"
}' >"$tmp/want"
build/langc --kit eval "$tmp/binders.lang" value >"$tmp/got"
cmp "$tmp/want" "$tmp/got"

# bind preserves a Sum error and can change the success type.
cat >"$tmp/sum.lang" <<'EOF'
def input : Sum Nat Nat := inl 7
def output : Sum Nat Flag := bind input (fun x => inr flagYes)
def right : Sum Nat Nat := inr 7
def mapped : Sum Nat Flag := bind right (fun x => inr flagYes)
EOF
test "$(build/langc --kit eval "$tmp/sum.lang" output)" = 'inl 7'
test "$(build/langc --kit eval "$tmp/sum.lang" mapped)" = 'inr flagYes'
# A truncated normal form must not be reported as successful evaluation.
printf 'def value : List Nat := fold (fun xs => cons 0 xs) nil 10000\n' >"$tmp/large.lang"
status=0
build/langc --kit eval "$tmp/large.lang" value >"$tmp/got" 2>"$tmp/err" || status=$?
test "$status" = 1
test ! -s "$tmp/got"
case "$(cat "$tmp/err")" in
  'langc: EVAL_PRINT:'*) ;;
  *) exit 1 ;;
esac
# The sample domain is gone (S2, R21): its names are free for a program.
printf 'def red : Nat := 1\ndef Color : Nat := 2\ndef lineTotal : Option Nat := natAdd red Color\n' >"$tmp/free.lang"
test "$(build/langc --kit eval "$tmp/free.lang" lineTotal)" = 3
# A fold-only LIST_BOUNDS family (host = 0, such as Releases) is not a host list.
printf 'def rlIn : (rs : Releases) -> Amount := fun (rs : Releases) => amountOf 0\n' >"$tmp/rel.lang"
test -z "$(build/langc --kit ir "$tmp/rel.lang")"
status=0
build/langc --kit eval "$tmp/rel.lang" rlIn 0 >"$tmp/got" 2>"$tmp/err" || status=$?
test "$status" = 2
test ! -s "$tmp/got"
case "$(cat "$tmp/err")" in
  'langc: EVAL_ARGS:'*) ;;
  *) exit 1 ;;
esac
# S11/S14/S14b/S14b2/S15/S15b (Q-S0-25 (b), Q-S1-1 (a)): pontoond must have zero crypto/TFHE/T4/WRK/sealworker
# code, zero such link inputs, zero such symbols and zero default arms.
if rg -q -i 'crypto|u256|bn254|keccak|poseidon|chacha|schnorr|groth16|pairing|tfhe|glwe|\bpbs\b|\blwe\b|t3_export|t3_dag|t3_dag_eval_mask|maskDec|sealSettle|batchSettle|bristol|wrk|garbl|t4_export|gf_?mul|cl_?mul|kos15|kos_|la_?and|haand|base_?ot|fpre_|blk128|cchash|wrktool|sealworker|seal_worker' src/pontoond; then
  echo 'FAIL review: crypto, TFHE, T4 or WRK reference found in src/pontoond' >&2
  exit 1
fi
if awk '/^[[:space:]]*#/ { next } /^[[:space:]]*PONTOOND[A-Za-z0-9_]*[[:space:]]*[:+?]?=/ { print; next } /^build\/pontoond[[:space:]]*:/ { in_p=1; print; next } in_p && /^\t/ { print; next } { in_p=0 }' Makefile | rg -q -i 'crypto|src/crypto|tfhe|t3_tool|t4_tool|wrk_tool|t3\.c|t4\.c|wrk\.c|wrktool|sealworker|seal_worker'; then
  echo 'FAIL review: Makefile links crypto, TFHE, T4 or WRK into pontoond' >&2
  exit 1
fi
syms=$(nm build/pontoond | awk '!(NF >= 3 && $2 == "a")')
test -n "$syms"
if printf '%s\n' "$syms" | rg -q -i 'u256|bn254|keccak|poseidon|chacha|schnorr|groth16|pairing|crypto|tfhe|glwe|\bpbs\b|\blwe\b|t3_export|t3_dag|t3_dag_eval_mask|maskDec|sealSettle|batchSettle|bristol|wrk|garbl|t4_export|gf_?mul|cl_?mul|kos15|kos_|la_?and|haand|base_?ot|fpre_|blk128|cchash|wrktool|sealworker|seal_worker'; then
  echo 'FAIL review: crypto, TFHE, T4 or WRK symbol found in build/pontoond' >&2
  exit 1
fi
if rg -q '\bdefault[[:space:]]*:' src/pontoond; then
  echo 'FAIL review: default arm found in src/pontoond switch' >&2
  exit 1
fi
# S15c (Q-S15c-2 (a), OI-33): getentropy is the only randomness source in src/pontoond.
if rg -q '\b(rand_r|srand|srandom|srandomdev|initstate|setstate|[dejlmn]rand48|srand48|seed48|lcong48|arc4random[A-Za-z0-9_]*|getrandom|SecRandomCopyBytes|CCRandomGenerateBytes)\b|\b(rand|random)[[:space:]]*\(|/dev/u?random' src/pontoond; then
  echo 'FAIL review: banned randomness source found in src/pontoond' >&2
  exit 1
fi
if printf '%s\n' "$syms" | rg -q ' _?(rand|rand_r|srand|random|srandom|srandomdev|initstate|setstate|[dejlmn]rand48|srand48|seed48|lcong48|arc4random[A-Za-z0-9_]*|getrandom|SecRandomCopyBytes|CCRandomGenerateBytes)(@[^[:space:]]*|\$[^[:space:]]*)?$'; then
  echo 'FAIL review: banned randomness symbol found in build/pontoond' >&2
  exit 1
fi
if ! printf '%s\n' "$syms" | rg -q ' _?getentropy(@[^[:space:]]*|\$[^[:space:]]*)?$'; then
  echo 'FAIL review: getentropy symbol missing from build/pontoond' >&2
  exit 1
fi
# S14b2 (Q-S14b2-1 (a)): build/sealworker stays isolated. The pontoond rows above
# ban its names. langc must have zero sealworker, TFHE and crypto link inputs and
# zero such symbols. The link lines must be found (a renamed variable is a FAIL).
lmk=$(awk '/^[[:space:]]*#/ { next } /^(SRC|FRONT|TARGET)[[:space:]]*[:+?]?=/ { print; next } /^build\/langc[[:space:]]*:/ { in_l=1; print; next } in_l && /^\t/ { print; next } { in_l=0 }' Makefile)
if ! printf '%s\n' "$lmk" | rg -q '^SRC[[:space:]]*=.*src/main\.c' \
   || ! printf '%s\n' "$lmk" | rg -q '^build/langc[[:space:]]*:' \
   || ! printf '%s\n' "$lmk" | rg -q '^\t.*-o build/langc '; then
  echo 'FAIL review: langc link lines not found in Makefile' >&2
  exit 1
fi
if printf '%s\n' "$lmk" | rg -q -i 'sealworker|seal_worker|crypto|tfhe|poseidon'; then
  echo 'FAIL review: Makefile links sealworker, TFHE or crypto into langc' >&2
  exit 1
fi
lsyms=$(nm build/langc | awk '!(NF >= 3 && $2 == "a")')
test -n "$lsyms"
if printf '%s\n' "$lsyms" | rg -q -i 'sealworker|seal_worker|tfhe_|poseidon_'; then
  echo 'FAIL review: sealworker, TFHE or Poseidon symbol found in build/langc' >&2
  exit 1
fi
# S14b (Q-S1-8 (a), Q-S4-2 (a), OI-18): guest unmask stays sealed; open has no stray non-law caller.
printf 'def maskLeak : Sealed Amount -> Amount -> Amount := fun (c : Sealed Amount) (r : Amount) => open Amount (unmask (maskDec c r))\n' >"$tmp/mask-leak.lang"
status=0
build/langc check "$tmp/mask-leak.lang" >"$tmp/got" 2>"$tmp/err" || status=$?
test "$status" = 1
test ! -s "$tmp/got"
case "$(cat "$tmp/err")" in
  'langc: REFUSE_OPEN:'*) ;;
  *) echo "FAIL review: maskLeak gave $(cat "$tmp/err")" >&2; exit 1 ;;
esac
bad_open=$(awk '
  /^[[:space:]]*--/ { next }
  /^(law )?def [A-Za-z0-9_]+/ { d = ($1 == "law" ? $3 : $2) }
  /(^|[^A-Za-z0-9_])open([^A-Za-z0-9_]|$)/ {
    if (d != "open" && d != "openSeal" && d != "openBind" && d != "maskDecOk" &&
        d != "batchSettle" && d != "batchSettleSmall" && d != "batchSettleSize" &&
        d != "batchSettleCert" && d != "batchSettleElim")
      print d
  }
' domain/domain.lang)
if [ -n "$bad_open" ]; then
  echo "FAIL review: unexpected open caller in domain/domain.lang: $bad_open" >&2
  exit 1
fi
# S16a (Q-S16-2 (a), docs/MCP.md): langc mcp is a local stdio server. langc has
# zero network, curl and pontoond link inputs and symbols. pontoond has zero MCP
# and JSON reader inputs and symbols. src/mcp.c and src/main.c have no default:
# arm. src/mcp.c calls no function of src/main.c.
if printf '%s\n' "$lmk" | rg -q -i 'curl|socket|pontoond'; then
  echo 'FAIL review: Makefile links curl, a socket unit or pontoond into langc' >&2
  exit 1
fi
if printf '%s\n' "$lsyms" | rg -q -i 'curl_easy|pontoond| _?(socket|connect|bind|listen)(@[^[:space:]]*|\$[^[:space:]]*)?$'; then
  echo 'FAIL review: network, curl or pontoond symbol found in build/langc' >&2
  exit 1
fi
if rg -q 'mcp_|MCP_|mcp\.h|jsonin' src/pontoond || rg -q '^PONTOOND[A-Z_]*[[:space:]]*=.*(mcp|jsonin)' Makefile; then
  echo 'FAIL review: MCP or JSON reader input found in pontoond' >&2
  exit 1
fi
if printf '%s\n' "$syms" | rg -q 'mcp_serve|MCP_TOOLS|jsonin|json_in_'; then
  echo 'FAIL review: MCP or JSON reader symbol found in build/pontoond' >&2
  exit 1
fi
if rg -q '^[[:space:]]*default[[:space:]]*:' src/mcp.c src/main.c; then
  echo 'FAIL review: default: arm found in src/mcp.c or src/main.c' >&2
  exit 1
fi
"${CC:-cc}" -std=c99 -Isrc -c -o "$tmp/mcp.o" src/mcp.c
"${CC:-cc}" -std=c99 -Isrc -c -o "$tmp/main.o" src/main.c
nm "$tmp/main.o" | awk 'NF >= 3 && $2 ~ /^[A-TV-Z]$/ { print $3 }' >"$tmp/main.defs"
nm -u "$tmp/mcp.o" | awk '{ print $NF }' >"$tmp/mcp.undef"
test -s "$tmp/main.defs"
test -s "$tmp/mcp.undef"
if rg -q -x -F -f "$tmp/main.defs" "$tmp/mcp.undef"; then
  echo 'FAIL review: src/mcp.c calls a function of src/main.c' >&2
  exit 1
fi
# S17a1 (Q-S17-9 (a), OI-5): x402 wire guards.
# g4: only the OI-1 PASS Base Sepolia USDC asset constant (count = 1).
hex40=$(rg -o '0x[0-9a-fA-F]{40}' src/serve test/servetool.c test/x402stub.c | wc -l | tr -d ' ')
if [ "$hex40" != "1" ]; then
  echo "FAIL review: expected 1 40-hex literal in serve/stub/servetool, got $hex40" >&2
  exit 1
fi
# g5: zero default: arms in src/serve, test/servetool.c and test/x402stub.c.
if rg -q '^[[:space:]]*default[[:space:]]*:' src/serve test/servetool.c test/x402stub.c; then
  echo 'FAIL review: default: arm found in serve/stub/servetool' >&2
  exit 1
fi
# S17a2 (Q-S17-3 (a)): socket and libcurl guard.
# g3: a socket call or a curl_ name is permitted only in src/serve,
# src/pontoond/member.c, test/memberrun.c, test/x402stub.c and test/servetool.c.
bad_net=$(rg -l '\b(socket|bind|listen|accept|connect)\(|curl_' -g '*.[ch]' src test | rg -v -x 'src/serve/.*|src/pontoond/member\.c|test/memberrun\.c|test/x402stub\.c|test/servetool\.c' || true)
if [ -n "$bad_net" ]; then
  echo "FAIL review: socket call or curl_ name found outside the serve allow list: $bad_net" >&2
  exit 1
fi
if ! rg -q 'curl_easy_perform' src/serve/x402.c; then
  echo 'FAIL review: the g3 pattern has no known match in src/serve/x402.c' >&2
  exit 1
fi
# S17b1 (Q-S17-1 (a)): build/langc-serve link guards.
# g1: the SERVE, SERVE_MCP_CLOSURE and SERVE_BIN lists and the
# build/langc-serve rule have no src/main.c, crypto, seal worker or pontoond
# input.
smk=$(awk '/^[[:space:]]*#/ { next } /^(SERVE|SERVE_MCP_CLOSURE|SERVE_BIN)[[:space:]]*[:+?]?=/ { print; next } /^build\/langc-serve[[:space:]]*:/ { in_s=1; print; next } in_s && /^\t/ { print; next } { in_s=0 }' Makefile)
if ! printf '%s\n' "$smk" | rg -q '^build/langc-serve[[:space:]]*:'; then
  echo 'FAIL review: no build/langc-serve rule in Makefile' >&2
  exit 1
fi
if printf '%s\n' "$smk" | rg -q -i 'src/pontoond|src/crypto|sealworker|tfhe|poseidon|src/main\.c|\$\((SRC|TARGET|CRYPTO[A-Z_]*|PONTOOND[A-Z_]*|SEAL_WORKER|T3_TOOL)\)'; then
  echo 'FAIL review: Makefile links src/main.c, a crypto unit, the seal worker or pontoond into langc-serve' >&2
  exit 1
fi
# g2: build/langc-serve has the libcurl client and no crypto, seal worker or
# pontoond symbol.
ssyms=$(nm build/langc-serve | awk '!(NF >= 3 && $2 == "a")')
if ! printf '%s\n' "$ssyms" | rg -q 'curl_easy'; then
  echo 'FAIL review: no curl_easy symbol in build/langc-serve' >&2
  exit 1
fi
if printf '%s\n' "$ssyms" | rg -q -i 'sealworker|seal_worker|tfhe_|poseidon_|pontoond'; then
  echo 'FAIL review: crypto, seal worker or pontoond symbol found in build/langc-serve' >&2
  exit 1
fi
# S20 (Q-S20-3 (a)): exercise the check-baseline output recipes without Python,
# Rust, or the network. A producer that exits non-zero or prints wrong bytes
# must fail.
token_root="$tmp/tokens"
mkdir -p "$token_root/build/tokens" "$token_root/bin" \
  "$token_root/test/baseline/rust/target/debug"
printf 'test/eval/pool ruleOk 10000 5 => 1\ntest/eval/pool ruleOk 10001 5 => 0\n' \
  >"$token_root/expect.txt"
MAKEFLAGS='' make -n check-baseline TOKEN_PROGRAMS=pool \
  TOKEN_EXPECT=expect.txt >"$tmp/token-make"
awk '/^for g in /' "$tmp/token-make" >"$tmp/token-recipes"
test "$(wc -l <"$tmp/token-recipes")" -eq 2
cat >"$token_root/bin/producer" <<'EOF'
#!/bin/sh
case "$0" in
  */langc)
    case "$*" in
      *'ruleOk 10000 5') printf '1\n'; exit "${TOKEN_LANGC_EXIT:-0}" ;;
      *'ruleOk 10001 5') printf '0\n'; exit 0 ;;
      *) exit 2 ;;
    esac
    ;;
  */python3)
    if [ "${TOKEN_PYTHON_BAD:-0}" = 1 ]; then
      printf '1\n1\n'
    else
      printf '1\n0\n'
    fi
    exit "${TOKEN_PYTHON_EXIT:-0}"
    ;;
  */pool)
    if [ "${TOKEN_RUST_BAD:-0}" = 1 ]; then
      printf '1\n1\n'
    else
      printf '1\n0\n'
    fi
    exit "${TOKEN_RUST_EXIT:-0}"
    ;;
  *) exit 2 ;;
esac
EOF
chmod +x "$token_root/bin/producer"
cp "$token_root/bin/producer" "$token_root/build/langc"
cp "$token_root/bin/producer" "$token_root/bin/python3"
cp "$token_root/bin/producer" "$token_root/test/baseline/rust/target/debug/pool"
run_token_recipes() {
  rm -f "$token_root/build/tokens/"*
  while IFS= read -r recipe; do
    (cd "$token_root" && PATH="$token_root/bin:$PATH" sh -c "$recipe") || return 1
  done <"$tmp/token-recipes"
}
TOKEN_LANGC_EXIT=0 TOKEN_PYTHON_EXIT=0 TOKEN_RUST_EXIT=0
TOKEN_PYTHON_BAD=0 TOKEN_RUST_BAD=0
export TOKEN_LANGC_EXIT TOKEN_PYTHON_EXIT TOKEN_RUST_EXIT TOKEN_PYTHON_BAD TOKEN_RUST_BAD
run_token_recipes
for producer in langc python rust; do
  TOKEN_LANGC_EXIT=0 TOKEN_PYTHON_EXIT=0 TOKEN_RUST_EXIT=0
  TOKEN_PYTHON_BAD=0 TOKEN_RUST_BAD=0
  case "$producer" in
    langc) TOKEN_LANGC_EXIT=7 ;;
    python) TOKEN_PYTHON_EXIT=7 ;;
    rust) TOKEN_RUST_EXIT=7 ;;
  esac
  if run_token_recipes >"$tmp/token-got" 2>"$tmp/token-err"; then
    echo "FAIL tokens: accepted failed $producer producer"
    exit 1
  fi
done
for producer in python rust; do
  TOKEN_LANGC_EXIT=0 TOKEN_PYTHON_EXIT=0 TOKEN_RUST_EXIT=0
  TOKEN_PYTHON_BAD=0 TOKEN_RUST_BAD=0
  case "$producer" in
    python) TOKEN_PYTHON_BAD=1 ;;
    rust) TOKEN_RUST_BAD=1 ;;
  esac
  if run_token_recipes >"$tmp/token-got" 2>"$tmp/token-err"; then
    echo "FAIL tokens: accepted wrong output from $producer producer"
    exit 1
  fi
done
# S20: a corrupted hash in docs/TOKEN-BASELINE.md must fail tokcount --check.
awk '
  /^\| test\/eval\/pool\.lang \|/ {
    n = length($0)
    d = substr($0, n - 2, 1)
    f = (d == "0" ? "1" : "0")
    $0 = substr($0, 1, n - 3) f substr($0, n - 1)
  }
  { print }
' docs/TOKEN-BASELINE.md >"$tmp/bad-report.md"
! cmp -s docs/TOKEN-BASELINE.md "$tmp/bad-report.md"
status=0
build/tokcount --check "$tmp/bad-report.md" >"$tmp/got" || status=$?
test "$status" = 1
test "$(tail -n 1 "$tmp/got")" = 'token report hashes: 5 of 6'
# S20: zero default: arms in test/tokcount.c, and make tokens keeps the
# ANTHROPIC_API_KEY fail-closed guard as its first recipe line (0 network).
if rg -q '\bdefault[[:space:]]*:' test/tokcount.c; then
  echo 'FAIL review: default: arm found in test/tokcount.c' >&2
  exit 1
fi
MAKEFLAGS='' make -n tokens >"$tmp/tok-make-n"
if ! awk 'NR == 1 { exit ($0 ~ /test -n "\$ANTHROPIC_API_KEY"/ ? 0 : 1) }' "$tmp/tok-make-n"; then
  echo 'FAIL review: make tokens is missing the ANTHROPIC_API_KEY fail-closed guard' >&2
  exit 1
fi

# S21: doc consistency (README.md, AGENTS.md, docs/DEMO.md, docs/MILESTONES.md),
# offline demo target, and mintool negative controls (Q-S21-2, Q-S21-6 to Q-S21-9).
n_base_rows=$(build/langc base | wc -l | tr -d ' ')
test "$n_base_rows" = 27
n_laws=$(rg -c '^  \{"[A-Z][0-9]", PLAN_' src/front/plantab.c)
n_dis=$(rg -c 'PLAN_DISCHARGED,' src/front/plantab.c)
n_ass=$(rg -c 'PLAN_ASSUMED,' src/front/plantab.c)
n_tgt=$(rg -c 'PLAN_AT_TARGET,' src/front/plantab.c)
n_ext=$(rg -c 'PLAN_EXTERNAL,' src/front/plantab.c)
test "$n_laws" = 26
test "$n_dis" = 16
test "$n_ass" = 5
test "$n_tgt" = 2
test "$n_ext" = 3
n_codes_all=$(rg -c '^  \{"[A-Z0-9_]+",' src/front/codes.c)
n_codes_ref=$(rg -c '^  \{"REFUSE_' src/front/codes.c)
test "$n_codes_all" = 71
test "$n_codes_ref" = 27
n_t1=$(build/langc --kit abi domain/t1.lang | wc -l | tr -d ' ')
n_wrk=$(build/langc --kit abi domain/wrk.lang | wc -l | tr -d ' ')
n_seal=$(build/langc --kit abi domain/seal.lang | wc -l | tr -d ' ')
test "$n_t1" = 10
test "$n_wrk" = 19
test "$n_seal" = 8
n_ex=$(ls examples/skill/g*.lang | wc -l | tr -d ' ')
test "$n_ex" = 5
n_formers=$(rg -c '^\| F[0-9]' formers/tcc-wasm.md)
n_formers_done=$(awk -F'|' '/^\| F[0-9]/ && $4 ~ /^ DONE/ {n++} END {print n + 0}' formers/tcc-wasm.md)
n_formers_part=$(awk -F'|' '/^\| F[0-9]/ && $4 ~ /^ PARTIAL/ {n++} END {print n + 0}' formers/tcc-wasm.md)
test "$n_formers" = 15
test "$n_formers_done" = 14
test "$n_formers_part" = 1
n_mcp=$(awk '/^typedef enum \{/ {p = 1; next} /^\} McpTool;/ {p = 0} p' src/mcp.h | rg -c 'MCP_TOOL_')
test "$n_mcp" = 11
mcp_ver=$(awk -F'"' '/^#define MCP_PROTOCOL_VERSION / {print $2}' src/mcp.h)
test "$mcp_ver" = '2025-11-25'
n_routes=$(rg -c '^\| `(GET|POST) /' docs/SERVE.md)
test "$n_routes" = 13
fund_ver=$(awk -F'"' '/"version"/ {print $4; exit}' funding.json)
oas_ver=$(awk -F'"' '/"openapi"/ {print $4; exit}' openapi.yaml)
srv_ver=$(awk -F'"' '/"version"/ {print $4; exit}' server.json)
test "$fund_ver" = 'v1.1.1'
test "$oas_ver" = '3.1.0'
test "$srv_ver" = '0.1.0'
n_bins=$(awk '/^build:/ {print NF - 1}' Makefile)
test "$n_bins" = 20

awk '/^<!-- tokcount end -->/ {p = 0} p; /^<!-- tokcount begin -->/ {p = 1}' docs/TOKEN-BASELINE.md >"$tmp/tok-block.txt"
lang_bytes=$(awk '$1 == "|" && $2 ~ /\.lang$/ {s += $4} END {print s + 0}' "$tmp/tok-block.txt")
lang_est=$(awk '$1 == "|" && $2 ~ /\.lang$/ {s += $6} END {print s + 0}' "$tmp/tok-block.txt")
py_bytes=$(awk '$1 == "|" && $2 ~ /\.py$/ {s += $4} END {print s + 0}' "$tmp/tok-block.txt")
py_est=$(awk '$1 == "|" && $2 ~ /\.py$/ {s += $6} END {print s + 0}' "$tmp/tok-block.txt")
rs_bytes=$(awk '$1 == "|" && $2 ~ /\.rs$/ {s += $4} END {print s + 0}' "$tmp/tok-block.txt")
rs_est=$(awk '$1 == "|" && $2 ~ /\.rs$/ {s += $6} END {print s + 0}' "$tmp/tok-block.txt")
py_ratio=$(awk '/^ratio of the estimates \(the 2 Python files / {print $NF}' "$tmp/tok-block.txt")
rs_ratio=$(awk '/^ratio of the estimates \(the 2 Rust files / {print $NF}' "$tmp/tok-block.txt")
test "$lang_bytes" = 6842
test "$lang_est" = 1711
test "$py_bytes" = 14727
test "$py_est" = 3682
test "$rs_bytes" = 17603
test "$rs_est" = 4401
test "$py_ratio" = '2.15'
test "$rs_ratio" = '2.57'

demo_expect=$(awk -F'|' '$1 == "demo.log" {print $4}' test/pontoond/expect.txt)
demo_reused_expect=$(awk -F'|' '$1 == "demo-reused.log" {print $4}' test/pontoond/expect.txt)
test -n "$demo_expect"
test "$demo_reused_expect" = 'reject reused'
demo_nf=$(printf '%s\n' "$demo_expect" | awk '{for (i=1; i<=NF; i++) if ($i ~ /^nf=/) {sub(/^nf=/, "", $i); print $i}}')
demo_rel=$(printf '%s\n' "$demo_expect" | awk '{for (i=1; i<=NF; i++) if ($i ~ /^rel=/) {sub(/^rel=/, "", $i); print $i}}')
demo_rel_amt=$(printf '%s\n' "$demo_expect" | awk '{for (i=1; i<=NF; i++) if ($i ~ /^rel_amount=/) {sub(/^rel_amount=/, "", $i); print $i}}')
test "$demo_nf" = 4
test "$demo_rel" = 4
test "$demo_rel_amt" = 489

rg -q -F -- "take $lang_est estimated tokens ($lang_bytes bytes)" README.md
rg -q -F -- "take $py_est estimated tokens ($py_bytes bytes," README.md
rg -q -F -- "${py_ratio}x) in Python and $rs_est estimated tokens ($rs_bytes bytes, ${rs_ratio}x) in Rust" README.md
rg -q -F -- '`ceil(bytes / 4)`' README.md
rg -q -F -- 'not a tokenizer count' README.md
rg -q -F -- '4 of 4 outputs' README.md
rg -q -F -- "$n_formers type formers: $n_formers_done DONE, $n_formers_part PARTIAL" README.md
rg -q -F -- "$n_dis DISCHARGED, $n_ass ASSUMED, $n_tgt AT TARGET, $n_ext EXTERNAL" README.md
rg -q -F -- "one of $n_codes_all diagnostic codes ($n_codes_ref "'`REFUSE_*`' README.md
rg -q -F -- '`domain/t1.lang` ('"$n_t1"' entries)' README.md
rg -q -F -- '`domain/wrk.lang` ('"$n_wrk"' entries)' README.md
rg -q -F -- '`domain/seal.lang` ('"$n_seal"' entries)' README.md
rg -q -F -- "serves $n_mcp authoring and export" README.md
rg -q -F -- '(MCP `'"$mcp_ver"'`' README.md
rg -q -F -- "gives $n_routes HTTP routes" README.md
rg -q -F -- '$0.01 to $0.20 USDC on Base' README.md
rg -q -F -- "$n_ex graded examples" README.md
rg -q -F -- "builds all $n_bins binaries" README.md
rg -q -F -- '`nf='"$demo_nf"'`, `rel='"$demo_rel"'`, `rel_amount='"$demo_rel_amt"'`' README.md
rg -q -F -- "$fund_ver" README.md
rg -q -F -- "$oas_ver" README.md
rg -q -F -- "$srv_ver" README.md
rg -q -F -- 'docs/DEMO.md' README.md
rg -q -F -- 'docs/MILESTONES.md' README.md
rg -q -F -- 'docs/R2-MINIMALITY.md' README.md

rg -q -F -- "$n_base_rows base rows / 32 base names and $n_laws laws: $n_dis DISCHARGED, $n_ass ASSUMED," AGENTS.md
rg -q -F -- "$n_tgt AT TARGET, $n_ext EXTERNAL" AGENTS.md
rg -q -F -- "$n_codes_all codes, $n_codes_ref "'`REFUSE_*`' AGENTS.md
rg -q -F -- "builds all $n_bins binaries" AGENTS.md
rg -q -F -- 'MCP `'"$mcp_ver"'`' AGENTS.md
rg -q -F -- "$n_routes HTTP routes" AGENTS.md
rg -q -F -- '$0.01 to $0.20 USDC on Base' AGENTS.md
rg -q -F -- "$fund_ver" AGENTS.md
rg -q -F -- "$oas_ver" AGENTS.md
rg -q -F -- "$srv_ver" AGENTS.md
rg -q -F -- 'docs/DEMO.md' AGENTS.md
rg -q -F -- 'docs/MILESTONES.md' AGENTS.md
rg -q -F -- 'docs/R2-MINIMALITY.md' AGENTS.md

if rg -q -F '(DRAFT)' README.md AGENTS.md; then
  echo 'FAIL docs: found (DRAFT) in README.md or AGENTS.md'
  exit 1
fi
if rg -q -F '(planned)' README.md AGENTS.md; then
  echo 'FAIL docs: found (planned) in README.md or AGENTS.md'
  exit 1
fi

rg -q -x -F -- 'The T1 demo (`test/pontoond/demo.log`) replays `attest`, `quote` and `release` as sequential plaintext entries. T1 has no batch-settlement log record yet (`docs/PLAN.md` section 13, `OI-44`). The guest tests in `test/eval/batch.lang` exercise `batchSettle` and its aggregate asset flow (`OI-41` closed in S23). The `seal.wasm` checks in `domain/seal.lang` and `test/sealworker.c` cover single-move settlement.' docs/DEMO.md
rg -q -x -F -- 'Disclosure (OI-42): in the T1 log grammar (`src/pontoond/replay.c`), only `amend` entries carry `am_sig` committee signatures checked against threshold `t` (`govAmendT1`); `attest` and `release` log entries carry no per-entry `Certificate`, so `demo.log` enforces the raised pool fee (`9950`) on deposit 4 and records `governance.next.threshold = 3`, while per-move threshold `t` enforcement is left to a later slice (`docs/PLAN.md` section 13, `OI-42`).' docs/DEMO.md
test "$(awk 'NR==3' docs/MILESTONES.md)" = 'These milestones are candidates only; the USER runs any campaign.'

MAKEFLAGS='' make -n demo >"$tmp/demo-plan.txt"
rg -q -x -F -- 'mkdir -p build/demo' "$tmp/demo-plan.txt"
rg -q -x -F -- 'build/langc --kit build domain/t1.lang -o build/demo/t1.wasm' "$tmp/demo-plan.txt"
rg -q -x -F -- 'build/pontoond replay build/demo/t1.wasm test/pontoond/demo.log' "$tmp/demo-plan.txt"
rg -q -x -F -- 'build/pontoond replay --json build/demo/t1.wasm test/pontoond/demo.log' "$tmp/demo-plan.txt"
mkdir -p build/demo
build/langc --kit build domain/t1.lang -o build/demo/t1.wasm
build/pontoond replay build/demo/t1.wasm test/pontoond/demo.log >"$tmp/demo-text.out"
printf '%s\n' "$demo_expect" >"$tmp/demo-text.want"
if ! cmp -s "$tmp/demo-text.out" "$tmp/demo-text.want"; then
  echo 'FAIL demo: replay text mismatch'
  exit 1
fi
build/pontoond replay --json build/demo/t1.wasm test/pontoond/demo.log >"$tmp/demo-json.out"
awk 'NR==1' test/pontoond/json/demo.json >"$tmp/demo-json.want"
if ! cmp -s "$tmp/demo-json.out" "$tmp/demo-json.want"; then
  echo 'FAIL demo: replay json mismatch'
  exit 1
fi
demo_rc=0
build/pontoond replay build/demo/t1.wasm test/pontoond/demo-reused.log >"$tmp/demo-reused.out" 2>"$tmp/demo-reused.err" || demo_rc=$?
if [ "$demo_rc" -ne 1 ] || [ -s "$tmp/demo-reused.err" ] || [ "$(cat "$tmp/demo-reused.out")" != "$demo_reused_expect" ]; then
  echo "FAIL demo: demo-reused mismatch (exit $demo_rc)"
  exit 1
fi

if rg -q '\bdefault[[:space:]]*:' test/mintool.c; then
  echo 'FAIL review: default: arm found in test/mintool.c' >&2
  exit 1
fi
for kind in bad-waiver bad-corpus bad-witness-unused bad-role-drop bad-role-name; do
  rc=0
  build/mintool --negative "$kind" >"$tmp/min-neg.out" 2>"$tmp/min-neg.err" || rc=$?
  if [ "$rc" -ne 1 ] || [ -s "$tmp/min-neg.out" ] || ! rg -q '^FAIL:' "$tmp/min-neg.err"; then
    echo "FAIL mintool negative $kind: exit $rc"
    exit 1
  fi
done
echo 'review regressions: passed'
