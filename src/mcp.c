#define _POSIX_C_SOURCE 200809L
/* The MCP stdio server of `langc [--kit] mcp` (mcp.h): the framing, the
   lifecycle (Q-S16-1 (a)) and the 11 tools of Q-S16-2 (a). The port of
   permit-lang src/mcp.c (cce338a). Its changes: the 11 tools, the program
   input as `path` or inline `source` (Q-S16-3 (a)), a key table that
   refuses an unknown or wrong argument, the string writer of
   front/json.h, and -32603 for a request line that fills the arena. */
#include "mcp.h"

#include <stdlib.h>
#include <string.h>

#include "front/base.h"
#include "front/json.h"
#include "jsonin.h"

/* The arena of one request line: its JSON values and the eval arguments.
   Each verb gets its own arena in main.c. */
#define MCP_ARENA_LIMIT_BYTES ((size_t)1 << 24)

/* JSON-RPC 2.0 error codes. */
enum {
  RPC_PARSE = -32700,
  RPC_BAD_REQUEST = -32600,
  RPC_UNKNOWN_METHOD = -32601,
  RPC_BAD_PARAMS = -32602,
  RPC_INTERNAL = -32603
};

/* The parts of the tools/list text that the tools share. A program tool
   takes `path` or `source` (Q-S16-3 (a)): the description gives the rule,
   because a schema `oneOf` at the top is not valid for all clients. */
#define MCP_SCHEMA_HEAD "\"inputSchema\":{\"type\":\"object\",\"additionalProperties\":false,\"properties\":{"
#define MCP_PROG_PROPS "\"path\":{\"type\":\"string\"},\"source\":{\"type\":\"string\"}"
#define MCP_OUT_DIR_PROP "\"out_dir\":{\"type\":\"string\",\"minLength\":1}"
#define MCP_ONE_INPUT " Give path or source, not the two."

/* The tools/list result (Q-S16-2 (a)). */
static const char MCP_TOOLS[] =
  "{\"tools\":["
  "{\"name\":\"check\",\"description\":\"Checks a pontoon-lang program. The text is the langc check --json line." MCP_ONE_INPUT "\","
  MCP_SCHEMA_HEAD MCP_PROG_PROPS "}}},"
  "{\"name\":\"fmt\",\"description\":\"Gives the canonical text of a pontoon-lang program, as langc fmt." MCP_ONE_INPUT "\","
  MCP_SCHEMA_HEAD MCP_PROG_PROPS "}}},"
  "{\"name\":\"explain\",\"description\":\"Gives the hint and the docs/host/README.md section of a diagnostic code, as langc explain.\","
  MCP_SCHEMA_HEAD "\"code\":{\"type\":\"string\"}},\"required\":[\"code\"]}},"
  "{\"name\":\"list-base\",\"description\":\"Gives the 27 base types of design/DESIGN.md section 3, one on each line, as langc base.\","
  MCP_SCHEMA_HEAD "}}},"
  "{\"name\":\"show-law\",\"description\":\"Gives the bucket, the statement and the source of a law of design/DESIGN.md section 6, as langc law.\","
  MCP_SCHEMA_HEAD "\"law\":{\"type\":\"string\"}},\"required\":[\"law\"]}},"
  "{\"name\":\"eval\",\"description\":\"Evaluates the definition name of a pontoon-lang program with args, as langc eval." MCP_ONE_INPUT "\","
  MCP_SCHEMA_HEAD MCP_PROG_PROPS ",\"name\":{\"type\":\"string\"},\"args\":{\"type\":\"array\",\"items\":{\"type\":\"string\"}}},"
  "\"required\":[\"name\"]}},"
  "{\"name\":\"report\",\"description\":\"Gives the T5 static report of a pontoon-lang program as one JSON line, as langc report." MCP_ONE_INPUT "\","
  MCP_SCHEMA_HEAD MCP_PROG_PROPS "}}},"
  "{\"name\":\"build\",\"description\":\"Writes the target module of a pontoon-lang program to the file out, as langc build." MCP_ONE_INPUT "\","
  MCP_SCHEMA_HEAD MCP_PROG_PROPS ",\"target\":{\"type\":\"string\",\"enum\":[\"main\",\"runtime\"]},\"out\":{\"type\":\"string\"}},"
  "\"required\":[\"target\",\"out\"]}},"
  "{\"name\":\"t2\",\"description\":\"Gives the Noir text of the T2 relation name of a domain file, as langc t2. "
  "With out_dir, the tool writes the files in that directory." MCP_ONE_INPUT "\","
  MCP_SCHEMA_HEAD MCP_PROG_PROPS ",\"name\":{\"type\":\"string\",\"enum\":[\"swap\",\"attest\",\"quote\",\"relref\",\"elig\",\"share\"]},"
  MCP_OUT_DIR_PROP "},\"required\":[\"name\"]}},"
  "{\"name\":\"t3\",\"description\":\"Gives the text of the T3 circuit name of a domain file, as langc t3. "
  "With out_dir, the tool writes the files in that directory." MCP_ONE_INPUT "\","
  MCP_SCHEMA_HEAD MCP_PROG_PROPS ",\"name\":{\"type\":\"string\",\"enum\":[\"swap\",\"swap-floor\",\"swap-seal\",\"swap-floor-seal\",\"mask\"]},"
  "\"depth_bound\":{\"type\":\"integer\",\"minimum\":1,\"maximum\":4294967295}," MCP_OUT_DIR_PROP "},\"required\":[\"name\"]}},"
  "{\"name\":\"t4\",\"description\":\"Gives the Bristol text of the T4 circuit name of a domain file, as langc t4. "
  "With out_dir, the tool writes the files in that directory." MCP_ONE_INPUT "\","
  MCP_SCHEMA_HEAD MCP_PROG_PROPS ",\"name\":{\"type\":\"string\",\"enum\":[\"quote\",\"quote-leg\",\"tally\"]},"
  MCP_OUT_DIR_PROP "},\"required\":[\"name\"]}}"
  "]}";

