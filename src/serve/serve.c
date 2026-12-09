#define _POSIX_C_SOURCE 200809L
/* The HTTP/x402/MCP server `build/langc-serve` (S17b; Q-S17-1 to Q-S17-15).
   Single-process, one connection at a time, Connection: close. Links libcurl
   via x402.c, runs `pontoond replay --json` via prices.c, probes arguments via
   unmodified src/mcp.c, and runs paid tools in child `langc [--kit] mcp`.
   Zero default: arms (guard g5). Zero 40-hex literals (guard g4). */
#include "serve.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include "b64.h"
#include "child.h"
#include "front/base.h"
#include "front/json.h"
#include "http.h"
#include "jsonin.h"
#include "mcp.h"

#define MCP_PARSE_ARENA_BYTES ((size_t)1 << 24)
#define TOOL_PREFIX_LEN 10
/* Base64 of X402_REPLY_MAX (65536) is 87384 bytes + header name + CRLF + NUL. */
#define PAYMENT_RESP_HDR_MAX ((size_t)87552)
#define PROBE_SENTINEL "__pontoon_probe__"

static const char HEALTH_BODY[] = "{\"status\":\"ok\",\"version\":\"" SERVE_VERSION "\"}";
static const char ROUTE_HEALTH[] = "/health";
static const char ROUTE_MCP[] = "/mcp";
static const char *const TOOL_ROUTES[X402_TOOL_COUNT] = {
  "/v1/tools/check",    "/v1/tools/fmt",    "/v1/tools/explain", "/v1/tools/list-base",
  "/v1/tools/show-law", "/v1/tools/eval",   "/v1/tools/report",  "/v1/tools/build",
  "/v1/tools/t2",       "/v1/tools/t3",     "/v1/tools/t4"};

static const char STATE_FREE[] = "free";
static const char STATE_CHALLENGE[] = "challenge";
static const char STATE_VERIFY_FAIL[] = "verify_fail";
static const char STATE_SETTLE_FAIL[] = "settle_fail";
static const char STATE_SETTLED[] = "settled";
static const char STATE_UPSTREAM[] = "upstream_err";

static const char RPC_HEAD[] = "{\"jsonrpc\":\"2.0\",\"id\":";
static const char RPC_RESULT[] = ",\"result\":";
static const char RPC_ERROR[] = ",\"error\":{\"code\":";

typedef struct {
  int fd;
  ServeConfig *cfg;
  const char *method;
  const char *route;
  const char *tool;
  const char *state;
  uint64_t cents;
  int status;
  int unread;
  const char *sig;
  size_t sig_len;
  long long read_deadline;
} Req;

static int send_reply(Req *rq, int status, const char *extra, const char *body, size_t n) {
  rq->status = status;
  (void)serve_http_reply(rq->fd, status, extra, body, n, rq->cfg->io_timeout_ms);
  return 0;
}

static int send_error(Req *rq, int status, const char *extra, const char *msg) {
  rq->status = status;
  (void)serve_http_reply_error(rq->fd, status, extra, msg, rq->cfg->io_timeout_ms);
  return 0;
}

static const char *tool_name_of(McpTool tool) {
  switch (tool) {
    case MCP_TOOL_CHECK: return "check";
    case MCP_TOOL_FMT: return "fmt";
    case MCP_TOOL_EXPLAIN: return "explain";
    case MCP_TOOL_LIST_BASE: return "list-base";
    case MCP_TOOL_SHOW_LAW: return "show-law";
    case MCP_TOOL_EVAL: return "eval";
    case MCP_TOOL_REPORT: return "report";
    case MCP_TOOL_BUILD: return "build";
    case MCP_TOOL_T2: return "t2";
    case MCP_TOOL_T3: return "t3";
    case MCP_TOOL_T4: return "t4";
  }
  return "-";
}

static const char *inject_key_for_name(const char *name) {
  if (name == NULL) return NULL;
  if (strcmp(name, "build") == 0) return "out";
  if (strcmp(name, "t2") == 0 || strcmp(name, "t3") == 0 || strcmp(name, "t4") == 0) return "out_dir";
  return NULL;
}

/* Probe pass state: mcp_serve calls probe_run only for a valid tools/call with id. */
static McpTool probe_tool = MCP_TOOL_CHECK;
static int probe_calls = 0;
static int probe_path_ok = 0;
static char probe_item_name[64];
static const char *probe_expect_out = NULL;

static int probe_run(McpTool tool, const McpArgs *args, FILE *out, FILE *err) {
  (void)out;
  (void)err;
  probe_tool = tool;
  probe_calls++;
  int path_clean = args->path == NULL;
  int out_clean = probe_expect_out != NULL
                    ? (args->out_path != NULL && strcmp(args->out_path, probe_expect_out) == 0)
                    : (args->out_path == NULL);
  probe_path_ok = path_clean && out_clean;
  probe_item_name[0] = '\0';
  if (args->name != NULL) {
    size_t nl = strlen(args->name);
    if (nl < sizeof probe_item_name) memcpy(probe_item_name, args->name, nl + 1);
  }
  return 0;
}

static int run_mcp_line(char *line, size_t n, McpRunTool run, char **out, size_t *out_len) {
  FILE *in = fmemopen(line, n, "r");
  FILE *mem = in != NULL ? open_memstream(out, out_len) : NULL;
  int ok = mem != NULL && mcp_serve(in, mem, run) == 0 && !ferror(mem);
  if (in != NULL) fclose(in);
  if (mem != NULL && fclose(mem) != 0) ok = 0;
  return ok;
}

