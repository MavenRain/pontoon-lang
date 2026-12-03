/* The lowering from checked values to the first-order IR. SHARED by the tcc
   kits.

   Each entry is evaluated on variables for its parameters. The normal form
   is the residual program, and this file writes it as IR statements. Each
   value becomes an Operand: one word (see src/ir.h). An eliminator on a heap
   value loads the tag and the fields of the block. A fold over a list or a
   linear family walks the spine into a reversed chain, then folds the chain
   from its last node. The chain is a list: a block [1, word, rest]. */
#include "front/lower.h"

#include <string.h>

#include "front/check.h"

#define IR_PRINT_DEPTH_MAX 4000u

/* A value at run time: its word, a constant or a local. */
typedef struct {
  const IrExpr *w;
} Operand;

/* The local of a result. */
typedef struct {
  uint32_t w;
} Slot;

typedef struct Buf Buf;

/* The operand of a value lowered earlier: one lowering per Value pointer
   (flag 51). A block finds the entries of its own memo and of the blocks it
   is placed in (flag 52), so a local set in a sibling arm is never read. */
typedef struct {
  const Value *key;
  Operand op;
} Memo;

struct Buf {
  const IrStmt **items;
  size_t count;
  size_t cap;
  const Buf *parent; /* the block this one is placed in, or NULL */
  Memo *memo;        /* open addressing on the Value pointer */
  size_t memo_count;
  size_t memo_cap; /* 0 or a power of two */
};

/* S9a (D26): the largest depth of the run-time elims that test their `ih`
   variable at one time. */
#define LOW_WATCH_MAX 8u

typedef struct {
  Machine *m;
  uint32_t local_count;
  Operand *levels; /* the operand of each de Bruijn level */
  uint32_t level_count;
  uint32_t level_cap;
  uint32_t watch[LOW_WATCH_MAX]; /* the levels of the `ih` variables under test */
  uint32_t watch_count;
  uint32_t watch_hit; /* bit I: the lowering read the level watch[I] */
  uint32_t host; /* S9a (D4): 1 in a host-form entry */
  struct Helpers *helpers; /* S10b: the helper table of the module */
} Low;

/* S10b (Q-S10b-1 (a)): the helper table of one module. A C builtin on an
   open argument lowers to a CALL of a helper: the domain def applied to
   the closed arguments and to one parameter for each open argument. The
   key is the operation, the mask of the open arguments and each closed
   argument by its value (O7 (a): closed_same, so two equal values at two
   addresses give one helper). The key keeps the first address; the arena
   is not freed between entries. */
#define HELPERS_MAX 64u
#define HELPER_ARGS_MAX 6u
/* S10b u3 (B3): the def field of a key for a C builtin op. */
#define NO_DEF UINT32_MAX
/* S10b2 (u2, ruling Q-S10b2-10 (a)): the flag of a key. HELPER_TAG: the
   helper gives the tag of a Sum Unit Unit (S10b ruling 11a). HELPER_SLOT:
   a loop step helper puts its result in the slot block of the caller and
   gives 0. */
#define HELPER_TAG 1u
#define HELPER_SLOT 2u
/* S10b2 (u2): the arm field of a key that is not a loop step key. */
#define NO_ARM UINT32_MAX

typedef struct {
  Op op;
  uint32_t def;  /* S10b u3 (B3): the def index of a sealed def key, else NO_DEF */
  uint32_t arm;  /* S10b2 (u2): the cons constructor of a loop step key, else NO_ARM */
  uint32_t mask; /* bit I: argument I is open */
  const Value *closed[HELPER_ARGS_MAX];
  uint32_t building; /* 1 while the lowering of the helper runs */
  uint32_t flag;     /* 0, HELPER_TAG or HELPER_SLOT */
} HelperKey;

typedef struct Helpers {
  HelperKey keys[HELPERS_MAX];
  IrFunc fns[HELPERS_MAX];
  uint32_t count;
} Helpers;

/* 1 when bit I of MASK is set, else 0. */
static uint32_t open_at(uint32_t mask, uint32_t i) {
  return (mask >> i) & 1u;
}

static int oom(Low *l) {
  return diag_fail(l->m->diag, "OOM", l->m->def, "out of memory");
}

static int internal(Low *l, const char *what) {
  return diag_fail(l->m->diag, "INTERNAL", l->m->def, "the lowering found %s", what);
}

/* An operation that the Wasm host does not lower (S3). */
static int refuse(Low *l, const char *what) {
  return diag_fail(l->m->diag, "REFUSE_LOWER", l->m->def, "the Wasm host does not lower %s", what);
}

static IrExpr *expr_alloc(Low *l, IrExprKind kind) {
  IrExpr *e = arena_alloc(l->m->arena, sizeof *e);
  if (e == NULL)
    oom(l);
  else
    e->kind = kind;
  return e;
}

static const IrExpr *ex_const(Low *l, uint64_t value) {
  IrExpr *e = expr_alloc(l, IR_EXPR_CONST);
  if (e != NULL)
    e->value = value;
  return e;
}

static const IrExpr *ex_local(Low *l, uint32_t local) {
  IrExpr *e = expr_alloc(l, IR_EXPR_LOCAL);
  if (e != NULL)
    e->local = local;
  return e;
}

static const IrExpr *ex_bin(Low *l, IrOp op, const IrExpr *a, const IrExpr *b) {
  IrExpr *e = a == NULL || b == NULL ? NULL : expr_alloc(l, IR_EXPR_BINARY);
  if (e == NULL)
    return NULL;
  e->op = op;
  e->left = a;
  e->right = b;
  return e;
}

/* Word WORD of the block at ADDR. */
static const IrExpr *ex_load(Low *l, const IrExpr *base, uint32_t word) {
  IrExpr *e = base == NULL ? NULL : expr_alloc(l, IR_EXPR_LOAD);
  if (e == NULL)
    return NULL;
  e->left = base;
  e->field = word;
  return e;
}

static int is_const(const IrExpr *e, uint64_t value) {
  return e != NULL && e->kind == IR_EXPR_CONST && e->value == value;
}

static Operand operand(const IrExpr *w) {
  Operand o;
  o.w = w;
  return o;
}

static int give(Low *l, Operand *out, uint64_t w) {
  *out = operand(ex_const(l, w));
  return out->w != NULL;
}

static uint32_t local_new(Low *l) {
  return l->local_count++;
}

static Slot slot_new(Low *l) {
  Slot s;
  s.w = local_new(l);
  return s;
}

static Operand slot_get(Low *l, Slot s) {
  return operand(ex_local(l, s.w));
}

/* A new block, placed in PARENT (NULL for the body of an entry). */
static Buf buf_under(const Buf *parent) {
  Buf b;
  memset(&b, 0, sizeof b);
  b.parent = parent;
  return b;
}

/* The slot of KEY in MEMO (CAP entries): its entry, or the free slot
   where it goes. */
static size_t memo_slot(const Memo *memo, size_t cap, const Value *key) {
  size_t i = (((size_t)(uintptr_t)key) >> 4) * 2654435761u & (cap - 1u);
  while (memo[i].key != NULL && memo[i].key != key)
    i = (i + 1u) & (cap - 1u);
  return i;
}

/* 1 and OUT when V was lowered into B or into a block B is placed in. */
static int memo_find(const Buf *b, const Value *v, Operand *out) {
  size_t i;
  for (; b != NULL; b = b->parent) {
    if (b->memo_cap == 0)
      continue;
    i = memo_slot(b->memo, b->memo_cap, v);
    if (b->memo[i].key == v) {
      *out = b->memo[i].op;
      return 1;
    }
  }
  return 0;
}

static int memo_grow(Low *l, Buf *b) {
  size_t cap = b->memo_cap == 0 ? 16u : b->memo_cap * 2u;
  Memo *grown = arena_alloc(l->m->arena, cap * sizeof *grown);
  size_t i;
  if (grown == NULL)
    return oom(l);
  memset(grown, 0, cap * sizeof *grown);
  for (i = 0; i < b->memo_cap; i++)
    if (b->memo[i].key != NULL)
      grown[memo_slot(grown, cap, b->memo[i].key)] = b->memo[i];
  b->memo = grown;
  b->memo_cap = cap;
  return 1;
}

/* Records V as O in the memo of B. The table stays at most half full. */
static int memo_put(Low *l, Buf *b, const Value *v, Operand o) {
  size_t i;
  if (2u * (b->memo_count + 1u) > b->memo_cap && !memo_grow(l, b))
    return 0;
  i = memo_slot(b->memo, b->memo_cap, v);
  if (b->memo[i].key == NULL)
    b->memo_count++;
  b->memo[i].key = v;
  b->memo[i].op = o;
  return 1;
}

/* A value with a lowering worth one memo entry: an operation, a stuck
   operation (flag 54) or (S10b O5 (a)) an application when no level is
   under test. A memo hit does not read the levels of the value, thus an
   application is a key only when watch_count is 0. A number, a type, a
   variable and a closure are constants, a level or a diagnostic. */
static int memo_kind(const Low *l, const Value *v) {
  return v->kind == VAL_OP || v->kind == VAL_STUCK || (v->kind == VAL_APP && l->watch_count == 0u);
}

static int buf_grow(Low *l, Buf *b) {
  size_t cap = b->cap == 0 ? 8u : b->cap * 2u;
  const IrStmt **grown = arena_alloc(l->m->arena, cap * sizeof *grown);
  size_t i;
  if (grown == NULL)
    return oom(l);
  for (i = 0; i < b->count; i++)
    grown[i] = b->items[i];
  b->items = grown;
  b->cap = cap;
  return 1;
}

static int emit(Low *l, Buf *b, const IrStmt *s) {
  if (s == NULL || (b->count == b->cap && !buf_grow(l, b)))
    return 0;
  b->items[b->count++] = s;
  return 1;
}

static int splice(Low *l, Buf *b, const Buf *in) {
  size_t i;
  for (i = 0; i < in->count; i++)
    if (!emit(l, b, in->items[i]))
      return 0;
  return 1;
}

static IrBlock block_of(const Buf *b) {
  IrBlock out;
  out.items = b->items;
  out.count = b->count;
  return out;
}

static IrStmt *stmt_new(Low *l, IrStmtKind kind) {
  IrStmt *s = arena_alloc(l->m->arena, sizeof *s);
  if (s == NULL)
    oom(l);
  else
    s->kind = kind;
  return s;
}

/* A statement that reads the expression E. */
static IrStmt *stmt_expr(Low *l, IrStmtKind kind, const IrExpr *e) {
  IrStmt *s = e == NULL ? NULL : stmt_new(l, kind);
  if (s != NULL)
    s->expr = e;
  return s;
}

static int set(Low *l, Buf *b, uint32_t local, const IrExpr *e) {
  IrStmt *s = stmt_expr(l, IR_STMT_SET, e);
  if (s != NULL)
    s->local = local;
  return emit(l, b, s);
}

/* DST := SRC. */
static int store(Low *l, Buf *b, Slot dst, Operand src) {
  return src.w != NULL && set(l, b, dst.w, src.w);
}

/* E as a constant or a local. */
static const IrExpr *atom(Low *l, Buf *b, const IrExpr *e) {
  uint32_t t;
  if (e == NULL || e->kind == IR_EXPR_CONST || e->kind == IR_EXPR_LOCAL)
    return e;
  t = local_new(l);
  return set(l, b, t, e) ? ex_local(l, t) : NULL;
}

static int st_if(Low *l, Buf *b, const IrExpr *c, const Buf *yes, const Buf *no) {
  IrStmt *s = stmt_expr(l, IR_STMT_IF, c);
  if (s == NULL)
    return 0;
  s->body = block_of(yes);
  s->otherwise = block_of(no);
  return emit(l, b, s);
}

/* IF F {YES} ELSE {NO}. A constant F keeps one block. */
static int if_flag(Low *l, Buf *b, const IrExpr *f, const Buf *yes, const Buf *no) {
  if (f == NULL)
    return 0;
  if (is_const(f, 0) || is_const(f, 1))
    return splice(l, b, is_const(f, 1) ? yes : no);
  return st_if(l, b, f, yes, no);
}

static int st_switch(Low *l, Buf *b, const IrExpr *e, const IrBlock *arms, size_t n) {
  IrStmt *s = stmt_expr(l, IR_STMT_SWITCH, e);
  if (s == NULL)
    return 0;
  s->arms = arms;
  s->arm_count = n;
  return emit(l, b, s);
}

/* REPEAT COUNT {BODY}, with a new counter local. */
static int st_repeat(Low *l, Buf *b, const IrExpr *count, const Buf *body) {
  IrStmt *s = stmt_expr(l, IR_STMT_REPEAT, count);
  if (s == NULL)
    return 0;
  s->counter = local_new(l);
  s->body = block_of(body);
  return emit(l, b, s);
}

/* WHILE COUNT, LOCAL {BODY}, with a new counter local. */
static int st_while(Low *l, Buf *b, const IrExpr *count, uint32_t local, const Buf *body) {
  IrStmt *s = stmt_expr(l, IR_STMT_WHILE, count);
  if (s == NULL)
    return 0;
  s->counter = local_new(l);
  s->local = local;
  s->body = block_of(body);
  return emit(l, b, s);
}

/* A new block [TAG, the word of each of the N operands]. */
static int block_ops(Low *l, Buf *b, uint64_t tag, const Operand *ops, uint32_t n, Operand *out) {
  const IrExpr **fields = arena_alloc(l->m->arena, ((size_t)n + 1u) * sizeof *fields);
  IrStmt *s = stmt_new(l, IR_STMT_ALLOC);
  uint32_t i;
  if (fields == NULL || s == NULL)
    return fields == NULL ? oom(l) : 0;
  fields[0] = ex_const(l, tag);
  for (i = 0; i < n; i++)
    fields[1u + i] = ops[i].w;
  s->local = local_new(l);
  s->fields = fields;
  s->field_count = (size_t)n + 1u;
  *out = operand(ex_local(l, s->local));
  return fields[0] != NULL && emit(l, b, s);
}

/* The operand of field K of the block at ADDR. */
static Operand field_op(Low *l, const IrExpr *base, uint32_t k) {
  return operand(ex_load(l, base, 1u + k));
}

/* Field K of the block at ADDR, copied into a new local. */
static int field_at(Low *l, Buf *b, const IrExpr *base, uint32_t k, Operand *out) {
  Slot s = slot_new(l);
  *out = slot_get(l, s);
  return store(l, b, s, field_op(l, base, k));
}

static int levels_grow(Low *l) {
  uint32_t cap = l->level_cap == 0 ? 64u : l->level_cap * 2u;
  Operand *grown = arena_alloc(l->m->arena, (size_t)cap * sizeof *grown);
  uint32_t i;
  if (grown == NULL)
    return oom(l);
  for (i = 0; i < l->level_count; i++)
    grown[i] = l->levels[i];
  l->levels = grown;
  l->level_cap = cap;
  return 1;
}

/* A new variable that stands for the operand O. Levels never repeat. */
static const Value *fresh(Low *l, Operand o) {
  if (o.w == NULL || (l->level_count == l->level_cap && !levels_grow(l)))
    return NULL;
  l->levels[l->level_count] = o;
  return val_var(l->m, l->level_count++);
}

static const char *op_word(IrOp op) {
  switch (op) {
  case IR_OP_ADD:
    return "add";
  case IR_OP_SUB:
    return "sub";
  case IR_OP_MUL:
    return "mul";
  case IR_OP_EQ:
    return "eq";
  case IR_OP_LE:
    return "le";
  case IR_OP_ADD_CARRY:
    return "add_carry";
  case IR_OP_DIV:
    return "div";
  case IR_OP_MOD:
    return "mod";
  case IR_OP_LT:
    return "lt";
  case IR_OP_W_ADD:
    return "w_add";
  case IR_OP_W_SUB:
    return "w_sub";
  case IR_OP_W_MUL:
    return "w_mul";
  case IR_OP_W_MULHI:
    return "w_mulhi";
  case IR_OP_W_AND:
    return "w_and";
  case IR_OP_W_OR:
    return "w_or";
  case IR_OP_W_XOR:
    return "w_xor";
  case IR_OP_W_SHL:
    return "w_shl";
  case IR_OP_W_SHR:
    return "w_shr";
  case IR_OP_W_ROTL:
    return "w_rotl";
  case IR_OP_W_ROTR:
    return "w_rotr";
  case IR_OP_MUL_HI:
    return "mul_hi";
  }
  return "?";
}

static void expr_print(const IrExpr *e, FILE *out, unsigned depth) {
  if (depth > IR_PRINT_DEPTH_MAX) {
    fputs("...", out);
    return;
  }
  switch (e->kind) {
  case IR_EXPR_CONST:
    fprintf(out, "%llu", (unsigned long long)e->value);
    return;
  case IR_EXPR_LOCAL:
    fprintf(out, "l%u", (unsigned)e->local);
    return;
  case IR_EXPR_BINARY:
    fprintf(out, "%s(", op_word(e->op));
    expr_print(e->left, out, depth + 1u);
    fputs(", ", out);
    expr_print(e->right, out, depth + 1u);
    fputs(")", out);
    return;
  case IR_EXPR_LOAD:
    fputs("load(", out);
    expr_print(e->left, out, depth + 1u);
    fprintf(out, ", %u)", (unsigned)e->field);
    return;
  }
}

static void block_print(const IrBlock *b, FILE *out, unsigned depth);

static void indent(FILE *out, unsigned depth) {
  fprintf(out, "%*s", (int)(2u * depth), "");
}

static void close_print(FILE *out, unsigned depth) {
  indent(out, depth);
  fputs("}\n", out);
}