/* The build targets by their `target` word. */
static const struct {
  const char *word;
  McpTarget target;
} MCP_TARGETS[] = {
  {"main", MCP_TARGET_MAIN},
  {"runtime", MCP_TARGET_RUNTIME},
};

/* The shared writer replaces invalid UTF-8 bytes in captured CLI output
   (including truncated diagnostics) so every reply remains valid JSON. */
static void put_string(const char *text, size_t len, FILE *out) {
  json_string_n(text, len, out);
}

/* Writes the id of a request: a string, an integer (its source text) or
   null. */
static void put_id(const JsonValue *id, FILE *out) {
  if (id != NULL && id->kind == JSON_STRING) {
    put_string(id->text, id->len, out);
    return;
  }
  fputs(id != NULL && id->kind == JSON_NUMBER ? id->text : "null", out);
}

static void rpc_head(const JsonValue *id, FILE *out) {
  fputs("{\"jsonrpc\":\"2.0\",\"id\":", out);
  put_id(id, out);
}

static void rpc_error(const JsonValue *id, int code, const char *message, FILE *out) {
  rpc_head(id, out);
  fprintf(out, ",\"error\":{\"code\":%d,\"message\":", code);
  put_string(message, strlen(message), out);
  fputs("}}\n", out);
}

/* `initialize` always gives MCP_PROTOCOL_VERSION, whatever revision the
   client asks for (Q-S16-1 (a)). */
static void mcp_initialize(Arena *arena, const JsonValue *id, const JsonValue *params, McpRunTool run_tool, FILE *out) {
  (void)arena;
  (void)run_tool;
  if (json_get_string(json_member(params, "protocolVersion")) == NULL) {
    rpc_error(id, RPC_BAD_PARAMS, "Invalid params", out);
    return;
  }
  rpc_head(id, out);
  fputs(",\"result\":{\"protocolVersion\":\"" MCP_PROTOCOL_VERSION "\",\"capabilities\":{\"tools\":{}},"
        "\"serverInfo\":{\"name\":\"pontoon-lang\",\"version\":\"S16a\"}}}\n",
        out);
}

