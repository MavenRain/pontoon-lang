/* The `langc check --json` writer (S9, Q-S9-3 (a)): the port of
   barter-lang src/front/json.c. */
#include "front/json.h"

#include <stdlib.h>
#include <string.h>

static void put_char(unsigned char c, FILE *out) {
  const char *escape = c == '"' ? "\\\"" : c == '\\' ? "\\\\" : c == '\n' ? "\\n" : c == '\t' ? "\\t" : NULL;
  if (escape != NULL) {
    fputs(escape, out);
    return;
  }
  if (c < 0x20) {
    fprintf(out, "\\u%04x", c);
    return;
  }
  fputc(c, out);
}

/* The byte count of the UTF-8 character at TEXT, or 0 when the bytes are
   not valid UTF-8. */
static size_t utf8_size(const unsigned char *text, size_t len) {
  unsigned char first = text[0];
  size_t want = first < 0x80 ? 1 : first >= 0xc2 && first <= 0xdf ? 2 : first >= 0xe0 && first <= 0xef ? 3 : first >= 0xf0 && first <= 0xf4 ? 4 : 0;
  size_t i;
  if (want == 0 || want > len) return 0;
  for (i = 1; i < want; i++)
    if ((text[i] & 0xc0) != 0x80) return 0;
  if (want == 3 && ((first == 0xe0 && text[1] < 0xa0) || (first == 0xed && text[1] >= 0xa0))) return 0;
  if (want == 4 && ((first == 0xf0 && text[1] < 0x90) || (first == 0xf4 && text[1] >= 0x90))) return 0;
  return want;
}

void json_string_n(const char *text, size_t len, FILE *out) {
  const unsigned char *bytes = (const unsigned char *)text;
  fputc('"', out);
  for (size_t pos = 0; pos < len;) {
    size_t width = utf8_size(bytes + pos, len - pos);
    /* Paths and truncated diagnostic buffers can contain invalid bytes. */
    if (width == 0) {
      fputs("\\ufffd", out);
      pos++;
      continue;
    }
    for (size_t i = 0; i < width; i++) put_char(bytes[pos + i], out);
    pos += width;
  }
  fputc('"', out);
}

void json_string(const char *text, FILE *out) {
  json_string_n(text, strlen(text), out);
}

static void put_text_or_null(const char *text, FILE *out) {
  if (text == NULL) {
    fputs("null", out);
    return;
  }
  json_string(text, out);
}

static void put_position(int value, FILE *out) {
  if (value <= 0) {
    fputs("null", out);
    return;
  }
  fprintf(out, "%d", value);
}

/* The lexer and the parser start the message with `PATH:LINE:COL: `: that
   head gives the position, and *REST is the text after it. Else the
   position is that of the failing program decl in PROGRESS. */
static void diag_position(const char *path, const Diag *diag, const CheckProgress *progress, int *line, int *col, const char **rest) {
  size_t path_len = strlen(path);
  const char *p = diag->msg + path_len;
  char *end = NULL;
  long l;
  long c;
  *line = progress->fail_line;
  *col = progress->fail_col;
  *rest = diag->msg;
  if (strncmp(diag->msg, path, path_len) != 0 || *p != ':') return;
  l = strtol(p + 1, &end, 10);
  if (end == p + 1 || *end != ':') return;
  p = end;
  c = strtol(p + 1, &end, 10);
  if (end == p + 1 || strncmp(end, ": ", 2) != 0) return;
  *line = (int)l;
  *col = (int)c;
  *rest = end + 2;
}

static void put_diag_array(FILE *out, const char *path, const Diag *diag, const CheckProgress *progress) {
  fputc('[', out);
  if (diag->set) {
    int line;
    int col;
    const char *rest;
    int has_kernel = diag->kernel != NULL && strcmp(diag->kernel, diag->code) != 0;
    int has_def = diag->def[0] != '\0' && strcmp(diag->def, "-") != 0;
    diag_position(path, diag, progress, &line, &col, &rest);
    fputs("{\"code\":", out);
    json_string(diag->code, out);
    fputs(",\"kernel\":", out);
    put_text_or_null(has_kernel ? diag->kernel : NULL, out);
    fputs(",\"file\":", out);
    json_string(path, out);
    fputs(",\"line\":", out);
    put_position(line, out);
    fputs(",\"col\":", out);
    put_position(col, out);
    fputs(",\"def\":", out);
    put_text_or_null(has_def ? diag->def : NULL, out);
    fputs(",\"message\":", out);
    json_string(rest, out);
    fputs(",\"hint\":", out);
    put_text_or_null(code_hint(diag->code), out);
    fputc('}', out);
  }
  fputc(']', out);
}

