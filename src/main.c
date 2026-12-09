/* The langc command line. SHARED by the tcc kits.
   Exit 0: ok. Exit 1: the program is refused. Exit 2: usage or IO. */
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "front/check.h"
#include "front/fmt.h"
#include "front/front.h"
#include "front/json.h"
#include "front/lower.h"
#include "front/plantab.h"
#include "front/t2.h"
#include "front/t3.h"
#include "front/t4.h"
#include "mcp.h"
#include "target.h"

#define ARENA_LIMIT_BYTES ((size_t)1 << 31)

typedef enum {
  CMD_CHECK,
  CMD_EVAL,
  CMD_IR,
  CMD_ABI,
  CMD_BUILD,
  CMD_FMT,
  CMD_REPORT,
  CMD_T2,
  CMD_T3,
  CMD_T4,
  CMD_EXPLAIN,
  CMD_BASE,
  CMD_LAW,
  CMD_MCP,
} Command;

typedef struct {
  Command command;
  const char *prog_path;
  const char *source; /* inline program text (S16a, Q-S16-3 (a)) */
  size_t source_len;
  const char *entry;
  char *const *args; /* argv, or the arguments of the MCP eval tool */
  int arg_count;
  const char *out_path;
  uint32_t depth_bound;
  int runtime;
  int json;
  int fmt_check; /* fmt --check (S9, Q-S9-4 (a)) */
  CheckMode mode; /* orbit-lang S3: --kit selects the kit mode */
  const char *code; /* explain CODE (S16a, Q-S16-4 (a)) */
  const char *law; /* law ID (S16a, Q-S16-4 (a)) */
  FILE *out; /* stdout, or the output of an MCP tool */
  FILE *err; /* stderr, or the error output of an MCP tool */
} Options;

static const struct {
  const char *word;
  Command command;
} COMMANDS[] = {
  {"check", CMD_CHECK},
  {"eval", CMD_EVAL},
  {"ir", CMD_IR},
  {"abi", CMD_ABI},
  {"build", CMD_BUILD},
  {"fmt", CMD_FMT},
  {"report", CMD_REPORT},
  {"t2", CMD_T2},
  {"t3", CMD_T3},
  {"t4", CMD_T4},
  {"explain", CMD_EXPLAIN},
  {"base", CMD_BASE},
  {"law", CMD_LAW},
  {"mcp", CMD_MCP},
};

static int usage(FILE *err) {
  fputs("usage: langc [--kit] check [--json] PROG\n"
        "       langc [--kit] eval PROG NAME [ARGS...]\n"
        "       langc [--kit] ir PROG\n"
        "       langc [--kit] abi PROG [--text]\n"
        "       langc [--kit] build PROG -o OUT [--runtime]\n"
        "       langc fmt [--check] PROG\n"
        "       langc [--kit] report PROG\n"
        "       langc [--kit] t2 [-o DIR] NAME PROG\n"
        "       langc [--kit] t3 [-o DIR] [--depth-bound N] NAME PROG\n"
        "       langc [--kit] t4 [-o DIR] NAME PROG\n"
        "       langc explain CODE\n"
        "       langc base\n"
        "       langc law ID\n"
        "       langc [--kit] mcp\n"
        "       langc [--kit] serve [OPTIONS]\n"
        "--kit: the kit mode, the trusted test scope of the kit gate\n", err);
  return 2;
}

static int find_command(const char *word, Command *out) {
  for (size_t i = 0; i < sizeof COMMANDS / sizeof COMMANDS[0]; i++) {
    if (strcmp(COMMANDS[i].word, word) == 0) {
      *out = COMMANDS[i].command;
      return 1;
    }
  }
  return 0;
}

static int parse_build_options(int argc, char **argv, Options *opt, Diag *diag) {
  for (int i = 3; i < argc; i++) {
    int is_out = strcmp(argv[i], "-o") == 0 && i + 1 < argc;
    int is_runtime = strcmp(argv[i], "--runtime") == 0;
    if (!is_out && !is_runtime) return diag_fail(diag, "USAGE", NULL, "unknown build argument '%s'", argv[i]);
    opt->out_path = is_out ? argv[i + 1] : opt->out_path;
    opt->runtime |= is_runtime;
    i += is_out;
  }
  return opt->out_path != NULL ? 1 : diag_fail(diag, "USAGE", NULL, "build needs -o OUT");
}