static void mcp_ping(Arena *arena, const JsonValue *id, const JsonValue *params, McpRunTool run_tool, FILE *out) {
  (void)arena;
  (void)params;
  (void)run_tool;
  rpc_head(id, out);
  fputs(",\"result\":{}}\n", out);
}

static void mcp_tools_list(Arena *arena, const JsonValue *id, const JsonValue *params, McpRunTool run_tool, FILE *out) {
  (void)arena;
  (void)params;
  (void)run_tool;
  rpc_head(id, out);
  fputs(",\"result\":", out);
  fputs(MCP_TOOLS, out);
  fputs("}\n", out);
}

/* Sets *TARGET from WORD. Returns 0 when WORD is NULL or not a target. */
static int find_target(const char *word, McpTarget *target) {
  for (size_t i = 0; word != NULL && i < sizeof MCP_TARGETS / sizeof MCP_TARGETS[0]; i++) {
    if (strcmp(MCP_TARGETS[i].word, word) == 0) {
      *target = MCP_TARGETS[i].target;
      return 1;
    }
  }
  return 0;
}

/* Copies the eval `args` LIST into ARENA and sets ARGS and ARG_COUNT of IN.
   An absent LIST is no arguments. Returns 0 when LIST is not an array of
   strings or the arena is full. */
static int eval_args(Arena *arena, const JsonValue *list, McpArgs *in) {
  if (list == NULL) return 1;
  if (list->kind != JSON_ARRAY) return 0;
  char **args = arena_alloc(arena, (list->count + 1) * sizeof *args);
  if (args == NULL) return 0;
  size_t n = 0;
  for (const JsonValue *item = list->first; item != NULL && n < list->count; item = item->next) {
    if (json_get_string(item) == NULL) return 0;
    args[n] = arena_strndup(arena, item->text, item->len);
    if (args[n] == NULL) return 0;
    n++;
  }
  args[n] = NULL;
  in->args = args;
  in->arg_count = (int)n;
  return 1;
}

/* The argument keys of the tools. */
typedef enum {
  KEY_PATH,
  KEY_SOURCE,
  KEY_NAME,
  KEY_ARGS,
  KEY_TARGET,
  KEY_OUT,
  KEY_OUT_DIR,
  KEY_DEPTH_BOUND,
  KEY_CODE,
  KEY_LAW
} McpKey;

#define KEY_BIT(key) (1u << (key))
#define KEY_PROG (KEY_BIT(KEY_PATH) | KEY_BIT(KEY_SOURCE))

static const struct {
  const char *word;
  McpKey key;
} MCP_KEYS[] = {
  {"path", KEY_PATH},
  {"source", KEY_SOURCE},
  {"name", KEY_NAME},
  {"args", KEY_ARGS},
  {"target", KEY_TARGET},
  {"out", KEY_OUT},
  {"out_dir", KEY_OUT_DIR},
  {"depth_bound", KEY_DEPTH_BOUND},
  {"code", KEY_CODE},
  {"law", KEY_LAW},
};

/* The `name` words of t2, t3 and t4: the enums of MCP_TOOLS. */
static const char *const T2_NAMES[] = {"swap", "attest", "quote", "relref", "elig", "share", NULL};
static const char *const T3_NAMES[] = {"swap", "swap-floor", "swap-seal", "swap-floor-seal", "mask", NULL};
static const char *const T4_NAMES[] = {"quote", "quote-leg", "tally", NULL};

/* The tools by their name: the keys that a tool accepts, the keys that it
   must have, and the words of `name` (NULL: each word). A tool that
   accepts `path` must have `path` or `source`, not the two. */