static size_t rpc_value_at(const char *line, size_t n, const char *key) {
  size_t i = sizeof RPC_HEAD - 1;
  size_t kn = strlen(key);
  if (n < i + 1 || memcmp(line, RPC_HEAD, i) != 0) return 0;
  int quoted = line[i] == '"';
  for (i += (size_t)quoted; i < n && line[i] != (quoted ? '"' : ','); i++) {
    if (quoted && line[i] == '\\') i++;
  }
  i += (size_t)quoted;
  if (i + kn > n || memcmp(line + i, key, kn) != 0) return 0;
  return i + kn;
}

static int reply_rpc_error(Req *rq, const char *line, size_t n) {
  static const char key[] = ",\"message\":";
  static const char open[] = "{\"error\":";
  size_t kn = sizeof key - 1;
  size_t on = sizeof open - 1;
  size_t code = rpc_value_at(line, n, RPC_ERROR);
  size_t i = code;
  while (i > 0 && i < n && (line[i] == '-' || (line[i] >= '0' && line[i] <= '9'))) i++;
  int status = i - code == 6 && memcmp(line + code, "-32603", 6) == 0 ? 500 : 400;
  if (i == 0 || i + kn + 3 > n || memcmp(line + i, key, kn) != 0) return send_error(rq, 500, NULL, "internal error");
  size_t mn = n - i - kn - 3;
  char *body = malloc(on + mn + 1);
  if (body == NULL) return send_error(rq, 500, NULL, "internal error");
  memcpy(body, open, on);
  memcpy(body + on, line + i + kn, mn);
  body[on + mn] = '}';
  send_reply(rq, status, NULL, body, on + mn + 1);
  free(body);
  return 0;
}

static int write_json_val(const JsonValue *v, FILE *out) {
  if (v == NULL) return 0;
  switch (v->kind) {
    case JSON_NULL:
      fputs("null", out);
      return !ferror(out);
    case JSON_FALSE:
      fputs("false", out);
      return !ferror(out);
    case JSON_TRUE:
      fputs("true", out);
      return !ferror(out);
    case JSON_NUMBER:
      fwrite(v->text, 1, v->len, out);
      return !ferror(out);
    case JSON_STRING:
      json_string_n(v->text, v->len, out);
      return !ferror(out);
    case JSON_ARRAY:
      fputc('[', out);
      for (const JsonValue *item = v->first; item != NULL; item = item->next) {
        if (item != v->first) fputc(',', out);
        if (!write_json_val(item, out)) return 0;
      }
      fputc(']', out);
      return !ferror(out);
    case JSON_OBJECT:
      fputc('{', out);
      for (const JsonValue *m = v->first; m != NULL; m = m->next) {
        if (m != v->first) fputc(',', out);
        json_string_n(m->key, m->key_len, out);
        fputc(':', out);
        if (!write_json_val(m, out)) return 0;
      }
      fputc('}', out);
      return !ferror(out);
  }
  return 0;
}

static int has_forbidden_arg_key(const JsonValue *args) {
  if (args == NULL || args->kind != JSON_OBJECT) return 0;
  for (const JsonValue *m = args->first; m != NULL; m = m->next) {
    if ((m->key_len == 4 && memcmp(m->key, "path", 4) == 0) ||
        (m->key_len == 3 && memcmp(m->key, "out", 3) == 0) ||
        (m->key_len == 7 && memcmp(m->key, "out_dir", 7) == 0)) {
      return 1;
    }
  }
  return 0;
}

static int id_is_valid(const JsonValue *id) {
  return id != NULL && (id->kind == JSON_STRING || (id->kind == JSON_NUMBER && strpbrk(id->text, ".eE") == NULL));
}

static int send_mcp_invalid_params(Req *rq, const JsonValue *id) {
  char *body = NULL;
  size_t n = 0;
  FILE *mem = open_memstream(&body, &n);
  if (mem != NULL) {
    fputs("{\"jsonrpc\":\"2.0\",\"id\":", mem);
    if (id != NULL && id->kind == JSON_STRING) {
      json_string_n(id->text, id->len, mem);
    } else if (id != NULL && id->kind == JSON_NUMBER) {
      fwrite(id->text, 1, id->len, mem);
    } else {
      fputs("null", mem);
    }
    fputs(",\"error\":{\"code\":-32602,\"message\":\"Invalid params\"}}", mem);
  }
  int ok = mem != NULL && fclose(mem) == 0 && n > 0;
  if (ok) {
    send_reply(rq, 200, NULL, body, n);
  } else {
    send_error(rq, 500, NULL, "internal error");
  }
  free(body);
  return 0;
}

