/* The MCP stdio server of `langc [--kit] mcp` (S16a, Q-S16-1 to Q-S16-4
   (a)). The port of permit-lang src/mcp.h (cce338a). This file calls no
   function of main.c: main.c gives the verbs as a callback. */
#ifndef LANG_MCP_H
#define LANG_MCP_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* The longest request line that the server reads, without the newline. A
   longer line gives -32700 with id null; the server drops the rest of the
   line and reads on. */
#define MCP_LINE_MAX_BYTES ((size_t)1 << 20)

/* The protocol revision that `initialize` always gives (Q-S16-1 (a)). */
#define MCP_PROTOCOL_VERSION "2025-11-25"

/* The 11 tools of Q-S16-2 (a), in the order of tools/list. */
typedef enum {
  MCP_TOOL_CHECK,
  MCP_TOOL_FMT,
  MCP_TOOL_EXPLAIN,
  MCP_TOOL_LIST_BASE,
  MCP_TOOL_SHOW_LAW,
  MCP_TOOL_EVAL,
  MCP_TOOL_REPORT,
  MCP_TOOL_BUILD,
  MCP_TOOL_T2,
  MCP_TOOL_T3,
  MCP_TOOL_T4
} McpTool;

/* The `target` of the build tool: main is `-o OUT` and runtime is
   `-o OUT --runtime`. */
typedef enum {
  MCP_TARGET_MAIN,
  MCP_TARGET_RUNTIME
} McpTarget;

/* The arguments of one tools/call. The callback reads only the fields of
   its tool. A program tool has PATH or SOURCE, not the two (Q-S16-3 (a)). */
typedef struct {
  const char *path;     /* the program file, or NULL */
  const char *source;   /* the inline program text, or NULL */
  size_t source_len;    /* the byte count of SOURCE */
  const char *name;     /* eval: the definition. t2, t3, t4: the relation or circuit */
  char *const *args;    /* eval: ARG_COUNT strings, or NULL for no arguments */
  int arg_count;
  McpTarget target;     /* build */
  const char *out_path; /* build: the file of the module. t2, t3, t4: the directory, or NULL */
  uint32_t depth_bound; /* t3: the depth bound, or 0 for the bound of the circuit */
  const char *code;     /* explain: the diagnostic code */
  const char *law;      /* show-law: the law id */
} McpArgs;

/* Runs the verb of TOOL as the CLI does (`check --json`, `fmt`, `explain
   CODE`, `base`, `law ID`, `eval`, `report`, `build`, `t2`, `t3`, `t4`)
   with fresh Options, a fresh Diag and a fresh Arena. Writes the CLI
   stdout to OUT and the CLI stderr to ERR. Returns the CLI exit code. */
typedef int (*McpRunTool)(McpTool tool, const McpArgs *args, FILE *out, FILE *err);

/* Reads one JSON-RPC 2.0 message on each line of IN until EOF and writes
   each reply on one line of OUT. Returns 0, or 2 when IN cannot be read or
   OUT cannot be written. */
int mcp_serve(FILE *in, FILE *out, McpRunTool run_tool);

#endif
