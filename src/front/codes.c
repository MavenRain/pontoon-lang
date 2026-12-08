/* The fixed hint, docs/host/README.md section and mapped kernel code of
   each diagnostic code for `langc check --json` (S9, Q-S9-3 (a)) and
   `langc explain CODE` (S16a, Q-S16-4 (a)): the 27 section 7 refusal
   codes, the kernel codes that stay, and the LEX, PARSE, EVAL, T2/T3/T4,
   IO and USAGE codes. A code with no row has a null hint; the gate
   refuses a test row whose code has no hint. */
#include "front/json.h"

#include <string.h>

static const CodeRow HINTS[] = {
  {"BLOCK_ORDER", "Name only the earlier sorts of the block in the header of a sort.", "JSON output", NULL},
  {"CHECK_DEPTH", "Make the term less deep. Use a def for each part.", "JSON output", NULL},
  {"DOMAIN_FAMILY", "Use a family that domain/domain.lang declares.", "JSON output", NULL},
  {"ENTRY_PARAMS", "Give at most 64 parameters to an entry, or use a host list.", "Entries", NULL},
  {"EVAL_ARGS", "Give one argument for each parameter of the definition.", "CLI", NULL},
  {"EVAL_DEPTH", "Make the evaluation less deep, or give smaller arguments.", "CLI", NULL},
  {"EVAL_ENTRY", "Give the name of a definition in the program.", "CLI", NULL},
  {"EVAL_FUEL", "Give smaller arguments. The evaluation has a step limit.", "CLI", NULL},
  {"EVAL_PRINT", "Evaluate a definition whose value has a printed form.", "CLI", NULL},
  {"FIN_CASE", "Give one case for each value of the Fin type.", "JSON output", NULL},
  {"FIN_RANGE", "Use a Fin literal that is less than the bound.", "JSON output", NULL},
  {"GLUE_BINDER", "Use the interval variable of the Glue type in its faces.", "JSON output", NULL},
  {"GLUE_BOUNDARY", "Make each Glue face agree with the base type on its boundary.", "JSON output", NULL},
  {"GLUE_EQUIV", "Give an equivalence for each face of the Glue type.", "JSON output", NULL},
  {"HCOMP_CAP", "Make the cap agree with each face of the hcomp at 0.", "JSON output", NULL},
  {"HCOMP_UNIVERSE", "Use hcomp only in a universe that the kernel accepts.", "JSON output", NULL},
  {"HIT_BOUNDARY", "Make the boundary of each path constructor agree with its family.", "JSON output", NULL},
  {"HIT_INDEX", "Give each boundary term of a path constructor the index of its family.", "JSON output", NULL},
  {"INTERNAL", "Report this error. The kernel found a state that it must not have.", "JSON output", NULL},
  {"INTERVAL_TYPE", "Use an interval term where the type I is necessary.", "JSON output", NULL},
  {"IO", "Make sure that the file exists and that you can read it.", "CLI", NULL},
  {"IO_SIZE", "Make the program file smaller than the size limit.", "CLI", NULL},
  {"LEX_CHAR", "Remove the character, or put a space between the number and the name.", "JSON output", NULL},
  {"LEX_NAT_RANGE", "Use a Nat literal that is not larger than 2^64 - 1.", "JSON output", NULL},
  {"LEX_WORD_RANGE", "Use a Word literal that is not larger than 0xffffffff.", "JSON output", NULL},
  {"NAME_UNKNOWN", "Declare the name before you use it, or correct its spelling.", "JSON output", NULL},
  {"OOM", "Make the program smaller. The memory limit is reached.", "JSON output", NULL},
  {"PARSE_DEPTH", "Make the term less deep. Use a def for each part.", "JSON output", NULL},
  {"PARSE_EXPECT", "Write the token that the parser expects at this position.", "JSON output", NULL},
  {"PATH_END", "Make the endpoints of the path agree with the Path type.", "JSON output", NULL},
  {"PATH_UIP", "Do not compare two paths. The kernel has no UIP rule.", "JSON output", NULL},
  {"REFUSE_AXIOM", "Remove the axiom. Give a def with a proof.", "Refusal codes", NULL},
  {"REFUSE_BASE", "Use the families and cofamilies of domain/domain.lang.", "Refusal codes", "REFUSE_DATA"},
  {"REFUSE_BOUND", "Discharge the arithmetic bound obligation of the definition.", "Refusal codes", NULL},
  {"REFUSE_CKKS", "Use a Nat literal. A program has no real numbers.", "Refusal codes", "LEX_CHAR"},
  {"REFUSE_CLOCK", "Count operations. A program cannot read a clock.", "Refusal codes", "REFUSE_TIME"},
  {"REFUSE_CODE", "Remove the code from the amendment. An amendment cannot carry code.", "Refusal codes", NULL},
  {"REFUSE_DATA", "Remove the law def. Only domain/domain.lang can declare a law def.", "Refusal codes", NULL},
  {"REFUSE_DEPTH", "Keep the T3 TFHE circuit PBS depth within the static depth bound.", "Refusal codes", NULL},
  {"REFUSE_DIV", "Use the operations of the domain on this word. Do not read its value.", "Refusal codes", NULL},
  {"REFUSE_FLOOR", "Give a Params value that agrees with the threshold floor and the price range.", "Refusal codes", NULL},
  {"REFUSE_FORMER", "Use a type former that a program can use.", "Refusal codes", "REFUSE_CELL"},
  {"REFUSE_HISTORY_WRITE", "Do not write the history. A program can only read it.", "Refusal codes", NULL},
  {"REFUSE_KIT", "Use this form only in a kit file with --kit.", "Refusal codes", NULL},
  {"REFUSE_LAW", "Use this name only in a law def of domain/domain.lang.", "Refusal codes", NULL},
  {"REFUSE_LOWER", "Use a form that the target can lower.", "Refusal codes", NULL},
  {"REFUSE_MAP", "Use a map form that the domain accepts.", "Refusal codes", NULL},
  {"REFUSE_NAME", "Use a different name. The domain keeps this name.", "Refusal codes", NULL},
  {"REFUSE_OPEN", "Use open only in a law def of domain/domain.lang.", "Refusal codes", "REFUSE_LAW"},
  {"REFUSE_PARTIAL", "Use fold or unfold. A program cannot use def rec or a forward name.", "Refusal codes", "REFUSE_REC"},
  {"REFUSE_RETRO", "Apply the amendment from its height + 1. It cannot change the past.", "Refusal codes", NULL},
  {"REFUSE_ROLLBACK", "Add a new log entry. A log entry cannot undo a certified entry.", "Refusal codes", NULL},
  {"REFUSE_RUNTIME_CLOSURE", "Give a first-order value. The runtime cannot return a closure.", "Refusal codes", NULL},
  {"REFUSE_RUNTIME_TREE", "Give a smaller value. The runtime cannot return this tree.", "Refusal codes", NULL},
  {"REFUSE_SIG", "Make the type agree with the signature that the domain declares.", "Refusal codes", NULL},
  {"REFUSE_STATE", "Use the state form that the domain accepts.", "Refusal codes", NULL},
  {"REFUSE_UNSEAL", "Use a sealed value only in a law def of domain/domain.lang.", "Refusal codes", "REFUSE_LAW"},
  {"REFUSE_WORD", "Use the words of the domain. A program cannot use the machine Word type, its operations or its literals.", "Refusal codes", NULL},
  {"SYSTEM_COVER", "Give faces that cover all of the interval.", "JSON output", NULL},
  {"SYSTEM_OVERLAP", "Make the faces agree where they overlap.", "JSON output", NULL},
  {"T2_DRIFT", "Make the domain digest definition agree with the T2 relation table.", "CLI", NULL},
  {"T3_DRIFT", "Make the domain swap definitions agree with the T3 circuit table.", "CLI", NULL},
  {"T4_DRIFT", "Make the domain quote or governance definitions agree with the T4 circuit table.", "CLI", NULL},
  {"TRANSP_LINE", "Make the line constant where the face of transp is true.", "JSON output", NULL},
  {"TYPE_ARITY", "Give the number of arguments that the type declares.", "JSON output", NULL},
  {"TYPE_INFER", "Add a type annotation to the term.", "JSON output", NULL},
  {"TYPE_MISMATCH", "Make the term agree with the necessary type.", "JSON output", NULL},
  {"TYPE_NOT_FUNCTION", "Apply only a term that has a function type.", "JSON output", NULL},
  {"TYPE_UNIVERSE", "Use a type in a universe of the correct level.", "JSON output", NULL},
  {"UNGLUE_TYPE", "Use unglue only on a term of a Glue type.", "JSON output", NULL},
  {"USAGE", "Run langc with a command and a program path.", "CLI", NULL},
};

#define CODE_ROW_COUNT (sizeof HINTS / sizeof HINTS[0])

size_t code_count(void) { return CODE_ROW_COUNT; }

const CodeRow *code_at(size_t index) {
  return index < CODE_ROW_COUNT ? &HINTS[index] : NULL;
}

const CodeRow *code_find(const char *code) {
  size_t i;
  for (i = 0; code != NULL && i < CODE_ROW_COUNT; i++)
    if (strcmp(HINTS[i].code, code) == 0) return &HINTS[i];
  return NULL;
}

const char *code_hint(const char *code) {
  const CodeRow *row = code_find(code);
  return row != NULL ? row->hint : NULL;
}