static int build_tool_call_line(const JsonValue *id, const char *tool_name, const JsonValue *args,
                                const char *inject_key, const char *inject_val, char **out, size_t *out_len) {
  *out = NULL;
  *out_len = 0;
  FILE *mem = open_memstream(out, out_len);
  if (mem == NULL) return 0;
  fputs("{\"jsonrpc\":\"2.0\",\"id\":", mem);
  if (id == NULL) {
    fputc('1', mem);
  } else if (!write_json_val(id, mem)) {
    fclose(mem);
    free(*out);
    *out = NULL;
    return 0;
  }
  fputs(",\"method\":\"tools/call\",\"params\":{\"name\":", mem);
  json_string_n(tool_name, strlen(tool_name), mem);
  fputs(",\"arguments\":{", mem);
  int first = 1;
  if (args != NULL && args->kind == JSON_OBJECT) {
    for (const JsonValue *m = args->first; m != NULL; m = m->next) {
      if (!first) fputc(',', mem);
      first = 0;
      json_string_n(m->key, m->key_len, mem);
      fputc(':', mem);
      if (!write_json_val(m, mem)) {
        fclose(mem);
        free(*out);
        *out = NULL;
        return 0;
      }
    }
  }
  if (inject_key != NULL && inject_val != NULL) {
    if (!first) fputc(',', mem);
    json_string_n(inject_key, strlen(inject_key), mem);
    fputc(':', mem);
    json_string_n(inject_val, strlen(inject_val), mem);
  }
  fputs("}}}\n", mem);
  int ok = !ferror(mem) && fclose(mem) == 0;
  if (!ok) {
    free(*out);
    *out = NULL;
    *out_len = 0;
  }
  return ok;
}

static int reply_402(Req *rq, const X402Offer *offer, const char *err_msg, const char *state) {
  static const char cc[] = "Cache-Control: no-store\r\n";
  static X402Challenge ch;
  static char extra[sizeof cc + X402_CHALLENGE_HEADER_MAX + 2];
  char url[SERVE_URL_MAX + 48];
  snprintf(url, sizeof url, "%s%s", rq->cfg->public_url, rq->route);
  if (!x402_build_challenge(offer, url, NULL, err_msg, &ch)) {
    return send_error(rq, 500, NULL, "internal error");
  }
  memcpy(extra, cc, sizeof cc - 1);
  memcpy(extra + sizeof cc - 1, ch.header, ch.header_len);
  extra[sizeof cc - 1 + ch.header_len] = '\0';
  rq->state = state;
  return send_reply(rq, 402, extra, ch.body, ch.body_len);
}

static int reply_upstream(Req *rq, const char *msg) {
  rq->state = STATE_UPSTREAM;
  return send_error(rq, 502, NULL, msg);
}

static const char *refusal_msg(const X402Reply *r) {
  return r->reason[0] != '\0' ? r->reason : "payment refused";
}