static void stmt_print(const IrStmt *s, FILE *out, unsigned depth) {
  size_t i;
  indent(out, depth);
  switch (s->kind) {
  case IR_STMT_SET:
    fprintf(out, "l%u := ", (unsigned)s->local);
    expr_print(s->expr, out, 0);
    fputs("\n", out);
    return;
  case IR_STMT_ALLOC:
    fprintf(out, "l%u := alloc [", (unsigned)s->local);
    for (i = 0; i < s->field_count; i++) {
      fputs(i == 0 ? "" : ", ", out);
      expr_print(s->fields[i], out, 0);
    }
    fputs("]\n", out);
    return;
  case IR_STMT_IF:
    fputs("if ", out);
    expr_print(s->expr, out, 0);
    fputs(" {\n", out);
    block_print(&s->body, out, depth + 1u);
    indent(out, depth);
    fputs("} else {\n", out);
    block_print(&s->otherwise, out, depth + 1u);
    close_print(out, depth);
    return;
  case IR_STMT_SWITCH:
    fputs("switch ", out);
    expr_print(s->expr, out, 0);
    fputs(" {\n", out);
    for (i = 0; i < s->arm_count; i++) {
      indent(out, depth);
      fprintf(out, "arm %zu:\n", i);
      block_print(&s->arms[i], out, depth + 1u);
    }
    close_print(out, depth);
    return;
  case IR_STMT_REPEAT:
    fprintf(out, "repeat l%u := ", (unsigned)s->counter);
    expr_print(s->expr, out, 0);
    fputs(" {\n", out);
    block_print(&s->body, out, depth + 1u);
    close_print(out, depth);
    return;
  case IR_STMT_WHILE:
    fprintf(out, "while l%u := ", (unsigned)s->counter);
    expr_print(s->expr, out, 0);
    fprintf(out, ", l%u {\n", (unsigned)s->local);
    block_print(&s->body, out, depth + 1u);
    close_print(out, depth);
    return;
  case IR_STMT_CALL:
    fprintf(out, "l%u := call %u (", (unsigned)s->local, (unsigned)s->callee);
    for (i = 0; i < s->field_count; i++) {
      fputs(i == 0 ? "" : ", ", out);
      expr_print(s->fields[i], out, 0);
    }
    fputs(")", out);
    if (s->callee_flag != 0u)
      fprintf(out, " mark l%u", (unsigned)s->mark);
    fputs("\n", out);
    return;
  case IR_STMT_STORE:
    fprintf(out, "out %u := ", (unsigned)s->local);
    expr_print(s->expr, out, 0);
    fputs("\n", out);
    return;
  case IR_STMT_PUT:
    fputs("put ", out);
    expr_print(s->field_count == 1u ? s->fields[0] : NULL, out, 0);
    fprintf(out, " word %u := ", (unsigned)s->local);
    expr_print(s->expr, out, 0);
    fputs("\n", out);
    return;
  case IR_STMT_RETURN:
    fputs("return ", out);
    expr_print(s->expr, out, 0);
    fputs("\n", out);
    return;
  }
}

static void block_print(const IrBlock *b, FILE *out, unsigned depth) {
  size_t i;
  if (depth > IR_PRINT_DEPTH_MAX) {
    fputs("...\n", out);
    return;
  }
  for (i = 0; i < b->count; i++)
    stmt_print(b->items[i], out, depth);
}

static const char *scalar_word(IrScalar s) {
  switch (s) {
  case IR_SCALAR_NAT:
    return "nat";
  case IR_SCALAR_FLAG:
    return "flag";
  case IR_SCALAR_WORD:
    return "word";
  case IR_SCALAR_AMOUNT:
    return "amount";
  case IR_SCALAR_LIST:
    return "list";
  }
  return "?";
}

void ir_print(const IrProgram *prog, FILE *out) {
  size_t i;
  size_t k;
  for (i = 0; i < prog->func_count; i++) {
    const IrFunc *fn = &prog->funcs[i];
    fprintf(out, "func %s (", fn->name);
    for (k = 0; k < fn->param_count; k++)
      fprintf(out, "%s%s", k == 0 ? "" : ", ", scalar_word(fn->params[k]));
    fputs(") -> ", out);
    if (fn->out_words != 0u)
      fprintf(out, "out %u", (unsigned)fn->out_words);
    else
      fputs(scalar_word(fn->result), out);
    fprintf(out, ", %u locals, %u heap words\n", (unsigned)fn->local_count, (unsigned)fn->heap_words);
    block_print(&fn->body, out, 1u);
  }
  /* S10b: the helpers come after the entries. */
  for (i = 0; i < prog->helper_count; i++) {
    const IrFunc *fn = &prog->helpers[i];
    fprintf(out, "helper %u %s (", (unsigned)i, fn->name);
    for (k = 0; k < fn->param_count; k++)
      fprintf(out, "%s%s", k == 0 ? "" : ", ", scalar_word(fn->params[k]));
    fprintf(out, ") -> nat, %u locals, %u heap words\n", (unsigned)fn->local_count, (unsigned)fn->heap_words);
    block_print(&fn->body, out, 1u);
  }
}

static int lower(Low *l, Buf *b, const Value *v, Operand *out);

static int closure(Low *l) {
  return diag_fail(l->m->diag, "REFUSE_RUNTIME_CLOSURE", l->m->def, "a function value must exist at run time (HOST-LIMIT)");
}

/* 1 when the evaluator gave a value, else 0 after a diagnostic. */
static int got(Low *l, const Value *v) {
  return v != NULL ? 1 : (l->m->diag->set ? 0 : internal(l, "a missing value"));
}

/* RES := the lowering of V. */
static int lower_into(Low *l, Buf *b, const Value *v, Slot res) {
  Operand o;
  return lower(l, b, v, &o) && store(l, b, res, o);
}

/* RES := FN applied to N new variables, one for each operand of ARGS, then
   to the M values of MORE (S10a: the extra arguments of an applied elim). */
static int apply_more(Low *l, Buf *b, const Value *fn, const Operand *args, uint32_t n, const Value *const *more, uint32_t m,
                      Slot res) {
  const Value *v = fn;
  const Value *x;
  uint32_t i;
  for (i = 0; i < n && v != NULL; i++) {
    x = fresh(l, args[i]);
    v = x == NULL ? NULL : apply_value(l->m, v, x);
  }
  for (i = 0; i < m && v != NULL; i++)
    v = apply_value(l->m, v, more[i]);
  return got(l, v) && lower_into(l, b, v, res);
}

/* RES := FN applied to N new variables, one for each operand of ARGS. */
static int apply_into(Low *l, Buf *b, const Value *fn, const Operand *args, uint32_t n, Slot res) {
  return apply_more(l, b, fn, args, n, NULL, 0u, res);
}

static int heap_block(const IrBlock *b, uint64_t *out);

/* S10b u3 (O7 (a)): the depth bound of closed_same. */
#define HELPER_SAME_DEPTH 256u

/* S10b u3 (O7 (a)): 1 when the closed values A and B have equal fields,
   else 0. The test compares data field by field: a number, a Word, a
   level, a variable, an operation with its arguments and a neutral
   application. A closure, a type with a binder, a path type and an
   interval are equal only at one address. The test uses no Machine and no
   fuel, and it gives no diagnostic. After DEPTH steps only the address
   test is done. A 0 for two equal values only makes one more helper. */
static int closed_same(const Value *a, const Value *b, uint32_t depth) {
  uint32_t i;
  for (; depth > 0u && a != b; depth--) {
    if (a == NULL || b == NULL || a->kind != b->kind)
      return 0;
    switch (a->kind) {
    case VAL_NAT:
    case VAL_WORD:
    case VAL_UNIV:
    case VAL_VAR:
      return a->nat == b->nat;
    case VAL_LAM:
    case VAL_PI:
    case VAL_SIGMA:
    case VAL_PLAM:
    case VAL_PATHP:
    case VAL_IVAL:
      return 0;
    case VAL_APP:
    case VAL_PAPP:
      if (!closed_same(a->dom, b->dom, depth - 1u))
        return 0;
      a = a->arg;
      b = b->arg;
      break;
    case VAL_OP:
    case VAL_STUCK:
      if (a->op != b->op || a->inst != b->inst || a->field != b->field || a->argc != b->argc)
        return 0;
      if (a->argc == 0u)
        return 1;
      for (i = 0u; i + 1u < a->argc; i++)
        if (!closed_same(a->args[i], b->args[i], depth - 1u))
          return 0;
      a = a->args[a->argc - 1u];
      b = b->args[b->argc - 1u];
      break;
    }
  }
  return a == b;
}

/* S10b: the number of the helper for OP on the arguments of V with the open
   mask MASK, or HELPERS_MAX when the table has no such helper. S10b2 (u2):
   ARM is the cons constructor of a loop step key, else NO_ARM. */
static uint32_t helper_find(const Helpers *h, Op op, uint32_t def, uint32_t arm, const Value *v, uint32_t arity,
                            uint32_t mask) {
  uint32_t k;
  uint32_t i;
  int same;
  for (k = 0u; k < h->count; k++) {
    same = h->keys[k].op == op && h->keys[k].def == def && h->keys[k].arm == arm && h->keys[k].mask == mask;
    for (i = 0u; i < arity && same; i++)
      same = open_at(mask, i) != 0u || closed_same(h->keys[k].closed[i], v->args[i], HELPER_SAME_DEPTH);
    if (same)
      return k;
  }
  return HELPERS_MAX;
}

/* S10b: lowers helper K one time: the domain def F applied to the closed
   arguments of V and to one new parameter for each open argument. The
   helper has its own locals and its own depth count. NAME is the def name
   for the diagnostics. */
static int helper_build(Low *l, uint32_t k, const char *name, const Value *f, const Value *v, uint32_t arity) {
  Helpers *h = l->helpers;
  HelperKey *key = &h->keys[k];
  IrFunc *fn = &h->fns[k];
  Machine *m = l->m;
  Low c;
  Buf body = buf_under(NULL);
  IrScalar *params = arena_alloc(m->arena, (size_t)arity * sizeof *params);
  unsigned depth = m->depth;
  const char *def = m->def;
  const Value *x;
  Operand r;
  uint32_t n = 0u;
  uint32_t i;
  int ok;
  memset(&c, 0, sizeof c);
  c.m = m;
  c.helpers = h;
  if (params == NULL)
    return oom(l);
  for (i = 0u; i < arity; i++) {
    params[i] = IR_SCALAR_NAT;
    c.local_count += open_at(key->mask, i);
  }
  m->depth = 0u;
  m->def = name;
  for (i = 0u; i < arity && f != NULL; i++) {
    x = open_at(key->mask, i) != 0u ? fresh(&c, operand(ex_local(&c, n++))) : v->args[i];
    f = x == NULL ? NULL : apply_value(m, f, x);
  }
  /* S10b u3 (B): a sealed def on a parameter stays sealed. Unfold it here,
     else the helper calls itself. */
  f = key->def != NO_DEF && f != NULL && f->kind == VAL_STUCK && f->op == OP_DEF_APP ? seal_unfold(m, f) : f;
  /* S10b ruling 11a: a flag helper gives word 0 (the tag) of its Sum Unit
     Unit block, thus no heap address goes out of the helper. */
  ok = got(&c, f) && lower(&c, &body, f, &r) &&
       emit(&c, &body, stmt_expr(&c, IR_STMT_RETURN, key->flag == HELPER_TAG ? ex_load(&c, r.w, 0u) : r.w));
  m->depth = depth;
  m->def = def;
  if (!ok)
    return 0;
  fn->name = name;
  fn->params = params;
  fn->param_count = n;
  fn->result = IR_SCALAR_NAT;
  fn->local_count = c.local_count;
  fn->body = block_of(&body);
  fn->heap_words = 0;
  fn->out_words = 0u;
  fn->heap_base = 0u;
  key->building = 0u;
  if (!heap_block(&fn->body, &fn->heap_words) || fn->heap_words > IR_HEAP_WORDS_MAX)
    return diag_fail(m->diag, "REFUSE_LOWER", name, "heap use has no static bound");
  return 1;
}

/* S10b ruling 11a: the domain defs with a Sum Unit Unit result. A helper of
   one of these defs gives the tag word, not the block (a flag helper).
   pairCheck is the domain def of the op pairCheckC. */
static const char *const FLAG_DEFS[] = {"schnorrCheck", "pairCheck"};

/* S10b2 (u2): adds the row for OP on V with the open mask MASK and the arm
   ARM, with the flag 0. Gives the row number. The table has a free row. */
static uint32_t key_add(Helpers *h, Op op, uint32_t def, uint32_t arm, const Value *v, uint32_t arity, uint32_t mask) {
  HelperKey *key = &h->keys[h->count];
  uint32_t i;
  key->op = op;
  key->def = def;
  key->arm = arm;
  key->mask = mask;
  key->building = 1u;
  for (i = 0u; i < HELPER_ARGS_MAX; i++)
    key->closed[i] = i < arity && open_at(mask, i) == 0u ? v->args[i] : NULL;
  key->flag = 0u;
  return h->count++;
}

/* S10b: adds the row for OP on V with the open mask MASK, then lowers the
   helper. *K gets the row number. */
static int helper_new(Low *l, Op op, uint32_t def, const Value *v, uint32_t arity, uint32_t mask, const char *name,
                      const Value *f, uint32_t *k) {
  Helpers *h = l->helpers;
  HelperKey *key;
  uint32_t i;
  *k = key_add(h, op, def, NO_ARM, v, arity, mask);
  key = &h->keys[*k];
  for (i = 0u; i < sizeof FLAG_DEFS / sizeof FLAG_DEFS[0]; i++)
    key->flag = name != NULL && strcmp(name, FLAG_DEFS[i]) == 0 ? HELPER_TAG : key->flag;
  return helper_build(l, *k, name, f, v, arity);
}

/* S10b ruling 11a: after the call of a flag helper, OUT := a new block
   [tag, 0], the Sum Unit Unit value (the form of block_ops). TAG is the
   local with the result of the call. */
static int flag_block(Low *l, Buf *b, uint32_t tag, Operand *out) {
  const IrExpr **fields = arena_alloc(l->m->arena, 2u * sizeof *fields);
  IrStmt *s = stmt_new(l, IR_STMT_ALLOC);
  if (fields == NULL || s == NULL)
    return fields == NULL ? oom(l) : 0;
  fields[0] = ex_local(l, tag);
  fields[1] = ex_const(l, 0u);
  s->local = local_new(l);
  s->fields = fields;
  s->field_count = 2u;
  *out = operand(ex_local(l, s->local));
  return fields[0] != NULL && fields[1] != NULL && emit(l, b, s);
}

/* S10b (Q-S10b-1 (a)): OUT := a call of the helper for OP on the arguments
   of V. MASK gives the open arguments, and the call gives their words. The
   first call makes the helper. A helper that calls itself and a full table
   are refused. */
static int helper_call(Low *l, Buf *b, const Value *v, Op op, uint32_t def, const char *name, const Value *f,
                       uint32_t arity, uint32_t mask, Operand *out) {
  Helpers *h = l->helpers;
  const IrExpr **fields = arena_alloc(l->m->arena, (size_t)arity * sizeof *fields);
  IrStmt *s = stmt_new(l, IR_STMT_CALL);
  uint32_t k = h == NULL ? HELPERS_MAX : helper_find(h, op, def, NO_ARM, v, arity, mask);
  uint32_t n = 0u;
  uint32_t i;
  Operand o;
  if (fields == NULL || s == NULL)
    return oom(l);
  if (h == NULL)
    return internal(l, "a call with no helper table");
  if (k < HELPERS_MAX && h->keys[k].building != 0u)
    return refuse(l, "a helper that calls itself");
  if (k == HELPERS_MAX && h->count == HELPERS_MAX)
    return refuse(l, "more than 64 helpers in one module");
  if (k == HELPERS_MAX && !helper_new(l, op, def, v, arity, mask, name, f, &k))
    return 0;
  for (i = 0u; i < arity; i++) {
    o.w = NULL;
    if (open_at(mask, i) != 0u && !lower(l, b, v->args[i], &o))
      return 0;
    fields[n] = o.w;
    n += open_at(mask, i);
  }
  s->local = local_new(l);
  s->fields = fields;
  s->field_count = n;
  s->callee = k;
  s->callee_heap = h->fns[k].heap_words;
  s->callee_flag = h->keys[k].flag;
  s->mark = s->callee_flag != 0u ? local_new(l) : 0u;
  *out = operand(ex_local(l, s->local));
  return emit(l, b, s) && (s->callee_flag != HELPER_TAG || flag_block(l, b, s->local, out));
}

/* A C builtin (S8b2, S8c): feMulC md a b (USER ruling Q-S8b-4 (a)), ptMulC md
   k p (Q-S8b-4 (a)) or pairCheckC md ps (Q-S8c-2 (a)), as OP tells. Wasm runs
   the guest spec: the value of the domain def feMul, ptMul or pairCheck,
   applied to the arguments. S10b (Q-S10b-1 (a)): with an open argument the
   lowering gives a CALL of a helper made from the domain def. With all
   arguments closed the lowering inlines the def as before. S10b u3 (USER
   ruling O3 (a)): feAddC and feSubC use the domain defs feAdd and feSub. */
static int builtin_spec(Low *l, Buf *b, const Value *v, Op op, Operand *out) {
  const char *spec = op == OP_PAIR_CHECK ? "pairCheck"
                     : op == OP_PT_MUL   ? "ptMul"
                     : op == OP_FE_ADD   ? "feAdd"
                     : op == OP_FE_SUB   ? "feSub"
                                         : "feMul";
  uint32_t arity = op == OP_PAIR_CHECK ? 2u : 3u;
  const Value *f = NULL;
  uint32_t mask = 0u;
  uint32_t nodes;
  uint32_t i;
  for (i = 0u; i < l->m->def_count && f == NULL; i++)
    if (strcmp(l->m->defs[i].name, spec) == 0)
      f = def_value(l->m, i);
  if (f == NULL && !l->m->diag->set)
    return refuse(l, op == OP_PAIR_CHECK ? "pairCheckC without the domain def pairCheck"
                     : op == OP_PT_MUL ? "ptMulC without the domain def ptMul"
                     : op == OP_FE_ADD ? "feAddC without the domain def feAdd"
                     : op == OP_FE_SUB ? "feSubC without the domain def feSub"
                                       : "feMulC without the domain def feMul");
  for (i = 0u; i < arity; i++) {
    nodes = 0u;
    mask |= val_closed(v->args[i], &nodes) != 0 ? 0u : 1u << i;
  }
  /* S10b2b (ruling Q-S10b2b-2 (a)): keep the closed modulus in the key and
     pass both data arguments as parameters so one helper serves all calls. */
  if (mask != 0u && arity == 3u && (mask & 1u) == 0u)
    mask = 6u;
  if (f != NULL && mask != 0u)
    return helper_call(l, b, v, op, NO_DEF, spec, f, arity, mask, out);
  for (i = 0u; i < arity && f != NULL; i++)
    f = apply_value(l->m, f, v->args[i]);
  return got(l, f) && lower(l, b, f, out);
}

