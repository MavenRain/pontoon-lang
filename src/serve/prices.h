/* Governed price loader and stat cache for `langc serve` (S17a2; Q-S17-4 (a),
   Q-S17-10 (a)). Runs `pontoond replay --json MODULE.wasm LOG.txt` in a child
   process, requires verdict "accept", and reads `governance.next.prices` as
   exactly 3 integer cents entries in 1..20 (tier 1, tier 2, tier 3). Zero
   hardcoded prices; zero stale prices on reload failure. */
#ifndef PONTOON_SERVE_PRICES_H
#define PONTOON_SERVE_PRICES_H

#include <stddef.h>
#include <stdint.h>

#include "x402.h"

/* Hard cap on `pontoond replay --json` stdout, in bytes (64 KiB). */
#define PRICES_JSON_MAX ((size_t)65536)
/* Child wall-clock deadline for one `pontoond replay --json` call, in ms. */
#define PRICES_TIMEOUT_MS 10000
/* Maximum stored path length (with NUL). */
#define PRICES_PATH_MAX 1024

typedef struct {
  char pontoond_path[PRICES_PATH_MAX];
  char module_path[PRICES_PATH_MAX];
  char log_path[PRICES_PATH_MAX];
  X402Prices prices;
  int valid;
  int has_stat;
  uint64_t stat_dev;
  uint64_t stat_ino;
  uint64_t stat_size;
  int64_t stat_mtime_sec;
  int64_t stat_mtime_nsec;
  uint64_t reloads;
} PricesCache;

/* Parses one `pontoond replay --json` JSON document. Returns 1 and fills OUT
   when `verdict` is "accept" and `governance.next.prices` has exactly 3
   integer entries in 1..20. On 0, zeros OUT and writes a short message to
   ERR (if ERR != NULL and ERR_CAP > 0). */
int prices_parse_replay_json(const char *json, size_t len, X402Prices *out, char *err, size_t err_cap);

/* Runs `pontoond replay --json MODULE_PATH LOG_PATH` in a child process and
   parses its stdout. Returns 1 on success, 0 on refusal or error. */
int prices_load(const char *pontoond_path, const char *module_path, const char *log_path, X402Prices *out, char *err,
                size_t err_cap);

/* Initializes C and performs the initial load. Returns 1 on success, 0 on
   failure (with C->valid = 0). */
int prices_cache_init(PricesCache *c, const char *pontoond_path, const char *module_path, const char *log_path,
                      char *err, size_t err_cap);

/* Checks stat(C->log_path). Returns 1 without forking when the log metadata
   is unchanged and C->valid is 1. Reloads when the log changed. On stat or
   reload failure, clears C->valid (no stale price) and returns 0. */
int prices_cache_refresh(PricesCache *c, char *err, size_t err_cap);

#endif
