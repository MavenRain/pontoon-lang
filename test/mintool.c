/* Offline R2 minimality and role-map verifier for pontoon-lang (S21;
   Q-S0-3 (a), Q-S21-1 (a) to Q-S21-5 (a)).

   Modes:
     build/mintool --unit             run 7 self-contained unit tests
     build/mintool --check [TABLE]    verify Table A (32 base names) and
                                      Table B (13 design sec 2 roles)
     build/mintool --negative KIND    run a negative control (must exit 1
                                      with stderr matching ^FAIL:)

   Links src/front/plantab.c read-only (plan_base_count, plan_base_at).
   Reads files below the current directory (repository root).
   Exit codes: 0 = pass, 1 = check/negative failure, 2 = usage or load error. */

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "front/plantab.h"

#define DEFAULT_TABLE "docs/R2-MINIMALITY.md"
#define DESIGN_FILE "design/DESIGN.md"
#define DOMAIN_FILE "domain/domain.lang"
#define WAIVED_IDX 19u
#define WAIVED_TEXT "WAIVED (OI-41)"

#define MAX_BASES 64u
#define MAX_ROLES 32u
#define MAX_ROWS 64u
#define MAX_SYMS 4096u
#define MAX_FILES 64u
#define CELL_CAP 256u
#define NAME_CAP 64u
#define ERR_CAP 512u
#define MAX_ITEMS 4u

typedef enum {
  RES_OK,
  RES_FAIL,
  RES_LOAD
} CheckRes;

typedef enum {
  ROLE_BASE,
  ROLE_OP,
  ROLE_TARGET,
  ROLE_EXTERNAL,
  ROLE_BAD
} RoleKind;

typedef struct {
  unsigned num;
  char name[NAME_CAP];
  char witness[CELL_CAP];
} RowA;

typedef struct {
  unsigned num;
  char role[CELL_CAP];
  char names_cell[CELL_CAP];
  char kinds_cell[CELL_CAP];
} RowB;

typedef struct {
  RowA a[MAX_ROWS];
  size_t na;
  RowB b[MAX_ROWS];
  size_t nb;
} R2Doc;

typedef struct {
  char names[MAX_BASES][NAME_CAP];
  size_t count;
} BaseList;

typedef struct {
  char roles[MAX_ROLES][CELL_CAP];
  size_t count;
} RoleList;

typedef struct {
  char (*names)[NAME_CAP];
  size_t count;
  size_t cap;
} SymList;

typedef struct {
  char path[CELL_CAP];
  char *text;
} CachedFile;

typedef struct {
  CachedFile files[MAX_FILES];
  size_t count;
} FileCache;

static const char *const WIDE_OPS[] = {
  "wideOf", "wideMul", "wideAdd", "wideEq", "wideLe", "wideNarrow",
  "wdAdd", "wdEq", "wdLe", "amWide", "amMul", "amNarrow", "shWide", "shMul"
};

static int is_id_start(int c) {
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_';
}

static int is_id_char(int c) {
  return is_id_start(c) || (c >= '0' && c <= '9');
}

static void set_err(char *eb, size_t ec, const char *fmt, ...) {
  va_list ap;
  if (eb == NULL || ec == 0u) return;
  va_start(ap, fmt);
  vsnprintf(eb, ec, fmt, ap);
  va_end(ap);
}

static char *read_text_file(const char *path, char *eb, size_t ec) {
  FILE *f = fopen(path, "rb");
  size_t cap = 4096u, len = 0u;
  char *buf;
  if (f == NULL) {
    set_err(eb, ec, "cannot open '%s'", path);
    return NULL;
  }
  buf = malloc(cap);
  if (buf == NULL) {
    fclose(f);
    set_err(eb, ec, "out of memory reading '%s'", path);
    return NULL;
  }
  for (;;) {
    size_t got;
    if (len + 1024u >= cap) {
      char *nb;
      if (cap > (size_t)1 << 28) {
        free(buf);
        fclose(f);
        set_err(eb, ec, "file '%s' too large", path);
        return NULL;
      }
      cap *= 2u;
      nb = realloc(buf, cap);
      if (nb == NULL) {
        free(buf);
        fclose(f);
        set_err(eb, ec, "out of memory reading '%s'", path);
        return NULL;
      }
      buf = nb;
    }
    got = fread(buf + len, 1u, cap - len - 1u, f);
    if (got > 0u) {
      if (memchr(buf + len, '\0', got) != NULL) {
        free(buf);
        fclose(f);
        set_err(eb, ec, "NUL byte in '%s'", path);
        return NULL;
      }
      len += got;
    }
    if (got == 0u) {
      if (ferror(f)) {
        free(buf);
        fclose(f);
        set_err(eb, ec, "read error in '%s'", path);
        return NULL;
      }
      break;
    }
  }
  fclose(f);
  buf[len] = '\0';
  return buf;
}

static void cache_free(FileCache *fc) {
  size_t i;
  for (i = 0u; i < fc->count; i++) free(fc->files[i].text);
  fc->count = 0u;
}

static const char *cache_get(FileCache *fc, const char *path, char *eb, size_t ec) {
  size_t i;
  char *txt;
  for (i = 0u; i < fc->count; i++) {
    if (strcmp(fc->files[i].path, path) == 0) return fc->files[i].text;
  }
  if (fc->count >= MAX_FILES) {
    set_err(eb, ec, "too many witness files");
    return NULL;
  }
  if (strlen(path) >= CELL_CAP) {
    set_err(eb, ec, "witness path too long");
    return NULL;
  }
  txt = read_text_file(path, eb, ec);
  if (txt == NULL) return NULL;
  strcpy(fc->files[fc->count].path, path);
  fc->files[fc->count].text = txt;
  fc->count++;
  return txt;
}