static int paid_call(Req *rq, McpTool tool, const JsonValue *id, const JsonValue *args, const char *item_name,
                     int direct) {
  static const char resp_prefix[] = "PAYMENT-RESPONSE: ";
  static char payment[X402_HEADER_MAX + 1];
  static char raw_settle[X402_REPLY_MAX + 1];
  static char resp_hdr[PAYMENT_RESP_HDR_MAX];
  char err[160];
  char reason[X402_REASON_MAX];
  X402Offer offer;
  X402Reply fac;
  uint64_t cents = 0;
  size_t pay_len = 0;
  size_t raw_len = 0;
  size_t b64_len = 0;
  const char *tname = tool_name_of(tool);
  const X402ToolSpec *spec = x402_tool_find(tname);
  rq->tool = tname;

  if (!prices_cache_refresh(&rq->cfg->prices, err, sizeof err)) {
    return send_error(rq, 503, NULL, "prices unavailable");
  }
  if (spec == NULL || !x402_tool_cents(&rq->cfg->prices.prices, spec, &cents) ||
      x402_offer_init(&offer, rq->cfg->network, spec, rq->cfg->pay_to, cents, rq->cfg->asset, rq->cfg->asset_name) !=
        X402_OFFER_OK) {
    return send_error(rq, 500, NULL, "internal error");
  }
  if (rq->sig == NULL) return reply_402(rq, &offer, NULL, STATE_CHALLENGE);
  if (!x402_payment_check(rq->sig, rq->sig_len, &offer, payment, sizeof payment, &pay_len, reason, sizeof reason)) {
    return reply_402(rq, &offer, reason[0] != '\0' ? reason : "invalid PAYMENT-SIGNATURE header", STATE_VERIFY_FAIL);
  }
  X402Result paid = x402_verify(rq->cfg->facilitator_url, payment, pay_len, &offer, &fac);
  if (paid == X402_UPSTREAM) return reply_upstream(rq, "the facilitator did not verify the payment");
  if (paid == X402_REFUSED) return reply_402(rq, &offer, refusal_msg(&fac), STATE_VERIFY_FAIL);

  char req_dir[SERVE_WORKDIR_MAX];
  char inject_path[SERVE_WORKDIR_MAX + 32];
  int has_files = serve_tool_has_files(tool);
  int made_dir = 0;
  const char *inject_key = NULL;
  const char *inject_val = NULL;
  req_dir[0] = '\0';
  if (has_files) {
    if (!serve_workdir_make(rq->cfg->work_dir, req_dir, sizeof req_dir)) {
      return send_error(rq, 500, NULL, "internal error");
    }
    made_dir = 1;
    if (tool == MCP_TOOL_BUILD) {
      int pn = snprintf(inject_path, sizeof inject_path, "%s/module.wasm", req_dir);
      if (pn <= 0 || (size_t)pn >= sizeof inject_path) {
        serve_workdir_clean(req_dir);
        return send_error(rq, 500, NULL, "internal error");
      }
      inject_key = "out";
      inject_val = inject_path;
    } else {
      inject_key = "out_dir";
      inject_val = req_dir;
    }
  }

  char *child_in = NULL;
  size_t child_in_len = 0;
  if (!build_tool_call_line(id, tname, args, inject_key, inject_val, &child_in, &child_in_len) ||
      child_in_len > MCP_LINE_MAX_BYTES + 1) {
    free(child_in);
    if (made_dir) serve_workdir_clean(req_dir);
    return send_error(rq, 500, NULL, "internal error");
  }

  char *child_out = NULL;
  size_t child_out_len = 0;
  int ran = serve_child_run(rq->cfg->langc_path, rq->cfg->kit_mode, child_in, child_in_len, rq->cfg->tool_timeout_ms,
                            SERVE_REPLY_MAX, &child_out, &child_out_len);
  free(child_in);
  if (!ran || child_out_len < 2) {
    free(child_out);
    if (made_dir) serve_workdir_clean(req_dir);
    return send_error(rq, 500, NULL, "internal error");
  }

  size_t off = rpc_value_at(child_out, child_out_len, RPC_RESULT);
  if (off == 0) {
    if (made_dir) serve_workdir_clean(req_dir);
    if (direct) {
      reply_rpc_error(rq, child_out, child_out_len);
    } else {
      send_reply(rq, 200, NULL, child_out, child_out_len - 1);
    }
    free(child_out);
    return 0;
  }

  if (has_files) {
    static const char OK_SFX[] = ",\"isError\":false}}\n";
    size_t ok_len = sizeof OK_SFX - 1;
    if (child_out_len >= ok_len && memcmp(child_out + child_out_len - ok_len, OK_SFX, ok_len) == 0) {
      char *packed = NULL;
      size_t packed_len = 0;
      int packed_ok = serve_pack_files(tool, item_name, req_dir, child_out, child_out_len, SERVE_REPLY_MAX, &packed,
                                       &packed_len);
      serve_workdir_clean(req_dir);
      made_dir = 0;
      if (!packed_ok) {
        free(child_out);
        return send_error(rq, 500, NULL, "tool output exceeds reply cap");
      }
      free(child_out);
      child_out = packed;
      child_out_len = packed_len;
      off = rpc_value_at(child_out, child_out_len, RPC_RESULT);
    } else {
      serve_workdir_clean(req_dir);
      made_dir = 0;
    }
  }
  if (made_dir) serve_workdir_clean(req_dir);

  paid = x402_settle_raw(rq->cfg->facilitator_url, payment, pay_len, &offer, &fac, raw_settle, sizeof raw_settle,
                         &raw_len);
  size_t plen = sizeof resp_prefix - 1;
  memcpy(resp_hdr, resp_prefix, plen);
  int enc = paid == X402_PAID && raw_len > 0 &&
            x402_header_encode(raw_settle, raw_len, resp_hdr + plen, sizeof resp_hdr - plen - 2, &b64_len);
  if (paid == X402_REFUSED) {
    reply_402(rq, &offer, refusal_msg(&fac), STATE_SETTLE_FAIL);
  } else if (!enc) {
    reply_upstream(rq, "the facilitator did not settle the payment");
  } else {
    memcpy(resp_hdr + plen + b64_len, "\r\n", 3);
    rq->state = STATE_SETTLED;
    rq->cents = offer.cents;
    if (direct) {
      send_reply(rq, 200, resp_hdr, child_out + off, child_out_len - off - 2);
    } else {
      send_reply(rq, 200, resp_hdr, child_out, child_out_len - 1);
    }
  }
  free(child_out);
  return 0;
}

static int route_mcp(Req *rq, char *body, size_t n) {
  Arena arena;
  Diag diag;
  JsonValue root;
  arena_init(&arena, MCP_PARSE_ARENA_BYTES);
  diag_init(&diag);
  int parsed = json_parse(&arena, body, n, &root, &diag) && root.kind == JSON_OBJECT;
  const char *ver = parsed ? json_get_string(json_member(&root, "jsonrpc")) : NULL;
  const char *method = parsed ? json_get_string(json_member(&root, "method")) : NULL;
  const JsonValue *id = parsed ? json_member(&root, "id") : NULL;
  const JsonValue *params = parsed ? json_member(&root, "params") : NULL;
  int is_call = ver != NULL && strcmp(ver, "2.0") == 0 && method != NULL && strcmp(method, "tools/call") == 0 &&
                id_is_valid(id) && params != NULL && params->kind == JSON_OBJECT;

  if (!is_call) {
    char *out = NULL;
    size_t out_len = 0;
    body[n] = '\n';
    probe_calls = 0;
    probe_expect_out = NULL;
    int ran = run_mcp_line(body, n + 1, probe_run, &out, &out_len);
    if (!ran || probe_calls > 0) {
      send_error(rq, ran ? 400 : 500, NULL, ran ? "one request only" : "internal error");
    } else {
      send_reply(rq, out_len > 0 ? 200 : 202, NULL, out, out_len > 0 ? out_len - 1 : 0);
    }
    free(out);
    arena_release(&arena);
    return 0;
  }

  const char *tname = json_get_string(json_member(params, "name"));
  const JsonValue *args = json_member(params, "arguments");
  if (tname == NULL || (args != NULL && args->kind != JSON_OBJECT)) {
    send_mcp_invalid_params(rq, id);
    arena_release(&arena);
    return 0;
  }
  if (has_forbidden_arg_key(args)) {
    send_mcp_invalid_params(rq, id);
    arena_release(&arena);
    return 0;
  }

  const char *inject_key = inject_key_for_name(tname);
  char *probe_line = NULL;
  size_t probe_len = 0;
  if (!build_tool_call_line(id, tname, args, inject_key, inject_key != NULL ? PROBE_SENTINEL : NULL, &probe_line,
                            &probe_len)) {
    send_error(rq, 500, NULL, "internal error");
    arena_release(&arena);
    return 0;
  }
  char *out = NULL;
  size_t out_len = 0;
  probe_calls = 0;
  probe_path_ok = 0;
  probe_expect_out = inject_key != NULL ? PROBE_SENTINEL : NULL;
  int ran = run_mcp_line(probe_line, probe_len, probe_run, &out, &out_len);
  free(probe_line);
  if (!ran || probe_calls > 1) {
    send_error(rq, ran ? 400 : 500, NULL, ran ? "one request only" : "internal error");
  } else if (probe_calls == 0) {
    send_reply(rq, out_len > 0 ? 200 : 202, NULL, out, out_len > 0 ? out_len - 1 : 0);
  } else if (!probe_path_ok) {
    send_mcp_invalid_params(rq, id);
  } else {
    paid_call(rq, probe_tool, id, args, probe_item_name, 0);
  }
  free(out);
  arena_release(&arena);
  return 0;
}

