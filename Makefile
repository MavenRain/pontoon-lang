# Builds the pontoon-lang kernel on the tcc-wasm host with TinyCC. S2 ports
# the kernel of ratify-lang a2322ef (from permit-lang 3d47120 and 18deea2).
# See README.md.
TCC ?= tcc
CC ?= cc
CFLAGS = -std=c99 -Wall -Werror -Isrc
CLANG_FLAGS = -std=c99 -Wall -Wextra -Wswitch-enum -Werror -fsyntax-only -Isrc
FRONT = src/front/base.c src/front/lexer.c src/front/parser.c src/front/front.c src/front/eval.c src/front/check.c src/front/lower.c src/front/json.c src/front/codes.c src/front/fmt.c src/front/t2.c src/front/t3.c src/front/t4.c src/front/plantab.c
TARGET = src/wasm.c
SRC = src/main.c src/mcp.c src/jsonin.c $(FRONT) $(TARGET)
FRONT_TOOL = test/fronttool.c $(filter-out src/front/front.c src/front/lower.c,$(FRONT))
PATH_TOOL = test/pathtool.c $(filter-out src/front/front.c src/front/lower.c,$(FRONT))
NOTRAP_TOOL = test/notraptool.c
# The crypto layer (S8b, S14, S14b2): C oracles of test/cryptotool.c, test/t3tool.c and test/sealworker.c.
# langc, t4tool, wrktool and pontoond do not link it; only build/cryptotool, build/t3tool and build/sealworker do.
CRYPTO = src/crypto/u256.c src/crypto/bn254.c src/crypto/keccak.c src/crypto/poseidon.c
CRYPTO_TOOL = test/cryptotool.c $(CRYPTO)
# The x402 pay part of `langc serve` (S17a1 wire; S17a2 facilitator client and governed prices).
# build/servetool links it with libcurl. build/x402stub does not: the stub is a second
# implementation of the wire and has no libcurl input.
SERVE = src/serve/b64.c src/serve/x402.c src/serve/prices.c
SERVE_TOOL = test/servetool.c $(SERVE) src/serve/http.c src/serve/child.c src/jsonin.c src/front/base.c
# build/langc-serve (S17b1) is the HTTP server of `langc serve`: the pay part, the HTTP layer,
# the child runner, and src/mcp.c with the front-end units that it needs. It has no src/main.c,
# crypto, seal worker or pontoond input (test/review.sh g1 and g2).
SERVE_MCP_CLOSURE = src/mcp.c src/jsonin.c src/front/base.c src/front/json.c src/front/codes.c src/front/check.c src/front/eval.c src/front/lexer.c src/front/parser.c
SERVE_BIN = src/serve/serve.c src/serve/http.c src/serve/child.c $(SERVE) $(SERVE_MCP_CLOSURE)
X402_STUB = test/x402stub.c src/jsonin.c src/front/base.c
META_TOOL = test/metatool.c $(SERVE) src/jsonin.c src/front/base.c
T3_TOOL = test/t3tool.c src/front/t3.c src/front/base.c src/crypto/tfhe.c src/crypto/bn254.c src/crypto/u256.c src/crypto/keccak.c
SEAL_WORKER = test/sealworker.c src/front/t3.c src/front/base.c src/crypto/tfhe.c $(CRYPTO)
T4_TOOL = test/t4tool.c
WRK_TOOL = test/wrktool.c
MEMBER_RUN = test/memberrun.c
MCP_TOOL = test/mcptool.c
SKILL_TOOL = test/skilltool.c
TOK_TOOL = test/tokcount.c
MIN_TOOL = test/mintool.c src/front/plantab.c
PONTOOND_LIB = src/pontoond/wasm_interp.c src/pontoond/replay.c
PONTOOND = src/pontoond/main.c src/pontoond/member.c $(PONTOOND_LIB)
PONTOOND_TEST = test/pontoond/host.c $(PONTOOND_LIB)
HEADERS = $(wildcard src/*.h src/front/*.h src/crypto/*.h src/pontoond/*.h src/serve/*.h)

.PHONY: build check check-clang check-testnet check-baseline tokens demo clean

build: build/langc build/fronttool build/pathtool build/notraptool build/cryptotool build/t3tool build/sealworker build/t4tool build/wrktool build/memberrun build/mcptool build/skilltool build/tokcount build/mintool build/pontoond build/pontoond-test build/x402stub build/servetool build/langc-serve build/metatool

build/domain.c: domain/domain.lang gen/embed.c
	mkdir -p build
	$(TCC) -run gen/embed.c domain/domain.lang build/domain.c

build/langc: $(SRC) $(HEADERS) build/domain.c
	$(TCC) $(CFLAGS) -o build/langc $(SRC) build/domain.c

build/fronttool: $(FRONT_TOOL) $(HEADERS)
	mkdir -p build
	$(TCC) $(CFLAGS) -o build/fronttool $(FRONT_TOOL)

build/pathtool: $(PATH_TOOL) $(HEADERS)
	mkdir -p build
	$(TCC) $(CFLAGS) -o build/pathtool $(PATH_TOOL)

build/notraptool: $(NOTRAP_TOOL) $(HEADERS)
	mkdir -p build
	$(TCC) $(CFLAGS) -o build/notraptool $(NOTRAP_TOOL)

build/cryptotool: $(CRYPTO_TOOL) $(HEADERS)
	mkdir -p build
	$(TCC) $(CFLAGS) -o build/cryptotool $(CRYPTO_TOOL)

build/servetool: $(SERVE_TOOL) $(HEADERS)
	mkdir -p build
	$(TCC) $(CFLAGS) -o build/servetool $(SERVE_TOOL) -lcurl

build/langc-serve: $(SERVE_BIN) $(HEADERS)
	mkdir -p build
	$(TCC) $(CFLAGS) -o build/langc-serve $(SERVE_BIN) -lcurl

build/x402stub: $(X402_STUB) $(HEADERS)
	mkdir -p build
	$(TCC) $(CFLAGS) -o build/x402stub $(X402_STUB)

build/metatool: $(META_TOOL) $(HEADERS)
	mkdir -p build
	$(TCC) $(CFLAGS) -o build/metatool $(META_TOOL) -lcurl

build/t3tool: $(T3_TOOL) $(HEADERS)
	mkdir -p build
	$(TCC) $(CFLAGS) -o build/t3tool $(T3_TOOL) -lm

build/sealworker: $(SEAL_WORKER) $(HEADERS)
	mkdir -p build
	$(TCC) $(CFLAGS) -o build/sealworker $(SEAL_WORKER) -lm

build/t4tool: $(T4_TOOL) $(HEADERS)
	mkdir -p build
	$(TCC) $(CFLAGS) -o build/t4tool $(T4_TOOL)

build/wrktool: $(WRK_TOOL) $(HEADERS)
	mkdir -p build
	$(TCC) $(CFLAGS) -o build/wrktool $(WRK_TOOL)

build/memberrun: $(MEMBER_RUN) $(HEADERS)
	mkdir -p build
	$(TCC) $(CFLAGS) -o build/memberrun $(MEMBER_RUN)

build/mcptool: $(MCP_TOOL) src/mcp.h
	mkdir -p build
	$(TCC) $(CFLAGS) -o build/mcptool $(MCP_TOOL)

build/skilltool: $(SKILL_TOOL)
	mkdir -p build
	$(TCC) $(CFLAGS) -o build/skilltool $(SKILL_TOOL)

build/tokcount: $(TOK_TOOL)
	mkdir -p build
	$(TCC) $(CFLAGS) -o build/tokcount $(TOK_TOOL)

build/mintool: $(MIN_TOOL) src/front/plantab.h
	mkdir -p build
	$(TCC) $(CFLAGS) -o build/mintool $(MIN_TOOL)

build/pontoond: $(PONTOOND) $(HEADERS)
	mkdir -p build
	$(TCC) $(CFLAGS) -o build/pontoond $(PONTOOND)

build/pontoond-test: $(PONTOOND_TEST) $(HEADERS)
	mkdir -p build
	$(TCC) $(CFLAGS) -o build/pontoond-test $(PONTOOND_TEST)

check-clang: build/domain.c
	$(CC) $(CLANG_FLAGS) $(SRC) build/domain.c
	$(CC) $(CLANG_FLAGS) $(FRONT_TOOL)
	$(CC) $(CLANG_FLAGS) $(PATH_TOOL)
	$(CC) $(CLANG_FLAGS) $(NOTRAP_TOOL)
	$(CC) $(CLANG_FLAGS) $(CRYPTO_TOOL)
	$(CC) $(CLANG_FLAGS) $(SERVE_TOOL)
	$(CC) $(CLANG_FLAGS) $(SERVE_BIN)
	$(CC) $(CLANG_FLAGS) $(X402_STUB)
	$(CC) $(CLANG_FLAGS) $(META_TOOL)
	$(CC) $(CLANG_FLAGS) $(T3_TOOL)
	$(CC) $(CLANG_FLAGS) $(SEAL_WORKER)
	$(CC) $(CLANG_FLAGS) $(T4_TOOL)
	$(CC) $(CLANG_FLAGS) $(WRK_TOOL)
	$(CC) $(CLANG_FLAGS) $(MEMBER_RUN)
	$(CC) $(CLANG_FLAGS) $(MCP_TOOL)
	$(CC) $(CLANG_FLAGS) $(SKILL_TOOL)
	$(CC) $(CLANG_FLAGS) $(TOK_TOOL)
	$(CC) $(CLANG_FLAGS) $(MIN_TOOL)
	$(CC) $(CLANG_FLAGS) $(PONTOOND)
	$(CC) $(CLANG_FLAGS) test/pontoond/host.c

check: build/langc build/fronttool build/pathtool build/notraptool build/cryptotool build/t3tool build/sealworker build/t4tool build/wrktool build/memberrun build/mcptool build/skilltool build/tokcount build/mintool build/pontoond build/pontoond-test build/x402stub build/servetool build/langc-serve build/metatool check-clang
	build/pontoond-test
	build/mcptool --transport
	sh test/gate.sh
	sh test/review.sh
	build/fronttool
	build/pathtool
	build/t3tool
	build/metatool --unit
	build/metatool --check
	build/mintool --unit
	build/tokcount --check docs/TOKEN-BASELINE.md
	build/tokcount --estimate > build/tokens-estimate.md
	awk '/^<!-- tokcount end -->/ {p = 0} p; /^<!-- tokcount begin -->/ {p = 1}' docs/TOKEN-BASELINE.md | cmp -s - build/tokens-estimate.md && echo "token estimate: passed" || { echo "FAIL tokens: the estimate block of docs/TOKEN-BASELINE.md is not the build/tokcount --estimate output"; exit 1; }

build/t1-testnet.wasm: build/langc domain/t1.lang
	build/langc --kit build domain/t1.lang -o build/t1-testnet.wasm

# The public base-sepolia row (S19, Q-S19-1 (a), Q-S19-2 (c)). It needs the
# network and 3 USER inputs (docs/SERVE.md). It is not a part of `make check`.
check-testnet: build/langc build/langc-serve build/pontoond build/servetool build/t1-testnet.wasm
	build/servetool --testnet build/langc-serve build/langc build/pontoond build/t1-testnet.wasm test/serve/prices-genesis.log build/testnet-count.tsv

# S20 (Q-S0-39 (a), Q-S20-0 to Q-S20-4 (a)): equal-output check and API count
# route for docs/TOKEN-BASELINE.md. Neither target is part of `make check`
# (Q-S20-3 (a)); `make check` runs the offline hash check and estimate compare.
# A `make tokens` run that replaces the estimate block must also remove the 2
# estimate-compare lines in `check`.
TOKEN_API = https://api.anthropic.com/v1
TOKEN_VERSION ?= 2023-06-01
TOKEN_HEADERS = -H "x-api-key: $$ANTHROPIC_API_KEY" -H "anthropic-version: $(TOKEN_VERSION)"
TOKEN_PROGRAMS = pool liq
TOKEN_EXPECT = test/eval/expect.txt
TOKEN_FILES = $(foreach g,$(TOKEN_PROGRAMS),test/eval/$(g).lang test/baseline/$(g).py test/baseline/rust/src/bin/$(g).rs)
RUST_BUILD ?= cargo build -j 2

check-baseline: build/langc
	@command -v python3 >/dev/null 2>&1 || { echo "FAIL tokens: python3 is not found"; exit 1; }
	@command -v cargo >/dev/null 2>&1 || { echo "FAIL tokens: cargo is not found"; exit 1; }
	rm -rf build/tokens
	mkdir -p build/tokens
	{ date -u +%Y-%m-%dT%H:%M:%SZ; python3 --version; rustc --version; cargo --version; } > build/tokens/versions.txt
	cd test/baseline/rust && $(RUST_BUILD)
	for g in $(TOKEN_PROGRAMS); do : > build/tokens/$$g.want; awk -v p="test/eval/$$g" '$$1 == p { sub(/^[^ ]+ /, ""); sub(/ =>.*$$/, ""); print }' $(TOKEN_EXPECT) > build/tokens/$$g.rows && test -s build/tokens/$$g.rows || { echo "FAIL tokens: no rows for $$g in $(TOKEN_EXPECT)"; exit 1; }; while IFS= read -r args; do build/langc --kit eval test/eval/$$g.lang $$args >> build/tokens/$$g.want || exit 1; done < build/tokens/$$g.rows || exit 1; done
	for g in $(TOKEN_PROGRAMS); do python3 -I test/baseline/$$g.py > build/tokens/$$g.py.out && cmp -s build/tokens/$$g.want build/tokens/$$g.py.out || { echo "FAIL tokens: test/baseline/$$g.py failed or its output is not the langc eval output"; exit 1; }; test/baseline/rust/target/debug/$$g > build/tokens/$$g.rs.out && cmp -s build/tokens/$$g.want build/tokens/$$g.rs.out || { echo "FAIL tokens: the Rust bin $$g failed or its output is not the langc eval output"; exit 1; }; done
	@echo "token outputs: 4 of 4"

tokens: build/langc build/tokcount
	@test -n "$$ANTHROPIC_API_KEY" || { echo "FAIL tokens: ANTHROPIC_API_KEY is not set"; exit 1; }
	@command -v curl >/dev/null 2>&1 || { echo "FAIL tokens: curl is not found"; exit 1; }
	$(MAKE) check-baseline
	curl -sS --fail-with-body $(TOKEN_HEADERS) "$(TOKEN_API)/models?limit=1000" -o build/tokens/models.json
	build/tokcount --model build/tokens/models.json > build/tokens/model.txt
	model=$$(cut -d ' ' -f 1 build/tokens/model.txt); for f in frame $(TOKEN_FILES); do n=$${f##*/}; src=$$f; test $$f = frame && src=; build/tokcount --request "$$model" $$src > build/tokens/$$n.req.json || exit 1; curl -sS --fail-with-body $(TOKEN_HEADERS) -H "content-type: application/json" --data-binary @build/tokens/$$n.req.json "$(TOKEN_API)/messages/count_tokens" -o build/tokens/$$n.json || exit 1; done
	build/tokcount --table build/tokens > build/tokens/table.md
	cat build/tokens/model.txt build/tokens/versions.txt build/tokens/table.md

# S21 (Q-S21-6 (a)): offline demo replay of docs/PLAN.md section 8.5.
# Not a part of `make check`; checked by `test/review.sh`.
demo: build/langc build/pontoond domain/t1.lang test/pontoond/demo.log
	mkdir -p build/demo
	build/langc --kit build domain/t1.lang -o build/demo/t1.wasm
	build/pontoond replay build/demo/t1.wasm test/pontoond/demo.log
	build/pontoond replay --json build/demo/t1.wasm test/pontoond/demo.log

clean:
	rm -rf build