static const struct {
  const char *name;
  McpTool tool;
  unsigned accepts;
  unsigned needs;
  const char *const *names;
} MCP_TOOL_ROWS[] = {
  {"check", MCP_TOOL_CHECK, KEY_PROG, 0, NULL},
  {"fmt", MCP_TOOL_FMT, KEY_PROG, 0, NULL},
  {"explain", MCP_TOOL_EXPLAIN, KEY_BIT(KEY_CODE), KEY_BIT(KEY_CODE), NULL},
  {"list-base", MCP_TOOL_LIST_BASE, 0, 0, NULL},
  {"show-law", MCP_TOOL_SHOW_LAW, KEY_BIT(KEY_LAW), KEY_BIT(KEY_LAW), NULL},
  {"eval", MCP_TOOL_EVAL, KEY_PROG | KEY_BIT(KEY_NAME) | KEY_BIT(KEY_ARGS), KEY_BIT(KEY_NAME), NULL},
  {"report", MCP_TOOL_REPORT, KEY_PROG, 0, NULL},
  {"build", MCP_TOOL_BUILD, KEY_PROG | KEY_BIT(KEY_TARGET) | KEY_BIT(KEY_OUT), KEY_BIT(KEY_TARGET) | KEY_BIT(KEY_OUT), NULL},
  {"t2", MCP_TOOL_T2, KEY_PROG | KEY_BIT(KEY_NAME) | KEY_BIT(KEY_OUT_DIR), KEY_BIT(KEY_NAME), T2_NAMES},
  {"t3", MCP_TOOL_T3, KEY_PROG | KEY_BIT(KEY_NAME) | KEY_BIT(KEY_OUT_DIR) | KEY_BIT(KEY_DEPTH_BOUND), KEY_BIT(KEY_NAME), T3_NAMES},
  {"t4", MCP_TOOL_T4, KEY_PROG | KEY_BIT(KEY_NAME) | KEY_BIT(KEY_OUT_DIR), KEY_BIT(KEY_NAME), T4_NAMES},
};

/* Sets *OUT from a JSON number with an exact integer value in 1..UINT32_MAX. */
static int depth_bound(const JsonValue *value, uint32_t *out) {
  if (value->kind != JSON_NUMBER || value->text[0] == '-') return 0;
  const char *text = value->text;
  const char *mantissa_end = text + strcspn(text, "eE");
  long exponent = *mantissa_end == '\0' ? 0 : strtol(mantissa_end + 1, NULL, 10);
  long length = (long)value->len;
  if (exponent < -length || exponent > length + 10) return 0;
  long whole_digits = (long)strspn(text, "0123456789") + exponent;
  if (whole_digits <= 0) return 0;
  uint64_t n = 0;
  for (const char *p = text; p < mantissa_end; p++) {
    if (*p == '.') continue;
    if (whole_digits == 0) {
      if (*p != '0') return 0;
      continue;
    }
    n = n * 10u + (uint64_t)(*p - '0');
    if (n > UINT32_MAX) return 0;
    whole_digits--;
  }
  if (n == 0 || whole_digits > 9) return 0;
  while (whole_digits-- > 0) n *= 10u;
  if (n > UINT32_MAX) return 0;
  *out = (uint32_t)n;
  return 1;
}

/* Sets the field of KEY in IN from VALUE. Returns 0 when VALUE has the
   wrong type or a value that the key does not accept, or the arena is
   full. */
static int set_arg(Arena *arena, McpKey key, const JsonValue *value, McpArgs *in) {
  const char *text = json_get_string(value);
  switch (key) {
    case KEY_PATH:
      in->path = text;
      return text != NULL;
    case KEY_SOURCE:
      in->source = text;
      in->source_len = value->len;
      return text != NULL;
    case KEY_NAME:
      in->name = text;
      return text != NULL;
    case KEY_ARGS:
      return eval_args(arena, value, in);
    case KEY_TARGET:
      return find_target(text, &in->target);
    case KEY_OUT:
      in->out_path = text;
      return text != NULL;
    case KEY_OUT_DIR:
      in->out_path = text;
      return text != NULL && text[0] != '\0';
    case KEY_DEPTH_BOUND:
      return depth_bound(value, &in->depth_bound);
    case KEY_CODE:
      in->code = text;
      return text != NULL;
    case KEY_LAW:
      in->law = text;
      return text != NULL;
  }
  return 0;
}

/* Reads the members of ARGS (NULL: no members) into IN for tool row ROW.
   Returns 0 for a key that the tool does not accept, a wrong value, a key
   that the tool must have and that is absent, `path` and `source`
   together or the two absent (Q-S16-3 (a)), or a `name` that is not a
   word of the tool. */