static int route_tool(Req *rq, int idx, const char *body, size_t n) {
  const char *tname = TOOL_ROUTES[idx] + TOOL_PREFIX_LEN;
  Arena arena;
  Diag diag;
  JsonValue root;
  rq->tool = tname;
  arena_init(&arena, MCP_PARSE_ARENA_BYTES);
  diag_init(&diag);
  if (!json_parse(&arena, body, n, &root, &diag) || root.kind != JSON_OBJECT) {
    arena_release(&arena);
    return send_error(rq, 400, NULL, "the body must be one JSON object");
  }
  if (has_forbidden_arg_key(&root)) {
    arena_release(&arena);
    return send_error(rq, 400, NULL, "host paths are refused");
  }
  const char *inject_key = inject_key_for_name(tname);
  char *probe_line = NULL;
  size_t probe_len = 0;
  if (!build_tool_call_line(NULL, tname, &root, inject_key, inject_key != NULL ? PROBE_SENTINEL : NULL, &probe_line,
                            &probe_len)) {
    arena_release(&arena);
    return send_error(rq, 500, NULL, "internal error");
  }
  char *out = NULL;
  size_t out_len = 0;
  probe_calls = 0;
  probe_path_ok = 0;
  probe_expect_out = inject_key != NULL ? PROBE_SENTINEL : NULL;
  int ran = run_mcp_line(probe_line, probe_len, probe_run, &out, &out_len);
  free(probe_line);
  if (!ran) {
    send_error(rq, 500, NULL, "internal error");
  } else if (probe_calls != 1) {
    reply_rpc_error(rq, out, out_len);
  } else if (!probe_path_ok) {
    send_error(rq, 400, NULL, "host paths are refused");
  } else {
    paid_call(rq, probe_tool, NULL, &root, probe_item_name, 1);
  }
  free(out);
  arena_release(&arena);
  return 0;
}

static int find_route(const char *target, const char **route, int *tool) {
  *tool = -1;
  *route = strcmp(target, ROUTE_HEALTH) == 0 ? ROUTE_HEALTH : NULL;
  if (strcmp(target, ROUTE_MCP) == 0) *route = ROUTE_MCP;
  for (int i = 0; i < X402_TOOL_COUNT && *route == NULL; i++) {
    if (strcmp(target, TOOL_ROUTES[i]) != 0) continue;
    *route = TOOL_ROUTES[i];
    *tool = i;
  }
  return *route != NULL;
}

static int dispatch(Req *rq, const ServeHead *h, const char *rest, size_t rest_len) {
  int tool = -1;
  int st = 0;
  const char *route = NULL;
  if (strcmp(h->method, "GET") == 0) rq->method = "GET";
  if (strcmp(h->method, "POST") == 0) rq->method = "POST";
  rq->unread = h->has_te || (h->has_len ? h->content_len > 0 : rq->method[0] != 'G');
  if (h->has_te) return send_error(rq, 501, NULL, "Transfer-Encoding is not supported");
  if (!find_route(h->target, &route, &tool)) return send_error(rq, 404, NULL, "no such route");
  rq->route = route;
  if (route == ROUTE_HEALTH && rq->method[0] != 'G') return send_error(rq, 405, "Allow: GET\r\n", "use GET");
  if (route != ROUTE_HEALTH && rq->method[0] != 'P') return send_error(rq, 405, "Allow: POST\r\n", "use POST");
  if (route == ROUTE_HEALTH) return send_reply(rq, 200, NULL, HEALTH_BODY, sizeof HEALTH_BODY - 1);
  if (!h->has_len) return send_error(rq, 411, NULL, "Content-Length is necessary");
  if (!serve_http_type_is_json(h)) return send_error(rq, 415, NULL, "Content-Type must be application/json");
  if (h->content_len > (tool < 0 ? SERVE_MCP_BODY_MAX : SERVE_TOOL_BODY_MAX)) {
    return send_error(rq, 413, NULL, "the body is too large");
  }
  char *body = serve_http_read_body(rq->fd, h->content_len, rest, rest_len, rq->read_deadline, &st);
  if (body == NULL && st < 0) return 0;
  if (body == NULL) return send_error(rq, st, NULL, st == 400 ? "the body is short" : "internal error");
  rq->unread = 0;
  rq->sig = h->sig;
  rq->sig_len = h->sig_len;
  if (!serve_normalize_json(body, h->content_len)) {
    free(body);
    return send_error(rq, 400, NULL, "the body is empty or has a NUL byte");
  }
  if (tool < 0) route_mcp(rq, body, h->content_len);
  if (tool >= 0) route_tool(rq, tool, body, h->content_len);
  free(body);
  return 0;
}

