#!/bin/sh
# The kit gate. `make check` runs it from the kit directory after the build.
set -eu
fail=0
count=0
# kit LIST FILE prints --kit when FILE is a line of LIST. A row whose text uses a
# kit name or a Nat or word literal is a kit row (orbit-lang S3); the others run
# in guest mode.
kit() {
  if [ -f "$1" ] && rg -q -x -F "$2" "$1"; then echo --kit; fi
}
for prog in examples/*.lang; do
  out=$(build/langc $(kit examples/kit.txt "${prog#examples/}") check "$prog" 2>&1) || true
  count=$((count + 1))
  if [ "$out" != "ok" ]; then
    echo "FAIL $prog: $out"
    fail=$((fail + 1))
  fi
done
echo "examples: $count checked, $fail failed"

tmp=${TMPDIR:-/tmp}/langc-gate.$$
mkdir -p "$tmp"
awk 'BEGIN { printf "def deep : Nat := " } { } END {
  for (i = 0; i < 1100; i++) printf "("; printf "1"; for (i = 0; i < 1100; i++) printf ")"; print "" }' </dev/null >"$tmp/deep.lang"

# refusals DIR LABEL: each line of DIR/expect.txt is `FILE CODE`. `langc check`
# must exit 1 and print `langc: CODE: ...` on stderr.
refusals() {
  checked=0
  while read -r file code; do
    path="$1/$file"
    [ "$file" = "deep.lang" ] && path="$tmp/deep.lang"
    status=0
    build/langc $(kit "$1/kit.txt" "$file") check "$path" 2>"$tmp/err" >/dev/null || status=$?
    first=$(head -n 1 "$tmp/err")
    checked=$((checked + 1))
    case "$status:$first" in
      "1:langc: $code: "*) ;;
      *) echo "FAIL $file: want exit 1 and $code, got exit $status: $first"; fail=$((fail + 1)) ;;
    esac
  done <"$1/expect.txt"
  echo "$2 refusals: $checked checked"
}
refusals test/parse parse
refusals test/check check

# A REFUSE_KIT row refuses a kit item in guest mode only: `langc --kit check`
# must print ok.
kit_only=0
while read -r file code; do
  [ "$code" = "REFUSE_KIT" ] || continue
  status=0
  out=$(build/langc --kit check "test/check/$file" 2>&1) || status=$?
  kit_only=$((kit_only + 1))
  if [ "$status:$out" != "0:ok" ]; then
    echo "FAIL $file: want ok under --kit, got exit $status: $out"
    fail=$((fail + 1))
  fi
done <test/check/expect.txt
echo "kit-only refusals: $kit_only checked"

# A refl refusal shows both normal forms.
build/langc $(kit test/check/kit.txt bad-refl.lang) check test/check/bad-refl.lang 2>"$tmp/err" >/dev/null || true
if ! rg -q -F 'the path at i1 is some 1201, but the type needs some 1200' "$tmp/err"; then
  echo "FAIL bad-refl.lang: the message does not show both normal forms"
  fail=$((fail + 1))
fi

# A REFUSE_CLOCK refusal (kernel REFUSE_TIME) names the op-count form.
time_hint=0
build/langc $(kit test/check/kit.txt time-block.lang) check test/check/time-block.lang 2>"$tmp/err" >/dev/null || true
time_hint=$((time_hint + 1))
if ! rg -q -F 'count operations: a position is `len r` (an OpPos) and a deadline is a count of later operations' "$tmp/err"; then
  echo "FAIL time-block.lang: the message does not name the op-count form"
  fail=$((fail + 1))
fi
echo "time hint: $time_hint checked"

# S9 (Q-S9-1 (a)): a mapped code ends the text line with the kernel code.
# A code that is its own kernel code has no such end.
kernel_suffix=0
build/langc $(kit test/check/kit.txt guest-list.lang) check test/check/guest-list.lang 2>"$tmp/err" >/dev/null || true
kernel_suffix=$((kernel_suffix + 1))
if ! rg -q '^langc: REFUSE_FORMER: .* \(kernel REFUSE_CELL\)$' "$tmp/err"; then
  echo "FAIL guest-list.lang: the text line does not end with (kernel REFUSE_CELL)"
  fail=$((fail + 1))
fi
build/langc $(kit test/check/kit.txt law-guest.lang) check test/check/law-guest.lang 2>"$tmp/err" >/dev/null || true
kernel_suffix=$((kernel_suffix + 1))
if ! rg -q '^langc: REFUSE_DATA: ' "$tmp/err" || rg -q -F '(kernel ' "$tmp/err"; then
  echo "FAIL law-guest.lang: the text line has a kernel suffix, but the kernel code is the code"
  fail=$((fail + 1))
fi
echo "kernel suffix: $kernel_suffix checked"

# S9 (Q-S9-3 (a)): `langc check --json`. Each refusal row exits 1 with its
# code and a hint on stdout and nothing on stderr. Each line of
# test/json/expect.txt is `PATH STATUS FILE`: the stdout is test/json/FILE.
# A row runs with --kit when the kit.txt of its folder has its file.
json_rows=0
json_refused() {
  while read -r file code; do
    path="$1/$file"
    [ "$file" = "deep.lang" ] && path="$tmp/deep.lang"
    status=0
    build/langc $(kit "$1/kit.txt" "$file") check --json "$path" >"$tmp/json" 2>"$tmp/err" || status=$?
    json_rows=$((json_rows + 1))
    if [ "$status" -ne 1 ] || [ -s "$tmp/err" ] || ! rg -q -F "\"code\":\"$code\"," "$tmp/json" || ! rg -q -F '"hint":"' "$tmp/json"; then
      echo "FAIL json $file: want exit 1, $code, a hint and no stderr, got exit $status: $(head -c 200 "$tmp/json")"
      fail=$((fail + 1))
    fi
  done <"$1/expect.txt"
}
json_refused test/parse
json_refused test/check
echo "json refusals: $json_rows checked"
json_lines=0
while read -r path want_status want; do
  status=0
  build/langc $(kit "${path%/*}/kit.txt" "${path##*/}") check --json "$path" >"$tmp/json" 2>"$tmp/err" || status=$?
  json_lines=$((json_lines + 1))
  if [ "$status" -ne "$want_status" ] || [ -s "$tmp/err" ] || ! cmp -s "$tmp/json" "test/json/$want"; then
    echo "FAIL json $path: want exit $want_status and test/json/$want, got exit $status: $(head -c 200 "$tmp/json")"
    fail=$((fail + 1))
  fi
done <test/json/expect.txt
for args in "check --json" "check --json $tmp/missing.lang"; do
  status=0
  build/langc $args >"$tmp/json" 2>/dev/null || status=$?
  json_lines=$((json_lines + 1))
  if [ "$status" -ne 2 ] || [ -s "$tmp/json" ]; then
    echo "FAIL json $args: want exit 2 and no JSON, got exit $status"
    fail=$((fail + 1))
  fi
done
echo "json lines: $json_lines checked"

# S12 (T5 static JSON report, Q-S12-1 (a), Q-S12-2 (a), Q-S12-4 (a)).
report_lines=0
while read -r rpath rmode want_status want; do
  kflag=""
  [ "$rmode" = "kit" ] && kflag="--kit"
  status=0
  build/langc $kflag report "$rpath" >"$tmp/json" 2>"$tmp/err" || status=$?
  report_lines=$((report_lines + 1))
  if [ "$status" -ne "$want_status" ] || [ -s "$tmp/err" ] || ! cmp -s "$tmp/json" "test/json/$want"; then
    echo "FAIL report $rpath: want exit $want_status and test/json/$want, got exit $status: $(head -c 200 "$tmp/json")"
    fail=$((fail + 1))
  fi
done <test/json/report-expect.txt
for args in "report" "report $tmp/missing.lang" "report examples/base.lang extra"; do
  status=0
  build/langc $args >"$tmp/json" 2>"$tmp/err" || status=$?
  report_lines=$((report_lines + 1))
  if [ "$status" -ne 2 ] || [ -s "$tmp/json" ] || [ ! -s "$tmp/err" ]; then
    echo "FAIL report $args: want exit 2, no JSON and stderr, got exit $status"
    fail=$((fail + 1))
  fi
