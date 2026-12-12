#include "pontoond/replay.h"
#include "pontoond/wasm_interp.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HEADER 0x00, 0x61, 0x73, 0x6D, 0x01, 0x00, 0x00, 0x00
#define I64_RESULT 1, 5, 1, 0x60, 0, 1, 0x7E
#define ONE_FUNCTION 3, 2, 1, 0
#define I64_18 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, \
               0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E
#define I64_40 I64_18, I64_18, 0x7E, 0x7E, 0x7E, 0x7E
#define I64_13 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, \
               0x7E, 0x7E, 0x7E, 0x7E

static void expect_call(const unsigned char *bytes, size_t len,
                        const uint64_t *args, uint32_t argc, uint64_t expected) {
  WasmModule *mod = NULL;
  WasmInstance *inst = NULL;
  uint64_t result = 0u;
  assert(wasm_module_load(bytes, len, &mod, NULL, 0u) == WASM_OK);
  assert(wasm_module_validate_all(mod, NULL, NULL, 0u) == WASM_OK);
  assert(wasm_instance_new(mod, &inst) == WASM_OK);
  assert(wasm_call(inst, 0u, args, argc, WASM_STEP_LIMIT_DEFAULT,
                   &result, NULL, NULL, 0u) == WASM_OK);
  assert(result == expected);
  wasm_instance_free(inst);
  wasm_module_free(mod);
}

static unsigned char *write_uleb(unsigned char *out, uint32_t n) {
  while (n >= 128u) {
    *out++ = (unsigned char)((n & 127u) | 128u);
    n >>= 7u;
  }
  *out++ = (unsigned char)n;
  return out;
}

static void stack_limit(void) {
  static const unsigned char prefix[] = {HEADER, I64_RESULT, ONE_FUNCTION, 10};
  /* Fill all operand slots with i64.const 7, then return the top value. */
  uint32_t body_len = 2u * WASM_VSTACK_CAP + 3u, i;
  unsigned char size_bytes[5];
  size_t size_len = (size_t)(write_uleb(size_bytes, body_len) - size_bytes);
  unsigned char *bytes = malloc(sizeof prefix + body_len + size_len + 6u), *out;
  assert(bytes != NULL);
  memcpy(bytes, prefix, sizeof prefix);
  out = write_uleb(bytes + sizeof prefix, 1u + (uint32_t)size_len + body_len);
  *out++ = 1; /* One function body. */
  memcpy(out, size_bytes, size_len);
  out += size_len;
  *out++ = 0; /* No locals. */
  for (i = 0u; i < WASM_VSTACK_CAP; i++) {
    *out++ = 0x42; *out++ = 7;
  }
  *out++ = 0x0F; *out++ = 0x0B;
  expect_call(bytes, (size_t)(out - bytes), NULL, 0u, 7u);
  free(bytes);
}

static void trunc_counts(void) {
  static const unsigned char bad_type[] = {HEADER, 1, 5, 0xFF, 0xFF, 0xFF, 0xFF, 0x0F};
  static const unsigned char bad_func[] = {HEADER, 3, 5, 0xFF, 0xFF, 0xFF, 0xFF, 0x0F};
  static const unsigned char bad_glob[] = {HEADER, 6, 1, 64};
  static const unsigned char bad_exp[] = {HEADER, 7, 5, 0xFF, 0xFF, 0xFF, 0xFF, 0x0F};
  WasmModule *mod = NULL;
  assert(wasm_module_load(bad_type, sizeof bad_type, &mod, NULL, 0u) == WASM_ERR_TRUNCATED);
  assert(wasm_module_load(bad_func, sizeof bad_func, &mod, NULL, 0u) == WASM_ERR_TRUNCATED);
  assert(wasm_module_load(bad_glob, sizeof bad_glob, &mod, NULL, 0u) == WASM_ERR_TRUNCATED);
  assert(wasm_module_load(bad_exp, sizeof bad_exp, &mod, NULL, 0u) == WASM_ERR_TRUNCATED);
}