/* Extracts the 32 base names from src/front/plantab.c Type cells.
   Reads only plan_base_at(i)->type (never meaning, so `Attested` is excluded)
   and takes the leading identifier of each backticked span (so `Sealed A` ->
   `Sealed` and `Verdict A` -> `Verdict`). */
static int extract_base_names(BaseList *out, char *eb, size_t ec) {
  size_t i, n = plan_base_count();
  out->count = 0u;
  for (i = 0u; i < n; i++) {
    const PlanBase *row = plan_base_at(i);
    const char *p;
    if (row == NULL || row->type == NULL) {
      set_err(eb, ec, "plantab row %lu missing", (unsigned long)i);
      return 0;
    }
    p = row->type;
    while (*p != '\0') {
      const char *q, *id_end;
      size_t id_len;
      while (*p != '\0' && *p != '`') p++;
      if (*p != '`') break;
      p++;
      q = strchr(p, '`');
      if (q == NULL) {
        set_err(eb, ec, "unclosed backtick in plantab row %lu", (unsigned long)i);
        return 0;
      }
      if (!is_id_start((unsigned char)*p)) {
        set_err(eb, ec, "bad base identifier in plantab row %lu", (unsigned long)i);
        return 0;
      }
      id_end = p + 1;
      while (id_end < q && is_id_char((unsigned char)*id_end)) id_end++;
      id_len = (size_t)(id_end - p);
      if (id_len == 0u || id_len >= NAME_CAP || out->count >= MAX_BASES) {
        set_err(eb, ec, "base name overflow in plantab");
        return 0;
      }
      memcpy(out->names[out->count], p, id_len);
      out->names[out->count][id_len] = '\0';
      out->count++;
      p = q + 1;
    }
  }
  return out->count > 0u;
}

static int base_has(const BaseList *bl, const char *name) {
  size_t i;
  for (i = 0u; i < bl->count; i++) {
    if (strcmp(bl->names[i], name) == 0) return 1;
  }
  return 0;
}

static void trim_slice(const char *s, size_t len, char *out, size_t cap, int *ok) {
  size_t a = 0u, b = len;
  while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r')) a++;
  while (b > a && (s[b - 1u] == ' ' || s[b - 1u] == '\t' || s[b - 1u] == '\r')) b--;
  if (b - a >= cap) {
    *ok = 0;
    out[0] = '\0';
    return;
  }
  memcpy(out, s + a, b - a);
  out[b - a] = '\0';
  *ok = 1;
}

static int strip_backticks(const char *in, char *out, size_t cap) {
  size_t n = strlen(in);
  if (n < 3u || in[0] != '`' || in[n - 1u] != '`') return 0;
  if (memchr(in + 1, '`', n - 2u) != NULL) return 0;
  if (n - 2u >= cap) return 0;
  memcpy(out, in + 1, n - 2u);
  out[n - 2u] = '\0';
  return 1;
}

static int split_md_row(const char *line, size_t len, char cells[][CELL_CAP], size_t want) {
  size_t i = 0u, col = 0u;
  while (i < len && (line[i] == ' ' || line[i] == '\t')) i++;
  if (i >= len || line[i] != '|') return 0;
  i++;
  while (col < want) {
    size_t start = i;
    int ok = 0;
    while (i < len && line[i] != '|') i++;
    if (i >= len) return 0;
    trim_slice(line + start, i - start, cells[col], CELL_CAP, &ok);
    if (!ok) return 0;
    col++;
    i++;
  }
  while (i < len && (line[i] == ' ' || line[i] == '\t' || line[i] == '\r')) i++;
  return i == len;
}

static int is_sep_row(const char *line, size_t len) {
  size_t i;
  int has_dash = 0;
  for (i = 0u; i < len; i++) {
    char c = line[i];
    if (c == '-') has_dash = 1;
    else if (c != '|' && c != ':' && c != ' ' && c != '\t' && c != '\r') return 0;
  }
  return has_dash;
}

static int parse_uint(const char *s, unsigned *out) {
  unsigned v = 0u;
  size_t i;
  if (s[0] == '\0') return 0;
  for (i = 0u; s[i] != '\0'; i++) {
    if (s[i] < '0' || s[i] > '9') return 0;
    if (v > 100000u) return 0;
    v = v * 10u + (unsigned)(s[i] - '0');
  }
  *out = v;
  return 1;
}

static int parse_design_roles_text(const char *src, RoleList *out, char *eb, size_t ec) {
  const char *p = src;
  int in_sec2 = 0, saw_header = 0, saw_sep = 0;
  out->count = 0u;
  while (*p != '\0') {
    const char *nl = strchr(p, '\n');
    size_t len = nl ? (size_t)(nl - p) : strlen(p);
    if (len > 0u && p[len - 1u] == '\r') len--;
    if (!in_sec2) {
      if (len >= 5u && memcmp(p, "## 2.", 5u) == 0) in_sec2 = 1;
    } else {
      if (len >= 5u && memcmp(p, "## 3.", 5u) == 0) break;
      if (len > 0u && p[0] == '|') {
        char cells[2][CELL_CAP];
        if (!saw_header) {
          saw_header = 1;
        } else if (!saw_sep) {
          if (!is_sep_row(p, len)) {
            set_err(eb, ec, "bad separator row in %s sec 2", DESIGN_FILE);
            return 0;
          }
          saw_sep = 1;
        } else {
          if (!split_md_row(p, len, cells, 2u)) {
            set_err(eb, ec, "bad role row in %s sec 2", DESIGN_FILE);
            return 0;
          }
          if (out->count >= MAX_ROLES) {
            set_err(eb, ec, "too many roles in %s sec 2", DESIGN_FILE);
            return 0;
          }
          strcpy(out->roles[out->count], cells[0]);
          out->count++;
        }
      }
    }
    p = nl ? nl + 1 : p + strlen(p);
  }
  if (!in_sec2 || !saw_sep || out->count == 0u) {
    set_err(eb, ec, "failed to parse section 2 roles from %s", DESIGN_FILE);
    return 0;
  }
  return 1;
}