static int parse_options(int argc, char **argv, Options *opt, Diag *diag) {
  memset(opt, 0, sizeof *opt);
  /* base and mcp take no arguments (S16a, Q-S16-4 (a), Q-S16-1 (a)). */
  if (argc < 2 || !find_command(argv[1], &opt->command) ||
      (argc < 3 && opt->command != CMD_BASE && opt->command != CMD_MCP)) {
    return diag_fail(diag, "USAGE", NULL, "expected a command and a program path");
  }
  opt->prog_path = argc >= 3 ? argv[2] : NULL;
  switch (opt->command) {
    case CMD_CHECK:
      /* check --json PROG (S9, Q-S9-3 (a)): the json_check line. */
      opt->json = strcmp(argv[2], "--json") == 0;
      if (opt->json && argc < 4) return diag_fail(diag, "USAGE", NULL, "check --json needs a program path");
      opt->prog_path = argv[2 + opt->json];
      return argc == 3 + opt->json ? 1 : diag_fail(diag, "USAGE", NULL, "too many arguments");
    case CMD_IR:
    case CMD_REPORT:
      return argc == 3 ? 1 : diag_fail(diag, "USAGE", NULL, "too many arguments");
    case CMD_ABI:
      /* The JSON ABI is the default; --text gives the C-K4-16 lines (C-c7-1). */
      opt->json = argc == 3;
      return argc == 3 || (argc == 4 && strcmp(argv[3], "--text") == 0) ? 1
        : diag_fail(diag, "USAGE", NULL, "abi takes only --text after the program");
    case CMD_EVAL:
      if (argc < 4) return diag_fail(diag, "USAGE", NULL, "eval needs a definition name");
      opt->entry = argv[3];
      opt->args = argv + 4;
      opt->arg_count = argc - 4;
      return 1;
    case CMD_BUILD:
      return parse_build_options(argc, argv, opt, diag);
    case CMD_FMT:
      /* fmt [--check] PROG (S9, Q-S9-4 (a)), or fmt PROG --check as in
         barter-lang. */
      opt->fmt_check = strcmp(argv[2], "--check") == 0;
      if (opt->fmt_check && argc < 4) return diag_fail(diag, "USAGE", NULL, "fmt --check needs a program path");
      opt->prog_path = argv[2 + opt->fmt_check];
      if (!opt->fmt_check && argc == 4 && strcmp(argv[3], "--check") == 0) opt->fmt_check = 1;
      return argc == 3 + opt->fmt_check ? 1 : diag_fail(diag, "USAGE", NULL, "fmt takes only --check and a program path");
    case CMD_T2: {
      /* langc [--kit] t2 [-o DIR] NAME PROG (S13, Q-S13-1 (a)). */
      int has_out = strcmp(argv[2], "-o") == 0;
      if (has_out) {
        if (argc < 6) return diag_fail(diag, "USAGE", NULL, "t2 -o DIR needs a relation name and a program path");
        if (argc > 6) return diag_fail(diag, "USAGE", NULL, "too many arguments");
        if (argv[3][0] == '\0') return diag_fail(diag, "USAGE", NULL, "t2 -o needs a non-empty directory");
        opt->out_path = argv[3];
        opt->entry = argv[4];
        opt->prog_path = argv[5];
      } else {
        if (argc < 4) return diag_fail(diag, "USAGE", NULL, "t2 needs a relation name and a program path");
        if (argc > 4) return diag_fail(diag, "USAGE", NULL, "too many arguments");
        opt->entry = argv[2];
        opt->prog_path = argv[3];
      }
      if (!t2_find_relation(opt->entry)) return diag_fail(diag, "USAGE", NULL, "unknown t2 relation '%s'", opt->entry);
      return 1;
    }
    case CMD_T3: {
      /* langc [--kit] t3 [-o DIR] [--depth-bound N] NAME PROG (S14, Q-S14-1 (a)). */
      int i = 2;
      int seen_out = 0, seen_bound = 0;
      while (i < argc && argv[i][0] == '-') {
        if (strcmp(argv[i], "-o") == 0) {
          if (seen_out || i + 1 >= argc || argv[i + 1][0] == '\0')
            return diag_fail(diag, "USAGE", NULL, "t3 -o needs one non-empty directory");
          opt->out_path = argv[i + 1];
          seen_out = 1;
          i += 2;
        } else if (strcmp(argv[i], "--depth-bound") == 0) {
          uint64_t val = 0u;
          const char *s;
          if (seen_bound || i + 1 >= argc || argv[i + 1][0] == '\0')
            return diag_fail(diag, "USAGE", NULL, "t3 --depth-bound needs a positive integer");
          for (s = argv[i + 1]; *s != '\0'; s++) {
            if (*s < '0' || *s > '9') return diag_fail(diag, "USAGE", NULL, "t3 --depth-bound needs a positive integer");
            val = val * 10u + (uint64_t)(*s - '0');
            if (val > 0xffffffffu) return diag_fail(diag, "USAGE", NULL, "t3 --depth-bound exceeds uint32");
          }
          if (val == 0u) return diag_fail(diag, "USAGE", NULL, "t3 --depth-bound must be positive");
          opt->depth_bound = (uint32_t)val;
          seen_bound = 1;
          i += 2;
        } else {
          return diag_fail(diag, "USAGE", NULL, "unknown t3 option '%s'", argv[i]);
        }
      }
      if (argc - i < 2) return diag_fail(diag, "USAGE", NULL, "t3 needs a circuit name and a program path");
      if (argc - i > 2) return diag_fail(diag, "USAGE", NULL, "too many arguments");
      opt->entry = argv[i];
      opt->prog_path = argv[i + 1];
      if (!t3_find_circuit(opt->entry)) return diag_fail(diag, "USAGE", NULL, "unknown t3 circuit '%s'", opt->entry);
      return 1;
    }
    case CMD_T4: {
      /* langc [--kit] t4 [-o DIR] NAME PROG (S15, Q-S15-1 (a)). */
      int has_out = strcmp(argv[2], "-o") == 0;
      if (has_out) {
        if (argc < 6) return diag_fail(diag, "USAGE", NULL, "t4 -o DIR needs a circuit name and a program path");
        if (argc > 6) return diag_fail(diag, "USAGE", NULL, "too many arguments");
        if (argv[3][0] == '\0') return diag_fail(diag, "USAGE", NULL, "t4 -o needs a non-empty directory");
        opt->out_path = argv[3];
        opt->entry = argv[4];
        opt->prog_path = argv[5];
      } else {
        if (argc < 4) return diag_fail(diag, "USAGE", NULL, "t4 needs a circuit name and a program path");
        if (argc > 4) return diag_fail(diag, "USAGE", NULL, "too many arguments");
        opt->entry = argv[2];
        opt->prog_path = argv[3];
      }
      if (!t4_find_circuit(opt->entry)) return diag_fail(diag, "USAGE", NULL, "unknown t4 circuit '%s'", opt->entry);
      return 1;
    }
    case CMD_EXPLAIN:
      opt->code = argv[2];
      return argc == 3 ? 1 : diag_fail(diag, "USAGE", NULL, "explain takes only a code");
    case CMD_BASE:
      return argc == 2 ? 1 : diag_fail(diag, "USAGE", NULL, "base takes no arguments");
    case CMD_LAW:
      opt->law = argv[2];
      return argc == 3 ? 1 : diag_fail(diag, "USAGE", NULL, "law takes only a law id");
    case CMD_MCP:
      return argc == 2 ? 1 : diag_fail(diag, "USAGE", NULL, "mcp takes no arguments");
  }
  return 0;
}