static void whole_module_validate(void) {
  /* Func 0 is valid () -> i64; uncalled func 1 has an i32 result mismatch. */
  static const unsigned char mod_bytes[] = {
    HEADER, I64_RESULT, 3, 3, 2, 0, 0,
    10, 11, 2, 4, 0, 0x42, 7, 0x0B, 4, 0, 0x41, 0, 0x0B
  };
  WasmModule *mod = NULL;
  WasmInstance *inst = NULL;
  assert(wasm_module_load(mod_bytes, sizeof mod_bytes, &mod, NULL, 0u) == WASM_OK);
  assert(wasm_instance_new(mod, &inst) == WASM_ERR_VALIDATE);
  assert(inst == NULL);
  wasm_module_free(mod);
}

static void write_attest_log(const char *path, unsigned count, int reuse_first) {
  FILE *f = fopen(path, "wb");
  unsigned i;
  assert(f != NULL);
  fputs("params 2 10 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0\ndepth 1 5\n", f);
  for (i = 1u; i <= count; i++) {
    unsigned nf = (reuse_first && i == count) ? 1u : i;
    fprintf(f, "attest %u 1 1 3 100 77 %u 2 1 1 10\n", i, nf);
  }
  assert(fclose(f) == 0);
}

static void replay_regressions(void) {
  /* Void-returning govReplayT1 must be refused with REPLAY_ERROR. */
  static const unsigned char void_mod[] = {
    HEADER,
    1, 23, 1, 0x60, 19, I64_18, 0x7E, 0,
    3, 2, 1, 0,
    5, 4, 1, 1, 4, 4,
    7, 24, 2,
      6, 'm', 'e', 'm', 'o', 'r', 'y', 2, 0,
      11, 'g', 'o', 'v', 'R', 'e', 'p', 'l', 'a', 'y', 'T', '1', 0, 0,
    10, 4, 1, 2, 0, 0x0B
  };
  /* Minimal govReplayT1 + attestT1 checking nullifier membership in mem[192]. */
  static const unsigned char chunk_hdr[] = {
    HEADER,
    1, 41, 2, 0x60, 19, I64_18, 0x7E, 1, 0x7E, 0x60, 13, I64_13, 1, 0x7E,
    3, 3, 2, 0, 1,
    5, 4, 1, 1, 4, 4,
    7, 35, 3,
      6, 'm', 'e', 'm', 'o', 'r', 'y', 2, 0,
      11, 'g', 'o', 'v', 'R', 'e', 'p', 'l', 'a', 'y', 'T', '1', 0, 0,
      8, 'a', 't', 't', 'e', 's', 't', 'T', '1', 0, 1
  };
  static const unsigned char b0[] = {0, 0x41, 0, 0x42, 0, 0x37, 3, 0, 0x42, 0, 0x0B};
  static const unsigned char b1[] = {
    1, 2, 0x7E,
    0x41, 0, 0x29, 3, 0xC0, 0x01, 0x21, 13,
    0x02, 0x40, 0x03, 0x40,
      0x20, 14, 0x20, 13, 0x5A, 0x0D, 1,
      0x20, 14, 0x42, 3, 0x86, 0xA7, 0x29, 3, 0xC8, 0x01,
      0x20, 7, 0x51, 0x04, 0x40,
        0x41, 0, 0x42, 1, 0x37, 3, 0,
        0x41, 0, 0x42, 3, 0x37, 3, 8,
        0x42, 0, 0x0F,
      0x0B,
      0x20, 14, 0x42, 1, 0x7C, 0x21, 14, 0x0C, 0,
    0x0B, 0x0B,
    0x41, 0, 0x42, 0, 0x37, 3, 0, 0x42, 0, 0x0B
  };
  unsigned char chunk_mod[sizeof chunk_hdr + 8u + sizeof b0 + sizeof b1];
  unsigned char *p = chunk_mod;
  WasmModule *mod = NULL; WasmInstance *inst = NULL;
  ReplayOpts opts = {0, 0, WASM_STEP_LIMIT_DEFAULT};
  ReplaySummary sum; uint64_t why = 0u; char eb[128], path[96];

  snprintf(path, sizeof path, "/tmp/pontoond-host-%lx.log", (unsigned long)(uintptr_t)&opts);
  write_attest_log(path, 1u, 0);
  assert(wasm_module_load(void_mod, sizeof void_mod, &mod, NULL, 0u) == WASM_OK);
  assert(wasm_instance_new(mod, &inst) == WASM_OK);
  assert(replay_run_file(mod, inst, path, &opts, &sum, &why, eb, sizeof eb) == REPLAY_ERROR);
  wasm_instance_free(inst); wasm_module_free(mod);

  memcpy(p, chunk_hdr, sizeof chunk_hdr); p += sizeof chunk_hdr;
  *p++ = 10; *p++ = (unsigned char)(1u + 1u + sizeof b0 + 1u + sizeof b1); *p++ = 2;
  *p++ = (unsigned char)sizeof b0; memcpy(p, b0, sizeof b0); p += sizeof b0;
  *p++ = (unsigned char)sizeof b1; memcpy(p, b1, sizeof b1); p += sizeof b1;
  assert(wasm_module_load(chunk_mod, (size_t)(p - chunk_mod), &mod, NULL, 0u) == WASM_OK);
  assert(wasm_instance_new(mod, &inst) == WASM_OK);
  write_attest_log(path, 1026u, 0);
  assert(replay_run_file(mod, inst, path, &opts, &sum, &why, eb, sizeof eb) == REPLAY_ACCEPT);
  assert(sum.moves == 1026u && sum.nf == 1026u);
  write_attest_log(path, 1026u, 1);
  assert(replay_run_file(mod, inst, path, &opts, &sum, &why, eb, sizeof eb) == REPLAY_REJECT);
  assert(why == 3u);
  remove(path);
  wasm_instance_free(inst); wasm_module_free(mod);
}

