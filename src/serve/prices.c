/* See prices.h. Runs `pontoond replay --json` as a bounded child process
   (pipe, 64 KiB stdout cap, 10 s deadline) and validates governance.next.prices
   per Q-S17-4 (a) and Q-S17-10 (a). */
#if defined(__APPLE__)
#define _DARWIN_C_SOURCE
#else
#define _POSIX_C_SOURCE 200809L
#endif

#include "prices.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "jsonin.h"

#define PRICES_ARENA_BYTES ((size_t)4 << 20)

static void set_err(char *err, size_t err_cap, const char *msg) {
  if (err != NULL && err_cap > 0) {
    snprintf(err, err_cap, "%s", msg != NULL ? msg : "error");
  }
}

static long long now_ms(void) {
  struct timeval tv;
  gettimeofday(&tv, NULL);
  return (long long)tv.tv_sec * 1000LL + (long long)(tv.tv_usec / 1000);
}

static int parse_cent_num(const JsonValue *v, uint64_t *out) {
  const char *s;
  size_t i;
  uint64_t acc = 0;
  if (v == NULL || v->kind != JSON_NUMBER || v->text == NULL || v->text[0] == '\0') {
    return 0;
  }
  s = v->text;
  for (i = 0; s[i] != '\0'; i++) {
    unsigned char ch = (unsigned char)s[i];
    if (ch < '0' || ch > '9') {
      return 0;
    }
    if (acc > 1000u) {
      return 0;
    }
    acc = acc * 10u + (uint64_t)(ch - '0');
  }
  if (acc < (uint64_t)X402_CENTS_MIN || acc > (uint64_t)X402_CENTS_MAX) {
    return 0;
  }
  *out = acc;
  return 1;
}

int prices_parse_replay_json(const char *json, size_t len, X402Prices *out, char *err, size_t err_cap) {
  Arena arena;
  Diag diag;
  JsonValue root;
  const JsonValue *verdict;
  const JsonValue *gov;
  const JsonValue *next;
  const JsonValue *arr;
  const JsonValue *item;
  X402Prices parsed;
  size_t i;
  if (out == NULL) {
    set_err(err, err_cap, "null output");
    return 0;
  }
  memset(out, 0, sizeof *out);
  memset(&parsed, 0, sizeof parsed);
  if (json == NULL || len == 0 || len > PRICES_JSON_MAX) {
    set_err(err, err_cap, "bad replay json size");
    return 0;
  }
  arena_init(&arena, PRICES_ARENA_BYTES);
  diag_init(&diag);
  if (!json_parse(&arena, json, len, &root, &diag) || root.kind != JSON_OBJECT) {
    arena_release(&arena);
    set_err(err, err_cap, "invalid replay json");
    return 0;
  }
  verdict = json_member(&root, "verdict");
  if (verdict == NULL || verdict->kind != JSON_STRING || verdict->text == NULL ||
      strcmp(verdict->text, "accept") != 0) {
    const char *why = json_get_string(json_member(&root, "reason"));
    if (why != NULL && why[0] != '\0' && err != NULL && err_cap > 0) {
      snprintf(err, err_cap, "replay verdict rejected: %s", why);
    } else {
      set_err(err, err_cap, "replay verdict is not accept");
    }
    arena_release(&arena);
    return 0;
  }
  gov = json_member(&root, "governance");
  if (gov == NULL || gov->kind != JSON_OBJECT) {
    arena_release(&arena);
    set_err(err, err_cap, "missing governance object");
    return 0;
  }
  /* Q-S17-10 (a): read governance.next.prices (genesis when amendments == 0,
     active amended prices after any accepted amendment). */
  next = json_member(gov, "next");
  if (next == NULL || next->kind != JSON_OBJECT) {
    arena_release(&arena);
    set_err(err, err_cap, "missing governance.next object");
    return 0;
  }
  arr = json_member(next, "prices");
  if (arr == NULL || arr->kind != JSON_ARRAY) {
    arena_release(&arena);
    set_err(err, err_cap, "missing governance.next.prices array");
    return 0;
  }
  if (arr->count != X402_TIER_COUNT) {
    arena_release(&arena);
    set_err(err, err_cap, "prices array must have exactly 3 entries");
    return 0;
  }
  item = arr->first;
  for (i = 0; i < X402_TIER_COUNT; i++) {
    if (item == NULL || !parse_cent_num(item, &parsed.cents[i])) {
      arena_release(&arena);
      set_err(err, err_cap, "price entry out of range 1..20");
      return 0;
    }
    item = item->next;
  }
  arena_release(&arena);
  *out = parsed;
  return 1;
}

typedef enum {
  READ_OK,
  READ_TOO_LARGE,
  READ_TIMEOUT,
  READ_IO_ERR
} ReadStatus;