static void sym_free(SymList *sl) {
  free(sl->names);
  sl->names = NULL;
  sl->count = 0u;
  sl->cap = 0u;
}

static int sym_add(SymList *sl, const char *name, size_t len) {
  if (len == 0u || len >= NAME_CAP) return 0;
  if (sl->count == sl->cap) {
    size_t nc = sl->cap == 0u ? 256u : sl->cap * 2u;
    char (*nb)[NAME_CAP];
    if (nc > MAX_SYMS) return 0;
    nb = realloc(sl->names, nc * sizeof *nb);
    if (nb == NULL) return 0;
    sl->names = nb;
    sl->cap = nc;
  }
  memcpy(sl->names[sl->count], name, len);
  sl->names[sl->count][len] = '\0';
  sl->count++;
  return 1;
}

static int sym_has(const SymList *sl, const char *name) {
  size_t i;
  for (i = 0u; i < sl->count; i++) {
    if (strcmp(sl->names[i], name) == 0) return 1;
  }
  return 0;
}

static size_t line_code_len(const char *line, size_t len) {
  size_t i;
  for (i = 0u; i + 1u < len; i++) {
    if (line[i] == '-' && line[i + 1u] == '-') return i;
  }
  return len;
}

static int match_kw_at(const char *s, size_t len, size_t *pos, const char *kw) {
  size_t klen = strlen(kw);
  size_t p = *pos;
  while (p < len && (s[p] == ' ' || s[p] == '\t')) p++;
  if (p + klen > len || memcmp(s + p, kw, klen) != 0) return 0;
  if (p + klen < len && is_id_char((unsigned char)s[p + klen])) return 0;
  *pos = p + klen;
  return 1;
}

static int parse_decl_line(const char *line, size_t len, const char **name_out,
                           size_t *name_len_out, size_t *after_out, int defs_only) {
  size_t clen = line_code_len(line, len);
  size_t p = 0u, start;
  if (clen == 0u || line[0] == ' ' || line[0] == '\t') return 0;
  if (match_kw_at(line, clen, &p, "law")) {
    if (!match_kw_at(line, clen, &p, "def")) return 0;
  } else if (match_kw_at(line, clen, &p, "def")) {
    /* ok */
  } else if (!defs_only && match_kw_at(line, clen, &p, "family")) {
    /* ok */
  } else {
    return 0;
  }
  while (p < clen && (line[p] == ' ' || line[p] == '\t')) p++;
  if (p >= clen || !is_id_start((unsigned char)line[p])) return 0;
  start = p;
  p++;
  while (p < clen && is_id_char((unsigned char)line[p])) p++;
  *name_out = line + start;
  *name_len_out = p - start;
  *after_out = p;
  return 1;
}

static int is_top_decl_start(const char *line, size_t len) {
  size_t clen = line_code_len(line, len);
  size_t p = 0u;
  if (clen == 0u || line[0] == ' ' || line[0] == '\t') return 0;
  if (match_kw_at(line, clen, &p, "def")) return 1;
  p = 0u;
  if (match_kw_at(line, clen, &p, "law")) return 1;
  p = 0u;
  if (match_kw_at(line, clen, &p, "family")) return 1;
  p = 0u;
  if (match_kw_at(line, clen, &p, "state")) return 1;
  p = 0u;
  if (match_kw_at(line, clen, &p, "cofamily")) return 1;
  p = 0u;
  if (match_kw_at(line, clen, &p, "axiom")) return 1;
  p = 0u;
  if (match_kw_at(line, clen, &p, "sealed")) return 1;
  return 0;
}

static int parse_domain_syms_text(const char *src, SymList *out, char *eb, size_t ec) {
  const char *p = src;
  memset(out, 0, sizeof *out);
  while (*p != '\0') {
    const char *nl = strchr(p, '\n');
    size_t len = nl ? (size_t)(nl - p) : strlen(p);
    const char *nm = NULL;
    size_t nlen = 0u, after = 0u;
    if (len > 0u && p[len - 1u] == '\r') len--;
    if (parse_decl_line(p, len, &nm, &nlen, &after, 0)) {
      if (!sym_add(out, nm, nlen)) {
        sym_free(out);
        set_err(eb, ec, "out of memory parsing %s", DOMAIN_FILE);
        return 0;
      }
    }
    p = nl ? nl + 1 : p + strlen(p);
  }
  if (out->count == 0u) {
    sym_free(out);
    set_err(eb, ec, "no declarations found in %s", DOMAIN_FILE);
    return 0;
  }
  return 1;
}

static int has_single_lang_leaf(const char *s) {
  size_t n = strlen(s);
  if (n < 6u) return 0;
  if (strcmp(s + n - 5u, ".lang") != 0) return 0;
  if (strchr(s, '/') != NULL || strchr(s, '\\') != NULL) return 0;
  if (strstr(s, "..") != NULL) return 0;
  return 1;
}

