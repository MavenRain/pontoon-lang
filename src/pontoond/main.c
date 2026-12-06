/* CLI driver for pontoon-lang S11 (pontoond).
 * Subcommands:
 *   pontoond call [--limit N] [--stats] MODULE.wasm ENTRY [ARGS...] [at:B:W,...] [out:N]
 *   pontoond call [--limit N] [--stats] MODULE.wasm -
 *   pontoond replay [--json] [--limit N] [--stats] [--step] MODULE.wasm LOG.txt
 *   pontoond check MODULE.wasm
 *   pontoond member MODULE.wasm PLAN --id I --n N --bind HOST:PORT ... */
#include "member.h"
#include "replay.h"
#include "wasm_interp.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static uint64_t clock_us(void) {
  clock_t c = clock();
  return c == (clock_t)-1 ? 0u : (uint64_t)((double)c * 1000000.0 / (double)CLOCKS_PER_SEC);
}

static unsigned char *read_file_all(const char *path, size_t *len_out) {
  FILE *f = fopen(path, "rb");
  unsigned char *buf = NULL; size_t len = 0u, cap = 0u, got;
  if (f == NULL) return NULL;
  for (;;) {
    if (len == cap) {
      size_t nc; unsigned char *nb;
      if (cap > SIZE_MAX / 2u) { free(buf); fclose(f); return NULL; }
      nc = cap == 0u ? 65536u : cap * 2u;
      nb = realloc(buf, nc);
      if (nb == NULL) { free(buf); fclose(f); return NULL; }
      buf = nb; cap = nc;
    }
    got = fread(buf + len, 1u, cap - len, f);
    len += got;
    if (got == 0u) { if (ferror(f)) { free(buf); fclose(f); return NULL; } break; }
  }
  fclose(f); *len_out = len;
  return buf;
}

static int apply_at_arg(WasmInstance *inst, const char *tok, char *eb, size_t ec) {
  const char *p = tok + 3, *colon = strchr(p, ':');
  char tmp[64]; size_t olen, wlen = 0u, wcap = 0u;
  uint64_t off = 0u, *words = NULL; WasmErr err;
  if (colon == NULL) { snprintf(eb, ec, "bad at: argument"); return 0; }
  olen = (size_t)(colon - p);
  if (olen == 0u || olen >= sizeof tmp) { snprintf(eb, ec, "bad at: offset"); return 0; }
  memcpy(tmp, p, olen); tmp[olen] = '\0';
  if (!replay_parse_u64(tmp, &off)) { snprintf(eb, ec, "invalid at: offset"); return 0; }
  p = colon + 1;
  if (*p == '\0') { snprintf(eb, ec, "empty at: word list"); return 0; }
  for (;;) {
    const char *cm = strchr(p, ',');
    size_t tl = cm == NULL ? strlen(p) : (size_t)(cm - p);
    uint64_t val = 0u;
    if (tl == 0u || tl >= sizeof tmp) { free(words); snprintf(eb, ec, "bad word in at:"); return 0; }
    memcpy(tmp, p, tl); tmp[tl] = '\0';
    if (!replay_parse_u64(tmp, &val)) { free(words); snprintf(eb, ec, "bad u64 in at:"); return 0; }
    if (wlen == wcap) {
      size_t nc; uint64_t *nb;
      if (wcap > SIZE_MAX / (2u * sizeof *nb)) { free(words); snprintf(eb, ec, "out of memory"); return 0; }
      nc = wcap == 0u ? 64u : wcap * 2u;
      nb = realloc(words, nc * sizeof *nb);
      if (nb == NULL) { free(words); snprintf(eb, ec, "out of memory"); return 0; }
      words = nb; wcap = nc;
    }
    words[wlen++] = val;
    if (cm == NULL) break;
    p = cm + 1;
  }
  err = wasm_mem_write_u64s(inst, off, words, wlen);
  free(words);
  if (err != WASM_OK) { snprintf(eb, ec, "at: write failed: %s", wasm_err_str(err)); return 0; }
  return 1;
}

