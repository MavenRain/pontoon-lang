/* The HTTP/x402/MCP server `build/langc-serve` (S17b; Q-S17-1 to Q-S17-15). */
#ifndef PONTOON_SERVE_SERVE_H
#define PONTOON_SERVE_SERVE_H

#include <stddef.h>
#include <stdio.h>

#include "x402.h"
#include "prices.h"

typedef struct {
  const X402Network *network;
  const char *pay_to;
  const char *facilitator_url;
  const char *asset;
  const char *asset_name;
  const char *public_url;
  const char *langc_path;
  const char *work_dir;
  int kit_mode;
  int io_timeout_ms;
  int tool_timeout_ms;
  FILE *count_log;
  unsigned long seq;
  PricesCache prices;
} ServeConfig;

/* Handles one HTTP request on FD, writes one reply, and appends one line to
   CFG->count_log. Returns 1 when a reply was written, 0 when no complete
   request arrived before the read deadline. */
int serve_handle_http(int fd, ServeConfig *cfg);

#endif