static int corpus_path_ok(const char *path, const char *base_name) {
  if (path == NULL || path[0] == '\0' || path[0] == '/') return 0;
  if (strstr(path, "..") != NULL || strchr(path, '\\') != NULL) return 0;
  if (strncmp(path, "examples/skill/", 15u) == 0) {
    return has_single_lang_leaf(path + 15u);
  }
  if (strncmp(path, "examples/", 9u) == 0) {
    return has_single_lang_leaf(path + 9u);
  }
  if (strncmp(path, "test/eval/", 10u) == 0) {
    return has_single_lang_leaf(path + 10u);
  }
  if (strcmp(base_name, "Word") == 0 && strcmp(path, DOMAIN_FILE) == 0) {
    return 1;
  }
  return 0;
}

static int is_wide_op(const char *tok, size_t len) {
  size_t i;
  size_t n = sizeof WIDE_OPS / sizeof WIDE_OPS[0];
  for (i = 0u; i < n; i++) {
    if (strlen(WIDE_OPS[i]) == len && memcmp(WIDE_OPS[i], tok, len) == 0) return 1;
  }
  return 0;
}

static int span_uses_name(const char *s, size_t len, const char *base_name, int allow_wide_ops) {
  size_t i = 0u;
  size_t blen = strlen(base_name);
  while (i < len) {
    if (is_id_start((unsigned char)s[i])) {
      size_t start = i;
      size_t tlen;
      i++;
      while (i < len && is_id_char((unsigned char)s[i])) i++;
      tlen = i - start;
      if (tlen == blen && memcmp(s + start, base_name, blen) == 0) return 1;
      if (allow_wide_ops && is_wide_op(s + start, tlen)) return 1;
    } else {
      i++;
    }
  }
  return 0;
}

/* Returns 1 if def_name exists in src and its signature/body uses base_name
   (or a Wide op when base_name is "Wide"), 0 if def_name exists without a use,
   and -1 if def_name is not found. */
static int def_uses_name(const char *src, const char *def_name, const char *base_name) {
  const char *p = src;
  size_t dlen = strlen(def_name);
  int allow_wide = strcmp(base_name, "Wide") == 0 ? 1 : 0;
  int found_def = 0, in_def = 0;
  while (*p != '\0') {
    const char *nl = strchr(p, '\n');
    size_t len = nl ? (size_t)(nl - p) : strlen(p);
    size_t clen;
    if (len > 0u && p[len - 1u] == '\r') len--;
    clen = line_code_len(p, len);
    if (in_def) {
      if (is_top_decl_start(p, len)) {
        in_def = 0;
      } else {
        if (span_uses_name(p, clen, base_name, allow_wide)) return 1;
      }
    }
    if (!in_def) {
      const char *nm = NULL;
      size_t nlen = 0u, after = 0u;
      if (parse_decl_line(p, len, &nm, &nlen, &after, 1) &&
          nlen == dlen && memcmp(nm, def_name, dlen) == 0) {
        found_def = 1;
        in_def = 1;
        if (after < clen && span_uses_name(p + after, clen - after, base_name, allow_wide)) {
          return 1;
        }
      }
    }
    p = nl ? nl + 1 : p + strlen(p);
  }
  return found_def ? 0 : -1;
}

static int parse_r2_doc_text(const char *src, R2Doc *doc, char *eb, size_t ec) {
  const char *p = src;
  int sec = 0; /* 0 = none, 1 = Table A, 2 = Table B */
  int hdr_a = 0, sep_a = 0, hdr_b = 0, sep_b = 0;
  memset(doc, 0, sizeof *doc);
  while (*p != '\0') {
    const char *nl = strchr(p, '\n');
    size_t len = nl ? (size_t)(nl - p) : strlen(p);
    if (len > 0u && p[len - 1u] == '\r') len--;
    if (len >= 3u && memcmp(p, "## ", 3u) == 0) {
      if (len == 10u && memcmp(p, "## Table A", 10u) == 0) sec = 1;
      else if (len == 10u && memcmp(p, "## Table B", 10u) == 0) sec = 2;
      else sec = 0;
    } else if (sec == 1 && len > 0u && p[0] == '|') {
      char cells[3][CELL_CAP];
      if (!hdr_a) {
        hdr_a = 1;
      } else if (!sep_a) {
        if (!is_sep_row(p, len)) {
          set_err(eb, ec, "bad separator row in Table A");
          return 0;
        }
        sep_a = 1;
      } else {
        unsigned num = 0u;
        char name_buf[NAME_CAP];
        if (!split_md_row(p, len, cells, 3u) || !parse_uint(cells[0], &num) ||
            !strip_backticks(cells[1], name_buf, sizeof name_buf)) {
          set_err(eb, ec, "malformed row %lu in Table A", (unsigned long)(doc->na + 1u));
          return 0;
        }
        if (doc->na >= MAX_ROWS) {
          set_err(eb, ec, "too many rows in Table A");
          return 0;
        }
        doc->a[doc->na].num = num;
        strcpy(doc->a[doc->na].name, name_buf);
        strcpy(doc->a[doc->na].witness, cells[2]);
        doc->na++;
      }
    } else if (sec == 2 && len > 0u && p[0] == '|') {
      char cells[4][CELL_CAP];
      if (!hdr_b) {
        hdr_b = 1;
      } else if (!sep_b) {
        if (!is_sep_row(p, len)) {
          set_err(eb, ec, "bad separator row in Table B");
          return 0;
        }
        sep_b = 1;
      } else {
        unsigned num = 0u;
        if (!split_md_row(p, len, cells, 4u) || !parse_uint(cells[0], &num)) {
          set_err(eb, ec, "malformed row %lu in Table B", (unsigned long)(doc->nb + 1u));
          return 0;
        }
        if (doc->nb >= MAX_ROWS) {
          set_err(eb, ec, "too many rows in Table B");
          return 0;
        }
        doc->b[doc->nb].num = num;
        strcpy(doc->b[doc->nb].role, cells[1]);
        strcpy(doc->b[doc->nb].names_cell, cells[2]);
        strcpy(doc->b[doc->nb].kinds_cell, cells[3]);
        doc->nb++;
      }
    }
    p = nl ? nl + 1 : p + strlen(p);
  }
  if (!sep_a || !sep_b) {
    set_err(eb, ec, "missing Table A or Table B");
    return 0;
  }
  return 1;
}

