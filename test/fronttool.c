/* Domain declaration regressions use the same parser and checker as langc. */
#define _POSIX_C_SOURCE 200809L
#define _DARWIN_C_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "front/check.h"
#include "front/fmt.h"
#include "front/front.h"
#include "front/json.h"
#include "front/lexer.h"
#include "front/parser.h"
#include "front/t2.h"
#include "front/t3.h"
#include "front/t4.h"

/* checked parses TEXT with ORIGIN and checks it in MODE. A domain row is
   trusted text in kit mode; a guest row (orbit-lang S3) is program text in
   guest mode. */
static int checked_in(const char *domain_text, const char *text, Origin origin, CheckMode mode, const char *want) {
  Arena arena;
  Diag diag;
  TokenList tokens = {0};
  DeclList decls = {0};
  Machine machine;
  arena_init(&arena, (size_t)1 << 24);
  diag_init(&diag);
  int ok = domain_text == NULL
    || (lex_source(&arena, "test-prelude", domain_text, strlen(domain_text), &tokens, &diag)
        && parse_source(&arena, "test-prelude", ORIGIN_DOMAIN, &tokens, &decls, &diag));
  ok = ok && lex_source(&arena, "test-domain", text, strlen(text), &tokens, &diag)
    && parse_source(&arena, "test-domain", origin, &tokens, &decls, &diag)
    && check_program(&arena, &decls, &machine, &diag, mode);
  int passed = want == NULL ? ok : !ok && diag.code != NULL && strcmp(diag.code, want) == 0;
  if (passed && want == NULL && machine.has_state) {
    const CtorInfo *ci = &machine.ctors[machine.families[machine.state_family].first_ctor];
    for (uint32_t i = 0; i < ci->field_count; i++)
      passed &= eval_core(&machine, NULL, ci->fields[i].type) != NULL;
  }
  if (!passed) {
    fprintf(stderr, "FAIL %s: wanted %s, got %s: %s\n", mode == CHECK_KIT ? "domain" : "guest",
            want == NULL ? "ok" : want, ok ? "ok" : diag.code == NULL ? "no diagnostic" : diag.code, text);
  }
  arena_release(&arena);
  return passed;
}

static int checked(const char *text, Origin origin, CheckMode mode, const char *want) {
  return checked_in(NULL, text, origin, mode, want);
}

/* Fixture laws use refl to check both arithmetic results and erased proofs. */
static int checked_fixture(const char *path) {
  char source[8192];
  FILE *in = fopen(path, "rb");
  size_t len;
  int ok;
  if (in == NULL) {
    fprintf(stderr, "FAIL fixture: cannot read %s\n", path);
    return 0;
  }
  len = fread(source, 1, sizeof source - 1u, in);
  ok = !ferror(in) && fgetc(in) == EOF;
  ok = fclose(in) == 0 && ok;
  source[len] = '\0';
  if (!ok) {
    fprintf(stderr, "FAIL fixture: cannot read all of %s\n", path);
    return 0;
  }
  return checked(source, ORIGIN_PROGRAM, CHECK_KIT, NULL);
}

static int law_guest(const char *text, const char *want) {
  return checked_in(
    "family Size := sz0 | szS (szPred : Size)\n"
    "family Trunc1 (A : Type 0) := trunc1 (trunc1Of : A)\n"
    "  | squash1 (squash1X : Trunc1 A) (squash1Y : Trunc1 A) (i : I) [ ~i -> squash1X, i -> squash1Y ]\n"
    "sealed family Sl (A : Type 0) := slEta (slOf : A)\n"
    "law def slOut : (A : Type 0) -> Sl A -> A := fun A c => fold (fun a => a) c\n",
    text, ORIGIN_PROGRAM, CHECK_GUEST, want);
}

static int domain(const char *text, const char *want) {
  return checked(text, ORIGIN_DOMAIN, CHECK_KIT, want);
}

static int guest(const char *text, const char *want) {
  return checked(text, ORIGIN_PROGRAM, CHECK_GUEST, want);
}

static int base_guest(const char *text, const char *want) {
  return checked_in(
    "family Amount := amountOf (amountNat : Nat)\n"
    "sealed family Sealed (A : Type 0) := seal (sealOf : A)\n"
    "def Enc : Type 0 -> Type 0 := fun A => Sealed A\n"
    "def encBind : (A : Type 0) -> (B : Type 0) -> Sealed A -> (A -> Sealed B) -> Sealed B := "
      "fun A B m f => elim (fun (s : Sealed A) => Sealed B) (fun a => f a) m\n"
    "def encMap : (A : Type 0) -> (B : Type 0) -> (A -> B) -> Sealed A -> Sealed B := "
      "fun A B f m => encBind A B m (fun a => seal B (f a))\n",
    text, ORIGIN_PROGRAM, CHECK_GUEST, want);
}

/* S10a (OPEN-2 (B)): word_family gives WORD_FAMILY_BASE for a Nat box with
   a name of the S5 base table, and WORD_FAMILY_NONE for a family of another
   shape (Key with 2 fields, the unary Size, the list Prices) or another name
   (Price). */
static int word_family_case(void) {
  static const char text[] =
    "family Amount := amountOf (amountNat : Nat)\n"
    "family Key := keyOf (keyA : Nat) (keyB : Nat)\n"
    "family Size := sz0 | szS (szPred : Size)\n"
    "family Prices := pcNil | pcCons (pcHead : Amount) (pcTail : Prices)\n"
    "family Price := priceOf (priceNat : Nat)\n";
  static const struct {
    const char *name;
    WordFamily want;
  } WANT[] = {
    {"Amount", WORD_FAMILY_BASE}, {"Key", WORD_FAMILY_NONE},   {"Size", WORD_FAMILY_NONE},
    {"Prices", WORD_FAMILY_NONE}, {"Price", WORD_FAMILY_NONE},
  };
  Arena arena;
  Diag diag;
  TokenList tokens = {0};
  DeclList decls = {0};
  Machine machine;
  size_t seen = 0;
  arena_init(&arena, (size_t)1 << 24);
  diag_init(&diag);
  int ok = lex_source(&arena, "test-word-family", text, strlen(text), &tokens, &diag)
    && parse_source(&arena, "test-word-family", ORIGIN_DOMAIN, &tokens, &decls, &diag)
    && check_program(&arena, &decls, &machine, &diag, CHECK_KIT);
  for (uint32_t f = 0; ok && f < machine.family_count; f++)
    for (size_t i = 0; i < sizeof WANT / sizeof WANT[0]; i++)
      if (machine.families[f].name != NULL && strcmp(machine.families[f].name, WANT[i].name) == 0) {
        seen++;
        ok &= word_family(&machine, f) == WANT[i].want;
      }
  ok = ok && seen == sizeof WANT / sizeof WANT[0];
  if (!ok)
    fprintf(stderr, "FAIL word_family: %s\n", diag.code == NULL ? "a wrong kind" : diag.code);
  arena_release(&arena);
  return ok;
}

static int normal_roundtrip_in(const char *domain_text, const char *type, const char *body) {
  char source[4096];
  char normal[2048];
  Arena arena;
  Diag diag;
  TokenList tokens = {0};
  DeclList decls = {0};
  Machine machine;
  snprintf(source, sizeof source, "%s\ndef value : %s := %s", domain_text, type, body);
  arena_init(&arena, (size_t)1 << 24);
  diag_init(&diag);
  int ok = lex_source(&arena, "test-roundtrip", source, strlen(source), &tokens, &diag)
    && parse_source(&arena, "test-roundtrip", ORIGIN_DOMAIN, &tokens, &decls, &diag)
    && check_program(&arena, &decls, &machine, &diag, CHECK_KIT);
  if (ok)
    ok = value_print(&machine, NULL, 0, def_value(&machine, 0), normal, sizeof normal);
  if (!ok) {
    fputs("FAIL normal roundtrip: ", stderr);
    diag_print(&diag, stderr);
  }
  arena_release(&arena);
  if (!ok)
    return 0;
  snprintf(source, sizeof source, "%s\ndef value : %s := %s", domain_text, type, normal);
  return domain(source, NULL);
}

static int normal_roundtrip(const char *type, const char *body) {
  return normal_roundtrip_in("", type, body);
}

static int len_roundtrip(const char *type, const char *body) {
  return normal_roundtrip_in(
    "family FreeMon (A : Type 0) := fmEta (fmEtaOf : A) | fmUnit\n"
    "  | fmSquash (fmFrom : FreeMon A) (fmTo : FreeMon A)"
    " (fmPathL : Path (FreeMon A) fmFrom fmTo) (fmPathR : Path (FreeMon A) fmFrom fmTo) (i : I) (j : I)\n"
    "    [ ~i -> fmPathL @ j, i -> fmPathR @ j, ~j -> fmFrom, j -> fmTo ]\n",
    type, body);
}

static int internal_print_refused(const char *type, const char *body) {
  char source[512];
  Arena arena;
  Diag diag;
  TokenList tokens = {0};
  DeclList decls = {0};
  Machine machine;
  FILE *out = tmpfile();
  FILE *err = tmpfile();
  int ok;
  snprintf(source, sizeof source,
    "cofamily Strm (A : Type 0) := strmCorec (strmHead : A) (strmTail : Strm A)\n"
    "def value : %s := %s\n", type, body);
  if (out == NULL || err == NULL) {
    if (out != NULL) fclose(out);
    if (err != NULL) fclose(err);
    return 0;
  }
  arena_init(&arena, (size_t)1 << 24);
  diag_init(&diag);
  ok = lex_source(&arena, "test-internal-print", source, strlen(source), &tokens, &diag)
    && parse_source(&arena, "test-internal-print", ORIGIN_DOMAIN, &tokens, &decls, &diag)
    && check_program(&arena, &decls, &machine, &diag, CHECK_KIT);
  ok = ok && eval_command(&machine, "value", NULL, 0, out, err) == 1
    && diag.code != NULL && strcmp(diag.code, "EVAL_PRINT") == 0
    && ftell(out) == 0;
  if (!ok) fputs("FAIL generated cofamily names must not print as source\n", stderr);
  fclose(out);
  fclose(err);
  arena_release(&arena);
  return ok;
}