static int read_source(Arena *arena, const char *path, char **out, size_t *len, Diag *diag) {
  FILE *file = fopen(path, "rb");
  if (file == NULL) return diag_fail(diag, "IO", NULL, "cannot open %s", path);
  char *buf = arena_alloc(arena, SOURCE_MAX_BYTES + 1);
  size_t count = buf == NULL ? 0 : fread(buf, 1, SOURCE_MAX_BYTES + 1, file);
  int read_error = ferror(file);
  fclose(file);
  if (buf == NULL) return diag_fail(diag, "OOM", NULL, "no memory for %s", path);
  if (read_error) return diag_fail(diag, "IO", NULL, "cannot read %s", path);
  if (count > SOURCE_MAX_BYTES) return diag_fail(diag, "IO_SIZE", NULL, "%s is larger than %zu bytes", path, SOURCE_MAX_BYTES);
  *out = buf;
  *len = count;
  return 1;
}

/* Selects inline source (virtual path "<source>") when OPT->source is
   set, else reads OPT->prog_path into ARENA. */
static int load_source(Arena *arena, const Options *opt, const char **path, const char **out, size_t *len, Diag *diag) {
  if (opt->source != NULL) {
    *path = "<source>";
    if (opt->source_len > SOURCE_MAX_BYTES)
      return diag_fail(diag, "IO_SIZE", NULL, "%s is larger than %zu bytes", *path, SOURCE_MAX_BYTES);
    *out = opt->source;
    *len = opt->source_len;
    return 1;
  }
  char *buf = NULL;
  *path = opt->prog_path;
  if (!read_source(arena, opt->prog_path, &buf, len, diag)) return 0;
  *out = buf;
  return 1;
}