static void write_text_file(const char *path, const char *text) {
  FILE *f = fopen(path, "wb");
  assert(f != NULL);
  assert(fputs(text, f) != EOF);
  assert(fclose(f) == 0);
}

static void read_report_json(const ReplayReport *rep, char *buf, size_t cap) {
  FILE *f = tmpfile();
  size_t n;
  assert(f != NULL);
  assert(replay_write_json(f, rep));
  rewind(f);
  n = fread(buf, 1u, cap - 1u, f);
  buf[n] = '\0';
  fclose(f);
}

static void report_regressions(void) {
  /* Synthetic module exporting govReplayT1 (19->1) and govAmendT1 (42->1):
     - ot < 2 -> reject belowTMin (11)
     - od == 55 -> accept with pool_asset=42 (triggers direct/step mismatch)
     - else -> accept with pools=2, asset=20, credit=20, shares=20 */
  static const unsigned char hdr[] = {
    HEADER,
    1, 70, 2, 0x60, 19, I64_18, 0x7E, 1, 0x7E, 0x60, 42, I64_40, 0x7E, 0x7E, 1, 0x7E,
    3, 3, 2, 0, 1,
    5, 4, 1, 1, 4, 4,
    7, 37, 3,
      6, 'm', 'e', 'm', 'o', 'r', 'y', 2, 0,
      11, 'g', 'o', 'v', 'R', 'e', 'p', 'l', 'a', 'y', 'T', '1', 0, 0,
      10, 'g', 'o', 'v', 'A', 'm', 'e', 'n', 'd', 'T', '1', 0, 1
  };
  static const unsigned char b0[] = {
    0,
    0x20, 0, 0x42, 2, 0x54, 0x04, 0x40,
      0x41, 0, 0x42, 1, 0x37, 3, 0,
      0x41, 0, 0x42, 11, 0x37, 3, 8,
      0x42, 0, 0x0F,
    0x0B,
    0x41, 0, 0x42, 0, 0x37, 3, 0,
    0x41, 0, 0x42, 0, 0x37, 3, 8,
    0x41, 0, 0x42, 0, 0x37, 3, 16,
    0x41, 0, 0x42, 0, 0x37, 3, 64,
    0x41, 0, 0x42, 0, 0x37, 3, 72,
    0x41, 0, 0x42, 0, 0x37, 3, 80,
    0x20, 1, 0x42, 55, 0x51, 0x04, 0x40,
      0x41, 0, 0x42, 42, 0x37, 3, 64,
      0x42, 0, 0x0F,
    0x0B,
    0x41, 0, 0x42, 2, 0x37, 3, 16,
    0x41, 0, 0x42, 20, 0x37, 3, 64,
    0x41, 0, 0x42, 20, 0x37, 3, 72,
    0x41, 0, 0x42, 20, 0x37, 3, 80,
    0x42, 0, 0x0B
  };
  static const unsigned char b1[] = {
    0, 0x41, 0, 0x42, 0, 0x37, 3, 0, 0x41, 0, 0x42, 3, 0x37, 3, 8, 0x42, 0, 0x0B
  };
  unsigned char bytes[sizeof hdr + 8u + sizeof b0 + sizeof b1];
  unsigned char *p = bytes;
  WasmModule *mod = NULL; WasmInstance *inst = NULL;
  ReplayOpts opts = {0, 0, WASM_STEP_LIMIT_DEFAULT};
  ReplayReport rep; char eb[128], path[96], jbuf[4096];

  memcpy(p, hdr, sizeof hdr); p += sizeof hdr;
  *p++ = 10;
  p = write_uleb(p, (uint32_t)(1u + 1u + sizeof b0 + 1u + sizeof b1));
  *p++ = 2;
  *p++ = (unsigned char)sizeof b0; memcpy(p, b0, sizeof b0); p += sizeof b0;
  *p++ = (unsigned char)sizeof b1; memcpy(p, b1, sizeof b1); p += sizeof b1;
  assert(wasm_module_load(bytes, (size_t)(p - bytes), &mod, NULL, 0u) == WASM_OK);
  assert(wasm_instance_new(mod, &inst) == WASM_OK);
  snprintf(path, sizeof path, "/tmp/pontoond-rep-%lx.log", (unsigned long)(uintptr_t)&opts);

  /* 1. Direct/step parity mismatch must fail with REPLAY_ERROR; --step bypasses. */
  write_text_file(path, "params 2 55 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0\n");
  eb[0] = '\0';
  assert(replay_run_report(mod, inst, path, &opts, &rep, eb, sizeof eb) == REPLAY_ERROR);
  assert(strstr(eb, "parity mismatch") != NULL);
  opts.force_step = 1;
  assert(replay_run_report(mod, inst, path, &opts, &rep, eb, sizeof eb) == REPLAY_ACCEPT);
  assert(rep.parity == -1 && rep.n_final_pools == 0u);
  assert(rep.cur.batch_min == 2u && rep.next.batch_min == 2u);
  replay_report_free(&rep);
  opts.force_step = 0;

  /* 2. Genesis reject sets rejected_stage=genesis, final=null, totals=null, counts=null. */
  write_text_file(path, "params 1 10 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0\npool 1 1 10 10 10\n");
  assert(replay_run_report(mod, inst, path, &opts, &rep, eb, sizeof eb) == REPLAY_REJECT);
  assert(rep.reason == 11u && rep.rejected_stage == REPLAY_STAGE_GENESIS);
  assert(!rep.has_final && !rep.has_totals && rep.n_verdicts == 0u && rep.parity == 1);
  read_report_json(&rep, jbuf, sizeof jbuf);
  assert(strstr(jbuf, "\"rejected_stage\":\"genesis\"") != NULL);
  assert(strstr(jbuf, "\"final\":null,\"totals\":null") != NULL);
  assert(strstr(jbuf, "\"counts\":null") != NULL);
  assert(strstr(jbuf, "\"parity\":true") != NULL);
  replay_report_free(&rep);

  /* 3. Canonical final_pools sorting preserves genesis order while sorting final by (domain,token). */
  write_text_file(path, "params 2 10 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0\npool 2 1 10 10 10\npool 1 1 10 10 10\n");
  assert(replay_run_report(mod, inst, path, &opts, &rep, eb, sizeof eb) == REPLAY_ACCEPT);
  assert(rep.parity == 1 && rep.n_genesis_pools == 2u && rep.n_final_pools == 2u);
  assert(rep.genesis_pools[0].domain == 2u && rep.genesis_pools[1].domain == 1u);
  assert(rep.final_pools[0].domain == 1u && rep.final_pools[1].domain == 2u);
  read_report_json(&rep, jbuf, sizeof jbuf);
  assert(strstr(jbuf, "\"laws\":{\"discharged\":16,\"assumed\":5,\"at_target\":2,\"external\":3,\"total\":26}") != NULL);
  replay_report_free(&rep);

  /* 4. Atomic multi-close amend rollback: close #1 valid, close #2 badClose -> state untouched. */
  write_text_file(path,
    "params 2 10 7 0 0 0 0 0 0 0 8 0 0 0 0 0 0 0\n"
    "pool 1 1 10 10 10\npool 2 1 10 10 10\n"
    "holding 1 1 7 0 0 0 0 0 0 0 8 0 0 0 0 0 0 0 10\n"
    "holding 2 1 7 0 0 0 0 0 0 0 8 0 0 0 0 0 0 0 5\n"
    "amend 5 3 20 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 9 9 5\n"
    "am_close 1 1\nam_close 2 1\nend_amend\n");
  assert(replay_run_report(mod, inst, path, &opts, &rep, eb, sizeof eb) == REPLAY_REJECT);
  assert(rep.reason == 13u && rep.rejected_stage == REPLAY_STAGE_ENTRY);
  assert(rep.rejected_index == 0u && rep.rejected_height == 5u);
  assert(rep.ss_at == 0u && rep.amendments == 0u && rep.n_final_pools == 2u && rep.summary.pay == 0u);
  replay_report_free(&rep);

  /* 5. Atomic duplicate-close rollback: closing (1,1) twice fails badState with (1,1) still intact. */
  write_text_file(path,
    "params 2 10 7 0 0 0 0 0 0 0 8 0 0 0 0 0 0 0\n"
    "pool 1 1 10 10 10\npool 2 1 10 10 10\n"
    "holding 1 1 7 0 0 0 0 0 0 0 8 0 0 0 0 0 0 0 10\n"
    "amend 5 3 20 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 9 9 5\n"
    "am_close 1 1\nam_close 1 1\nend_amend\n");
  assert(replay_run_report(mod, inst, path, &opts, &rep, eb, sizeof eb) == REPLAY_REJECT);
  assert(rep.reason == 6u && rep.ss_at == 0u && rep.amendments == 0u && rep.n_final_pools == 2u && rep.summary.pay == 0u);
  replay_report_free(&rep);

  /* A batch block cannot interleave outcomes and releases or pair them. */
  write_text_file(path, "batch 6 1 1 2 3 4\nbt_release 17 4\nbt_move 2 6 1\nend_batch\n");
  assert(replay_run_report(mod, inst, path, &opts, &rep, eb, sizeof eb) == REPLAY_ERROR);
  assert(strstr(eb, "unexpected 'bt_move' in batch") != NULL);
  write_text_file(path, "batch 6 1 1 2 3 4\nbt_move 2 6 1 17 4\nend_batch\n");
  assert(replay_run_report(mod, inst, path, &opts, &rep, eb, sizeof eb) == REPLAY_ERROR);
  assert(strstr(eb, "'bt_move' expects 3 fields") != NULL);
  write_text_file(path, "batch 6 1 1 2 3 4\nbt_move 1 6 1\nbt_release 41 9\n");
  assert(replay_run_report(mod, inst, path, &opts, &rep, eb, sizeof eb) == REPLAY_ERROR);
  assert(strstr(eb, "unclosed batch block") != NULL);
  {
    unsigned j;
    FILE *f = fopen(path, "wb");
    assert(f != NULL);
    fputs("batch 6 1 1 2 3 4\n", f);
    for (j = 0; j < 17u; j++) fprintf(f, "bt_move %u 6 1\n", j);
    fputs("end_batch\n", f);
    assert(fclose(f) == 0);
    assert(replay_run_report(mod, inst, path, &opts, &rep, eb, sizeof eb) == REPLAY_ERROR);
    assert(strstr(eb, "too many 'bt_move' rows") != NULL);
  }

  remove(path);
  wasm_instance_free(inst); wasm_module_free(mod);
}

