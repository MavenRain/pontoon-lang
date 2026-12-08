# MCP server

This file specifies the Model Context Protocol (MCP) server of `langc`
(S16a, rulings Q-S16-1 (a) to Q-S16-6 (a) in `docs/PLAN.md`).

## langc mcp

`langc mcp` is a local MCP server on stdin and stdout over JSON-RPC 2.0.
It exposes 11 tools backed by the `langc` CLI verbs. The server lives in
`src/mcp.c` and uses the strict JSON reader in `src/jsonin.c`. It calls no
function of `src/main.c`: `src/main.c` supplies the verbs through the
`McpRunTool` callback (`src/mcp.h`).

### Usage

```sh
build/langc mcp
build/langc --kit mcp
```

- Guest mode (`build/langc mcp`): every program tool runs in guest mode.
- Kit mode (`build/langc --kit mcp`): every program tool runs in kit mode,
  as `langc --kit VERB`.
- `mcp` takes no extra CLI arguments; any extra argument exits 2 on stderr.
- At EOF on stdin, the server exits 0, also after error replies. It exits 2
  when stdin cannot be read, stdout cannot be written, or the 1 MiB line
  buffer cannot be allocated.

### Framing and lifecycle

- Transport: stdio JSON-RPC 2.0, one message on each line of stdin and one
  reply on each line of stdout. A `\r` before `\n` is stripped. A final
  line without `\n` is accepted. An empty line gets no reply.
- Protocol revision: `initialize` always returns `"protocolVersion":"2025-11-25"`
  (`MCP_PROTOCOL_VERSION` in `src/mcp.h`), `"capabilities":{"tools":{}}`,
  and `"serverInfo":{"name":"pontoon-lang","version":"S16a"}`.
- `initialize` requires a string `protocolVersion` in `params`, else it
  returns `-32602`. The server does not compare that string with
  `2025-11-25` (Q-S16-1 (a)). MCP `2026-07-28` is open item OI-38 in
  `docs/PLAN.md` section 13.
- A notification (a valid JSON-RPC request without an `id`) gets no reply,
  also when its method is unknown.
- The server does not require `initialize` before another method.

| Method | Result |
|---|---|
| `initialize` | protocol revision `2025-11-25`, `tools` capability, `serverInfo` |
| `ping` | `{}` |
| `tools/list` | the 11 tools with `name`, `description` and `inputSchema` |
| `tools/call` | tool result object (`content` and `isError`) |

Any other method returns `-32601 Method not found`.

### Tools

The 11 tools appear in `tools/list` in the order below (Q-S16-2 (a)). Eight
tools take a program input: give `path` (string) or inline `source`
(string), not both and not neither (Q-S16-3 (a)). Inline `source` uses the
virtual file name `<source>` in diagnostics and JSON output, and obeys the
1 MiB source limit (`SOURCE_MAX_BYTES`).

| Tool | Arguments (`inputSchema`) | CLI verb |
|---|---|---|
| `check` | `path` xor `source` | `langc check --json` |
| `fmt` | `path` xor `source` | `langc fmt` |
| `explain` | `code` (string, required) | `langc explain CODE` |
| `list-base` | none | `langc base` |
| `show-law` | `law` (string, required) | `langc law ID` |
| `eval` | `path` xor `source`, `name` (string, required), `args` (optional array of strings) | `langc eval` |
| `report` | `path` xor `source` | `langc report` |
| `build` | `path` xor `source`, `target` (required: `main`, `runtime`), `out` (string, required) | `langc build` |
| `t2` | `path` xor `source`, `name` (required: `swap`, `attest`, `quote`, `relref`, `elig`, `share`), `out_dir` (optional string, `minLength: 1`) | `langc t2` |
| `t3` | `path` xor `source`, `name` (required: `swap`, `swap-floor`, `swap-seal`, `swap-floor-seal`, `mask`), `depth_bound` (optional integer `1..4294967295`), `out_dir` (optional string, `minLength: 1`) | `langc t3` |
| `t4` | `path` xor `source`, `name` (required: `quote`, `quote-leg`, `tally`), `out_dir` (optional string, `minLength: 1`) | `langc t4` |