/* Lowers the entries, then runs the ir, abi or build command. */
static int run_target(const Options *opt, Machine *machine, Diag *diag) {
  IrProgram prog;
  FILE *out;
  size_t i;
  int ok = 1;
  if (!lower_program(machine, &prog)) return 1;
  switch (opt->command) {
    case CMD_IR:
      ir_print(&prog, opt->out);
      return 0;
    case CMD_ABI:
      for (i = 0; i < prog.func_count && ok; i++) ok = target_abi_line(&prog.funcs[i], opt->out, opt->err);
      return ok ? 0 : 1;
    case CMD_CHECK:
    case CMD_EVAL:
    case CMD_BUILD:
    case CMD_FMT:
    case CMD_REPORT:
    case CMD_T2:
    case CMD_T3:
    case CMD_T4:
    case CMD_EXPLAIN:
    case CMD_BASE:
    case CMD_LAW:
    case CMD_MCP:
      break;
  }
  out = fopen(opt->out_path, "wb");
  if (out == NULL) return diag_fail(diag, "IO", NULL, "cannot write '%s'", opt->out_path) + 1;
  ok = target_write(&prog, opt->runtime ? TARGET_PART_RUNTIME : TARGET_PART_MAIN, out, opt->err);
  /* Ruling 14a (S10b): a build that fails leaves no output file. The
     writer prints the line of its refusal. A close error after a good
     write sets the IO diag. Ruling Q-S10b-19 (b): an output path below
     /dev/ stays, because a remove by root deletes the device node. */
  if (fclose(out) != 0 && ok) ok = diag_fail(diag, "IO", NULL, "cannot write '%s'", opt->out_path);
  if (!ok && strncmp(opt->out_path, "/dev/", 5) != 0) remove(opt->out_path);
  return ok ? 0 : 1;
}

/* langc [--kit] check --json PROG (S9, Q-S9-3 (a)): exit 0 or 1 with the
   json_check line on opt->out and nothing on opt->err; exit 2 with no JSON
   on input IO or OOM. Output IO also exits 2, possibly after a partial line.
   A parse error gives all progress counts 0. */
static int check_json(const Options *opt, Arena *arena, Diag *diag) {
  const char *path = NULL;
  const char *text = NULL;
  size_t len = 0;
  DeclList decls;
  Machine machine;
  CheckProgress progress;
  int ok;
  memset(&progress, 0, sizeof progress);
  if (!load_source(arena, opt, &path, &text, &len, diag)) return 2;
  ok = front_load(arena, path, text, len, &decls, diag)
    && check_program_progress(arena, &decls, &machine, diag, opt->mode, &progress);
  if (!ok && diag->set && (strncmp(diag->code, "IO", 2) == 0 || strcmp(diag->code, "OOM") == 0)) return 2;
  if (!json_check(opt->out, path, diag, &progress)) {
    diag_init(diag);
    return diag_fail(diag, "IO", NULL, "cannot write the JSON diagnostic") + 2;
  }
  return ok ? 0 : 1;
}

/* langc [--kit] report PROG (S12, Q-S12-1 (a), Q-S12-2 (a)): T5 static JSON
   report. Same exit and stream contract as check --json: exit 0 or 1 with one
   JSON line on opt->out and empty opt->err; exit 2 with no JSON on input IO,
   OOM or usage error (output IO also exits 2). */
static int report_json(const Options *opt, Arena *arena, Diag *diag) {
  const char *path = NULL;
  const char *text = NULL;
  size_t len = 0;
  DeclList decls;
  Machine machine;
  CheckProgress progress;
  int ok;
  memset(&machine, 0, sizeof machine);
  memset(&progress, 0, sizeof progress);
  if (!load_source(arena, opt, &path, &text, &len, diag)) return 2;
  ok = front_load(arena, path, text, len, &decls, diag)
    && check_program_progress(arena, &decls, &machine, diag, opt->mode, &progress);
  if (!ok && diag->set && (strncmp(diag->code, "IO", 2) == 0 || strcmp(diag->code, "OOM") == 0)) return 2;
  if (!json_report(opt->out, path, opt->mode, ok, diag, &progress, &machine)) {
    diag_init(diag);
    return diag_fail(diag, "IO", NULL, "cannot write the JSON report") + 2;
  }
  return ok ? 0 : 1;
}