done
echo "report lines: $report_lines checked"
report_examples=0
for prog in examples/*.lang; do
  status=0
  build/langc $(kit examples/kit.txt "${prog#examples/}") report "$prog" >"$tmp/json" 2>"$tmp/err" || status=$?
  report_examples=$((report_examples + 1))
  if [ "$status" -ne 0 ] || [ -s "$tmp/err" ] || ! rg -q -F '"schema":"pontoon-t5-static-v1",' "$tmp/json" || ! rg -q -F '"ok":true,' "$tmp/json"; then
    echo "FAIL report example $prog: got exit $status: $(head -c 200 "$tmp/json")"
    fail=$((fail + 1))
  fi
done
echo "report examples: $report_examples checked"

# fmt (S9, Q-S9-4 (a)). For the domain, each example and each test/crypto
# program F, the fmt text A of F is canonical: fmt A is A, and fmt A --check
# exits 0 with no output. S9 does not rewrite F. For each test/fmt/X.canon,
# the fmt text of test/fmt/X.lang is X.canon, and fmt --check accepts X.canon.
# fmt --check refuses test/fmt/check.lang at line 3, and an unknown fmt
# argument is a usage error (exit 2).
fmt_rows=0
for f in domain/domain.lang examples/*.lang test/crypto/*.lang; do
  status=0
  build/langc fmt "$f" >"$tmp/fmt-a.lang" 2>"$tmp/fmt.err" || status=$?
  build/langc fmt "$tmp/fmt-a.lang" >"$tmp/fmt-b.lang" 2>>"$tmp/fmt.err" || status=$((status + 10))
  build/langc fmt "$tmp/fmt-a.lang" --check >"$tmp/fmt.out" 2>>"$tmp/fmt.err" || status=$((status + 100))
  if [ "$status" -eq 0 ] && cmp -s "$tmp/fmt-a.lang" "$tmp/fmt-b.lang" && [ ! -s "$tmp/fmt.out" ] && [ ! -s "$tmp/fmt.err" ]; then
    fmt_rows=$((fmt_rows + 1))
  else
    echo "FAIL fmt $f: exit $status: $(head -n 1 "$tmp/fmt.err")"
    fail=$((fail + 1))
  fi
done
echo "fmt idempotent: $fmt_rows checked"
fmt_texts=0
for c in test/fmt/*.canon; do
  f=${c%.canon}.lang
  status=0
  build/langc fmt "$f" >"$tmp/fmt-a.lang" 2>"$tmp/fmt.err" || status=$?
  build/langc fmt --check "$c" >"$tmp/fmt.out" 2>>"$tmp/fmt.err" || status=$((status + 10))
  if [ "$status" -eq 0 ] && cmp -s "$tmp/fmt-a.lang" "$c" && [ ! -s "$tmp/fmt.out" ] && [ ! -s "$tmp/fmt.err" ]; then
    fmt_texts=$((fmt_texts + 1))
  else
    echo "FAIL fmt $f: exit $status, want the text of $c: $(head -n 1 "$tmp/fmt.err")"
    fail=$((fail + 1))
  fi
done
echo "fmt texts: $fmt_texts checked"
status=0
build/langc fmt --check test/fmt/check.lang >"$tmp/fmt.out" 2>"$tmp/fmt.err" || status=$?
if [ "$status" -eq 1 ] && [ ! -s "$tmp/fmt.out" ] && [ "$(cat "$tmp/fmt.err")" = "test/fmt/check.lang:3: not canonical" ]; then
  echo "fmt not canonical: 1 checked"
else
  echo "FAIL fmt --check test/fmt/check.lang: exit $status: $(head -n 1 "$tmp/fmt.err")"
  fail=$((fail + 1))
fi
status=0
build/langc fmt test/fmt/check.lang --bad >/dev/null 2>&1 || status=$?
if [ "$status" -eq 2 ]; then
  echo "fmt usage: 1 checked"
else
  echo "FAIL fmt usage: exit $status, want 2"
  fail=$((fail + 1))
fi

# Each line of test/eval/expect.txt is `FILE NAME [ARGS] => OUTPUT`. `langc eval`
# must exit 0 and print OUTPUT.
evals=0
while IFS= read -r line; do
  want=${line#* => }
  set -- ${line%% => *}
  file=$1
  name=$2
  shift 2
  status=0
  # A FILE under test/ is a kit file: the row runs it with --kit (S3).
  path="examples/$file.lang"
  kitarg=$(kit examples/kit.txt "$file.lang")
  case "$file" in
    test/*) path="$file.lang" kitarg=--kit ;;
  esac
  got=$(build/langc $kitarg eval "$path" "$name" "$@" 2>"$tmp/err") || status=$?
  first=$(head -n 1 "$tmp/err")
  evals=$((evals + 1))
  case "$status|$got|$first" in
    "0|$want|"*) ;;
    *) echo "FAIL eval $file $name: want $want, got exit $status: $got $first"; fail=$((fail + 1)) ;;
  esac
done <test/eval/expect.txt
echo "evals: $evals checked"

# Each line of `build/cryptotool` is `FILE NAME ARGS => RESULT` (S8b,
# Q-S8b-1 (a)): FILE is the path of a kit file without `.lang`. `langc --kit
# eval` must exit 0 and print RESULT.
crypto=0
cryptobad=0
status=0
build/cryptotool >"$tmp/crypto.txt" 2>"$tmp/err" || status=$?
if [ "$status" -ne 0 ]; then
  echo "FAIL cryptotool: exit $status: $(head -n 1 "$tmp/err")"
  fail=$((fail + 1))
fi
while IFS= read -r line; do
  want=${line#* => }
  set -- ${line%% => *}
  file=$1
  name=$2
  shift 2
  status=0
  got=$(build/langc --kit eval "$file.lang" "$name" "$@" 2>"$tmp/err") || status=$?
  first=$(head -n 1 "$tmp/err")
  crypto=$((crypto + 1))
  case "$status|$got|$first" in
    "0|$want|"*) ;;
    *) echo "FAIL crypto $file $name $*: want $want, got exit $status: $got $first"; cryptobad=$((cryptobad + 1)); fail=$((fail + 1)) ;;
  esac
done <"$tmp/crypto.txt"
echo "crypto oracle: $crypto rows, $cryptobad mismatches"

# `build/cryptotool noir NAME DIR` does the Groth16 check of the golden proof
# in DIR in C and prints the 14 `def` lines of its domain data (S8c2, Q-S8c2-1
# (b)). Each golden dir of test/noir must give exit 0 and 14 `def` lines.
noir=0
for name in elig elig2 outcome share; do
  status=0
  build/cryptotool noir "$name" "test/noir/$name" >"$tmp/noir.txt" 2>"$tmp/err" || status=$?
  defs=$(rg -c '^def ' "$tmp/noir.txt" || true)
  if [ "$status" -eq 0 ] && [ "$defs" = "14" ]; then
    noir=$((noir + 1))
  else
    echo "FAIL noir $name: want exit 0 and 14 def lines, got exit $status and ${defs:-0}: $(head -n 1 "$tmp/err")"
    fail=$((fail + 1))
  fi
done
echo "noir: $noir golden proofs passed"

# The cmp row (S8c2, D5): the 14 `def` lines of the elig dir must be equal
# to the 14 elig defs of test/crypto/g16.lang. Thus the C reader and the
# guest vector have one source.
build/cryptotool noir elig test/noir/elig 2>/dev/null | rg '^def ' >"$tmp/noir.txt" || true
rg '^def elig(Vk(Alpha|Beta|Gamma|Delta|Ic[0-9])|Prf[ABC]|Pub[0-9]) ' test/crypto/g16.lang >"$tmp/g16.txt" || true
if [ -s "$tmp/g16.txt" ] && cmp -s "$tmp/noir.txt" "$tmp/g16.txt"; then
  echo "noir cmp: the elig defs are equal to test/crypto/g16.lang"
else
  echo "FAIL noir cmp: the elig defs of build/cryptotool and test/crypto/g16.lang differ"
  fail=$((fail + 1))
fi

# The t2 golden proofs (S8c2b): test/noir/t2 holds the 6 pontoon circuits. A
# circuit with 1 public input gives 10 `def` lines. Each dir must give exit 0
# and 10 `def` lines, and these lines must be equal to the defs of the same
# name in test/crypto/t2.lang (the cmp row of each dir).
noirt2=0
for pair in swap:t2Swap attest:t2Attest quote:t2Quote relref:t2Relref elig:t2Elig share:t2Share; do
  dir=${pair%%:*}
  name=${pair#*:}
  status=0
  build/cryptotool noir "$name" "test/noir/t2/$dir" >"$tmp/noir.txt" 2>"$tmp/err" || status=$?
  rg '^def ' "$tmp/noir.txt" >"$tmp/noirdefs.txt" || true
  defs=$(rg -c '^def ' "$tmp/noir.txt" || true)
  rg "^def $name(Vk(Alpha|Beta|Gamma|Delta|Ic[0-9])|Prf[ABC]|Pub[0-9]) " test/crypto/t2.lang >"$tmp/t2.txt" || true
  if [ "$status" -ne 0 ] || [ "$defs" != "10" ]; then
    echo "FAIL noir t2 $dir: want exit 0 and 10 def lines, got exit $status and ${defs:-0}: $(head -n 1 "$tmp/err")"
    fail=$((fail + 1))
  elif cmp -s "$tmp/noirdefs.txt" "$tmp/t2.txt"; then
    noirt2=$((noirt2 + 1))
  else
    echo "FAIL noir t2 cmp $dir: the $name defs of build/cryptotool and test/crypto/t2.lang differ"
    fail=$((fail + 1))
  fi
done
echo "noir t2: $noirt2 golden proofs passed, defs equal to test/crypto/t2.lang"

# S13 (T2 Noir relation export, Q-S13-1 (a), Q-S13-2 (a), Q-S13-4 (a)):
# `langc [--kit] t2 [-o DIR] NAME PROG` validates the DL dg* definition and
# globals against the relation table and exports main.nr (and Nargo.toml with
# -o DIR). Each main.nr must cmp equal to the comment/test-stripped golden
# file; each Nargo.toml must byte-cmp equal.
t2_ok=0
t2_toml=0
t2_kit=0
t2_ref=0
for name in swap attest quote relref elig share; do
  perl test/noir/t2-strip.pl "test/noir/t2/$name/main.nr" >"$tmp/t2-$name.want"
  status=0
  build/langc t2 "$name" domain/domain.lang >"$tmp/t2-$name.out" 2>"$tmp/err" || status=$?
  mkdir -p "$tmp/t2-dir-$name"
  dstatus=0
  build/langc t2 -o "$tmp/t2-dir-$name" "$name" domain/domain.lang >"$tmp/t2-$name.dout" 2>"$tmp/derr" || dstatus=$?
  if [ "$status" -eq 0 ] && [ ! -s "$tmp/err" ] && cmp -s "$tmp/t2-$name.out" "$tmp/t2-$name.want" \
     && [ "$dstatus" -eq 0 ] && [ ! -s "$tmp/t2-$name.dout" ] && [ ! -s "$tmp/derr" ] \
     && cmp -s "$tmp/t2-dir-$name/main.nr" "$tmp/t2-$name.want"; then
    t2_ok=$((t2_ok + 1))
  else
    echo "FAIL t2 export $name: exit $status/$dstatus: $(head -n 1 "$tmp/err") $(head -n 1 "$tmp/derr")"
    fail=$((fail + 1))
  fi
  if [ "$dstatus" -eq 0 ] && cmp -s "$tmp/t2-dir-$name/Nargo.toml" "test/noir/t2/$name/Nargo.toml"; then
    t2_toml=$((t2_toml + 1))
  else
    echo "FAIL t2 toml $name: Nargo.toml differs from test/noir/t2/$name/Nargo.toml"
    fail=$((fail + 1))
  fi
  kstatus=0
  build/langc --kit t2 "$name" domain/domain.lang >"$tmp/t2-$name.kout" 2>"$tmp/kerr" || kstatus=$?
  if [ "$kstatus" -eq 0 ] && [ ! -s "$tmp/kerr" ] && cmp -s "$tmp/t2-$name.kout" "$tmp/t2-$name.out"; then
    t2_kit=$((t2_kit + 1))
  else
    echo "FAIL t2 --kit $name: exit $kstatus: $(head -n 1 "$tmp/kerr")"
    fail=$((fail + 1))
  fi
done
for args in "t2 nope domain/domain.lang" "t2" "t2 swap" "t2 swap $tmp/missing.lang" "t2 swap domain/domain.lang extra" "t2 -o $tmp/t2-no-such-dir swap domain/domain.lang"; do
  status=0
  build/langc $args >"$tmp/out" 2>"$tmp/err" || status=$?
  t2_ref=$((t2_ref + 1))
  if [ "$status" -ne 2 ] || [ -s "$tmp/out" ] || [ ! -s "$tmp/err" ]; then
    echo "FAIL t2 usage/io $args: want exit 2, empty stdout and stderr, got exit $status"
    fail=$((fail + 1))
  fi
done
status=0
build/langc t2 swap examples/base.lang >"$tmp/out" 2>"$tmp/err" || status=$?
t2_ref=$((t2_ref + 1))
if [ "$status" -ne 1 ] || [ -s "$tmp/out" ] || [ ! -s "$tmp/err" ]; then
  echo "FAIL t2 example without dg*: want exit 1, empty stdout and stderr, got exit $status"
  fail=$((fail + 1))
fi
printf 'def t2OnlyOne : Nat := 1\n' >"$tmp/t2-nodg.lang"
status=0
build/langc t2 swap "$tmp/t2-nodg.lang" >"$tmp/out" 2>"$tmp/err" || status=$?
t2_ref=$((t2_ref + 1))
if [ "$status" -ne 1 ] || [ -s "$tmp/out" ] || ! rg -q '^langc: T2_DRIFT: ' "$tmp/err"; then
  echo "FAIL t2 valid prog without dg*: want exit 1 T2_DRIFT, got exit $status: $(head -n 1 "$tmp/err")"
  fail=$((fail + 1))
fi
perl -pe 's/\QhsMsg (natFe 8) (dgAm (prKeep r))\E/hsMsg (natFe 99) (dgAm (prKeep r))/' domain/domain.lang >"$tmp/t2-dom-tag.lang"
status=0
build/langc t2 swap "$tmp/t2-dom-tag.lang" >"$tmp/out" 2>"$tmp/err" || status=$?
t2_ref=$((t2_ref + 1))
if cmp -s domain/domain.lang "$tmp/t2-dom-tag.lang" || [ "$status" -ne 0 ] || [ -s "$tmp/err" ] \
   || cmp -s "$tmp/out" "$tmp/t2-swap.want" || ! rg -q -F 'global TAG_DIG: Field = 99;' "$tmp/out"; then
  echo "FAIL t2 changed tag: want TAG_DIG 99 and failed cmp, got exit $status"
  fail=$((fail + 1))
fi
perl -pe 's/\QhsMsg (natFe 12) (feToMont frMod root) (feToMont frMod hu)\E/hsMsg (natFe 12) root (feToMont frMod hu)/' domain/domain.lang >"$tmp/t2-dom-kind.lang"
mkdir -p "$tmp/t2-drift-dir"
status=0
build/langc t2 -o "$tmp/t2-drift-dir" elig "$tmp/t2-dom-kind.lang" >"$tmp/out" 2>"$tmp/err" || status=$?
t2_ref=$((t2_ref + 1))
if cmp -s domain/domain.lang "$tmp/t2-dom-kind.lang" || [ "$status" -ne 1 ] || [ -s "$tmp/out" ] \
   || ! rg -q '^langc: T2_DRIFT: ' "$tmp/err" || [ -e "$tmp/t2-drift-dir/main.nr" ] || [ -e "$tmp/t2-drift-dir/Nargo.toml" ]; then
  echo "FAIL t2 changed wrapper kind: want exit 1 T2_DRIFT and no output files, got exit $status"
  fail=$((fail + 1))
fi
echo "t2 export: $t2_ok circuits, $t2_toml toml, $t2_kit kit, $t2_ref refusals"

# S14 (T3 TFHE circuit export and static depth check, Q-S14-1 (a) to Q-S14-3 (a),
# OI-14): `langc [--kit] t3 [-o DIR] [--depth-bound N] NAME PROG` validates DL
# swap/floor definitions, lowers to the Radix-4 MESSAGE_2_CARRY_2 DAG, enforces
# static value (< 16), noise (<= 5) and PBS depth (<= min(N, 40)), and exports
# NAME.t3 (plus NAME.json with -o DIR).
t3_ok=0
t3_json=0
t3_kit=0
t3_ref=0
for name in swap swap-floor swap-seal swap-floor-seal mask; do
  status=0
  build/langc t3 "$name" domain/domain.lang >"$tmp/t3-$name.out" 2>"$tmp/err" || status=$?
  mkdir -p "$tmp/t3-dir-$name"
  dstatus=0
  build/langc t3 -o "$tmp/t3-dir-$name" "$name" domain/domain.lang >"$tmp/t3-$name.dout" 2>"$tmp/derr" || dstatus=$?
  if [ "$status" -eq 0 ] && [ ! -s "$tmp/err" ] && cmp -s "$tmp/t3-$name.out" "test/t3/$name.t3" \
     && [ "$dstatus" -eq 0 ] && [ ! -s "$tmp/t3-$name.dout" ] && [ ! -s "$tmp/derr" ] \
     && cmp -s "$tmp/t3-dir-$name/$name.t3" "test/t3/$name.t3"; then
    t3_ok=$((t3_ok + 1))
  else
    echo "FAIL t3 export $name: exit $status/$dstatus: $(head -n 1 "$tmp/err") $(head -n 1 "$tmp/derr")"
    fail=$((fail + 1))
  fi
  if [ "$dstatus" -eq 0 ] && cmp -s "$tmp/t3-dir-$name/$name.json" "test/t3/$name.json"; then
    t3_json=$((t3_json + 1))
  else
    echo "FAIL t3 json $name: $name.json differs from test/t3/$name.json"
    fail=$((fail + 1))
  fi
  kstatus=0
  build/langc --kit t3 "$name" domain/domain.lang >"$tmp/t3-$name.kout" 2>"$tmp/kerr" || kstatus=$?
  if [ "$kstatus" -eq 0 ] && [ ! -s "$tmp/kerr" ] && cmp -s "$tmp/t3-$name.kout" "$tmp/t3-$name.out"; then
    t3_kit=$((t3_kit + 1))
  else
    echo "FAIL t3 --kit $name: exit $kstatus: $(head -n 1 "$tmp/kerr")"
    fail=$((fail + 1))
  fi
done
# Static depth bound enforcement and clamp at T3_DEPTH_BOUND=40.
mkdir -p "$tmp/t3-depth-dir"
status=0
build/langc t3 -o "$tmp/t3-depth-dir" --depth-bound 32 swap domain/domain.lang >"$tmp/out" 2>"$tmp/err" || status=$?
t3_ref=$((t3_ref + 1))
if [ "$status" -ne 1 ] || [ -s "$tmp/out" ] || ! rg -q '^langc: REFUSE_DEPTH: ' "$tmp/err" \
   || [ -e "$tmp/t3-depth-dir/swap.t3" ] || [ -e "$tmp/t3-depth-dir/swap.json" ]; then
  echo "FAIL t3 depth 32 swap: want exit 1 REFUSE_DEPTH and no files, got exit $status"
  fail=$((fail + 1))
fi
status=0
build/langc t3 --depth-bound 33 swap domain/domain.lang >"$tmp/out" 2>"$tmp/err" || status=$?
t3_ref=$((t3_ref + 1))
if [ "$status" -ne 0 ] || [ -s "$tmp/err" ] || ! rg -q 'pbs_depth=33 depth_bound=33 ' "$tmp/out"; then
  echo "FAIL t3 depth 33 swap: want exit 0 depth_bound=33, got exit $status"
  fail=$((fail + 1))
fi
status=0
build/langc t3 --depth-bound 33 swap-floor domain/domain.lang >"$tmp/out" 2>"$tmp/err" || status=$?
t3_ref=$((t3_ref + 1))
if [ "$status" -ne 1 ] || [ -s "$tmp/out" ] || ! rg -q '^langc: REFUSE_DEPTH: ' "$tmp/err"; then
  echo "FAIL t3 depth 33 swap-floor: want exit 1 REFUSE_DEPTH, got exit $status"
  fail=$((fail + 1))
fi
status=0
build/langc t3 --depth-bound 100 swap domain/domain.lang >"$tmp/out" 2>"$tmp/err" || status=$?
t3_ref=$((t3_ref + 1))
if [ "$status" -ne 0 ] || [ -s "$tmp/err" ] || ! cmp -s "$tmp/out" test/t3/swap.t3; then
  echo "FAIL t3 depth clamp 100: want clamp to depth_bound=40 equal to golden, got exit $status"
  fail=$((fail + 1))
fi
for args in "t3 nope domain/domain.lang" "t3" "t3 swap" "t3 swap $tmp/missing.lang" \
            "t3 swap domain/domain.lang extra" "t3 -o $tmp/t3-no-such-dir swap domain/domain.lang" \
            "t3 --depth-bound 0 swap domain/domain.lang" "t3 --depth-bound abc swap domain/domain.lang" \
            "t3 --bad swap domain/domain.lang"; do
  status=0
  build/langc $args >"$tmp/out" 2>"$tmp/err" || status=$?
  t3_ref=$((t3_ref + 1))
  if [ "$status" -ne 2 ] || [ -s "$tmp/out" ] || [ ! -s "$tmp/err" ]; then
    echo "FAIL t3 usage/io $args: want exit 2, empty stdout and stderr, got exit $status"
    fail=$((fail + 1))
  fi
done
status=0
build/langc t3 swap examples/base.lang >"$tmp/out" 2>"$tmp/err" || status=$?
t3_ref=$((t3_ref + 1))
if [ "$status" -ne 1 ] || [ -s "$tmp/out" ] || [ ! -s "$tmp/err" ]; then
  echo "FAIL t3 example without domain: want exit 1, got exit $status"
  fail=$((fail + 1))
fi
printf 'def t3OnlyOne : Nat := 1\n' >"$tmp/t3-nodom.lang"
status=0
build/langc t3 swap "$tmp/t3-nodom.lang" >"$tmp/out" 2>"$tmp/err" || status=$?
t3_ref=$((t3_ref + 1))
if [ "$status" -ne 1 ] || [ -s "$tmp/out" ] || ! rg -q '^langc: T3_DRIFT: ' "$tmp/err"; then
  echo "FAIL t3 prog without swap defs: want exit 1 T3_DRIFT, got exit $status"
  fail=$((fail + 1))
fi
perl -pe 's/\Qdef bps : Amount := amountOf 10000\E/def bps : Amount := amountOf 10001/' domain/domain.lang >"$tmp/t3-bps.lang"
status=0
build/langc t3 swap "$tmp/t3-bps.lang" >"$tmp/out" 2>"$tmp/err" || status=$?
t3_ref=$((t3_ref + 1))
if cmp -s domain/domain.lang "$tmp/t3-bps.lang" || [ "$status" -ne 0 ] || [ -s "$tmp/err" ] \
   || cmp -s "$tmp/out" test/t3/swap.t3 || ! rg -q -F 'const B:c64 = 10001' "$tmp/out"; then
  echo "FAIL t3 changed bps: want B=10001 and failed golden cmp, got exit $status"
  fail=$((fail + 1))
fi
perl -pe 's/\QsNot (wdLe t (amMul dx g))\E/wdLe t (amMul dx g)/' domain/domain.lang >"$tmp/t3-drift.lang"
mkdir -p "$tmp/t3-drift-dir"
status=0
build/langc t3 -o "$tmp/t3-drift-dir" swap "$tmp/t3-drift.lang" >"$tmp/out" 2>"$tmp/err" || status=$?
t3_ref=$((t3_ref + 1))
if cmp -s domain/domain.lang "$tmp/t3-drift.lang" || [ "$status" -ne 1 ] || [ -s "$tmp/out" ] \
   || ! rg -q '^langc: T3_DRIFT: ' "$tmp/err" \
   || [ -e "$tmp/t3-drift-dir/swap.t3" ] || [ -e "$tmp/t3-drift-dir/swap.json" ]; then
  echo "FAIL t3 drift swFeeHiT: want exit 1 T3_DRIFT and no output files, got exit $status"
  fail=$((fail + 1))
fi
perl -pe 's/\QamLe (atFloor (mvAtt m)) (swOut (qtDst q))\E/amLe (atAmount (mvAtt m)) (swOut (qtDst q))/' domain/domain.lang >"$tmp/t3-floor-drift.lang"
status=0
build/langc t3 swap-floor "$tmp/t3-floor-drift.lang" >"$tmp/out" 2>"$tmp/err" || status=$?
t3_ref=$((t3_ref + 1))
if cmp -s domain/domain.lang "$tmp/t3-floor-drift.lang" || [ "$status" -ne 1 ] || [ -s "$tmp/out" ] \
   || ! rg -q '^langc: T3_DRIFT: ' "$tmp/err"; then
  echo "FAIL t3 drift qtT9: want exit 1 T3_DRIFT, got exit $status"
  fail=$((fail + 1))
fi
# S14b: sealed reserve update and mask depth bounds, bps handling, and T3_DRIFT rows.
for pair in "swap-seal:34:35" "swap-floor-seal:35:36" "mask:6:7"; do
  c_nm=${pair%%:*}
  rest=${pair#*:}
  b_lo=${rest%%:*}
  b_hi=${rest#*:}
  status=0
  build/langc t3 --depth-bound "$b_lo" "$c_nm" domain/domain.lang >"$tmp/out" 2>"$tmp/err" || status=$?
  t3_ref=$((t3_ref + 1))
  if [ "$status" -ne 1 ] || [ -s "$tmp/out" ] || ! rg -q '^langc: REFUSE_DEPTH: ' "$tmp/err"; then
    echo "FAIL t3 depth $b_lo $c_nm: want exit 1 REFUSE_DEPTH, got exit $status"
    fail=$((fail + 1))
  fi
  status=0
  build/langc t3 --depth-bound "$b_hi" "$c_nm" domain/domain.lang >"$tmp/out" 2>"$tmp/err" || status=$?
  t3_ref=$((t3_ref + 1))
  if [ "$status" -ne 0 ] || [ -s "$tmp/err" ] || ! rg -q "pbs_depth=$b_hi depth_bound=$b_hi " "$tmp/out"; then
    echo "FAIL t3 depth $b_hi $c_nm: want exit 0 depth_bound=$b_hi, got exit $status"
    fail=$((fail + 1))
  fi
done
status=0
build/langc t3 mask "$tmp/t3-bps.lang" >"$tmp/out" 2>"$tmp/err" || status=$?
t3_ref=$((t3_ref + 1))
if [ "$status" -ne 0 ] || [ -s "$tmp/err" ] || ! cmp -s "$tmp/out" test/t3/mask.t3; then
  echo "FAIL t3 mask bps-invariance: want unchanged mask.t3, got exit $status"
  fail=$((fail + 1))
fi
status=0
build/langc t3 swap-seal "$tmp/t3-bps.lang" >"$tmp/out" 2>"$tmp/err" || status=$?
t3_ref=$((t3_ref + 1))
if [ "$status" -ne 0 ] || [ -s "$tmp/err" ] || cmp -s "$tmp/out" test/t3/swap-seal.t3 \
   || ! rg -q -F 'const B:c64 = 10001' "$tmp/out"; then
  echo "FAIL t3 swap-seal changed bps: want B=10001, got exit $status"
  fail=$((fail + 1))
fi
perl -pe 's/\QnatSub (amountNat a) 1\E/amountNat a/' domain/domain.lang >"$tmp/t3-mask-drift.lang"
mkdir -p "$tmp/t3-mask-drift-dir"
status=0
build/langc t3 -o "$tmp/t3-mask-drift-dir" mask "$tmp/t3-mask-drift.lang" >"$tmp/out" 2>"$tmp/err" || status=$?
t3_ref=$((t3_ref + 1))
if cmp -s domain/domain.lang "$tmp/t3-mask-drift.lang" || [ "$status" -ne 1 ] || [ -s "$tmp/out" ] \
   || ! rg -q '^langc: T3_DRIFT: ' "$tmp/err" \
   || [ -e "$tmp/t3-mask-drift-dir/mask.t3" ] || [ -e "$tmp/t3-mask-drift-dir/mask.json" ]; then
  echo "FAIL t3 drift amAddMod: want exit 1 T3_DRIFT and no files, got exit $status"
  fail=$((fail + 1))
fi
perl -pe 's/\QnatSub (amountNat b) (amountNat a)\E/natSub (amountNat a) (amountNat b)/' domain/domain.lang >"$tmp/t3-unmask-drift.lang"
status=0
build/langc t3 mask "$tmp/t3-unmask-drift.lang" >"$tmp/out" 2>"$tmp/err" || status=$?
t3_ref=$((t3_ref + 1))
if cmp -s domain/domain.lang "$tmp/t3-unmask-drift.lang" || [ "$status" -ne 1 ] || [ -s "$tmp/out" ] \
   || ! rg -q '^langc: T3_DRIFT: ' "$tmp/err"; then
  echo "FAIL t3 drift amSubMod: want exit 1 T3_DRIFT, got exit $status"
  fail=$((fail + 1))
fi
perl -pe 's/\QsNot (amEq b (amountOf 0))\E/sNot (amLe b (amountOf 0))/' domain/domain.lang >"$tmp/t3-seal-drift.lang"
for c_nm in swap-seal swap-floor-seal; do
  status=0
  build/langc t3 "$c_nm" "$tmp/t3-seal-drift.lang" >"$tmp/out" 2>"$tmp/err" || status=$?
  t3_ref=$((t3_ref + 1))
  if cmp -s domain/domain.lang "$tmp/t3-seal-drift.lang" || [ "$status" -ne 1 ] || [ -s "$tmp/out" ] \
     || ! rg -q '^langc: T3_DRIFT: ' "$tmp/err"; then
    echo "FAIL t3 drift sealSel on $c_nm: want exit 1 T3_DRIFT, got exit $status"
    fail=$((fail + 1))
  fi
done
echo "t3 export: $t3_ok circuits, $t3_json json, $t3_kit kit, $t3_ref refusals"

# S14b (OI-17, OI-18, Q-S1-8 (a), Q-S1-9 (a)): maskDec / maskDecOk, sealed move
# state, sealed settlement laws and evals, plus guest REFUSE_OPEN check.
cat >"$tmp/s14b-seal.lang" <<'EOF'
def mdNorm : Path Amount (open Amount (unmask (maskDec (seal Amount (amountOf 100)) (amountOf 50)))) (amountOf 100) :=
  maskDecOk (seal Amount (amountOf 100)) (amountOf 50) refl
def mdWrap : Path Amount (open Amount (unmask (maskDec (seal Amount (amountOf 18446744073709551606)) (amountOf 25)))) (amountOf 18446744073709551606) :=
  maskDecOk (seal Amount (amountOf 18446744073709551606)) (amountOf 25) refl
def mdZero : Path Amount (open Amount (unmask (maskDec (seal Amount (amountOf 0)) (amountOf 0)))) (amountOf 0) :=
  maskDecOk (seal Amount (amountOf 0)) (amountOf 0) refl
def mdMax : Path Amount (open Amount (unmask (maskDec (seal Amount (amountOf 18446744073709551615)) (amountOf 18446744073709551615)))) (amountOf 18446744073709551615) :=
  maskDecOk (seal Amount (amountOf 18446744073709551615)) (amountOf 18446744073709551615) refl
def mdOneMax : Path Amount (open Amount (unmask (maskDec (seal Amount (amountOf 1)) (amountOf 18446744073709551615)))) (amountOf 1) :=
  maskDecOk (seal Amount (amountOf 1)) (amountOf 18446744073709551615) refl
def mdSumWrap : Amount := amAddMod (amountOf 18446744073709551606) (amountOf 25)
def mdSubWrap : Amount := amSubMod (amountOf 15) (amountOf 25)
def sAtt : Attestation :=
  attestationOf (domainOf 1) (tokenOf 2) (heightOf 5) (amountOf 100) (commitmentOf 7) (nullifierOf 9) (domainOf 3) (tokenOf 4) (amountOf 80)
def sMvA : Move := moveOf sAtt mvAttested (heightOf 20)
def sMvQ : Move := moveOf sAtt (mvQuoted (amountOf 85)) (heightOf 20)
def sTo : Sealed Commitment := seal Commitment (commitmentOf 10)
def sEntOk : Verdict SealMove := sealEnter sMvA (heightOf 15) sTo
def sEntEq : Verdict SealMove := sealEnter sMvA (heightOf 20) sTo
def sEntGt : Verdict SealMove := sealEnter sMvA (heightOf 25) sTo
def sEntBad : Verdict SealMove := sealEnter sMvQ (heightOf 15) sTo
def sSm : SealMove := sealMoveOf sAtt sTo (seal Amount (amountOf 0)) (seal Amount (amountOf 0)) (heightOf 20) (heightOf 15) refl
def sDueLaw : Path (Verdict MoveEnd) (refund (moveOf sAtt mvAttested (heightOf 20)) (heightOf 15)) (reject MoveEnd notDue) :=
  sealDueNoRefund sSm
def sSpS : SealPool := sealPoolOf (domainOf 1) (tokenOf 2) (seal Amount (amountOf 1000)) (seal Amount (amountOf 2000)) (sharesOf 100)
def sSpD : SealPool := sealPoolOf (domainOf 3) (tokenOf 4) (seal Amount (amountOf 3000)) (seal Amount (amountOf 4000)) (sharesOf 200)
def sPoolRej : Path SealPool (sealPoolStep sSpS (seal Amount (amountOf 0)) (seal Amount (amountOf 1100)) (seal Amount (amountOf 1900))) sSpS :=
  sealPoolRej sSpS (seal Amount (amountOf 1100)) (seal Amount (amountOf 1900))
def sMoveRej : Path SealMove (sealMoveStep sSm (seal Amount (amountOf 0)) (seal Amount (amountOf 85))) sSm :=
  sealMoveRej sSm (seal Amount (amountOf 85))
def sSmAcc : SealMove := sealMoveStep sSm (seal Amount (amountOf 1)) (seal Amount (amountOf 85))
def sAtt2 : Attestation :=
  attestationOf (domainOf 1) (tokenOf 2) (heightOf 5) (amountOf 50) (commitmentOf 7) (nullifierOf 10) (domainOf 3) (tokenOf 4) (amountOf 40)
def sSm2 : SealMove := sealMoveOf sAtt2 (seal Commitment (commitmentOf 11)) (seal Amount (amountOf 1)) (seal Amount (amountOf 42)) (heightOf 20) (heightOf 15) refl
def sBoRej : BatchOutcome := batchResult sAtt sNo
def sBoAcc : BatchOutcome := batchResult sAtt sYes
def sBoAcc2 : BatchOutcome := batchResult sAtt2 sYes
def sStRej : BatchSettle := batchSettleVal (heightOf 15) sSpS sSpD (amountOf 1000) (amountOf 3000) (batchAccOf (amountOf 0) (amountOf 0) (boCons sBoRej boNil) rlNil)
def sStAcc : BatchSettle := batchSettleVal (heightOf 15) sSpS sSpD (amountOf 1000) (amountOf 3000)
  (batchAccOf (amountOf 150) (amountOf 127) (boCons sBoAcc (boCons sBoAcc2 boNil))
    (rlCons (releaseOf (domainOf 3) (tokenOf 4) (amountOf 85) (commitmentOf 10))
      (rlCons (releaseOf (domainOf 3) (tokenOf 4) (amountOf 42) (commitmentOf 11)) rlNil)))
def sFlowRej : Path Amount (safSrcIn (bsFlow sStRej)) (amountOf 0) := refl
def sFlowIn : Path Amount (safSrcIn (bsFlow sStAcc)) (amountOf 150) := refl
def sFlowOut : Path Amount (safDstOut (bsFlow sStAcc)) (amountOf 127) := refl
def sRelAcc : Path (Verdict MoveEnd) (release sMvQ (heightOf 25)) (accept MoveEnd (released (rlRel sAtt (amountOf 85)))) := refl
def sRefAcc : Path (Verdict MoveEnd) (refund sMvQ (heightOf 25)) (reject MoveEnd badState) := refl
def sRefRej : Path (Verdict MoveEnd) (refund sMvA (heightOf 25)) (accept MoveEnd (refunded (rfRel sAtt))) := refl
def sPar : Params := paramsOf mbNil (heightOf 2) psNil dpNil (heightOf 10) pcNil (keyOf g1Gen) (heightOf 2) refl refl refl
def sBatch1 : Batch := batchOf (heightOf 15) (smCons sSmAcc smNil)
def sBatch2 : Batch := batchOf (heightOf 15) (smCons sSmAcc (smCons sSm2 smNil))
def sSmall : Verdict BatchSettle := batchSettle sPar (heightOf 1) feZero csNil sSpS sSpD sBatch1
def sBadCert : Verdict BatchSettle := batchSettle sPar (heightOf 1) feZero csNil sSpS sSpD sBatch2
def sKey1 : Key := keyOf fxKey1
def sKey2 : Key := keyOf fxKey2
def sRules : PoolSet :=
  psCons (poolSpecOf (domainOf 1) (tokenOf 2) (poolRuleOf (amountOf 9970) (amountOf 1000000) refl))
    (psCons (poolSpecOf (domainOf 3) (tokenOf 4) (poolRuleOf (amountOf 9970) (amountOf 1000000) refl)) psNil)
def sCommittee : Params := paramsOf (mbCons sKey1 (mbCons sKey2 mbNil)) (heightOf 2) sRules dpNil (heightOf 10) pcNil sKey1 (heightOf 2) refl refl refl
-- Sign with the existing public fixture keys 1 and 2 and fixture nonce 3.
def sChallenge : Pt1 -> Fe -> Fe :=
  fun (pk : Pt1) (msg : Fe) => psChallenge (p1X fxKey3) (p1Y fxKey3) (p1X pk) (p1Y pk) msg
def sSign : Fe -> Fe -> Sigs :=
  fun (secret2 : Fe) (msg : Fe) =>
    (fun (nonce : Fe) =>
      csCons sKey1 (sigOf fxKey3 (feAdd frMod nonce (sChallenge fxKey1 msg)))
        (csCons sKey2 (sigOf fxKey3 (feAdd frMod nonce (feFromMont frMod (feMul frMod secret2 (feToMont frMod (sChallenge fxKey2 msg)))))) csNil))
      (feFromMont frMod (natFe 3))
def sOutput : Fe := dgBatchOutput (amountOf 1000) (amountOf 3000) (bsFlow sStAcc) (bsOutcomes sStAcc) (bsReleases sStAcc)
def sSigs : Sigs := sSign (natFe 2) (mpcMsg (heightOf 1) (dgBatchSettle sCommittee sSpS sSpD sBatch2 sOutput))
def sCertified : Verdict BatchSettle := batchSettle sCommittee (heightOf 1) sOutput sSigs sSpS sSpD sBatch2
def sOtherOut : Verdict BatchSettle := batchSettle sCommittee (heightOf 1) sOutput sSigs sSpS sSpD
  (batchOf (heightOf 15) (smCons (sealMoveStep sSm (seal Amount (amountOf 1)) (seal Amount (amountOf 86))) (smCons sSm2 smNil)))
def sOtherBit : Verdict BatchSettle := batchSettle sCommittee (heightOf 1) sOutput sSigs sSpS sSpD
  (batchOf (heightOf 15) (smCons sSm (smCons sSm2 smNil)))
def sCertifiedOut : Amount := elim (fun (v : Verdict BatchSettle) => Amount)
  (fun (r : BatchSettle) => safDstOut (bsFlow r)) (fun (why : Reason) => amountOf 0) sCertified
EOF
cat >"$tmp/s14b-guest-ok.lang" <<'EOF'
def maskStay : Sealed Amount -> Amount -> Sealed Amount :=
  fun (c : Sealed Amount) (r : Amount) => unmask (maskDec c r)
EOF
cat >"$tmp/s14b-guest-leak.lang" <<'EOF'
def maskLeak : Sealed Amount -> Amount -> Amount :=
  fun (c : Sealed Amount) (r : Amount) => open Amount (unmask (maskDec c r))
EOF
s14b_ok=0
if build/langc --kit check "$tmp/s14b-seal.lang" >/dev/null 2>"$tmp/err" \
   && [ "$(build/langc --kit eval "$tmp/s14b-seal.lang" mdSumWrap)" = "amountOf 15" ] \
   && [ "$(build/langc --kit eval "$tmp/s14b-seal.lang" mdSubWrap)" = "amountOf 18446744073709551606" ] \
   && build/langc --kit eval "$tmp/s14b-seal.lang" sEntOk | rg -q '^accept SealMove ' \
   && [ "$(build/langc --kit eval "$tmp/s14b-seal.lang" sEntEq)" = "reject SealMove stale" ] \
   && [ "$(build/langc --kit eval "$tmp/s14b-seal.lang" sEntGt)" = "reject SealMove stale" ] \
   && [ "$(build/langc --kit eval "$tmp/s14b-seal.lang" sEntBad)" = "reject SealMove badState" ] \
   && [ "$(build/langc --kit eval "$tmp/s14b-seal.lang" sSmall)" = "reject BatchSettle smallBatch" ] \
   && [ "$(build/langc --kit eval "$tmp/s14b-seal.lang" sBadCert)" = "reject BatchSettle badCert" ] \
   && [ "$(build/langc --kit eval "$tmp/s14b-seal.lang" sCertifiedOut)" = "amountOf 127" ] \
   && [ "$(build/langc --kit eval "$tmp/s14b-seal.lang" sOtherOut)" = "reject BatchSettle badCert" ] \
   && [ "$(build/langc --kit eval "$tmp/s14b-seal.lang" sOtherBit)" = "reject BatchSettle badCert" ] \
   && build/langc check "$tmp/s14b-guest-ok.lang" >/dev/null 2>"$tmp/err"; then
  s14b_ok=1
else
  echo "FAIL s14b seal domain check/eval: $(head -n 1 "$tmp/err")"
  fail=$((fail + 1))
fi
status=0
build/langc check "$tmp/s14b-guest-leak.lang" >"$tmp/out" 2>"$tmp/err" || status=$?
if [ "$status" -ne 1 ] || [ -s "$tmp/out" ] || ! rg -q '^langc: REFUSE_OPEN: ' "$tmp/err"; then
  echo "FAIL s14b guest leak: want exit 1 REFUSE_OPEN, got exit $status"
  fail=$((fail + 1))
else
  s14b_ok=$((s14b_ok + 1))
fi
echo "s14b seal: maskDec 5/5, oi17 4/4, settle 8/8, guest-open 1/1 refused (checks $s14b_ok/2)"

# S15 (Q-S15-1 (a) to Q-S15-3 (a)): T4 Bristol Fashion export, SHA-256 pinning,
# build/t4tool format/differential parity, end-to-end langc eval parity, and
# T4_DRIFT / usage / IO refusals.
t4_ok=0
t4_json=0
t4_sha=0
t4_kit=0
t4_eval=0
t4_ref=0
mkdir -p "$tmp/t4-dir"
for name in quote quote-leg tally; do
  status=0
  build/langc t4 "$name" domain/domain.lang >"$tmp/t4-$name.out" 2>"$tmp/err" || status=$?
  dstatus=0
  build/langc t4 -o "$tmp/t4-dir" "$name" domain/domain.lang >"$tmp/t4-$name.dout" 2>"$tmp/derr" || dstatus=$?
  if [ "$status" -eq 0 ] && [ ! -s "$tmp/err" ] && [ -s "$tmp/t4-$name.out" ] \
     && [ "$dstatus" -eq 0 ] && [ ! -s "$tmp/t4-$name.dout" ] && [ ! -s "$tmp/derr" ] \
     && cmp -s "$tmp/t4-$name.out" "$tmp/t4-dir/$name.bristol"; then
    t4_ok=$((t4_ok + 1))
  else
    echo "FAIL t4 export $name: exit $status/$dstatus: $(head -n 1 "$tmp/err") $(head -n 1 "$tmp/derr")"
    fail=$((fail + 1))
  fi
  if [ "$dstatus" -eq 0 ] && cmp -s "$tmp/t4-dir/$name.json" "test/t4/$name.json"; then
    t4_json=$((t4_json + 1))
  else
    echo "FAIL t4 json $name: $name.json differs from test/t4/$name.json"
    fail=$((fail + 1))
  fi
  kstatus=0
  build/langc --kit t4 "$name" domain/domain.lang >"$tmp/t4-$name.kout" 2>"$tmp/kerr" || kstatus=$?
  if [ "$kstatus" -eq 0 ] && [ ! -s "$tmp/kerr" ] && cmp -s "$tmp/t4-$name.kout" "$tmp/t4-$name.out"; then
    t4_kit=$((t4_kit + 1))
  else
    echo "FAIL t4 --kit $name: exit $kstatus: $(head -n 1 "$tmp/kerr")"
    fail=$((fail + 1))
  fi
done
(cd "$tmp/t4-dir" && shasum -a 256 quote.bristol quote-leg.bristol tally.bristol) >"$tmp/t4-sha256.got"
if cmp -s "$tmp/t4-sha256.got" test/t4/sha256.txt; then
  t4_sha=3
else
  echo "FAIL t4 sha256: emitted Bristol digests differ from test/t4/sha256.txt"
  fail=$((fail + 1))
fi
if build/t4tool check "$tmp/t4-dir"; then
  :
else
  echo "FAIL t4tool check"
  fail=$((fail + 1))
fi
# End-to-end Bristol witness agreement with langc --kit eval (swapT1 & quoteT1).
# Host-form Verdict words: `0 0 ...` = accept, `0 1 1 ...` = reject badWitness,
# `0 1 2 ...` = reject belowFloor.
set -- $(build/t4tool eval-leg "$tmp/t4-dir/quote-leg.bristol" 9970 1000000 1000 1000 0 100)
if [ "$1" = "1" ] && build/langc --kit eval domain/t1.lang swapT1 9970 1000000 1 2 1000 1000 5 0 100 "$2" "$3" "$4" | rg -q '^0 0 1 2 1100 910 5$' \
   && build/langc --kit eval domain/t1.lang swapT1 9970 1000000 1 2 1000 1000 5 0 100 "$(($2 + 1))" "$3" "$4" | rg -q '^0 1 1 '; then
  t4_eval=$((t4_eval + 1))
else
  echo "FAIL t4 eval swapT1 side 0: got $*"
  fail=$((fail + 1))
fi
set -- $(build/t4tool eval-leg "$tmp/t4-dir/quote-leg.bristol" 9970 1000000 1000 2000 1 100)
if [ "$1" = "1" ] && build/langc --kit eval domain/t1.lang swapT1 9970 1000000 1 2 1000 2000 5 1 100 "$2" "$3" "$4" | rg -q '^0 0 1 2 953 2100 5$' \
   && build/langc --kit eval domain/t1.lang swapT1 9970 1000000 1 2 1000 2000 5 1 100 "$2" "$3" "$(($4 - 1))" | rg -q '^0 1 1 '; then
  t4_eval=$((t4_eval + 1))
else
  echo "FAIL t4 eval swapT1 side 1: got $*"
  fail=$((fail + 1))
fi
set -- $(build/t4tool eval-quote "$tmp/t4-dir/quote.bristol" 5000 100 30 60 5000 100 84 35 20 12)
if [ "$1" = "1" ] && build/langc --kit eval domain/t1.lang quoteT1 5000 100 5000 100 1 2 30 60 7 6 7 84 35 9 1 2 3 20 5 9 6 7 12 0 0 20 0 20 "$2" "$3" "$4" 1 "$3" "$5" "$6" "$7" 11 | rg -q '^0 0 1 2 50 45 7 6 7 70 50 9 1 2 3 20 5 9 6 7 12 1 14 20$' \
   && build/langc --kit eval domain/t1.lang quoteT1 5000 100 5000 100 1 2 30 60 7 6 7 84 35 9 1 2 3 20 5 9 6 7 12 0 0 20 0 20 "$2" "$3" "$4" 1 "$3" "$5" "$(($6 + 1))" "$7" 11 | rg -q '^0 1 1 '; then
  t4_eval=$((t4_eval + 1))
else
  echo "FAIL t4 eval quoteT1 accept: got $*"
  fail=$((fail + 1))
fi
qflr=$(build/t4tool eval-quote "$tmp/t4-dir/quote.bristol" 5000 100 30 60 5000 100 84 35 20 15)
if [ "$qflr" = "0 0 0 0 0 0 0" ] \
   && build/langc --kit eval domain/t1.lang quoteT1 5000 100 5000 100 1 2 30 60 7 6 7 84 35 9 1 2 3 20 5 9 6 7 15 0 0 20 0 20 10 15 45 1 15 7 14 70 11 | rg -q '^0 1 2 '; then
  t4_eval=$((t4_eval + 1))
else
  echo "FAIL t4 eval quoteT1 floor reject: got $qflr"
  fail=$((fail + 1))
fi
# Usage / IO / dynamic parameter / T4_DRIFT refusals.
for args in "t4 nope domain/domain.lang" "t4" "t4 quote" "t4 quote $tmp/missing.lang" \
            "t4 quote domain/domain.lang extra" "t4 -o $tmp/t4-no-such-dir quote domain/domain.lang" \
            "t4 -o $tmp/t4-dir quote domain/domain.lang extra"; do
  status=0
  build/langc $args >"$tmp/out" 2>"$tmp/err" || status=$?
  t4_ref=$((t4_ref + 1))
  if [ "$status" -ne 2 ] || [ -s "$tmp/out" ] || [ ! -s "$tmp/err" ]; then
    echo "FAIL t4 usage/io $args: want exit 2, empty stdout and stderr, got exit $status"
    fail=$((fail + 1))
  fi
done
status=0
build/langc t4 -o "" quote domain/domain.lang >"$tmp/out" 2>"$tmp/err" || status=$?
t4_ref=$((t4_ref + 1))
if [ "$status" -ne 2 ] || [ -s "$tmp/out" ] || [ ! -s "$tmp/err" ]; then
  echo "FAIL t4 -o empty: want exit 2, got exit $status"
  fail=$((fail + 1))
fi
status=0
build/langc t4 quote examples/base.lang >"$tmp/out" 2>"$tmp/err" || status=$?
t4_ref=$((t4_ref + 1))
if [ "$status" -ne 1 ] || [ -s "$tmp/out" ] || [ ! -s "$tmp/err" ]; then
  echo "FAIL t4 example without domain: want exit 1, got exit $status"
  fail=$((fail + 1))
fi
printf 'def t4OnlyOne : Nat := 1\n' >"$tmp/t4-nodom.lang"
status=0
build/langc t4 quote "$tmp/t4-nodom.lang" >"$tmp/out" 2>"$tmp/err" || status=$?
t4_ref=$((t4_ref + 1))
if [ "$status" -ne 1 ] || [ -s "$tmp/out" ] || ! rg -q '^langc: T4_DRIFT: ' "$tmp/err"; then
  echo "FAIL t4 prog without domain defs: want exit 1 T4_DRIFT, got exit $status"
  fail=$((fail + 1))
fi
perl -pe 's/\Qdef bps : Amount := amountOf 10000\E/def bps : Amount := amountOf 10001/' domain/domain.lang >"$tmp/t4-bps.lang"
mkdir -p "$tmp/t4-bps-dir"
status=0
build/langc t4 -o "$tmp/t4-bps-dir" quote-leg "$tmp/t4-bps.lang" >"$tmp/out" 2>"$tmp/err" || status=$?
t4_ref=$((t4_ref + 1))
bps_ev=$(build/t4tool eval-leg "$tmp/t4-bps-dir/quote-leg.bristol" 10001 100 30 60 0 20 2>/dev/null || true)
if cmp -s domain/domain.lang "$tmp/t4-bps.lang" || [ "$status" -ne 0 ] || [ -s "$tmp/out" ] || [ -s "$tmp/err" ] \
   || cmp -s "$tmp/t4-bps-dir/quote-leg.json" test/t4/quote-leg.json \
   || ! rg -q -F '"bps":10001,' "$tmp/t4-bps-dir/quote-leg.json" \
   || [ "$bps_ev" != "1 20 24 36" ]; then
  echo "FAIL t4 changed bps: want bps=10001 and eval 1 20 24 36, got exit $status ev=$bps_ev"
  fail=$((fail + 1))
fi
perl -pe 's/\Qdef tMin : Height := heightOf 2\E/def tMin : Height := heightOf 3/' domain/domain.lang >"$tmp/t4-tmin.lang"
mkdir -p "$tmp/t4-tmin-dir"
status=0
build/langc t4 -o "$tmp/t4-tmin-dir" tally "$tmp/t4-tmin.lang" >"$tmp/out" 2>"$tmp/err" || status=$?
t4_ref=$((t4_ref + 1))
if cmp -s domain/domain.lang "$tmp/t4-tmin.lang" || [ "$status" -ne 0 ] || [ -s "$tmp/out" ] || [ -s "$tmp/err" ] \
   || cmp -s "$tmp/t4-tmin-dir/tally.json" test/t4/tally.json \
   || ! rg -q -F '"t_min":3,' "$tmp/t4-tmin-dir/tally.json"; then
  echo "FAIL t4 changed tMin: want t_min=3 and failed golden cmp, got exit $status"
  fail=$((fail + 1))
fi
perl -pe 's/\QsNot (wdLe t (amMul dx g))\E/wdLe t (amMul dx g)/' domain/domain.lang >"$tmp/t4-drift-sw.lang"
mkdir -p "$tmp/t4-drift-dir"
status=0
build/langc t4 -o "$tmp/t4-drift-dir" quote-leg "$tmp/t4-drift-sw.lang" >"$tmp/out" 2>"$tmp/err" || status=$?
t4_ref=$((t4_ref + 1))
if cmp -s domain/domain.lang "$tmp/t4-drift-sw.lang" || [ "$status" -ne 1 ] || [ -s "$tmp/out" ] \
   || ! rg -q '^langc: T4_DRIFT: ' "$tmp/err" \
   || [ -e "$tmp/t4-drift-dir/quote-leg.bristol" ] || [ -e "$tmp/t4-drift-dir/quote-leg.json" ]; then
  echo "FAIL t4 drift swFeeHiT: want exit 1 T4_DRIFT and no files, got exit $status"
  fail=$((fail + 1))
fi
perl -pe 's/\QamLe (atFloor (mvAtt m)) (swOut (qtDst q))\E/amLe (atAmount (mvAtt m)) (swOut (qtDst q))/' domain/domain.lang >"$tmp/t4-drift-qt.lang"
status=0
build/langc t4 quote "$tmp/t4-drift-qt.lang" >"$tmp/out" 2>"$tmp/err" || status=$?
t4_ref=$((t4_ref + 1))
if cmp -s domain/domain.lang "$tmp/t4-drift-qt.lang" || [ "$status" -ne 1 ] || [ -s "$tmp/out" ] \
   || ! rg -q '^langc: T4_DRIFT: ' "$tmp/err"; then
  echo "FAIL t4 drift qtT9: want exit 1 T4_DRIFT, got exit $status"
  fail=$((fail + 1))
fi
perl -pe 's/\QflagSum (natLe (heightNat a) (heightNat b))\E/flagSum (natLe (heightNat b) (heightNat a))/' domain/domain.lang >"$tmp/t4-drift-ht.lang"
status=0
build/langc t4 tally "$tmp/t4-drift-ht.lang" >"$tmp/out" 2>"$tmp/err" || status=$?
t4_ref=$((t4_ref + 1))
if cmp -s domain/domain.lang "$tmp/t4-drift-ht.lang" || [ "$status" -ne 1 ] || [ -s "$tmp/out" ] \
   || ! rg -q '^langc: T4_DRIFT: ' "$tmp/err"; then
  echo "FAIL t4 drift htLe: want exit 1 T4_DRIFT, got exit $status"
  fail=$((fail + 1))
fi
perl -pe 's/\bblVote\b/blVotx/g' domain/domain.lang >"$tmp/t4-drift-bl.lang"
status=0
build/langc t4 tally "$tmp/t4-drift-bl.lang" >"$tmp/out" 2>"$tmp/err" || status=$?
t4_ref=$((t4_ref + 1))
if cmp -s domain/domain.lang "$tmp/t4-drift-bl.lang" || [ "$status" -ne 1 ] || [ -s "$tmp/out" ] \
   || ! rg -q '^langc: T4_DRIFT: ' "$tmp/err"; then
  echo "FAIL t4 drift Ballot: want exit 1 T4_DRIFT, got exit $status"
  fail=$((fail + 1))
fi
echo "t4 export: $t4_ok circuits, $t4_json json, $t4_sha sha256, $t4_kit kit, $t4_eval eval, $t4_ref refusals"

# S15b (Q-S1-2 (a), Q-S15b-1 (a) to Q-S15b-4 (a), OI-36): WRK party module
# domain/wrk.lang -> wrk.wasm (wasm-validate, no trap paths, deterministic
# bytes, pontoond check), standalone C99 oracle (Stage A + Stage B + cheating
# twins), pontoond Wasm batch parity (fa1 8/8 n=2..5, full tally n=3/5, 64
# sampled quote AND gates n=3/5 = 1920 rows, primitives, 10 OI-36 mpcCertAllW
# rows) and 4-OT BN254 Base OT (plus half-A distinctness and 7 bad rejects).
if ! build/langc --kit build domain/wrk.lang -o "$tmp/wrk.wasm" 2>"$tmp/err" \
   || ! build/langc --kit build domain/wrk.lang -o "$tmp/wrk2.wasm" 2>>"$tmp/err" \
   || ! cmp -s "$tmp/wrk.wasm" "$tmp/wrk2.wasm"; then
  echo "FAIL wrk.wasm build or determinism: $(head -n 1 "$tmp/err")"
  fail=$((fail + 1))
else
  if ! wasm-validate "$tmp/wrk.wasm" 2>"$tmp/err"; then
    echo "FAIL wrk.wasm wasm-validate: $(head -n 1 "$tmp/err")"
    fail=$((fail + 1))
  fi
  hst=0; hout=$(build/notraptool "$tmp/wrk.wasm" 2>&1) || hst=$?
  [ "$hst" -eq 0 ] && [ -z "$hout" ] || { echo "FAIL wrk.wasm notrap: exit $hst: $hout"; fail=$((fail + 1)); }
  hst=0; hout=$(build/pontoond check "$tmp/wrk.wasm" 2>&1) || hst=$?
  case "$hst:$hout" in
    "0:ok "*) ;;
    *) echo "FAIL wrk.wasm pontoond check: exit $hst: $hout"; fail=$((fail + 1)) ;;
  esac
  if ! build/wrktool oracle "$tmp/t4-dir"; then
    echo "FAIL wrktool oracle"
    fail=$((fail + 1))
  fi
  if ! build/wrktool gen-batch "$tmp/t4-dir" "$tmp/wrk.in" "$tmp/wrk.want"; then
    echo "FAIL wrktool gen-batch"
    fail=$((fail + 1))
  else
    hst=0
    build/pontoond call "$tmp/wrk.wasm" - <"$tmp/wrk.in" >"$tmp/wrk.got" 2>"$tmp/err" || hst=$?
    if [ "$hst" -ne 0 ] || ! cmp -s "$tmp/wrk.want" "$tmp/wrk.got"; then
      echo "FAIL wrk pontoond batch parity: exit $hst ($(head -n 1 "$tmp/err"))"
      paste -d '|' "$tmp/wrk.want" "$tmp/wrk.got" | awk -F '|' '$1 != $2 { print NR ": want=" $1 " got=" $2; exit }'
      fail=$((fail + 1))
    else
      wrk_rows=$(wc -l <"$tmp/wrk.want" | tr -d ' ')
      if [ "$wrk_rows" -gt 0 ]; then
        echo "wrk pontoond parity: $wrk_rows rows, 0 mismatches"
      else
        echo "FAIL wrk pontoond batch parity: 0 rows"
        fail=$((fail + 1))
      fi
    fi
  fi
  # 4-OT BN254 Chou-Orlandi Base OT on pontoond (a=3, b={5,7,11,13}, c={0,1,0,1}),
  # B=((r+1)/2)*A y-parity regression (K0 != K1), and 7 invalid-input rejects.
  hst=0; ot_a=$(build/pontoond call "$tmp/wrk.wasm" otMulW 3 0 0 0 0 0 0 0 1 0 0 0 0 0 0 0 2 0 0 0 0 0 0 0 out:17 2>"$tmp/err") || hst=$?
  set -- $ot_a
  if [ "$hst" -ne 0 ] || [ "$#" -ne 18 ] || [ "$1" != "0" ] || [ "$2" != "0" ]; then
    echo "FAIL wrk baseot setup A: exit $hst: $ot_a ($(head -n 1 "$tmp/err"))"
    fail=$((fail + 1))
  else
    shift 2; ot_ax="$1 $2 $3 $4 $5 $6 $7 $8"; shift 8; ot_ay="$1 $2 $3 $4 $5 $6 $7 $8"
    hst=0; ot_t=$(build/pontoond call "$tmp/wrk.wasm" otMulW 3 0 0 0 0 0 0 0 $ot_ax $ot_ay out:17 2>"$tmp/err") || hst=$?
    set -- $ot_t
    if [ "$hst" -ne 0 ] || [ "$#" -ne 18 ] || [ "$1" != "0" ] || [ "$2" != "0" ]; then
      echo "FAIL wrk baseot setup T: exit $hst: $ot_t ($(head -n 1 "$tmp/err"))"
      fail=$((fail + 1))
    else
      shift 2; ot_tx="$1 $2 $3 $4 $5 $6 $7 $8"; shift 8; ot_ty="$1 $2 $3 $4 $5 $6 $7 $8"
      hst=0; ot_h=$(build/pontoond call "$tmp/wrk.wasm" otMulW 4160749569 2716924617 1021098056 2484728868 1086368814 3693617883 1889062932 405940025 $ot_ax $ot_ay out:17 2>"$tmp/err") || hst=$?
      set -- $ot_h
      if [ "$hst" -ne 0 ] || [ "$#" -ne 18 ] || [ "$1" != "0" ] || [ "$2" != "0" ]; then
        echo "FAIL wrk baseot setup half-A: exit $hst: $ot_h ($(head -n 1 "$tmp/err"))"
        fail=$((fail + 1))
      else
        shift 2; ot_hx="$1 $2 $3 $4 $5 $6 $7 $8"; shift 8; ot_hy="$1 $2 $3 $4 $5 $6 $7 $8"
        {
          printf 'otRecvMsgW 5 0 0 0 0 0 0 0 0 %s %s out:17\n' "$ot_ax" "$ot_ay"
          printf 'otRecvMsgW 7 0 0 0 0 0 0 0 1 %s %s out:17\n' "$ot_ax" "$ot_ay"
          printf 'otRecvMsgW 11 0 0 0 0 0 0 0 0 %s %s out:17\n' "$ot_ax" "$ot_ay"
          printf 'otRecvMsgW 13 0 0 0 0 0 0 0 1 %s %s out:17\n' "$ot_ax" "$ot_ay"
        } >"$tmp/wrk-ot-r2.in"
        hst=0
        build/pontoond call "$tmp/wrk.wasm" - <"$tmp/wrk-ot-r2.in" >"$tmp/wrk-ot-r2.out" 2>"$tmp/err" || hst=$?
        if [ "$hst" -ne 0 ]; then
          echo "FAIL wrk baseot round 2: exit $hst ($(head -n 1 "$tmp/err"))"
          fail=$((fail + 1))
        else
          ot_r2_ok=1
          ot_idx=0
          {
            printf 'otRecvKeyW 5 0 0 0 0 0 0 0 %s %s 0 42 out:5\n' "$ot_ax" "$ot_ay"
            printf 'otRecvKeyW 7 0 0 0 0 0 0 0 %s %s 1 42 out:5\n' "$ot_ax" "$ot_ay"
            printf 'otRecvKeyW 11 0 0 0 0 0 0 0 %s %s 2 42 out:5\n' "$ot_ax" "$ot_ay"
            printf 'otRecvKeyW 13 0 0 0 0 0 0 0 %s %s 3 42 out:5\n' "$ot_ax" "$ot_ay"
          } >"$tmp/wrk-ot-r3.in"
          while read -r s0 s1 b0 b1 b2 b3 b4 b5 b6 b7 y0 y1 y2 y3 y4 y5 y6 y7 extra; do
            if [ "$s0" != "0" ] || [ "$s1" != "0" ] || [ -z "$y7" ] || [ -n "$extra" ]; then
              ot_r2_ok=0
              break
            fi
            printf 'otSendKeysW 3 0 0 0 0 0 0 0 %s %s %s %s %s %s %s %s %s %s %s %s %s %s %s %s %s %s %d 42 out:9\n' \
              "$b0" "$b1" "$b2" "$b3" "$b4" "$b5" "$b6" "$b7" "$y0" "$y1" "$y2" "$y3" "$y4" "$y5" "$y6" "$y7" "$ot_tx" "$ot_ty" "$ot_idx" >>"$tmp/wrk-ot-r3.in"
            ot_idx=$((ot_idx + 1))
          done <"$tmp/wrk-ot-r2.out"
          if [ "$ot_r2_ok" -ne 1 ] || [ "$ot_idx" -ne 4 ]; then
            echo "FAIL wrk baseot round 2 rows: ok=$ot_r2_ok count=$ot_idx"
            fail=$((fail + 1))
          else
            {
              printf 'otSendKeysW 3 0 0 0 0 0 0 0 %s %s %s %s 0 42 out:9\n' "$ot_hx" "$ot_hy" "$ot_tx" "$ot_ty"
              printf 'otRecvMsgW 5 0 0 0 0 0 0 0 0 1 0 0 0 0 0 0 0 1 0 0 0 0 0 0 0 out:17\n'
              printf 'otSendKeysW 3 0 0 0 0 0 0 0 1 0 0 0 0 0 0 0 1 0 0 0 0 0 0 0 %s %s 0 42 out:9\n' "$ot_tx" "$ot_ty"
              printf 'otSendKeysW 3 0 0 0 0 0 0 0 %s %s %s %s 0 42 out:9\n' "$ot_ax" "$ot_ay" "$ot_tx" "$ot_ty"
              printf 'otRecvKeyW 0 0 0 0 0 0 0 0 %s %s 0 42 out:5\n' "$ot_ax" "$ot_ay"
              printf 'otRecvMsgW 0 0 0 0 0 0 0 0 1 %s %s out:17\n' "$ot_ax" "$ot_ay"
              printf 'otRecvMsgW 5 0 0 0 0 0 0 0 2 %s %s out:17\n' "$ot_ax" "$ot_ay"
              printf 'otMulW 4026531841 1138881939 2042196113 674490440 2172737629 3092268470 3778125865 811880050 1 0 0 0 0 0 0 0 2 0 0 0 0 0 0 0 out:17\n'
            } >>"$tmp/wrk-ot-r3.in"
            hst=0
            build/pontoond call "$tmp/wrk.wasm" - <"$tmp/wrk-ot-r3.in" >"$tmp/wrk-ot-r3.out" 2>"$tmp/err" || hst=$?
            if [ "$hst" -ne 0 ] || ! build/wrktool check-ot "$tmp/wrk-ot-r3.out"; then
              echo "FAIL wrk baseot check-ot: exit $hst ($(head -n 1 "$tmp/err"))"
              fail=$((fail + 1))
            fi
          fi
        fi
      fi
    fi
  fi
  # S15c (Q-S1-3 (a), Q-S1-4 (a), Q-S15c-1 (a) to Q-S15c-3 (a), OI-33):
  # live multi-process pontoond member TCP mesh, OS getentropy seedWordsW,
  # protocol-agnostic plan VM, ABORT propagation, fault refusals, non-repeat.
  mem_fa2=0; mem_fa3=0; mem_tally=0; mem_cheat=0; mem_fault=0; mem_nr=0; mem_err=0
  for mk in 0 1 2 3 4 5 6 7; do
    mwant=$(build/wrktool plan test/t4/fa1.bristol 2 want "$mk")
    if build/wrktool plan test/t4/fa1.bristol 2 0 "$mk" >"$tmp/m2-0.plan" \
       && build/wrktool plan test/t4/fa1.bristol 2 1 "$mk" >"$tmp/m2-1.plan"; then
      hst=0
      mout=$(build/memberrun run build/pontoond "$tmp/wrk.wasm" 10000 30 "$tmp/m2-0.plan" "$tmp/m2-1.plan" 2>"$tmp/err") || hst=$?
      if [ "$hst" -eq 0 ] \
         && printf '%s\n' "$mout" | rg -q "^member 0 exit=0 out=$mwant err=-$" \
         && printf '%s\n' "$mout" | rg -q "^member 1 exit=0 out=$mwant err=-$"; then
        mem_fa2=$((mem_fa2 + 1))
      else
        echo "FAIL pontoond member fa1 n=2 in=$mk: exit $hst: $mout ($(head -n 1 "$tmp/err"))"
        fail=$((fail + 1))
      fi
    else
      echo "FAIL wrktool plan fa1 n=2 in=$mk"
      fail=$((fail + 1))
    fi
  done
  for mk in 0 1 2 3 4 5 6 7; do
    mwant=$(build/wrktool plan test/t4/fa1.bristol 3 want "$mk")
    if build/wrktool plan test/t4/fa1.bristol 3 0 "$mk" >"$tmp/m3-0.plan" \
       && build/wrktool plan test/t4/fa1.bristol 3 1 "$mk" >"$tmp/m3-1.plan" \
       && build/wrktool plan test/t4/fa1.bristol 3 2 "$mk" >"$tmp/m3-2.plan"; then
      hst=0
      mout=$(build/memberrun run build/pontoond "$tmp/wrk.wasm" 10000 30 "$tmp/m3-0.plan" "$tmp/m3-1.plan" "$tmp/m3-2.plan" 2>"$tmp/err") || hst=$?
      if [ "$hst" -eq 0 ] \
         && printf '%s\n' "$mout" | rg -q "^member 0 exit=0 out=$mwant err=-$" \
         && printf '%s\n' "$mout" | rg -q "^member 1 exit=0 out=$mwant err=-$" \
         && printf '%s\n' "$mout" | rg -q "^member 2 exit=0 out=$mwant err=-$"; then
        mem_fa3=$((mem_fa3 + 1))
      else
        echo "FAIL pontoond member fa1 n=3 in=$mk: exit $hst: $mout ($(head -n 1 "$tmp/err"))"
        fail=$((fail + 1))
      fi
    else
      echo "FAIL wrktool plan fa1 n=3 in=$mk"
      fail=$((fail + 1))
    fi
  done
  for mk in 0 1; do
    mwant=$(build/wrktool plan "$tmp/t4-dir/tally.bristol" 3 want "$mk")
    if build/wrktool plan "$tmp/t4-dir/tally.bristol" 3 0 "$mk" >"$tmp/mt-0.plan" \
       && build/wrktool plan "$tmp/t4-dir/tally.bristol" 3 1 "$mk" >"$tmp/mt-1.plan" \
       && build/wrktool plan "$tmp/t4-dir/tally.bristol" 3 2 "$mk" >"$tmp/mt-2.plan"; then
      hst=0
      mout=$(build/memberrun run build/pontoond "$tmp/wrk.wasm" 60000 180 "$tmp/mt-0.plan" "$tmp/mt-1.plan" "$tmp/mt-2.plan" 2>"$tmp/err") || hst=$?
      if [ "$hst" -eq 0 ] \
         && printf '%s\n' "$mout" | rg -q "^member 0 exit=0 out=$mwant err=-$" \
         && printf '%s\n' "$mout" | rg -q "^member 1 exit=0 out=$mwant err=-$" \
         && printf '%s\n' "$mout" | rg -q "^member 2 exit=0 out=$mwant err=-$"; then
        mem_tally=$((mem_tally + 1))
      else
        echo "FAIL pontoond member tally n=3 in=$mk: exit $hst: $mout ($(head -n 1 "$tmp/err"))"
        fail=$((fail + 1))
      fi
    else
      echo "FAIL wrktool plan tally n=3 in=$mk"
      fail=$((fail + 1))
    fi
  done
  for cf in bad-row bad-out-mac; do
    if build/wrktool plan test/t4/fa1.bristol 3 0 5 >"$tmp/mc-0.plan" \
       && build/wrktool plan test/t4/fa1.bristol 3 1 5 "$cf" >"$tmp/mc-1.plan" \
       && build/wrktool plan test/t4/fa1.bristol 3 2 5 >"$tmp/mc-2.plan"; then
      hst=0
      mout=$(build/memberrun run build/pontoond "$tmp/wrk.wasm" 5000 30 "$tmp/mc-0.plan" "$tmp/mc-1.plan" "$tmp/mc-2.plan" 2>"$tmp/err") || hst=$?
      if [ "$hst" -eq 1 ] \
         && printf '%s\n' "$mout" | rg -q '^member 0 exit=1 out=- err=pontoond: refused: check-failed$' \
         && printf '%s\n' "$mout" | rg -q '^member 1 exit=1 out=- err=pontoond: refused: peer-abort$' \
         && printf '%s\n' "$mout" | rg -q '^member 2 exit=1 out=- err=pontoond: refused: peer-abort$'; then
        mem_cheat=$((mem_cheat + 1))
      else
        echo "FAIL pontoond member cheat $cf: exit $hst: $mout"
        fail=$((fail + 1))
      fi
    else
      echo "FAIL wrktool plan cheat $cf"
      fail=$((fail + 1))
    fi
  done
  if build/wrktool plan test/t4/fa1.bristol 3 0 5 bad-echo >"$tmp/mce-0.plan" \
     && build/wrktool plan test/t4/fa1.bristol 3 1 5 >"$tmp/mce-1.plan" \
     && build/wrktool plan test/t4/fa1.bristol 3 2 5 >"$tmp/mce-2.plan"; then
    hst=0
    mout=$(build/memberrun run build/pontoond "$tmp/wrk.wasm" 5000 30 "$tmp/mce-0.plan" "$tmp/mce-1.plan" "$tmp/mce-2.plan" 2>"$tmp/err") || hst=$?
    if [ "$hst" -eq 1 ] \
       && printf '%s\n' "$mout" | rg -q '^member 0 exit=1 out=- err=pontoond: refused: peer-abort$' \
       && printf '%s\n' "$mout" | rg -q '^member 1 exit=1 out=- err=pontoond: refused: peer-abort$' \
       && printf '%s\n' "$mout" | rg -q '^member 2 exit=1 out=- err=pontoond: refused: check-failed$'; then
      mem_cheat=$((mem_cheat + 1))
    else
      echo "FAIL pontoond member cheat bad-echo: exit $hst: $mout"
      fail=$((fail + 1))
    fi
  else
    echo "FAIL wrktool plan cheat bad-echo"
    fail=$((fail + 1))
  fi
  if build/wrktool plan test/t4/fa1.bristol 3 0 5 >"$tmp/mnr-0.plan" \
     && build/wrktool plan test/t4/fa1.bristol 3 1 5 >"$tmp/mnr-1.plan" \
     && build/wrktool plan test/t4/fa1.bristol 3 2 5 >"$tmp/mnr-2.plan"; then
    hst1=0; hst2=0
    mo1=$(build/memberrun run build/pontoond "$tmp/wrk.wasm" 10000 30 --trace "$tmp/mtr1" "$tmp/mnr-0.plan" "$tmp/mnr-1.plan" "$tmp/mnr-2.plan" 2>"$tmp/err") || hst1=$?
    mo2=$(build/memberrun run build/pontoond "$tmp/wrk.wasm" 10000 30 --trace "$tmp/mtr2" "$tmp/mnr-0.plan" "$tmp/mnr-1.plan" "$tmp/mnr-2.plan" 2>>"$tmp/err") || hst2=$?
    tr_ok=1
    for ti in 0 1 2; do
      cst=0
      if [ ! -s "$tmp/mtr1.$ti.trace" ] || [ ! -s "$tmp/mtr2.$ti.trace" ]; then
        tr_ok=0
      else
        cmp -s "$tmp/mtr1.$ti.trace" "$tmp/mtr2.$ti.trace" || cst=$?
        if [ "$cst" -ne 1 ]; then tr_ok=0; fi
      fi
    done
    if [ "$hst1" -eq 0 ] && [ "$hst2" -eq 0 ] && [ "$mo1" = "$mo2" ] && [ "$tr_ok" -eq 1 ]; then
      mem_nr=$((mem_nr + 1))
    else
      echo "FAIL pontoond member non-repeat: hst1=$hst1 hst2=$hst2 tr_ok=$tr_ok"
      fail=$((fail + 1))
    fi
  else
    echo "FAIL wrktool plan non-repeat"
    fail=$((fail + 1))
  fi
  printf 'plan 1 4\nrecv 1 1 1\nhalt\n' >"$tmp/mfault.plan"
  for mf in close:peer-closed timeout:timeout cap:frame-cap bad-hello:bad-hello bad-round:bad-round bad-done-round:bad-round bad-abort:bad-frame; do
    mf_mode=${mf%:*}
    mf_why=${mf#*:}
    hst=0
    mout=$(build/memberrun fault "$mf_mode" build/pontoond "$tmp/wrk.wasm" "$tmp/mfault.plan" 400 2>"$tmp/err") || hst=$?
    if [ "$hst" -eq 1 ] && [ "$mout" = "fault $mf_mode exit=1 err=pontoond: refused: $mf_why" ]; then
      mem_fault=$((mem_fault + 1))
    else
      echo "FAIL pontoond member fault $mf_mode: exit $hst: $mout"
      fail=$((fail + 1))
    fi
  done
  printf 'plan 1 4\ncall noSuchExport 0 1 c:0\nhalt\n' >"$tmp/mbad1.plan"
  printf 'plan 1 4\nset 0 1\n' >"$tmp/mbad2.plan"
  printf 'plan 1 4\nsend 1 1 s:0\nhalt\n' >"$tmp/mbad3.plan"
  awk 'BEGIN { print "plan 1 4"; for (i = 0; i < 1025; i++) print "out r:0"; print "halt" }' >"$tmp/mbad4.plan"
  check_member_err() {
    want_pat=$1
    shift
    hst=0
    build/pontoond "$@" </dev/null >"$tmp/m.out" 2>"$tmp/m.err" || hst=$?
    if [ "$hst" -eq 2 ] && [ ! -s "$tmp/m.out" ] && rg -q "$want_pat" "$tmp/m.err"; then
      mem_err=$((mem_err + 1))
    else
      echo "FAIL pontoond member cli-err ($want_pat): exit=$hst out=$(head -n 1 "$tmp/m.out") err=$(head -n 1 "$tmp/m.err")"
      fail=$((fail + 1))
    fi
  }
  check_member_err '^usage: pontoond member ' member
  check_member_err '^usage: pontoond member ' member "$tmp/wrk.wasm" "$tmp/mfault.plan" --id 0 --n 6 --bind 127.0.0.1:0
  check_member_err '^usage: pontoond member ' member "$tmp/wrk.wasm" "$tmp/mfault.plan" --id 0 --n 2 --bind 127.0.0.1:0 --limit 100 --limit 0
  check_member_err '^usage: pontoond member ' member "$tmp/wrk.wasm" "$tmp/mfault.plan" --id 0 --n 2 --bind 127.0.0.1:0 --peer 1=127.0.0.1:9000
  check_member_err 'bad call' member "$tmp/wrk.wasm" "$tmp/mbad1.plan" --id 0 --n 2 --bind 127.0.0.1:0
  check_member_err 'missing header or halt' member "$tmp/wrk.wasm" "$tmp/mbad2.plan" --id 0 --n 2 --bind 127.0.0.1:0
  check_member_err 'bad send operand' member "$tmp/wrk.wasm" "$tmp/mbad3.plan" --id 0 --n 2 --bind 127.0.0.1:0
  check_member_err 'too many out lines' member "$tmp/wrk.wasm" "$tmp/mbad4.plan" --id 0 --n 2 --bind 127.0.0.1:0
  if build/wrktool plan test/t4/fa1.bristol 2 0 7 >"$tmp/mcp-0.plan" \
     && build/wrktool plan test/t4/fa1.bristol 2 1 7 >"$tmp/mcp-1.plan"; then
    hst=0
    mout=$(build/memberrun cli-peer build/pontoond "$tmp/wrk.wasm" 10000 "$tmp/mcp-0.plan" "$tmp/mcp-1.plan" 2>"$tmp/err") || hst=$?
    mwant=$(build/wrktool plan test/t4/fa1.bristol 2 want 7)
    if [ "$hst" -eq 0 ] && [ "$mout" = "cli-peer exit0=0 exit1=0 out0=$mwant out1=$mwant err0=- err1=-" ]; then
      mem_nr=$((mem_nr + 1))
    else
      echo "FAIL pontoond member cli-peer: exit $hst: $mout"
      fail=$((fail + 1))
    fi
  else
    echo "FAIL wrktool plan cli-peer"
    fail=$((fail + 1))
  fi
  printf 'plan 1 4\nset 0 10 99 30 40\nxor 1 0 2 2\nout r:1+2\nhalt\n' >"$tmp/mxor.plan"
  hst=0
  mout=$(build/memberrun run build/pontoond "$tmp/wrk.wasm" 5000 30 "$tmp/mxor.plan" "$tmp/mxor.plan" 2>"$tmp/err") || hst=$?
  if [ "$hst" -eq 0 ] \
     && printf '%s\n' "$mout" | rg -q '^member 0 exit=0 out=out 20 75 err=-$' \
     && printf '%s\n' "$mout" | rg -q '^member 1 exit=0 out=out 20 75 err=-$'; then
    mem_nr=$((mem_nr + 1))
  else
    echo "FAIL pontoond member xor-overlap: exit $hst: $mout"
    fail=$((fail + 1))
  fi
  printf 'plan 1 4\ncopy 0 i:0 4\nout r:0+4\nhalt\n' >"$tmp/mstale.plan"
  hst=0
  mout=$(build/memberrun run build/pontoond "$tmp/wrk.wasm" 5000 30 "$tmp/mstale.plan" "$tmp/mstale.plan" 2>"$tmp/err") || hst=$?
  if [ "$hst" -eq 1 ] \
     && printf '%s\n' "$mout" | rg -q '^member 0 exit=1 out=- err=pontoond: refused: (bad-len|peer-abort)$' \
     && printf '%s\n' "$mout" | rg -q '^member 1 exit=1 out=- err=pontoond: refused: (bad-len|peer-abort)$' \
     && printf '%s\n' "$mout" | rg -q 'bad-len$'; then
    mem_nr=$((mem_nr + 1))
  else
    echo "FAIL pontoond member stale-inbox: exit $hst: $mout"
    fail=$((fail + 1))
  fi
  echo "pontoond member: fa1 n=2 $mem_fa2/8, fa1 n=3 $mem_fa3/8, tally n=3 $mem_tally/2, cheat $mem_cheat/3, faults $mem_fault/7, non-repeat+peer+vm $mem_nr/4, cli-err $mem_err/8"
fi

# S14b2 (Q-S14b2-1 (a) to Q-S14b2-4 (a), OI-37): sealed-reserve committee
# module domain/seal.lang -> seal.wasm (kit check, exact 8-entry ABI with 0
# helpers, deterministic bytes, sha256 pin, wasm-validate, no trap paths,
# pontoond check; the frozen wrk.wasm keeps its sha256 and the frozen t1.wasm
# pin is the OPEN-7 row below), standalone C99 oracle build/sealworker (never
# linked into langc or pontoond), pontoond Wasm batch parity on all 8 entries
# (134 rows), live pontoond member runs (n = 5 with a t = 2 certificate and
# n = 3), 5 sealCertW replay rows on the live certificate, 4 cheat rows, 12
# CLI refusals and the real TFHE walk of the mask DAG (144 PBS).
seal_ok=0
hst=0; hout=$(build/langc --kit check domain/seal.lang 2>&1) || hst=$?
if [ "$hst" -eq 0 ] && [ "$hout" = "ok" ]; then
  seal_ok=$((seal_ok + 1))
else
  echo "FAIL seal.lang kit check: exit $hst: $(printf '%s\n' "$hout" | head -n 1)"
  fail=$((fail + 1))
fi
hst=0; hout=$(build/langc --kit abi domain/seal.lang 2>&1) || hst=$?
if [ "$hst" -eq 0 ] && [ "$(echo $hout)" = "sealShareW sealCombineW sealPolyW sealPackW sealFlowW sealMsgW sealSigW sealCertW" ]; then
  seal_ok=$((seal_ok + 1))
else
  echo "FAIL seal.lang kit abi: exit $hst: $(echo $hout)"
  fail=$((fail + 1))
fi
wrk_sha=$(shasum -a 256 "$tmp/wrk.wasm" 2>/dev/null | awk '{print $1}')
if [ "$wrk_sha" = "f0539783e18bbd7731c2a4a8c7a1ba0c426a8b0e82cc07e5a26336e34addc627" ]; then
  seal_ok=$((seal_ok + 1))
else
  echo "FAIL wrk sha256 drift: got $wrk_sha"
  fail=$((fail + 1))
fi
if ! build/langc --kit build domain/seal.lang -o "$tmp/seal.wasm" 2>"$tmp/err" \
   || ! build/langc --kit build domain/seal.lang -o "$tmp/seal2.wasm" 2>>"$tmp/err" \
   || ! cmp -s "$tmp/seal.wasm" "$tmp/seal2.wasm"; then
  echo "FAIL seal.wasm build or determinism: $(head -n 1 "$tmp/err")"
  fail=$((fail + 1))
else
  seal_ok=$((seal_ok + 1))
  seal_sha=$(shasum -a 256 "$tmp/seal.wasm" | awk '{print $1}')
  if [ "$seal_sha" = "8f6ef397d4f28edd263b373cf5398c8f130dd91ab5445b76d0a34bd3dbf8c943" ]; then
    seal_ok=$((seal_ok + 1))
  else
    echo "FAIL seal sha256 drift: got $seal_sha"
    fail=$((fail + 1))
  fi
  if wasm-validate "$tmp/seal.wasm" 2>"$tmp/err"; then
    seal_ok=$((seal_ok + 1))
  else
    echo "FAIL seal.wasm wasm-validate: $(head -n 1 "$tmp/err")"
    fail=$((fail + 1))
  fi
  hst=0; hout=$(build/notraptool "$tmp/seal.wasm" 2>&1) || hst=$?
  if [ "$hst" -eq 0 ] && [ -z "$hout" ]; then
    seal_ok=$((seal_ok + 1))
  else
    echo "FAIL seal.wasm notrap: exit $hst: $(printf '%s\n' "$hout" | head -n 1 | cut -c 1-160)"
    fail=$((fail + 1))
  fi
  hst=0; hout=$(build/pontoond check "$tmp/seal.wasm" 2>&1) || hst=$?
  case "$hst:$hout" in
    "0:ok "*) seal_ok=$((seal_ok + 1)) ;;
    *) echo "FAIL seal.wasm pontoond check: exit $hst: $hout"; fail=$((fail + 1)) ;;
  esac
  echo "seal wasm: $seal_ok/8 checks (kit check, abi 8 entries, wrk sha256, 2 equal builds, sha256, wasm-validate, notrap, pontoond check)"
  # Batch parity: build/sealworker writes the calls and the native results.
  hst=0; hout=$(build/sealworker gen-batch "$tmp/seal.in" "$tmp/seal.want" 2>"$tmp/err") || hst=$?
  if [ "$hst" -ne 0 ] || [ -n "$hout" ]; then
    echo "FAIL sealworker gen-batch: exit $hst: $(head -n 1 "$tmp/err")"
    fail=$((fail + 1))
  else
    hst=0
    build/pontoond call "$tmp/seal.wasm" - <"$tmp/seal.in" >"$tmp/seal.got" 2>"$tmp/err" || hst=$?
    if [ "$hst" -ne 0 ] || ! cmp -s "$tmp/seal.want" "$tmp/seal.got"; then
      echo "FAIL seal pontoond batch parity: exit $hst ($(head -n 1 "$tmp/err"))"
      paste -d '|' "$tmp/seal.want" "$tmp/seal.got" | awk -F '|' '$1 != $2 { print NR ": want=" $1 " got=" $2; exit }'
      fail=$((fail + 1))
    else
      seal_rows=$(wc -l <"$tmp/seal.want" | tr -d ' ')
      if [ "$seal_rows" -eq 134 ]; then
        echo "seal pontoond parity: $seal_rows rows, 0 mismatches"
      else
        echo "FAIL seal pontoond batch parity: $seal_rows rows (want 134)"
        fail=$((fail + 1))
      fi
    fi
  fi
  # Live pontoond member runs. Each plan is a separate build/sealworker call
  # (fixed keys, thus the plans of one n agree). A fault goes in the plan of
  # member 1; member 0 must refuse and each peer must see the ABORT.
  sm_live5=0; sm_replay=0; sm_live3=0; sm_cheat=0; sm_cli=0
  for sa in "plan 2 0" "plan 6 0" "plan 5 5" "plan 5 1 bogus" "plan 5 want bad-sig" "plan 5 0 bad-sig" "nope" "" "plan 5" "plan 5 1x" "gen-batch only-one" "eval extra"; do
    hst=0
    build/sealworker $sa >"$tmp/seal-cli.out" 2>"$tmp/err" || hst=$?
    if [ "$hst" -eq 2 ] && [ ! -s "$tmp/seal-cli.out" ]; then
      sm_cli=$((sm_cli + 1))
    else
      echo "FAIL sealworker cli-err ($sa): exit $hst"
      fail=$((fail + 1))
    fi
  done
  sp_ok=1
  hst=0; s5want=$(build/sealworker plan 5 want 2>"$tmp/err") || hst=$?
  if [ "$hst" -ne 0 ] || [ -z "$s5want" ]; then sp_ok=0; fi
  for mi in 0 1 2 3 4; do
    build/sealworker plan 5 "$mi" >"$tmp/s5-$mi.plan" 2>>"$tmp/err" || sp_ok=0
  done
  hst=0; s3want=$(build/sealworker plan 3 want 2>>"$tmp/err") || hst=$?
  if [ "$hst" -ne 0 ] || [ -z "$s3want" ]; then sp_ok=0; fi
  for mi in 0 1 2; do
    build/sealworker plan 3 "$mi" >"$tmp/s3-$mi.plan" 2>>"$tmp/err" || sp_ok=0
  done
  for cf in bad-digest bad-partial bad-sig; do
    build/sealworker plan 5 1 "$cf" >"$tmp/s5c-$cf.plan" 2>>"$tmp/err" || sp_ok=0
  done
  build/sealworker plan 3 1 bad-partial >"$tmp/s3c-bad-partial.plan" 2>>"$tmp/err" || sp_ok=0
  if [ "$sp_ok" -ne 1 ]; then
    echo "FAIL sealworker plan: $(head -n 1 "$tmp/err")"
    fail=$((fail + 1))
  else
    hst=0
    mout=$(build/memberrun run build/pontoond "$tmp/seal.wasm" 60000 180 "$tmp/s5-0.plan" "$tmp/s5-1.plan" "$tmp/s5-2.plan" "$tmp/s5-3.plan" "$tmp/s5-4.plan" 2>"$tmp/err") || hst=$?
    sm_n=0
    for mi in 0 1 2 3 4; do
      mline=$(printf '%s\n' "$mout" | awk -v idx="$mi" '$1 == "member" && $2 == idx')
      if [ "$mline" = "member $mi exit=0 out=$s5want err=-" ]; then sm_n=$((sm_n + 1)); fi
    done
    if [ "$hst" -ne 0 ] || [ "$sm_n" -ne 5 ]; then
      echo "FAIL seal member live n=5: exit $hst: matched $sm_n/5 ($(head -n 1 "$tmp/err"))"
      fail=$((fail + 1))
    else
      sm_live5=1
      # Replay rows (Q-S14b2-4 (a)): sealCertW on the LIVE certificate of
      # member 0. Words of `out`: m, 6 AssetFlow, 8 msg, then 40 for each
      # signer (16 pk, 24 R and s). Rows: accept t=2 with 2 sigs, refuse 1
      # sig, refuse t=1, refuse ok=0 out=0, refuse out + 1.
      printf '%s\n' "$mout" | awk '
        $1 == "member" && $2 == 0 {
          sub(/^member 0 exit=0 out=out /, "")
          sub(/ err=-$/, "")
          n = split($0, w, " ")
          out_amt = w[7]
          mem = ""
          for (j = 0; j < 5; j++) {
            base = 16 + 40 * j
            for (k = 0; k < 16; k++) mem = mem ((j == 0 && k == 0) ? "" : ",") w[base + k]
          }
          sig1 = ""
          for (k = 0; k < 40; k++) sig1 = sig1 (k == 0 ? "" : ",") w[16 + k]
          sig2 = sig1
          for (k = 0; k < 40; k++) sig2 = sig2 "," w[56 + k]
          printf "sealCertW 2 1 15 1 2 10 100 7 9 3 4 50 1 %s at:192:5,%s at:2248:2,%s out:2\n", out_amt, mem, sig2
          printf "sealCertW 2 1 15 1 2 10 100 7 9 3 4 50 1 %s at:192:5,%s at:2248:1,%s out:2\n", out_amt, mem, sig1
          printf "sealCertW 1 1 15 1 2 10 100 7 9 3 4 50 1 %s at:192:5,%s at:2248:1,%s out:2\n", out_amt, mem, sig1
          printf "sealCertW 2 1 15 1 2 10 100 7 9 3 4 50 0 0 at:192:5,%s at:2248:2,%s out:2\n", mem, sig2
          printf "sealCertW 2 1 15 1 2 10 100 7 9 3 4 50 1 %d at:192:5,%s at:2248:2,%s out:2\n", out_amt + 1, mem, sig2
        }' >"$tmp/seal-replay.in"
      printf '0 0 1\n0 0 0\n0 0 0\n0 0 0\n0 0 0\n' >"$tmp/seal-replay.want"
      hst=0
      build/pontoond call "$tmp/seal.wasm" - <"$tmp/seal-replay.in" >"$tmp/seal-replay.got" 2>"$tmp/err" || hst=$?
      if [ "$hst" -eq 0 ] && cmp -s "$tmp/seal-replay.want" "$tmp/seal-replay.got"; then
        sm_replay=5
      else
        echo "FAIL seal member cert replay: exit $hst: $(tr '\n' ';' <"$tmp/seal-replay.got") ($(head -n 1 "$tmp/err"))"
        fail=$((fail + 1))
      fi
    fi
    hst=0
    mout=$(build/memberrun run build/pontoond "$tmp/seal.wasm" 30000 120 "$tmp/s3-0.plan" "$tmp/s3-1.plan" "$tmp/s3-2.plan" 2>"$tmp/err") || hst=$?
    sm_n=0
    for mi in 0 1 2; do
      mline=$(printf '%s\n' "$mout" | awk -v idx="$mi" '$1 == "member" && $2 == idx')
      if [ "$mline" = "member $mi exit=0 out=$s3want err=-" ]; then sm_n=$((sm_n + 1)); fi
    done
    if [ "$hst" -eq 0 ] && [ "$sm_n" -eq 3 ]; then
      sm_live3=1
    else
      echo "FAIL seal member live n=3: exit $hst: matched $sm_n/3 ($(head -n 1 "$tmp/err"))"
      fail=$((fail + 1))
    fi
    # n = 5: bad-partial is refused by sealPolyW. n = 3: by sealCombineW.
    for cf in 5:bad-digest 5:bad-partial 5:bad-sig 3:bad-partial; do
      cn=${cf%:*}
      cw=${cf#*:}
      hst=0
      if [ "$cn" -eq 5 ]; then
        mout=$(build/memberrun run build/pontoond "$tmp/seal.wasm" 30000 120 "$tmp/s5-0.plan" "$tmp/s5c-$cw.plan" "$tmp/s5-2.plan" "$tmp/s5-3.plan" "$tmp/s5-4.plan" 2>"$tmp/err") || hst=$?
      else
        mout=$(build/memberrun run build/pontoond "$tmp/seal.wasm" 30000 120 "$tmp/s3-0.plan" "$tmp/s3c-$cw.plan" "$tmp/s3-2.plan" 2>"$tmp/err") || hst=$?
      fi
      pa=$(printf '%s\n' "$mout" | rg -c '^member [1-4] exit=1 out=- err=pontoond: refused: peer-abort$' || true)
      if [ "$hst" -eq 1 ] \
         && printf '%s\n' "$mout" | rg -q '^member 0 exit=1 out=- err=pontoond: refused: check-failed$' \
         && [ "${pa:-0}" -eq $((cn - 1)) ]; then
        sm_cheat=$((sm_cheat + 1))
      else
        echo "FAIL seal member cheat n=$cn $cw: exit $hst: $mout"
        fail=$((fail + 1))
      fi
    done
  fi
  echo "seal member: live n=5 $sm_live5/1, cert replay $sm_replay/5, live n=3 $sm_live3/1, cheat $sm_cheat/4, cli-err $sm_cli/12"
fi
# Real CGGI TFHE: the 7 DAG accessors walk the mask DAG (432 nodes, 144 PBS),
# an 8-block mux64 sample (24 PBS) and the 5x32 Shamir partials.
hst=0; hout=$(build/sealworker eval 2>"$tmp/err") || hst=$?
if [ "$hst" -eq 0 ] && [ "$hout" = "sealworker eval: mask 432 nodes, 144 real PBS, mux64 24 real PBS, shares 5x32 ok, m=37 ok" ]; then
  echo "$hout"
else
  echo "FAIL sealworker eval: exit $hst: $hout ($(head -n 1 "$tmp/err"))"
  fail=$((fail + 1))
fi

# eval_refused STATUS CODE NAME [ARGS]: `langc --kit eval $evfile NAME ARGS`
# must exit STATUS and print `langc: CODE: NAME: ...` on stderr.
evfile=examples/entries.lang
eval_refused() {
  want_status=$1
  code=$2
  shift 2
  status=0
  build/langc --kit eval "$evfile" "$@" 2>"$tmp/err" >/dev/null || status=$?
  case "$status:$(head -n 1 "$tmp/err")" in
    "$want_status:langc: $code: $1: "*) ;;
    *) echo "FAIL eval $*: want exit $want_status and $code, got exit $status"; fail=$((fail + 1)) ;;
  esac
}
eval_refused 2 EVAL_ARGS addPrice 1
eval_refused 2 EVAL_ARGS addPrice x 1
eval_refused 2 EVAL_ARGS addPrice 18446744073709551616 1
eval_refused 2 EVAL_ARGS pick 2 4 9
eval_refused 1 EVAL_ENTRY nope
# S10a (u5): the list form and the base word (test/ir/hostlist.lang).
evfile=test/ir/hostlist.lang
eval_refused 2 EVAL_ARGS plIn 2 5
eval_refused 2 EVAL_ARGS amIn x

# The target (S3). The Wasm writer is in the build: `langc build
# examples/functions.lang` must exit 0 and write a module that wasm-validate
# accepts.
builds=0
status=0
build/langc $(kit examples/kit.txt functions.lang) build examples/functions.lang -o "$tmp/functions.wasm" 2>"$tmp/err" || status=$?
builds=$((builds + 1))
if [ "$status" -ne 0 ] || ! wasm-validate "$tmp/functions.wasm" 2>>"$tmp/err"; then
  echo "FAIL build functions: want exit 0 and a valid module, got exit $status: $(head -n 1 "$tmp/err")"
  fail=$((fail + 1))
fi
echo "builds: $builds checked"

# The IR: each example lowers, with one func line for each line of
# `langc abi`. functions.lang must retain at least one entry.
irs=0
for f in examples/*.lang; do
  status=0
  build/langc $(kit examples/kit.txt "${f#examples/}") ir "$f" >"$tmp/ir.txt" 2>"$tmp/ir.err" || status=$?
  irs=$((irs + 1))
  funcs=$(rg -c '^func ' "$tmp/ir.txt" || echo 0)
  entries=$(build/langc $(kit examples/kit.txt "${f#examples/}") abi "$f" | rg -c '.' || echo 0)
  [ "$status" -eq 0 ] && [ "$funcs" -eq "$entries" ] || { echo "FAIL ir $f: exit $status, $funcs funcs for $entries entries: $(head -n 1 "$tmp/ir.err")"; fail=$((fail + 1)); }
  if [ "$f" = examples/functions.lang ] && [ "$funcs" -eq 0 ]; then
    echo "FAIL ir functions: no entries"
    fail=$((fail + 1))
  fi
done
echo "ir: $irs lowered"

# The IR refusals (S3): `langc --kit check` must accept each file, and
# `langc --kit ir` must exit 1 and print `langc: ` and the given text first.
# closure.lang gives a function value at run time (REFUSE_RUNTIME_CLOSURE).
# kmap.lang uses a KMap operation at run time (a refuse() arm of lower.c).
# tree.lang folds a tree that exists only at run time (REFUSE_RUNTIME_TREE).
# spine.lang walks lists that exist only at run time, so its heap use has no
# static bound (S3).
irrefusals=0
ir_refused() {
  status=0
  build/langc --kit check "test/ir/$1" > /dev/null 2>&1 || status=$?
  [ "$status" -eq 0 ] || { echo "FAIL $1: check exit $status"; fail=$((fail + 1)); }
  status=0
  first=$(build/langc --kit ir "test/ir/$1" 2>&1 > /dev/null) || status=$?
  case "$status:$first" in
    "1:langc: $2"*) ;;
    *) echo "FAIL $1: want exit 1 and $2, got exit $status: $first"; fail=$((fail + 1)) ;;
  esac
  irrefusals=$((irrefusals + 1))
}
ir_refused closure.lang "REFUSE_RUNTIME_CLOSURE: bad: "
ir_refused kmap.lang "REFUSE_LOWER: got: the Wasm host does not lower an elim, KMap"
ir_refused tree.lang "REFUSE_RUNTIME_TREE: tips: "
ir_refused spine.lang "REFUSE_LOWER: trapHead: heap use has no static bound"
ir_refused lazy.lang "REFUSE_LOWER: lazy: heap use has no static bound"
ir_refused hop.lang "REFUSE_LOWER: hopDepth: a recursive fold over a block of families"
ir_refused memhost.lang "REFUSE_LOWER: memory: the name memory clashes with the memory export of the host form"
ir_refused entryparams.lang "ENTRY_PARAMS: tooMany: the entry has more than 64 parameters"
echo "ir refusals: $irrefusals checked"

# The IR lowerings (S3): `langc
# --kit check` must accept each file and `langc --kit ir` must exit 0. The
# IR text of natops.lang and of block.lang (S3) must be
# test/ir/natops.ir and test/ir/block.ir (golden files: a change of the
# lowering changes the text).
irlowered=0
ir_lowered() {
  status=0
  build/langc --kit check "test/ir/$1" > /dev/null 2>&1 || status=$?
  [ "$status" -eq 0 ] || { echo "FAIL $1: check exit $status"; fail=$((fail + 1)); }
  status=0
  build/langc --kit ir "test/ir/$1" >"$tmp/$1.ir" 2>"$tmp/ir.err" || status=$?
  [ "$status" -eq 0 ] || { echo "FAIL $1: want ir exit 0, got exit $status: $(head -n 1 "$tmp/ir.err")"; fail=$((fail + 1)); }
  irlowered=$((irlowered + 1))
}
ir_lowered natops.lang
cmp -s "$tmp/natops.lang.ir" test/ir/natops.ir || { echo "FAIL natops.lang: the IR text is not test/ir/natops.ir"; fail=$((fail + 1)); }
ir_lowered block.lang
cmp -s "$tmp/block.lang.ir" test/ir/block.ir || { echo "FAIL block.lang: the IR text is not test/ir/block.ir"; fail=$((fail + 1)); }
ir_lowered wide.lang
ir_lowered base.lang
ir_lowered femul.lang
ir_lowered memnohost.lang
ir_lowered prkit.lang
ir_lowered hostlist.lang
echo "ir lowerings: $irlowered lowered"

# The writer (S3): `langc --kit build
# test/ir/natops.lang` must exit 0 and write a module that wasm-validate
# accepts. In `wasm-objdump -x`, memory 0 must have 1 page (minimum =
# maximum = the pages of the largest heap bound, at least 1). The module of
# examples/functions.lang (the builds rows) has 0 heap words: its memory 0
# must also have 1 page. The Wasm runs and the differential lines run node:
# they are in the Wasm block below.

status=0
build/langc --kit build test/ir/natops.lang -o "$tmp/natops.wasm" 2>"$tmp/err" || status=$?
if [ "$status" -ne 0 ] || ! wasm-validate "$tmp/natops.wasm" 2>>"$tmp/err"; then
  echo "FAIL build natops: want exit 0 and a valid module, got exit $status: $(head -n 1 "$tmp/err")"
  fail=$((fail + 1))
fi
# The module of test/ir/block.lang (S3): the same build
# check. The notrap row below uses it.
status=0
build/langc --kit build test/ir/block.lang -o "$tmp/block.wasm" 2>"$tmp/err" || status=$?
if [ "$status" -ne 0 ] || ! wasm-validate "$tmp/block.wasm" 2>>"$tmp/err"; then
  echo "FAIL build block: want exit 0 and a valid module, got exit $status: $(head -n 1 "$tmp/err")"
  fail=$((fail + 1))
fi
# S10b ruling 14a: a refusal of the Wasm writer gives 1 stderr line and no
# output file. test/ir/deepnest.lang nests 1024 option levels: its IR
# nests deeper than WASM_DEPTH_MAX (2000). check and ir accept the file.
status=0
rm -f "$tmp/deepnest.wasm"
build/langc --kit build test/ir/deepnest.lang -o "$tmp/deepnest.wasm" 2>"$tmp/err" || status=$?
errs=$(rg -c '' "$tmp/err" || echo 0)
case "$status:$errs:$(head -n 1 "$tmp/err")" in
  "1:1:langc: WASM_DEPTH: -: the IR nests deeper than 2000 levels")
    [ ! -e "$tmp/deepnest.wasm" ] || { echo "FAIL build deepnest: the refused build left $tmp/deepnest.wasm"; fail=$((fail + 1)); } ;;
  *) echo "FAIL build deepnest: want exit 1, 1 stderr line and WASM_DEPTH, got exit $status, $errs lines: $(head -n 1 "$tmp/err")"; fail=$((fail + 1)) ;;
esac
# Q-S10b-20 (c): the same refusal for the 2 engine limits. The fold body
# of test/ir/manylocals.lang has 12544 natSub leaves: main has more than
# WASM_LOCALS_MAX (50000) locals. The body of main in test/ir/bigbody.lang
# has 83968 leaves: it is larger than WASM_BODY_BYTES_MAX (7654321)
# bytes. check and ir accept the 2 files.
status=0
rm -f "$tmp/manylocals.wasm"
build/langc --kit build test/ir/manylocals.lang -o "$tmp/manylocals.wasm" 2>"$tmp/err" || status=$?
errs=$(rg -c '' "$tmp/err" || echo 0)
case "$status:$errs:$(head -n 1 "$tmp/err")" in
  "1:1:langc: WASM_LOCALS: -: the function main has "*" locals; the limit is 50000")
    [ ! -e "$tmp/manylocals.wasm" ] || { echo "FAIL build manylocals: the refused build left $tmp/manylocals.wasm"; fail=$((fail + 1)); } ;;
  *) echo "FAIL build manylocals: want exit 1, 1 stderr line and WASM_LOCALS, got exit $status, $errs lines: $(head -n 1 "$tmp/err")"; fail=$((fail + 1)) ;;
esac
status=0
rm -f "$tmp/bigbody.wasm"
build/langc --kit build test/ir/bigbody.lang -o "$tmp/bigbody.wasm" 2>"$tmp/err" || status=$?
errs=$(rg -c '' "$tmp/err" || echo 0)
case "$status:$errs:$(head -n 1 "$tmp/err")" in
  "1:1:langc: WASM_BODY: -: the body of the function main has "*" bytes; the limit is 7654321")
    [ ! -e "$tmp/bigbody.wasm" ] || { echo "FAIL build bigbody: the refused build left $tmp/bigbody.wasm"; fail=$((fail + 1)); } ;;
  *) echo "FAIL build bigbody: want exit 1, 1 stderr line and WASM_BODY, got exit $status, $errs lines: $(head -n 1 "$tmp/err")"; fail=$((fail + 1)) ;;
esac
# The module of examples/state-no-history.lang: build lowers a
# state family as a plain family. The same build check; the notrap row
# below uses it. Its differential row is in the Wasm block below.
status=0
build/langc $(kit examples/kit.txt state-no-history.lang) build examples/state-no-history.lang -o "$tmp/state-no-history.wasm" 2>"$tmp/err" || status=$?
if [ "$status" -ne 0 ] || ! wasm-validate "$tmp/state-no-history.wasm" 2>>"$tmp/err"; then
  echo "FAIL build state-no-history: want exit 0 and a valid module, got exit $status: $(head -n 1 "$tmp/err")"
  fail=$((fail + 1))
fi
for mod in natops functions; do
  wasm-objdump -x "$tmp/$mod.wasm" 2>/dev/null | rg -q -x -F ' - memory[0] pages: initial=1 max=1' ||
    { echo "FAIL $mod.wasm: memory 0 is not initial=1 max=1"; fail=$((fail + 1)); }
done
# build/notraptool (test/notraptool.c, S3) must accept the
# modules of natops.lang, block.lang, functions.lang and
# state-no-history.lang: exit 0 and no output. It fails a module with unreachable, memory.grow, an opcode that
# is not in src/wasmop.h, an i64.div_u or i64.rem_u with no divisor guard,
# or a memory with no maximum or a maximum that is not the minimum.
notrapmods=0
for mod in natops block functions state-no-history; do
  notrapmods=$((notrapmods + 1))
  status=0
  got=$(build/notraptool "$tmp/$mod.wasm" 2>&1) || status=$?
  [ "$status" -eq 0 ] && [ -z "$got" ] ||
    { echo "FAIL notrap $mod.wasm: want exit 0 and no output, got exit $status: $got"; fail=$((fail + 1)); }
done
echo "notrap modules: $notrapmods checked"
# The bad rows (S3): each line of test/notrap/bad/expect.txt is
# `NAME MESSAGE`. wat2wasm makes $tmp/NAME.wasm from test/notrap/bad/NAME.wat.
# build/notraptool must exit 1 and print the one line
# `notraptool: $tmp/NAME.wasm: MESSAGE`.
notrapbad=0
while read -r name msg; do
  notrapbad=$((notrapbad + 1))
  status=0
  got=$(wat2wasm "test/notrap/bad/$name.wat" -o "$tmp/$name.wasm" 2>&1 && build/notraptool "$tmp/$name.wasm" 2>&1) || status=$?
  [ "$status" -eq 1 ] && [ "$got" = "notraptool: $tmp/$name.wasm: $msg" ] ||
    { echo "FAIL notrap bad $name: want exit 1 and $msg, got exit $status: $got"; fail=$((fail + 1)); }
done <test/notrap/bad/expect.txt
echo "notrap bad rows: $notrapbad checked"
# The kit evals of test/ir/spine.lang at 4. Each line is `NAME VALUE`.
spineevals=0
while read -r name want; do
  got=$(build/langc --kit eval test/ir/spine.lang "$name" 4 2>&1) || got="exit $?: $got"
  spineevals=$((spineevals + 1))
  [ "$got" = "$want" ] || { echo "FAIL spine $name 4: want $want, got $got"; fail=$((fail + 1)); }
done <<'EOF'
foldOnes 8
mapUp 20
bindUp 50
filterUp 3
trapHead 1
trapSum 3
filterTrap 7
bindTrap 1
sizeSum 20
sizeTrap 4
EOF
echo "spine evals: $spineevals checked"

# The Wasm target: each module builds and is valid. Then the differential:
# on the grid of test/grid.awk, node and `langc eval` give the same result
# for each entry. R0 (docs/PLAN.md section 2, Q-S0-42 (a)): no target
# traps, so a `trap` line on either side is a FAIL. The stderr of eval is
# not merged into stdout. A file in test/ir/ takes --kit.
wasms=0
cases=0
mismatches=0
pmismatches=0
difkit() {
  case "$1" in
    test/ir/*) echo --kit ;;
    *) kit examples/kit.txt "$(basename "$1")" ;;
  esac
}
for f in examples/*.lang test/ir/natops.lang test/ir/block.lang test/ir/proof-trap.lang test/ir/wide.lang test/ir/base.lang test/ir/femul.lang; do
  w="$tmp/$(basename "$f" .lang).wasm"
  wasms=$((wasms + 1))
  if ! build/langc $(difkit "$f") build "$f" -o "$w" 2>"$tmp/w.err" || ! wasm-validate "$w" 2>>"$tmp/w.err" ||
    ! build/notraptool "$w" 2>>"$tmp/w.err" ||
    ! wasm-objdump -x "$w" >/dev/null 2>>"$tmp/w.err"; then
    echo "FAIL wasm $f: $(head -n 1 "$tmp/w.err")"
    fail=$((fail + 1))
    continue
  fi
  build/langc $(difkit "$f") ir "$f" | awk -f test/grid.awk >"$tmp/cases.txt"
  : >"$tmp/want.txt"
  while read -r call; do
    status=0
    want=$(build/langc $(difkit "$f") eval "$f" $call 2>/dev/null) || status=$?
    [ "$status" -eq 0 ] || want="eval-exit-$status"
    # A Word result (S8b) prints as 0x0000000fw in eval; node prints 15.
    case "$want" in 0x*w) want=$((${want%w})) ;; esac
    echo "$want" >>"$tmp/want.txt"
  done <"$tmp/cases.txt"
  if ! node test/run-wasm.mjs "$w" - <"$tmp/cases.txt" >"$tmp/got.txt" 2>"$tmp/w.err"; then
    echo "FAIL node $f: $(head -n 1 "$tmp/w.err")"
    fail=$((fail + 1))
    continue
  fi
  if ! build/pontoond call "$w" - <"$tmp/cases.txt" >"$tmp/pgot.txt" 2>"$tmp/w.err"; then
    echo "FAIL pontoond $f: $(head -n 1 "$tmp/w.err")"
    fail=$((fail + 1))
    continue
  fi
  cases=$((cases + $(rg -c '.' "$tmp/cases.txt" || echo 0)))
  paste -d '|' "$tmp/cases.txt" "$tmp/want.txt" "$tmp/got.txt" | awk -F '|' '$2 != $3' >"$tmp/bad.txt"
  bad=$(rg -c '.' "$tmp/bad.txt" || echo 0)
  mismatches=$((mismatches + bad))
  [ "$bad" -eq 0 ] || { echo "FAIL differential $f: $bad mismatches, first $(head -n 1 "$tmp/bad.txt")"; fail=$((fail + 1)); }
  paste -d '|' "$tmp/cases.txt" "$tmp/want.txt" "$tmp/pgot.txt" | awk -F '|' '$2 != $3' >"$tmp/pbad.txt"
  pbad=$(rg -c '.' "$tmp/pbad.txt" || echo 0)
  pmismatches=$((pmismatches + pbad))
  [ "$pbad" -eq 0 ] || { echo "FAIL pontoond differential $f: $pbad mismatches, first $(head -n 1 "$tmp/pbad.txt")"; fail=$((fail + 1)); }
  traps=$(cat "$tmp/want.txt" "$tmp/got.txt" "$tmp/pgot.txt" | rg -c -x -F trap || echo 0)
  [ "$traps" -eq 0 ] || { echo "FAIL trap $f: $traps trap lines (R0)"; fail=$((fail + 1)); }
done
echo "wasm: $wasms modules valid"
echo "differential: $cases cases, $mismatches mismatches"
echo "pontoond differential: $cases cases, $pmismatches mismatches"
# A Flag argument larger than 1 (langc eval refuses it with EVAL_ARGS). The
# ported no-trap writer (Q-S2-1): the entry sets a Flag argument of 2
# or more to 1 (flag_norm in src/wasm.c), so the module gives 4 and does
# not trap.
got=$(node test/run-wasm.mjs "$tmp/entries.wasm" pick 2 4 9 2>&1) || true
[ "$got" = "4" ] || { echo "FAIL wasm pick 2 4 9: want 4, got $got"; fail=$((fail + 1)); }
got=$(build/pontoond call "$tmp/entries.wasm" pick 2 4 9 2>&1) || true
[ "$got" = "4" ] || { echo "FAIL pontoond pick 2 4 9: want 4, got $got"; fail=$((fail + 1)); }
# A Word argument of 2^32 or more (S8b). The entry keeps the low 32 bits of a
# Word argument (flag_norm in src/wasm.c), so weq 4294967297 1 gives 1.
# Without the mask, the module compares 2^32 + 1 with 1 and gives 0.
build/langc $(kit examples/kit.txt crypto.lang) build examples/crypto.lang -o "$tmp/crypto.wasm" 2>/dev/null || true
got=$(node test/run-wasm.mjs "$tmp/crypto.wasm" weq 4294967297 1 2>&1) || true
[ "$got" = "1" ] || { echo "FAIL wasm weq 4294967297 1: want 1, got $got"; fail=$((fail + 1)); }
got=$(build/pontoond call "$tmp/crypto.wasm" weq 4294967297 1 2>&1) || true
[ "$got" = "1" ] || { echo "FAIL pontoond weq 4294967297 1: want 1, got $got"; fail=$((fail + 1)); }
# S11 (Q-S0-27 (a), Q-S11-4 (a)): wasmtime oracle on small scalar modules only
# (never on t1.wasm, where Cranelift spikes past 3 GiB RSS).
wtcases=0
wtbad=0
wt_check() {
  wtmod=$1
  wtfn=$2
  shift 2
  wtargs=""
  for wta in "$@"; do
    wtargs="$wtargs ${wta%w}"
  done
  wtcases=$((wtcases + 1))
  pg=$(build/pontoond call "$tmp/$wtmod.wasm" "$wtfn" "$@" 2>/dev/null) || pg="err"
  ng=$(node test/run-wasm.mjs "$tmp/$wtmod.wasm" "$wtfn" "$@" 2>/dev/null) || ng="err"
  wtrc=0
  wasmtime --invoke "$wtfn" "$tmp/$wtmod.wasm" $wtargs >"$tmp/wt.out" 2>/dev/null || wtrc=$?
  wtraw=$(tail -n 1 "$tmp/wt.out" | tr -d ' \r')
  if [ "$wtrc" -ne 0 ] || [ -z "$wtraw" ]; then
    echo "FAIL wasmtime $wtmod $wtfn $*: exit $wtrc"
    wtbad=$((wtbad + 1))
    fail=$((fail + 1))
    return
  fi
  wg=$(perl -Mbigint -e 'my $x = $ARGV[0]; if ($x < 0) { $x += (1 << 64); } print "$x\n";' -- "$wtraw")
  if [ "$pg" != "$wg" ] || [ "$ng" != "$wg" ]; then
    echo "FAIL wasmtime $wtmod $wtfn $*: pontoond=$pg node=$ng wasmtime=$wg"
    wtbad=$((wtbad + 1))
    fail=$((fail + 1))
  fi
}
if ! command -v wasmtime >/dev/null 2>&1; then
  echo "FAIL wasmtime: wasmtime is not on PATH"
  fail=$((fail + 1))
else
  wt_check entries pick 2 4 9
  wt_check crypto weq 4294967297 1
  wt_check natops addOr 9223372036854775807 1
  for wtpair in entries:examples/entries.lang crypto:examples/crypto.lang natops:test/ir/natops.lang block:test/ir/block.lang wide:test/ir/wide.lang; do
    wtm=${wtpair%%:*}
    wtf=${wtpair#*:}
    build/langc $(difkit "$wtf") ir "$wtf" | awk -f test/grid.awk | head -n 4 >"$tmp/wt.cases"
    while read -r wtline; do
      set -- $wtline
      wt_check "$wtm" "$@"
    done <"$tmp/wt.cases"
  done
fi
echo "wasmtime oracle: $wtcases cases, $wtbad mismatches"

# The host rows (S10a u5, the port of the S9a t1 rows): a rows file has lines
# KIND|CALL|WANT for the entries of SRC (built with --kit). A D row compares
# node with `langc eval`, as the loop above does (the at:B: prefixes, the
# commas and the out:N word go). A G row compares node with WANT. A build
# fail, a node fail, a mismatch or a trap line is a FAIL. The h prefix keeps
# the names of the caller.
hostrows() {
  hname=$1
  hsrc=$2
  hd=0
  hg=0
  hbad=0
  hpbad=0
  if ! build/langc --kit build "$hsrc" -o "$tmp/${hname}r.wasm" 2>"$tmp/w.err"; then
    echo "FAIL $hname build: $(head -n 1 "$tmp/w.err")"
    fail=$((fail + 1))
  else
    : >"$tmp/hcalls.txt"
    : >"$tmp/hwant.txt"
    while IFS='|' read -r hkind hcall hwant; do
      echo "$hcall" >>"$tmp/hcalls.txt"
      case "$hkind" in
        D)
          hd=$((hd + 1))
          hst=0
          hargs=$(echo "${hcall% out:*}" | awk '{ gsub(/at:[0-9]+:/, ""); gsub(/,/, " "); print }')
          hwant=$(build/langc --kit eval "$hsrc" $hargs 2>/dev/null </dev/null) || hst=$?
          [ "$hst" -eq 0 ] || hwant="eval-exit-$hst"
          ;;
        G) hg=$((hg + 1)) ;;
        *) hwant="bad-kind-$hkind" ;;
      esac
      echo "$hwant" >>"$tmp/hwant.txt"
    done <"$3"
    if ! node test/run-wasm.mjs "$tmp/${hname}r.wasm" - <"$tmp/hcalls.txt" >"$tmp/hgot.txt" 2>"$tmp/w.err"; then
      echo "FAIL $hname node: $(head -n 1 "$tmp/w.err")"
      fail=$((fail + 1))
    else
      paste -d '|' "$tmp/hcalls.txt" "$tmp/hwant.txt" "$tmp/hgot.txt" | awk -F '|' '$2 != $3' >"$tmp/hbad.txt"
      hbad=$(rg -c '.' "$tmp/hbad.txt" || echo 0)
      [ "$hbad" -eq 0 ] || { echo "FAIL $hname rows: $hbad mismatches, first $(head -n 1 "$tmp/hbad.txt" | cut -c 1-160)"; fail=$((fail + 1)); }
      htraps=$(cat "$tmp/hwant.txt" "$tmp/hgot.txt" | rg -c -x -F trap || echo 0)
      [ "$htraps" -eq 0 ] || { echo "FAIL $hname trap: $htraps trap lines (R0)"; fail=$((fail + 1)); }
    fi
    if ! build/pontoond call "$tmp/${hname}r.wasm" - <"$tmp/hcalls.txt" >"$tmp/hpgot.txt" 2>"$tmp/w.err"; then
      echo "FAIL $hname pontoond: $(head -n 1 "$tmp/w.err")"
      fail=$((fail + 1))
    else
      paste -d '|' "$tmp/hcalls.txt" "$tmp/hwant.txt" "$tmp/hpgot.txt" | awk -F '|' '$2 != $3' >"$tmp/hpbad.txt"
      hpbad=$(rg -c '.' "$tmp/hpbad.txt" || echo 0)
      [ "$hpbad" -eq 0 ] || { echo "FAIL $hname pontoond rows: $hpbad mismatches, first $(head -n 1 "$tmp/hpbad.txt" | cut -c 1-160)"; fail=$((fail + 1)); }
      hptraps=$(rg -c -x -F trap "$tmp/hpgot.txt" || echo 0)
      [ "$hptraps" -eq 0 ] || { echo "FAIL $hname pontoond trap: $hptraps trap lines (R0)"; fail=$((fail + 1)); }
    fi
  fi
  echo "$hname rows: $hd diff, $hg golden, $hbad mismatches"
  echo "pontoond $hname: $((hd + hg)) rows, $hpbad mismatches"
}
hostrows t1 domain/t1.lang test/ir/t1-rows.txt
hostrows hostlist test/ir/hostlist.lang test/ir/hostlist-rows.txt
# OPEN-7 (R0): no trap path in the T1 module, and a second build gives the same bytes.
hst=0
hout=$(build/notraptool "$tmp/t1r.wasm" 2>&1) || hst=$?
[ "$hst" -eq 0 ] && [ -z "$hout" ] || { echo "FAIL t1 notrap: exit $hst: $(echo "$hout" | head -n 1 | cut -c 1-160)"; fail=$((fail + 1)); }
build/langc --kit build domain/t1.lang -o "$tmp/t1s.wasm" 2>/dev/null || true
cmp -s "$tmp/t1r.wasm" "$tmp/t1s.wasm" || { echo "FAIL t1 same bytes: a second build of domain/t1.lang differs"; fail=$((fail + 1)); }
t1_sha=$(shasum -a 256 "$tmp/t1r.wasm" | awk '{print $1}')
[ "$t1_sha" = "5d9a4af96c18a8dbcffeca7d1a3ab19e28a52fd24a012662654379fc522c8276" ] || { echo "FAIL t1 sha256 drift: got $t1_sha"; fail=$((fail + 1)); }
# S11 (Q-S11-1 (a), Q-S11-2 (a)): pontoond check, negative/trap controls,
# replay fixtures (direct + --step parity, law G2 amend, closes, >16 hybrid)
# and parse/usage exit codes.
pdvalid=0
for pdmod in t1r hostlistr; do
  hst=0
  hout=$(build/pontoond check "$tmp/${pdmod}.wasm" 2>&1) || hst=$?
  case "$hst:$hout" in
    "0:ok "*) pdvalid=$((pdvalid + 1)) ;;
    *) echo "FAIL pontoond check $pdmod: exit $hst: $hout"; fail=$((fail + 1)) ;;
  esac
done
pdbad=0
for pdpair in "import:import section" "badop:opcode 0x6A" "memlimit:memory max"; do
  pdw=${pdpair%%:*}
  pdmsg=${pdpair#*:}
  pdbad=$((pdbad + 1))
  hst=0
  hout=$(wat2wasm "test/pontoond/bad/$pdw.wat" -o "$tmp/pd-$pdw.wasm" 2>&1 && build/pontoond check "$tmp/pd-$pdw.wasm" 2>&1) || hst=$?
  case "$hst:$hout" in
    1:*"$pdmsg"*) ;;
    *) echo "FAIL pontoond bad $pdw: want exit 1 and $pdmsg, got $hst: $hout"; fail=$((fail + 1)) ;;
  esac
done
wat2wasm test/pontoond/bad/div0.wat -o "$tmp/pd-div0.wasm" 2>/dev/null
hst=0; hout=$(build/pontoond call "$tmp/pd-div0.wasm" f 10 0 2>/dev/null) || hst=$?
[ "$hst:$hout" = "0:trap" ] || { echo "FAIL pontoond trap div0: want 0:trap, got $hst:$hout"; fail=$((fail + 1)); }
hst=0; hout=$(build/pontoond call "$tmp/pd-div0.wasm" f 10 2 2>/dev/null) || hst=$?
[ "$hst:$hout" = "0:5" ] || { echo "FAIL pontoond ctrl div0: want 0:5, got $hst:$hout"; fail=$((fail + 1)); }
hst=0; hout=$(build/pontoond call "$tmp/pd-div0.wasm" f 0 2 out:1 2>"$tmp/pd.err") || hst=$?
[ "$hst" -eq 2 ] && [ -z "$hout" ] && [ -s "$tmp/pd.err" ] || { echo "FAIL pontoond out: oob: want exit 2, got $hst:$hout"; fail=$((fail + 1)); }
pdbad=$((pdbad + 1))
wat2wasm test/pontoond/bad/oob.wat -o "$tmp/pd-oob.wasm" 2>/dev/null
hst=0; hout=$(build/pontoond call "$tmp/pd-oob.wasm" f 65532 2>/dev/null) || hst=$?
[ "$hst:$hout" = "0:trap" ] || { echo "FAIL pontoond trap oob: want 0:trap, got $hst:$hout"; fail=$((fail + 1)); }
hst=0; hout=$(build/pontoond call "$tmp/pd-oob.wasm" f 65528 2>/dev/null) || hst=$?
[ "$hst:$hout" = "0:0" ] || { echo "FAIL pontoond ctrl oob: want 0:0, got $hst:$hout"; fail=$((fail + 1)); }
pdbad=$((pdbad + 1))
wat2wasm test/pontoond/bad/loop.wat -o "$tmp/pd-loop.wasm" 2>/dev/null
hst=0; hout=$(build/pontoond call --limit 1000 "$tmp/pd-loop.wasm" f 2>/dev/null) || hst=$?
[ "$hst:$hout" = "0:trap" ] || { echo "FAIL pontoond trap loop: want 0:trap, got $hst:$hout"; fail=$((fail + 1)); }
pdbad=$((pdbad + 1))
echo "pontoond checks: $pdvalid valid, $pdbad bad"
pdlogs=0
pdruns=0
while IFS='|' read -r pdf pdmode pdrc pdwant; do
  pdlogs=$((pdlogs + 1))
  pdruns=$((pdruns + 1))
  hst=0
  hout=$(build/pontoond replay "$tmp/t1r.wasm" "test/pontoond/$pdf" 2>"$tmp/pd.err") || hst=$?
  if [ "$hst" -ne "$pdrc" ] || [ "$hout" != "$pdwant" ]; then
    echo "FAIL pontoond replay $pdf: want $pdrc:$pdwant, got $hst:$hout ($(head -n 1 "$tmp/pd.err"))"
    fail=$((fail + 1))
  fi
  if [ "$pdmode" = "both" ]; then
    pdruns=$((pdruns + 1))
    hst2=0
    hout2=$(build/pontoond replay --step "$tmp/t1r.wasm" "test/pontoond/$pdf" 2>"$tmp/pd.err") || hst2=$?
    if [ "$hst2" -ne "$pdrc" ] || [ "$hout2" != "$pdwant" ]; then
      echo "FAIL pontoond replay --step $pdf: want $pdrc:$pdwant, got $hst2:$hout2 ($(head -n 1 "$tmp/pd.err"))"
      fail=$((fail + 1))
    fi
  fi
done <test/pontoond/expect.txt
printf 'price 5\n' >"$tmp/pd-err1.log"
printf 'params 2 10 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0\namend 5 3 20 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 9 9 5\n' >"$tmp/pd-err2.log"
printf 'params 2 10 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0\nbogus 1\n' >"$tmp/pd-err3.log"
for pde in pd-err1.log pd-err2.log pd-err3.log; do
  hst=0
  build/pontoond replay "$tmp/t1r.wasm" "$tmp/$pde" >"$tmp/pd.out" 2>"$tmp/pd.err" || hst=$?
  [ "$hst" -eq 2 ] && [ ! -s "$tmp/pd.out" ] && [ -s "$tmp/pd.err" ] || { echo "FAIL pontoond badlog $pde: want exit 2, got $hst"; fail=$((fail + 1)); }
done
for pdu in "" "bogus"; do
  hst=0
  build/pontoond $pdu >/dev/null 2>&1 || hst=$?
  [ "$hst" -eq 2 ] || { echo "FAIL pontoond usage '$pdu': want exit 2, got $hst"; fail=$((fail + 1)); }
done
hst=0
hout=$(build/pontoond check "$tmp/missing.wasm" 2>&1) || hst=$?
case "$hst:$hout" in
  "2:pontoond: cannot read "*) ;;
  *) echo "FAIL pontoond missing file: want exit 2 cannot read, got $hst: $hout"; fail=$((fail + 1)) ;;
esac
echo "pontoond replay: $pdlogs logs, $pdruns runs"
pdrep_gold=0
pdrep_err=0
while IFS='|' read -r pdf pdmode pdrc pdwant; do
  sflag=""
  [ "$pdmode" = "step" ] && sflag="--step"
  pdrep_gold=$((pdrep_gold + 1))
  hst=0
  build/pontoond replay --json $sflag "$tmp/t1r.wasm" "test/pontoond/$pdf" >"$tmp/pd.out" 2>"$tmp/pd.err" || hst=$?
  if [ "$hst" -ne "$pdrc" ] || [ -s "$tmp/pd.err" ] || ! cmp -s "$tmp/pd.out" "test/pontoond/json/$pdwant"; then
    echo "FAIL pontoond report $pdf ($pdmode): want $pdrc:test/pontoond/json/$pdwant, got $hst: $(head -c 200 "$tmp/pd.out") ($(head -n 1 "$tmp/pd.err"))"
    fail=$((fail + 1))
  fi
done <test/pontoond/json/expect.txt
for pde in pd-err1.log pd-err2.log pd-err3.log; do
  pdrep_err=$((pdrep_err + 1))
  hst=0
  build/pontoond replay --json "$tmp/t1r.wasm" "$tmp/$pde" >"$tmp/pd.out" 2>"$tmp/pd.err" || hst=$?
  [ "$hst" -eq 2 ] && [ ! -s "$tmp/pd.out" ] && [ -s "$tmp/pd.err" ] || { echo "FAIL pontoond report badlog $pde: want exit 2, got $hst"; fail=$((fail + 1)); }
done
for pda in "--json --bogus $tmp/t1r.wasm test/pontoond/lifecycle.log" "--json $tmp/t1r.wasm $tmp/missing.log"; do
  pdrep_err=$((pdrep_err + 1))
  hst=0
  build/pontoond replay $pda >"$tmp/pd.out" 2>"$tmp/pd.err" || hst=$?
  [ "$hst" -eq 2 ] && [ ! -s "$tmp/pd.out" ] && [ -s "$tmp/pd.err" ] || { echo "FAIL pontoond report err '$pda': want exit 2, got $hst"; fail=$((fail + 1)); }
done
echo "pontoond report: $pdrep_gold golden, $pdrep_err error"

# mcp rows: begin
# S16a (Q-S16-1 (a) to Q-S16-6 (a), docs/MCP.md; the rows of permit-lang
# test/gate.sh). The CLI verbs explain, base and law: each row of
# src/front/codes.c explains, and `langc base` and `langc law ID` equal the 53
# rows of design/DESIGN.md sections 3 and 6 with the status of the 4 law
# buckets of src/front/json.c (16/5/2/3). The export names of src/mcp.c equal
# the tools/list enums and the front tables. Each test/mcp/NAME.in is a row:
# build/mcptool runs `langc mcp` (`langc --kit mcp` when NAME starts with
# kit-); the stdout equals test/mcp/NAME.out byte for byte, the stderr is empty
# and the exit is 0. build/mcptool exits 1 on each of 4 bad inputs: a changed
# .out, a missing .out, no rows and a server that writes on stderr. The files
# that the rows write below build/ equal the files of the CLI, and the text of
# t2, t3 and t4 equals the CLI stdout. A line of 1048577 bytes
# (MCP_LINE_MAX_BYTES of src/mcp.h, plus 1) gets the -32700 reply with id null,
# a line that fills the request arena gets -32603, and the ping on the next
# line gets its reply.
verbs=0
status=0
build/langc explain REFUSE_DEPTH >"$tmp/v.out" 2>"$tmp/v.err" || status=$?
if [ "$status" -eq 0 ] && [ ! -s "$tmp/v.err" ] && [ "$(($(wc -l <"$tmp/v.out")))" -eq 1 ] && rg -q '^REFUSE_DEPTH: ' "$tmp/v.out"; then
  verbs=$((verbs + 1))
else
  echo "FAIL explain REFUSE_DEPTH: exit $status"
  fail=$((fail + 1))
fi
kmap=$(rg -o '^  \{"REFUSE_BASE", "[^"]*", "[^"]*", "([A-Z_0-9]+)"\}' -r '$1' src/front/codes.c) || kmap=MISSING
status=0
build/langc explain REFUSE_BASE >"$tmp/v.out" 2>"$tmp/v.err" || status=$?
if [ "$status" -eq 0 ] && [ ! -s "$tmp/v.err" ] && rg -q "^REFUSE_BASE: .*$kmap" "$tmp/v.out"; then
  verbs=$((verbs + 1))
else
  echo "FAIL explain REFUSE_BASE: exit $status, or no kernel code $kmap"
  fail=$((fail + 1))
fi
status=0
build/langc explain NOPE >"$tmp/v.out" 2>"$tmp/v.err" || status=$?
if [ "$status" -eq 1 ] && [ ! -s "$tmp/v.out" ] && rg -q '^langc: EXPLAIN: ' "$tmp/v.err"; then
  verbs=$((verbs + 1))
else
  echo "FAIL explain NOPE: want exit 1, got $status"
  fail=$((fail + 1))
fi
ecodes=0
erows=0
for c in $(rg -o '^  \{"([A-Z_0-9]+)", ' -r '$1' src/front/codes.c); do
  erows=$((erows + 1))
  status=0
  build/langc explain "$c" >"$tmp/v.out" 2>"$tmp/v.err" || status=$?
  if [ "$status" -eq 0 ] && [ ! -s "$tmp/v.err" ] && rg -q "^$c: " "$tmp/v.out"; then
    ecodes=$((ecodes + 1))
  else
    echo "FAIL explain $c: exit $status"
    fail=$((fail + 1))
  fi
done
echo "explain codes: $ecodes of $erows"
[ "$erows" -eq 71 ] || { echo "FAIL explain codes: want 71 rows, got $erows"; fail=$((fail + 1)); }
awk '/^## / { on = ($0 ~ /^## 3\. Base types/) } on && /^\| `/ { sub(/^\| /, ""); sub(/ \|$/, ""); sub(/ \| /, ": "); print }' design/DESIGN.md >"$tmp/base.want"
status=0
build/langc base >"$tmp/base.got" 2>"$tmp/v.err" || status=$?
brows=$(($(wc -l <"$tmp/base.got")))
if [ "$status" -eq 0 ] && [ ! -s "$tmp/v.err" ] && [ "$brows" -eq 27 ] && cmp -s "$tmp/base.want" "$tmp/base.got"; then
  verbs=$((verbs + 1))
else
  echo "FAIL base: exit $status, $brows rows, or the rows are not design/DESIGN.md section 3"
  fail=$((fail + 1))
fi
: >"$tmp/law.st"
for b in DISCHARGED ASSUMED AT_TARGET EXTERNAL; do
  awk -v b="$b" 'index($0, "LAWS_" b "[] = {") { on = 1 } on { print } on && /\};/ { on = 0 }' src/front/json.c |
    rg -o '"[A-Z][0-9]+"' | tr -d '"' | awk -v b="$b" '{ print $1 " " b }' >>"$tmp/law.st"
done
lbuckets=$(awk '{ n[$2]++ } END { printf "%d/%d/%d/%d", n["DISCHARGED"], n["ASSUMED"], n["AT_TARGET"], n["EXTERNAL"] }' "$tmp/law.st")
awk '/^## / { on = ($0 ~ /^## 6\. Laws/) } on && /^\| [A-Z][0-9]+ \|/ {
  sub(/^\| /, ""); sub(/ \|$/, ""); n = index($0, " | "); rest = substr($0, n + 3); m = index(rest, " | ")
  print substr($0, 1, n - 1) " " substr(rest, 1, m - 1) " (" substr(rest, m + 3) ")" }' design/DESIGN.md >"$tmp/law.rows"
: >"$tmp/law.want"
: >"$tmp/law.got"
while read -r id rest; do
  st=$(awk -v id="$id" '$1 == id { print $2 }' "$tmp/law.st")
  printf '%s [%s]: %s\n' "$id" "$st" "$rest" >>"$tmp/law.want"
  build/langc law "$id" >>"$tmp/law.got" 2>&1 || true
done <"$tmp/law.rows"
lrows=$(($(wc -l <"$tmp/law.want")))
if [ "$lrows" -eq 26 ] && [ "$lbuckets" = "16/5/2/3" ] && cmp -s "$tmp/law.want" "$tmp/law.got"; then
  verbs=$((verbs + 1))
else
  echo "FAIL law: $lrows rows, buckets $lbuckets, or the rows are not design/DESIGN.md section 6: $(cmp "$tmp/law.want" "$tmp/law.got" 2>&1 | head -n 1)"
  fail=$((fail + 1))
fi
status=0
build/langc law ZZ >"$tmp/v.out" 2>"$tmp/v.err" || status=$?
if [ "$status" -eq 1 ] && [ ! -s "$tmp/v.out" ] && rg -q '^langc: LAW: ' "$tmp/v.err"; then
  verbs=$((verbs + 1))
else
  echo "FAIL law ZZ: want exit 1, got $status"
  fail=$((fail + 1))
fi
echo "plan rows: $((brows + lrows)) of 53, law buckets $lbuckets"
echo "cli verbs: $verbs of 6"
mnames=""
for t in 2 3 4; do
  awk -v t="$t" 'index($0, "T" t "_NAMES[] = {")' src/mcp.c | rg -o '"[a-z-]+"' | tr -d '"' >"$tmp/n.mcp" || true
  rg -o "\"name\":\"t$t\".*?\"enum\":\\[([^\\]]*)\\]" -r '$1' test/mcp/lifecycle.out | tr ',' '\n' | tr -d '"' >"$tmp/n.enum" || true
  case $t in
    2) awk '/RELATIONS\[\] = \{/ { on = 1; next } on && /^\};/ { on = 0 } on' src/front/t2.c | rg -o '^ *\{T2_[A-Z_]+, "([a-z-]+)"' -r '$1' >"$tmp/n.front" || true ;;
    3 | 4) rg -o 'strcmp\(name, "([a-z-]+)"\) == 0\) \{ if \(out' -r '$1' "src/front/t$t.c" >"$tmp/n.front" || true ;;
  esac
  if [ ! -s "$tmp/n.mcp" ] || ! cmp -s "$tmp/n.mcp" "$tmp/n.enum" || ! cmp -s "$tmp/n.mcp" "$tmp/n.front"; then
    echo "FAIL mcp names t$t: T${t}_NAMES of src/mcp.c, the tools/list enum and src/front/t$t.c are not equal"
    fail=$((fail + 1))
  fi
  mnames="$mnames/$(($(wc -l <"$tmp/n.mcp")))"
done
echo "mcp names: ${mnames#/}"
[ "${mnames#/}" = "6/5/3" ] || { echo "FAIL mcp names: want 6/5/3"; fail=$((fail + 1)); }
rm -f build/mcp-guest.wasm build/mcp-bad.wasm build/mcp-main.wasm build/mcp-runtime.wasm \
  build/main.nr build/Nargo.toml build/swap.t3 build/swap.json build/quote.bristol build/quote.json
status=0
build/mcptool test/mcp/*.in || status=$?
[ "$status" -eq 0 ] || { echo "FAIL mcp: build/mcptool exit $status"; fail=$((fail + 1)); }
mkdir -p "$tmp/neg/w/build"
cp test/mcp/explain.in test/mcp/explain.out "$tmp/neg/"
printf x >>"$tmp/neg/explain.out"
neg=0
status=0
build/mcptool "$tmp/neg/explain.in" >"$tmp/neg.out" 2>&1 || status=$?
if [ "$status" -eq 1 ]; then
  neg=$((neg + 1))
else
  echo "FAIL mcp negative changed .out: exit $status"
  fail=$((fail + 1))
fi
cp test/mcp/explain.out "$tmp/neg/explain.out"
cp test/mcp/explain.in "$tmp/neg/kit-explain.in"
status=0
build/mcptool "$tmp/neg/explain.in" "$tmp/neg/kit-explain.in" >"$tmp/neg.out" 2>&1 || status=$?
if [ "$status" -eq 1 ]; then
  neg=$((neg + 1))
else
  echo "FAIL mcp negative missing .out: exit $status"
  fail=$((fail + 1))
fi
status=0
build/mcptool >"$tmp/neg.out" 2>&1 || status=$?
if [ "$status" -eq 1 ]; then
  neg=$((neg + 1))
else
  echo "FAIL mcp negative no rows: exit $status"
  fail=$((fail + 1))
fi
mroot=$(pwd)
printf '#!/bin/sh\necho noise >&2\nexec "%s/build/langc" "$@"\n' "$mroot" >"$tmp/neg/w/build/langc"
chmod +x "$tmp/neg/w/build/langc"
status=0
(cd "$tmp/neg/w" && "$mroot/build/mcptool" "$mroot/test/mcp/explain.in") >"$tmp/neg.out" 2>&1 || status=$?
if [ "$status" -eq 1 ] && rg -q 'the stderr is not empty' "$tmp/neg.out"; then
  neg=$((neg + 1))
else
  echo "FAIL mcp negative stderr: exit $status"
  fail=$((fail + 1))
fi
echo "mcp negatives: $neg of 4"
tools=0
for t in check fmt explain list-base show-law eval report build t2 t3 t4; do
  if rg -qF -- "\"method\":\"tools/call\",\"params\":{\"name\":\"$t\"" test/mcp/*.in; then
    tools=$((tools + 1))
  else
    echo "FAIL mcp tools: no row of test/mcp calls $t"
    fail=$((fail + 1))
  fi
done
echo "mcp tools: $tools of 11"
mbuilds=0
for t in main runtime; do
  status=0
  case $t in
    main) build/langc --kit build examples/functions.lang -o "$tmp/mb.$t" >"$tmp/mb.out" 2>&1 || status=$? ;;
    runtime) build/langc --kit build examples/functions.lang -o "$tmp/mb.$t" --runtime >"$tmp/mb.out" 2>&1 || status=$? ;;
  esac
  if [ "$status" -eq 0 ] && cmp -s "build/mcp-$t.wasm" "$tmp/mb.$t"; then
    mbuilds=$((mbuilds + 1))
  else
    echo "FAIL mcp build $t: langc build exit $status, or build/mcp-$t.wasm is not the file of the CLI"
    fail=$((fail + 1))
  fi
done
[ -s build/mcp-guest.wasm ] && [ ! -e build/mcp-bad.wasm ] || { echo "FAIL mcp build: build/mcp-guest.wasm is absent or build/mcp-bad.wasm is present"; fail=$((fail + 1)); }
echo "mcp builds: $mbuilds of 2"
# jesc FILE prints the text of FILE as the body of a JSON string.
jesc() {
  awk 'BEGIN { ORS = "" } { n = length($0); for (i = 1; i <= n; i++) { c = substr($0, i, 1)
    if (c == "\\" || c == "\"") printf "\\%s", c; else printf "%s", c } printf "\\n" }' "$1"
}
mexp=0
while read -r tool name f1 f2; do
  mkdir -p "$tmp/mx-$tool"
  status=0
  build/langc "$tool" "$name" domain/domain.lang >"$tmp/mx.cli" 2>"$tmp/mx.err" || status=$?
  printf '{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"%s","arguments":{"path":"domain/domain.lang","name":"%s"}}}\n' "$tool" "$name" >"$tmp/mx.in"
  {
    printf '{"jsonrpc":"2.0","id":1,"result":{"content":[{"type":"text","text":"'
    jesc "$tmp/mx.cli"
    printf '"}],"isError":false}}\n'
  } >"$tmp/mx.want"
  mst=0
  build/langc mcp <"$tmp/mx.in" >"$tmp/mx.out" 2>"$tmp/mx.err2" || mst=$?
  if [ "$status" -eq 0 ] && [ "$mst" -eq 0 ] && [ -s "$tmp/mx.cli" ] && [ ! -s "$tmp/mx.err2" ] && cmp -s "$tmp/mx.want" "$tmp/mx.out"; then
    mexp=$((mexp + 1))
  else
    echo "FAIL mcp export $tool $name: CLI exit $status, MCP exit $mst, or the text is not the CLI stdout"
    fail=$((fail + 1))
  fi
  status=0
  build/langc "$tool" -o "$tmp/mx-$tool" "$name" domain/domain.lang >"$tmp/mx.cli" 2>&1 || status=$?
  if [ "$status" -eq 0 ] && cmp -s "build/$f1" "$tmp/mx-$tool/$f1" && cmp -s "build/$f2" "$tmp/mx-$tool/$f2"; then
    mexp=$((mexp + 1))
  else
    echo "FAIL mcp export $tool $name out_dir: CLI exit $status, or build/$f1 and build/$f2 are not the files of the CLI"
    fail=$((fail + 1))
  fi
done <<EOF
t2 swap main.nr Nargo.toml
t3 swap swap.t3 swap.json
t4 quote quote.bristol quote.json
EOF
echo "mcp exports: $mexp of 6"
mpre='{"jsonrpc":"2.0","id":8,"method":"ping","params":{"pad":"'
{
  printf '%s' "$mpre"
  head -c $((1048577 - ${#mpre} - 3)) /dev/zero | tr '\0' a
  printf '"}}\n{"jsonrpc":"2.0","id":9,"method":"ping"}\n'
} >"$tmp/long.in"
printf '%s\n' '{"jsonrpc":"2.0","id":null,"error":{"code":-32700,"message":"Parse error"}}' \
  '{"jsonrpc":"2.0","id":9,"result":{}}' >"$tmp/long.want"
mlong=0
mlen=$(($(head -n 1 "$tmp/long.in" | wc -c)))
status=0
build/langc mcp <"$tmp/long.in" >"$tmp/long.out" 2>"$tmp/long.err" || status=$?
if [ "$mlen" -eq 1048578 ] && [ "$status" -eq 0 ] && cmp -s "$tmp/long.want" "$tmp/long.out" && [ ! -s "$tmp/long.err" ]; then
  mlong=$((mlong + 1))
else
  echo "FAIL mcp long line: line of $mlen bytes, exit $status, or the reply is not $tmp/long.want"
  fail=$((fail + 1))
fi
echo "mcp long line: $mlong of 1"
awk 'BEGIN { printf "["; for (i = 0; i < 300000; i++) printf "[],"; print "[]]"; print "{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"ping\"}" }' >"$tmp/arena.in"
printf '%s\n' '{"jsonrpc":"2.0","id":null,"error":{"code":-32603,"message":"Internal error"}}' \
  '{"jsonrpc":"2.0","id":9,"result":{}}' >"$tmp/long.want"
marena=0
status=0
build/langc mcp <"$tmp/arena.in" >"$tmp/long.out" 2>"$tmp/long.err" || status=$?
if [ "$status" -eq 0 ] && cmp -s "$tmp/long.want" "$tmp/long.out" && [ ! -s "$tmp/long.err" ]; then
  marena=$((marena + 1))
else
  echo "FAIL mcp arena line: exit $status, or the reply is not $tmp/long.want"
  fail=$((fail + 1))
fi
echo "mcp arena line: $marena of 1"
# mcp rows: end
# skill rows: begin
# The skill rows (S16b, Q-S16-5 (a), Q-S16-6 (a)). Each examples/skill/*.lang
# checks to ok with exit 0 (`langc --kit check` when it is a line of
# examples/skill/kit.txt) and `langc fmt --check PROG` accepts it with no
# output and exit 0. build/skilltool compares the program block of each example
# of skills/pontoon-lang/SKILL.md with its file and runs each row: the output
# equals the text block and the exit code equals the sentence. build/skilltool
# exits 1 for the 4 fixtures in test/skill/ (G1 and G2, N = 2). They cover a
# wrong exit sentence, a changed output, a bad command and missing file,
# and malformed output and program fences. SKILL.md with N = 4 also fails.
checked=0
for prog in examples/skill/*.lang; do
  chk_status=0
  out=$(build/langc $(kit examples/skill/kit.txt "${prog#examples/skill/}") check "$prog" 2>&1) || chk_status=$?
  status=0
  build/langc fmt --check "$prog" >"$tmp/skill.fmt" 2>&1 || status=$?
  if [ "$chk_status" -eq 0 ] && [ "$out" = "ok" ] && [ "$status" -eq 0 ] && [ ! -s "$tmp/skill.fmt" ]; then
    checked=$((checked + 1))
  else
    echo "FAIL skill check $prog: check exit $chk_status ($out); fmt --check exit $status"
    fail=$((fail + 1))
  fi
done
echo "skill checks: $checked of 5"
[ "$checked" -eq 5 ] || { echo "FAIL skill checks: want 5, got $checked"; fail=$((fail + 1)); }
status=0
build/skilltool >"$tmp/skill.tool" 2>&1 || status=$?
cat "$tmp/skill.tool"
if [ "$status" -ne 0 ] || ! rg -q -x -F 'skill quotes: 5 of 5' "$tmp/skill.tool" || ! rg -q -x -F 'skill outputs: 23 of 23' "$tmp/skill.tool"; then
  echo "FAIL skill: build/skilltool exit $status"
  fail=$((fail + 1))
fi
# skill_negative NAME LINE [LINE2]: build/skilltool test/skill/NAME.md 2 exits
# 1 and writes each given line as a full line.
skill_negative() {
  status=0
  build/skilltool "test/skill/$1.md" 2 >"$tmp/skill.out" 2>&1 || status=$?
  if [ "$status" -eq 1 ] && rg -q -x -F -- "$2" "$tmp/skill.out" &&
    { [ "$#" -lt 3 ] || rg -q -x -F -- "$3" "$tmp/skill.out"; }; then
    neg=$((neg + 1))
  else
    echo "FAIL skill negative $1: exit $status"
    fail=$((fail + 1))
  fi
}
neg=0
skill_negative bad-exit "FAIL: skill: G2: \`build/langc check examples/skill/g2-pool.lang\` exits 0, the sentence gives '1.'"
skill_negative changed-output "FAIL: skill: G2: the output of \`build/langc check examples/skill/g2-pool.lang\` is not the text block"
skill_negative bad-command "FAIL: skill: G1: the row at line 66 has no command, text block or exit sentence" "FAIL: skill: G2: the program block is not examples/skill/missing.lang"
skill_negative bad-fence "FAIL: skill: G1: the row at line 10 has no command, text block or exit sentence" "FAIL: skill: G2: the program block is not test/check/read-amount.lang"
status=0
build/skilltool skills/pontoon-lang/SKILL.md 4 >"$tmp/skill.out" 2>&1 || status=$?
if [ "$status" -eq 1 ] && rg -q -x -F 'FAIL: skill: skills/pontoon-lang/SKILL.md has 5 examples, not 4' "$tmp/skill.out"; then
  neg=$((neg + 1))
else
  echo "FAIL skill negative count: exit $status"
  fail=$((fail + 1))
fi
echo "skill negatives: $neg of 5"
# skill rows: end
# serve pay rows: begin
# The x402 wire rows (S17a1, Q-S17-3 (a), Q-S17-4 (a), Q-S17-9 (a)).
status=0
build/servetool --unit >"$tmp/serve.unit" 2>&1 || status=$?
cat "$tmp/serve.unit"
if [ "$status" -ne 0 ] || ! rg -q -x -F 'serve unit: 10 of 10' "$tmp/serve.unit"; then
  echo "FAIL serve unit: build/servetool --unit exit $status"
  fail=$((fail + 1))
fi
# The facilitator client rows (S17a2, Q-S17-3 (a)): build/servetool starts
# build/x402stub on a loopback port and calls /verify and /settle with libcurl.
# The 10 checks include HTTP 500, a 302 redirect, a reply of 65537 bytes, a
# nonce replay and a /settle reply for a different network.
status=0
build/servetool --stub build/x402stub >"$tmp/serve.stub" 2>&1 || status=$?
cat "$tmp/serve.stub"
if [ "$status" -ne 0 ] || ! rg -q -x -F 'serve stub: 10 of 10' "$tmp/serve.stub"; then
  echo "FAIL serve stub: build/servetool --stub exit $status"
  fail=$((fail + 1))
fi
# The governed price rows (S17a2, Q-S17-4 (a), Q-S17-10): the price list is
# governance.next.prices of `pontoond replay --json` on the frozen t1.wasm.
# The 6 checks use the 4 logs of test/serve.
status=0
build/servetool --prices build/pontoond "$tmp/t1r.wasm" test/serve >"$tmp/serve.prices" 2>&1 || status=$?
cat "$tmp/serve.prices"
if [ "$status" -ne 0 ] || ! rg -q -x -F 'serve prices: 6 of 6' "$tmp/serve.prices"; then
  echo "FAIL serve prices: build/servetool --prices exit $status"
  fail=$((fail + 1))
fi
# The server rows (S17b2, Q-S17-1 (a), Q-S17-11 (a) to Q-S17-15 (a)):
# build/servetool starts build/langc-serve and build/x402stub on loopback
# ports and sends the requests as an HTTP client. The 6 count rows are the
# startup refusals, the routes, the HTTP/1.1 subset, the x402 flow, the /mcp
# route and the count log.
status=0
build/servetool --integration build/langc-serve build/langc build/pontoond build/x402stub "$tmp/t1r.wasm" test/serve domain/domain.lang "$tmp/serve-count.tsv" >"$tmp/serve.int" 2>&1 || status=$?
cat "$tmp/serve.int"
if [ "$status" -ne 0 ]; then
  echo "FAIL serve integration: build/servetool --integration exit $status"
  fail=$((fail + 1))
fi
# serve_row LINE: the --integration output has LINE as a full line.
serve_row() {
  if ! rg -q -x -F -- "$1" "$tmp/serve.int"; then
    echo "FAIL serve integration: no row '$1'"
    fail=$((fail + 1))
  fi
}
serve_row 'serve startup: 7 of 7'
serve_row 'serve routes: 13 of 13'
serve_row 'serve http: 9 of 9'
serve_row 'serve x402: 12 of 12'
serve_row 'serve mcp: 6 of 6'
serve_row 'serve count log: 2 of 2'
# serve_negative KIND LINE: build/servetool --negative KIND exits 1 and
# writes LINE as a full line. The output stays in a file, because it has a
# FAIL row when the control is good.
serve_negative() {
  status=0
  build/servetool --negative "$1" >"$tmp/serve.neg" 2>&1 || status=$?
  if [ "$status" -eq 1 ] && rg -q -x -F -- "$2" "$tmp/serve.neg"; then
    neg=$((neg + 1))
  else
    echo "FAIL serve negative $1: exit $status"
    fail=$((fail + 1))
  fi
}
neg=0
serve_negative bad-402 'FAIL: serve negative bad-402: PAYMENT-REQUIRED mismatch detected'
serve_negative bad-replay 'FAIL: serve negative bad-replay: replay accepted instead of 402'
serve_negative bad-path 'FAIL: serve negative bad-path: host path regression detected'
echo "serve negatives: $neg of 3"
# serve pay rows: end

# S19: the public test-network row (Q-S19-1 to Q-S19-4 (a), Q-S19-2 (c),
# docs/SERVE.md). The gate stays offline: build/servetool --testnet-selftest
# runs the 4 checks with the loopback facilitator build/x402stub. The live row
# is `make check-testnet`. With no input the live mode must exit 1 and write no
# count log.
status=0
build/servetool --testnet-selftest build/langc-serve build/langc build/pontoond build/x402stub "$tmp/t1r.wasm" test/serve "$tmp/testnet-count.tsv" >"$tmp/testnet-self.out" 2>&1 || status=$?
cat "$tmp/testnet-self.out"
if [ "$status" -ne 0 ]; then
  echo "FAIL serve testnet selftest: exit $status"
  fail=$((fail + 1))
fi
for row in \
  "serve testnet selftest: 4 of 4" \
  "serve testnet stub stats: 1 of 1" \
  "serve testnet count log: 1 of 1" \
  "serve testnet stop rule: 1 of 1" \
  "serve testnet guards: 37 of 37" \
  "serve testnet redaction: 1 of 1"; do
  if ! rg -q -x -F -- "$row" "$tmp/testnet-self.out"; then
    echo "FAIL serve testnet row: no line '$row'"
    fail=$((fail + 1))
  fi
done
if rg -q -F -- "0x" "$tmp/testnet-self.out"; then
  echo "FAIL serve testnet redaction: 0x in the output"
  fail=$((fail + 1))
fi
status=0
(unset PONTOON_PAY_TO PONTOON_FACILITATOR_URL PONTOON_TESTNET_PAYMENT
  build/servetool --testnet build/langc-serve build/langc build/pontoond "$tmp/t1r.wasm" test/serve/prices-genesis.log "$tmp/testnet-live.tsv") >"$tmp/testnet-absent.out" 2>&1 || status=$?
if [ "$status" -eq 1 ] && rg -q -x -F -- "FAIL: serve testnet: PONTOON_PAY_TO is necessary" "$tmp/testnet-absent.out" \
  && rg -q -x -F -- "serve testnet: 0 of 4" "$tmp/testnet-absent.out" && [ ! -e "$tmp/testnet-live.tsv" ]; then
  echo "serve testnet absent input: 1 of 1"
else
  echo "FAIL serve testnet absent input: exit $status"
  fail=$((fail + 1))
fi
tneg=0
for kind in testnet-mainnet testnet-overcap testnet-replay testnet-leak; do
  status=0
  build/servetool --negative "$kind" >"$tmp/testnet.neg" 2>&1 || status=$?
  if [ "$status" -eq 1 ] && rg -q -F -- "FAIL: serve negative $kind: " "$tmp/testnet.neg"; then
    tneg=$((tneg + 1))
  else
    echo "FAIL serve negative $kind: exit $status"
    fail=$((fail + 1))
  fi
done
echo "serve testnet negatives: $tneg of 4"
# serve testnet rows: end

# S18b: the metadata files and the offline verifier (Q-S18-1 to Q-S18-6 (a),
# Q-S18b-s3-1 (a): server.json, openapi.yaml, llms.txt, funding.json,
# .github/FUNDING.yml). build/metatool runs its 6 unit checks, then verifies
# all 5 files and prints 4 result rows. Each of the 5 negative controls must
# give exit 1 with its FAIL line on stderr and empty stdout.
status=0
build/metatool --unit >"$tmp/meta-unit.out" 2>"$tmp/meta-unit.err" || status=$?
cat "$tmp/meta-unit.out" "$tmp/meta-unit.err"
printf '%s\n' "meta unit: 6 passed" >"$tmp/meta-unit.want"
if [ "$status" -ne 0 ] || [ -s "$tmp/meta-unit.err" ] || ! cmp -s "$tmp/meta-unit.out" "$tmp/meta-unit.want"; then
  echo "FAIL meta unit: exit $status"
  fail=$((fail + 1))
fi
status=0
build/metatool --check >"$tmp/meta-check.out" 2>"$tmp/meta-check.err" || status=$?
cat "$tmp/meta-check.out" "$tmp/meta-check.err"
printf '%s\n' "meta server: 1 of 1" "meta openapi: 13 of 13" "meta llms: 1 of 1" \
  "meta funding: 1 of 1" >"$tmp/meta-check.want"
if [ "$status" -ne 0 ] || [ -s "$tmp/meta-check.err" ] || ! cmp -s "$tmp/meta-check.out" "$tmp/meta-check.want"; then
  echo "FAIL meta check: exit $status"
  fail=$((fail + 1))
fi
meta_neg=0
for kind in bad-server bad-openapi-price bad-llms-link bad-funding-channel bad-oi5-address; do
  status=0
  build/metatool --negative "$kind" >"$tmp/meta-neg.out" 2>"$tmp/meta-neg.err" || status=$?
  if [ "$status" -eq 1 ] && [ ! -s "$tmp/meta-neg.out" ] && rg -q -F -- "FAIL: meta negative $kind: " "$tmp/meta-neg.err"; then
    meta_neg=$((meta_neg + 1))
  else
    echo "FAIL meta negative $kind: exit $status"
    fail=$((fail + 1))
  fi
done
echo "meta negatives: $meta_neg of 5"

# The R2 minimality and role-map table (S21, updated S23 under Q-S23-1 (a);
# Q-S0-3 (a), Q-S21-1 (a) to Q-S21-5 (a)): build/mintool checks all 32 base
# names in Table A (0 waived, OI-41 closed) and all 13 design section 2 roles
# in Table B.
status=0
build/mintool --check docs/R2-MINIMALITY.md >"$tmp/min-check.out" 2>"$tmp/min-check.err" || status=$?
cat "$tmp/min-check.out" "$tmp/min-check.err"
printf '%s\n' "r2 minimality: 32 of 32 (0 waived); roles: 13 of 13" >"$tmp/min-check.want"
if [ "$status" -ne 0 ] || [ -s "$tmp/min-check.err" ] || ! cmp -s "$tmp/min-check.out" "$tmp/min-check.want"; then
  echo "FAIL r2 minimality: exit $status"
  fail=$((fail + 1))
fi

status=0
build/langc 2>/dev/null || status=$?
[ "$status" -eq 2 ] || { echo "FAIL usage: want exit 2, got $status"; fail=$((fail + 1)); }
status=0
build/langc --kit 2>/dev/null || status=$?
[ "$status" -eq 2 ] || { echo "FAIL usage --kit: want exit 2, got $status"; fail=$((fail + 1)); }
status=0
build/langc check "$tmp/missing.lang" 2>/dev/null || status=$?
[ "$status" -eq 2 ] || { echo "FAIL missing file: want exit 2, got $status"; fail=$((fail + 1)); }
rm -rf "$tmp"

if rg -n '\x{2013}|\x{2014}' . >/dev/null; then
  echo "FAIL: an em-dash or en-dash is in the kit"
  fail=$((fail + 1))
fi
echo "gate: $fail failures"
[ "$fail" -eq 0 ]
