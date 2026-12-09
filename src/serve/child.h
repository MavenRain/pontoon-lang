/* Child process runner (`langc [--kit] mcp`) and per-request workspace file
   packer for `langc-serve` (S17b; Q-S17-1 (a), Q-S17-6 (a), Q-S17-11 (a),
   Q-S17-12 (a)). */
#ifndef PONTOON_SERVE_CHILD_H
#define PONTOON_SERVE_CHILD_H

#include <stddef.h>

#include "mcp.h"

#define SERVE_WORKDIR_MAX 1024
#define SERVE_TOOL_TIMEOUT_DEFAULT_SEC 30
#define SERVE_TOOL_TIMEOUT_MAX_SEC 300

/* Resolves LEAF beside ARGV0, searching PATH when ARGV0 has no slash.
   Returns 1 on success, 0 when lookup fails or DST is too small. */
int serve_sibling_path(const char *argv0, const char *leaf, char *dst, size_t cap);

/* Creates a fresh private directory (mode 0700) directly inside WORK_DIR and
   stores its path in OUT_DIR. Returns 1 on success, 0 on failure. */
int serve_workdir_make(const char *work_dir, char *out_dir, size_t cap);

/* Removes all regular files inside DIR and then removes DIR itself. */
void serve_workdir_clean(const char *dir);

/* Spawns LANGC_PATH [ --kit ] mcp, writes REQ_LINE[0..REQ_LEN) to stdin,
   reads stdout up to REPLY_CAP bytes within TIMEOUT_MS, and waits for exit 0.
   On success returns 1 and sets *OUT_BUF (heap, NUL-terminated) and *OUT_LEN.
   On timeout, signal, non-zero exit, or overflow returns 0 (*OUT_BUF = NULL). */
int serve_child_run(const char *langc_path, int kit_mode, const char *req_line, size_t req_len, int timeout_ms,
                    size_t reply_cap, char **out_buf, size_t *out_len);

/* Returns 1 when TOOL writes output files into a server-owned workspace
   (build, t2, t3, t4), else 0. */
int serve_tool_has_files(McpTool tool);

/* For a successful file-producing tool reply ending with `,"isError":false}}\n`,
   reads the expected output files from REQ_DIR (rejecting symlinks and missing
   files), Base64-encodes them into `"files":[{"name":...,"encoding":"base64",
   "data":...}]`, and verifies the final reply length <= REPLY_CAP.
   Returns 1 and sets *OUT_BUF and *OUT_LEN on success, 0 on any error or overflow. */
int serve_pack_files(McpTool tool, const char *item_name, const char *req_dir, const char *child_line,
                     size_t child_len, size_t reply_cap, char **out_buf, size_t *out_len);

#endif