Notes on specific tools:

- `explain` prints `CODE: HINT (docs/host/README.md, SECTION)` and appends
  `; kernel K` for the 7 mapped kernel codes (`src/front/codes.c`, 71 rows).
- `list-base` prints the 27 base types of `design/DESIGN.md` section 3, one
  on each line (`src/front/plantab.c`).
- `show-law` prints `ID [BUCKET]: STATEMENT (SOURCE)` for each of the 26
  laws of `design/DESIGN.md` section 6 (buckets 16 DISCHARGED, 5 ASSUMED,
  2 AT_TARGET, 3 EXTERNAL; `src/front/plantab.c`).
- `build` writes the Wasm module to `out`: `main` runs `-o OUT` and
  `runtime` runs `-o OUT --runtime` (same bytes on this target).
- `t2`, `t3` and `t4` return the exported circuit text on stdout when
  `out_dir` is omitted. With `out_dir`, they write the pair of files into
  that directory (`main.nr` + `Nargo.toml`, `NAME.t3` + `NAME.json`, or
  `NAME.bristol` + `NAME.json`).
- `out_dir` must be a directory that exists. The server does not create it
  (CLI parity: an IO diagnostic on stderr and `"isError":true`).

### Reply shapes

Every reply is one JSON line on stdout.

Success (`isError` false):

```json
{"jsonrpc":"2.0","id":1,"result":{"content":[{"type":"text","text":"..."}],"isError":false}}
```

Tool failure (CLI verb exit status != 0; refusal, unknown code or law, or
IO error): the first item holds stdout, and when stderr is not empty a
second item holds the stderr diagnostic, with `"isError":true`:

```json
{"jsonrpc":"2.0","id":3,"result":{"content":[{"type":"text","text":""},{"type":"text","text":"langc: EXPLAIN: -: 'NOPE' is not a code of src/front/codes.c\n"}],"isError":true}}
```

Protocol error:

```json
{"jsonrpc":"2.0","id":null,"error":{"code":-32700,"message":"Parse error"}}
```

A refused program, an unknown code in `explain`, or an unknown law in
`show-law` returns a tool result with `"isError":true`, not a JSON-RPC
error.

### Error codes

| Code | Message | Causes |
|---|---|---|
| `-32700` | `Parse error` | Malformed JSON, duplicate object key, lone surrogate or invalid UTF-8, nesting depth 65 (above 64), or line longer than 1 MiB. `id` is `null`. |
| `-32600` | `Invalid Request` | Batch array or non-object value, wrong or absent `jsonrpc` `"2.0"`, absent or non-string `method`, float/exponent/null/bool/object/array `id`, or `params` as a string, number, boolean or null. Echoes `id` if valid, else `null`. |
| `-32601` | `Method not found` | Method other than `initialize`, `ping`, `tools/list`, `tools/call`. |
| `-32602` | `Invalid params` | `initialize` without string `protocolVersion`; `params` as an array on `initialize` or `tools/call`; absent `params`; non-string tool `name`; non-object `arguments`; unknown tool; unknown key; wrong type; embedded NUL byte in a string or `source`; absent required key; `name` outside the enum; `path` with `source` or neither on a program tool; `depth_bound` `0` or outside `1..4294967295`; empty `out_dir`. |
| `-32603` | `Internal error` | A request line that fills the 16 MiB request arena (`id` is `null`), or a failure of `open_memstream` / `fclose` during tool capture. |

### Limits and isolation

- `MCP_LINE_MAX_BYTES` (`src/mcp.h:14`): 1 MiB (`1048576` bytes), excluding
  the LF or CRLF delimiter. A longer line returns `-32700` with `id` `null`; the server
  discards the rest of that line and continues reading.