int json_check(FILE *out, const char *path, const Diag *diag, const CheckProgress *progress) {
  fputs("{\"diagnostics\":", out);
  put_diag_array(out, path, diag, progress);
  fprintf(out, ",\"progress\":{\"parsed\":%d,\"typed\":%d,\"laws_discharged\":%d,\"laws_total\":%d}}\n",
          progress->parsed, progress->typed, progress->laws_discharged, progress->laws_total);
  return fflush(out) == 0 && !ferror(out);
}

/* S12 (T5 JSON report, PLAN section 6 Q-S0-40, Q-S12-1 (a), Q-S12-2 (a)):
   the 4 law buckets of the specification. DISCHARGED counts only the 16
   DISCHARGED rows. */
static const char *const LAWS_DISCHARGED[] = {
  "P1", "P2", "P3", "P4", "P5", "P6",
  "B1", "B2", "B3", "B4", "B5",
  "T1", "G1", "G2", "G3", "G5"
};
static const char *const LAWS_ASSUMED[] = {"G4", "Z1", "M1", "M3", "C4"};
static const char *const LAWS_AT_TARGET[] = {"C1", "C2"};
static const char *const LAWS_EXTERNAL[] = {"B6", "C3", "M2"};

static const char *const POOL_FAMILIES[] = {
  "Pool", "PoolRule", "Swap", "Side", "Liquidity",
  "BridgeRule", "Attestation", "Quote", "MoveState", "Move", "MoveEnd", "Legs", "Release",
  "NfSet", "Pools", "Moves", "Holding", "Holdings", "HoldingWire", "Payout", "Payouts", "Releases"
};
static const char *const GOV_FAMILIES[] = {
  "Members", "Statement", "Sigs", "Certificate", "Prices", "Depths",
  "PoolSpec", "PoolSet", "PoolWire", "Closes", "Params", "Amendment",
  "GovState", "Genesis", "Entry", "Log", "LogWire", "ReplaySummary"
};

static int in_str_list(const char *name, const char *const *list, size_t n) {
  size_t i;
  for (i = 0; i < n; i++)
    if (strcmp(name, list[i]) == 0) return 1;
  return 0;
}

static void put_str_array(FILE *out, const char *const *items, size_t n) {
  size_t i;
  fputc('[', out);
  for (i = 0; i < n; i++) {
    if (i > 0) fputc(',', out);
    json_string(items[i], out);
  }
  fputc(']', out);
}

static int find_family_bound(const Machine *m, const char *name, uint32_t *out) {
  uint32_t i;
  if (m == NULL || m->families == NULL) return 0;
  for (i = 0; i < m->family_count; i++) {
    if (strcmp(m->families[i].name, name) == 0) {
      *out = family_bound(m, i);
      return 1;
    }
  }
  return 0;
}

static void put_opt_u32(FILE *out, int has, uint32_t v) {
  if (!has) fputs("null", out);
  else fprintf(out, "%u", v);
}

/* Reads a boxed Nat constant (e.g. bps = amountOf 10000, tMin = heightOf 2)
   directly from its checked Core body without consuming fuel or arena. */
static int read_domain_box_nat(const Machine *m, const char *name, uint64_t *out) {
  uint32_t i;
  if (m == NULL || m->defs == NULL) return 0;
  for (i = 0; i < m->def_count; i++) {
    if (m->defs[i].origin == ORIGIN_DOMAIN && strcmp(m->defs[i].name, name) == 0) {
      const Core *b = m->defs[i].body;
      if (b != NULL && b->kind == CORE_OP && b->op == OP_CTOR && b->argc == 1u &&
          b->args[0] != NULL && b->args[0]->kind == CORE_NAT) {
        *out = b->args[0]->nat;
        return 1;
      }
      return 0;
    }
  }
  return 0;
}

