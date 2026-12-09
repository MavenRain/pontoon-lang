#define _POSIX_C_SOURCE 200809L
/* HTTP/1.1 subset, framing limits, JSON normalization and count log writer
   for `langc-serve` (S17b). Zero default: arms (guard g5). */
#include "http.h"

#include <errno.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#define DRAIN_TIMEOUT_MS 2000
#define DRAIN_MAX_BYTES ((size_t)4 << 20)

long long serve_now_ms(void) {
  struct timespec ts;
  if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) return 0;
  return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

int serve_wait_fd(int fd, short events, long long deadline) {
  for (;;) {
    long long left = deadline - serve_now_ms();
    if (left <= 0) return 0;
    struct pollfd p = {fd, events, 0};
    int rc = poll(&p, 1, left > 60000 ? 60000 : (int)left);
    if (rc > 0) return 1;
    if (rc < 0 && errno != EINTR) return 0;
  }
}

long serve_read_some(int fd, char *dst, size_t cap, long long deadline) {
  for (;;) {
    if (!serve_wait_fd(fd, POLLIN, deadline)) return -1;
    ssize_t n = read(fd, dst, cap);
    if (n >= 0) return (long)n;
    if (errno != EINTR && errno != EAGAIN) return -1;
  }
}

int serve_write_all(int fd, const char *p, size_t n, long long deadline) {
  while (n > 0) {
    if (!serve_wait_fd(fd, POLLOUT, deadline)) return 0;
    ssize_t w = write(fd, p, n);
    if (w < 0 && errno != EINTR && errno != EAGAIN) return 0;
    if (w > 0) {
      p += w;
      n -= (size_t)w;
    }
  }
  return 1;
}

const char *serve_http_reason(int status) {
  static const struct {
    int code;
    const char *text;
  } REASONS[] = {
    {200, "OK"},
    {202, "Accepted"},
    {400, "Bad Request"},
    {402, "Payment Required"},
    {404, "Not Found"},
    {405, "Method Not Allowed"},
    {411, "Length Required"},
    {413, "Payload Too Large"},
    {414, "URI Too Long"},
    {415, "Unsupported Media Type"},
    {431, "Request Header Fields Too Large"},
    {501, "Not Implemented"},
    {502, "Bad Gateway"},
    {503, "Service Unavailable"},
    {505, "HTTP Version Not Supported"},
  };
  for (size_t i = 0; i < sizeof REASONS / sizeof REASONS[0]; i++) {
    if (REASONS[i].code == status) return REASONS[i].text;
  }
  return "Internal Server Error";
}

int serve_http_reply(int fd, int status, const char *extra, const char *body, size_t n, int io_timeout_ms) {
  char head[256];
  long long deadline = serve_now_ms() + io_timeout_ms;
  int hn = snprintf(head, sizeof head, "HTTP/1.1 %d %s\r\n%sContent-Length: %lu\r\nConnection: close\r\n", status,
                    serve_http_reason(status), n > 0 ? "Content-Type: application/json\r\n" : "", (unsigned long)n);
  if (hn <= 0 || (size_t)hn >= sizeof head) return 0;
  if (!serve_write_all(fd, head, (size_t)hn, deadline)) return 0;
  if (extra != NULL && !serve_write_all(fd, extra, strlen(extra), deadline)) return 0;
  if (!serve_write_all(fd, "\r\n", 2, deadline)) return 0;
  if (n > 0 && !serve_write_all(fd, body, n, deadline)) return 0;
  return 1;
}

static void write_json_str(FILE *out, const char *s, size_t n) {
  fputc('"', out);
  for (size_t i = 0; i < n; i++) {
    unsigned char c = (unsigned char)s[i];
    if (c == '"' || c == '\\') {
      fputc('\\', out);
      fputc((int)c, out);
    } else if (c == '\n') {
      fputs("\\n", out);
    } else if (c == '\r') {
      fputs("\\r", out);
    } else if (c == '\t') {
      fputs("\\t", out);
    } else if (c < 0x20 || c >= 0x7f) {
      fputc('?', out);
    } else {
      fputc((int)c, out);
    }
  }
  fputc('"', out);
}

int serve_http_reply_error(int fd, int status, const char *extra, const char *msg, int io_timeout_ms) {
  char *body = NULL;
  size_t n = 0;
  const char *text = msg != NULL ? msg : "internal error";
  FILE *mem = open_memstream(&body, &n);
  if (mem != NULL) {
    fputs("{\"error\":", mem);
    write_json_str(mem, text, strlen(text));
    fputc('}', mem);
  }
  if (mem == NULL || fclose(mem) != 0) n = 0;
  int ok = serve_http_reply(fd, n > 0 ? status : 500, extra, body, n, io_timeout_ms);
  free(body);
  return ok;
}