/* Reads FD until EOF, cap exceeded, or deadline reached. BUF has room for
   CAP + 1 bytes. */
static ReadStatus read_fd_capped(int fd, char *buf, size_t cap, size_t *out_len, int timeout_ms) {
  long long deadline = now_ms() + (long long)timeout_ms;
  size_t len = 0;
  *out_len = 0;
  for (;;) {
    long long rem = deadline - now_ms();
    struct pollfd p;
    int pr;
    char extra[64];
    ssize_t n;
    if (rem <= 0) {
      return READ_TIMEOUT;
    }
    p.fd = fd;
    p.events = POLLIN;
    p.revents = 0;
    pr = poll(&p, 1, rem > 1000 ? 1000 : (int)rem);
    if (pr < 0) {
      if (errno == EINTR) {
        continue;
      }
      return READ_IO_ERR;
    }
    if (pr == 0) {
      continue;
    }
    if (len < cap) {
      n = read(fd, buf + len, cap - len);
    } else {
      n = read(fd, extra, sizeof extra);
    }
    if (n < 0) {
      if (errno == EINTR) {
        continue;
      }
      return READ_IO_ERR;
    }
    if (n == 0) {
      buf[len] = '\0';
      *out_len = len;
      return READ_OK;
    }
    if (len >= cap) {
      return READ_TOO_LARGE;
    }
    len += (size_t)n;
  }
}

static int wait_child_bounded(pid_t pid, int timeout_ms, int *status_out) {
  long long deadline = now_ms() + (long long)timeout_ms;
  for (;;) {
    pid_t r = waitpid(pid, status_out, WNOHANG);
    if (r == pid) {
      return 1;
    }
    if (r < 0) {
      if (errno == EINTR) {
        continue;
      }
      return 0;
    }
    if (now_ms() >= deadline) {
      return 0;
    }
    {
      struct timespec ts;
      ts.tv_sec = 0;
      ts.tv_nsec = 10000000L;
      nanosleep(&ts, NULL);
    }
  }
}