/* S10b u3 (B2, ruling 7a): the sealed defs that the lowering makes into a
   helper when an argument is open. S10b2 (USER ruling Q-S10b2-13 (a)): the
   Fp12 and Miller step arithmetic is in helpers too, thus one function body
   does not hold many copies of it (the WASM_BODY limit). S10b2b (ruling
   Q-S10b2b-2 (a)): pairStep is a helper too, so pairCheckT1 keeps a small
   Wasm local count. */
static const char *const HELPER_DEFS[] = {"feInv",  "hsMsg",  "poseidon2", "schnorrCheck",
                                          "f12Mul", "f12Inv", "mDblS",     "mAddS",
                                          "pairStep"};

/* S10b u3 (ruling 6a): natFe N on an open Nat N. The value is feToMont frMod
   (fe lo hi 0 0 0 0 0 0), with lo and hi the 32-bit limbs of N (a Nat is one
   64-bit word). N is below p, thus the value is N * R mod p, as the guest
   fold gives. */
static int nat_fe(Low *l, Buf *b, const Value *v, Operand *out) {
  const Value *limbs[8];
  const Value *f = NULL;
  const Value *md = NULL;
  uint32_t fe = UINT32_MAX;
  Operand x;
  uint32_t i;
  for (i = 0u; i < l->m->def_count; i++) {
    f = f == NULL && strcmp(l->m->defs[i].name, "feToMont") == 0 ? def_value(l->m, i) : f;
    md = md == NULL && strcmp(l->m->defs[i].name, "frMod") == 0 ? def_value(l->m, i) : md;
  }
  for (i = 0u; i < l->m->ctor_count; i++)
    fe = fe == UINT32_MAX && strcmp(l->m->ctors[i].name, "fe") == 0 ? i : fe;
  if (f == NULL || md == NULL || fe == UINT32_MAX || l->m->ctors[fe].field_count != 8u)
    return l->m->diag->set ? 0 : refuse(l, "natFe without the domain defs feToMont and frMod and the constructor fe");
  if (!lower(l, b, v->args[0], &x))
    return 0;
  limbs[0] = fresh(l, operand(atom(l, b, ex_bin(l, IR_OP_MOD, x.w, ex_const(l, (uint64_t)1 << 32)))));
  limbs[1] = fresh(l, operand(atom(l, b, ex_bin(l, IR_OP_DIV, x.w, ex_const(l, (uint64_t)1 << 32)))));
  for (i = 2u; i < 8u; i++)
    limbs[i] = val_word(l->m, 0u);
  if (!got(l, limbs[0]) || !got(l, limbs[1]))
    return 0;
  f = apply_value(l->m, f, md);
  f = f == NULL ? NULL : apply_value(l->m, f, val_ctor(l->m, fe, limbs, 8u));
  return got(l, f) && lower(l, b, f, out);
}

/* Q-S8b2-2 (a): a sealed def on open arguments. The lowering inlines each
   domain def, thus it unfolds the def here. S10b u3: natFe on an open Nat
   uses nat_fe (ruling 6a). A def of HELPER_DEFS with an open argument gives
   a CALL of a helper made from the def (B). */
static int sealed_spec(Low *l, Buf *b, const Value *v, Operand *out) {
  const char *name = l->m->defs[v->inst].name;
  const Value *f = NULL;
  uint32_t mask = 0u;
  uint32_t nodes;
  uint32_t i;
  for (i = 0u; i < sizeof HELPER_DEFS / sizeof HELPER_DEFS[0]; i++)
    f = f == NULL && strcmp(name, HELPER_DEFS[i]) == 0 ? def_value(l->m, v->inst) : f;
  for (i = 0u; i < v->argc; i++) {
    nodes = 0u;
    mask |= val_closed(v->args[i], &nodes) != 0 ? 0u : 1u << i;
  }
  if (strcmp(name, "natFe") == 0 && v->argc == 1u && mask != 0u)
    return nat_fe(l, b, v, out);
  /* S10b2b (ruling Q-S10b2b-2 (a)): keep the closed modulus, MDS and round
     constants in the key and pass both data inputs as parameters. */
  if (strcmp(name, "poseidon2") == 0 && v->argc == 5u && mask != 0u && (mask & 7u) == 0u)
    mask |= 24u;
  if (f != NULL && mask != 0u && v->argc <= HELPER_ARGS_MAX)
    return helper_call(l, b, v, OP_DEF_APP, v->inst, name, f, v->argc, mask, out);
  f = seal_unfold(l->m, v);
  return got(l, f) && lower(l, b, f, out);
}

/* A new block [TAG, the lowering of each of the N values of ARGS]. */
static int ctor_block(Low *l, Buf *b, uint64_t tag, const Value *const *args, uint32_t n, Operand *out) {
  Operand *ops = arena_alloc(l->m->arena, ((size_t)n + 1u) * sizeof *ops);
  uint32_t i;
  if (ops == NULL)
    return oom(l);
  for (i = 0; i < n; i++)
    if (!lower(l, b, args[i], &ops[i]))
      return 0;
  return block_ops(l, b, tag, ops, n, out);
}

/* A constructor with fewer arguments than its arity is a function. */
static int ctor_full(Low *l, Buf *b, const Value *v, uint32_t skip, uint32_t n, uint64_t tag, Operand *out) {
  return v->argc < skip + n ? closure(l) : ctor_block(l, b, tag, v->args + skip, n, out);
}

static int lower_ctor(Low *l, Buf *b, const Value *v, Operand *out) {
  const CtorInfo *c = &l->m->ctors[v->inst];
  const FamilyInfo *fam = &l->m->families[c->family];
  return ctor_full(l, b, v, fam->param_count, c->field_count, v->inst - fam->first_ctor, out);
}

/* A canonical value. An eliminator here has too few arguments, so it is a
   function. */
static int lower_canon(Low *l, Buf *b, const Value *v, Operand *out) {
  switch (v->op) {
  case OP_NAT:
  case OP_WORD:
  case OP_FLAG:
  case OP_UNIT:
  case OP_PROD:
  case OP_SUM:
  case OP_OPTION:
  case OP_LIST:
  case OP_FAMILY:
  case OP_UNIT_VAL:
  case OP_FLAG_NO:
  case OP_INTERVAL:
  case OP_SYSTEM:
    return give(l, out, 0);
  case OP_TRANSP:
  case OP_HCOMP:
    return internal(l, "a stuck cubical operation");
  case OP_FLAG_YES:
    return give(l, out, 1);
  case OP_PAIR:
  case OP_PACK:
    return ctor_full(l, b, v, 0, 2, 0, out);
  case OP_INL:
    return ctor_full(l, b, v, 0, 1, 0, out);
  case OP_INR:
  case OP_SOME:
    return ctor_full(l, b, v, 0, 1, 1, out);
  case OP_NONE:
  case OP_NIL:
    return ctor_full(l, b, v, 0, 0, 0, out);
  case OP_CONS:
    return ctor_full(l, b, v, 0, 2, 1, out);
  case OP_CTOR:
    return lower_ctor(l, b, v, out);
  case OP_FIRST:
  case OP_SECOND:
  case OP_EITHER:
  case OP_OPTION_ELIM:
  case OP_PURE:
  case OP_MAP:
  case OP_BIND:
  case OP_FOLD_NAT:
  case OP_FOLD_LIST:
  case OP_FOLD_FAMILY:
  case OP_UNFOLD:
  case OP_FILTER:
  case OP_WITNESS:
  case OP_PAYLOAD:
  case OP_NAT_ADD:
  case OP_W_ADD:
  case OP_W_SUB:
  case OP_W_MUL:
  case OP_W_MULHI:
  case OP_W_AND:
  case OP_W_OR:
  case OP_W_XOR:
  case OP_W_NOT:
  case OP_W_SHL:
  case OP_W_SHR:
  case OP_W_ROTL:
  case OP_W_ROTR:
  case OP_W_LT:
  case OP_W_EQ:
  case OP_FE_MUL:
  case OP_FE_ADD:
  case OP_FE_SUB:
  case OP_PT_MUL:
  case OP_PAIR_CHECK:
  case OP_DEF_APP:
  case OP_NAT_SUB:
  case OP_NAT_EQ:
  case OP_NAT_LE:
  case OP_FLAG_IF:
  case OP_PROJ:
  case OP_NAT_DIV:
  case OP_NAT_MOD:
  case OP_NONZERO_OF:
  case OP_NONZERO_VALUE:
  case OP_WIDE_MUL:
  case OP_WIDE_OF:
  case OP_WIDE_ADD:
  case OP_WIDE_EQ:
  case OP_WIDE_LE:
  case OP_WIDE_NARROW:
    return closure(l);
  case OP_NONZERO:
  case OP_WIDE:
    return give(l, out, 0);
  case OP_FM_LEN:
    return refuse(l, "len (the op count of a FreeMon trace at run time)");
  case OP_ELIM:
  case OP_KMAP:
  case OP_KMAP_OF:
  case OP_KMAP_GET:
  case OP_KMAP_SET:
  case OP_FIN:
  case OP_FIN_ADD:
  case OP_FIN_NEG:
  case OP_FIN_CASE:
  case OP_GLUE:
  case OP_GLUE_ELEM:
  case OP_UNGLUE:
    return refuse(l, "an elim, KMap, Fin or Glue operation");
  }
  return internal(l, "an unknown operation");
}

/* A Nat or Word operation on the two arguments of V. Each op is total. */
static int nat_bin(Low *l, Buf *b, const Value *v, IrOp op, Operand *out) {
  Operand x;
  Operand y;
  if (!lower(l, b, v->args[0], &x) || !lower(l, b, v->args[1], &y))
    return 0;
  *out = operand(atom(l, b, ex_bin(l, op, x.w, y.w)));
  return out->w != NULL;
}

/* wNot X: X xor 0xffffffff (S8b). */
static int word_not(Low *l, Buf *b, const Value *v, Operand *out) {
  Operand x;
  if (!lower(l, b, v->args[0], &x))
    return 0;
  *out = operand(atom(l, b, ex_bin(l, IR_OP_W_XOR, x.w, ex_const(l, 0xffffffffu))));
  return out->w != NULL;
}

/* wLt X Y and wEq X Y: a Sum Unit Unit block. The test OP selects the tag:
   inr unit when the test holds, else inl unit (S8b). */
static int word_cmp(Low *l, Buf *b, const Value *v, IrOp op, Operand *out) {
  Operand x;
  Operand y;
  Operand unit = operand(ex_const(l, 0));
  Operand yes;
  Operand no;
  Slot res = slot_new(l);
  Buf holds = buf_under(b);
  Buf fails = buf_under(b);
  *out = slot_get(l, res);
  if (!lower(l, b, v->args[0], &x) || !lower(l, b, v->args[1], &y))
    return 0;
  return unit.w != NULL && block_ops(l, &holds, 1, &unit, 1, &yes) && store(l, &holds, res, yes) &&
         block_ops(l, &fails, 0, &unit, 1, &no) && store(l, &fails, res, no) &&
         if_flag(l, b, ex_bin(l, op, x.w, y.w), &holds, &fails);
}

/* natAdd X Y: an Option block. ADD_CARRY selects the tag: none when the sum
   is larger than 2^64 - 1, else some (X + Y). */
static int nat_add(Low *l, Buf *b, const Value *v, Operand *out) {
  Operand x;
  Operand y;
  Operand sum;
  Operand some;
  Operand none;
  Slot res = slot_new(l);
  Buf carry = buf_under(b);
  Buf fits = buf_under(b);
  *out = slot_get(l, res);
  if (!lower(l, b, v->args[0], &x) || !lower(l, b, v->args[1], &y))
    return 0;
  sum = operand(ex_bin(l, IR_OP_ADD, x.w, y.w));
  return sum.w != NULL && block_ops(l, &carry, 0, NULL, 0, &none) && store(l, &carry, res, none) &&
         block_ops(l, &fits, 1, &sum, 1, &some) && store(l, &fits, res, some) &&
         if_flag(l, b, ex_bin(l, IR_OP_ADD_CARRY, x.w, y.w), &carry, &fits);
}

/* nonZero X: none when X is 0, else some X. */
static int nonzero_of(Low *l, Buf *b, const Value *v, Operand *out) {
  Operand x;
  Operand some;
  Operand none;
  Slot res = slot_new(l);
  Buf zero = buf_under(b);
  Buf other = buf_under(b);
  *out = slot_get(l, res);
  return lower(l, b, v->args[0], &x) && block_ops(l, &zero, 0, NULL, 0, &none) && store(l, &zero, res, none) &&
         block_ops(l, &other, 1, &x, 1, &some) && store(l, &other, res, some) &&
         if_flag(l, b, ex_bin(l, IR_OP_EQ, x.w, ex_const(l, 0)), &zero, &other);
}

/* Limb K of the Wide block X (S3): a Wide is a pair block, field 0 the
   high limb and field 1 the low limb. An atom, so a second use does not
   load again. */
static const IrExpr *limb(Low *l, Buf *b, const Operand *x, uint32_t k) {
  return atom(l, b, field_op(l, x->w, k).w);
}

/* wideMul X Y: the pair block [MUL_HI, MUL], the full product. */
static int wide_mul(Low *l, Buf *b, const Value *v, Operand *out) {
  Operand x;
  Operand y;
  Operand limbs[2];
  if (!lower(l, b, v->args[0], &x) || !lower(l, b, v->args[1], &y))
    return 0;
  limbs[0] = operand(ex_bin(l, IR_OP_MUL_HI, x.w, y.w));
  limbs[1] = operand(ex_bin(l, IR_OP_MUL, x.w, y.w));
  return limbs[0].w != NULL && limbs[1].w != NULL && block_ops(l, b, 0, limbs, 2, out);
}

/* wideOf X: the pair block [0, X]. */
static int wide_of(Low *l, Buf *b, const Value *v, Operand *out) {
  Operand limbs[2];
  limbs[0] = operand(ex_const(l, 0));
  return limbs[0].w != NULL && lower(l, b, v->args[0], &limbs[1]) && block_ops(l, b, 0, limbs, 2, out);
}

/* wideAdd P Q: an Option block. The low sum carries C1 into the high sum
   HS + C1. A carry out of HP + HQ or out of HS + C1 (never both) gives
   none, else some [HS + C1, LP + LQ]. */
static int wide_add(Low *l, Buf *b, const Value *v, Operand *out) {
  Operand p;
  Operand q;
  Operand w;
  Operand some;
  Operand none;
  Operand limbs[2];
  const IrExpr *hp;
  const IrExpr *lp;
  const IrExpr *hq;
  const IrExpr *lq;
  const IrExpr *c1;
  const IrExpr *hs;
  Slot res = slot_new(l);
  Buf over = buf_under(b);
  Buf fits = buf_under(b);
  *out = slot_get(l, res);
  if (!lower(l, b, v->args[0], &p) || !lower(l, b, v->args[1], &q))
    return 0;
  hp = limb(l, b, &p, 0);
  lp = limb(l, b, &p, 1);
  hq = limb(l, b, &q, 0);
  lq = limb(l, b, &q, 1);
  c1 = atom(l, b, ex_bin(l, IR_OP_ADD_CARRY, lp, lq));
  hs = atom(l, b, ex_bin(l, IR_OP_ADD, hp, hq));
  limbs[0] = operand(ex_bin(l, IR_OP_ADD, hs, c1));
  limbs[1] = operand(ex_bin(l, IR_OP_ADD, lp, lq));
  return limbs[0].w != NULL && limbs[1].w != NULL && block_ops(l, &over, 0, NULL, 0, &none) &&
         store(l, &over, res, none) && block_ops(l, &fits, 0, limbs, 2, &w) && block_ops(l, &fits, 1, &w, 1, &some) &&
         store(l, &fits, res, some) &&
         if_flag(l, b, ex_bin(l, IR_OP_ADD, ex_bin(l, IR_OP_ADD_CARRY, hp, hq), ex_bin(l, IR_OP_ADD_CARRY, hs, c1)), &over,
                 &fits);
}

/* wideEq P Q = EQ(HP, HQ) EQ(LP, LQ). wideLe P Q = (1 - LE(HQ, HP)) +
   EQ(HP, HQ) LE(LP, LQ): HP < HQ, or HP = HQ and LP <= LQ. */
static int wide_test(Low *l, Buf *b, const Value *v, int le, Operand *out) {
  Operand p;
  Operand q;
  const IrExpr *hp;
  const IrExpr *lp;
  const IrExpr *hq;
  const IrExpr *lq;
  if (!lower(l, b, v->args[0], &p) || !lower(l, b, v->args[1], &q))
    return 0;
  hp = limb(l, b, &p, 0);
  lp = limb(l, b, &p, 1);
  hq = limb(l, b, &q, 0);
  lq = limb(l, b, &q, 1);
  *out = operand(atom(l, b, le ? ex_bin(l, IR_OP_ADD, ex_bin(l, IR_OP_SUB, ex_const(l, 1), ex_bin(l, IR_OP_LE, hq, hp)),
                                        ex_bin(l, IR_OP_MUL, ex_bin(l, IR_OP_EQ, hp, hq), ex_bin(l, IR_OP_LE, lp, lq)))
                               : ex_bin(l, IR_OP_MUL, ex_bin(l, IR_OP_EQ, hp, hq), ex_bin(l, IR_OP_EQ, lp, lq))));
  return out->w != NULL;
}