int serve_normalize_json(char *buf, size_t n) {
  int in_string = 0;
  int escaped = 0;
  int blank = 1;
  for (size_t i = 0; i < n; i++) {
    char c = buf[i];
    int eol = c == '\r' || c == '\n';
    if (c == '\0') return 0;
    if (eol) buf[i] = in_string ? '\x01' : ' ';
    if (c != ' ' && c != '\t' && !eol) blank = 0;
    if (!in_string) {
      in_string = c == '"';
      continue;
    }
    if (escaped) {
      escaped = 0;
      continue;
    }
    escaped = c == '\\';
    if (c == '"') in_string = 0;
  }
  return !blank;
}

int serve_count_line(FILE *out, unsigned long seq, const char *method, const char *route, const char *tool,
                     int http_status, const char *x402_state, uint64_t cents) {
  int n = fprintf(out, "%lu\t%s\t%s\t%s\t%d\t%s\t%llu\n", seq, method, route, tool, http_status, x402_state,
                  (unsigned long long)cents);
  return fflush(out) == 0 && n > 0;
}

static size_t find_crlf(const char *p, size_t n) {
  for (size_t i = 0; i + 2 <= n; i++) {
    if (p[i] == '\r' && p[i + 1] == '\n') return i;
  }
  return n;
}

int serve_http_read_head(int fd, char *buf, size_t *len, size_t *head_len, long long deadline) {
  size_t n = 0;
  for (;;) {
    size_t line = find_crlf(buf, n);
    size_t end = 0;
    for (size_t i = line; end == 0 && i + 4 <= n; i++) {
      if (memcmp(buf + i, "\r\n\r\n", 4) == 0) end = i + 4;
    }
    *len = n;
    *head_len = end;
    if (line > SERVE_LINE_MAX && (line < n || n > SERVE_LINE_MAX + 1)) return 414;
    if (end > 0) return line > 0 ? 0 : 400;
    if (n == SERVE_HEAD_MAX) return 431;
    long got = serve_read_some(fd, buf + n, SERVE_HEAD_MAX - n, deadline);
    if (got < 0) return -1;
    if (got == 0) return n > 0 ? 400 : -1;
    n += (size_t)got;
  }
}

static int ascii_ieq(const char *a, size_t n, const char *lower) {
  if (strlen(lower) != n) return 0;
  for (size_t i = 0; i < n; i++) {
    char c = a[i] >= 'A' && a[i] <= 'Z' ? (char)(a[i] - 'A' + 'a') : a[i];
    if (c != lower[i]) return 0;
  }
  return 1;
}

static int is_ctl(char c) {
  return (unsigned char)c < 0x20 || c == 0x7f;
}

static int is_tchar(char c) {
  if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) return 1;
  return c != '\0' && strchr("!#$%&'*+-.^_`|~", c) != NULL;
}

static int parse_request_line(const char *p, size_t n, ServeHead *h) {
  const char *end = p + n;
  const char *sp1 = memchr(p, ' ', n);
  const char *sp2 = sp1 != NULL ? memchr(sp1 + 1, ' ', (size_t)(end - sp1 - 1)) : NULL;
  if (sp2 == NULL) return 400;
  size_t mlen = (size_t)(sp1 - p);
  size_t tlen = (size_t)(sp2 - sp1 - 1);
  size_t vlen = (size_t)(end - sp2 - 1);
  if (mlen == 0 || mlen >= sizeof h->method) return 400;
  for (size_t i = 0; i < mlen; i++) {
    if (p[i] < 'A' || p[i] > 'Z') return 400;
  }
  if (vlen < 5 || memcmp(sp2 + 1, "HTTP/", 5) != 0) return 400;
  for (size_t i = 0; i < vlen; i++) {
    if (is_ctl(sp2[1 + i]) || sp2[1 + i] == ' ') return 400;
  }
  if (vlen != 8 || (memcmp(sp2 + 1, "HTTP/1.1", 8) != 0 && memcmp(sp2 + 1, "HTTP/1.0", 8) != 0)) return 505;
  if (tlen == 0 || tlen > SERVE_LINE_MAX || sp1[1] != '/') return 400;
  for (size_t i = 0; i < tlen; i++) {
    char c = sp1[1 + i];
    if (is_ctl(c) || c == '?' || (c == '.' && i + 1 < tlen && sp1[2 + i] == '.')) return 400;
  }
  memcpy(h->method, p, mlen);
  h->method[mlen] = '\0';
  memcpy(h->target, sp1 + 1, tlen);
  h->target[tlen] = '\0';
  return 0;
}

