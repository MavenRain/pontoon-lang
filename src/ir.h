/* The first-order IR between the front end and a target. SHARED by the tcc
   kits.

   Each value is one unsigned 64-bit word: a Nat, a Flag (0 or 1), a
   Word (below 2^32, S8b), a constructor tag, or a heap address. Locals are numbered from 0. The
   parameters of an entry are locals 0 to param_count - 1. A heap block is a
   run of words. A target sets its own word width in memory (Wasm: 8 bytes,
   EVM: 32 bytes) and resets its bump allocator at each call. An entry has a
   static heap bound (heap_words); the lowering refuses an entry without one.

   Each op is total (S3): no expression traps, and a value has no trap
   flag. ADD and MUL wrap; ADD_CARRY gives 1 on an overflow. MUL_HI gives
   the high word of a product, so MUL and MUL_HI give the full product. A heap block is
   word 0 = the tag, then field K at word 1 + K. */
#ifndef LANG_IR_H
#define LANG_IR_H

#include <stddef.h>
#include <stdint.h>

typedef enum {
  IR_SCALAR_NAT,
  IR_SCALAR_FLAG,
  IR_SCALAR_WORD, /* S8b: a Word; the entry keeps the low 32 bits */
  IR_SCALAR_AMOUNT, /* S9a: an Amount; one unsigned i64 word */
  IR_SCALAR_LIST    /* S9a (D37): a host list; no Wasm parameter */
} IrScalar;

typedef enum {
  IR_OP_ADD,       /* the sum modulo 2^64 */
  IR_OP_SUB,       /* truncates at 0 */
  IR_OP_MUL,       /* the product modulo 2^64 */
  IR_OP_EQ,        /* 1 when equal, else 0 */
  IR_OP_LE,        /* 1 when left <= right, else 0 */
  IR_OP_ADD_CARRY, /* 1 when the sum is larger than 2^64 - 1, else 0 */
  IR_OP_DIV,       /* the quotient; the right operand is a NonZero (S3) */
  IR_OP_MOD,       /* the remainder; the right operand is a NonZero (S3) */
  IR_OP_MUL_HI,    /* the high 64 bits of the 128-bit product (S3, Wide) */
  IR_OP_LT,        /* 1 when left < right, else 0 (S8b: wLt) */
  /* S8b: the Word ops. Each operand of a Word op is below 2^32, and the
     result is below 2^32. A shift count is the right operand modulo 32. */
  IR_OP_W_ADD,     /* the sum modulo 2^32 */
  IR_OP_W_SUB,     /* the difference modulo 2^32 */
  IR_OP_W_MUL,     /* the product modulo 2^32 */
  IR_OP_W_MULHI,   /* the product divided by 2^32 */
  IR_OP_W_AND,     /* the bitwise and */
  IR_OP_W_OR,      /* the bitwise or */
  IR_OP_W_XOR,     /* the bitwise exclusive or */
  IR_OP_W_SHL,     /* left shifted left by the count, modulo 2^32 */
  IR_OP_W_SHR,     /* left shifted right by the count */
  IR_OP_W_ROTL,    /* left rotated left by the count */
  IR_OP_W_ROTR     /* left rotated right by the count */
} IrOp;

typedef enum {
  IR_EXPR_CONST,  /* value */
  IR_EXPR_LOCAL,  /* local */
  IR_EXPR_BINARY, /* op left right */
  IR_EXPR_LOAD    /* word number field of the block at address left */
} IrExprKind;

typedef struct IrExpr IrExpr;
struct IrExpr {
  IrExprKind kind;
  uint64_t value;
  uint32_t local;
  IrOp op;
  uint32_t field;
  const IrExpr *left;
  const IrExpr *right;
};

typedef struct IrStmt IrStmt;

typedef struct {
  const IrStmt *const *items;
  size_t count;
} IrBlock;