int serve_handle_http(int fd, ServeConfig *cfg) {
  static char buf[SERVE_HEAD_MAX];
  Req rq = {fd, cfg, "-", "-", "-", STATE_FREE, 0, 0, 1, NULL, 0, 0};
  ServeHead h;
  size_t len = 0;
  size_t head_len = 0;
  int flags = fcntl(fd, F_GETFL);
  if (flags >= 0) (void)fcntl(fd, F_SETFL, flags | O_NONBLOCK);
  rq.read_deadline = serve_now_ms() + cfg->io_timeout_ms;
  int st = serve_http_read_head(fd, buf, &len, &head_len, rq.read_deadline);
  if (st < 0) return 0;
  if (st == 0) st = serve_http_parse_head(buf, head_len, &h);
  if (st != 0) send_error(&rq, st, NULL, "bad request head");
  if (st == 0) dispatch(&rq, &h, buf + head_len, len - head_len);
  if (rq.status == 0) return 0;
  if (rq.unread) serve_http_drain(fd);
  if (cfg->count_log != NULL) {
    cfg->seq++;
    (void)serve_count_line(cfg->count_log, cfg->seq, rq.method, rq.route, rq.tool, rq.status, rq.state, rq.cents);
  }
  return 1;
}

static volatile sig_atomic_t stop_flag = 0;

static void on_stop(int sig) {
  (void)sig;
  stop_flag = 1;
}

static int serve_usage_fail(const char *msg, const char *val) {
  if (val != NULL) {
    fprintf(stderr, "langc-serve: USAGE: -: %s: %s\n", msg, val);
  } else {
    fprintf(stderr, "langc-serve: USAGE: -: %s\n", msg);
  }
  fputs("usage: langc-serve [--kit] --pay-to ADDR --facilitator URL --network NET\n"
        "       --price-module T1.wasm --price-log LOG --count-log PATH\n"
        "       [--asset ADDR --asset-name TEXT] [--pontoond PATH] [--langc PATH]\n"
        "       [--bind IP] [--port N] [--public-url URL] [--work-dir DIR]\n"
        "       [--tool-timeout SEC] [--max-requests N]\n",
        stderr);
  return 2;
}

static int parse_ulong(const char *s, unsigned long min_v, unsigned long max_v, unsigned long *out) {
  unsigned long v = 0;
  size_t n = strlen(s);
  if (n == 0 || n > 9) return 0;
  for (size_t i = 0; i < n; i++) {
    if (s[i] < '0' || s[i] > '9') return 0;
    v = v * 10 + (unsigned long)(s[i] - '0');
  }
  *out = v;
  return v >= min_v && v <= max_v;
}

static int public_url_copy(const char *s, char *dst) {
  size_t n = strlen(s);
  size_t hstart = strncmp(s, "https://", 8) == 0 ? 8 : 7;
  if (n > SERVE_URL_MAX || (strncmp(s, "http://", 7) != 0 && strncmp(s, "https://", 8) != 0)) return 0;
  for (size_t i = 0; i < n; i++) {
    int alnum = (s[i] >= 'a' && s[i] <= 'z') || (s[i] >= 'A' && s[i] <= 'Z') || (s[i] >= '0' && s[i] <= '9');
    if (!alnum && strchr("-._~/:", s[i]) == NULL) return 0;
  }
  while (n > hstart && s[n - 1] == '/') n--;
  const char *host = s + hstart;
  size_t host_len = strcspn(host, ":/");
  if (host_len == 0) return 0;
  const char *port = host + host_len;
  if (*port == ':') {
    port++;
    if (*port < '0' || *port > '9') return 0;
    char *end;
    unsigned long value = strtoul(port, &end, 10);
    if (value == 0 || value > 65535 || (*end != '\0' && *end != '/')) return 0;
  }
  memcpy(dst, s, n);
  dst[n] = '\0';
  return 1;
}

enum {
  OPT_PAY_TO,
  OPT_FACILITATOR,
  OPT_NETWORK,
  OPT_ASSET,
  OPT_ASSET_NAME,
  OPT_PRICE_MOD,
  OPT_PRICE_LOG,
  OPT_COUNT_LOG,
  OPT_PONTOOND,
  OPT_LANGC,
  OPT_BIND,
  OPT_PORT,
  OPT_PUBLIC_URL,
  OPT_WORK_DIR,
  OPT_TOOL_TIMEOUT,
  OPT_MAX_REQS,
  OPT_COUNT
};

static const char *const OPT_NAMES[OPT_COUNT] = {
  "--pay-to",     "--facilitator", "--network",   "--asset",      "--asset-name", "--price-module",
  "--price-log",  "--count-log",   "--pontoond",  "--langc",      "--bind",       "--port",
  "--public-url", "--work-dir",    "--tool-timeout", "--max-requests"};

