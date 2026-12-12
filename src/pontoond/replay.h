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

typedef enum {
  REPLAY_STAGE_NONE = 0,
  REPLAY_STAGE_GENESIS,
  REPLAY_STAGE_ENTRY,
  REPLAY_STAGE_SUMMARY
} ReplayStage;

typedef enum {
  REPLAY_KIND_ATTEST = 0,
  REPLAY_KIND_QUOTE,
  REPLAY_KIND_RELEASE,
  REPLAY_KIND_REFUND,
  REPLAY_KIND_ADD,
  REPLAY_KIND_REMOVE,
  REPLAY_KIND_AMEND,
  REPLAY_KIND_BATCH
} ReplayEntryKind;

typedef struct {
  uint64_t domain, token, asset, credit, shares;
} ReplayPool;

typedef struct {
  uint64_t domain, token, fee_bps, cap;
} ReplayPoolRule;

typedef struct {
  uint64_t domain, min_depth;
} ReplayDepth;

typedef struct {
  uint64_t threshold, delay, batch_min, members;
  ReplayPoolRule *rules; size_t n_rules;
  ReplayDepth *depths; size_t n_depths;
  uint64_t *prices; size_t n_prices;
} ReplayParams;

typedef struct {
  uint64_t index, height;
  ReplayEntryKind kind;
  int use_cur;
  int accepted;
  uint64_t reason;
} ReplayVerdict;

typedef struct {
  ReplayStatus status;
  uint64_t reason;
  ReplayStage rejected_stage;
  uint64_t rejected_index, rejected_height;
  int parity;
  int has_final;
  int has_totals;
  ReplayPool *genesis_pools; size_t n_genesis_pools;
  ReplayPool *final_pools; size_t n_final_pools;
  ReplaySummary summary;
  uint64_t ss_at, amendments;
  ReplayParams cur, next;
  uint64_t entries_total;
  ReplayVerdict *verdicts; size_t n_verdicts;
} ReplayReport;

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

/* Replays LOG_PATH step-by-step into REP (with direct govReplayT1 parity check
   on <= 16 non-amend logs unless opts->force_step is set). */
ReplayStatus replay_run_report(WasmModule *mod, WasmInstance *inst,
                               const char *log_path, const ReplayOpts *opts,
                               ReplayReport *rep, char *errbuf, size_t errcap);
void replay_report_free(ReplayReport *rep);
/* Writes REP as one deterministic T5 JSON line and a newline. Returns 1 on ok. */
int replay_write_json(FILE *out, const ReplayReport *rep);

#endif