static void put_opt_u64(FILE *out, int has, uint64_t v) {
  if (!has) fputs("null", out);
  else fprintf(out, "%llu", (unsigned long long)v);
}

static void scan_core_domains(const Machine *m, const Core *t, unsigned *flags, unsigned depth) {
  uint32_t i;
  if (t == NULL || depth > 256u || (*flags & 3u) == 3u) return;
  switch (t->kind) {
    case CORE_OP:
      if (t->op == OP_FAMILY && t->inst < m->family_count) {
        const char *fn = m->families[t->inst].name;
        if (in_str_list(fn, POOL_FAMILIES, sizeof POOL_FAMILIES / sizeof POOL_FAMILIES[0])) *flags |= 1u;
        if (in_str_list(fn, GOV_FAMILIES, sizeof GOV_FAMILIES / sizeof GOV_FAMILIES[0])) *flags |= 2u;
      } else if (t->op == OP_CTOR && t->inst < m->ctor_count) {
        uint32_t fam = m->ctors[t->inst].family;
        if (fam < m->family_count) {
          const char *fn = m->families[fam].name;
          if (in_str_list(fn, POOL_FAMILIES, sizeof POOL_FAMILIES / sizeof POOL_FAMILIES[0])) *flags |= 1u;
          if (in_str_list(fn, GOV_FAMILIES, sizeof GOV_FAMILIES / sizeof GOV_FAMILIES[0])) *flags |= 2u;
        }
      }
      for (i = 0; i < t->argc; i++) scan_core_domains(m, t->args[i], flags, depth + 1u);
      return;
    case CORE_LAM:
    case CORE_PI:
    case CORE_SIGMA:
    case CORE_APP:
    case CORE_IMEET:
    case CORE_IJOIN:
      scan_core_domains(m, t->a, flags, depth + 1u);
      scan_core_domains(m, t->b, flags, depth + 1u);
      return;
    case CORE_PLAM:
    case CORE_INEG:
      scan_core_domains(m, t->a, flags, depth + 1u);
      scan_core_domains(m, t->b, flags, depth + 1u);
      return;
    case CORE_PAPP:
    case CORE_PATHP:
      scan_core_domains(m, t->a, flags, depth + 1u);
      scan_core_domains(m, t->b, flags, depth + 1u);
      for (i = 0; i < t->argc; i++) scan_core_domains(m, t->args[i], flags, depth + 1u);
      return;
    case CORE_VAR:
    case CORE_GLOBAL:
    case CORE_NAT:
    case CORE_WORD:
    case CORE_UNIV:
    case CORE_IZERO:
    case CORE_IONE:
      return;
  }
}