static int parse_args(int argc, char **argv, const char **val, int *kit) {
  int seen_kit = 0;
  for (int i = 1; i < argc; i++) {
    if (strcmp(argv[i], "--kit") == 0) {
      if (seen_kit) return 0;
      seen_kit = 1;
      *kit = 1;
      continue;
    }
    int k = 0;
    while (k < OPT_COUNT && strcmp(argv[i], OPT_NAMES[k]) != 0) k++;
    if (k == OPT_COUNT || i + 1 >= argc || val[k] != NULL) return 0;
    val[k] = argv[++i];
  }
  return 1;
}

static int open_listener(const char *bind_ip, unsigned long *port) {
  struct sockaddr_in addr;
  socklen_t alen = sizeof addr;
  int one = 1;
  memset(&addr, 0, sizeof addr);
  addr.sin_family = AF_INET;
  addr.sin_port = htons((unsigned short)*port);
  if (inet_pton(AF_INET, bind_ip, &addr.sin_addr) != 1) return -1;
  int fd = socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) return -1;
  int flags = fcntl(fd, F_GETFL);
  int ok = setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one) == 0 && flags >= 0 &&
           fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0 && bind(fd, (struct sockaddr *)&addr, sizeof addr) == 0 &&
           listen(fd, 16) == 0 && getsockname(fd, (struct sockaddr *)&addr, &alen) == 0;
  if (!ok) {
    close(fd);
    return -1;
  }
  *port = ntohs(addr.sin_port);
  return fd;
}

static int serve_loop(int lfd, ServeConfig *cfg, unsigned long max_requests) {
  unsigned long served = 0;
  while (!stop_flag && (max_requests == 0 || served < max_requests)) {
    struct pollfd p = {lfd, POLLIN, 0};
    int rc = poll(&p, 1, 200);
    if (rc < 0 && errno != EINTR) return 2;
    if (rc <= 0) continue;
    int fd = accept(lfd, NULL, NULL);
    if (fd < 0) continue;
    served += (unsigned long)serve_handle_http(fd, cfg);
    close(fd);
  }
  return 0;
}

static const char *offer_err_msg(X402OfferStatus st) {
  switch (st) {
    case X402_OFFER_OK: return "ok";
    case X402_OFFER_BAD_INPUT: return "invalid offer input";
    case X402_OFFER_BAD_PAY_TO: return "the pay-to address must be 0x and 40 hex digits";
    case X402_OFFER_BAD_CENTS: return "price out of range";
    case X402_OFFER_ASSET_NEEDED: return "--asset and --asset-name are necessary for base";
    case X402_OFFER_ASSET_FIXED: return "--asset and --asset-name are refused for base-sepolia";
    case X402_OFFER_BAD_ASSET: return "--asset must be 0x and 40 hex digits";
    case X402_OFFER_BAD_ASSET_NAME: return "--asset-name must be 1 to 64 bytes of printable ASCII";
  }
  return "invalid offer";
}