/* wideNarrow P: some LP when HP is 0, else none. */
static int wide_narrow(Low *l, Buf *b, const Value *v, Operand *out) {
  Operand p;
  Operand lo;
  Operand some;
  Operand none;
  const IrExpr *hp;
  Slot res = slot_new(l);
  Buf zero = buf_under(b);
  Buf other = buf_under(b);
  *out = slot_get(l, res);
  if (!lower(l, b, v->args[0], &p))
    return 0;
  hp = limb(l, b, &p, 0);
  lo = operand(limb(l, b, &p, 1));
  return hp != NULL && lo.w != NULL && block_ops(l, &zero, 1, &lo, 1, &some) && store(l, &zero, res, some) &&
         block_ops(l, &other, 0, NULL, 0, &none) && store(l, &other, res, none) &&
         if_flag(l, b, ex_bin(l, IR_OP_EQ, hp, ex_const(l, 0)), &zero, &other);
}

/* Field K of the block X. */
static int field_of(Low *l, Buf *b, const Value *xv, uint32_t k, Operand *out) {
  Operand x;
  Slot res = slot_new(l);
  *out = slot_get(l, res);
  return lower(l, b, xv, &x) && store(l, b, res, field_op(l, x.w, k));
}

static int flag_if(Low *l, Buf *b, const Value *v, Operand *out) {
  Operand c;
  Slot res = slot_new(l);
  Buf yes = buf_under(b);
  Buf no = buf_under(b);
  *out = slot_get(l, res);
  return lower(l, b, v->args[0], &c) && lower_into(l, &yes, v->args[1], res) && lower_into(l, &no, v->args[2], res) &&
         if_flag(l, b, c.w, &yes, &no);
}

/* SWITCH on the tag of X, N arms. Arm I applies CASES[I] to the FIELDS[I]
   fields of the block (with 0 fields, the arm lowers CASES[I]), then to the
   M values of MORE. */
static int cases_more(Low *l, Buf *b, const Value *xv, const Value *const *cases, const uint32_t *fields, uint32_t n,
                      const Value *const *more, uint32_t m, Operand *out) {
  IrBlock *arms = arena_alloc(l->m->arena, ((size_t)n + 1u) * sizeof *arms);
  Operand *args;
  Operand x;
  Slot res = slot_new(l);
  Buf arm;
  uint32_t i;
  uint32_t k;
  *out = slot_get(l, res);
  if (arms == NULL)
    return oom(l);
  if (!lower(l, b, xv, &x))
    return 0;
  for (i = 0; i < n; i++) {
    arm = buf_under(b);
    args = arena_alloc(l->m->arena, ((size_t)fields[i] + 1u) * sizeof *args);
    if (args == NULL)
      return oom(l);
    for (k = 0; k < fields[i]; k++)
      if (!field_at(l, &arm, x.w, k, &args[k]))
        return 0;
    if (!apply_more(l, &arm, cases[i], args, fields[i], more, m, res))
      return 0;
    arms[i] = block_of(&arm);
  }
  return st_switch(l, b, ex_load(l, x.w, 0), arms, n);
}

static int cases_of(Low *l, Buf *b, const Value *xv, const Value *const *cases, const uint32_t *fields, uint32_t n, Operand *out) {
  return cases_more(l, b, xv, cases, fields, n, NULL, 0u, out);
}

static int two_cases(Low *l, Buf *b, const Value *v, uint32_t none_fields, Operand *out) {
  uint32_t fields[2];
  fields[0] = none_fields;
  fields[1] = 1;
  return cases_of(l, b, v->args[2], v->args, fields, 2, out);
}

/* The fuel of a walk over a heap spine. */
#define SPINE_FUEL ((uint64_t)1 << 63)

/* A constructor without a recursive field. */
#define NO_REC UINT32_MAX

/* The recursive field of each list tag: nil has none, cons has the tail. */
static const uint32_t LIST_REC[2] = {NO_REC, 1u};

/* The locals of a walk: the reversed chain, its length, the node where the
   walk stopped, and the WHILE condition. */
typedef struct {
  uint32_t rev;
  uint32_t count;
  uint32_t cur;
  uint32_t cont;
} Walk;

static Walk walk_new(Low *l) {
  Walk w;
  w.rev = local_new(l);
  w.count = local_new(l);
  w.cur = local_new(l);
  w.cont = local_new(l);
  return w;
}

/* REV := a new chain cell [1, the word of OP, REV], and COUNT increases by
   1. */
static int chain_push(Low *l, Buf *b, const Walk *w, Operand op) {
  Operand ops[2];
  Operand c;
  ops[0] = op;
  ops[1] = operand(ex_local(l, w->rev));
  return block_ops(l, b, 1, ops, 2u, &c) && set(l, b, w->rev, c.w) &&
         set(l, b, w->count, ex_bin(l, IR_OP_ADD, ex_local(l, w->count), ex_const(l, 1)));
}

/* A walk step at a node whose recursive field is K: push the node, then go
   to field K. */
static int walk_step(Low *l, Buf *b, const Walk *w, uint32_t k) {
  const IrExpr *cur = ex_local(l, w->cur);
  return chain_push(l, b, w, operand(cur)) && set(l, b, w->cur, field_op(l, cur, k).w);
}

/* The spine walk of X. A node with tag I has the recursive field REC[I] (or
   NO_REC). A node with a recursive field goes on the chain. The walk stops
   at a node without one (CUR). The cell of the last node comes first. The
   WHILE has the count FUEL (S9a, D4). */
static int walk_fuel(Low *l, Buf *b, Operand x, const uint32_t *rec, uint32_t n, uint64_t fuel, Walk *w) {
  IrBlock *arms = arena_alloc(l->m->arena, ((size_t)n + 1u) * sizeof *arms);
  Buf body = buf_under(b);
  Buf arm;
  uint32_t i;
  *w = walk_new(l);
  if (arms == NULL)
    return oom(l);
  for (i = 0; i < n; i++) {
    arm = buf_under(&body);
    if (!(rec[i] == NO_REC ? set(l, &arm, w->cont, ex_const(l, 0)) : walk_step(l, &arm, w, rec[i])))
      return 0;
    arms[i] = block_of(&arm);
  }
  return set(l, b, w->rev, ex_const(l, 0)) && set(l, b, w->count, ex_const(l, 0)) && set(l, b, w->cur, x.w) &&
         set(l, b, w->cont, ex_const(l, 1)) &&
         st_switch(l, &body, ex_load(l, ex_local(l, w->cur), 0), arms, n) &&
         st_while(l, b, ex_const(l, fuel), w->cont, &body);
}

/* The spine walk of X with the fuel SPINE_FUEL. */
static int walk(Low *l, Buf *b, Operand x, const uint32_t *rec, uint32_t n, Walk *w) {
  return walk_fuel(l, b, x, rec, n, SPINE_FUEL, w);
}

/* The start of a pass over the chain of W: NODE := field 0 of the cell. */
static int chain_node(Low *l, Buf *body, const Walk *w, const IrExpr **node) {
  uint32_t t = local_new(l);
  *node = ex_local(l, t);
  return set(l, body, t, field_op(l, ex_local(l, w->rev), 0).w);
}

/* The start of a pass over a chain of list nodes: H := the head. */
static int chain_head(Low *l, Buf *body, const Walk *w, Operand *h) {
  const IrExpr *node;
  return chain_node(l, body, w, &node) && field_at(l, body, node, 0, h);
}

/* The end of a pass: REV := the next cell, and REPEAT COUNT {BODY}. */
static int chain_end(Low *l, Buf *b, const Walk *w, Buf *body) {
  return set(l, body, w->rev, field_op(l, ex_local(l, w->rev), 1).w) && st_repeat(l, b, ex_local(l, w->count), body);
}

/* OUT := nil. */
static int tail_init(Low *l, Buf *b, Slot out) {
  Operand nil;
  return block_ops(l, b, 0, NULL, 0, &nil) && store(l, b, out, nil);
}

/* OUT := a new cons cell [1, H, OUT]. */
static int prepend(Low *l, Buf *b, Operand h, Slot out) {
  Operand ops[2];
  Operand c;
  ops[0] = h;
  ops[1] = slot_get(l, out);
  return block_ops(l, b, 1, ops, 2u, &c) && store(l, b, out, c);
}

/* A right fold over a list. F takes the head, then the acc. */
static int fold_list(Low *l, Buf *b, const Value *v, Operand *out) {
  Operand x;
  Operand args[2];
  Walk w;
  Slot acc = slot_new(l);
  Buf in = buf_under(b);
  Buf body = buf_under(b);
  *out = slot_get(l, acc);
  args[1] = slot_get(l, acc);
  return lower(l, b, v->args[2], &x) && walk(l, b, x, LIST_REC, 2u, &w) && lower_into(l, &in, v->args[1], acc) &&
         splice(l, b, &in) && chain_head(l, &body, &w, &args[0]) &&
         apply_into(l, &body, v->args[0], args, 2u, acc) && chain_end(l, b, &w, &body);
}

/* MAP on a list. */
static int list_map(Low *l, Buf *b, const Value *v, Operand *out) {
  Operand x;
  Operand h;
  Walk w;
  Slot res = slot_new(l);
  Slot ys = slot_new(l);
  Buf body = buf_under(b);
  *out = slot_get(l, res);
  return lower(l, b, v->args[1], &x) && walk(l, b, x, LIST_REC, 2u, &w) && tail_init(l, b, res) &&
         chain_head(l, &body, &w, &h) && apply_into(l, &body, v->args[0], &h, 1u, ys) &&
         prepend(l, &body, slot_get(l, ys), res) && chain_end(l, b, &w, &body);
}

/* BIND on a list. The pass starts at the last node and puts the items of
   each result of F in front. */
static int list_bind(Low *l, Buf *b, const Value *v, Operand *out) {
  Operand x;
  Operand h;
  Operand y;
  Walk w;
  Walk u;
  Slot res = slot_new(l);
  Slot rs = slot_new(l);
  Buf body = buf_under(b);
  Buf inner = buf_under(&body);
  *out = slot_get(l, res);
  return lower(l, b, v->args[0], &x) && walk(l, b, x, LIST_REC, 2u, &w) && tail_init(l, b, res) &&
         chain_head(l, &body, &w, &h) && apply_into(l, &body, v->args[1], &h, 1u, rs) &&
         walk(l, &body, slot_get(l, rs), LIST_REC, 2u, &u) &&
         chain_head(l, &inner, &u, &y) && prepend(l, &inner, y, res) && chain_end(l, &body, &u, &inner) &&
         chain_end(l, b, &w, &body);
}

/* FILTER on a list. The pass starts at the last node and keeps each item
   whose test is 1. */
static int list_filter(Low *l, Buf *b, const Value *v, Operand *out) {
  Operand x;
  Operand h;
  Walk w;
  Slot res = slot_new(l);
  Slot ts = slot_new(l);
  Buf body = buf_under(b);
  Buf keep = buf_under(&body);
  Buf drop = buf_under(&body);
  *out = slot_get(l, res);
  return lower(l, b, v->args[1], &x) && walk(l, b, x, LIST_REC, 2u, &w) && tail_init(l, b, res) &&
         chain_head(l, &body, &w, &h) && apply_into(l, &body, v->args[0], &h, 1u, ts) && prepend(l, &keep, h, res) &&
         if_flag(l, &body, ex_local(l, ts.w), &keep, &drop) &&
         chain_end(l, b, &w, &body);
}

/* Push the item of the pair at P, then SEED := the next seed. */
static int unfold_push(Low *l, Buf *b, const Walk *w, const IrExpr *p, Slot seed) {
  Operand a;
  Operand s;
  return field_at(l, b, p, 0, &a) && field_at(l, b, p, 1, &s) && chain_push(l, b, w, a) && store(l, b, seed, s);
}

/* The WHILE body of an unfold: R := G SEED. None stops; some(pair) pushes
   the item. */
static int unfold_step(Low *l, Buf *b, const Walk *w, const Value *g, Slot seed) {
  Operand s = slot_get(l, seed);
  Operand p;
  Slot rs = slot_new(l);
  Operand r = slot_get(l, rs);
  Buf some = buf_under(b);
  Buf none = buf_under(b);
  return apply_into(l, b, g, &s, 1u, rs) && field_at(l, &some, r.w, 0, &p) && unfold_push(l, &some, w, p.w, seed) &&
         set(l, &none, w->cont, ex_const(l, 0)) && if_flag(l, b, ex_load(l, r.w, 0), &some, &none);
}

/* UNFOLD G LIMIT SEED. The WHILE pushes the items on a chain, then a pass
   from the last item builds the list. */
static int unfold(Low *l, Buf *b, const Value *v, Operand *out) {
  Operand lim;
  Operand h;
  Walk w = walk_new(l);
  Slot res = slot_new(l);
  Slot seed = slot_new(l);
  Buf in = buf_under(b);
  Buf step = buf_under(&in);
  Buf body = buf_under(&in);
  *out = slot_get(l, res);
  return lower(l, b, v->args[1], &lim) && set(l, &in, w.rev, ex_const(l, 0)) && set(l, &in, w.count, ex_const(l, 0)) &&
         set(l, &in, w.cont, ex_const(l, 1)) && lower_into(l, &in, v->args[2], seed) &&
         unfold_step(l, &step, &w, v->args[0], seed) && st_while(l, &in, lim.w, w.cont, &step) && tail_init(l, &in, res) &&
         field_at(l, &body, ex_local(l, w.rev), 0, &h) && prepend(l, &body, h, res) && chain_end(l, &in, &w, &body) &&
         splice(l, b, &in);
}

/* A fold step at the node ADDR of the constructor C: ACC := FN applied to
   the fields, with ACC for the recursive field R. */
static int fam_case(Low *l, Buf *b, const IrExpr *base, const Value *fn, const CtorInfo *c, uint32_t r, Slot acc) {
  Operand *args = arena_alloc(l->m->arena, ((size_t)c->field_count + 1u) * sizeof *args);
  uint32_t k;
  if (args == NULL)
    return oom(l);
  for (k = 0; k < c->field_count; k++)
    if (k != r && !field_at(l, b, base, k, &args[k]))
      return 0;
  if (r < c->field_count)
    args[r] = slot_get(l, acc);
  return apply_into(l, b, fn, args, c->field_count, acc);
}

/* SWITCH on the tag of the node at ADDR into ACC. When REC_ARMS is 1, the
   arms of the constructors with a recursive field apply their case (else
   the arms of the ones without). The other arms are not reached; they are
   empty. */
static int fam_switch(Low *l, Buf *b, const IrExpr *base, const Value *v, const uint32_t *rec, int rec_arms, Slot acc) {
  const FamilyInfo *fam = &l->m->families[v->inst];
  IrBlock *arms = arena_alloc(l->m->arena, ((size_t)fam->ctor_count + 1u) * sizeof *arms);
  Buf arm;
  uint32_t i;
  if (arms == NULL)
    return oom(l);
  for (i = 0; i < fam->ctor_count; i++) {
    arm = buf_under(b);
    if ((rec[i] != NO_REC) == rec_arms && !fam_case(l, &arm, base, v->args[i], &l->m->ctors[fam->first_ctor + i], rec[i], acc))
      return 0;
    arms[i] = block_of(&arm);
  }
  return st_switch(l, b, ex_load(l, base, 0), arms, fam->ctor_count);
}

/* A fold over a linear family: the walk, the base node into ACC, then a
   pass from the last recursive node with ACC for its recursive field. */
static int family_spine(Low *l, Buf *b, const Value *v, const uint32_t *rec, Operand *out) {
  const FamilyInfo *fam = &l->m->families[v->inst];
  const IrExpr *node;
  Operand x;
  Walk w;
  Slot acc = slot_new(l);
  Buf in = buf_under(b);
  Buf body = buf_under(b);
  *out = slot_get(l, acc);
  return lower(l, b, v->args[v->argc - 1u], &x) && walk(l, b, x, rec, fam->ctor_count, &w) &&
         fam_switch(l, &in, ex_local(l, w.cur), v, rec, 0, acc) && splice(l, b, &in) &&
         chain_node(l, &body, &w, &node) && fam_switch(l, &body, node, v, rec, 1, acc) && chain_end(l, b, &w, &body);
}

/* A fold over a family without a recursive field is a case split. With at
   most one recursive field in each constructor, it is a spine walk. The
   arguments are the cases of each constructor of the block, the target of
   each family of the block, then the value (stuck_fold). A family outside a
   block is a block of one. The cases of this family start at off. A
   recursive fold over a block of families refuses (S3). */
static int family_fold(Low *l, Buf *b, const Value *v, Operand *out) {
  const FamilyInfo *fam = &l->m->families[v->inst];
  uint32_t off = fam->first_ctor - l->m->families[fam->block_first].first_ctor;
  uint32_t *fields = arena_alloc(l->m->arena, ((size_t)fam->ctor_count + 1u) * sizeof *fields);
  uint32_t *recs = arena_alloc(l->m->arena, ((size_t)fam->ctor_count + 1u) * sizeof *recs);
  const CtorInfo *c;
  uint32_t rec = 0;
  uint32_t here;
  uint32_t i;
  uint32_t k;
  if (fields == NULL || recs == NULL)
    return oom(l);
  for (i = 0; i < fam->ctor_count; i++) {
    c = &l->m->ctors[fam->first_ctor + i];
    here = 0;
    recs[i] = NO_REC;
    for (k = 0; k < c->field_count; k++) {
      here += c->fields[k].recursive ? 1u : 0u;
      recs[i] = c->fields[k].recursive ? k : recs[i];
    }
    if (here > 1u)
      return diag_fail(l->m->diag, "REFUSE_RUNTIME_TREE", l->m->def, "a fold over a tree of %s must exist at run time (HOST-LIMIT)", fam->name);
    rec += here;
    fields[i] = c->field_count;
  }
  if (rec != 0 && fam->block_count > 1u)
    return diag_fail(l->m->diag, "REFUSE_LOWER", l->m->def, "a recursive fold over a block of families");
  return rec != 0 ? family_spine(l, b, v, recs, out) : cases_of(l, b, v->args[v->argc - 1u], v->args + off, fields, fam->ctor_count, out);
}