/* The line of the first byte where TEXT and the canonical text CANON
   differ (1 + the newlines in the common prefix), or 0 when they are equal. */
static size_t first_diff_line(const char *text, size_t len, const FmtText *canon) {
  size_t same = 0;
  size_t line = 1;
  for (; same < len && same < canon->len && text[same] == canon->data[same]; same++) line += text[same] == '\n' ? 1u : 0u;
  return same == len && same == canon->len ? 0 : line;
}

/* langc fmt (S9, Q-S9-4 (a), ported from barter-lang): lexes and parses
   the program only (no domain, no check), then prints the canonical text.
   With --check it prints nothing when the file is canonical, else
   `PROG:LINE: not canonical` on opt->err at the first line that differs
   (exit 1). */
static int run_fmt(const Options *opt, Arena *arena, Diag *diag) {
  const char *path = NULL;
  const char *text = NULL;
  size_t len = 0;
  if (!load_source(arena, opt, &path, &text, &len, diag)) return 2;
  TokenList toks;
  DeclList decls = {0};
  if (!lex_source(arena, path, text, len, &toks, diag)) return 1;
  if (!parse_source(arena, path, ORIGIN_PROGRAM, &toks, &decls, diag)) return 1;
  FmtText out;
  fmt_text_init(&out, arena);
  if (!fmt_program(&out, decls.items, decls.count, &toks)) {
    return diag_fail(diag, "OOM", NULL, "no memory for the canonical text of %s", path) + 2;
  }
  if (!fmt_validate(&out, path, diag)) return strcmp(diag->code, "OOM") == 0 ? 2 : 1;
  if (opt->fmt_check) {
    size_t line = first_diff_line(text, len, &out);
    if (line != 0) fprintf(opt->err, "%s:%zu: not canonical\n", path, line);
    return line != 0;
  }
  size_t written = out.len == 0 ? 0 : fwrite(out.data, 1, out.len, opt->out);
  if (written != out.len || fflush(opt->out) != 0 || ferror(opt->out))
    return diag_fail(diag, "IO", NULL, "cannot write the canonical text") + 2;
  return 0;
}

/* langc [--kit] t2 [-o DIR] NAME PROG (S13, Q-S13-1 (a), Q-S13-2 (a)):
   checks PROG as a standalone domain file, validates the DL dg* definition
   and globals against the relation table, and emits main.nr (plus Nargo.toml
   under -o DIR). Exit 0 ok, 1 refused/drift, 2 usage/IO/OOM. */
static int run_t2(const Options *opt, Arena *arena, Diag *diag) {
  const char *path = NULL;
  const char *text = NULL;
  size_t len = 0;
  TokenList toks;
  DeclList decls;
  Machine machine;
  int ok;
  memset(&decls, 0, sizeof decls);
  memset(&machine, 0, sizeof machine);
  if (!load_source(arena, opt, &path, &text, &len, diag)) return 2;
  ok = lex_source(arena, path, text, len, &toks, diag)
    && parse_source(arena, path, ORIGIN_DOMAIN, &toks, &decls, diag)
    && check_program(arena, &decls, &machine, diag, opt->mode);
  if (!ok) {
    if (diag->set && (strncmp(diag->code, "IO", 2) == 0 || strcmp(diag->code, "OOM") == 0)) return 2;
    return 1;
  }
  return t2_export(arena, &machine, opt->entry, opt->out_path, opt->out, diag);
}

/* langc [--kit] t3 [-o DIR] [--depth-bound N] NAME PROG (S14, Q-S14-1 (a)):
   checks PROG as a standalone domain file, validates the DL swap/floor
   definitions against the T3 circuit table, enforces the static PBS depth
   bound, and emits NAME.t3 (plus NAME.json under -o DIR). */