/* S9 (Q-S9-3 (a)): json_string escapes a quote, a backslash, a newline, a
   tab, a control byte and an invalid UTF-8 byte, and keeps valid UTF-8. */
static int json_quote(void) {
  const char *want = "\"a\\\"b\\\\c\\nd\\te\\u0001f\\ufffdg\xc3\xa9\"";
  char buf[128];
  size_t n;
  FILE *f = fopen("build/json-quote.txt", "w+b");
  if (f == NULL) {
    fprintf(stderr, "FAIL json_quote: cannot open build/json-quote.txt\n");
    return 0;
  }
  json_string("a\"b\\c\nd\te\001f\xffg\xc3\xa9", f);
  rewind(f);
  n = fread(buf, 1, sizeof buf - 1, f);
  fclose(f);
  buf[n] = '\0';
  if (strcmp(buf, want) == 0) return 1;
  fprintf(stderr, "FAIL json_quote: got %s\n", buf);
  return 0;
}

/* The UTF-8 boundary rules exclude overlong encodings, surrogates and
   scalars above U+10FFFF. An invalid byte becomes one replacement escape. */
static int json_utf8(void) {
  static const struct {
    const char *text;
    const char *want;
  } rows[] = {
    {"\xc0\xaf", "\"\\ufffd\\ufffd\""},
    {"\xc1\xbf", "\"\\ufffd\\ufffd\""},
    {"\xe0\x80\xaf", "\"\\ufffd\\ufffd\\ufffd\""},
    {"\xed\xa0\x80", "\"\\ufffd\\ufffd\\ufffd\""},
    {"\xf0\x80\x80\xaf", "\"\\ufffd\\ufffd\\ufffd\\ufffd\""},
    {"\xf4\x90\x80\x80", "\"\\ufffd\\ufffd\\ufffd\\ufffd\""},
    {"\xf5\x80\x80\x80", "\"\\ufffd\\ufffd\\ufffd\\ufffd\""},
    {"\xe2\x82", "\"\\ufffd\\ufffd\""},
    {"\xc2\x80\xdf\xbf", "\"\xc2\x80\xdf\xbf\""},
    {"\xe0\xa0\x80\xed\x9f\xbf\xee\x80\x80\xef\xbf\xbf", "\"\xe0\xa0\x80\xed\x9f\xbf\xee\x80\x80\xef\xbf\xbf\""},
    {"\xf0\x90\x80\x80\xf4\x8f\xbf\xbf", "\"\xf0\x90\x80\x80\xf4\x8f\xbf\xbf\""},
  };
  int ok = 1;
  for (size_t i = 0; i < sizeof rows / sizeof rows[0]; i++) {
    FILE *out = tmpfile();
    char buf[128];
    if (out == NULL) return 0;
    json_string(rows[i].text, out);
    rewind(out);
    size_t n = fread(buf, 1, sizeof buf - 1, out);
    fclose(out);
    buf[n] = '\0';
    if (strcmp(buf, rows[i].want) != 0) {
      fprintf(stderr, "FAIL json_utf8 row %zu\n", i + 1);
      ok = 0;
    }
  }
  return ok;
}

/* A JSON line reports success on a writable stream and output errors for
   both accepted and refused programs. */
static int json_output(void) {
  Diag diag;
  CheckProgress progress = {0};
  int ok = 1;
  diag_init(&diag);
  for (int refused = 0; refused < 2; refused++) {
    if (refused) diag_fail(&diag, "REFUSE_BASE", NULL, "refused");
    FILE *out = tmpfile();
    FILE *blocked = fopen("test/json/base.json", "rb");
    if (out == NULL || blocked == NULL) {
      if (out != NULL) fclose(out);
      if (blocked != NULL) fclose(blocked);
      fprintf(stderr, "FAIL json_output: cannot open test streams\n");
      return 0;
    }
    ok &= json_check(out, "program.lang", &diag, &progress);
    ok &= !json_check(blocked, "program.lang", &diag, &progress);
    ok &= ferror(blocked) != 0;
    fclose(out);
    fclose(blocked);
  }
  if (!ok) fprintf(stderr, "FAIL json_output: wrong write status\n");
  return ok;
}

/* S9 (Q-S9-4 (a)): the decl dump of tranche-lang, one node a line and no
   positions, so a file and its fmt text can be compared. A term kind is
   its TermKind number. */
static void dump_term(FILE *out, const char *role, const Term *t, int depth) {
  if (t == NULL) return;
  fprintf(out, "%*s%s %d", depth * 2, "", role, (int)t->kind);
  if (t->name != NULL) fprintf(out, " %s", t->name);
  if (t->kind == TERM_NAT || t->kind == TERM_WORD || t->kind == TERM_UNIV) fprintf(out, " %llu", (unsigned long long)t->nat);
  fputc('\n', out);
  dump_term(out, "left", t->left, depth + 1);
  dump_term(out, "right", t->right, depth + 1);
}

static void dump_fields(FILE *out, const char *role, const Field *fields, size_t count, int depth) {
  size_t i;
  for (i = 0; i < count; i++) {
    fprintf(out, "%*s%s %s%s\n", depth * 2, "", role, fields[i].name == NULL ? "_" : fields[i].name,
            fields[i].history ? " history" : "");
    dump_term(out, "type", fields[i].type, depth + 1);
  }
}

/* dump_decls writes each decl of DECLS to PATH: its kind, name, flags and
   block, then its params, index, type, body and ctors. */
static int dump_decls(const char *path, const DeclList *decls) {
  static const char *const KINDS[] = {"def", "axiom", "family", "cofamily"};
  FILE *out = fopen(path, "wb");
  size_t i, j;
  if (out == NULL) return 0;
  for (i = 0; i < decls->count; i++) {
    const Decl *d = &decls->items[i];
    fprintf(out, "%s %s%s%s%s%s block %zu %zu\n", KINDS[d->kind], d->name, d->is_rec ? " rec" : "",
            d->is_state ? " state" : "", d->is_sealed ? " sealed" : "", d->is_law ? " law" : "",
            d->block_first, d->block_count);
    dump_fields(out, "param", d->params, d->param_count, 1);
    dump_term(out, "index", d->index, 1);
    dump_term(out, "type", d->type, 1);
    dump_term(out, "body", d->body, 1);
    for (j = 0; j < d->ctor_count; j++) {
      fprintf(out, "  ctor %s\n", d->ctors[j].name);
      dump_fields(out, "field", d->ctors[j].fields, d->ctors[j].field_count, 2);
      dump_term(out, "result", d->ctors[j].result, 2);
      dump_term(out, "boundary", d->ctors[j].boundary, 2);
    }
  }
  return fclose(out) == 0;
}

/* same_files: the bytes of the files A and B are the same. */
static int same_files(const char *a, const char *b) {
  FILE *fa = fopen(a, "rb");
  FILE *fb = fopen(b, "rb");
  int ca = 0;
  int same = fa != NULL && fb != NULL;
  while (same && ca != EOF) {
    ca = fgetc(fa);
    same = ca == fgetc(fb);
  }
  if (fa != NULL) fclose(fa);
  if (fb != NULL) fclose(fb);
  return same;
}

/* fmt_dump (S9, Q-S9-4 (a)): FILE parses as a program (as langc fmt does),
   and the decl dump of FILE (build/fmt-dump-a.txt) and of its fmt text
   (build/fmt-dump-b.txt) are the same. */
static int fmt_dump(const char *file) {
  static char text[1 << 20];
  Arena arena;
  Diag diag;
  TokenList tokens = {0};
  TokenList again = {0};
  DeclList decls = {0};
  DeclList canon = {0};
  FmtText out;
  FILE *in = fopen(file, "rb");
  size_t len = in == NULL ? 0 : fread(text, 1, sizeof text, in);
  if (in != NULL) fclose(in);
  if (in == NULL || len == sizeof text) {
    fprintf(stderr, "FAIL fmt_dump: cannot read %s\n", file);
    return 0;
  }
  arena_init(&arena, (size_t)1 << 30);
  diag_init(&diag);
  fmt_text_init(&out, &arena);
  int ok = lex_source(&arena, file, text, len, &tokens, &diag)
    && parse_source(&arena, file, ORIGIN_PROGRAM, &tokens, &decls, &diag)
    && fmt_program(&out, decls.items, decls.count, &tokens)
    && lex_source(&arena, file, out.data, out.len, &again, &diag)
    && parse_source(&arena, file, ORIGIN_PROGRAM, &again, &canon, &diag);
  ok = ok && decls.count > 0 && decls.count == canon.count
    && dump_decls("build/fmt-dump-a.txt", &decls) && dump_decls("build/fmt-dump-b.txt", &canon)
    && same_files("build/fmt-dump-a.txt", "build/fmt-dump-b.txt");
  if (!ok) fprintf(stderr, "FAIL fmt_dump %s: %s\n", file, diag.code == NULL ? "the dumps differ" : diag.code);
  arena_release(&arena);
  return ok;
}

