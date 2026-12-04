/* The langc command line. SHARED by the tcc kits.
   Exit 0: ok. Exit 1: the program is refused. Exit 2: usage or IO. */
#include <signal.h>
#include <stdio.h>
#include <string.h>

#include "front/check.h"
#include "front/fmt.h"
#include "front/front.h"
#include "front/json.h"
#include "front/lower.h"
#include "front/t2.h"
#include "front/t3.h"
#include "front/t4.h"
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
} Command;

typedef struct {
  Command command;
  const char *prog_path;
  const char *entry;
  char **args;
  int arg_count;
  const char *out_path;
  uint32_t depth_bound;
  int runtime;
  int json;
  int fmt_check; /* fmt --check (S9, Q-S9-4 (a)) */
  CheckMode mode; /* orbit-lang S3: --kit selects the kit mode */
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
  if (argc < 3 || !find_command(argv[1], &opt->command)) {
    return diag_fail(diag, "USAGE", NULL, "expected a command and a program path");
  }
  opt->prog_path = argv[2];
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

/* Lowers the entries, then runs the ir, abi or build command. */
static int run_target(const Options *opt, Machine *machine, Diag *diag) {
  IrProgram prog;
  FILE *out;
  size_t i;
  int ok = 1;
  if (!lower_program(machine, &prog)) return 1;
  switch (opt->command) {
    case CMD_IR:
      ir_print(&prog, stdout);
      return 0;
    case CMD_ABI:
      for (i = 0; i < prog.func_count && ok; i++) ok = target_abi_line(&prog.funcs[i], stdout, stderr);
      return ok ? 0 : 1;
    case CMD_CHECK:
    case CMD_EVAL:
    case CMD_BUILD:
    case CMD_FMT:
    case CMD_REPORT:
    case CMD_T2:
    case CMD_T3:
    case CMD_T4:
      break;
  }
  out = fopen(opt->out_path, "wb");
  if (out == NULL) return diag_fail(diag, "IO", NULL, "cannot write '%s'", opt->out_path) + 1;
  ok = target_write(&prog, opt->runtime ? TARGET_PART_RUNTIME : TARGET_PART_MAIN, out, stderr);
  /* Ruling 14a (S10b): a build that fails leaves no output file. The
     writer prints the line of its refusal. A close error after a good
     write sets the IO diag. Ruling Q-S10b-19 (b): an output path below
     /dev/ stays, because a remove by root deletes the device node. */
  if (fclose(out) != 0 && ok) ok = diag_fail(diag, "IO", NULL, "cannot write '%s'", opt->out_path);
  if (!ok && strncmp(opt->out_path, "/dev/", 5) != 0) remove(opt->out_path);
  return ok ? 0 : 1;
}

/* langc [--kit] check --json PROG (S9, Q-S9-3 (a)): exit 0 or 1 with the
   json_check line on stdout and nothing on stderr; exit 2 with no JSON on
   input IO or OOM. Output IO also exits 2, possibly after a partial line.
   A parse error gives all progress counts 0. */
static int check_json(const Options *opt, Arena *arena, Diag *diag) {
  char *text = NULL;
  size_t len = 0;
  DeclList decls;
  Machine machine;
  CheckProgress progress;
  int ok;
  memset(&progress, 0, sizeof progress);
  if (!read_source(arena, opt->prog_path, &text, &len, diag)) return 2;
  ok = front_load(arena, opt->prog_path, text, len, &decls, diag)
    && check_program_progress(arena, &decls, &machine, diag, opt->mode, &progress);
  if (!ok && diag->set && (strncmp(diag->code, "IO", 2) == 0 || strcmp(diag->code, "OOM") == 0)) return 2;
  if (!json_check(stdout, opt->prog_path, diag, &progress)) {
    diag_init(diag);
    return diag_fail(diag, "IO", NULL, "cannot write the JSON diagnostic") + 2;
  }
  return ok ? 0 : 1;
}

/* langc [--kit] report PROG (S12, Q-S12-1 (a), Q-S12-2 (a)): T5 static JSON
   report. Same exit and stream contract as check --json: exit 0 or 1 with one
   JSON line on stdout and empty stderr; exit 2 with no JSON on input IO, OOM
   or usage error (output IO also exits 2). */
static int report_json(const Options *opt, Arena *arena, Diag *diag) {
  char *text = NULL;
  size_t len = 0;
  DeclList decls;
  Machine machine;
  CheckProgress progress;
  int ok;
  memset(&machine, 0, sizeof machine);
  memset(&progress, 0, sizeof progress);
  if (!read_source(arena, opt->prog_path, &text, &len, diag)) return 2;
  ok = front_load(arena, opt->prog_path, text, len, &decls, diag)
    && check_program_progress(arena, &decls, &machine, diag, opt->mode, &progress);
  if (!ok && diag->set && (strncmp(diag->code, "IO", 2) == 0 || strcmp(diag->code, "OOM") == 0)) return 2;
  if (!json_report(stdout, opt->prog_path, opt->mode, ok, diag, &progress, &machine)) {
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
   `PROG:LINE: not canonical` on stderr at the first line that differs
   (exit 1). */
static int run_fmt(const Options *opt, Arena *arena, Diag *diag) {
  char *text = NULL;
  size_t len = 0;
  if (!read_source(arena, opt->prog_path, &text, &len, diag)) return 2;
  TokenList toks;
  DeclList decls = {0};
  if (!lex_source(arena, opt->prog_path, text, len, &toks, diag)) return 1;
  if (!parse_source(arena, opt->prog_path, ORIGIN_PROGRAM, &toks, &decls, diag)) return 1;
  FmtText out;
  fmt_text_init(&out, arena);
  if (!fmt_program(&out, decls.items, decls.count, &toks)) {
    return diag_fail(diag, "OOM", NULL, "no memory for the canonical text of %s", opt->prog_path) + 2;
  }
  if (!fmt_validate(&out, opt->prog_path, diag)) return strcmp(diag->code, "OOM") == 0 ? 2 : 1;
  if (opt->fmt_check) {
    size_t line = first_diff_line(text, len, &out);
    if (line != 0) fprintf(stderr, "%s:%zu: not canonical\n", opt->prog_path, line);
    return line != 0;
  }
  size_t written = out.len == 0 ? 0 : fwrite(out.data, 1, out.len, stdout);
  if (written != out.len || fflush(stdout) != 0) return diag_fail(diag, "IO", NULL, "cannot write the canonical text") + 2;
  return 0;
}

/* langc [--kit] t2 [-o DIR] NAME PROG (S13, Q-S13-1 (a), Q-S13-2 (a)):
   checks PROG as a standalone domain file, validates the DL dg* definition
   and globals against the relation table, and emits main.nr (plus Nargo.toml
   under -o DIR). Exit 0 ok, 1 refused/drift, 2 usage/IO/OOM. */
static int run_t2(const Options *opt, Arena *arena, Diag *diag) {
  char *text = NULL;
  size_t len = 0;
  TokenList toks;
  DeclList decls;
  Machine machine;
  int ok;
  memset(&decls, 0, sizeof decls);
  memset(&machine, 0, sizeof machine);
  if (!read_source(arena, opt->prog_path, &text, &len, diag)) return 2;
  ok = lex_source(arena, opt->prog_path, text, len, &toks, diag)
    && parse_source(arena, opt->prog_path, ORIGIN_DOMAIN, &toks, &decls, diag)
    && check_program(arena, &decls, &machine, diag, opt->mode);
  if (!ok) {
    if (diag->set && (strncmp(diag->code, "IO", 2) == 0 || strcmp(diag->code, "OOM") == 0)) return 2;
    return 1;
  }
  return t2_export(arena, &machine, opt->entry, opt->out_path, stdout, diag);
}

/* langc [--kit] t3 [-o DIR] [--depth-bound N] NAME PROG (S14, Q-S14-1 (a)):
   checks PROG as a standalone domain file, validates the DL swap/floor
   definitions against the T3 circuit table, enforces the static PBS depth
   bound, and emits NAME.t3 (plus NAME.json under -o DIR). */
static int run_t3(const Options *opt, Arena *arena, Diag *diag) {
  char *text = NULL;
  size_t len = 0;
  TokenList toks;
  DeclList decls;
  Machine machine;
  int ok;
  memset(&decls, 0, sizeof decls);
  memset(&machine, 0, sizeof machine);
  if (!read_source(arena, opt->prog_path, &text, &len, diag)) return 2;
  ok = lex_source(arena, opt->prog_path, text, len, &toks, diag)
    && parse_source(arena, opt->prog_path, ORIGIN_DOMAIN, &toks, &decls, diag)
    && check_program(arena, &decls, &machine, diag, opt->mode);
  if (!ok) {
    if (diag->set && (strncmp(diag->code, "IO", 2) == 0 || strcmp(diag->code, "OOM") == 0)) return 2;
    return 1;
  }
  return t3_export(arena, &machine, opt->entry, opt->depth_bound, opt->out_path, stdout, diag);
}

/* langc [--kit] t4 [-o DIR] NAME PROG (S15, Q-S15-1 (a)): checks PROG as a
   standalone domain file, validates the DL quote/governance definitions
   against the T4 circuit table, and emits NAME.bristol (plus NAME.json under
   -o DIR). */
static int run_t4(const Options *opt, Arena *arena, Diag *diag) {
  char *text = NULL;
  size_t len = 0;
  TokenList toks;
  DeclList decls;
  Machine machine;
  int ok;
  memset(&decls, 0, sizeof decls);
  memset(&machine, 0, sizeof machine);
  if (!read_source(arena, opt->prog_path, &text, &len, diag)) return 2;
  ok = lex_source(arena, opt->prog_path, text, len, &toks, diag)
    && parse_source(arena, opt->prog_path, ORIGIN_DOMAIN, &toks, &decls, diag)
    && check_program(arena, &decls, &machine, diag, opt->mode);
  if (!ok) {
    if (diag->set && (strncmp(diag->code, "IO", 2) == 0 || strcmp(diag->code, "OOM") == 0)) return 2;
    return 1;
  }
  return t4_export(arena, &machine, opt->entry, opt->out_path, stdout, diag);
}

static int run(const Options *opt, Arena *arena, Diag *diag) {
  if (opt->command == CMD_CHECK && opt->json) return check_json(opt, arena, diag);
  if (opt->command == CMD_REPORT) return report_json(opt, arena, diag);
  if (opt->command == CMD_T2) return run_t2(opt, arena, diag);
  if (opt->command == CMD_T3) return run_t3(opt, arena, diag);
  if (opt->command == CMD_T4) return run_t4(opt, arena, diag);
  char *text = NULL;
  size_t len = 0;
  if (!read_source(arena, opt->prog_path, &text, &len, diag)) return 2;
  DeclList decls;
  if (!front_load(arena, opt->prog_path, text, len, &decls, diag)) return 1;
  Machine machine;
  if (!check_program(arena, &decls, &machine, diag, opt->mode)) return 1;
  switch (opt->command) {
    case CMD_CHECK:
      puts("ok");
      return 0;
    case CMD_EVAL:
      return eval_command(&machine, opt->entry, opt->args, opt->arg_count, stdout, stderr);
    case CMD_IR:
    case CMD_ABI:
    case CMD_BUILD:
    case CMD_FMT:
    case CMD_REPORT:
    case CMD_T2:
    case CMD_T3:
    case CMD_T4:
      break;
  }
  return run_target(opt, &machine, diag);
}

int main(int argc, char **argv) {
  Diag diag;
  diag_init(&diag);
  Options opt;
  int kit = argc > 1 && strcmp(argv[1], "--kit") == 0;
  if (!parse_options(argc - kit, argv + kit, &opt, &diag)) {
    diag_print(&diag, stderr);
    return usage(stderr);
  }
  opt.mode = kit ? CHECK_KIT : CHECK_GUEST;
  Arena arena;
  arena_init(&arena, ARENA_LIMIT_BYTES);
  int status = opt.command == CMD_FMT ? run_fmt(&opt, &arena, &diag) : run(&opt, &arena, &diag);
  arena_release(&arena);
  /* check --json puts a refusal on stdout only (S9, Q-S9-3 (a)); fmt
     --check prints its own `PROG:LINE: not canonical` line, with no diag
     (Q-S9-4 (a)). The Wasm writer prints the line of its refusal, with no
     diag (S10b ruling 14a). A diag that is not set has no line. */
  int in_json = status == 1 && ((opt.command == CMD_CHECK && opt.json) || opt.command == CMD_REPORT);
  if (status != 0 && !in_json && diag.set) diag_print(&diag, stderr);
  return status;
}