/* The two arms of an option or a sum: a SWITCH on the tag of X. */
static int two_arms(Low *l, Buf *b, Operand x, const Buf *a0, const Buf *a1) {
  IrBlock *arms = arena_alloc(l->m->arena, 2u * sizeof *arms);
  if (arms == NULL)
    return oom(l);
  arms[0] = block_of(a0);
  arms[1] = block_of(a1);
  return st_switch(l, b, ex_load(l, x.w, 0), arms, 2u);
}

/* Lowers the option or sum XV into X. Arm 0 gets RES := X; arm 1 gets P :=
   the payload. */
static int carrier_begin(Low *l, Buf *b, const Value *xv, Slot res, Operand *x, Buf *a0, Buf *a1, Operand *p) {
  return lower(l, b, xv, x) && store(l, a0, res, *x) && field_at(l, a1, x->w, 0, p);
}

static int carrier_map(Low *l, Buf *b, const Value *v, Operand *out) {
  Operand x;
  Operand p;
  Operand y;
  Operand t;
  Slot res = slot_new(l);
  Slot ts = slot_new(l);
  Buf a0 = buf_under(b);
  Buf a1 = buf_under(b);
  *out = slot_get(l, res);
  t = slot_get(l, ts);
  return carrier_begin(l, b, v->args[1], res, &x, &a0, &a1, &p) && apply_into(l, &a1, v->args[0], &p, 1, ts) &&
         block_ops(l, &a1, 1, &t, 1, &y) && store(l, &a1, res, y) && two_arms(l, b, x, &a0, &a1);
}

static int carrier_bind(Low *l, Buf *b, const Value *v, Operand *out) {
  Operand x;
  Operand p;
  Slot res = slot_new(l);
  Buf a0 = buf_under(b);
  Buf a1 = buf_under(b);
  *out = slot_get(l, res);
  return carrier_begin(l, b, v->args[0], res, &x, &a0, &a1, &p) && apply_into(l, &a1, v->args[1], &p, 1, res) &&
         two_arms(l, b, x, &a0, &a1);
}

static int carrier_filter(Low *l, Buf *b, const Value *v, Operand *out) {
  Operand x;
  Operand p;
  Operand y;
  Slot res = slot_new(l);
  Slot ts = slot_new(l);
  Buf a0 = buf_under(b);
  Buf a1 = buf_under(b);
  Buf keep = buf_under(&a1);
  Buf drop = buf_under(&a1);
  *out = slot_get(l, res);
  return carrier_begin(l, b, v->args[1], res, &x, &a0, &a1, &p) && apply_into(l, &a1, v->args[0], &p, 1, ts) &&
         store(l, &keep, res, x) && block_ops(l, &drop, 0, NULL, 0, &y) && store(l, &drop, res, y) &&
         if_flag(l, &a1, ex_local(l, ts.w), &keep, &drop) &&
         two_arms(l, b, x, &a0, &a1);
}

/* FILTER on a list, or on a sum. */
static int not_option(Low *l, Buf *b, const Value *v, Operand *out) {
  return v->inst == CARRIER_LIST ? list_filter(l, b, v, out) : internal(l, "a filter over a sum");
}

/* ACC := Z, then ACC := STEP ACC, N times. */
static int fold_nat(Low *l, Buf *b, const Value *v, Operand *out) {
  Operand n;
  Operand a;
  Slot acc = slot_new(l);
  Buf in = buf_under(b);
  Buf body = buf_under(&in);
  *out = slot_get(l, acc);
  a = slot_get(l, acc);
  return lower(l, b, v->args[2], &n) && lower_into(l, &in, v->args[1], acc) && apply_into(l, &body, v->args[0], &a, 1, acc) &&
         st_repeat(l, &in, n.w, &body) && splice(l, b, &in);
}

/* The fields of the two Sum arms: each case gets the payload. */
static const uint32_t SUM_FIELDS[2] = {1u, 1u};

/* elim P CL CR X at Sum (OI-23): a SWITCH on the tag of X (0 = inl, 1 = inr),
   as either. A Sum Unit Unit flag lowers to an i32 tag and a result slot. An
   elim at Unit or at a domain family stays refused. */
static int sum_elim(Low *l, Buf *b, const Value *v, Operand *out) {
  if (v->field != 0u || v->inst != 2u)
    return refuse(l, "an elim, KMap, Fin or Glue operation");
  return cases_of(l, b, v->args[3], v->args + 1, SUM_FIELDS, 2, out);
}

/* An eliminator on a variable. */
/* S9a: the refusal of a stuck elim. */
static int elim_refuse(Low *l, const Value *v) {
  (void)v;
  return refuse(l, "an elim, KMap, Fin or Glue operation");
}

/* S9a (D26): the lowering reads the operand of LEVEL. */
static void watch_read(Low *l, uint32_t level) {
  uint32_t i;
  for (i = 0; i < l->watch_count; i++)
    l->watch_hit |= l->watch[i] == level ? (uint32_t)1 << i : 0u;
}

/* S9a (D3 (ii)): a step of a run-time elim at the node BASE of the
   constructor C: ACC := FN applied to each field, with ACC after the
   recursive field R (the induction hypothesis). */
static int elim_case(Low *l, Buf *b, const IrExpr *base, const Value *fn, const CtorInfo *c, uint32_t r, Slot acc) {
  Operand *args = arena_alloc(l->m->arena, ((size_t)c->field_count + 2u) * sizeof *args);
  uint32_t k;
  uint32_t n = 0;
  if (args == NULL)
    return oom(l);
  for (k = 0; k < c->field_count; k++) {
    if (!field_at(l, b, base, k, &args[n++]))
      return 0;
    if (k == r)
      args[n++] = slot_get(l, acc);
  }
  return apply_into(l, b, fn, args, n, acc);
}

/* S9a (D3 (ii)): SWITCH on the tag of the node at BASE into ACC. When
   REC_ARMS is 1, the arms of the constructors with a recursive field apply
   their case (else the arms of the ones without). The other arms are
   empty. */
static int elim_switch(Low *l, Buf *b, const IrExpr *base, const Value *v, const uint32_t *rec, int rec_arms, Slot acc) {
  const FamilyInfo *fam = &l->m->families[v->field - 1u];
  IrBlock *arms = arena_alloc(l->m->arena, ((size_t)fam->ctor_count + 1u) * sizeof *arms);
  Buf arm;
  uint32_t i;
  if (arms == NULL)
    return oom(l);
  for (i = 0; i < fam->ctor_count; i++) {
    arm = buf_under(b);
    if ((rec[i] != NO_REC) == rec_arms &&
        !elim_case(l, &arm, base, v->args[1u + i], &l->m->ctors[fam->first_ctor + i], rec[i], acc))
      return 0;
    arms[i] = block_of(&arm);
  }
  return st_switch(l, b, ex_load(l, base, 0), arms, fam->ctor_count);
}

/* S9a (D3 (ii), D4): a run-time elim with a case that reads `ih`. The walk
   of the spine of X, the case of the stop node into ACC, then a pass from
   the last recursive node to the first. In a host-form entry, the walk over
   a family with the bound B stops after B + 1 nodes: a longer spine returns
   the status 1, and the pass is a WHILE with a count-down local. Else the
   walk has the fuel SPINE_FUEL and the pass is a REPEAT; then an ALLOC in a
   step has no static heap bound. */
static int elim_walk(Low *l, Buf *b, const Value *v, Operand x, const uint32_t *rec, Slot acc) {
  const FamilyInfo *fam = &l->m->families[v->field - 1u];
  uint64_t bound = l->host != 0u ? family_bound(l->m, v->field - 1u) : 0u;
  uint64_t fuel = bound != 0u ? bound + 1u : SPINE_FUEL;
  const IrExpr *node;
  Walk w;
  Buf stop = buf_under(b);
  Buf go = buf_under(b);
  Buf in = buf_under(b);
  Buf body = buf_under(b);
  uint32_t left;
  if (!walk_fuel(l, b, x, rec, fam->ctor_count, fuel, &w))
    return 0;
  if (bound != 0u && !(emit(l, &stop, stmt_expr(l, IR_STMT_RETURN, ex_const(l, 1))) &&
                       st_if(l, b, ex_local(l, w.cont), &stop, &go)))
    return 0;
  if (!elim_switch(l, &in, ex_local(l, w.cur), v, rec, 0, acc) || !splice(l, b, &in) ||
      !chain_node(l, &body, &w, &node) || !elim_switch(l, &body, node, v, rec, 1, acc))
    return 0;
  if (bound == 0u)
    return chain_end(l, b, &w, &body);
  left = local_new(l);
  return set(l, b, left, ex_local(l, w.count)) &&
         set(l, &body, w.rev, field_op(l, ex_local(l, w.rev), 1).w) &&
         set(l, &body, left, ex_bin(l, IR_OP_SUB, ex_local(l, left), ex_const(l, 1))) &&
         st_while(l, b, ex_const(l, fuel), left, &body);
}

/* S9a (D3, D4, D26 to D28): a stuck elim of a family at run time. Arm I
   applies case I to each field, with a variable for the induction
   hypothesis after a recursive field. That variable has no value in an
   arm. When no case reads it, the elim is a SWITCH on the tag of the
   scrutinee. When a case reads it, the elim is the walk of elim_walk. These
   stay refusals: a function motive, a word family, a block of families, a
   family with an index or a path constructor, and a constructor with two
   recursive fields. S10a (u2): a family with a parameter is no refusal. */
static int family_elim(Low *l, Buf *b, const Value *v, Operand *out) {
  const FamilyInfo *fam = &l->m->families[v->field - 1u];
  IrBlock *arms = arena_alloc(l->m->arena, ((size_t)fam->ctor_count + 1u) * sizeof *arms);
  uint32_t *rec = arena_alloc(l->m->arena, ((size_t)fam->ctor_count + 1u) * sizeof *rec);
  const CtorInfo *c;
  const Value *var;
  const Value *type;
  Operand *args;
  Operand x;
  Slot res;
  Buf arm;
  uint32_t i;
  uint32_t k;
  uint32_t n;
  uint32_t ih;
  uint32_t slot;
  uint32_t hit = 0;
  int ok;
  if (arms == NULL || rec == NULL)
    return oom(l);
  if (fam->block_count > 1u || fam->index_count != 0u || v->argc != fam->ctor_count + 2u)
    return elim_refuse(l, v);
  for (i = 0; i < fam->ctor_count; i++) {
    c = &l->m->ctors[fam->first_ctor + i];
    rec[i] = NO_REC;
    if (c->interval_count != 0u)
      return elim_refuse(l, v);
    for (k = 0; k < c->field_count; k++) {
      if (c->fields[k].recursive && rec[i] != NO_REC)
        return elim_refuse(l, v);
      if (c->fields[k].recursive)
        rec[i] = k;
    }
  }
  var = fresh(l, operand(ex_const(l, 0)));
  type = var == NULL ? NULL : apply_value(l->m, v->args[0], var);
  if (!got(l, type))
    return 0;
  if (type->kind == VAL_PI)
    return elim_refuse(l, v);
  res = slot_new(l);
  *out = slot_get(l, res);
  if (!lower(l, b, v->args[v->argc - 1u], &x))
    return 0;
  for (i = 0; i < fam->ctor_count && hit == 0u; i++) {
    c = &l->m->ctors[fam->first_ctor + i];
    arm = buf_under(b);
    args = arena_alloc(l->m->arena, ((size_t)c->field_count + 2u) * sizeof *args);
    if (args == NULL)
      return oom(l);
    if (rec[i] != NO_REC && l->watch_count == LOW_WATCH_MAX)
      return elim_refuse(l, v);
    n = 0;
    ih = NO_REC;
    for (k = 0; k < c->field_count; k++) {
      if (!field_at(l, &arm, x.w, k, &args[n++]))
        return 0;
      if (k == rec[i]) {
        ih = n;
        args[n++] = operand(ex_const(l, 0));
      }
    }
    slot = l->watch_count;
    if (ih != NO_REC) {
      l->watch[slot] = l->level_count + ih;
      l->watch_hit &= ~((uint32_t)1 << slot);
      l->watch_count++;
    }
    ok = apply_into(l, &arm, v->args[1u + i], args, n, res);
    if (ih != NO_REC) {
      l->watch_count--;
      hit = (l->watch_hit >> slot) & 1u;
    }
    if (!ok)
      return 0;
    arms[i] = block_of(&arm);
  }
  if (hit != 0u)
    return elim_walk(l, b, v, x, rec, res);
  return st_switch(l, b, ex_load(l, x.w, 0), arms, fam->ctor_count);
}

static int lower_stuck(Low *l, Buf *b, const Value *v, Operand *out) {
  switch (v->op) {
  case OP_NAT:
  case OP_WORD:
  case OP_FLAG:
  case OP_UNIT:
  case OP_PROD:
  case OP_SUM:
  case OP_OPTION:
  case OP_LIST:
  case OP_FAMILY:
  case OP_UNIT_VAL:
  case OP_FLAG_YES:
  case OP_FLAG_NO:
  case OP_PAIR:
  case OP_INL:
  case OP_INR:
  case OP_NONE:
  case OP_SOME:
  case OP_NIL:
  case OP_CONS:
  case OP_PACK:
  case OP_CTOR:
  case OP_PURE:
  case OP_INTERVAL:
  case OP_SYSTEM:
    return internal(l, "a stuck canonical value");
  case OP_TRANSP:
  case OP_HCOMP:
    return internal(l, "a stuck cubical operation");
  case OP_FIRST:
  case OP_WITNESS:
    return field_of(l, b, v->args[0], 0, out);
  case OP_SECOND:
  case OP_PAYLOAD:
    return field_of(l, b, v->args[0], 1, out);
  case OP_PROJ:
    return field_of(l, b, v->args[0], v->field, out);
  case OP_EITHER:
    return two_cases(l, b, v, 1, out);
  case OP_OPTION_ELIM:
    return two_cases(l, b, v, 0, out);
  case OP_MAP:
    return v->inst == CARRIER_LIST ? list_map(l, b, v, out) : carrier_map(l, b, v, out);
  case OP_BIND:
    return v->inst == CARRIER_LIST ? list_bind(l, b, v, out) : carrier_bind(l, b, v, out);
  case OP_FILTER:
    return v->inst == CARRIER_OPTION ? carrier_filter(l, b, v, out) : not_option(l, b, v, out);
  case OP_FOLD_NAT:
    return fold_nat(l, b, v, out);
  case OP_FOLD_LIST:
    return fold_list(l, b, v, out);
  case OP_UNFOLD:
    return unfold(l, b, v, out);
  case OP_FOLD_FAMILY:
    return family_fold(l, b, v, out);
  case OP_NAT_SUB:
    return nat_bin(l, b, v, IR_OP_SUB, out);
  case OP_NAT_EQ:
    return nat_bin(l, b, v, IR_OP_EQ, out);
  case OP_NAT_LE:
    return nat_bin(l, b, v, IR_OP_LE, out);
  case OP_FLAG_IF:
    return flag_if(l, b, v, out);
  case OP_NAT_ADD:
    return nat_add(l, b, v, out);
  case OP_NAT_DIV:
    return nat_bin(l, b, v, IR_OP_DIV, out);
  case OP_NAT_MOD:
    return nat_bin(l, b, v, IR_OP_MOD, out);
  case OP_W_ADD:
    return nat_bin(l, b, v, IR_OP_W_ADD, out);
  case OP_W_SUB:
    return nat_bin(l, b, v, IR_OP_W_SUB, out);
  case OP_W_MUL:
    return nat_bin(l, b, v, IR_OP_W_MUL, out);
  case OP_W_MULHI:
    return nat_bin(l, b, v, IR_OP_W_MULHI, out);
  case OP_W_AND:
    return nat_bin(l, b, v, IR_OP_W_AND, out);
  case OP_W_OR:
    return nat_bin(l, b, v, IR_OP_W_OR, out);
  case OP_W_XOR:
    return nat_bin(l, b, v, IR_OP_W_XOR, out);
  case OP_W_SHL:
    return nat_bin(l, b, v, IR_OP_W_SHL, out);
  case OP_W_SHR:
    return nat_bin(l, b, v, IR_OP_W_SHR, out);
  case OP_W_ROTL:
    return nat_bin(l, b, v, IR_OP_W_ROTL, out);
  case OP_W_ROTR:
    return nat_bin(l, b, v, IR_OP_W_ROTR, out);
  case OP_W_NOT:
    return word_not(l, b, v, out);
  case OP_W_LT:
    return word_cmp(l, b, v, IR_OP_LT, out);
  case OP_W_EQ:
    return word_cmp(l, b, v, IR_OP_EQ, out);
  case OP_FE_MUL:
    return builtin_spec(l, b, v, OP_FE_MUL, out);
  case OP_FE_ADD:
    return builtin_spec(l, b, v, OP_FE_ADD, out);
  case OP_FE_SUB:
    return builtin_spec(l, b, v, OP_FE_SUB, out);
  case OP_PT_MUL:
    return builtin_spec(l, b, v, OP_PT_MUL, out);
  case OP_PAIR_CHECK:
    return builtin_spec(l, b, v, OP_PAIR_CHECK, out);
  case OP_DEF_APP:
    return sealed_spec(l, b, v, out);
  case OP_NONZERO_OF:
    return nonzero_of(l, b, v, out);
  case OP_NONZERO_VALUE:
    return lower(l, b, v->args[0], out);
  case OP_WIDE_MUL:
    return wide_mul(l, b, v, out);
  case OP_WIDE_OF:
    return wide_of(l, b, v, out);
  case OP_WIDE_ADD:
    return wide_add(l, b, v, out);
  case OP_WIDE_EQ:
    return wide_test(l, b, v, 0, out);
  case OP_WIDE_LE:
    return wide_test(l, b, v, 1, out);
  case OP_WIDE_NARROW:
    return wide_narrow(l, b, v, out);
  case OP_NONZERO:
  case OP_WIDE:
    return internal(l, "a stuck canonical value");
  case OP_FM_LEN:
    return refuse(l, "len (the op count of a FreeMon trace at run time)");
  case OP_ELIM:
    /* S9a (D3): an elim at a family goes to family_elim. The elim at Sum
       (OI-23) stays in sum_elim. */
    return v->field != 0u ? family_elim(l, b, v, out) : sum_elim(l, b, v, out);
  case OP_KMAP:
  case OP_KMAP_OF:
  case OP_KMAP_GET:
  case OP_KMAP_SET:
  case OP_FIN:
  case OP_FIN_ADD:
  case OP_FIN_NEG:
  case OP_FIN_CASE:
  case OP_GLUE:
  case OP_GLUE_ELEM:
  case OP_UNGLUE:
    return refuse(l, "an elim, KMap, Fin or Glue operation");
  }
  return internal(l, "an unknown operation");
}