/* dump_differs (S9): the control of fmt_dump. The programs A and B parse,
   and their decl dumps are not the same. fmt_dump compares two dumps of
   dump_term, thus it cannot see a child that dump_term does not write.
   The row of main has two programs that are different only in one
   argument (the right child of an application). */
static int dump_differs(const char *a, const char *b) {
  Arena arena;
  Diag diag;
  TokenList toks_a = {0};
  TokenList toks_b = {0};
  DeclList decls_a = {0};
  DeclList decls_b = {0};
  arena_init(&arena, (size_t)1 << 24);
  diag_init(&diag);
  int ok = lex_source(&arena, "dump-a", a, strlen(a), &toks_a, &diag)
    && parse_source(&arena, "dump-a", ORIGIN_PROGRAM, &toks_a, &decls_a, &diag)
    && lex_source(&arena, "dump-b", b, strlen(b), &toks_b, &diag)
    && parse_source(&arena, "dump-b", ORIGIN_PROGRAM, &toks_b, &decls_b, &diag)
    && decls_a.count > 0 && decls_b.count > 0
    && dump_decls("build/fmt-dump-a.txt", &decls_a) && dump_decls("build/fmt-dump-b.txt", &decls_b)
    && !same_files("build/fmt-dump-a.txt", "build/fmt-dump-b.txt");
  if (!ok) fprintf(stderr, "FAIL dump_differs: %s\n", diag.code == NULL ? "the dumps are the same" : diag.code);
  arena_release(&arena);
  return ok;
}

/* The original text parses, but a canonical spelling can cross a compiler
   limit. The command must refuse that text before it reaches stdout. */
static int fmt_limit(const char *kind, size_t count, const char *want) {
  static char source[SOURCE_MAX_BYTES + 1u];
  size_t at = 0;
  if (strcmp(kind, "size") == 0) {
    const char *tail = "\ndef n:Nat:=0\n";
    at = SOURCE_MAX_BYTES - strlen(tail);
    memset(source, 'a', at);
    source[0] = '-';
    source[1] = '-';
    memcpy(source + at, tail, strlen(tail) + 1u);
  } else {
    int sigma = strcmp(kind, "sigma") == 0;
    int lambda = strcmp(kind, "lambda") == 0;
    at += (size_t)snprintf(source + at, sizeof source - at, "def deep : Type 0 := %s", lambda ? "fun (" : sigma ? "" : "(");
    for (size_t i = 0; i < count; i++)
      at += (size_t)snprintf(source + at, sizeof source - at, sigma ? "Sigma (x%zu : Nat) " : "x%zu ", i);
    snprintf(source + at, sizeof source - at, "%s", sigma ? "Nat\n" : lambda ? ": Nat) => x0\n" : ": Nat) -> Nat\n");
  }
  Arena arena;
  Diag diag;
  TokenList toks = {0};
  DeclList decls = {0};
  FmtText out;
  arena_init(&arena, (size_t)1 << 29);
  diag_init(&diag);
  fmt_text_init(&out, &arena);
  int ok = lex_source(&arena, "fmt-limit", source, strlen(source), &toks, &diag)
    && parse_source(&arena, "fmt-limit", ORIGIN_PROGRAM, &toks, &decls, &diag)
    && fmt_program(&out, decls.items, decls.count, &toks);
  if (ok) {
    int valid = fmt_validate(&out, "fmt-limit", &diag);
    ok = want == NULL ? valid && !diag.set : !valid && diag.set && strcmp(diag.code, want) == 0;
  }
  if (!ok) fprintf(stderr, "FAIL fmt %s limit: want %s, got %s\n", kind,
                   want == NULL ? "accepted" : want, diag.code == NULL ? "accepted" : diag.code);
  arena_release(&arena);
  return ok;
}

/* fmt_dumps (S9): fmt_dump of the domain, of each example and of
   test/crypto/chacha.lang. A new example needs a line in FILES. */
static int fmt_dumps(void) {
  static const char *const FILES[] = {
    "domain/domain.lang",
    "examples/algebra.lang",
    "examples/bagorbit.lang",
    "examples/base.lang",
    "examples/bridge.lang",
    "examples/circle.lang",
    "examples/cocell.lang",
    "examples/crypto.lang",
    "examples/elim.lang",
    "examples/enc.lang",
    "examples/entries.lang",
    "examples/equality.lang",
    "examples/equiv.lang",
    "examples/formers.lang",
    "examples/freemon.lang",
    "examples/functions.lang",
    "examples/glue.lang",
    "examples/gov.lang",
    "examples/hiit.lang",
    "examples/history-bind.lang",
    "examples/kan.lang",
    "examples/laws.lang",
    "examples/liq.lang",
    "examples/monad.lang",
    "examples/oneuse.lang",
    "examples/oppos.lang",
    "examples/orbit.lang",
    "examples/paths.lang",
    "examples/pool.lang",
    "examples/qiit.lang",
    "examples/quot.lang",
    "examples/regimes.lang",
    "examples/sigma.lang",
    "examples/signature.lang",
    "examples/state-no-history.lang",
    "examples/trunc.lang",
    "examples/univ.lang",
    "examples/universes.lang",
    "test/crypto/chacha.lang",
  };
  size_t i;
  int ok = 1;
  for (i = 0; i < sizeof FILES / sizeof FILES[0]; i++) ok &= fmt_dump(FILES[i]);
  return ok;
}

static int t2_refuses(const char *source, const char *relation, const char *dir, int status, const char *code) {
  Arena arena;
  Diag diag;
  TokenList tokens = {0};
  DeclList decls = {0};
  Machine machine;
  FILE *out = tmpfile();
  if (out == NULL) return 0;
  arena_init(&arena, (size_t)1 << 31);
  diag_init(&diag);
  int ok = lex_source(&arena, "domain/domain.lang", source, strlen(source), &tokens, &diag)
    && parse_source(&arena, "domain/domain.lang", ORIGIN_DOMAIN, &tokens, &decls, &diag)
    && check_program(&arena, &decls, &machine, &diag, CHECK_GUEST);
  ok = ok && t2_export(&arena, &machine, relation, dir, out, &diag) == status
    && diag.set && strcmp(diag.code, code) == 0 && ftell(out) == 0;
  fclose(out);
  arena_release(&arena);
  return ok;
}

static int t2_preserves_output(const char *source) {
  char dir[] = "build/t2-io.XXXXXX";
  char circuit[sizeof dir + sizeof "/main.nr"];
  char manifest[sizeof dir + sizeof "/Nargo.toml"];
  const char original[] = "previous circuit\n";
  char found[sizeof original];
  struct stat st;
  if (mkdtemp(dir) == NULL) return 0;
  snprintf(circuit, sizeof circuit, "%s/main.nr", dir);
  snprintf(manifest, sizeof manifest, "%s/Nargo.toml", dir);
  FILE *f = fopen(circuit, "wb");
  int ok = f != NULL;
  if (ok) {
    ok = fputs(original, f) != EOF;
    ok = fclose(f) == 0 && ok;
  }
  ok = ok && mkdir(manifest, 0700) == 0 && t2_refuses(source, "swap", dir, 2, "IO");
  f = fopen(circuit, "rb");
  if (f != NULL) {
    ok = ok && fread(found, 1, sizeof found, f) == sizeof original - 1u
      && memcmp(found, original, sizeof original - 1u) == 0 && !ferror(f);
    fclose(f);
  } else {
    ok = 0;
  }
  ok = ok && stat(manifest, &st) == 0 && S_ISDIR(st.st_mode);
  unlink(circuit);
  rmdir(manifest);
  rmdir(dir);
  return ok;
}

static int t2_regressions(void) {
  static const struct {
    const char *relation;
    const char *before;
    const char *after;
  } rows[] = {
    {"elig", "(feToMont frMod root) (feToMont frMod hu)", "(feToMont frMod hu) (feToMont frMod root)"},
    {"quote", "(dgAm (prKeep rs)) (dgAm (prCap rs))", "(dgAm (prKeep rd)) (dgAm (prCap rs))"},
    {"quote", "(dgSide (swSide (qtSrc q)))", "(dgSide (swSide (qtDst q)))"},
  };
  static char source[1 << 20];
  FILE *f = fopen("domain/domain.lang", "rb");
  if (f == NULL) return 0;
  size_t len = fread(source, 1, sizeof source - 1u, f);
  int ok = !ferror(f) && feof(f);
  fclose(f);
  if (!ok) return 0;
  source[len] = '\0';
  ok = t2_preserves_output(source);
  if (!ok) fputs("FAIL t2 IO: expected previous circuit and manifest directory to survive\n", stderr);
  for (size_t i = 0; i < sizeof rows / sizeof rows[0]; i++) {
    size_t width = strlen(rows[i].before);
    char *input = strstr(source, rows[i].before);
    if (input != NULL && width == strlen(rows[i].after)) {
      memcpy(input, rows[i].after, width);
      int passed = t2_refuses(source, rows[i].relation, NULL, 1, "T2_DRIFT");
      memcpy(input, rows[i].before, width);
      if (passed) continue;
    }
    fprintf(stderr, "FAIL t2 %s: expected T2_DRIFT for %s\n", rows[i].relation, rows[i].after);
    ok = 0;
  }
  return ok;
}