static int split_csv(const char *s, char out[][NAME_CAP], size_t *count_out, int backticked) {
  const char *p = s;
  size_t count = 0u;
  while (*p != '\0') {
    const char *comma = strchr(p, ',');
    size_t len = comma ? (size_t)(comma - p) : strlen(p);
    char tmp[CELL_CAP];
    int ok = 0;
    if (count >= MAX_ITEMS) return 0;
    trim_slice(p, len, tmp, sizeof tmp, &ok);
    if (!ok || tmp[0] == '\0') return 0;
    if (backticked) {
      if (!strip_backticks(tmp, out[count], NAME_CAP)) return 0;
    } else {
      if (strlen(tmp) >= NAME_CAP) return 0;
      strcpy(out[count], tmp);
    }
    count++;
    if (comma == NULL) break;
    p = comma + 1;
  }
  *count_out = count;
  return count > 0u;
}

static RoleKind parse_role_kind(const char *s) {
  if (strcmp(s, "base") == 0) return ROLE_BASE;
  if (strcmp(s, "op") == 0) return ROLE_OP;
  if (strcmp(s, "target") == 0) return ROLE_TARGET;
  if (strcmp(s, "external") == 0) return ROLE_EXTERNAL;
  return ROLE_BAD;
}

static int check_role_item(const char *role, const char *name, RoleKind kind,
                           const BaseList *bl, const SymList *syms, char *eb, size_t ec) {
  switch (kind) {
    case ROLE_BASE:
      if (!base_has(bl, name)) {
        set_err(eb, ec, "'%s' is not a compiled base name", name);
        return 0;
      }
      return 1;
    case ROLE_OP:
      if (!sym_has(syms, name)) {
        set_err(eb, ec, "'%s' is not a def or family in %s", name, DOMAIN_FILE);
        return 0;
      }
      return 1;
    case ROLE_TARGET:
      if (strcmp(name, "T2") != 0 && strcmp(name, "T3") != 0 && strcmp(name, "T4") != 0) {
        set_err(eb, ec, "'%s' is not a valid target (T2, T3, T4)", name);
        return 0;
      }
      return 1;
    case ROLE_EXTERNAL:
      if (strcmp(role, "Relayer") != 0 || strcmp(name, "pontoond") != 0) {
        set_err(eb, ec, "external kind allowed only for Relayer -> pontoond");
        return 0;
      }
      return 1;
    case ROLE_BAD:
      set_err(eb, ec, "unknown kind");
      return 0;
  }
  return 0;
}