static int run_t3(const Options *opt, Arena *arena, Diag *diag) {
  const char *path = NULL;
  const char *text = NULL;
  size_t len = 0;
  TokenList toks;
  DeclList decls;
  Machine machine;
  int ok;
  memset(&decls, 0, sizeof decls);
  memset(&machine, 0, sizeof machine);
  if (!load_source(arena, opt, &path, &text, &len, diag)) return 2;
  ok = lex_source(arena, path, text, len, &toks, diag)
    && parse_source(arena, path, ORIGIN_DOMAIN, &toks, &decls, diag)
    && check_program(arena, &decls, &machine, diag, opt->mode);
  if (!ok) {
    if (diag->set && (strncmp(diag->code, "IO", 2) == 0 || strcmp(diag->code, "OOM") == 0)) return 2;
    return 1;
  }
  return t3_export(arena, &machine, opt->entry, opt->depth_bound, opt->out_path, opt->out, diag);
}

/* langc [--kit] t4 [-o DIR] NAME PROG (S15, Q-S15-1 (a)): checks PROG as a
   standalone domain file, validates the DL quote/governance definitions
   against the T4 circuit table, and emits NAME.bristol (plus NAME.json under
   -o DIR). */
static int run_t4(const Options *opt, Arena *arena, Diag *diag) {
  const char *path = NULL;
  const char *text = NULL;
  size_t len = 0;
  TokenList toks;
  DeclList decls;
  Machine machine;
  int ok;
  memset(&decls, 0, sizeof decls);
  memset(&machine, 0, sizeof machine);
  if (!load_source(arena, opt, &path, &text, &len, diag)) return 2;
  ok = lex_source(arena, path, text, len, &toks, diag)
    && parse_source(arena, path, ORIGIN_DOMAIN, &toks, &decls, diag)
    && check_program(arena, &decls, &machine, diag, opt->mode);
  if (!ok) {
    if (diag->set && (strncmp(diag->code, "IO", 2) == 0 || strcmp(diag->code, "OOM") == 0)) return 2;
    return 1;
  }
  return t4_export(arena, &machine, opt->entry, opt->out_path, opt->out, diag);
}

/* langc explain CODE (S16a, Q-S16-4 (a)): one line on opt->out,
   `CODE: HINT (docs/host/README.md, SECTION)` (plus `; kernel KERNEL` for
   the 7 mapped codes), and exit 0. An unknown code is exit 1 with an
   EXPLAIN diag. Reads no program and uses no arena. */
static int run_explain(const Options *opt, Diag *diag) {
  const CodeRow *row = code_find(opt->code);
  if (row == NULL) return diag_fail(diag, "EXPLAIN", NULL, "'%s' is not a code of src/front/codes.c", opt->code) + 1;
  if (row->kernel != NULL) {
    fprintf(opt->out, "%s: %s (docs/host/README.md, %s; kernel %s)\n",
            row->code, row->hint, row->section, row->kernel);
  } else {
    fprintf(opt->out, "%s: %s (docs/host/README.md, %s)\n",
            row->code, row->hint, row->section);
  }
  return fflush(opt->out) == 0 && !ferror(opt->out) ? 0
    : diag_fail(diag, "IO", NULL, "cannot write the explain line") + 2;
}

/* langc base (S16a, Q-S16-4 (a)): one line on opt->out for each of the 27
   base rows of design/DESIGN.md section 3, `TYPE: MEANING`, and exit 0. */
static int run_base(const Options *opt, Diag *diag) {
  size_t i;
  for (i = 0; i < plan_base_count(); i++) {
    const PlanBase *row = plan_base_at(i);
    fprintf(opt->out, "%s: %s\n", row->type, row->meaning);
  }
  return fflush(opt->out) == 0 && !ferror(opt->out) ? 0
    : diag_fail(diag, "IO", NULL, "cannot write the base lines") + 2;
}

/* langc law ID (S16a, Q-S16-4 (a)): one line on opt->out,
   `ID [BUCKET]: STATEMENT (SOURCE)` for a law of design/DESIGN.md
   section 6, and exit 0. An unknown law is exit 1 with a LAW diag. */
static int run_law(const Options *opt, Diag *diag) {
  const PlanLaw *row = plan_law_find(opt->law);
  if (row == NULL) return diag_fail(diag, "LAW", NULL, "'%s' is not a law of design/DESIGN.md section 6", opt->law) + 1;
  fprintf(opt->out, "%s [%s]: %s (%s)\n",
          row->id, plan_bucket_name(row->bucket), row->statement, row->source);
  return fflush(opt->out) == 0 && !ferror(opt->out) ? 0
    : diag_fail(diag, "IO", NULL, "cannot write the law line") + 2;
}

