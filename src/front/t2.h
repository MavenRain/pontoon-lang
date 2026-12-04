/* The T2 Noir relation exporter (`langc [--kit] t2 [-o DIR] NAME PROG`,
   S13, Q-S13-1 (a), Q-S13-2 (a)). */
#ifndef LANG_FRONT_T2_H
#define LANG_FRONT_T2_H

#include <stdio.h>

#include "front/check.h"

/* Returns 1 when NAME is one of the 6 T2 relation names (swap, attest, quote,
   relref, elig, share), else 0. */
int t2_find_relation(const char *name);

/* Validates the checked DL digest definition and globals for relation NAME in
   M, then writes main.nr to OUT (when OUT_DIR is NULL) or writes
   OUT_DIR/main.nr and OUT_DIR/Nargo.toml (when OUT_DIR is non-NULL).
   Returns 0 on success, 1 on refusal/drift (T2_DRIFT), or 2 on IO/OOM. */
int t2_export(Arena *arena, const Machine *m, const char *name, const char *out_dir, FILE *out, Diag *diag);

#endif