/* (elim P C1 C2 X) A1 .. Am with a run-time X (S10a u2, OPEN-1 (a)): the
   motive gives a function type, thus each arm gets the extra arguments, as
   elim P' (fun x => C1 x A1 .. Am) (fun y => C2 y A1 .. Am) X. The heads: an
   elim at Sum, either and option (a SWITCH as in lower_stuck, with the
   arguments applied in each arm) and an elim at Unit (C applied to the
   arguments, no SWITCH). Each other head is a function value at run time. */
/* S10b u3 (A3, A4): F = one arm of the either under the family elim H. F must
   be a constructor of the family of H with one recursive field (*REST, the
   same value in the two arms, not U) and closed other fields. Then the case
   of H for F, applied to the fields, IH and ACC[0 .. M - 1], must be IH
   applied to M values: XS[0 .. M - 1] gets them. Else 0. */
static int fold_arm(Low *l, const Value *h, const Value *f, const Value *u, const Value *ih, const Value *const *acc,
                    uint32_t m, const Value **xs, const Value **rest) {
  const FamilyInfo *fam = &l->m->families[h->field - 1u];
  const CtorInfo *c;
  const Value *y;
  uint32_t nodes;
  uint32_t r = NO_REC;
  uint32_t n = 0;
  uint32_t k;
  if (f == NULL || !val_is(f, OP_CTOR) || f->inst >= l->m->ctor_count || l->m->ctors[f->inst].family != h->field - 1u)
    return 0;
  c = &l->m->ctors[f->inst];
  if (c->interval_count != 0u || f->argc != fam->param_count + c->field_count)
    return 0;
  for (k = 0; k < c->field_count; k++) {
    nodes = 0;
    if (c->fields[k].recursive) {
      r = k;
      n++;
    } else if (!val_closed(f->args[fam->param_count + k], &nodes))
      return 0;
  }
  if (n != 1u)
    return 0;
  y = f->args[fam->param_count + r];
  if ((y->kind == VAL_VAR && y->nat == u->nat) || (*rest != NULL && *rest != y))
    return 0;
  *rest = y;
  y = h->args[1u + (f->inst - fam->first_ctor)];
  for (k = 0; k < c->field_count && y != NULL; k++) {
    y = apply_value(l->m, y, f->args[fam->param_count + k]);
    y = k == r && y != NULL ? apply_value(l->m, y, ih) : y;
  }
  for (k = 0; k < m && y != NULL; k++)
    y = apply_value(l->m, y, acc[k]);
  for (k = m; k > 0u && y != NULL && y->kind == VAL_APP; k--, y = y->dom)
    xs[k - 1u] = y->arg;
  return k == 0u && y != NULL && y->kind == VAL_VAR && y->nat == ih->nat;
}

/* S10b u3 (A, Q-S10b-5 (a)): the family elim H on a stuck either, applied to
   MORE[0 .. M - 1]. When the two arms give constructors with one shared
   recursive field T and each case calls `ih` on M new values X, then the
   value is elim P cs T (if C then X_G else X_F). Each step puts the X values
   in new slots under one IF (the IF of the either) and continues with T. A C
   loop: the C depth does not grow for each step. When T is not an either,
   the elim at T reduces and the lowering continues on that value. Other
   shapes keep the refusal of today (closure()). */
static int shared_fold(Low *l, Buf *b, const Value *h, const Value *const *more, uint32_t m, Operand *out) {
  const Value **acc = arena_alloc(l->m->arena, ((size_t)m + 1u) * sizeof *acc);
  const Value **xs = arena_alloc(l->m->arena, (2u * (size_t)m + 1u) * sizeof *xs);
  Slot *s = arena_alloc(l->m->arena, ((size_t)m + 1u) * sizeof *s);
  const Value *e = h->args[h->argc - 1u];
  const Value *u;
  const Value *ih;
  const Value *rest;
  const Value *r;
  Operand x;
  Buf arms[2];
  uint32_t i;
  uint32_t j;
  uint32_t w;
  uint32_t hit;
  int ok;
  if (acc == NULL || xs == NULL || s == NULL)
    return oom(l);
  u = fresh(l, operand(ex_const(l, 0)));
  ih = fresh(l, operand(ex_const(l, 0)));
  if (!got(l, u) || !got(l, ih))
    return 0;
  for (i = 0; i < m; i++)
    acc[i] = more[i];
  while (e->kind == VAL_STUCK && e->op == OP_EITHER) {
    rest = NULL;
    for (j = 0; j < 2u; j++)
      if (!fold_arm(l, h, apply_value(l->m, e->args[j], u), u, ih, acc, m, xs + (size_t)j * m, &rest))
        return closure(l);
    if (l->watch_count == LOW_WATCH_MAX)
      return closure(l);
    if (!lower(l, b, e->args[2], &x))
      return 0;
    for (i = 0; i < m; i++)
      s[i] = slot_new(l);
    for (j = 0; j < 2u; j++) {
      arms[j] = buf_under(b);
      w = l->watch_count;
      l->watch[w] = (uint32_t)ih->nat;
      l->watch_hit &= ~((uint32_t)1 << w);
      l->watch_count++;
      for (ok = 1, i = 0; i < m && ok; i++)
        ok = lower_into(l, &arms[j], xs[(size_t)j * m + i], s[i]);
      l->watch_count--;
      hit = (l->watch_hit >> w) & 1u;
      if (!ok)
        return 0;
      if (hit != 0u)
        return closure(l);
    }
    if (!two_arms(l, b, x, &arms[0], &arms[1]))
      return 0;
    for (i = 0; i < m; i++) {
      acc[i] = fresh(l, slot_get(l, s[i]));
      if (!got(l, acc[i]))
        return 0;
    }
    e = rest;
  }
  if (e->kind == VAL_VAR || e->kind == VAL_APP || e->kind == VAL_STUCK || e->kind == VAL_PAPP)
    return closure(l);
  r = val_elim_at(l->m, h, e);
  for (i = 0; i < m && r != NULL; i++)
    r = apply_value(l->m, r, acc[i]);
  return got(l, r) && lower(l, b, r, out);
}

static int def_more(Low *l, Buf *b, const Value *h, const Value *const *more, uint32_t m, Operand *out);

static int lower_app(Low *l, Buf *b, const Value *v, Operand *out) {
  static const uint32_t OPTION_FIELDS[2] = {0u, 1u};
  const Value **more;
  const Value *h = v;
  const Value *c;
  uint32_t m = 0;
  uint32_t i;
  for (; h->kind == VAL_APP; h = h->dom)
    m++;
  if (h->kind != VAL_STUCK)
    return closure(l);
  more = arena_alloc(l->m->arena, ((size_t)m + 1u) * sizeof *more);
  if (more == NULL)
    return oom(l);
  for (i = m, h = v; i > 0u; i--, h = h->dom)
    more[i - 1u] = h->arg;
  if (h->op == OP_ELIM && h->field == 0u && h->inst == 2u)
    return cases_more(l, b, h->args[3], h->args + 1, SUM_FIELDS, 2, more, m, out);
  if (h->op == OP_EITHER)
    return cases_more(l, b, h->args[2], h->args, SUM_FIELDS, 2, more, m, out);
  if (h->op == OP_OPTION_ELIM)
    return cases_more(l, b, h->args[2], h->args, OPTION_FIELDS, 2, more, m, out);
  if (h->op == OP_ELIM && h->field != 0u)
    return shared_fold(l, b, h, more, m, out);
  /* S10b2 (ruling Q-S10b2-11 (a)): a sealed def on an open argument,
     applied to MORE (a loop def and its acc). */
  if (h->op == OP_DEF_APP)
    return def_more(l, b, h, more, m, out);
  if (h->op != OP_ELIM || h->field != 0u || h->inst != 1u)
    return closure(l);
  for (c = h->args[1], i = 0; i < m && c != NULL; i++)
    c = apply_value(l->m, c, more[i]);
  return lower(l, b, c, out);
}

static int lower_value(Low *l, Buf *b, const Value *v, Operand *out) {
  switch (v->kind) {
  case VAL_NAT:
  case VAL_WORD:
    return give(l, out, v->nat);
  case VAL_UNIV:
  case VAL_PI:
  case VAL_SIGMA:
  case VAL_PLAM:
  case VAL_PATHP:
  case VAL_IVAL:
    return give(l, out, 0);
  case VAL_PAPP:
    return internal(l, "a stuck cubical operation");
  case VAL_LAM:
    return closure(l);
  case VAL_APP:
    return lower_app(l, b, v, out);
  case VAL_VAR:
    if (v->nat >= l->level_count)
      return internal(l, "a variable without an operand");
    watch_read(l, v->nat);
    *out = l->levels[v->nat];
    return 1;
  case VAL_OP:
    return lower_canon(l, b, v, out);
  case VAL_STUCK:
    return lower_stuck(l, b, v, out);
  }
  return internal(l, "an unknown value");
}

static int lower(Low *l, Buf *b, const Value *v, Operand *out) {
  int ok;
  if (v == NULL)
    return got(l, v);
  if (memo_kind(l, v) && memo_find(b, v, out))
    return 1;
  if (l->m->depth >= EVAL_DEPTH_LIMIT)
    return diag_fail(l->m->diag, "EVAL_DEPTH", l->m->def, "the lowering nests deeper than %u levels", EVAL_DEPTH_LIMIT);
  l->m->depth++;
  ok = lower_value(l, b, v, out);
  l->m->depth--;
  return ok && (!memo_kind(l, v) || memo_put(l, b, v, *out));
}

/* The heap bound (S3): the ALLOC words on the longest path of a block.
   An IF or a SWITCH takes its largest branch. A REPEAT or a WHILE with a
   constant count takes the count times its body. The bound stops at
   IR_HEAP_WORDS_MAX + 1. 0 (no static bound) when an ALLOC is under a
   REPEAT or a WHILE with a run-time count.
   S10b ruling 11a: each stmt and each block gives a pair (KEPT, PEAK). KEPT
   is the words that stay in use after it. PEAK is the most words in use
   while it runs. After the call of a flag helper, the caller sets the heap
   pointer back: the call gives kept 0 and peak the bound of the helper. A
   block gives kept = the sum of the kept words of its stmts, and peak = the
   largest (kept words before stmt I + peak of stmt I). A REPEAT or a WHILE
   of N on a body with the pair (K, P) gives kept N*K and peak (N-1)*K + P.
   A run-time count is permitted only when P is 0. With no flag call, kept =
   peak at each stmt, thus the bound is the same as before 11a. The bound of
   a function is the peak of its body. */
static uint64_t heap_add(uint64_t a, uint64_t b) {
  return a + b > IR_HEAP_WORDS_MAX ? IR_HEAP_WORDS_MAX + 1u : a + b;
}

static uint64_t heap_times(uint64_t count, uint64_t words) {
  return words != 0 && count > IR_HEAP_WORDS_MAX / words ? IR_HEAP_WORDS_MAX + 1u : count * words;
}

static int heap_seq(const IrBlock *b, uint64_t *kept, uint64_t *peak);

static int heap_stmt(const IrStmt *s, uint64_t *kept, uint64_t *peak) {
  uint64_t kx = 0;
  uint64_t px = 0;
  uint64_t ky = 0;
  uint64_t py = 0;
  uint64_t n = 0;
  size_t k;
  int ok = 1;
  *kept = 0;
  *peak = 0;
  switch (s->kind) {
    case IR_STMT_SET:
    case IR_STMT_STORE:
    case IR_STMT_RETURN:
    case IR_STMT_PUT: /* S10b2 (u2): a word of a block that is there before */
      return 1;
    case IR_STMT_ALLOC:
      *kept = heap_add(0, s->field_count);
      *peak = *kept;
      return 1;
    case IR_STMT_CALL: /* S10b: the helper allocates from the heap of its caller */
      *peak = heap_add(0, s->callee_heap);
      *kept = s->callee_flag != 0u ? 0u : *peak;
      return 1;
    case IR_STMT_IF:
      ok = heap_seq(&s->body, &kx, &px) && heap_seq(&s->otherwise, &ky, &py);
      *kept = kx > ky ? kx : ky;
      *peak = px > py ? px : py;
      return ok;
    case IR_STMT_SWITCH:
      for (k = 0; k < s->arm_count && ok; k++) {
        ok = heap_seq(&s->arms[k], &ky, &py);
        kx = ky > kx ? ky : kx;
        px = py > px ? py : px;
      }
      *kept = kx;
      *peak = px;
      return ok;
    case IR_STMT_REPEAT:
    case IR_STMT_WHILE:
      ok = heap_seq(&s->body, &kx, &px) && (px == 0 || s->expr->kind == IR_EXPR_CONST);
      n = s->expr->kind == IR_EXPR_CONST ? s->expr->value : 0;
      *kept = heap_times(n, kx);
      *peak = n == 0 ? 0 : heap_add(heap_times(n - 1u, kx), px);
      return ok;
  }
  return 0;
}

static int heap_seq(const IrBlock *b, uint64_t *kept, uint64_t *peak) {
  uint64_t k = 0;
  uint64_t p = 0;
  uint64_t at = 0;
  size_t i;
  int ok = 1;
  *kept = 0;
  *peak = 0;
  for (i = 0; i < b->count && ok; i++) {
    ok = heap_stmt(b->items[i], &k, &p);
    at = heap_add(*kept, p);
    *peak = at > *peak ? at : *peak;
    *kept = heap_add(*kept, k);
  }
  return ok;
}

/* The heap bound of a function body: the peak of the block. */
static int heap_block(const IrBlock *b, uint64_t *out) {
  uint64_t kept = 0;
  return heap_seq(b, &kept, out);
}

typedef char entry_out_words_fit[ENTRY_OUT_WORDS_MAX <= IR_OUT_WORDS_MAX ? 1 : -1];

/* S9a (D5): out word WORD := E. */
static int out_store(Low *l, Buf *b, uint32_t word, const IrExpr *e) {
  IrStmt *s = stmt_expr(l, IR_STMT_STORE, e);
  if (s != NULL)
    s->local = word;
  return emit(l, b, s);
}

/* S10b2 (u2): word WORD of the block at AT := E (IR_STMT_PUT). The block is
   there before (the slot of a loop acc). */
static int put_word(Low *l, Buf *b, const IrExpr *at, uint32_t word, const IrExpr *e) {
  const IrExpr **fields = arena_alloc(l->m->arena, sizeof *fields);
  IrStmt *s = at == NULL ? NULL : stmt_expr(l, IR_STMT_PUT, e);
  if (fields == NULL)
    return oom(l);
  if (s != NULL) {
    fields[0] = at;
    s->local = word;
    s->fields = fields;
    s->field_count = 1u;
  }
  return emit(l, b, s);
}

/* S10b2 (u2): word W of the host form := E. AT NULL = the out word W
   (out_store). Else the word W of the slot block at AT (put_word). */
static int word_put(Low *l, Buf *b, const IrExpr *at, uint32_t w, const IrExpr *e) {
  return at == NULL ? out_store(l, b, w, e) : put_word(l, b, at, w, e);
}

/* S9a (D5), S10a (u2): the host form. The result node at R goes to the
   out words: host_node puts the tag word and a SWITCH on the tag, and the
   arm of each constructor puts its fields (host_fields) and 0 in each other
   word. A field of a nested family puts its words in the same form
   (host_slot). Then the entry returns the status 0. S10b2 (u2): with AT not
   NULL, the words go to the slot block at AT (word_put), and the count of
   the words of a nested field comes from acc_nest_words. */
static int host_fields(Low *l, Buf *b, const IrExpr *at, const CtorInfo *c, const Value *const *args,
                       const IrExpr *base, uint32_t depth, uint32_t w, uint32_t end);

/* S10a (u2): the out words W to END of the node at BASE of the family
   FAMILY. A family with one constructor below the depth 0 has no tag
   word. */
static int host_node(Low *l, Buf *b, const IrExpr *at, uint32_t family, const Value *const *args,
                     const IrExpr *base, uint32_t depth, uint32_t w, uint32_t end) {
  const FamilyInfo *fam = &l->m->families[family];
  IrBlock *arms;
  Buf arm;
  uint32_t i;
  if (fam->ctor_count == 1u && depth != 0u)
    return host_fields(l, b, at, &l->m->ctors[fam->first_ctor], args, base, depth, w, end);
  arms = arena_alloc(l->m->arena, ((size_t)fam->ctor_count + 1u) * sizeof *arms);
  if (arms == NULL)
    return oom(l);
  for (i = 0; i < fam->ctor_count; i++) {
    arm = buf_under(b);
    if (!word_put(l, &arm, at, w, ex_const(l, i)) ||
        !host_fields(l, &arm, at, &l->m->ctors[fam->first_ctor + i], args, base, depth, w + 1u, end))
      return 0;
    arms[i] = block_of(&arm);
  }
  return st_switch(l, b, ex_load(l, base, 0), arms, fam->ctor_count);
}

/* S10a (u2): the field K of the node at BASE is the node word 1 + K. A
   base field is a block of one Nat: its out word is that Nat. */