static int t3_refuses(const char *source, const char *circ, uint32_t bound, const char *dir, int status, const char *code) {
  Arena arena;
  Diag diag;
  TokenList tokens = {0};
  DeclList decls = {0};
  Machine machine;
  FILE *out = tmpfile();
  if (out == NULL) return 0;
  arena_init(&arena, (size_t)1 << 31);
  diag_init(&diag);
  int ok = lex_source(&arena, "domain/domain.lang", source, strlen(source), &tokens, &diag)
    && parse_source(&arena, "domain/domain.lang", ORIGIN_DOMAIN, &tokens, &decls, &diag)
    && check_program(&arena, &decls, &machine, &diag, CHECK_GUEST);
  ok = ok && t3_export(&arena, &machine, circ, bound, dir, out, &diag) == status
    && diag.set && strcmp(diag.code, code) == 0 && ftell(out) == 0;
  fclose(out);
  arena_release(&arena);
  return ok;
}

static int t3_preserves_output(const char *source) {
  char dir[] = "build/t3-io.XXXXXX";
  char circuit[sizeof dir + sizeof "/swap.t3"];
  char manifest[sizeof dir + sizeof "/swap.json"];
  const char original[] = "previous t3 circuit\n";
  char found[sizeof original];
  struct stat st;
  if (mkdtemp(dir) == NULL) return 0;
  snprintf(circuit, sizeof circuit, "%s/swap.t3", dir);
  snprintf(manifest, sizeof manifest, "%s/swap.json", dir);
  FILE *f = fopen(circuit, "wb");
  int ok = f != NULL;
  if (ok) { ok = fputs(original, f) != EOF; ok = fclose(f) == 0 && ok; }
  ok = ok && mkdir(manifest, 0700) == 0 && t3_refuses(source, "swap", 0u, dir, 2, "IO");
  f = fopen(circuit, "rb");
  if (f != NULL) {
    ok = ok && fread(found, 1, sizeof found, f) == sizeof original - 1u
      && memcmp(found, original, sizeof original - 1u) == 0 && !ferror(f);
    fclose(f);
  } else { ok = 0; }
  ok = ok && stat(manifest, &st) == 0 && S_ISDIR(st.st_mode);
  unlink(circuit); rmdir(manifest); rmdir(dir);
  return ok;
}

static int t3_regressions(void) {
  static const struct { const char *circ, *before, *after; } rows[] = {
    {"swap", "amLe n cap", "amEq n cap"},
    {"swap", "amEq n y", "amLe n y"},
    {"swap", "wdLe (amMul e bps) (amMul dx g)", "wdLe (amMul dx g) (amMul e bps)"},
    {"swap", "flagSum (wideLe v w)", "flagSum (wideLe w v)"},
    {"swap-floor", "amLe (atFloor (mvAtt m))", "amEq (atFloor (mvAtt m))"},
    {"swap-floor", "amLe (atFloor (mvAtt m)) (swOut (qtDst q))",
                   "amLe (swOut (qtDst q)) (atFloor (mvAtt m))"},
  };
  static char source[1 << 20];
  FILE *f = fopen("domain/domain.lang", "rb");
  if (f == NULL) return 0;
  size_t len = fread(source, 1, sizeof source - 1u, f);
  int ok = !ferror(f) && feof(f);
  fclose(f);
  if (!ok) return 0;
  source[len] = '\0';
  ok = t3_preserves_output(source);
  if (!ok) fputs("FAIL t3 IO: expected previous circuit and manifest directory to survive\n", stderr);
  if (!t3_refuses(source, "swap", 32u, NULL, 1, "REFUSE_DEPTH") ||
      !t3_refuses(source, "swap-floor", 33u, NULL, 1, "REFUSE_DEPTH")) {
    fputs("FAIL t3 depth: expected REFUSE_DEPTH on tight bounds\n", stderr);
    ok = 0;
  }
  for (size_t i = 0; i < sizeof rows / sizeof rows[0]; i++) {
    size_t width = strlen(rows[i].before);
    char *input = strstr(source, rows[i].before);
    if (input != NULL && width == strlen(rows[i].after)) {
      memcpy(input, rows[i].after, width);
      int passed = t3_refuses(source, rows[i].circ, 0u, NULL, 1, "T3_DRIFT");
      memcpy(input, rows[i].before, width);
      if (passed) continue;
    }
    fprintf(stderr, "FAIL t3 %s: expected T3_DRIFT for %s\n", rows[i].circ, rows[i].after);
    ok = 0;
  }
  return ok;
}

static int t4_refuses(const char *source, const char *circ, const char *dir, int status, const char *code) {
  Arena arena;
  Diag diag;
  TokenList tokens = {0};
  DeclList decls = {0};
  Machine machine;
  FILE *out = tmpfile();
  if (out == NULL) return 0;
  arena_init(&arena, (size_t)1 << 31);
  diag_init(&diag);
  int ok = lex_source(&arena, "domain/domain.lang", source, strlen(source), &tokens, &diag)
    && parse_source(&arena, "domain/domain.lang", ORIGIN_DOMAIN, &tokens, &decls, &diag)
    && check_program(&arena, &decls, &machine, &diag, CHECK_GUEST);
  ok = ok && t4_export(&arena, &machine, circ, dir, out, &diag) == status
    && diag.set && strcmp(diag.code, code) == 0 && ftell(out) == 0;
  fclose(out);
  arena_release(&arena);
  return ok;
}

static int t4_preserves_output(const char *source) {
  char dir[] = "build/t4-io.XXXXXX";
  char circuit[sizeof dir + sizeof "/tally.bristol"];
  char manifest[sizeof dir + sizeof "/tally.json"];
  const char original[] = "previous t4 circuit\n";
  char found[sizeof original];
  struct stat st;
  if (mkdtemp(dir) == NULL) return 0;
  snprintf(circuit, sizeof circuit, "%s/tally.bristol", dir);
  snprintf(manifest, sizeof manifest, "%s/tally.json", dir);
  FILE *f = fopen(circuit, "wb");
  int ok = f != NULL;
  if (ok) { ok = fputs(original, f) != EOF; ok = fclose(f) == 0 && ok; }
  ok = ok && mkdir(manifest, 0700) == 0 && t4_refuses(source, "tally", dir, 2, "IO");
  f = fopen(circuit, "rb");
  if (f != NULL) {
    ok = ok && fread(found, 1, sizeof found, f) == sizeof original - 1u
      && memcmp(found, original, sizeof original - 1u) == 0 && !ferror(f);
    fclose(f);
  } else { ok = 0; }
  ok = ok && stat(manifest, &st) == 0 && S_ISDIR(st.st_mode);
  unlink(circuit); rmdir(manifest); rmdir(dir);
  return ok;
}

static int t4_regressions(void) {
  static const struct { const char *circ, *before, *after; } rows[] = {
    {"quote-leg", "amLe n cap", "amEq n cap"},
    {"quote-leg", "wdLe (amMul e bps) (amMul dx g)", "wdLe (amMul dx g) (amMul e bps)"},
    {"quote", "amLe (atFloor (mvAtt m)) (swOut (qtDst q))",
              "amLe (swOut (qtDst q)) (atFloor (mvAtt m))"},
    {"quote", "amEq (swIn (qtDst q)) (swOut (qtSrc q))",
              "amLe (swIn (qtDst q)) (swOut (qtSrc q))"},
    {"tally", "flagSum (natLe (heightNat a) (heightNat b))",
              "flagSum (natLe (heightNat b) (heightNat a))"},
    {"tally", "htLe tMin", "htEq tMin"},
    {"tally", "blVote", "blVotx"},
    {"tally",
     "(blWeight : Fe) (blVote : Fe)\n"
     "def blSecret : Ballot -> Fe := fun (b : Ballot) => hsMsg (natFe 7) (blRho b) feZero\n"
     "def blLeaf : Ballot -> Fe := fun (b : Ballot) => hsMsg (natFe 3) (blWeight b)",
     "(blWeight : Nat) (blVote : Fe)\n"
     "def blSecret : Ballot -> Fe := fun (b : Ballot) => hsMsg (natFe 7) (blRho b) feZero\n"
     "def blLeaf : Ballot -> Fe := fun (b : Ballot) => hsMsg (natFe 3) (natFe (blWeight b))"},
  };
  static char source[1 << 20];
  static char mutated[1 << 20];
  FILE *f = fopen("domain/domain.lang", "rb");
  if (f == NULL) return 0;
  size_t len = fread(source, 1, sizeof source - 1u, f);
  int ok = !ferror(f) && feof(f);
  fclose(f);
  if (!ok) return 0;
  source[len] = '\0';
  ok = t4_preserves_output(source);
  if (!ok) fputs("FAIL t4 IO: expected previous circuit and manifest directory to survive\n", stderr);
  for (size_t i = 0; i < sizeof rows / sizeof rows[0]; i++) {
    size_t width = strlen(rows[i].before);
    size_t replacement = strlen(rows[i].after);
    size_t mutated_len = len;
    char *p;
    int hits = 0;
    memcpy(mutated, source, len + 1u);
    for (p = strstr(mutated, rows[i].before); p != NULL; p = strstr(p + replacement, rows[i].before)) {
      if (mutated_len - width + replacement >= sizeof mutated) break;
      memmove(p + replacement, p + width, mutated_len - (size_t)(p - mutated) - width + 1u);
      memcpy(p, rows[i].after, replacement);
      mutated_len = mutated_len - width + replacement;
      hits++;
    }
    if (p == NULL && hits > 0 && t4_refuses(mutated, rows[i].circ, NULL, 1, "T4_DRIFT")) continue;
    fprintf(stderr, "FAIL t4 %s: expected T4_DRIFT for %s\n", rows[i].circ, rows[i].after);
    ok = 0;
  }
  return ok;
}

