/* The T3 TFHE circuit exporter and static depth/noise checker
   (`langc [--kit] t3 [-o DIR] [--depth-bound N] NAME PROG`,
   S14, Q-S14-1 (a), Q-S14-2 (a), Q-S14-3 (a), OI-14). */
#ifndef LANG_FRONT_T3_H
#define LANG_FRONT_T3_H

#include <stdint.h>
#include <stdio.h>

#include "front/check.h"

enum {
  T3_DEPTH_BOUND = 40u,  /* Static PBS depth bound (Q-S14-1 (a), OI-14) */
  T3_PLAIN = 16u,        /* 2-bit message x 2-bit carry (TFHE_PLAIN) */
  T3_MAX_NOISE = 5u,     /* tfhe-rs max_noise_level for MESSAGE_2_CARRY_2 */
  T3_AMOUNT_BLOCKS = 32u,
  T3_WIDE_BLOCKS = 64u,
  T3_LUT_COUNT = 23u
};

typedef enum {
  T3_CIRC_SWAP = 0,
  T3_CIRC_SWAP_FLOOR = 1,
  T3_CIRC_SWAP_SEAL = 2,
  T3_CIRC_SWAP_FLOOR_SEAL = 3,
  T3_CIRC_MASK = 4
} T3CircuitId;

typedef enum {
  T3_LUT_MSG = 0, T3_LUT_CARRY, T3_LUT_GP, T3_LUT_GP0, T3_LUT_GP_MERGE,
  T3_LUT_CMP, T3_LUT_MERGE, T3_LUT_LE, T3_LUT_LT, T3_LUT_EQ_BLK,
  T3_LUT_MUL_LO, T3_LUT_MUL_HI, T3_LUT_MUL2_LO, T3_LUT_MUL2_HI,
  T3_LUT_MUL3_LO, T3_LUT_MUL3_HI, T3_LUT_IF_SEL1, T3_LUT_IF_SEL0,
  T3_LUT_ALL2, T3_LUT_ALL3, T3_LUT_ALL4, T3_LUT_ALL5, T3_LUT_NOT_BIT
} T3LutId;

typedef struct {
  uint64_t bps;
  uint32_t nodes, pbs, lin, pbs_depth, depth_bound, max_val, max_noise;
  uint64_t dag_hash;
} T3Stats;

typedef struct {
  uint64_t g, cap, asset, credit, side, dx, e, dy, y2, floor_v;
} T3SwapIn;

typedef struct {
  uint8_t t0_prOk, t1_cap, t2_feeLo, t3_feeHi, t4_sum, t5_prodLo, t6_prodHi, t7_floor, accept;
  uint64_t out_asset, out_credit;
} T3SwapOut;

typedef struct T3Dag T3Dag;

int t3_find_circuit(const char *name);
void t3_lut_table(T3LutId lut, uint8_t out[16]);

/* Validates checked domain definitions in M, lowers NAME into the Radix-4
   block DAG with static noise/value/depth checks (bound = min(depth_bound,
   T3_DEPTH_BOUND) when depth_bound > 0, else T3_DEPTH_BOUND), and writes
   NAME.t3 on OUT (or atomically writes OUT_DIR/NAME.{t3,json}).
   Returns 0 ok, 1 on REFUSE_DEPTH / T3_DRIFT, 2 on USAGE / IO / OOM. */
int t3_export(Arena *arena, const Machine *m, const char *name, uint32_t depth_bound,
              const char *out_dir, FILE *out, Diag *diag);

T3Dag *t3_dag_build(const char *name, uint64_t bps, uint32_t depth_bound, Diag *diag);
void t3_dag_stats(const T3Dag *dag, T3Stats *stats);
int t3_dag_eval(const T3Dag *dag, const T3SwapIn *in, T3SwapOut *out);
int t3_dag_eval_mask(const T3Dag *dag, uint64_t c, uint64_t r, uint64_t *m_out);

/* Read-only DAG accessors (S14b2, Q-S14b2-1 (a)). A and B are the input node
   ids of node IDX, or -1 when the node does not use that input. IMM is the
   constant of a TRIVIAL node, the factor of a SCALE node and the T3LutId of
   a PBS node, else 0. A NULL DAG or an IDX that is not less than
   t3_dag_node_count reads as the trivial zero node (T3_OP_TRIVIAL,
   A = B = -1, IMM = 0). The two mask functions copy the node ids of the
   T3_AMOUNT_BLOCKS input blocks (C and R) and output blocks (M) of the
   `mask` circuit. They return 1 ok, 0 on a NULL argument or a DAG that is
   not the `mask` circuit. */
typedef enum {
  T3_OP_TRIVIAL = 0,
  T3_OP_IN = 1,
  T3_OP_ADD = 2,
  T3_OP_SCALE = 3,
  T3_OP_PBS = 4
} T3NodeOp;

uint32_t t3_dag_node_count(const T3Dag *dag);
T3NodeOp t3_dag_node_op(const T3Dag *dag, uint32_t idx);
int32_t t3_dag_node_a(const T3Dag *dag, uint32_t idx);
int32_t t3_dag_node_b(const T3Dag *dag, uint32_t idx);
uint8_t t3_dag_node_imm(const T3Dag *dag, uint32_t idx);
int t3_dag_mask_inputs(const T3Dag *dag, int32_t c_nodes[T3_AMOUNT_BLOCKS],
                       int32_t r_nodes[T3_AMOUNT_BLOCKS]);
int t3_dag_mask_outputs(const T3Dag *dag, int32_t m_nodes[T3_AMOUNT_BLOCKS]);
void t3_dag_free(T3Dag *dag);

#endif
