/* HTTP/1.1 subset, framing limits, JSON body normalization and count log
   formatting for `langc-serve` (S17b; Q-S17-1, Q-S17-8, Q-S17-11).
   Depends only on libc, POSIX, mcp.h constants and x402.h header types. */
#ifndef PONTOON_SERVE_HTTP_H
#define PONTOON_SERVE_HTTP_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "mcp.h"
#include "x402.h"

/* The version text of `GET /health`. */
#define SERVE_VERSION "S17"
/* Longest request line without CRLF (longer gives 414). */
#define SERVE_LINE_MAX ((size_t)2048)
/* Largest request head including final CRLFCRLF (larger gives 431). */
#define SERVE_HEAD_MAX ((size_t)16384)
#define SERVE_HEADER_COUNT_MAX 64
/* Largest request body on /mcp and on /v1/tools/<tool> (larger gives 413). */
#define SERVE_MCP_BODY_MAX MCP_LINE_MAX_BYTES
#define SERVE_TOOL_BODY_MAX (MCP_LINE_MAX_BYTES - 256)
/* Largest tool reply body including Base64 output files (8 MiB, Q-S17-11 (a)). */
#define SERVE_REPLY_MAX ((size_t)8 << 20)
/* Read and write deadline for one HTTP connection, in ms. */
#define SERVE_IO_TIMEOUT_MS 10000
/* Longest --public-url value. */
#define SERVE_URL_MAX ((size_t)512)

typedef struct {
  char method[16];
  char target[SERVE_LINE_MAX + 1];
  int has_len;
  int has_te;
  size_t content_len;
  const char *type;
  size_t type_len;
  X402Header hdrs[SERVE_HEADER_COUNT_MAX];
  size_t n_hdrs;
  const char *sig;
  size_t sig_len;
} ServeHead;

long long serve_now_ms(void);
int serve_wait_fd(int fd, short events, long long deadline);
long serve_read_some(int fd, char *dst, size_t cap, long long deadline);
int serve_write_all(int fd, const char *p, size_t n, long long deadline);

const char *serve_http_reason(int status);
/* Reads the head into BUF (SERVE_HEAD_MAX bytes). Returns 0 on success,
   an HTTP error status (400, 414, 431), or -1 when no reply should be sent. */
int serve_http_read_head(int fd, char *buf, size_t *len, size_t *head_len, long long deadline);
/* Parses request line and headers in BUF[0..HEAD_LEN). Returns 0 or an
   HTTP error status (400, 431, 505). Duplicate PAYMENT-SIGNATURE gives 400. */
int serve_http_parse_head(const char *buf, size_t head_len, ServeHead *h);
int serve_http_type_is_json(const ServeHead *h);
/* Reads CONTENT_LEN body bytes into a heap buffer with 2 spare bytes.
   On failure returns NULL and sets *OUT_STATUS (400, 500, or -1 for timeout). */
char *serve_http_read_body(int fd, size_t content_len, const char *rest, size_t rest_len, long long deadline,
                           int *out_status);
int serve_http_reply(int fd, int status, const char *extra, const char *body, size_t n, int io_timeout_ms);
int serve_http_reply_error(int fd, int status, const char *extra, const char *msg, int io_timeout_ms);
void serve_http_drain(int fd);

/* Folds CR/LF outside JSON strings to spaces and turns CR/LF inside strings
   into 0x01 (which json_parse refuses). Returns 0 when N is 0, BUF contains
   NUL, or BUF is blank. */
int serve_normalize_json(char *buf, size_t n);

/* Appends one 7-column tab-separated count log row (cents column 7) and
   flushes OUT. Returns 1 on success, 0 on write error. */
int serve_count_line(FILE *out, unsigned long seq, const char *method, const char *route, const char *tool,
                     int http_status, const char *x402_state, uint64_t cents);

#endif