static int host_fields(Low *l, Buf *b, const IrExpr *at, const CtorInfo *c, const Value *const *args,
                       const IrExpr *base, uint32_t depth, uint32_t w, uint32_t end) {
  const IrExpr *x;
  uint32_t nest = 0;
  uint32_t n;
  uint32_t k;
  int ok = 1;
  for (k = 0; ok && k < c->field_count; k++) {
    x = ex_load(l, base, k + 1u);
    switch (host_slot(l->m, c, k, args, &nest)) {
    case HOST_WORD:
      ok = word_put(l, b, at, w, x);
      w += 1u;
      break;
    case HOST_BOX:
      ok = x != NULL && word_put(l, b, at, w, ex_load(l, x, 1));
      w += 1u;
      break;
    case HOST_NEST:
      n = at == NULL ? host_nest_words(l->m, nest, depth + 1u) : acc_nest_words(l->m, nest, depth + 1u);
      x = x != NULL ? atom(l, b, x) : NULL;
      ok = n != 0u && x != NULL && host_node(l, b, at, nest, NULL, x, depth + 1u, w, w + n);
      w += n;
      break;
    case HOST_NONE:
      ok = 0;
      break;
    }
  }
  for (; ok && w < end; w++)
    ok = word_put(l, b, at, w, ex_const(l, 0));
  return ok;
}

static int host_result(Low *l, Buf *b, const Entry *e, Operand r) {
  const IrExpr *base = atom(l, b, r.w);
  if (base == NULL || e->result_type == NULL)
    return 0;
  return host_node(l, b, NULL, e->result_family, e->result_type->args, base, 0u, 0u, e->out_words) &&
         emit(l, b, stmt_expr(l, IR_STMT_RETURN, ex_const(l, 0)));
}

/* S10b2 (u2, ruling Q-S10b2-10 (a)): the copy-in of a loop acc, the reverse
   of host_node with AT. OUT := the block of the constructor CTOR with the
   tag TAG, from the slot words at W and after. The slot words come only
   from guest values (word_put), thus a Word field has no mask. */
static int acc_node(Low *l, Buf *b, const IrExpr *at, uint32_t family, uint32_t depth, uint32_t w, Operand *out);

static int acc_fields(Low *l, Buf *b, const IrExpr *at, uint32_t ctor, uint32_t tag, uint32_t depth, uint32_t w,
                      Operand *out) {
  const CtorInfo *c = &l->m->ctors[ctor];
  Operand *ops = arena_alloc(l->m->arena, ((size_t)c->field_count + 1u) * sizeof *ops);
  Operand box;
  uint32_t nest = 0;
  uint32_t n;
  uint32_t k;
  int ok = 1;
  if (ops == NULL)
    return oom(l);
  for (k = 0; ok && k < c->field_count; k++) {
    switch (host_slot(l->m, c, k, NULL, &nest)) {
    case HOST_WORD:
      ops[k] = operand(ex_load(l, at, w));
      ok = ops[k].w != NULL;
      w += 1u;
      break;
    case HOST_BOX:
      box = operand(ex_load(l, at, w));
      ok = box.w != NULL && block_ops(l, b, 0, &box, 1, &ops[k]);
      w += 1u;
      break;
    case HOST_NEST:
      n = acc_nest_words(l->m, nest, depth + 1u);
      ok = n != 0u && acc_node(l, b, at, nest, depth + 1u, w, &ops[k]);
      w += n;
      break;
    case HOST_NONE:
      ok = 0;
      break;
    }
  }
  return ok && block_ops(l, b, tag, ops, c->field_count, out);
}

/* S10b2 (u2): OUT := the value of the family FAMILY from the slot words at W
   and after (the form of host_node). One constructor: no SWITCH, and at the
   depth 0 the fields start after the tag word. Two or more constructors: a
   SWITCH on the tag word, and each arm stores its block in one slot. */
static int acc_node(Low *l, Buf *b, const IrExpr *at, uint32_t family, uint32_t depth, uint32_t w, Operand *out) {
  const FamilyInfo *fam = &l->m->families[family];
  IrBlock *arms;
  Buf arm;
  Slot dst;
  Operand o;
  uint32_t i;
  if (fam->ctor_count == 1u)
    return acc_fields(l, b, at, fam->first_ctor, 0u, depth, depth == 0u ? w + 1u : w, out);
  arms = arena_alloc(l->m->arena, ((size_t)fam->ctor_count + 1u) * sizeof *arms);
  if (arms == NULL)
    return oom(l);
  dst = slot_new(l);
  for (i = 0; i < fam->ctor_count; i++) {
    arm = buf_under(b);
    if (!acc_fields(l, &arm, at, fam->first_ctor + i, i, depth, w + 1u, &o) || !store(l, &arm, dst, o))
      return 0;
    arms[i] = block_of(&arm);
  }
  *out = slot_get(l, dst);
  return st_switch(l, b, ex_load(l, at, w), arms, fam->ctor_count);
}

/* The entry INDEX, applied to a variable for each parameter. */
/* S9a (D37), S10b (u4b, ruling 9a): the bytes of list I of the entry E: the
   count word, then B elements of k words (B = family_bound, k =
   list_elem_words of its family). For k 1 and B 1024 this is 8200 bytes. */
static uint64_t list_bytes(const Machine *m, const Entry *e, uint32_t i) {
  uint32_t family = e->param_list[e->param_count - e->list_count + i] - 1u;
  return (uint64_t)8 * (1u + (uint64_t)family_bound(m, family) * list_elem_words(m, family));
}

/* S9a (D37), S10b (u4b, ruling 9a): the byte of list J in the host region:
   the lists come after the out words, in parameter order. */
static uint64_t list_at(const Machine *m, const Entry *e, uint32_t j) {
  uint64_t at = IR_HOST_HEAP_BASE;
  uint32_t i;
  for (i = 0; i < j; i++)
    at += list_bytes(m, e, i);
  return at;
}

/* S10b2 (u2): the open mask of the sealed loop def app V, with no bit for
   the list (the last argument). */
static uint32_t loop_mask(const Value *v) {
  uint32_t mask = 0u;
  uint32_t nodes;
  uint32_t i;
  for (i = 0u; i + 1u < v->argc; i++) {
    nodes = 0u;
    mask |= val_closed(v->args[i], &nodes) != 0 ? 0u : 1u << i;
  }
  return mask;
}

/* S10b2 (u2, ruling Q-S10b2-10 (a)): the body of the loop step helper. S is
   the Low of the helper, and its first locals are the parameters. F is the
   sealed loop def of V. The body applies F to the closed arguments of V, to
   one parameter for each open argument (MASK) and to a new variable E for
   the list (the last argument). The case of the elim on E for the
   constructor CTOR gets the other fields of CTOR (the next parameters), a
   new REST for the recursive field, a new IH and the acc. The copy-in
   (acc_node) makes the acc from the slot block at the last parameter, with
   WORDS words of the family FAMILY. The case must give `ih X`, and X must
   not use E, REST or IH. The body puts the words of X in the slot block
   (host_node) and returns 0. */
static int step_body(Low *s, Buf *body, const Value *f, const Value *v, uint32_t arity, uint32_t mask,
                     uint32_t ctor, uint32_t family, uint32_t words) {
  Machine *m = s->m;
  const CtorInfo *c = &m->ctors[ctor];
  const FamilyInfo *fam = &m->families[c->family];
  const Value *e = fresh(s, operand(ex_const(s, 0u)));
  const Value *rest = fresh(s, operand(ex_const(s, 0u)));
  const Value *ih = fresh(s, operand(ex_const(s, 0u)));
  const Value *x;
  const Value *y;
  Operand a;
  Operand r;
  uint32_t n = 0u;
  uint32_t i;
  uint32_t w = s->watch_count;
  uint32_t hit;
  int ok;
  if (!got(s, e) || !got(s, rest) || !got(s, ih))
    return 0;
  for (i = 0u; i + 1u < arity && f != NULL; i++) {
    x = open_at(mask, i) != 0u ? fresh(s, operand(ex_local(s, n++))) : v->args[i];
    f = x == NULL ? NULL : apply_value(m, f, x);
  }
  f = f == NULL ? NULL : apply_value(m, f, e);
  f = f != NULL && f->kind == VAL_STUCK && f->op == OP_DEF_APP ? seal_unfold(m, f) : f;
  if (!got(s, f))
    return 0;
  y = f->kind == VAL_STUCK && f->op == OP_ELIM && f->argc >= 2u ? f->args[f->argc - 1u] : NULL;
  if (y == NULL || y->kind != VAL_VAR || y->nat != e->nat || f->field != c->family + 1u ||
      1u + (ctor - fam->first_ctor) >= f->argc - 1u)
    return closure(s);
  x = f->args[1u + (ctor - fam->first_ctor)];
  for (i = 0u; i < c->field_count && x != NULL; i++) {
    x = apply_value(m, x, c->fields[i].recursive ? rest : fresh(s, operand(ex_local(s, n++))));
    x = c->fields[i].recursive && x != NULL ? apply_value(m, x, ih) : x;
  }
  if (!got(s, x) || !acc_node(s, body, ex_local(s, n), family, 0u, 0u, &a))
    return 0;
  x = apply_value(m, x, fresh(s, a));
  if (!got(s, x))
    return 0;
  if (x->kind != VAL_APP || x->dom->kind != VAL_VAR || x->dom->nat != ih->nat || w + 3u > LOW_WATCH_MAX)
    return closure(s);
  s->watch[w] = (uint32_t)e->nat;
  s->watch[w + 1u] = (uint32_t)rest->nat;
  s->watch[w + 2u] = (uint32_t)ih->nat;
  s->watch_hit &= ~((uint32_t)7 << w);
  s->watch_count = w + 3u;
  ok = lower(s, body, x->arg, &r);
  s->watch_count = w;
  hit = (s->watch_hit >> w) & 7u;
  if (!ok)
    return 0;
  if (hit != 0u)
    return closure(s);
  r.w = atom(s, body, r.w);
  return r.w != NULL && host_node(s, body, ex_local(s, n), family, NULL, r.w, 0u, 0u, words) &&
         emit(s, body, stmt_expr(s, IR_STMT_RETURN, ex_const(s, 0u)));
}

/* S10b2 (u2, ruling Q-S10b2-10 (a)): lowers the loop step helper K one
   time (the form of helper_build). The parameters are the open arguments of
   V (no list), the non-recursive fields of CTOR, and the address of the slot
   block. The flag of the key is HELPER_SLOT: the result is 0, and no heap
   address goes out of the helper. */
static int step_build(Low *l, uint32_t k, const char *name, const Value *f, const Value *v, uint32_t arity,
                      uint32_t ctor, uint32_t family, uint32_t words) {
  Helpers *h = l->helpers;
  HelperKey *key = &h->keys[k];
  IrFunc *fn = &h->fns[k];
  Machine *m = l->m;
  const CtorInfo *c = &m->ctors[ctor];
  Low s;
  Buf body = buf_under(NULL);
  IrScalar *params;
  unsigned depth = m->depth;
  const char *def = m->def;
  uint32_t count = 1u;
  uint32_t i;
  int ok;
  for (i = 0u; i + 1u < arity; i++)
    count += open_at(key->mask, i);
  for (i = 0u; i < c->field_count; i++)
    count += c->fields[i].recursive ? 0u : 1u;
  params = arena_alloc(m->arena, (size_t)count * sizeof *params);
  if (params == NULL)
    return oom(l);
  for (i = 0u; i < count; i++)
    params[i] = IR_SCALAR_NAT;
  memset(&s, 0, sizeof s);
  s.m = m;
  s.helpers = h;
  s.local_count = count;
  m->depth = 0u;
  m->def = name;
  ok = step_body(&s, &body, f, v, arity, key->mask, ctor, family, words);
  m->depth = depth;
  m->def = def;
  if (!ok)
    return 0;
  fn->name = name;
  fn->params = params;
  fn->param_count = count;
  fn->result = IR_SCALAR_NAT;
  fn->local_count = s.local_count;
  fn->body = block_of(&body);
  fn->heap_words = 0;
  fn->out_words = 0u;
  fn->heap_base = 0u;
  key->building = 0u;
  if (!heap_block(&fn->body, &fn->heap_words) || fn->heap_words > IR_HEAP_WORDS_MAX)
    return diag_fail(m->diag, "REFUSE_LOWER", name, "heap use has no static bound");
  return 1;
}

/* S10b2 (u2, ruling Q-S10b2-10 (a)): a CALL of the loop step helper for the
   constructor CTOR of the sealed loop def app V (the list is the last
   argument of V). OPS has the words of the open arguments of V (lowered one
   time before the loop, loop_mask order), FIELDS the words of the other
   fields of CTOR, AT the address of the slot block. The key is a copy of V
   with no list, thus all lists share one helper for each constructor. */
static int step_call(Low *l, Buf *b, const Value *v, uint32_t ctor, uint32_t family, uint32_t words,
                     const IrExpr *const *ops, uint32_t nops, const IrExpr *const *fields, uint32_t nfields,
                     const IrExpr *at) {
  Helpers *h = l->helpers;
  Value *u = arena_alloc(l->m->arena, sizeof *u);
  const Value **args = arena_alloc(l->m->arena, ((size_t)v->argc + 1u) * sizeof *args);
  const IrExpr **ws = arena_alloc(l->m->arena, ((size_t)nops + nfields + 1u) * sizeof *ws);
  IrStmt *s = stmt_new(l, IR_STMT_CALL);
  uint32_t mask = loop_mask(v);
  uint32_t k;
  uint32_t i;
  if (u == NULL || args == NULL || ws == NULL || s == NULL)
    return oom(l);
  if (h == NULL)
    return internal(l, "a call with no helper table");
  if (v->argc == 0u || v->argc > HELPER_ARGS_MAX)
    return closure(l);
  *u = *v;
  for (i = 0u; i < v->argc; i++)
    args[i] = i + 1u < v->argc ? v->args[i] : NULL;
  u->args = args;
  k = helper_find(h, OP_ELIM, v->inst, ctor, u, v->argc, mask);
  if (k < HELPERS_MAX && h->keys[k].building != 0u)
    return refuse(l, "a helper that calls itself");
  if (k == HELPERS_MAX && h->count == HELPERS_MAX)
    return refuse(l, "more than 64 helpers in one module");
  k = k == HELPERS_MAX ? key_add(h, OP_ELIM, v->inst, ctor, u, v->argc, mask) : k;
  h->keys[k].flag = HELPER_SLOT;
  if (h->keys[k].building != 0u &&
      !step_build(l, k, l->m->defs[v->inst].name, def_value(l->m, v->inst), u, v->argc, ctor, family, words))
    return 0;
  for (i = 0u; i < nops; i++)
    ws[i] = ops[i];
  for (i = 0u; i < nfields; i++)
    ws[nops + i] = fields[i];
  ws[nops + nfields] = at;
  s->local = local_new(l);
  s->fields = ws;
  s->field_count = nops + nfields + 1u;
  s->callee = k;
  s->callee_heap = h->fns[k].heap_words;
  s->callee_flag = HELPER_SLOT;
  s->mark = local_new(l);
  return emit(l, b, s);
}

/* S10b2 (u2, stage D): the sealed loop defs (ruling Q-S10b2-11 (a)) and the
   name of the family of the acc of each. S10b2b (ruling Q-S10b2b-1 (a)):
   vkFold walks G16Pubs with VkAcc. */
static const char *const LOOP_DEFS[][2] = {
    {"f12PowFrom", "Fp12"}, {"millerBits", "MStep"}, {"g2MulBits", "G2P"}, {"pairLoop", "PairAcc"}, {"vkFold", "VkAcc"}};

/* S10b2 (u2, stage D): the family with the name NAME, or UINT32_MAX. */
static uint32_t family_named(const Machine *m, const char *name) {
  uint32_t found = UINT32_MAX;
  uint32_t i;
  for (i = 0u; i < m->family_count; i++)
    found = found == UINT32_MAX && m->families[i].name != NULL && strcmp(m->families[i].name, name) == 0 ? i
                                                                                                         : found;
  return found;
}

/* S10b2 (u2, stage D): the recursive field of the constructor C, or
   UINT32_MAX. */
static uint32_t ctor_rec(const CtorInfo *c) {
  uint32_t rec = UINT32_MAX;
  uint32_t k;
  for (k = 0u; k < c->field_count; k++)
    rec = c->fields[k].recursive ? k : rec;
  return rec;
}

/* S10b2 (u2, stage D): the count of the cons nodes of the closed list V of
   the family FAM, or UINT32_MAX when V does not end at a nil node. */
static uint32_t closed_count(const Machine *m, const FamilyInfo *fam, const Value *v) {
  uint32_t n;
  uint32_t rec;
  for (n = 0u; n < UINT32_MAX; n++) {
    if (v == NULL || !val_is(v, OP_CTOR) || v->inst - fam->first_ctor >= fam->ctor_count)
      return UINT32_MAX;
    rec = ctor_rec(&m->ctors[v->inst]);
    if (rec == UINT32_MAX)
      return n;
    v = fam->param_count + rec < v->argc ? v->args[fam->param_count + rec] : NULL;
  }
  return UINT32_MAX;
}

/* S10b2 (u2, stage D): the elim of the sealed loop def app H on the list
   variable E (the form of step_body), or NULL. */
static const Value *loop_elim(Low *l, const Value *h, const Value *e) {
  const Value *f = def_value(l->m, h->inst);
  const Value *y;
  uint32_t i;
  for (i = 0u; i + 1u < h->argc && f != NULL; i++)
    f = apply_value(l->m, f, h->args[i]);
  f = f == NULL ? NULL : apply_value(l->m, f, e);
  f = f != NULL && f->kind == VAL_STUCK && f->op == OP_DEF_APP ? seal_unfold(l->m, f) : f;
  if (f == NULL || f->kind != VAL_STUCK || f->op != OP_ELIM || f->field == 0u || f->field > l->m->family_count ||
      f->argc != l->m->families[f->field - 1u].ctor_count + 2u)
    return NULL;
  y = f->args[f->argc - 1u];
  return y->kind == VAL_VAR && y->nat == e->nat ? f : NULL;
}

/* S10b2 (u2, stage D): the WHILE of the loop on the list family LF. CUR is
   the local of the node, CONT the local of the condition, FUEL the run
   limit. The arm of a cons constructor calls its step helper with the open
   arguments OPS, the words of its other fields and the slot block AT, then
   moves CUR to the recursive field. The arm of the nil constructor sets
   CONT to 0. */