static int run(const Options *opt, Arena *arena, Diag *diag) {
  if (opt->command == CMD_CHECK && opt->json) return check_json(opt, arena, diag);
  if (opt->command == CMD_REPORT) return report_json(opt, arena, diag);
  if (opt->command == CMD_T2) return run_t2(opt, arena, diag);
  if (opt->command == CMD_T3) return run_t3(opt, arena, diag);
  if (opt->command == CMD_T4) return run_t4(opt, arena, diag);
  const char *path = NULL;
  const char *text = NULL;
  size_t len = 0;
  if (!load_source(arena, opt, &path, &text, &len, diag)) return 2;
  DeclList decls;
  if (!front_load(arena, path, text, len, &decls, diag)) return 1;
  Machine machine;
  if (!check_program(arena, &decls, &machine, diag, opt->mode)) return 1;
  switch (opt->command) {
    case CMD_CHECK:
      if (fputs("ok\n", opt->out) == EOF || fflush(opt->out) != 0 || ferror(opt->out))
        return diag_fail(diag, "IO", NULL, "cannot write ok") + 2;
      return 0;
    case CMD_EVAL:
      return eval_command(&machine, opt->entry, opt->args, opt->arg_count, opt->out, opt->err);
    case CMD_IR:
    case CMD_ABI:
    case CMD_BUILD:
    case CMD_FMT:
    case CMD_REPORT:
    case CMD_T2:
    case CMD_T3:
    case CMD_T4:
    case CMD_EXPLAIN:
    case CMD_BASE:
    case CMD_LAW:
    case CMD_MCP:
      break;
  }
  return run_target(opt, &machine, diag);
}

/* The diag rule of main, on opt->err: check --json and report put a refusal
   on opt->out only (S9 Q-S9-3 (a), S12 Q-S12-1 (a)); fmt --check prints its
   own `PROG:LINE: not canonical` line, with no diag (Q-S9-4 (a)). The Wasm
   writer prints the line of its refusal, with no diag (S10b ruling 14a). A
   diag that is not set has no line. Returns STATUS. */
static int finish_status(const Options *opt, const Diag *diag, int status) {
  int in_json = status == 1 && ((opt->command == CMD_CHECK && opt->json) || opt->command == CMD_REPORT);
  if (status != 0 && !in_json && diag->set) diag_print(diag, opt->err);
  return status;
}

/* The check mode of the MCP tools: `langc --kit mcp` gives CHECK_KIT. The
   callback of mcp_serve has no context argument. */
static CheckMode mcp_mode = CHECK_GUEST;

/* Sets the verb of TOOL in OPT from ARGS and runs it as main does. The
   names of t2, t3 and t4 get the check of parse_options. */
static int mcp_run(McpTool tool, const McpArgs *args, Options *opt, Arena *arena, Diag *diag) {
  opt->entry = args->name;
  opt->out_path = args->out_path;
  switch (tool) {
    case MCP_TOOL_CHECK:
      opt->command = CMD_CHECK;
      opt->json = 1;
      return run(opt, arena, diag);
    case MCP_TOOL_FMT:
      opt->command = CMD_FMT;
      return run_fmt(opt, arena, diag);
    case MCP_TOOL_EXPLAIN:
      opt->command = CMD_EXPLAIN;
      opt->code = args->code;
      return run_explain(opt, diag);
    case MCP_TOOL_LIST_BASE:
      opt->command = CMD_BASE;
      return run_base(opt, diag);
    case MCP_TOOL_SHOW_LAW:
      opt->command = CMD_LAW;
      opt->law = args->law;
      return run_law(opt, diag);
    case MCP_TOOL_EVAL:
      opt->command = CMD_EVAL;
      opt->args = args->args;
      opt->arg_count = args->arg_count;
      return run(opt, arena, diag);
    case MCP_TOOL_REPORT:
      opt->command = CMD_REPORT;
      return run(opt, arena, diag);
    case MCP_TOOL_BUILD:
      opt->command = CMD_BUILD;
      opt->runtime = args->target == MCP_TARGET_RUNTIME;
      return run(opt, arena, diag);
    case MCP_TOOL_T2:
      opt->command = CMD_T2;
      if (!t2_find_relation(opt->entry)) return diag_fail(diag, "USAGE", NULL, "unknown t2 relation '%s'", opt->entry) + 2;
      return run(opt, arena, diag);
    case MCP_TOOL_T3:
      opt->command = CMD_T3;
      opt->depth_bound = args->depth_bound;
      if (!t3_find_circuit(opt->entry)) return diag_fail(diag, "USAGE", NULL, "unknown t3 circuit '%s'", opt->entry) + 2;
      return run(opt, arena, diag);
    case MCP_TOOL_T4:
      opt->command = CMD_T4;
      if (!t4_find_circuit(opt->entry)) return diag_fail(diag, "USAGE", NULL, "unknown t4 circuit '%s'", opt->entry) + 2;
      return run(opt, arena, diag);
  }
  return 2;
}