int main(void) {
  int ok = 1;
  ok &= json_quote();
  ok &= json_utf8();
  ok &= json_output();
  ok &= fmt_dumps();
  ok &= t2_regressions();
  ok &= t3_regressions();
  ok &= t4_regressions();
  ok &= dump_differs("def a : Nat := f x\n", "def a : Nat := f y\n");
  ok &= fmt_limit("sigma", 400u, NULL);
  ok &= fmt_limit("sigma", 510u, "PARSE_DEPTH");
  ok &= fmt_limit("pi", 1001u, "PARSE_DEPTH");
  ok &= fmt_limit("lambda", 1001u, "PARSE_DEPTH");
  ok &= fmt_limit("size", 0u, "FMT_SIZE");
  /* The sealing allowlist uses conversion, including under local binders. */
  ok &= base_guest("def Base : Type 0 := Amount\n"
                   "def keep : Sealed Base -> Sealed Base := fun s => s", NULL);
  ok &= base_guest("def identity : Type 0 -> Type 0 := fun T => T\n"
                   "def keep : Sealed (identity Amount) -> Sealed Amount := fun s => s", NULL);
  ok &= base_guest("def Base : Type 0 := Amount\n"
                   "def wrap : Base -> Enc Base := fun a => seal Base a", NULL);
  ok &= base_guest("def Base : Type 0 := Amount\n"
                   "def mapped : Sealed Base -> Sealed Base := encMap Base Base (fun a => a)\n"
                   "def bound : Sealed Base -> Sealed Base := fun s => encBind Base Base s (fun a => seal Base a)", NULL);
  ok &= base_guest("def constant : Unit -> Type 0 := fun u => Amount\n"
                   "def keep : (u : Unit) -> Sealed (constant u) -> Sealed Amount := fun u s => s", NULL);
  ok &= base_guest("def at : Path (Type 0) Amount Amount := fun i => Amount\n"
                   "def keep : (a : Amount) -> PathP (fun (i : I) => Sealed (at @ ~i)) (seal Amount a) (seal Amount a) := fun a i => seal Amount a", NULL);
  ok &= base_guest("def bad : (p : Path (Type 0) Amount Amount) -> (a : Amount) -> "
                   "PathP (fun (i : I) => Sealed (p @ ~i)) (seal Amount a) (seal Amount a) -> Unit := "
                   "fun p a q => unit", "REFUSE_FORMER");
  ok &= base_guest("def Other : Type 0 := Option Amount\n"
                   "def keep : Sealed Other -> Sealed Other := fun s => s", "REFUSE_FORMER");
  ok &= base_guest("def keep : (T : Type 0) -> Sealed T -> Sealed T := fun T s => s", "REFUSE_FORMER");
  ok &= base_guest("def identity : Type 0 -> Type 0 := fun T => T\n"
                   "def keep : Sealed (identity Unit) -> Sealed Unit := fun s => s", "REFUSE_FORMER");
  ok &= checked_fixture("test/ir/lazy.lang");
  ok &= checked_fixture("test/ir/proof-trap.lang");
  /* Diagnostics can print binders while constructor slots are still unnamed. */
  ok &= domain("state State := makeState (value : fun (x : Nat) => x)", "TYPE_MISMATCH");
  /* Time words are forbidden in local scopes as well as declarations. */
  ok &= domain("def bad : (now : Nat) -> Nat := fun x => x", "REFUSE_CLOCK");
  ok &= domain("def bad : Nat -> Nat := fun clock => clock", "REFUSE_CLOCK");
  ok &= domain("def bad : Nat -> Nat := fun time => 0", "REFUSE_CLOCK");
  ok &= domain("def bad : Path Nat 0 0 := fun (block : I) => 0", "REFUSE_CLOCK");
  ok &= word_family_case();
  ok &= domain("family Test (timestamp : Type 0) := makeTest (payload : timestamp)", "REFUSE_CLOCK");
  ok &= domain("def bad : Path Nat 0 0 := fun epoch => 0", "REFUSE_CLOCK");
  /* Counting an open higher cell must preserve its path boundaries. */
  ok &= len_roundtrip(
    "(r : FreeMon Unit) -> (p : Path (FreeMon Unit) (fmUnit Unit) r) -> Path Nat 0 (len Unit r)",
    "fun r p => fun (j : I) => len Unit (hcomp (FreeMon Unit) j (fun (i : I) => [ j -> p @ i ]) (fmUnit Unit))");
  ok &= len_roundtrip(
    "(r : FreeMon Unit) -> (p : Path (FreeMon Unit) (fmUnit Unit) r) -> Path Nat 0 (len Unit r)",
    "fun r p => fun j => len Unit (fmSquash Unit (fmUnit Unit) r p p j j)");
  ok &= len_roundtrip(
    "(p : Path (FreeMon Unit) (fmUnit Unit) (fmUnit Unit)) -> "
    "PathP (fun (j : I) => Path Nat (len Unit (p @ j)) (len Unit (p @ j))) refl refl",
    "fun p => fun j => fun i => len Unit (fmSquash Unit (fmUnit Unit) (fmUnit Unit) p p i j)");
  ok &= len_roundtrip(
    "Path Nat (len Unit (hcomp (FreeMon Unit) i0 (fun (i : I) => [ ]) (fmUnit Unit))) 0", "refl");
  ok &= internal_print_refused("Type 0", "Strm Unit");
  ok &= internal_print_refused("Strm Unit", "strmCorec Unit Unit (fun s => s) (fun s => s) unit");
  ok &= normal_roundtrip("Map Nat Nat -> Nat", "fun m => mapGet m 0");
  ok &= normal_roundtrip("Map Nat Nat -> Map Nat Nat", "fun m => mapSet m 0 1");
  /* Wide normal forms must check as Wide, including inside open functions. */
  ok &= normal_roundtrip("Wide", "wideOf 7");
  ok &= normal_roundtrip("Wide", "wideMul 18446744073709551615 18446744073709551615");
  ok &= normal_roundtrip("Option Wide", "some (wideOf 7)");
  ok &= normal_roundtrip("Nat -> Flag", "fun x => wideEq (wideMul x 4294967296) (wideOf 7)");
  ok &= normal_roundtrip("Nat -> Flag", "fun x => wideLe (pair x 0) (wideMul x x)");
  ok &= domain("def product : Path Wide (wideMul 18446744073709551615 18446744073709551615) "
               "(pair 18446744073709551614 1) := refl", NULL);
  ok &= domain("def bad : Wide := pair flagYes 0", "TYPE_MISMATCH");
  ok &= domain("def bad : Wide := pair 0 flagYes", "TYPE_MISMATCH");
  ok &= checked_in("def W : Type 0 := Wide\n", "def bad : W := pair 0 7", ORIGIN_PROGRAM, CHECK_GUEST, "REFUSE_KIT");
  /* Recursive occurrences under function domains remain forbidden in paths. */
  ok &= domain("family Bad := base | mkBad (x : Bad) "
               "(p : Path (Bad -> Bad) (fun (y : Bad) => x) (fun (y : Bad) => x))",
               "DOMAIN_FAMILY");
  /* The empty domain (sealed-lang S2, R21) lexes, parses and checks. */
  ok &= domain("", NULL);
  /* Elimination consumes its scrutinee before applying a functional result. */
  ok &= guest("def applyUnit : Unit -> Unit -> Unit := fun (u : Unit) (v : Unit) => "
              "elim (fun (w : Unit) => Unit -> Unit) (fun x => x) u v", NULL);
  ok &= guest("def applySum : Sum Unit Unit -> Unit -> Unit := fun (s : Sum Unit Unit) (v : Unit) => "
              "elim (fun (t : Sum Unit Unit) => Unit -> Unit) (fun a x => x) (fun b x => x) s v", NULL);
  ok &= guest("def choose : Sum Unit Unit -> Unit := "
              "elim (fun (s : Sum Unit Unit) => Unit) (fun u => u) (fun u => u)", NULL);
  ok &= normal_roundtrip("Unit -> Unit", "fun (u : Unit) => elim (fun (v : Unit) => Unit) unit u");
  ok &= normal_roundtrip("Sum Unit Unit -> Unit", "fun (s : Sum Unit Unit) => "
                         "elim (fun (t : Sum Unit Unit) => Unit) (fun u => u) (fun u => u) s");
  ok &= normal_roundtrip("(A : Type 0) -> (s : Sum A Unit) -> Path (Sum A Unit) s s", "fun (A : Type 0) (s : Sum A Unit) => "
                         "elim (fun (t : Sum A Unit) => Path (Sum A Unit) t t) (fun a => refl) (fun u => refl) s");
  ok &= guest("def s : Sum Unit Unit := inl unit\n"
              "def left : (v : Unit) -> Path Unit (elim (fun (t : Sum Unit Unit) => Unit -> Unit) "
              "(fun a x => x) (fun b x => unit) s v) v := fun v => refl\n"
              "def t : Sum Unit Unit := inr unit\n"
              "def right : (v : Unit) -> Path Unit (elim (fun (t : Sum Unit Unit) => Unit -> Unit) "
              "(fun a x => x) (fun b x => unit) t v) unit := fun v => refl\n"
              "def one : (v : Unit) -> Path Unit (elim (fun (u : Unit) => Unit -> Unit) "
              "(fun x => x) unit v) v := fun v => refl", NULL);
  ok &= guest("def bad : Unit -> Unit := fun (u : Unit) => elim (fun v => unit) unit u", "TYPE_MISMATCH");
  ok &= guest("def bad : Unit -> Unit := fun (u : Unit) => "
              "elim (fun (t : Sum Unit Unit) => Unit) (fun a => a) (fun b => b) u", "TYPE_MISMATCH");
  ok &= guest("def bad : Unit -> Unit := fun (u : Unit) => "
              "elim (fun (v : Unit) => Unit) unit (inl u)", "TYPE_INFER");
  /* Family eliminators can await their scrutinee. The arity comes from
     the final motive domain, including for named and indexed motives. */
  ok &= domain("family N := zero | succ (pred : N)\n"
               "def id : N -> N := elim (fun (n : N) => N) zero (fun n ih => succ ih)", NULL);
  ok &= domain("family N := zero | succ (pred : N)\n"
               "def P : N -> Type 0 := fun n => N\n"
               "def id : N -> N := elim P zero (fun n ih => succ ih)", NULL);
  ok &= normal_roundtrip_in("family N := zero | succ (pred : N)", "N -> N",
                            "elim (fun n => N) zero (fun n ih => succ ih)");
  ok &= domain("family N := zero | succ (pred : N)\n"
               "family V : N -> Type 0 := nilV : V zero | consV (vlen : N) (tailV : V vlen) : V (succ vlen)\n"
               "def id : (n : N) -> V n -> N := fun n => "
               "elim (fun (k : N) (v : V k) => N) zero (fun k t ih => succ ih)", NULL);
  ok &= domain("family N := zero | succ (pred : N)\n"
               "family V : N -> Type 0 := nilV : V zero | consV (vlen : N) (tailV : V vlen) : V (succ vlen) | altV (altLen : N) : V altLen\n"
               "def id : (n : N) -> V n -> N := fun n => "
               "elim (fun (k : N) (v : V k) => N) zero (fun k t ih => succ ih) (fun k => k)", NULL);
  /* A saturated eliminator with a functional result still consumes the
     scrutinee before the result arguments. */
  ok &= domain("family N := zero | succ (pred : N)\n"
               "def id : N -> N -> N := fun n => elim (fun (k : N) => N -> N) (fun x => x) (fun k ih x => succ (ih x)) n\n"
               "def reduction : Path N (id (succ zero) zero) (succ zero) := refl", NULL);
  /* Bare indexed motives accept and check annotations on later binders. */
  ok &= domain("family N := zero | succ (pred : N)\n"
               "family V : N -> Type 0 := nilV : V zero | consV (vlen : N) (tailV : V vlen) : V (succ vlen)\n"
               "def id : (n : N) -> V n -> N := fun n v => "
               "elim (fun k => fun (t : V k) => N) zero (fun k t ih => succ ih) v", NULL);
  ok &= domain("family N := zero | succ (pred : N)\n"
               "family V : N -> Type 0 := nilV : V zero | consV (vlen : N) (tailV : V vlen) : V (succ vlen)\n"
               "def bad : (n : N) -> V n -> N := fun n v => "
               "elim (fun k => fun (t : N) => N) zero (fun k t ih => succ ih) v", "TYPE_MISMATCH");
  ok &= domain("family F := makeF [ i1 -> missing ]", "DOMAIN_FAMILY");
  ok &= domain("family F := makeF [ ]", "DOMAIN_FAMILY");
  /* A path constructor's fields are not record projections: projection
     would discard its boundary at a neutral interval. */
  ok &= domain("family Only := arc (arcFrom : Only) (arcTo : Only) (i : I) "
               "[ ~i -> arcFrom, i -> arcTo ]\n"
               "def bad : (x : Only) -> (y : Only) -> Path Only (arcFrom x) (arcFrom y) := "
               "fun x y => fun (i : I) => arcFrom (arc x y i)", "NAME_UNKNOWN");
  ok &= domain("family T := pt (value : Nat) | arc (previous : T) (i : I) "
               "[ ~i -> pt (fold (fun n => n) 1 previous), i -> pt (fold (fun n => n) 1 previous) ]", "HIT_BOUNDARY");
  /* Indexed families and blocks (S6). hiit-wrong-index: an end of a path
     constructor is the family at another index. hiit-no-result: a
     constructor of an indexed family states no result. block-order: a
     header names a later sort of its block. index-prop: Prop is not a type
     in an index telescope (rule R4). block-ok: a field names a later sort. */
  ok &= domain("family Sz := zs | ss (szPrev : Sz)\n"
               "family V : Sz -> Type 0 := vnil : V zs | vcons (vSize : Sz) (vTail : V vSize) : V (ss vSize) "
               "| vbad (badSize : Sz) (badTail : V badSize) (i : I) : V (ss badSize) "
               "[ ~i -> vcons badSize badTail, i -> badTail ]", "HIT_INDEX");
  ok &= domain("family Sz := zs | ss (szPrev : Sz)\n"
               "family V : Sz -> Type 0 := vnil | vcons (vSize : Sz) (vTail : V vSize) : V (ss vSize)", "HIT_INDEX");
  ok &= domain("family P0 : Q0 -> Type 0 := p0 : P0 q0 and Q0 := q0", "BLOCK_ORDER");
  /* hiit-wrong-head: the result of a constructor is not its family. */
  ok &= domain("family Sz := zs | ss (szPrev : Sz)\n"
               "family V : Sz -> Type 0 := vnil : Sz | vcons (vSize : Sz) (vTail : V vSize) : V (ss vSize)", "HIT_INDEX");
  ok &= domain("family W : Prop -> Type 0 := w0", "NAME_UNKNOWN");
  ok &= domain("family Ch := gen | adopt (adoptOf : Ch) (adoptBy : Rt adoptOf) "
               "and Rt : Ch -> Type 0 := rat (ratOf : Ch) : Rt ratOf", NULL);
  /* Index arguments are not constructor parameters in point or path cases. */
  ok &= domain("family Sz := zs | ss (pred : Sz)\n"
               "family V (A : Type 0) : Sz -> Type 0 := vn : V A zs "
               "| vc (item : A) : V A (ss zs) "
               "| seg (i : I) : V A zs [ ~i -> vn A, i -> vn A ]\n"
               "def result : Path Nat (fold 0 (fun a => a) refl (vc Nat 7)) 7 := refl", NULL);
  /* A transport's printed result must still inhabit the destination fibre. */
  ok &= normal_roundtrip_in("family Sz := zs | ss (pred : Sz)\n"
                            "family V (A : Type 0) : Sz -> Type 0 := vn : V A zs | vg (vgOf : A) : V A zs",
                            "V Nat zs", "transp (fun (i : I) => V Nat zs) i0 (vn Nat)");
  ok &= normal_roundtrip_in("family Sz := zs | ss (pred : Sz) "
                            "| edge (i : I) [ ~i -> zs, i -> ss zs ]\n"
                            "family V : Sz -> Type 0 := vn : V zs | vc : V (ss zs)",
                            "V (ss zs)", "transp (fun (i : I) => V (edge i)) i0 vn");
  ok &= normal_roundtrip_in("family Even := ez | es (oddPrev : Odd) "
                            "and Odd := os (evenPrev : Even)",
                            "Even", "transp (fun (i : I) => Even) i0 (es (os ez))");
  ok &= domain("family Even := ez | es (oddPrev : Odd) and Odd := os (evenPrev : Even)\n"
               "def result : Nat := fold 0 (fun n => natAdd n 1) (es (os ez))", "TYPE_MISMATCH");
  /* Block folds print their targets before their constructor cases. */
  ok &= normal_roundtrip_in("family Even := ez | es (oddPrev : Odd) and Odd := os (evenPrev : Even)",
                            "Even -> Nat", "fun x => fold Nat Unit 0 (fun u => 1) (fun n => unit) x");
  ok &= normal_roundtrip_in("family Even := ez | es (oddPrev : Odd) and Odd := os (evenPrev : Even)",
                            "Odd -> Unit", "fun x => fold Nat Unit 0 (fun u => 1) (fun n => unit) x");
  ok &= domain("family Even := ez | es (oddPrev : Odd) and Odd := os (evenPrev : Even)\n"
               "def point : Path Nat (fold Nat Unit 0 (fun u => 1) (fun n => unit) (es (os ez))) 1 := refl\n"
               "def other : Path Unit (fold Nat Unit 0 (fun u => 1) (fun n => unit) (os ez)) unit := refl", NULL);
  /* A recursive field of a sibling sort is typed at the target of that
     sort, and it folds at that sort. */
  ok &= domain("family Even := ez | es (oddPrev : Odd) and Odd := os (evenPrev : Even)\n"
               "def one : Path Nat (fold Nat Unit 0 (fun (u : Unit) => 1) (fun (n : Nat) => unit) (es (os ez))) 1 := refl", NULL);
  ok &= domain("family Even := ez | es (oddPrev : Odd) and Odd := os (evenPrev : Even)\n"
               "def two : Path (Option Nat) (fold (Option Nat) (Option Nat) (some 0) (fun (u : Option Nat) => bind u (fun (a : Nat) => natAdd a 1))"
               " (fun (n : Option Nat) => bind n (fun (a : Nat) => natAdd a 1)) (es (os ez))) (some 2) := refl", NULL);
  /* block-fold-extra: a block fold with an extra argument before the
     value. Without the arity test the extra argument is never read. */
  ok &= domain("family Even := ez | es (oddPrev : Odd) and Odd := os (evenPrev : Even)\n"
               "def bad : Nat := fold (Even -> Nat) Unit (fun (e : Even) => 0) (fun (u : Unit) => fun (e : Even) => 1) "
               "(fun (g : Even -> Nat) => unit) unit ez", "TYPE_MISMATCH");
  /* A path field over a sibling sort folds at that sibling. */
  ok &= domain("family Box := box (boxLeft : Item) (boxRight : Item) (boxPath : Path Item boxLeft boxRight) "
               "and Item := item\n"
               "def result : Path Nat 7 7 := fun (i : I) => "
               "fold Nat Unit (fun x y p => elim (fun (u : Unit) => Nat) 7 (p @ i)) unit (box item item refl)", NULL);
  /* Every sort's cases must use the scrutinee's parameter telescope. */
  ok &= domain("family F (m : Flag) := makeF (fValue : Nat) and G (n : Nat) := makeG\n"
               "def result : Unit := fold Unit Unit (fun x => unit) unit (makeG 7)", "TYPE_MISMATCH");
  ok &= domain("family F (m : Nat) := makeF (fValue : Nat) and G := makeG\n"
               "def result : Unit := fold Unit Unit (fun x => unit) unit makeG", "TYPE_MISMATCH");
  ok &= domain("family L (n : Nat) (e : Path Nat n n) := leftL (lValue : Nat) "
               "and R (n : Nat) (e : Path Nat n n) := rightR (rLeft : L n e)\n"
               "def firstL : Path Nat (fold Nat Unit (fun v => v) (fun v => unit) (leftL 7 refl 8)) 8 := refl\n"
               "def secondR : Path Unit (fold Nat Unit (fun v => v) (fun v => unit) (rightR 7 refl (leftL 7 refl 8))) unit := refl", NULL);
  /* Header folds must not see the zeroed, reserved constructor signatures. */
  ok &= domain("family A := a (n : Nat) and B (x : A) (y : fold Unit x) := b\n"
               "def value : B (a 0) unit := b (a 0) unit", "HIT_BOUNDARY");
  /* A later sort's universe propagates backwards through the block. */
  ok &= domain("family Low := low (high : High) and High := highCtor (big : Type 0)\n"
               "def small : Type 0 := Low", "TYPE_MISMATCH");
  ok &= domain("family Low := low (high : High) and High := highCtor (big : Type 0)\n"
               "def large : Type 1 := Low", NULL);
  ok &= domain("family F : ((G : Type 0) -> G -> G) -> Type 0 := "
               "mk (x : (T : Type 0) -> T -> T) : F x and G := g", NULL);
  ok &= domain("family F (G : Nat) : Path Nat G G -> Type 0 := mk (x : Path Nat G G) : F G x and G := g", NULL);
  ok &= domain("state State : Nat -> Type 0 := st (counter : Nat) : State counter", "REFUSE_STATE");
  ok &= domain("family U := u\n"
               "family T := pt (value : Nat) | arc (i : I) "
               "[ ~i -> pt (fold 0 u), i -> pt (fold 0 u) ]", NULL);
  ok &= domain("family T (n : Nat) := leafT (v : Nat) | nodeT (l : T 0) (r : T n)", "DOMAIN_FAMILY");
  /* A type constructor is a cell signature (S3, rule R1): a cons list, a
     value parameter, a parameter in no constructor, an and block and two
     generators for one parameter (open point QA1) are refused. */
  ok &= domain("family Lst (A : Type 0) := lstNil | lstCons (lstHead : A) (lstTail : Lst A)", "REFUSE_FORMER");
  ok &= domain("family Tagged (A : Type 0) (n : Nat) := tagged (taggedOf : A)", "REFUSE_FORMER");
  ok &= domain("family Phantom (A : Type 0) := phantom", "REFUSE_FORMER");
  ok &= domain("family Even (A : Type 0) := ez | es (oddPrev : Odd A) and Odd (A : Type 0) := os (evenPrev : Even A)", "REFUSE_FORMER");
  ok &= domain("family Two (A : Type 0) := genL (genLOf : A) | genR (genROf : A)", "REFUSE_FORMER");
  /* Aliases and indices must not hide type arguments from the cell check. */
  ok &= domain("def U : Type 1 := Type 0\n"
               "family AliasList (A : U) := aliasNil | aliasCons (aliasHead : A) (aliasTail : AliasList A)", "REFUSE_FORMER");
  ok &= domain("def U : Type 1 := Type 0\n"
               "family AliasCell (A : U) := aliasEta (aliasValue : A)", NULL);
  ok &= domain("family IndexedList : Type 0 -> Type 0 := idxNil (idxA : Type 0) : IndexedList idxA "
               "| idxCons (idxB : Type 0) (idxHead : idxB) (idxTail : IndexedList idxB) : IndexedList idxB", "REFUSE_FORMER");
  ok &= domain("def U : Type 1 := Type 0\n"
               "family IndexedAlias : U -> Type 0 := indexedAlias (indexedType : U) : IndexedAlias indexedType", "REFUSE_FORMER");
  ok &= domain("family Hkt (F : Type 0 -> Type 0) := hktNil | hktNode (hktValue : F Nat) (hktTail : Hkt F)", "REFUSE_FORMER");
  ok &= domain("def Kind : Type 1 := Type 0 -> Type 0\n"
               "family HktAlias (F : Kind) := hktAliasNil", "REFUSE_FORMER");
  /* Fixed operation labels are closed base data in a cell signature. */
  ok &= domain("family Labelled (A : Type 0) := labelledEta (labelledValue : A) "
               "| labelledNode (labelledTag : Nat) (labelledTail : Labelled A)", NULL);
  ok &= domain("family ClosedFn (A : Type 0) := closedEta (closedValue : A) "
               "| closedNode (closedLabel : (n : Nat) -> Path Nat n n) (closedTail : ClosedFn A)", NULL);
  ok &= domain("family BadLabel (A : Type 0) := badEta (badValue : A) "
               "| badNode (badLabel : Unit -> A) (badTail : BadLabel A)", "REFUSE_FORMER");
  ok &= domain("family Wrapped (A : Type 0) := wrappedEta (wrappedValue : A) "
               "| wrappedNode (wrappedTail : Option (Wrapped A))", "REFUSE_FORMER");
  ok &= domain("family F := makeF (field : Nat) (field : Flag)", "REFUSE_NAME");
  ok &= domain("family F := makeF (makeF : Nat)", "REFUSE_NAME");
  ok &= domain("family F := makeF (firstField : Nat) (secondField : Flag)", NULL);
  ok &= domain("family F := a (field : Nat) | b (field : Nat)", "REFUSE_NAME");
  ok &= domain("def s : Sum Nat Nat := inl 7\ndef bad : Sum Flag Nat := bind s (fun x => inr x)", "TYPE_MISMATCH");
  ok &= domain("family Lot (n : Nat) := makeLot (amount : Nat)\n"
               "def s : Sum Nat Nat := inl 0\n"
               "def f : (n : Nat) -> Nat -> Lot n := fun n x => makeLot n x\n"
               "def bad : (n : Nat) -> Lot n := first (pair (either f f s) 0)", "TYPE_MISMATCH");
  ok &= domain("def bad : Type 1 := Nat", "TYPE_MISMATCH");
  ok &= domain("def bad : Type 2 := Type 1", "TYPE_UNIVERSE");
  ok &= domain("family U := makeU (decode : Type 0)\ndef bad : Type 0 := U", "TYPE_MISMATCH");
  ok &= domain("family U := makeU (decode : Type 0)\nfamily W := makeW (wrapped : U)\ndef bad : Type 0 := W", "TYPE_MISMATCH");
  ok &= domain("family Box (A : Type 1) := box (unbox : A)\ndef bad : Type 0 := Box (Type 0)", "TYPE_MISMATCH");
  ok &= domain("family U := makeU (decode : Type 0)\ndef good : Type 1 := U", NULL);
  ok &= domain("def bad : Type 0 := Path (Type 0) Nat Nat", "TYPE_MISMATCH");
  ok &= domain("def good : Type 1 := Path (Type 0) Nat Nat", NULL);
  ok &= domain("def ConstNat : Nat -> Type 0 := fun n => Nat\n"
               "state State := makeState (count : Nat) (other : ConstNat count)\n"
               "def init : State := makeState 3 7\n"
               "def value : Path Nat (other init) 7 := refl", NULL);
  ok &= domain("state State := makeState (count : Nat) (proof : Path Nat count count)", "REFUSE_STATE");
  ok &= domain("family U := makeU (decode : Type 0)\n"
               "def bad : Type 0 := Path U (makeU Nat) (makeU Nat)", "TYPE_MISMATCH");
  ok &= domain("family U := makeU (decode : Type 0)\n"
               "def good : Type 1 := Path U (makeU Nat) (makeU Nat)", NULL);
  ok &= domain("family U := makeU (decode : Type 0)\n"
               "family W := makeW (proof : Path U (makeU Nat) (makeU Nat))\n"
               "def bad : Type 0 := W", "TYPE_MISMATCH");
  ok &= domain("family U := makeU (decode : Type 0)\n"
               "family W := makeW (proof : Path U (makeU Nat) (makeU Nat))\n"
               "def good : Type 1 := W", NULL);
  ok &= domain("def eta : (p : Prod Nat Nat) -> Path (Prod Nat Nat) (pair (first p) (second p)) p := fun p => refl", NULL);
  ok &= domain("def eta : (p : Sigma (n : Nat) (Path Nat n n)) -> Path (Sigma (n : Nat) (Path Nat n n)) (pack (witness p) (payload p)) p := fun p => refl", NULL);
  /* A cofamily is a cocell signature (S4, rule R1): one type parameter, one
     clause, exactly one observation `A`, and cofields `D A` or `E -> D A`
     with E closed. */
  ok &= domain("family Size := sz0 | szS (szPrev : Size)\n"
               "cofamily Strm (A : Type 0) := strmCorec (strmHead : A) (strmTail : Strm A)", NULL);
  ok &= domain("cofamily Tree (A : Type 0) := treeCorec (treeLabel : A) (treeLeft : Tree A) (treeRight : Tree A)", NULL);
  ok &= domain("family Lab := l0 | l1\n"
               "cofamily Br (A : Type 0) := brCorec (brHere : A) (brNext : Lab -> Br A)", NULL);
  ok &= domain("cofamily Ident (A : Type 0) := identCorec (identOut : A)", NULL);
  /* Closed labels are judged after normalization. Erased references to
     the parameter, self and earlier observations need no local context. */
  ok &= domain("family Lab := l0 | l1\n"
               "cofamily Br (A : Type 0) := brCorec (brHere : A) "
               "(brNext : ((fun (x : A) => Lab) brHere) -> Br A)\n"
               "def branch : Br Lab := brCorec Lab Lab (fun (s : Lab) => s) (fun (s : Lab) (e : Lab) => e) l0\n"
               "def branchLaw : Path Lab (brHere Lab (brNext Lab branch l1)) l1 := refl", NULL);
  ok &= domain("family Lab := l0 | l1\n"
               "cofamily Br (A : Type 0) := brCorec (brHere : A) "
               "(brNext : ((fun (T : Type 0) => Lab) (Br A)) -> Br A)", NULL);
  ok &= domain("cofamily Hi (A : Type 1) := hiCorec (hiOut : A) "
               "(hiType : Type 0 -> Hi A) (hiNat : Nat -> Hi A)", NULL);
  ok &= domain("cofamily Dep (A : Type 0) := depCorec (depOut : A) "
               "(depNext : Path A depOut depOut -> Dep A)", "REFUSE_FORMER");
  ok &= domain("def U : Type 1 := Type 0\n"
               "cofamily AliasCo (A : U) := aliasCoCorec (aliasCoOut : A) (aliasCoNext : AliasCo A)", NULL);
  ok &= domain("cofamily Np := npCorec (npOut : Nat)", "REFUSE_FORMER");
  ok &= domain("family Lab := l0 | l1\n"
               "cofamily Vp (n : Lab) := vpCorec (vpOut : Lab)", "REFUSE_FORMER");
  ok &= domain("cofamily Tp (A : Type 0) (B : Type 0) := tpCorec (tpOut : A)", "REFUSE_FORMER");
  ok &= domain("family Lab := l0 | l1\n"
               "cofamily Ix (A : Type 0) : Lab -> Type 0 := ixCorec (ixOut : A) : Ix A l0", "REFUSE_FORMER");
  ok &= domain("cofamily Ab (A : Type 0) := abCorec (abOut : A) and Other := other", "REFUSE_FORMER");
  ok &= domain("cofamily No (A : Type 0) := noCorec (noNext : No A)", "REFUSE_FORMER");
  ok &= domain("cofamily Two (A : Type 0) := twoCorec (twoA : A) (twoB : A)", "REFUSE_FORMER");
  ok &= domain("family Lab := l0 | l1\n"
               "cofamily Tg (A : Type 0) := tgCorec (tgOut : A) (tgTag : Lab)", "REFUSE_FORMER");
  ok &= domain("family Lab := l0 | l1\n"
               "cofamily Dl (A : Type 0) := dlCorec (dlOut : A) (dlNext : Dl Lab)", "REFUSE_FORMER");
  ok &= domain("cofamily Dd (A : Type 0) := ddCorec (ddOut : A) (ddNext : Dd (Dd A))", "REFUSE_FORMER");
  ok &= domain("cofamily Ad (A : Type 0) := adCorec (adOut : A) (adNext : A -> Ad A)", "REFUSE_FORMER");
  ok &= domain("cofamily Pf (A : Type 0) := pfCorec (pfOut : A) (pfT : Pf A) (pfP : Path (Pf A) pfT pfT)", "REFUSE_FORMER");
  ok &= domain("cofamily Cf (A : Type 0) := cfCorec (cfOut : A) (cfNext : Cf A -> List (Cf A))", "REFUSE_FORMER");
  ok &= domain("cofamily Lu (A : Type 0) := luCorec (luOut : A) (luNext : Type 0 -> Lu A)", "REFUSE_FORMER");
  /* `sealed family` and `law def` are domain-only modifiers (the law-only rule).
     A sealed family is a cell monad; a program cannot use either. */
  ok &= domain("sealed family Sl (A : Type 0) := slEta (slOf : A)", NULL);
  ok &= domain("sealed family Sl (A : Type 0) := slEta (slOf : A)\n"
               "law def slOut : (A : Type 0) -> Sl A -> A := fun A c => fold (fun a => a) c", NULL);
  ok &= domain("sealed family Sc := sc0 | sc1", "REFUSE_FORMER");
  ok &= guest("sealed family Sl (A : Type 0) := slEta (slOf : A)", "REFUSE_BASE");
  ok &= guest("law def lawId : Type 1 := Type 0", "REFUSE_DATA");
  /* slOut is a law def (the law-only rule): a guest use outside a law type is
     refused, a use in a Trunc1 argument is not law-only, and a program
     def cannot take the name of the law def. */
  ok &= law_guest("def peek : Sl Size -> Size := fun c => slOut Size c", "REFUSE_LAW");
  ok &= law_guest("def settle : (c : Sl Size) -> Trunc1 (Path Size (slOut Size c) sz0) -> Size :=\n"
                  "  fun c p => sz0", NULL);
  ok &= law_guest("def slOut : Size := sz0", "REFUSE_NAME");
  /* The generated names are R4 names: a bisimulation name, a destructor
     name and a corecursor name that an earlier def holds are refused. */
  ok &= domain("def StrmBisim : Type 1 := Type 0\n"
               "cofamily Strm (A : Type 0) := strmCorec (strmHead : A) (strmTail : Strm A)", "REFUSE_NAME");
  ok &= domain("def strmTail : Type 1 := Type 0\n"
               "cofamily Strm (A : Type 0) := strmCorec (strmHead : A) (strmTail : Strm A)", "REFUSE_NAME");
  ok &= domain("def strmCorec : Type 1 := Type 0\n"
               "cofamily Strm (A : Type 0) := strmCorec (strmHead : A) (strmTail : Strm A)", "REFUSE_NAME");
  /* The elaborated destructors and corecursor compute by conversion: the
     head of the corecursor is the observation of the seed, and its tail is
     the corecursor at the next seed. */
  ok &= domain("family Size := sz0 | szS (szPrev : Size)\n"
               "cofamily Strm (A : Type 0) := strmCorec (strmHead : A) (strmTail : Strm A)\n"
               "def nats : Strm Size := strmCorec Size Size (fun (s : Size) => s) (fun (s : Size) => szS s) sz0\n"
               "def headLaw : Path Size (strmHead Size nats) sz0 := refl\n"
               "def tailLaw : Path (Strm Size) (strmTail Size nats) (strmCorec Size Size (fun (s : Size) => s) (fun (s : Size) => szS s) (szS sz0)) := refl", NULL);
  ok &= domain("family Lab := l0 | l1\n"
               "cofamily Br (A : Type 0) := brCorec (brHere : A) (brNext : Lab -> Br A)\n"
               "def brStep : Lab -> Lab -> Lab := fun (s : Lab) (e : Lab) => e\n"
               "def brAll : Br Lab := brCorec Lab Lab (fun (s : Lab) => s) brStep l0\n"
               "def brLaw : Path Lab (brHere Lab (brNext Lab brAll l1)) l1 := refl", NULL);
  ok &= normal_roundtrip("Nat -> (A : Type 0) -> A -> A",
    "fun (i0 : Nat) (A : Type 0) (a : A) => transp (fun (i : I) => A) (~i1) a");
  /* Guest mode (orbit-lang S3): a program with no kit name checks, and a Nat
     literal is a kit item. The second row passes in kit mode only if the mode
     is wrong. */
  ok &= guest("def keep : Sum Unit Unit -> Sum Unit Unit := fun c => c", NULL);
  ok &= guest("def three : Nat := 3", "REFUSE_KIT");
  /* S8b: the machine Word. The domain file can use Word, its ops and its
     literals. A guest program gets REFUSE_WORD for a Word literal. */
  ok &= domain("def wordKeep : Word -> Word := fun (x : Word) => wAdd x 0x1fw", NULL);
  ok &= domain("def wordComp : Path Word (hcomp Word i0 (fun (i : I) => [ ]) 7w) 7w := refl", NULL);
  ok &= domain("def wordTube : PathP (fun (j : I) => Path Word "
               "(hcomp Word j (fun (i : I) => [ j -> 7w ]) 7w) 7w) refl refl := fun j => refl", NULL);
  ok &= guest("def wordLit : Unit := 31w", "REFUSE_WORD");
  /* S8b2: a guest program gets REFUSE_WORD for the builtin feMulC. */
  ok &= guest("def mulUse : Unit := feMulC", "REFUSE_WORD");
  /* S8b2: and for the builtin ptMulC (Q-S8b-4 (a)). */
  ok &= guest("def ptUse : Unit := ptMulC", "REFUSE_WORD");
  /* S8c: and for the builtin pairCheckC (Q-S8c-2 (a)). */
  ok &= guest("def pairUse : Unit := pairCheckC", "REFUSE_WORD");
  /* S9 (Q-S9-2 (a), OI-34): the Seed names of the domain. The domain file
     can declare and use them. A guest program gets REFUSE_WORD for a use,
     and a guest local can have one of the names. */
  ok &= domain("family Seed := seed8 (sd0 : Word)\n"
               "def keepSeed : Seed -> Seed := fun (x : Seed) => x", NULL);
  ok &= guest("def keepSeed : Seed -> Seed := fun (x : Seed) => x", "REFUSE_WORD");
  ok &= guest("def hideSeed : Unit -> Unit := fun (sd0 : Unit) => sd0", NULL);
  if (ok) puts("domain regressions: passed");
  return ok ? 0 : 1;
}