static int loop_walk(Low *l, Buf *b, const Value *h, uint32_t lf, uint32_t cur, uint32_t cont, uint64_t fuel,
                     const IrExpr *const *ops, uint32_t nops, uint32_t family, uint32_t words, const IrExpr *at) {
  const FamilyInfo *fam = &l->m->families[lf];
  IrBlock *arms = arena_alloc(l->m->arena, ((size_t)fam->ctor_count + 1u) * sizeof *arms);
  const IrExpr **fields;
  const CtorInfo *c;
  Buf body = buf_under(b);
  Buf arm;
  uint32_t rec;
  uint32_t n;
  uint32_t i;
  uint32_t k;
  int ok = 1;
  if (arms == NULL)
    return oom(l);
  for (i = 0u; ok && i < fam->ctor_count; i++) {
    c = &l->m->ctors[fam->first_ctor + i];
    rec = ctor_rec(c);
    fields = arena_alloc(l->m->arena, ((size_t)c->field_count + 1u) * sizeof *fields);
    arm = buf_under(&body);
    for (k = 0u, n = 0u; fields != NULL && k < c->field_count; k++) {
      fields[n] = ex_load(l, ex_local(l, cur), 1u + k);
      n += c->fields[k].recursive ? 0u : 1u;
    }
    ok = fields != NULL &&
         (rec == UINT32_MAX ? set(l, &arm, cont, ex_const(l, 0u))
                            : step_call(l, &arm, h, fam->first_ctor + i, family, words, ops, nops, fields, n, at) &&
                                  set(l, &arm, cur, ex_load(l, ex_local(l, cur), 1u + rec)));
    arms[i] = block_of(&arm);
  }
  return ok && st_switch(l, &body, ex_load(l, ex_local(l, cur), 0u), arms, fam->ctor_count) &&
         st_while(l, b, ex_const(l, fuel), cont, &body);
}

/* S10b2 (u2, stage D, ruling Q-S10b2-10 (a)): the loop form of the sealed
   loop def app H applied to the acc ACC of the family FAMILY (WORDS slot
   words). The open arguments of H are lowered one time. The slot block gets
   the init acc (host_node). The WHILE walks the list (the last argument of
   H: a closed list as constructor blocks, or a host list). Then the acc
   comes back from the slot (acc_node), and the nil case of the elim gets
   it. The nil case must not use the list. S10b2 (s13) and S10b2b (ruling
   Q-S10b2b-1 (a)): a list with a closed spine (the last node is the nil
   node) and run-time fields is also a closed list. */
static int loop_lower(Low *l, Buf *b, const Value *h, const Value *acc, uint32_t family, uint32_t words,
                      Operand *out) {
  Machine *m = l->m;
  const Value *list = h->args[h->argc - 1u];
  const Value *e = fresh(l, operand(ex_const(l, 0u)));
  const Value *f = got(l, e) ? loop_elim(l, h, e) : NULL;
  const FamilyInfo *fam = f != NULL ? &m->families[f->field - 1u] : NULL;
  const IrExpr **ops = arena_alloc(m->arena, ((size_t)h->argc + 1u) * sizeof *ops);
  Operand *zero = arena_alloc(m->arena, (size_t)words * sizeof *zero);
  const Value *x;
  const IrExpr *at = NULL;
  Buf stop = buf_under(b);
  Buf go = buf_under(b);
  Operand r;
  Operand s;
  uint32_t mask = loop_mask(h);
  uint32_t nil = UINT32_MAX;
  uint32_t nils = 0u;
  uint32_t nops = 0u;
  uint32_t nodes = 0u;
  uint32_t closed = val_closed(list, &nodes) != 0 ? 1u : 0u;
  uint32_t cur = local_new(l);
  uint32_t cont = local_new(l);
  uint32_t w = l->watch_count;
  uint32_t count;
  uint32_t i;
  uint64_t fuel;
  int ok = 1;
  if (ops == NULL || zero == NULL)
    return oom(l);
  if (fam == NULL || w + 1u > LOW_WATCH_MAX)
    return closure(l);
  for (i = 0u; i < fam->ctor_count; i++) {
    nil = ctor_rec(&m->ctors[fam->first_ctor + i]) == UINT32_MAX ? i : nil;
    nils += ctor_rec(&m->ctors[fam->first_ctor + i]) == UINT32_MAX ? 1u : 0u;
  }
  count = closed_count(m, fam, list);
  closed = closed != 0u || count != UINT32_MAX ? 1u : 0u;
  fuel = closed != 0u ? (uint64_t)count + 1u
                      : (l->host != 0u ? (uint64_t)family_bound(m, f->field - 1u) + 1u : 1u);
  if (nils != 1u || m->ctors[fam->first_ctor + nil].field_count != 0u || fuel < 2u || fuel > UINT32_MAX)
    return closure(l);
  for (i = 0u; ok && i + 1u < h->argc; i++) {
    ok = open_at(mask, i) == 0u || (lower(l, b, h->args[i], &r) && (ops[nops] = atom(l, b, r.w)) != NULL);
    nops += open_at(mask, i);
  }
  for (i = 0u; i + 1u < words; i++)
    zero[i] = operand(ex_const(l, 0u));
  ok = ok && lower(l, b, acc, &r) && (r.w = atom(l, b, r.w)) != NULL && block_ops(l, b, 0u, zero, words - 1u, &s) &&
       (at = atom(l, b, s.w)) != NULL && host_node(l, b, at, family, NULL, r.w, 0u, 0u, words) &&
       lower(l, b, list, &r) && set(l, b, cur, r.w) && set(l, b, cont, ex_const(l, 1u)) &&
       loop_walk(l, b, h, f->field - 1u, cur, cont, fuel, ops, nops, family, words, at) &&
       (closed != 0u || (emit(l, &stop, stmt_expr(l, IR_STMT_RETURN, ex_const(l, 1u))) &&
                         st_if(l, b, ex_local(l, cont), &stop, &go))) &&
       acc_node(l, b, at, family, 0u, 0u, &s);
  x = ok ? apply_value(m, f->args[1u + nil], fresh(l, s)) : NULL;
  if (!ok || !got(l, x))
    return 0;
  l->watch[w] = (uint32_t)e->nat;
  l->watch_hit &= ~((uint32_t)1 << w);
  l->watch_count = w + 1u;
  ok = lower(l, b, x, out);
  l->watch_count = w;
  if (!ok)
    return 0;
  return ((l->watch_hit >> w) & 1u) != 0u ? closure(l) : 1;
}

/* S10b2 (u2, stage D): the sealed def app H applied to MORE. A loop def of
   LOOP_DEFS with one more argument (the acc) and a slot form of its acc
   family gets the loop form. Else unfold the def (eval reduces the elim on
   closed bits, as before the seal), then apply MORE. */
static int def_more(Low *l, Buf *b, const Value *h, const Value *const *more, uint32_t m, Operand *out) {
  const char *name = l->m->defs[h->inst].name;
  const Value *c;
  uint32_t family = UINT32_MAX;
  uint32_t i;
  for (i = 0u; name != NULL && i < sizeof LOOP_DEFS / sizeof LOOP_DEFS[0]; i++)
    family = strcmp(name, LOOP_DEFS[i][0]) == 0 ? family_named(l->m, LOOP_DEFS[i][1]) : family;
  if (m == 1u && h->argc >= 2u && family != UINT32_MAX && acc_words(l->m, family) != 0u)
    return loop_lower(l, b, h, more[0], family, acc_words(l->m, family), out);
  for (c = seal_unfold(l->m, h), i = 0; i < m && c != NULL; i++)
    c = apply_value(l->m, c, more[i]);
  return got(l, c) && lower(l, b, c, out);
}

/* S9a (D39): a count above the bound BOUND in the local K gives the status
   1 with no out word (D29). LT is unsigned. */
static int list_over(Low *l, Buf *b, uint32_t k, uint32_t bound) {
  Buf stop = buf_under(b);
  Buf go = buf_under(b);
  return emit(l, &stop, stmt_expr(l, IR_STMT_RETURN, ex_const(l, 1))) &&
         st_if(l, b, ex_bin(l, IR_OP_LT, ex_const(l, bound), ex_local(l, k)), &stop, &go);
}

/* S10b (u4b): the place of the next word of a host list element: the list
   at the byte BASE, the element index in the local IDX, WIDTH words for
   each element, and the word W of the element. */
typedef struct {
  uint64_t base;
  uint32_t idx;
  uint32_t width;
  uint32_t w;
} ElemAt;

/* S10b (u4b): a load of the next word of the element at A. */
static const IrExpr *elem_word(Low *l, ElemAt *a) {
  const IrExpr *at = ex_bin(l, IR_OP_ADD, ex_const(l, a->base),
                            ex_bin(l, IR_OP_MUL, ex_local(l, a->idx), ex_const(l, (uint64_t)8 * a->width)));
  a->w += 1u;
  return ex_load(l, at, a->w);
}

static int list_node(Low *l, Buf *b, uint32_t family, ElemAt *a, Operand *out);

/* S10b (u4b, ruling 9a): the operand of the field K of the constructor C of
   a host list element (the reverse of host_fields). A Word field keeps the
   low 32 bits, as a Word parameter does (wasm.c flag_norm). A base field is
   a block of one Nat (S10a OPEN-2 (B)). A nested family is a block for each
   constructor, with no tag word in the element (list_node). */
static int list_field(Low *l, Buf *b, const CtorInfo *c, uint32_t k, ElemAt *a, Operand *out) {
  uint32_t nest = 0;
  const IrExpr *x;
  Operand box;
  switch (host_slot(l->m, c, k, NULL, &nest)) {
  case HOST_WORD:
    x = elem_word(l, a);
    *out = operand(c->fields[k].type->op == OP_WORD ? ex_bin(l, IR_OP_W_AND, x, ex_const(l, 0xffffffffu)) : x);
    return x != NULL;
  case HOST_BOX:
    box = operand(elem_word(l, a));
    return box.w != NULL && block_ops(l, b, 0, &box, 1, out);
  case HOST_NEST:
    return list_node(l, b, nest, a, out);
  case HOST_NONE:
    return 0;
  }
  return 0;
}

/* S10b (u4b): the block of the nested family FAMILY (one constructor,
   check.c list_node_words) from the element words at A. */
static int list_node(Low *l, Buf *b, uint32_t family, ElemAt *a, Operand *out) {
  const CtorInfo *c = &l->m->ctors[l->m->families[family].first_ctor];
  Operand ops[ENTRY_LIST_WORDS_MAX];
  uint32_t k;
  int ok = c->field_count <= ENTRY_LIST_WORDS_MAX;
  for (k = 0; ok && k < c->field_count; k++)
    ok = list_field(l, b, c, k, a, &ops[k]);
  return ok && block_ops(l, b, 0, ops, c->field_count, out);
}

/* S9a (D39), S10b (u4b): the cons blocks of the list of the family FAMILY at
   the byte BASE, with its count in the local K. A pass from element B - 1 to
   element 0 (B = family_bound) adds a block for each element below the
   count, so K then holds the block of element 0. The cons block has the
   fields of the element (list_field), then the tail. */
static int list_build(Low *l, Buf *b, uint32_t k, uint64_t base, uint32_t family) {
  const CtorInfo *cons = &l->m->ctors[l->m->families[family].first_ctor + 1u];
  uint32_t bound = family_bound(l->m, family);
  Buf body = buf_under(b);
  Buf yes = buf_under(b);
  Buf no = buf_under(b);
  uint32_t cur = local_new(l);
  uint32_t idx = local_new(l);
  Operand nil;
  Operand cell;
  Operand ops[ENTRY_LIST_WORDS_MAX + 1u];
  ElemAt a;
  uint32_t i;
  int ok = cons->field_count >= 2u && cons->field_count <= ENTRY_LIST_WORDS_MAX + 1u;
  a.base = base;
  a.idx = idx;
  a.width = list_elem_words(l->m, family);
  a.w = 0;
  if (!ok || !block_ops(l, b, 0, ops, 0, &nil) || !set(l, b, cur, nil.w) || !set(l, b, idx, ex_const(l, bound)))
    return 0;
  for (i = 0; ok && i + 1u < cons->field_count; i++)
    ok = list_field(l, &yes, cons, i, &a, &ops[i]);
  if (!ok)
    return 0;
  ops[cons->field_count - 1u] = operand(ex_local(l, cur));
  return block_ops(l, &yes, 1, ops, cons->field_count, &cell) && set(l, &yes, cur, cell.w) &&
         set(l, &body, idx, ex_bin(l, IR_OP_SUB, ex_local(l, idx), ex_const(l, 1))) &&
         st_if(l, &body, ex_bin(l, IR_OP_LT, ex_local(l, idx), ex_local(l, k)), &yes, &no) &&
         st_repeat(l, b, ex_const(l, bound), &body) && set(l, b, k, ex_local(l, cur));
}

/* S9a (D39): the prologue of an entry with a list parameter. The list
   parameters come last (D36). First each count, then the bound test of each
   count, then the blocks of each list. */
static int host_lists(Low *l, Buf *b, const Entry *e) {
  uint32_t first = e->param_count - e->list_count;
  uint32_t j;
  for (j = 0; j < e->list_count; j++)
    if (!set(l, b, first + j, ex_load(l, ex_const(l, list_at(l->m, e, j)), 0)))
      return 0;
  for (j = 0; j < e->list_count; j++)
    if (!list_over(l, b, first + j, family_bound(l->m, e->param_list[first + j] - 1u)))
      return 0;
  for (j = 0; j < e->list_count; j++)
    if (!list_build(l, b, first + j, list_at(l->m, e, j), e->param_list[first + j] - 1u))
      return 0;
  return 1;
}

static int lower_entry(Machine *m, uint32_t index, const Entry *e, IrFunc *fn, Helpers *h) {
  Low l;
  Buf body = buf_under(NULL);
  IrScalar *params = arena_alloc(m->arena, ((size_t)e->param_count + 1u) * sizeof *params);
  const Value *v;
  const Value *x;
  Operand r;
  Operand p;
  Operand boxed;
  uint32_t k;
  memset(&l, 0, sizeof l);
  l.m = m;
  l.helpers = h;
  l.watch_count = 0;
  l.watch_hit = 0;
  l.host = e->out_words != 0u ? 1u : 0u;
  l.local_count = e->param_count;
  m->def = m->defs[index].name;
  m->fuel = EVAL_FUEL_STEPS;
  if (params == NULL)
    return oom(&l);
  v = def_value(m, index);
  /* S9a (D39): the prologue of the host lists comes before the body. */
  if (e->list_count != 0u && !host_lists(&l, &body, e))
    return 0;
  for (k = 0; k < e->param_count && v != NULL; k++) {
    params[k] = e->param_flag[k] ? IR_SCALAR_FLAG
                : e->param_word[k] ? IR_SCALAR_WORD
                : e->param_amount[k] ? IR_SCALAR_AMOUNT
                : e->param_list[k] != 0u ? IR_SCALAR_LIST
                : IR_SCALAR_NAT;
    /* S10a (OPEN-2 (B)): a base parameter is one word on Wasm. The module
       holds it as a block of one Nat (tag 0). */
    p = operand(ex_local(&l, k));
    if (e->param_amount[k] != 0u && !block_ops(&l, &body, 0, &p, 1, &boxed))
      return 0;
    x = fresh(&l, e->param_amount[k] != 0u ? boxed : p);
    v = x == NULL ? NULL : apply_value(m, v, x);
  }
  if (!got(&l, v) || !lower(&l, &body, v, &r))
    return 0;
  if (e->out_words != 0u ? !host_result(&l, &body, e, r) : !emit(&l, &body, stmt_expr(&l, IR_STMT_RETURN, r.w)))
    return 0;
  fn->name = m->defs[index].name;
  fn->params = params;
  fn->param_count = e->param_count;
  fn->result = e->result_flag ? IR_SCALAR_FLAG : IR_SCALAR_NAT;
  fn->local_count = l.local_count;
  fn->body = block_of(&body);
  fn->heap_words = 0;
  fn->out_words = e->out_words;
  fn->heap_base = e->out_words != 0u ? list_at(m, e, e->list_count) : 0u;
  if (!heap_block(&fn->body, &fn->heap_words) || fn->heap_words > IR_HEAP_WORDS_MAX)
    return diag_fail(m->diag, "REFUSE_LOWER", m->def, "heap use has no static bound");
  return 1;
}

/* Q-S9-39: the host form exports the Wasm memory under the name memory
   (wasm.c 404). So a module with a host-form entry cannot also have an
   entry named memory: the two exports would have the same name. */
static int memory_clash(const IrProgram *prog) {
  size_t i;
  int host = 0;
  int named = 0;
  for (i = 0; i < prog->func_count; i++) {
    host = host || prog->funcs[i].out_words != 0u;
    named = named || strcmp(prog->funcs[i].name, "memory") == 0;
  }
  return host && named;
}

int lower_program(Machine *m, IrProgram *prog) {
  IrFunc *funcs = arena_alloc(m->arena, ((size_t)m->def_count + 1u) * sizeof *funcs);
  Helpers *h = arena_alloc(m->arena, sizeof *h);
  Entry e;
  size_t n = 0;
  uint32_t i;
  int entry;
  prog->funcs = funcs;
  prog->func_count = 0;
  prog->helpers = NULL;
  prog->helper_count = 0;
  if (funcs == NULL || h == NULL)
    return diag_fail(m->diag, "OOM", m->def, "out of memory");
  memset(h, 0, sizeof *h);
  for (i = 0; i < m->def_count; i++) {
    m->fuel = EVAL_FUEL_STEPS;
    entry = m->defs[i].origin == ORIGIN_PROGRAM ? entry_of(m, m->defs[i].type, &e) : 0;
    if (entry < 0)
      return diag_fail(m->diag, "ENTRY_PARAMS", m->defs[i].name, "the entry has more than %u parameters", ENTRY_PARAMS_MAX);
    entry = entry && !e.result_option;
    if (entry && !lower_entry(m, i, &e, &funcs[n], h))
      return 0;
    n += entry ? 1u : 0u;
  }
  prog->func_count = n;
  prog->helpers = h->fns;
  prog->helper_count = h->count;
  if (memory_clash(prog))
    return diag_fail(m->diag, "REFUSE_LOWER", "memory", "the name memory clashes with the memory export of the host form");
  return 1;
}
