/* The T4 Bristol Fashion Boolean circuit exporter for WRK authenticated
   garbling (Wang, Ranellucci and Katz, CCS 2017; Q-S0-24 (a), Q-S1-7 (a),
   Q-S0-20 (a), Q-S15-1 (a) to Q-S15-3 (a)). */
#ifndef LANG_FRONT_T4_H
#define LANG_FRONT_T4_H

#include <stdint.h>
#include <stdio.h>

#include "front/check.h"

enum {
  T4_WIDTH = 64u,
  T4_WIDE = 128u,
  T4_MAX_BALLOTS = 64u
};

typedef enum {
  T4_CIRC_QUOTE = 0,
  T4_CIRC_QUOTE_LEG = 1,
  T4_CIRC_TALLY = 2
} T4CircuitId;

int t4_find_circuit(const char *name);

/* Validates checked domain definitions in M without running the evaluator,
   builds the pure {AND, XOR, INV} LSB-first Bristol Fashion circuit for NAME
   (`quote`, `quote-leg`, or `tally`), and writes NAME.bristol on OUT (or
   atomically writes OUT_DIR/NAME.bristol and OUT_DIR/NAME.json).
   Returns 0 ok, 1 on T4_DRIFT, 2 on USAGE / IO / OOM. */
int t4_export(Arena *arena, const Machine *m, const char *name,
              const char *out_dir, FILE *out, Diag *diag);

#endif
