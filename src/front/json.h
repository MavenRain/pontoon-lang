/* The `langc check --json` writer (S9, Q-S9-3 (a)). The escapes and the
   key order of barter-lang src/front/json.c. */
#ifndef LANG_FRONT_JSON_H
#define LANG_FRONT_JSON_H

#include <stdio.h>

#include "front/check.h"

/* Writes TEXT as a JSON string: `"`, `\\`, newline and tab get a short
   escape, other control bytes `\u00XX`, an invalid UTF-8 byte `\ufffd`,
   valid UTF-8 raw. */
void json_string_n(const char *text, size_t len, FILE *out);
void json_string(const char *text, FILE *out);
/* One row of the diagnostic code table (src/front/codes.c): CODE, its
   fixed hint for `langc check --json` and `langc explain CODE`, the
   docs/host/README.md section that names it, and its kernel code when
   CODE is one of the 7 mapped refusal codes (else NULL). */
typedef struct {
  const char *code;
  const char *hint;
  const char *section;
  const char *kernel;
} CodeRow;

/* The fixed hint of CODE (src/front/codes.c), or NULL when CODE has no
   row. */
const char *code_hint(const char *code);
/* The number of diagnostic code rows in src/front/codes.c (71 rows). */
size_t code_count(void);
/* Code row INDEX in src/front/codes.c, or NULL when INDEX is not below
   code_count(). */
const CodeRow *code_at(size_t index);
/* The row of CODE in src/front/codes.c, or NULL when CODE has no row. */
const CodeRow *code_find(const char *code);
/* Writes the one-line object of `langc check --json` and a newline:
   `{"diagnostics":[...],"progress":{...}}`. DIAG gives the one diagnostic
   when DIAG->set, else the list is empty. The diagnostic keys are code,
   kernel, file, line, col, def, message, hint in this order. kernel is
   null when the kernel code is CODE, def is null when there is no def,
   line and col are null when there is no position. PATH is the program
   file, as given. Returns 1 after flushing the line, or 0 on a write
   or flush error. */
int json_check(FILE *out, const char *path, const Diag *diag, const CheckProgress *progress);
/* Writes the one-line T5 static JSON report of `langc [--kit] report PROG`
   (S12, Q-S12-1 (a), Q-S12-2 (a)) and a newline. Returns 1 after flushing
   the line, or 0 on a write or flush error. */
int json_report(FILE *out, const char *path, CheckMode mode, int ok, const Diag *diag, const CheckProgress *progress, Machine *m);

#endif