- `MCP_ARENA_LIMIT_BYTES` (`src/mcp.c:19`): 16 MiB (`16777216` bytes) for
  one request line (parsed JSON values and `eval` argument pointers). Each
  verb call allocates its own fresh compiler arena (`ARENA_LIMIT_BYTES`,
  2 GiB) in `src/main.c` and releases it before returning.
- `JSON_DEPTH_MAX` (`src/jsonin.h:13`): 64 nested arrays and objects. Depth
  64 passes; depth 65 returns `-32700`.
- Stateless: the server keeps no state across lines and exposes tools only
  (no `resources`, `prompts`, cancellation, or progress notifications).
- Isolation (`test/review.sh`): `build/langc` has zero network, curl, or
  `pontoond` link inputs and symbols; `build/pontoond` has zero MCP or
  `jsonin` inputs and symbols; `src/mcp.c` calls no function of
  `src/main.c`; `src/mcp.c` and `src/main.c` have zero `default:` arms.

### Design decisions

1. No top-level `oneOf` in `inputSchema`: some MCP clients reject top-level
   `oneOf`. Each program tool states `Give path or source, not the two.` in
   its description, enforces `path` xor `source` in the server (`-32602`),
   and sets `"additionalProperties":false`.
2. Table-driven arguments (`MCP_KEYS`, `MCP_TOOL_ROWS` with `accepts`,
   `needs`, and `names`): an unaccepted key, wrong type, absent required
   key, or `name` outside the enum returns `-32602`. Object keys match by
   `key_len` (safe if a key contains a NUL byte). A `source` containing a
   NUL byte returns `-32602`.
3. Arena overflow returns `-32603 Internal error`, not `-32700`: a line
   that fits within 1 MiB but exhausts the 16 MiB request arena (such as
   300,000 empty arrays inside one array) is an internal capacity error,
   not a syntax fault in the text.
4. `params` as an array passes the JSON-RPC request check (JSON-RPC 2.0
   by-position form, permit-lang parity); `initialize` and `tools/call`
   then reject it with `-32602`. `params` as a string or number returns
   `-32600`.
5. `src/mcp.c` keeps its own `T2_NAMES` (6), `T3_NAMES` (5), and `T4_NAMES`
   (3) tables matching the `tools/list` schema enums. `mcp_run` in
   `src/main.c` also calls `t2_find_relation`, `t3_find_circuit`, and
   `t4_find_circuit` (`USAGE` diagnostic, exit 2). `test/gate.sh` checks
   all three layers stay in sync (`mcp names: 6/5/3`).
6. `mcp_tool` in `src/main.c` prints the diagnostic (`finish_status`)
   before calling `arena_release`, so arena-backed diagnostic text stays
   valid when written to the stderr capture stream.
7. `build` allows an empty `out` string and passes it to the CLI verb (CLI
   parity: IO diagnostic, `"isError":true`). `out_dir` on `t2`, `t3`, and
   `t4` must be a non-empty string (`minLength: 1`); an empty string
   returns `-32602`.
8. `explain`, `list-base`, and `show-law` also run `arena_init` and
   `arena_release` in `mcp_tool` for a uniform verb lifecycle (`arena_init`
   allocates nothing on its own).

### Tests

`test/mcp/` holds 12 transcript pairs (`lifecycle`, `errors`, `check`,
`kit-check`, `fmt`, `explain`, `plan`, `eval`, `kit-eval`, `build`,
`kit-build`, `export`; 61 request lines and 61 reply lines). `build/mcptool`
(`test/mcptool.c`) runs `build/langc mcp` (or `build/langc --kit mcp` for
`kit-*.in`) on each `.in` file and checks byte-exact stdout against `.out`,
empty stderr, and exit 0. `test/gate.sh` verifies all 11 tools, 4 negative
`mcptool` checks, `build` and `t2`/`t3`/`t4` CLI parity, the 1 MiB + 1 B
overlong line, and the 16 MiB arena-overflow line (`docs/host/README.md`
section "Gate").