/* The McpRunTool of main: fresh Options, a fresh Diag and a fresh Arena
   for each call. The diag line goes to ERR before the arena is released. */
static int mcp_tool(McpTool tool, const McpArgs *args, FILE *out, FILE *err) {
  Options opt;
  Diag diag;
  Arena arena;
  int status;
  memset(&opt, 0, sizeof opt);
  diag_init(&diag);
  opt.mode = mcp_mode;
  opt.prog_path = args->path;
  opt.source = args->source;
  opt.source_len = args->source_len;
  opt.out = out;
  opt.err = err;
  arena_init(&arena, ARENA_LIMIT_BYTES);
  status = finish_status(&opt, &diag, mcp_run(tool, args, &opt, &arena, &diag));
  arena_release(&arena);
  return status;
}

static int run_serve(int kit, int argc, char **argv, Diag *diag) {
  char path[1024];
  const char *slash = argv[0] != NULL ? strrchr(argv[0], '/') : NULL;
  if (slash != NULL) {
    size_t dlen = (size_t)(slash - argv[0]);
    if (dlen == 0) dlen = 1;
    if (dlen + 13 > sizeof path) return diag_fail(diag, "IO", NULL, "langc-serve path too long") + 2;
    snprintf(path, sizeof path, "%.*s/langc-serve", (int)dlen, argv[0]);
  } else {
    snprintf(path, sizeof path, "langc-serve");
  }
  char **cargv = malloc((size_t)(argc + 2) * sizeof *cargv);
  if (cargv == NULL) return diag_fail(diag, "OOM", NULL, "no memory for serve arguments") + 2;
  int n = 0;
  cargv[n++] = path;
  if (kit) cargv[n++] = (char *)"--kit";
  for (int i = 2 + kit; i < argc; i++) cargv[n++] = argv[i];
  cargv[n] = NULL;
  if (slash != NULL) {
    execv(path, cargv);
  } else {
    execvp(path, cargv);
  }
  free(cargv);
  return diag_fail(diag, "IO", NULL, "cannot run %s", path) + 2;
}

int main(int argc, char **argv) {
  Diag diag;
  diag_init(&diag);
  Options opt;
  int kit = argc > 1 && strcmp(argv[1], "--kit") == 0;
  if (argc > 1 + kit && strcmp(argv[1 + kit], "serve") == 0) {
    int rc = run_serve(kit, argc, argv, &diag);
    if (diag.set) diag_print(&diag, stderr);
    return rc;
  }
  if (!parse_options(argc - kit, argv + kit, &opt, &diag)) {
    diag_print(&diag, stderr);
    return usage(stderr);
  }
  opt.mode = kit ? CHECK_KIT : CHECK_GUEST;
  opt.out = stdout;
  opt.err = stderr;
  if (opt.command == CMD_MCP) {
    if (signal(SIGPIPE, SIG_IGN) == SIG_ERR) return 2;
    mcp_mode = opt.mode;
    return mcp_serve(stdin, stdout, mcp_tool);
  }
  /* explain, base and law read no program and use no arena. */
  if (opt.command == CMD_EXPLAIN) return finish_status(&opt, &diag, run_explain(&opt, &diag));
  if (opt.command == CMD_BASE) return finish_status(&opt, &diag, run_base(&opt, &diag));
  if (opt.command == CMD_LAW) return finish_status(&opt, &diag, run_law(&opt, &diag));
  Arena arena;
  arena_init(&arena, ARENA_LIMIT_BYTES);
  int status = opt.command == CMD_FMT ? run_fmt(&opt, &arena, &diag) : run(&opt, &arena, &diag);
  arena_release(&arena);
  return finish_status(&opt, &diag, status);
}
