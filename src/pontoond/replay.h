/* Log parser and replay driver for pontoon-lang S11 (pontoond).
 * Pure verifier: dispatches all rule checks to the compiled T1 Wasm module. */
#ifndef PONTOON_REPLAY_H
#define PONTOON_REPLAY_H

#include "wasm_interp.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

typedef enum { REPLAY_ACCEPT = 0, REPLAY_REJECT = 1, REPLAY_ERROR = 2 } ReplayStatus;
typedef enum { REPLAY_LINE_OK, REPLAY_LINE_IO, REPLAY_LINE_NUL } ReplayLineError;

typedef struct {
  int force_step, show_stats;
  uint64_t step_limit;
} ReplayOpts;

typedef struct {
  uint64_t at, pools, moves, nf, hold, pay, rel;
  uint64_t pool_asset, pool_credit, pool_shares, hold_shares;
  uint64_t pay_asset, pay_credit, rel_amount;
} ReplaySummary;

/* Parses an unsigned 64-bit decimal or 0x hex word with optional 'w' suffix. */
int replay_parse_u64(const char *s, uint64_t *out);
/* Reads one dynamic line from F (strips trailing CR/LF) and reports input errors. */
char *replay_read_line(FILE *f, ReplayLineError *err);
const char *replay_line_error(ReplayLineError err);
/* Returns the exact domain Reason name for codes 0..14, or NULL if out of range. */
const char *replay_reason_str(uint64_t code);

/* Parses LOG_PATH and replays it against MOD/INST using OPTS. */
ReplayStatus replay_run_file(WasmModule *mod, WasmInstance *inst,
                             const char *log_path, const ReplayOpts *opts,
                             ReplaySummary *summary_out, uint64_t *reason_out,
                             char *errbuf, size_t errcap);

#endif