int prices_load(const char *pontoond_path, const char *module_path, const char *log_path, X402Prices *out, char *err,
                size_t err_cap) {
  int pfd[2];
  pid_t pid;
  char *buf;
  size_t len = 0;
  ReadStatus rs;
  int st = 0;
  int waited = 0;
  if (out == NULL) {
    set_err(err, err_cap, "null output");
    return 0;
  }
  memset(out, 0, sizeof *out);
  if (pontoond_path == NULL || pontoond_path[0] == '\0' || module_path == NULL || module_path[0] == '\0' ||
      log_path == NULL || log_path[0] == '\0') {
    set_err(err, err_cap, "missing price loader path");
    return 0;
  }
  buf = (char *)malloc(PRICES_JSON_MAX + 1);
  if (buf == NULL) {
    set_err(err, err_cap, "out of memory");
    return 0;
  }
  if (pipe(pfd) != 0) {
    free(buf);
    set_err(err, err_cap, "pipe failed");
    return 0;
  }
  pid = fork();
  if (pid < 0) {
    close(pfd[0]);
    close(pfd[1]);
    free(buf);
    set_err(err, err_cap, "fork failed");
    return 0;
  }
  if (pid == 0) {
    int devnull;
    char *argv[6];
    close(pfd[0]);
    if (dup2(pfd[1], STDOUT_FILENO) < 0) {
      _exit(126);
    }
    close(pfd[1]);
    devnull = open("/dev/null", O_RDWR);
    if (devnull >= 0) {
      (void)dup2(devnull, STDIN_FILENO);
      (void)dup2(devnull, STDERR_FILENO);
      if (devnull > STDERR_FILENO) {
        close(devnull);
      }
    }
    argv[0] = (char *)pontoond_path;
    argv[1] = (char *)"replay";
    argv[2] = (char *)"--json";
    argv[3] = (char *)module_path;
    argv[4] = (char *)log_path;
    argv[5] = NULL;
    execv(pontoond_path, argv);
    _exit(127);
  }
  close(pfd[1]);
  rs = read_fd_capped(pfd[0], buf, PRICES_JSON_MAX, &len, PRICES_TIMEOUT_MS);
  close(pfd[0]);
  if (rs != READ_OK) {
    kill(pid, SIGKILL);
    (void)waitpid(pid, &st, 0);
    free(buf);
    switch (rs) {
      case READ_OK:
        break;
      case READ_TOO_LARGE:
        set_err(err, err_cap, "pontoond replay output too large");
        break;
      case READ_TIMEOUT:
        set_err(err, err_cap, "pontoond replay timed out");
        break;
      case READ_IO_ERR:
        set_err(err, err_cap, "pontoond replay pipe read failed");
        break;
    }
    return 0;
  }
  waited = wait_child_bounded(pid, 2000, &st);
  if (!waited) {
    kill(pid, SIGKILL);
    (void)waitpid(pid, &st, 0);
    free(buf);
    set_err(err, err_cap, "pontoond replay did not exit");
    return 0;
  }
  if (!WIFEXITED(st) || WEXITSTATUS(st) != 0) {
    /* Try parsing a structured rejection reason if JSON was printed on exit 1. */
    if (len > 0 && WIFEXITED(st) && WEXITSTATUS(st) == 1) {
      X402Prices dummy;
      (void)prices_parse_replay_json(buf, len, &dummy, err, err_cap);
    } else if (err != NULL && err_cap > 0) {
      snprintf(err, err_cap, "pontoond replay failed (status %d)", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
    }
    free(buf);
    return 0;
  }
  if (!prices_parse_replay_json(buf, len, out, err, err_cap)) {
    free(buf);
    return 0;
  }
  free(buf);
  return 1;
}

typedef struct {
  uint64_t dev;
  uint64_t ino;
  uint64_t size;
  int64_t mtime_sec;
  int64_t mtime_nsec;
} LogMeta;

static int stat_log(const char *path, LogMeta *m) {
  struct stat st;
  if (path == NULL || stat(path, &st) != 0) {
    return 0;
  }
  m->dev = (uint64_t)st.st_dev;
  m->ino = (uint64_t)st.st_ino;
  m->size = (uint64_t)st.st_size;
#if defined(__APPLE__)
  m->mtime_sec = (int64_t)st.st_mtimespec.tv_sec;
  m->mtime_nsec = (int64_t)st.st_mtimespec.tv_nsec;
#else
  m->mtime_sec = (int64_t)st.st_mtim.tv_sec;
  m->mtime_nsec = (int64_t)st.st_mtim.tv_nsec;
#endif
  return 1;
}

static int copy_path(char dst[PRICES_PATH_MAX], const char *src) {
  size_t n;
  if (src == NULL || src[0] == '\0') {
    return 0;
  }
  n = strlen(src);
  if (n >= PRICES_PATH_MAX) {
    return 0;
  }
  memcpy(dst, src, n + 1);
  return 1;
}

static void store_meta(PricesCache *c, const LogMeta *m) {
  c->stat_dev = m->dev;
  c->stat_ino = m->ino;
  c->stat_size = m->size;
  c->stat_mtime_sec = m->mtime_sec;
  c->stat_mtime_nsec = m->mtime_nsec;
  c->has_stat = 1;
}

static int meta_eq(const PricesCache *c, const LogMeta *m) {
  return c->has_stat && c->stat_dev == m->dev && c->stat_ino == m->ino && c->stat_size == m->size &&
         c->stat_mtime_sec == m->mtime_sec && c->stat_mtime_nsec == m->mtime_nsec;
}

int prices_cache_init(PricesCache *c, const char *pontoond_path, const char *module_path, const char *log_path,
                      char *err, size_t err_cap) {
  LogMeta m;
  if (c == NULL) {
    set_err(err, err_cap, "null cache");
    return 0;
  }
  memset(c, 0, sizeof *c);
  if (!copy_path(c->pontoond_path, pontoond_path) || !copy_path(c->module_path, module_path) ||
      !copy_path(c->log_path, log_path)) {
    set_err(err, err_cap, "invalid price cache path");
    return 0;
  }
  if (!stat_log(c->log_path, &m)) {
    set_err(err, err_cap, "cannot stat price log");
    return 0;
  }
  c->reloads++;
  if (!prices_load(c->pontoond_path, c->module_path, c->log_path, &c->prices, err, err_cap)) {
    c->valid = 0;
    c->has_stat = 0;
    return 0;
  }
  store_meta(c, &m);
  c->valid = 1;
  return 1;
}

int prices_cache_refresh(PricesCache *c, char *err, size_t err_cap) {
  LogMeta m;
  X402Prices fresh;
  if (c == NULL) {
    set_err(err, err_cap, "null cache");
    return 0;
  }
  if (!stat_log(c->log_path, &m)) {
    c->valid = 0;
    c->has_stat = 0;
    memset(&c->prices, 0, sizeof c->prices);
    set_err(err, err_cap, "cannot stat price log");
    return 0;
  }
  if (c->valid && meta_eq(c, &m)) {
    return 1;
  }
  c->reloads++;
  if (!prices_load(c->pontoond_path, c->module_path, c->log_path, &fresh, err, err_cap)) {
    c->valid = 0;
    c->has_stat = 0;
    memset(&c->prices, 0, sizeof c->prices);
    return 0;
  }
  c->prices = fresh;
  store_meta(c, &m);
  c->valid = 1;
  return 1;
}