static int run_one_call(WasmModule *m, WasmInstance *inst, char **toks, size_t ntok,
                        uint64_t step_limit, int show_stats, uint64_t *tot_us, uint64_t *tot_st) {
  const char *entry = toks[0];
  uint32_t fidx = 0u, pcnt = 0u, rcnt = 0u, argc = 0u;
  int has_out = 0;
  uint64_t out_n = 0u, res = 0u, t0, dt, argv[1024];
  size_t end_i = ntok, i;
  WasmStats st; WasmErr err; char eb[128];

  if (!wasm_find_export_func(m, entry, &fidx, &pcnt, &rcnt)) {
    fprintf(stderr, "pontoond: no exported entry '%s'\n", entry); return 0;
  }
  if (ntok > 1u && strncmp(toks[ntok - 1u], "out:", 4u) == 0) {
    if (!replay_parse_u64(toks[ntok - 1u] + 4, &out_n) || out_n > 64u) {
      fprintf(stderr, "pontoond: bad out: token '%s'\n", toks[ntok - 1u]); return 0;
    }
    has_out = 1; end_i = ntok - 1u;
  }
  for (i = 1u; i < end_i; i++) {
    if (strncmp(toks[i], "at:", 3u) == 0) {
      if (!apply_at_arg(inst, toks[i], eb, sizeof eb)) { fprintf(stderr, "pontoond: %s\n", eb); return 0; }
    } else if (argc >= 1024u) {
      fputs("pontoond: too many arguments (max 1024)\n", stderr); return 0;
    } else if (!replay_parse_u64(toks[i], &argv[argc++])) {
      fprintf(stderr, "pontoond: bad argument '%s'\n", toks[i]); return 0;
    }
  }
  memset(&st, 0, sizeof st); eb[0] = '\0';
  t0 = clock_us();
  err = wasm_call(inst, fidx, argv, argc, step_limit, &res, &st, eb, sizeof eb);
  dt = clock_us() - t0; *tot_us += dt; *tot_st += st.steps;
  if (show_stats)
    fprintf(stderr, "STATS %s err=%s steps=%llu call_depth=%u vstack=%u lstack=%u ctrl=%u exec_us=%llu\n",
            entry, wasm_err_str(err), (unsigned long long)st.steps, st.max_call_depth,
            st.max_vstack, st.max_lstack, st.max_ctrl_depth, (unsigned long long)dt);
  if (wasm_err_is_trap(err)) { puts("trap"); fflush(stdout); return 1; }
  if (err != WASM_OK) {
    fprintf(stderr, "pontoond: call %s failed: %s (%s)\n", entry, wasm_err_str(err), eb); return 0;
  }
  if (has_out && res == 0u && out_n > 0u) {
    uint64_t outs[64]; size_t k;
    if ((err = wasm_mem_read_u64s(inst, 0u, outs, (size_t)out_n)) != WASM_OK) {
      fprintf(stderr, "pontoond: out: read failed: %s\n", wasm_err_str(err)); return 0;
    }
    printf("%llu", (unsigned long long)res);
    for (k = 0u; k < (size_t)out_n; k++) printf(" %llu", (unsigned long long)outs[k]);
    putchar('\n');
  } else printf("%llu\n", (unsigned long long)res);
  fflush(stdout);
  return 1;
}

static int run_stdin_batch(WasmModule *m, WasmInstance *inst, uint64_t step_limit, int show_stats,
                           uint64_t *tot_us, uint64_t *tot_st, uint64_t *calls) {
  char **toks = NULL; size_t tcap = 0u; ReplayLineError line_err;
  for (;;) {
    char *line = replay_read_line(stdin, &line_err), *p;
    size_t ntok = 0u;
    if (line == NULL) break;
    for (p = line; *p != '\0'; ) {
      while (*p == ' ' || *p == '\t') p++;
      if (*p == '\0') break;
      if (ntok == tcap) {
        size_t nc; char **nb;
        if (tcap > SIZE_MAX / (2u * sizeof *nb)) { free(line); free(toks); return 0; }
        nc = tcap == 0u ? 64u : tcap * 2u;
        nb = realloc(toks, nc * sizeof *nb);
        if (nb == NULL) { free(line); free(toks); return 0; }
        toks = nb; tcap = nc;
      }
      toks[ntok++] = p;
      while (*p != '\0' && *p != ' ' && *p != '\t') p++;
      if (*p != '\0') *p++ = '\0';
    }
    if (ntok > 0u) {
      (*calls)++;
      if (!run_one_call(m, inst, toks, ntok, step_limit, show_stats, tot_us, tot_st)) {
        free(line); free(toks); return 0;
      }
    }
    free(line);
  }
  free(toks);
  if (line_err == REPLAY_LINE_OK) return 1;
  fprintf(stderr, "pontoond: %s\n", replay_line_error(line_err));
  return 0;
}

