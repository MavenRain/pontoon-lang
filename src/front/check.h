/* The type checker, the refusals R1-R4 and the eval command. SHARED by the
   tcc kits. */
#ifndef LANG_FRONT_CHECK_H
#define LANG_FRONT_CHECK_H

#include "front/core.h"

#define ENTRY_PARAMS_MAX 64u /* 16 before sealed-lang S2 (R23): slashUsr takes 19
                                words. 32 before S8b2: curveMadd takes 56 words. */

/* An entry: a program definition of type Nat, Flag, or a function of Nat and
   Flag arguments to a Nat or Flag result. S9a: a function of 1 or more
   arguments to a family result is a host-form entry, when the family has
   no parameter, no recursive field, one word for each field, and
   ENTRY_OUT_WORDS_MAX out words or less. */
#define ENTRY_OUT_WORDS_MAX 24u
/* S10b (u4b, ruling 9a): the largest count of words of one element of a
   host list. An element of Sigs is 40 words (Key 16, Sig 24). A list family
   with wider elements is no host list. */
#define ENTRY_LIST_WORDS_MAX 40u
/* S10b2 (u2, ruling Q-S10b2-9 (a)): the limits of the slot of a loop acc
   only (acc_words, acc_nest_words). The entry limits above do not change.
   The acc MStep is 145 words, with a Fe field at the depth 4. */
#define ACC_SLOT_WORDS_MAX 256u
#define ACC_NEST_DEPTH_MAX 6u
typedef struct {
  uint32_t param_count;
  int param_flag[ENTRY_PARAMS_MAX];
  int param_word[ENTRY_PARAMS_MAX]; /* S8b: the parameter is a Word */
  uint32_t param_amount[ENTRY_PARAMS_MAX]; /* S10a: the base family + 1 of a base parameter, else 0 */
  /* S9a (D36): the list family of the parameter plus 1 (0 = not a list).
     The list parameters come after the scalar parameters. */
  uint32_t param_list[ENTRY_PARAMS_MAX];
  uint32_t list_count;
  int result_flag;
  int result_option;
  /* S9a: out_words is the count of the out words of a host-form entry (0 =
     an old-form entry). result_family is its result family. */
  uint32_t out_words;
  uint32_t result_family;
  /* S10a (u2): the result type of a host-form entry (the family and its
     parameter values), else NULL. */
  const Value *result_type;
} Entry;

/* Checks the domain declarations, then the program, into M. Returns 1, or 0
   after a diagnostic. */
/* The check mode (orbit-lang S3). In guest mode a program declaration
   cannot use a kit item (REFUSE_KIT). Kit mode is the trusted test scope of
   the kit gate (`langc --kit`). */
typedef enum {
  CHECK_GUEST,
  CHECK_KIT
} CheckMode;

/* The progress counts of `langc check --json` (S9, Q-S9-3 (a)), and the
   line and col of the failing program decl (0 when there is none). */
typedef struct {
  int parsed;
  int typed;
  int laws_discharged;
  int laws_total;
  int fail_line;
  int fail_col;
} CheckProgress;

int check_program(Arena *arena, const DeclList *decls, Machine *m, Diag *diag, CheckMode mode);
/* check_program, then the progress counts of `langc check --json` (S9,
   Q-S9-3 (a)): parsed and typed count the program decls (a block counts
   each sort), laws_discharged the typed program defs with law_only, and
   laws_total adds the failing program decl when its kernel code is
   REFUSE_LAW. */
int check_program_progress(Arena *arena, const DeclList *decls, Machine *m, Diag *diag, CheckMode mode, CheckProgress *progress);
/* Returns 1 when TYPE is the type of an entry, 0 when it is not, or -1 when
   the parameter count is above ENTRY_PARAMS_MAX (ruling Q-S10b2-7 (a)). */
int entry_of(Machine *m, const Value *type, Entry *out);

/* S9a (D4): the bound of the list family FAMILY, or 0 (no bound). */
uint32_t family_bound(const Machine *m, uint32_t family);

/* S10b (u4b, ruling 9a): the count of words of one element of the host
   list FAMILY, or 0 (FAMILY is no host list). */
uint32_t list_elem_words(const Machine *m, uint32_t family);

/* S10a (u2): the slot of a field in the out words of a host-form result. */
typedef enum { HOST_NONE, HOST_WORD, HOST_BOX, HOST_NEST } HostSlot;

/* S10a (u2): the slot of the field K of the constructor C. ARGS are the
   parameter values of its family. HOST_NEST sets *NEST to the family of the
   field. */
HostSlot host_slot(const Machine *m, const CtorInfo *c, uint32_t k, const Value *const *args, uint32_t *nest);

/* S10a (u2): the count of the out words of a field of the family FAMILY at
   the depth DEPTH, or 0 (no out form). */
uint32_t host_nest_words(const Machine *m, uint32_t family, uint32_t depth);

/* S10b2 (u2, ruling Q-S10b2-9 (a)): the walk of host_nest_words with the
   slot limits: the words of a field of the family FAMILY at the depth DEPTH
   in the slot of a loop acc, or 0 (no slot form). */
uint32_t acc_nest_words(const Machine *m, uint32_t family, uint32_t depth);

/* S10b2 (u2, ruling Q-S10b2-9 (a)): the words of the slot of a loop acc of
   the family FAMILY (the host form: the tag word, then the words of the
   widest constructor), or 0 (no slot form). */
uint32_t acc_words(const Machine *m, uint32_t family);
/* Evaluates the definition NAME on ARGS and prints the result. Returns 0, 1
   after a diagnostic, or 2 after an EVAL_ARGS diagnostic. */
int eval_command(Machine *m, const char *name, char *const *args, int arg_count, FILE *out, FILE *err);

#endif