static CheckRes verify_doc(const R2Doc *doc, const BaseList *bl, const RoleList *rl,
                           const SymList *syms, FileCache *fc,
                           size_t *used_out, size_t *waived_out, char *eb, size_t ec) {
  size_t i, used = 0u, waived = 0u;
  if (doc->na != bl->count) {
    set_err(eb, ec, "FAIL r2 minimality: Table A has %lu rows, want %lu",
            (unsigned long)doc->na, (unsigned long)bl->count);
    return RES_FAIL;
  }
  for (i = 0u; i < bl->count; i++) {
    const RowA *r = &doc->a[i];
    if (r->num != (unsigned)(i + 1u)) {
      set_err(eb, ec, "FAIL r2 minimality: row %lu (%s): bad row number %u",
              (unsigned long)(i + 1u), bl->names[i], r->num);
      return RES_FAIL;
    }
    if (strcmp(r->name, bl->names[i]) != 0) {
      set_err(eb, ec, "FAIL r2 minimality: row %lu (%s): got name '%s'",
              (unsigned long)(i + 1u), bl->names[i], r->name);
      return RES_FAIL;
    }
    if (strstr(r->witness, "WAIVED") != NULL) {
      if (i != WAIVED_IDX) {
        set_err(eb, ec, "FAIL r2 minimality: row %lu (%s): waiver not allowed",
                (unsigned long)(i + 1u), bl->names[i]);
        return RES_FAIL;
      }
      if (strcmp(r->witness, WAIVED_TEXT) != 0) {
        set_err(eb, ec, "FAIL r2 minimality: row %lu (%s): bad waiver '%s'",
                (unsigned long)(i + 1u), bl->names[i], r->witness);
        return RES_FAIL;
      }
      waived++;
      continue;
    }
    {
      char raw[CELL_CAP], file[CELL_CAP], def[NAME_CAP];
      const char *colon, *src;
      size_t flen, dlen;
      int ures;
      char lerr[ERR_CAP];
      if (!strip_backticks(r->witness, raw, sizeof raw)) {
        set_err(eb, ec, "FAIL r2 minimality: row %lu (%s): witness must be backticked file:def",
                (unsigned long)(i + 1u), bl->names[i]);
        return RES_FAIL;
      }
      colon = strchr(raw, ':');
      if (colon == NULL || strchr(colon + 1, ':') != NULL) {
        set_err(eb, ec, "FAIL r2 minimality: row %lu (%s): bad witness '%s'",
                (unsigned long)(i + 1u), bl->names[i], raw);
        return RES_FAIL;
      }
      flen = (size_t)(colon - raw);
      dlen = strlen(colon + 1);
      if (flen == 0u || flen >= sizeof file || dlen == 0u || dlen >= sizeof def) {
        set_err(eb, ec, "FAIL r2 minimality: row %lu (%s): empty witness file or def",
                (unsigned long)(i + 1u), bl->names[i]);
        return RES_FAIL;
      }
      memcpy(file, raw, flen);
      file[flen] = '\0';
      strcpy(def, colon + 1);
      if (!corpus_path_ok(file, bl->names[i])) {
        set_err(eb, ec, "FAIL r2 minimality: row %lu (%s): file '%s' outside corpus",
                (unsigned long)(i + 1u), bl->names[i], file);
        return RES_FAIL;
      }
      lerr[0] = '\0';
      src = cache_get(fc, file, lerr, sizeof lerr);
      if (src == NULL) {
        set_err(eb, ec, "FAIL r2 minimality: row %lu (%s): %s",
                (unsigned long)(i + 1u), bl->names[i], lerr);
        return RES_FAIL;
      }
      ures = def_uses_name(src, def, bl->names[i]);
      if (ures < 0) {
        set_err(eb, ec, "FAIL r2 minimality: row %lu (%s): def '%s' not found in %s",
                (unsigned long)(i + 1u), bl->names[i], def, file);
        return RES_FAIL;
      }
      if (ures == 0) {
        set_err(eb, ec, "FAIL r2 minimality: row %lu (%s): %s:%s has no use of %s",
                (unsigned long)(i + 1u), bl->names[i], file, def, bl->names[i]);
        return RES_FAIL;
      }
      used++;
    }
  }
  if (doc->nb != rl->count) {
    set_err(eb, ec, "FAIL r2 roles: Table B has %lu rows, want %lu",
            (unsigned long)doc->nb, (unsigned long)rl->count);
    return RES_FAIL;
  }
  for (i = 0u; i < rl->count; i++) {
    const RowB *r = &doc->b[i];
    char names[MAX_ITEMS][NAME_CAP], kinds[MAX_ITEMS][NAME_CAP];
    size_t nn = 0u, nk = 0u, k;
    if (r->num != (unsigned)(i + 1u)) {
      set_err(eb, ec, "FAIL r2 roles: row %lu (%s): bad row number %u",
              (unsigned long)(i + 1u), rl->roles[i], r->num);
      return RES_FAIL;
    }
    if (strcmp(r->role, rl->roles[i]) != 0) {
      set_err(eb, ec, "FAIL r2 roles: row %lu (%s): got role '%s'",
              (unsigned long)(i + 1u), rl->roles[i], r->role);
      return RES_FAIL;
    }
    if (!split_csv(r->names_cell, names, &nn, 1) ||
        !split_csv(r->kinds_cell, kinds, &nk, 0) || nn != nk) {
      set_err(eb, ec, "FAIL r2 roles: row %lu (%s): bad name/kind pair",
              (unsigned long)(i + 1u), rl->roles[i]);
      return RES_FAIL;
    }
    for (k = 0u; k < nn; k++) {
      char rerr[ERR_CAP];
      RoleKind rk = parse_role_kind(kinds[k]);
      rerr[0] = '\0';
      if (!check_role_item(r->role, names[k], rk, bl, syms, rerr, sizeof rerr)) {
        set_err(eb, ec, "FAIL r2 roles: row %lu (%s): %s",
                (unsigned long)(i + 1u), rl->roles[i], rerr);
        return RES_FAIL;
      }
    }
  }
  *used_out = used;
  *waived_out = waived;
  return RES_OK;
}

static int load_env(BaseList *bl, RoleList *rl, SymList *syms, char *eb, size_t ec) {
  char *design_txt, *domain_txt;
  if (!extract_base_names(bl, eb, ec)) return 0;
  design_txt = read_text_file(DESIGN_FILE, eb, ec);
  if (design_txt == NULL) return 0;
  if (!parse_design_roles_text(design_txt, rl, eb, ec)) {
    free(design_txt);
    return 0;
  }
  free(design_txt);
  domain_txt = read_text_file(DOMAIN_FILE, eb, ec);
  if (domain_txt == NULL) return 0;
  if (!parse_domain_syms_text(domain_txt, syms, eb, ec)) {
    free(domain_txt);
    return 0;
  }
  free(domain_txt);
  return 1;
}

static int run_check(const char *table_path) {
  BaseList bl;
  RoleList rl;
  SymList syms;
  FileCache fc;
  R2Doc doc;
  char *doc_txt;
  char err[ERR_CAP];
  size_t used = 0u, waived = 0u;
  CheckRes cr;
  memset(&fc, 0, sizeof fc);
  err[0] = '\0';
  if (!load_env(&bl, &rl, &syms, err, sizeof err)) {
    fprintf(stderr, "mintool: %s\n", err);
    return 2;
  }
  doc_txt = read_text_file(table_path, err, sizeof err);
  if (doc_txt == NULL) {
    sym_free(&syms);
    fprintf(stderr, "mintool: %s\n", err);
    return 2;
  }
  if (!parse_r2_doc_text(doc_txt, &doc, err, sizeof err)) {
    free(doc_txt);
    sym_free(&syms);
    fprintf(stderr, "FAIL r2 minimality: %s\n", err);
    return 1;
  }
  free(doc_txt);
  cr = verify_doc(&doc, &bl, &rl, &syms, &fc, &used, &waived, err, sizeof err);
  cache_free(&fc);
  sym_free(&syms);
  switch (cr) {
    case RES_OK:
      printf("r2 minimality: %lu of %lu (%lu waived: OI-41); roles: %lu of %lu\n",
             (unsigned long)used, (unsigned long)bl.count, (unsigned long)waived,
             (unsigned long)doc.nb, (unsigned long)rl.count);
      return 0;
    case RES_FAIL:
      fprintf(stderr, "%s\n", err);
      return 1;
    case RES_LOAD:
      fprintf(stderr, "mintool: %s\n", err);
      return 2;
  }
  return 2;
}