static int parse_opts(int argc, char **argv, int allow_replay, ReplayOpts *opts, int *json_out, int *idx) {
  int i = 2;
  opts->force_step = 0; opts->show_stats = 0; opts->step_limit = WASM_STEP_LIMIT_DEFAULT;
  if (json_out != NULL) *json_out = 0;
  while (i < argc && argv[i][0] == '-' && argv[i][1] != '\0') {
    if (strcmp(argv[i], "--stats") == 0) { opts->show_stats = 1; i++; }
    else if (allow_replay && strcmp(argv[i], "--step") == 0) { opts->force_step = 1; i++; }
    else if (allow_replay && json_out != NULL && strcmp(argv[i], "--json") == 0) { *json_out = 1; i++; }
    else if (strcmp(argv[i], "--limit") == 0 && i + 1 < argc) {
      if (!replay_parse_u64(argv[i + 1], &opts->step_limit)) {
        fputs("pontoond: bad --limit value\n", stderr); return 0;
      }
      i += 2;
    } else { fprintf(stderr, "pontoond: unknown option '%s'\n", argv[i]); return 0; }
  }
  *idx = i;
  return 1;
}

static int load_mod(const char *path, WasmModule **out, int fail_rc, char *eb, size_t ec) {
  size_t len = 0u;
  unsigned char *bytes = read_file_all(path, &len);
  WasmErr err;
  if (bytes == NULL) { fprintf(stderr, "pontoond: cannot read '%s'\n", path); return 2; }
  eb[0] = '\0'; err = wasm_module_load(bytes, len, out, eb, ec); free(bytes);
  if (err != WASM_OK) {
    fprintf(stderr, "pontoond: load %s failed: %s (%s)\n", path, wasm_err_str(err), eb);
    return fail_rc;
  }
  return 0;
}

static int cmd_check(int argc, char **argv) {
  WasmModule *mod = NULL; WasmInfo info; uint32_t mc = 0u; char eb[128]; int rc; WasmErr err;
  if (argc != 3) { fputs("usage: pontoond check MODULE.wasm\n", stderr); return 2; }
  if ((rc = load_mod(argv[2], &mod, 1, eb, sizeof eb)) != 0) return rc;
  if ((err = wasm_module_validate_all(mod, &mc, eb, sizeof eb)) != WASM_OK) {
    fprintf(stderr, "pontoond: validate %s failed: %s (%s)\n", argv[2], wasm_err_str(err), eb);
    wasm_module_free(mod); return 1;
  }
  wasm_module_info(mod, &info);
  printf("ok funcs=%u exports=%u globals=%u pages=%u max_ctrl=%u\n",
         info.func_count, info.export_count, info.global_count, info.mem_pages, mc);
  wasm_module_free(mod);
  return 0;
}

static int cmd_call(int argc, char **argv) {
  int i = 2, ok; ReplayOpts opts;
  uint64_t t0, load_us, tot_us = 0u, tot_st = 0u, calls = 0u;
  WasmModule *mod = NULL; WasmInstance *inst = NULL; char eb[128]; WasmErr err;
  if (!parse_opts(argc, argv, 0, &opts, NULL, &i)) return 2;
  if (i + 1 >= argc) {
    fputs("usage: pontoond call [--limit N] [--stats] MODULE.wasm ENTRY [ARGS...] | MODULE.wasm -\n", stderr);
    return 2;
  }
  t0 = clock_us();
  if (load_mod(argv[i], &mod, 2, eb, sizeof eb) != 0) return 2;
  eb[0] = '\0';
  if ((err = wasm_module_validate_all(mod, NULL, eb, sizeof eb)) != WASM_OK) {
    fprintf(stderr, "pontoond: validate %s failed: %s (%s)\n", argv[i], wasm_err_str(err), eb);
    wasm_module_free(mod); return 2;
  }
  i++;
  if ((err = wasm_instance_new(mod, &inst)) != WASM_OK) {
    fprintf(stderr, "pontoond: instance failed: %s\n", wasm_err_str(err));
    wasm_module_free(mod); return 2;
  }
  load_us = clock_us() - t0;
  if (strcmp(argv[i], "-") == 0) {
    if (i + 1 != argc) {
      fputs("pontoond: unexpected arguments after '-'\n", stderr);
      wasm_instance_free(inst); wasm_module_free(mod); return 2;
    }
    ok = run_stdin_batch(mod, inst, opts.step_limit, opts.show_stats, &tot_us, &tot_st, &calls);
  } else {
    calls = 1u;
    ok = run_one_call(mod, inst, &argv[i], (size_t)(argc - i), opts.step_limit, opts.show_stats, &tot_us, &tot_st);
  }
  if (opts.show_stats)
    fprintf(stderr, "TOTAL calls=%llu load_us=%llu exec_us=%llu steps=%llu\n",
            (unsigned long long)calls, (unsigned long long)load_us,
            (unsigned long long)tot_us, (unsigned long long)tot_st);
  wasm_instance_free(inst); wasm_module_free(mod);
  return ok ? 0 : 2;
}

