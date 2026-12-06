/* Committee member mode for pontoon-lang S15c (pontoond).
 * TCP mesh, length-prefixed framing, OS getentropy seed input, and a
 * protocol-agnostic plan VM running Wasm module entries in-process.
 * Zero domain protocol logic and zero host imports. */
#ifndef PONTOON_MEMBER_H
#define PONTOON_MEMBER_H

#include "wasm_interp.h"

#include <stdint.h>

enum {
  MEMBER_MAX_N = 5u,
  MEMBER_FRAME_CAP = 16777216u,   /* 16 MiB frame body cap */
  MEMBER_TIMEOUT_DEFAULT = 30000u,
  MEMBER_TIMEOUT_MAX = 600000u,
  MEMBER_SEED_BYTES = 32u,
  MEMBER_SEED_WORDS = 8u
};

/* Runs the `pontoond member` subcommand (argv[0]="pontoond", argv[1]="member").
 * Exit codes: 0 ok, 1 refused (ABORT sent to live peers), 2 usage/IO/load. */
int cmd_member(int argc, char **argv);

#endif
