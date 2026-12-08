/* The tables of `langc base` and `langc law ID` (S16a, Q-S16-4 (a)): the
   27 base type rows of design/DESIGN.md section 3 and the 26 laws of
   design/DESIGN.md section 6, with the DESIGN text verbatim. */
#ifndef LANG_FRONT_PLANTAB_H
#define LANG_FRONT_PLANTAB_H

#include <stddef.h>

/* One row of the design/DESIGN.md section 3 table: its Type and Meaning
   columns, verbatim. */
typedef struct {
  const char *type;
  const char *meaning;
} PlanBase;

/* The bucket of a law (docs/PLAN.md section 6, Q-S0-40). */
typedef enum {
  PLAN_DISCHARGED,
  PLAN_ASSUMED,
  PLAN_AT_TARGET,
  PLAN_EXTERNAL
} PlanBucket;

/* One law of design/DESIGN.md section 6: its Id, Law and Source columns,
   verbatim, and its bucket. The buckets must agree with the 4 LAWS_*
   lists of src/front/json.c. */
typedef struct {
  const char *id;
  PlanBucket bucket;
  const char *statement;
  const char *source;
} PlanLaw;

/* The number of base rows: the 27 rows of design/DESIGN.md section 3. */
size_t plan_base_count(void);
/* Base row INDEX in the order of design/DESIGN.md, or NULL when INDEX is
   not below plan_base_count(). */
const PlanBase *plan_base_at(size_t index);
/* The number of laws: the 26 laws of design/DESIGN.md section 6. */
size_t plan_law_count(void);
/* Law INDEX in the order of design/DESIGN.md, or NULL when INDEX is not
   below plan_law_count(). */
const PlanLaw *plan_law_at(size_t index);
/* The law of ID, or NULL when no law has that id. */
const PlanLaw *plan_law_find(const char *id);
/* The name of BUCKET: "DISCHARGED", "ASSUMED", "AT_TARGET" or
   "EXTERNAL" (the 4 buckets of docs/PLAN.md section 6). */
const char *plan_bucket_name(PlanBucket bucket);

#endif