int json_report(FILE *out, const char *path, CheckMode mode, int ok, const Diag *diag, const CheckProgress *progress, Machine *m) {
  uint32_t domain_law_defs = 0u, pool_defs = 0u, gov_defs = 0u, k;
  uint64_t bps_val = 0u, tmin_val = 0u;
  int has_bps = 0, has_tmin = 0, has_b[9];
  uint32_t bval[9] = {0u};
  static const char *const BNAMES[9] = {
    "Pools", "HoldingWire", "LogWire",
    "Members", "Sigs", "PoolWire", "Depths", "Prices", "Closes"
  };
  size_t n_dis = sizeof LAWS_DISCHARGED / sizeof LAWS_DISCHARGED[0];
  size_t n_ass = sizeof LAWS_ASSUMED / sizeof LAWS_ASSUMED[0];
  size_t n_tgt = sizeof LAWS_AT_TARGET / sizeof LAWS_AT_TARGET[0];
  size_t n_ext = sizeof LAWS_EXTERNAL / sizeof LAWS_EXTERNAL[0];
  size_t i;

  for (i = 0; i < 9u; i++) has_b[i] = find_family_bound(m, BNAMES[i], &bval[i]);
  if (m != NULL && m->defs != NULL) {
    Diag scratch;
    Diag *saved_diag = m->diag;
    uint64_t saved_fuel = m->fuel;
    has_bps = read_domain_box_nat(m, "bps", &bps_val);
    has_tmin = read_domain_box_nat(m, "tMin", &tmin_val);
    diag_init(&scratch);
    m->diag = &scratch;
    for (k = 0; k < m->def_count; k++) {
      if (m->defs[k].origin == ORIGIN_DOMAIN && m->defs[k].law_only) {
        domain_law_defs++;
      } else if (m->defs[k].origin == ORIGIN_PROGRAM) {
        unsigned flags = 0u;
        const Core *ty = NULL;
        if (m->defs[k].type != NULL) {
          diag_init(&scratch);
          m->fuel = EVAL_FUEL_STEPS;
          ty = quote_value(m, 0u, m->defs[k].type);
        }
        scan_core_domains(m, ty, &flags, 0u);
        scan_core_domains(m, m->defs[k].body, &flags, 0u);
        if (flags & 1u) pool_defs++;
        if (flags & 2u) gov_defs++;
      }
    }
    m->diag = saved_diag;
    m->fuel = saved_fuel;
  }

  fputs("{\"schema\":\"pontoon-t5-static-v1\",\"mode\":", out);
  json_string(mode == CHECK_KIT ? "kit" : "guest", out);
  fprintf(out, ",\"ok\":%s,\"diagnostics\":", ok ? "true" : "false");
  put_diag_array(out, path, diag, progress);
  fprintf(out, ",\"progress\":{\"parsed\":%d,\"typed\":%d,\"laws_discharged\":%d,\"laws_total\":%d}",
          progress->parsed, progress->typed, progress->laws_discharged, progress->laws_total);
  fprintf(out, ",\"laws\":{\"discharged\":%zu,\"assumed\":%zu,\"at_target\":%zu,\"external\":%zu,\"total\":%zu,\"domain_law_defs\":%u,\"buckets\":{\"discharged\":",
          n_dis, n_ass, n_tgt, n_ext, n_dis + n_ass + n_tgt + n_ext, domain_law_defs);
  put_str_array(out, LAWS_DISCHARGED, n_dis);
  fputs(",\"assumed\":", out);
  put_str_array(out, LAWS_ASSUMED, n_ass);
  fputs(",\"at_target\":", out);
  put_str_array(out, LAWS_AT_TARGET, n_tgt);
  fputs(",\"external\":", out);
  put_str_array(out, LAWS_EXTERNAL, n_ext);
  fputs("}},\"pool\":{\"bps\":", out);
  put_opt_u64(out, has_bps, bps_val);
  fputs(",\"list_bounds\":{\"pools\":", out);
  put_opt_u32(out, has_b[0], bval[0]);
  fputs(",\"holdings\":", out);
  put_opt_u32(out, has_b[1], bval[1]);
  fputs(",\"log_entries\":", out);
  put_opt_u32(out, has_b[2], bval[2]);
  fprintf(out, "},\"program_defs\":%u},\"governance\":{\"t_min\":", pool_defs);
  put_opt_u64(out, has_tmin, tmin_val);
  fputs(",\"list_bounds\":{\"members\":", out);
  put_opt_u32(out, has_b[3], bval[3]);
  fputs(",\"sigs\":", out);
  put_opt_u32(out, has_b[4], bval[4]);
  fputs(",\"pool_rules\":", out);
  put_opt_u32(out, has_b[5], bval[5]);
  fputs(",\"depths\":", out);
  put_opt_u32(out, has_b[6], bval[6]);
  fputs(",\"prices\":", out);
  put_opt_u32(out, has_b[7], bval[7]);
  fputs(",\"closes\":", out);
  put_opt_u32(out, has_b[8], bval[8]);
  fprintf(out, "},\"program_defs\":%u},\"entries\":[", gov_defs);
  if (ok && m != NULL && m->defs != NULL) {
    int first = 1;
    for (k = 0; k < m->def_count; k++) {
      Entry entry;
      if (m->defs[k].origin != ORIGIN_PROGRAM) continue;
      if (entry_of(m, m->defs[k].type, &entry) != 1) continue;
      if (!first) fputc(',', out);
      first = 0;
      fputs("{\"name\":", out);
      json_string(m->defs[k].name, out);
      fprintf(out, ",\"params\":%u,\"lists\":%u,\"out_words\":%u}",
              entry.param_count, entry.list_count, entry.out_words);
    }
  }
  fputs("]}\n", out);
  return fflush(out) == 0 && !ferror(out);
}