int main(void) {
  /* (i32) -> i32 identity, with a host argument wider than 32 bits. */
  static const unsigned char i32_id[] = {
    HEADER, 1, 6, 1, 0x60, 1, 0x7F, 1, 0x7F, ONE_FUNCTION,
    10, 6, 1, 4, 0, 0x20, 0, 0x0B
  };
  /* A return allows polymorphic pops, but a following i32.const has a type. */
  static const unsigned char dead_ok[] = {
    HEADER, I64_RESULT, ONE_FUNCTION, 10, 9, 1, 7, 0, 0x42, 7,
    0x0F, 0x50, 0xAD, 0x0B
  };
  static const unsigned char dead_bad[] = {
    HEADER, I64_RESULT, ONE_FUNCTION, 10, 11, 1, 9, 0, 0x42, 7,
    0x0F, 0x41, 0, 0x50, 0xAD, 0x0B
  };
  static const unsigned char nul_export[] = {
    HEADER, I64_RESULT, ONE_FUNCTION, 7, 7, 1, 3, 'f', 0, 'x', 0, 0,
    10, 6, 1, 4, 0, 0x42, 7, 0x0B
  };
  static const unsigned char bad_custom[] = {HEADER, 0, 2, 1, 0xFF};
  uint64_t i32_arg = UINT64_C(0x100000001);
  WasmModule *mod = NULL;
  ReplayLineError line_err;
  FILE *input = tmpfile();

  expect_call(i32_id, sizeof i32_id, &i32_arg, 1u, 1u);
  expect_call(dead_ok, sizeof dead_ok, NULL, 0u, 7u);
  assert(wasm_module_load(dead_bad, sizeof dead_bad, &mod, NULL, 0u) == WASM_OK);
  assert(wasm_module_validate_all(mod, NULL, NULL, 0u) == WASM_ERR_VALIDATE);
  wasm_module_free(mod);
  assert(wasm_module_load(nul_export, sizeof nul_export, &mod, NULL, 0u) == WASM_OK);
  assert(!wasm_find_export_func(mod, "f", NULL, NULL, NULL));
  wasm_module_free(mod);
  assert(wasm_module_load(bad_custom, sizeof bad_custom, &mod, NULL, 0u) == WASM_ERR_SECTION);
  stack_limit();
  trunc_counts();
  whole_module_validate();
  replay_regressions();
  report_regressions();

  assert(input != NULL);
  assert(fwrite("release 15 42\0extra\n", 1u, 20u, input) == 20u);
  rewind(input);
  assert(replay_read_line(input, &line_err) == NULL);
  assert(line_err == REPLAY_LINE_NUL);
  fclose(input);
  puts("pontoond host regressions: passed");
  return 0;
}