static int read_args(Arena *arena, size_t row, const JsonValue *args, McpArgs *in) {
  unsigned accepts = MCP_TOOL_ROWS[row].accepts;
  unsigned seen = 0;
  for (const JsonValue *m = args != NULL ? args->first : NULL; m != NULL; m = m->next) {
    size_t k = 0;
    size_t count = sizeof MCP_KEYS / sizeof MCP_KEYS[0];
    while (k < count && !(strlen(MCP_KEYS[k].word) == m->key_len && memcmp(MCP_KEYS[k].word, m->key, m->key_len) == 0)) k++;
    if (k == count || (accepts & KEY_BIT(MCP_KEYS[k].key)) == 0) return 0;
    if (!set_arg(arena, MCP_KEYS[k].key, m, in)) return 0;
    seen |= KEY_BIT(MCP_KEYS[k].key);
  }
  unsigned prog = seen & KEY_PROG;
  if ((accepts & KEY_PROG) != 0 && prog != KEY_BIT(KEY_PATH) && prog != KEY_BIT(KEY_SOURCE)) return 0;
  if ((seen & MCP_TOOL_ROWS[row].needs) != MCP_TOOL_ROWS[row].needs) return 0;
  const char *const *word = MCP_TOOL_ROWS[row].names;
  if (word == NULL) return 1;
  while (*word != NULL && strcmp(*word, in->name) != 0) word++;
  return *word != NULL;
}

/* Runs the tool NAME with ARGS. Returns the exit code of the verb, or -1
   for an unknown tool or arguments that read_args refuses. */
static int call_tool(Arena *arena, const char *name, const JsonValue *args, McpRunTool run_tool, FILE *out, FILE *err) {
  McpArgs in;
  memset(&in, 0, sizeof in);
  for (size_t i = 0; i < sizeof MCP_TOOL_ROWS / sizeof MCP_TOOL_ROWS[0]; i++) {
    if (strcmp(MCP_TOOL_ROWS[i].name, name) == 0) {
      return read_args(arena, i, args, &in) ? run_tool(MCP_TOOL_ROWS[i].tool, &in, out, err) : -1;
    }
  }
  return -1;
}

/* `tools/call`: item 1 is the CLI stdout of the verb, item 2 is the CLI
   stderr when it is not empty, and isError is exit != 0. */
static void mcp_call(Arena *arena, const JsonValue *id, const JsonValue *params, McpRunTool run_tool, FILE *out) {
  const char *name = json_get_string(json_member(params, "name"));
  const JsonValue *args = json_member(params, "arguments");
  if (name == NULL || (args != NULL && args->kind != JSON_OBJECT)) {
    rpc_error(id, RPC_BAD_PARAMS, "Invalid params", out);
    return;
  }
  char *text = NULL;
  size_t len = 0;
  char *err_text = NULL;
  size_t err_len = 0;
  FILE *capture = open_memstream(&text, &len);
  FILE *err_capture = open_memstream(&err_text, &err_len);
  int opened = capture != NULL && err_capture != NULL;
  int status = opened ? call_tool(arena, name, args, run_tool, capture, err_capture) : 0;
  /* Close both captures, also when the first close fails. */
  int closed = capture == NULL || fclose(capture) == 0;
  closed = (err_capture == NULL || fclose(err_capture) == 0) && closed;
  if (!opened || !closed) {
    rpc_error(id, RPC_INTERNAL, "Internal error", out);
  } else if (status < 0) {
    rpc_error(id, RPC_BAD_PARAMS, "Invalid params", out);
  } else {
    rpc_head(id, out);
    fputs(",\"result\":{\"content\":[{\"type\":\"text\",\"text\":", out);
    put_string(text != NULL ? text : "", text != NULL ? len : 0, out);
    if (err_len > 0) {
      fputs("},{\"type\":\"text\",\"text\":", out);
      put_string(err_text, err_len, out);
    }
    fprintf(out, "}],\"isError\":%s}}\n", status != 0 ? "true" : "false");
  }
  free(text);
  free(err_text);
}