static int run_negative(const char *kind) {
  BaseList bl;
  RoleList rl;
  SymList syms;
  FileCache fc;
  R2Doc doc;
  char *doc_txt;
  char err[ERR_CAP];
  size_t used = 0u, waived = 0u;
  CheckRes cr;
  memset(&fc, 0, sizeof fc);
  err[0] = '\0';
  if (!load_env(&bl, &rl, &syms, err, sizeof err)) {
    fprintf(stderr, "mintool: %s\n", err);
    return 2;
  }
  doc_txt = read_text_file(DEFAULT_TABLE, err, sizeof err);
  if (doc_txt == NULL) {
    sym_free(&syms);
    fprintf(stderr, "mintool: %s\n", err);
    return 2;
  }
  if (!parse_r2_doc_text(doc_txt, &doc, err, sizeof err)) {
    free(doc_txt);
    sym_free(&syms);
    fprintf(stderr, "mintool: %s\n", err);
    return 2;
  }
  free(doc_txt);

  if (strcmp(kind, "bad-waiver") == 0) {
    strcpy(doc.a[0].witness, WAIVED_TEXT);
  } else if (strcmp(kind, "bad-corpus") == 0) {
    strcpy(doc.a[26].witness, "`domain/domain.lang:pmT`");
  } else if (strcmp(kind, "bad-witness-unused") == 0) {
    strcpy(doc.a[1].witness, "`examples/base.lang:dmSame`");
  } else if (strcmp(kind, "bad-role-drop") == 0) {
    if (doc.nb > 0u) doc.nb--;
  } else if (strcmp(kind, "bad-role-name") == 0) {
    strcpy(doc.b[12].names_cell, "`Log`, `noSuchOp`");
  } else {
    sym_free(&syms);
    fprintf(stderr, "mintool: unknown negative kind '%s'\n", kind);
    return 2;
  }

  cr = verify_doc(&doc, &bl, &rl, &syms, &fc, &used, &waived, err, sizeof err);
  cache_free(&fc);
  sym_free(&syms);
  switch (cr) {
    case RES_FAIL:
      fprintf(stderr, "FAIL: mintool negative %s: %s\n", kind, err);
      return 1;
    case RES_OK:
      printf("UNEXPECTED PASS %s\n", kind);
      return 0;
    case RES_LOAD:
      fprintf(stderr, "mintool: %s\n", err);
      return 2;
  }
  return 2;
}

static int unit_plantab(void) {
  BaseList bl;
  char err[ERR_CAP];
  if (!extract_base_names(&bl, err, sizeof err)) return 0;
  return bl.count == 32u &&
         strcmp(bl.names[0], "Domain") == 0 &&
         strcmp(bl.names[3], "Wide") == 0 &&
         strcmp(bl.names[WAIVED_IDX], "Batch") == 0 &&
         strcmp(bl.names[22], "Sealed") == 0 &&
         strcmp(bl.names[25], "Verdict") == 0 &&
         strcmp(bl.names[31], "Word") == 0 &&
         !base_has(&bl, "Attested");
}

static int unit_corpus_paths(void) {
  return corpus_path_ok("examples/base.lang", "Domain") &&
         corpus_path_ok("examples/skill/g5-gov.lang", "Params") &&
         corpus_path_ok("test/eval/gov.lang", "Params") &&
         corpus_path_ok("domain/domain.lang", "Word") &&
         !corpus_path_ok("domain/domain.lang", "Params") &&
         !corpus_path_ok("domain/domain.lang", "Pool") &&
         !corpus_path_ok("../examples/base.lang", "Domain") &&
         !corpus_path_ok("/examples/base.lang", "Domain") &&
         !corpus_path_ok("examples/sub/a.lang", "Domain") &&
         !corpus_path_ok("src/main.c", "Domain");
}

static int unit_def_scanner(void) {
  static const char SRC[] =
      "-- comment mentioning Token and wideMul\n"
      "def Foo : Nat -> Nat := fun (x : Nat) => x\n"
      "def useTok : (t : Token) -> Token := fun (t : Token) => t\n"
      "def mulW : (a b : Nat) -> Nat :=\n"
      "  fun (a b : Nat) => option 0 (fun (s : Nat) => s) (wideNarrow (wideMul a b))\n"
      "def noWide : (a : Nat) -> Nat := fun (a : Nat) => a -- wideMul in comment\n";
  return def_uses_name(SRC, "Foo", "Foo") == 0 &&
         def_uses_name(SRC, "useTok", "Token") == 1 &&
         def_uses_name(SRC, "useTok", "Domain") == 0 &&
         def_uses_name(SRC, "missingDef", "Token") == -1 &&
         def_uses_name(SRC, "mulW", "Wide") == 1 &&
         def_uses_name(SRC, "mulW", "Token") == 0 &&
         def_uses_name(SRC, "noWide", "Wide") == 0;
}