typedef enum {
  IR_STMT_SET,    /* local := expr */
  IR_STMT_ALLOC,  /* local := address of a new block; word k := fields[k] */
  IR_STMT_IF,     /* expr != 0: body, else: otherwise */
  IR_STMT_SWITCH, /* run arms[expr]; a value outside 0 to arm_count - 1 runs the last arm */
  IR_STMT_REPEAT, /* counter := expr, then run body counter times */
  IR_STMT_WHILE,  /* counter := expr; run body while counter > 0 and local != 0,
                     counter decreasing by 1 at each run; body sets local */
  IR_STMT_RETURN, /* return expr */
  IR_STMT_STORE,  /* S9a: out word local := expr (the host form) */
  IR_STMT_CALL,   /* S10b: local := call helper callee (fields[0] to fields[field_count - 1]) */
  IR_STMT_PUT     /* S10b2 (u2): word local of the block at address fields[0] := expr */
} IrStmtKind;

struct IrStmt {
  IrStmtKind kind;
  uint32_t local;
  uint32_t counter;
  const IrExpr *expr;
  const IrExpr *const *fields;
  size_t field_count;
  IrBlock body;
  IrBlock otherwise;
  const IrBlock *arms;
  size_t arm_count;
  uint32_t callee;      /* S10b (CALL): the helper number */
  uint64_t callee_heap; /* S10b (CALL): the heap bound of the helper */
  uint32_t callee_flag; /* S10b ruling 11a (CALL): 1 when the helper gives the tag of a Sum Unit Unit;
                           S10b2 (u2): 2 when a loop step helper puts its result in a slot block */
  uint32_t mark;        /* S10b ruling 11a (CALL with callee_flag not 0): the local that keeps global 0 over the call */
};

/* The largest heap bound: 1 GiB of 8-byte words, the arena limit of langc
   eval. */
#define IR_HEAP_WORDS_MAX ((uint64_t)1 << 27)

/* S9a: the host region. Bytes 0 to 191 of the memory hold the 24 out words of
   a host-form entry: word 0 = the constructor tag of the result, then the
   words of each field, and 0 in each word that the constructor does not
   use. S10a (u2): a field of a nested family gives its words in the same
   form, with a tag word only when the family has two or more constructors.
   The entry returns the status 0. An old-form entry has no host region. */
#define IR_OUT_WORDS_MAX 24u
#define IR_HOST_HEAP_BASE ((uint64_t)8 * IR_OUT_WORDS_MAX)

/* S9a (D37), S10b (u4b, ruling 9a): the host lists. The lists of a
   host-form entry start at the byte IR_HOST_HEAP_BASE, in parameter order.
   A list takes 8 (1 + B k) bytes: the count word, then B elements of k
   words (B = the bound of its family, k = the words of one element;
   front/lower.c list_at). The heap starts after the last list. */

/* One exported entry. The body block ends in RETURN on each path. */
typedef struct {
  const char *name;
  const IrScalar *params;
  size_t param_count;
  IrScalar result;
  uint32_t local_count; /* includes the parameters */
  IrBlock body;
  uint64_t heap_words; /* the ALLOC words on the longest path (S3) */
  /* S9a: the host form. out_words is the count of the out words that the
     entry stores (0 = an old-form entry). heap_base is the first byte of
     the heap: 0 for an old-form entry, else IR_HOST_HEAP_BASE plus the
     bytes of each list parameter (D37, front/lower.c list_at). */
  uint32_t out_words;
  uint64_t heap_base;
} IrFunc;

/* S10b (Q-S10b-1 (a)): a helper is a module function that is not exported.
   It has one Nat parameter for each open argument, one i64 result,
   out_words 0 and heap_base 0. It uses the heap pointer of its caller. A
   CALL statement calls it. */
typedef struct {
  const IrFunc *funcs;
  size_t func_count;
  const IrFunc *helpers;
  size_t helper_count;
} IrProgram;

#endif