typedef void (*McpMethod)(Arena *arena, const JsonValue *id, const JsonValue *params, McpRunTool run_tool, FILE *out);

static const struct {
  const char *name;
  McpMethod run;
} MCP_METHODS[] = {
  {"initialize", mcp_initialize},
  {"ping", mcp_ping},
  {"tools/list", mcp_tools_list},
  {"tools/call", mcp_call},
};

/* An id is absent, a string or an integer. */
static int id_ok(const JsonValue *id) {
  return id == NULL || id->kind == JSON_STRING || (id->kind == JSON_NUMBER && strpbrk(id->text, ".eE") == NULL);
}

/* Answers the message in the LEN bytes of LINE on OUT. A notification (a
   valid request without an id) gets no reply. Any other method gives
   -32601 (Q-S16-1 (a)). */
static void mcp_message(Arena *arena, const char *line, size_t len, McpRunTool run_tool, FILE *out) {
  JsonValue msg;
  Diag diag;
  diag_init(&diag);
  if (!json_parse(arena, line, len, &msg, &diag)) {
    /* A full arena is not a fault in the text of the line. */
    int oom = diag.set && strcmp(diag.code, "OOM") == 0;
    rpc_error(NULL, oom ? RPC_INTERNAL : RPC_PARSE, oom ? "Internal error" : "Parse error", out);
    return;
  }
  const JsonValue *id = json_member(&msg, "id");
  const JsonValue *params = json_member(&msg, "params");
  const char *version = json_get_string(json_member(&msg, "jsonrpc"));
  const JsonValue *method = json_member(&msg, "method");
  int valid = version != NULL && strcmp(version, "2.0") == 0 && method != NULL && method->kind == JSON_STRING &&
              id_ok(id) && (params == NULL || params->kind == JSON_OBJECT || params->kind == JSON_ARRAY);
  if (!valid) {
    rpc_error(id_ok(id) ? id : NULL, RPC_BAD_REQUEST, "Invalid Request", out);
    return;
  }
  if (id == NULL) return;
  for (size_t i = 0; i < sizeof MCP_METHODS / sizeof MCP_METHODS[0]; i++) {
    if (strlen(MCP_METHODS[i].name) == method->len && memcmp(MCP_METHODS[i].name, method->text, method->len) == 0) {
      MCP_METHODS[i].run(arena, id, params, run_tool, out);
      return;
    }
  }
  rpc_error(id, RPC_UNKNOWN_METHOD, "Method not found", out);
}

/* Reads one line into LINE (MCP_LINE_MAX_BYTES plus room for a CR) and
   sets *LEN without the LF or CRLF delimiter. Returns 0 at EOF before
   the first byte, 1 for a line, or -1 after discarding an oversized line. */
static int read_line(FILE *in, char *line, size_t *len) {
  int c = getc(in);
  if (c == EOF) return 0;
  size_t n = 0;
  while (c != EOF && c != '\n' && n <= MCP_LINE_MAX_BYTES) {
    line[n++] = (char)c;
    c = getc(in);
  }
  if (c == '\n' && n > 0 && line[n - 1] == '\r') n--;
  if (n > MCP_LINE_MAX_BYTES) {
    while (c != EOF && c != '\n') c = getc(in);
    return -1;
  }
  *len = n;
  return 1;
}

int mcp_serve(FILE *in, FILE *out, McpRunTool run_tool) {
  char *line = malloc(MCP_LINE_MAX_BYTES + 1);
  if (line == NULL) return 2;
  size_t len = 0;
  int got;
  int ok = 1;
  while (ok && (got = read_line(in, line, &len)) != 0) {
    Arena arena;
    arena_init(&arena, MCP_ARENA_LIMIT_BYTES);
    if (got < 0) {
      rpc_error(NULL, RPC_PARSE, "Parse error", out);
    } else if (len > 0) {
      mcp_message(&arena, line, len, run_tool, out);
    }
    arena_release(&arena);
    ok = fflush(out) == 0 && !ferror(out);
  }
  free(line);
  return ok && !ferror(in) ? 0 : 2;
}