static int unit_design_roles(void) {
  RoleList rl;
  char err[ERR_CAP];
  char *txt = read_text_file(DESIGN_FILE, err, sizeof err);
  int ok;
  if (txt == NULL) return 0;
  ok = parse_design_roles_text(txt, &rl, err, sizeof err);
  free(txt);
  return ok && rl.count == 13u &&
         strcmp(rl.roles[0], "Pool contract on a chain") == 0 &&
         strcmp(rl.roles[7], "Relayer") == 0 &&
         strcmp(rl.roles[12], "Path composition") == 0;
}

static int unit_csv_and_rows(void) {
  static const char ROW[] = "| 1 | `Domain` | `examples/base.lang:dmSame` |";
  char items[MAX_ITEMS][NAME_CAP];
  size_t n = 0u;
  char cells[3][CELL_CAP];
  if (!split_csv("`Log`, `govReplay`", items, &n, 1) || n != 2u ||
      strcmp(items[0], "Log") != 0 || strcmp(items[1], "govReplay") != 0) return 0;
  if (split_csv("Log, govReplay", items, &n, 1)) return 0;
  if (!split_csv("base, op", items, &n, 0) || n != 2u ||
      strcmp(items[0], "base") != 0 || strcmp(items[1], "op") != 0) return 0;
  if (!split_md_row(ROW, strlen(ROW), cells, 3u)) return 0;
  return strcmp(cells[0], "1") == 0 &&
         strcmp(cells[1], "`Domain`") == 0 &&
         strcmp(cells[2], "`examples/base.lang:dmSame`") == 0;
}

static int unit_waiver_guard(void) {
  static const char MINI_OK[] =
      "## Table A\n"
      "| # | Name | Witness |\n|---:|---|---|\n"
      "| 1 | `Domain` | WAIVED (OI-41) |\n"
      "## Table B\n"
      "| # | Role | Name | Kind |\n|---:|---|---|---|\n"
      "| 1 | Relayer | `pontoond` | external |\n";
  R2Doc doc;
  BaseList bl;
  RoleList rl;
  SymList syms;
  FileCache fc;
  char err[ERR_CAP];
  size_t used = 0u, waived = 0u;
  memset(&bl, 0, sizeof bl);
  memset(&rl, 0, sizeof rl);
  memset(&syms, 0, sizeof syms);
  memset(&fc, 0, sizeof fc);
  bl.count = 1u;
  strcpy(bl.names[0], "Domain");
  rl.count = 1u;
  strcpy(rl.roles[0], "Relayer");
  if (!parse_r2_doc_text(MINI_OK, &doc, err, sizeof err)) return 0;
  /* Waiver on index 0 (!= WAIVED_IDX) must fail. */
  return verify_doc(&doc, &bl, &rl, &syms, &fc, &used, &waived, err, sizeof err) == RES_FAIL &&
         strstr(err, "waiver not allowed") != NULL;
}

static int unit_role_kinds(void) {
  BaseList bl;
  SymList syms;
  char err[ERR_CAP];
  memset(&bl, 0, sizeof bl);
  memset(&syms, 0, sizeof syms);
  bl.count = 1u;
  strcpy(bl.names[0], "Pool");
  if (!sym_add(&syms, "govReplay", 9u)) return 0;
  {
    int ok = check_role_item("Pool contract", "Pool", ROLE_BASE, &bl, &syms, err, sizeof err) &&
             !check_role_item("Pool contract", "Bogus", ROLE_BASE, &bl, &syms, err, sizeof err) &&
             check_role_item("Path composition", "govReplay", ROLE_OP, &bl, &syms, err, sizeof err) &&
             !check_role_item("Path composition", "noOp", ROLE_OP, &bl, &syms, err, sizeof err) &&
             check_role_item("zkProof", "T2", ROLE_TARGET, &bl, &syms, err, sizeof err) &&
             !check_role_item("zkProof", "T9", ROLE_TARGET, &bl, &syms, err, sizeof err) &&
             check_role_item("Relayer", "pontoond", ROLE_EXTERNAL, &bl, &syms, err, sizeof err) &&
             !check_role_item("Other", "pontoond", ROLE_EXTERNAL, &bl, &syms, err, sizeof err) &&
             !check_role_item("Relayer", "other", ROLE_EXTERNAL, &bl, &syms, err, sizeof err);
    sym_free(&syms);
    return ok;
  }
}

static int run_unit(void) {
  static const struct {
    const char *name;
    int (*fn)(void);
  } TESTS[] = {
    {"plantab", unit_plantab},
    {"corpus_paths", unit_corpus_paths},
    {"def_scanner", unit_def_scanner},
    {"design_roles", unit_design_roles},
    {"csv_and_rows", unit_csv_and_rows},
    {"waiver_guard", unit_waiver_guard},
    {"role_kinds", unit_role_kinds}
  };
  size_t i, n = sizeof TESTS / sizeof TESTS[0];
  for (i = 0u; i < n; i++) {
    if (!TESTS[i].fn()) {
      fprintf(stderr, "FAIL: mintool unit %s\n", TESTS[i].name);
      return 1;
    }
  }
  printf("mintool unit: %lu passed\n", (unsigned long)n);
  return 0;
}

int main(int argc, char **argv) {
  if (argc == 2 && strcmp(argv[1], "--unit") == 0) {
    return run_unit();
  }
  if (argc == 2 && strcmp(argv[1], "--check") == 0) {
    return run_check(DEFAULT_TABLE);
  }
  if (argc == 3 && strcmp(argv[1], "--check") == 0) {
    return run_check(argv[2]);
  }
  if (argc == 3 && strcmp(argv[1], "--negative") == 0) {
    return run_negative(argv[2]);
  }
  fprintf(stderr, "usage: mintool --unit | --check [TABLE] | --negative KIND\n");
  return 2;
}