static int cmd_replay(int argc, char **argv) {
  int i = 2, want_json = 0; ReplayOpts opts; ReplaySummary s; uint64_t why = 0u;
  WasmModule *mod = NULL; WasmInstance *inst = NULL; char eb[256]; WasmErr err; ReplayStatus st;
  if (!parse_opts(argc, argv, 1, &opts, &want_json, &i)) return 2;
  if (i + 2 != argc) {
    fputs("usage: pontoond replay [--json] [--limit N] [--stats] [--step] MODULE.wasm LOG.txt\n", stderr);
    return 2;
  }
  if (load_mod(argv[i], &mod, 2, eb, sizeof eb) != 0) return 2;
  eb[0] = '\0';
  if ((err = wasm_module_validate_all(mod, NULL, eb, sizeof eb)) != WASM_OK) {
    fprintf(stderr, "pontoond: validate %s failed: %s (%s)\n", argv[i], wasm_err_str(err), eb);
    wasm_module_free(mod); return 2;
  }
  if ((err = wasm_instance_new(mod, &inst)) != WASM_OK) {
    fprintf(stderr, "pontoond: instance failed: %s\n", wasm_err_str(err));
    wasm_module_free(mod); return 2;
  }
  eb[0] = '\0';
  if (want_json) {
    ReplayReport rep;
    st = replay_run_report(mod, inst, argv[i + 1], &opts, &rep, eb, sizeof eb);
    wasm_instance_free(inst); wasm_module_free(mod);
    if (st == REPLAY_ERROR) { fprintf(stderr, "pontoond: %s\n", eb); return 2; }
    if (!replay_write_json(stdout, &rep)) {
      replay_report_free(&rep);
      fputs("pontoond: cannot write JSON report\n", stderr);
      return 2;
    }
    replay_report_free(&rep);
    return st == REPLAY_ACCEPT ? 0 : 1;
  }
  memset(&s, 0, sizeof s);
  st = replay_run_file(mod, inst, argv[i + 1], &opts, &s, &why, eb, sizeof eb);
  wasm_instance_free(inst); wasm_module_free(mod);
  switch (st) {
    case REPLAY_ACCEPT:
      printf("accept at=%llu pools=%llu moves=%llu nf=%llu hold=%llu pay=%llu rel=%llu "
             "pool_asset=%llu pool_credit=%llu pool_shares=%llu hold_shares=%llu "
             "pay_asset=%llu pay_credit=%llu rel_amount=%llu\n",
             (unsigned long long)s.at, (unsigned long long)s.pools, (unsigned long long)s.moves,
             (unsigned long long)s.nf, (unsigned long long)s.hold, (unsigned long long)s.pay,
             (unsigned long long)s.rel, (unsigned long long)s.pool_asset,
             (unsigned long long)s.pool_credit, (unsigned long long)s.pool_shares,
             (unsigned long long)s.hold_shares, (unsigned long long)s.pay_asset,
             (unsigned long long)s.pay_credit, (unsigned long long)s.rel_amount);
      return 0;
    case REPLAY_REJECT: printf("reject %s\n", replay_reason_str(why)); return 1;
    case REPLAY_ERROR: fprintf(stderr, "pontoond: %s\n", eb); return 2;
  }
  return 2;
}

int main(int argc, char **argv) {
  if (argc < 2) { fputs("usage: pontoond <call|replay|check|member> ...\n", stderr); return 2; }
  if (strcmp(argv[1], "call") == 0) return cmd_call(argc, argv);
  if (strcmp(argv[1], "replay") == 0) return cmd_replay(argc, argv);
  if (strcmp(argv[1], "check") == 0) return cmd_check(argc, argv);
  if (strcmp(argv[1], "member") == 0) return cmd_member(argc, argv);
  fprintf(stderr, "pontoond: unknown subcommand '%s'\n", argv[1]);
  return 2;
}