int main(int argc, char **argv) {
  static char public_url[SERVE_URL_MAX + 1];
  static char def_langc[PRICES_PATH_MAX];
  static char def_price_bin[PRICES_PATH_MAX];
  const char *val[OPT_COUNT];
  ServeConfig cfg;
  X402Offer probe_offer;
  struct sigaction sa;
  struct in_addr ip_probe;
  struct stat st;
  char err[160];
  unsigned long port = 8080;
  unsigned long timeout_sec = SERVE_TOOL_TIMEOUT_DEFAULT_SEC;
  unsigned long max_requests = 0;
  int kit = 0;
  memset(val, 0, sizeof val);
  memset(&cfg, 0, sizeof cfg);
  if (!parse_args(argc, argv, val, &kit)) return serve_usage_fail("invalid option", NULL);

  const char *pay_to = val[OPT_PAY_TO] != NULL ? val[OPT_PAY_TO] : getenv("PONTOON_PAY_TO");
  const char *fac = val[OPT_FACILITATOR] != NULL ? val[OPT_FACILITATOR] : getenv("PONTOON_FACILITATOR_URL");
  const char *net = val[OPT_NETWORK];
  const char *bind_ip = val[OPT_BIND] != NULL ? val[OPT_BIND] : "127.0.0.1";
  const char *work_dir = val[OPT_WORK_DIR] != NULL ? val[OPT_WORK_DIR] : getenv("TMPDIR");
  if (work_dir == NULL || work_dir[0] == '\0') work_dir = "/tmp";

  if (pay_to == NULL || pay_to[0] == '\0') return serve_usage_fail("--pay-to or PONTOON_PAY_TO is necessary", NULL);
  if (!x402_address_ok(pay_to)) return serve_usage_fail("the pay-to address must be 0x and 40 hex digits", pay_to);
  if (fac == NULL || fac[0] == '\0') return serve_usage_fail("--facilitator or PONTOON_FACILITATOR_URL is necessary", NULL);
  if (!x402_facilitator_url_ok(fac)) return serve_usage_fail("--facilitator must be an http:// or https:// base URL", fac);
  if (net == NULL || net[0] == '\0') return serve_usage_fail("--network is necessary", NULL);
  cfg.network = x402_network_find(net);
  if (cfg.network == NULL) return serve_usage_fail("unknown --network", net);
  X402OfferStatus ost = x402_offer_init(&probe_offer, cfg.network, x402_tool_at(0), pay_to, 1, val[OPT_ASSET],
                                        val[OPT_ASSET_NAME]);
  if (ost != X402_OFFER_OK) return serve_usage_fail(offer_err_msg(ost), NULL);
  if (val[OPT_PRICE_MOD] == NULL || val[OPT_PRICE_MOD][0] == '\0') return serve_usage_fail("--price-module is necessary", NULL);
  if (val[OPT_PRICE_LOG] == NULL || val[OPT_PRICE_LOG][0] == '\0') return serve_usage_fail("--price-log is necessary", NULL);
  if (val[OPT_COUNT_LOG] == NULL || val[OPT_COUNT_LOG][0] == '\0') return serve_usage_fail("--count-log is necessary", NULL);
  if (inet_pton(AF_INET, bind_ip, &ip_probe) != 1) return serve_usage_fail("--bind must be an IPv4 address", bind_ip);
  if (val[OPT_PORT] != NULL && !parse_ulong(val[OPT_PORT], 0, 65535, &port)) {
    return serve_usage_fail("--port must be 0 to 65535", val[OPT_PORT]);
  }
  if (val[OPT_TOOL_TIMEOUT] != NULL && !parse_ulong(val[OPT_TOOL_TIMEOUT], 1, SERVE_TOOL_TIMEOUT_MAX_SEC, &timeout_sec)) {
    return serve_usage_fail("--tool-timeout must be 1 to 300", val[OPT_TOOL_TIMEOUT]);
  }
  if (val[OPT_MAX_REQS] != NULL && !parse_ulong(val[OPT_MAX_REQS], 0, 999999999UL, &max_requests)) {
    return serve_usage_fail("--max-requests must be a decimal count", val[OPT_MAX_REQS]);
  }
  if (val[OPT_PUBLIC_URL] != NULL && !public_url_copy(val[OPT_PUBLIC_URL], public_url)) {
    return serve_usage_fail("--public-url must be an http:// or https:// base URL", val[OPT_PUBLIC_URL]);
  }

  if ((val[OPT_LANGC] == NULL && !serve_sibling_path(argv[0], "langc", def_langc, sizeof def_langc)) ||
      (val[OPT_PONTOOND] == NULL && !serve_sibling_path(argv[0], "pontoond", def_price_bin, sizeof def_price_bin))) {
    return serve_usage_fail("cannot locate sibling binaries", argv[0]);
  }
  const char *langc_path = val[OPT_LANGC] != NULL ? val[OPT_LANGC] : def_langc;
  const char *price_bin = val[OPT_PONTOOND] != NULL ? val[OPT_PONTOOND] : def_price_bin;
  if (access(langc_path, X_OK) != 0) return serve_usage_fail("cannot run --langc", langc_path);
  if (stat(work_dir, &st) != 0 || !S_ISDIR(st.st_mode) || access(work_dir, W_OK | X_OK) != 0) {
    return serve_usage_fail("cannot use --work-dir", work_dir);
  }
  if (!prices_cache_init(&cfg.prices, price_bin, val[OPT_PRICE_MOD], val[OPT_PRICE_LOG], err, sizeof err)) {
    return serve_usage_fail("cannot load governed prices", err[0] != '\0' ? err : val[OPT_PRICE_LOG]);
  }
  if (signal(SIGPIPE, SIG_IGN) == SIG_ERR) return serve_usage_fail("cannot ignore SIGPIPE", NULL);

  int log_fd = open(val[OPT_COUNT_LOG], O_WRONLY | O_APPEND | O_CREAT, 0644);
  cfg.count_log = log_fd >= 0 ? fdopen(log_fd, "a") : NULL;
  if (cfg.count_log == NULL) {
    if (log_fd >= 0) close(log_fd);
    return serve_usage_fail("cannot open --count-log", val[OPT_COUNT_LOG]);
  }
  int lfd = open_listener(bind_ip, &port);
  if (lfd < 0) {
    fclose(cfg.count_log);
    return serve_usage_fail("cannot listen on --bind", bind_ip);
  }
  if (val[OPT_PUBLIC_URL] == NULL) snprintf(public_url, sizeof public_url, "http://%s:%lu", bind_ip, port);

  stop_flag = 0;
  memset(&sa, 0, sizeof sa);
  sa.sa_handler = on_stop;
  sigemptyset(&sa.sa_mask);
  if (sigaction(SIGTERM, &sa, NULL) != 0 || sigaction(SIGINT, &sa, NULL) != 0) {
    close(lfd);
    fclose(cfg.count_log);
    return serve_usage_fail("cannot install signal handlers", NULL);
  }

  cfg.pay_to = pay_to;
  cfg.facilitator_url = fac;
  cfg.asset = val[OPT_ASSET];
  cfg.asset_name = val[OPT_ASSET_NAME];
  cfg.public_url = public_url;
  cfg.langc_path = langc_path;
  cfg.work_dir = work_dir;
  cfg.kit_mode = kit;
  cfg.io_timeout_ms = SERVE_IO_TIMEOUT_MS;
  cfg.tool_timeout_ms = (int)(timeout_sec * 1000UL);

  printf("listening http://%s:%lu\n", bind_ip, port);
  int exit_rc = fflush(stdout) == 0 ? serve_loop(lfd, &cfg, max_requests) : 2;
  close(lfd);
  if (fclose(cfg.count_log) != 0) exit_rc = 2;
  return exit_rc;
}