static int parse_length(const char *v, size_t n, size_t *out) {
  size_t x = 0;
  if (n == 0) return 0;
  for (size_t i = 0; i < n; i++) {
    if (v[i] < '0' || v[i] > '9') return 0;
    if (x <= 100000000) x = x * 10 + (size_t)(v[i] - '0');
  }
  *out = x;
  return 1;
}

static int parse_header(const char *p, size_t n, ServeHead *h) {
  const char *colon = memchr(p, ':', n);
  if (colon == NULL || colon == p) return 400;
  size_t name_len = (size_t)(colon - p);
  for (size_t i = 0; i < name_len; i++) {
    if (!is_tchar(p[i])) return 400;
  }
  const char *v = colon + 1;
  size_t vn = n - name_len - 1;
  size_t lead = 0;
  while (lead < vn && (v[lead] == ' ' || v[lead] == '\t')) lead++;
  v += lead;
  vn -= lead;
  while (vn > 0 && (v[vn - 1] == ' ' || v[vn - 1] == '\t')) vn--;
  for (size_t i = 0; i < vn; i++) {
    if (is_ctl(v[i]) && v[i] != '\t') return 400;
  }
  if (h->n_hdrs >= SERVE_HEADER_COUNT_MAX) return 431;
  h->hdrs[h->n_hdrs].name = p;
  h->hdrs[h->n_hdrs].name_len = name_len;
  h->hdrs[h->n_hdrs].value = v;
  h->hdrs[h->n_hdrs].value_len = vn;
  h->n_hdrs++;
  if (ascii_ieq(p, name_len, "transfer-encoding")) h->has_te = 1;
  if (ascii_ieq(p, name_len, "content-length")) {
    if (h->has_len || !parse_length(v, vn, &h->content_len)) return 400;
    h->has_len = 1;
  }
  if (ascii_ieq(p, name_len, "content-type") && h->type == NULL) {
    h->type = v;
    h->type_len = vn;
  }
  return 0;
}

int serve_http_parse_head(const char *buf, size_t head_len, ServeHead *h) {
  memset(h, 0, sizeof *h);
  size_t line = find_crlf(buf, head_len);
  if (line == head_len || head_len < line + 4) return 400;
  int st = parse_request_line(buf, line, h);
  const char *p = buf + line + 2;
  const char *stop = buf + head_len - 2;
  while (st == 0 && p < stop) {
    size_t n = find_crlf(p, (size_t)(stop - p) + 2);
    st = parse_header(p, n, h);
    p += n + 2;
  }
  if (st != 0) return st;
  X402HeaderPick pick = x402_select_payment_header(h->hdrs, h->n_hdrs, &h->sig, &h->sig_len);
  if (pick == X402_HDR_DUP) return 400;
  return 0;
}

int serve_http_type_is_json(const ServeHead *h) {
  static const char want[] = "application/json";
  size_t wn = sizeof want - 1;
  if (h->type == NULL || h->type_len < wn || !ascii_ieq(h->type, wn, want)) return 0;
  while (wn < h->type_len && (h->type[wn] == ' ' || h->type[wn] == '\t')) wn++;
  return wn == h->type_len || h->type[wn] == ';';
}

char *serve_http_read_body(int fd, size_t content_len, const char *rest, size_t rest_len, long long deadline,
                           int *out_status) {
  size_t have = rest_len < content_len ? rest_len : content_len;
  char *body = malloc(content_len + 2);
  *out_status = 500;
  if (body == NULL) return NULL;
  if (have > 0) memcpy(body, rest, have);
  while (have < content_len) {
    long got = serve_read_some(fd, body + have, content_len - have, deadline);
    if (got <= 0) {
      *out_status = got == 0 ? 400 : -1;
      free(body);
      return NULL;
    }
    have += (size_t)got;
  }
  return body;
}

void serve_http_drain(int fd) {
  char buf[4096];
  size_t total = 0;
  long long deadline = serve_now_ms() + DRAIN_TIMEOUT_MS;
  long got = 1;
  (void)shutdown(fd, SHUT_WR);
  while (got > 0 && total < DRAIN_MAX_BYTES) {
    got = serve_read_some(fd, buf, sizeof buf, deadline);
    total += got > 0 ? (size_t)got : 0;
  }
}
