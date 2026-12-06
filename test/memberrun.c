/* S15c multi-process launcher and refusal harness for `pontoond member`.
 * Modes:
 *   memberrun run PONTOOND MODULE TIMEOUT_MS ALARM_S [--trace PREFIX] PLAN0 PLAN1 [...]
 *   memberrun fault close|timeout|cap|bad-hello|bad-round|bad-done-round|bad-abort PONTOOND MODULE PLAN TIMEOUT_MS
 *   memberrun cli-peer PONTOOND MODULE TIMEOUT_MS PLAN0 PLAN1 */
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

enum { MAX_N = 5u, BUF_CAP = 8192u, FRAME_CAP = 16777216u };
static const uint64_t HELLO_MAGIC = 0x504E544E4D454D31ULL;

static void put_be32(unsigned char *p, uint32_t v) {
  p[0] = (unsigned char)((v >> 24) & 0xFFu); p[1] = (unsigned char)((v >> 16) & 0xFFu);
  p[2] = (unsigned char)((v >> 8) & 0xFFu); p[3] = (unsigned char)(v & 0xFFu);
}

static uint32_t get_be32(const unsigned char *p) {
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
         ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static void put_be64(unsigned char *p, uint64_t v) {
  p[0] = (unsigned char)((v >> 56) & 0xFFu); p[1] = (unsigned char)((v >> 48) & 0xFFu);
  p[2] = (unsigned char)((v >> 40) & 0xFFu); p[3] = (unsigned char)((v >> 32) & 0xFFu);
  p[4] = (unsigned char)((v >> 24) & 0xFFu); p[5] = (unsigned char)((v >> 16) & 0xFFu);
  p[6] = (unsigned char)((v >> 8) & 0xFFu); p[7] = (unsigned char)(v & 0xFFu);
}

static int write_all(int fd, const unsigned char *b, size_t n) {
  size_t off = 0u;
  while (off < n) {
    ssize_t k = write(fd, b + off, n - off);
    if (k < 0 && errno == EINTR) continue;
    if (k <= 0) return 0;
    off += (size_t)k;
  }
  return 1;
}

static int read_line_fd(int fd, char *buf, size_t cap, int timeout_ms) {
  size_t len = 0u;
  if (cap == 0u) return 0;
  buf[0] = '\0';
  while (len + 1u < cap) {
    struct pollfd pf;
    int prc;
    ssize_t k;
    pf.fd = fd; pf.events = POLLIN; pf.revents = 0;
    prc = poll(&pf, 1, timeout_ms);
    if (prc < 0 && errno == EINTR) continue;
    if (prc <= 0) { buf[len] = '\0'; return 0; }
    k = read(fd, buf + len, 1u);
    if (k < 0 && errno == EINTR) continue;
    if (k <= 0) break;
    if (buf[len] == '\n') { buf[len] = '\0'; return 1; }
    len++;
  }
  buf[len] = '\0';
  return len > 0u;
}

static void trim_line(char *s) {
  size_t n = strlen(s), i;
  while (n > 0u && (s[n - 1u] == '\n' || s[n - 1u] == '\r')) s[--n] = '\0';
  for (i = 0u; i < n; i++) if (s[i] == '\n' || s[i] == '\r') s[i] = ';';
}

static void reap_procs(pid_t *pids, int *in_w, int *fds, uint32_t np, uint32_t nf) {
  uint32_t i;
  for (i = 0u; i < np; i++) {
    if (in_w != NULL && in_w[i] >= 0) { close(in_w[i]); in_w[i] = -1; }
  }
  for (i = 0u; i < nf; i++) {
    if (fds != NULL && fds[i] >= 0) { close(fds[i]); fds[i] = -1; }
  }
  for (i = 0u; i < np; i++) {
    if (pids[i] > 0) (void)kill(pids[i], SIGTERM);
  }
  for (i = 0u; i < np; i++) {
    if (pids[i] > 0) {
      int st = 0;
      while (waitpid(pids[i], &st, 0) < 0 && errno == EINTR) {}
      pids[i] = -1;
    }
  }
}

static int spawn_member(const char *pontoond, const char *mod, const char *plan,
                        uint32_t id, uint32_t n, const char *timeout_s,
                        const char *trace_path, const char *peer_arg,
                        pid_t *pid_out, int *in_w, int *out_r, int *err_r) {
  int pin[2], pout[2], perr[2];
  pid_t pid;
  if (pipe(pin) != 0) return 0;
  if (pipe(pout) != 0) { close(pin[0]); close(pin[1]); return 0; }
  if (pipe(perr) != 0) { close(pin[0]); close(pin[1]); close(pout[0]); close(pout[1]); return 0; }
  fflush(stdout); fflush(stderr);
  pid = fork();
  if (pid < 0) {
    close(pin[0]); close(pin[1]); close(pout[0]); close(pout[1]); close(perr[0]); close(perr[1]);
    return 0;
  }
  if (pid == 0) {
    char id_s[16], n_s[16];
    char *av[22];
    int k = 0;
    dup2(pin[0], 0); dup2(pout[1], 1); dup2(perr[1], 2);
    close(pin[0]); close(pin[1]); close(pout[0]); close(pout[1]); close(perr[0]); close(perr[1]);
    snprintf(id_s, sizeof id_s, "%u", (unsigned)id);
    snprintf(n_s, sizeof n_s, "%u", (unsigned)n);
    av[k++] = (char *)pontoond;
    av[k++] = (char *)"member";
    av[k++] = (char *)mod;
    av[k++] = (char *)plan;
    av[k++] = (char *)"--id"; av[k++] = id_s;
    av[k++] = (char *)"--n"; av[k++] = n_s;
    av[k++] = (char *)"--bind"; av[k++] = (char *)"127.0.0.1:0";
    av[k++] = (char *)"--timeout-ms"; av[k++] = (char *)timeout_s;
    if (trace_path != NULL) { av[k++] = (char *)"--trace"; av[k++] = (char *)trace_path; }
    if (peer_arg != NULL) { av[k++] = (char *)"--peer"; av[k++] = (char *)peer_arg; }
    av[k] = NULL;
    execv(pontoond, av);
    _exit(127);
  }
  close(pin[0]); close(pout[1]); close(perr[1]);
  *pid_out = pid; *in_w = pin[1]; *out_r = pout[0]; *err_r = perr[0];
  return 1;
}

static void drain_fds(int *fds, char bufs[][BUF_CAP], size_t *lens, uint32_t count) {
  for (;;) {
    struct pollfd pf[2 * MAX_N];
    uint32_t map[2 * MAX_N], k = 0u, i;
    int prc;
    for (i = 0u; i < count; i++) {
      if (fds[i] >= 0) { pf[k].fd = fds[i]; pf[k].events = POLLIN; pf[k].revents = 0; map[k++] = i; }
    }
    if (k == 0u) break;
    prc = poll(pf, (nfds_t)k, 1000);
    if (prc < 0 && errno == EINTR) continue;
    if (prc <= 0) continue;
    for (i = 0u; i < k; i++) {
      uint32_t idx = map[i];
      if ((pf[i].revents & (POLLIN | POLLHUP | POLLERR)) != 0) {
        char tmp[512];
        ssize_t r = read(fds[idx], tmp, sizeof tmp);
        if (r <= 0) {
          close(fds[idx]); fds[idx] = -1;
        } else {
          size_t space = (BUF_CAP - 1u) - lens[idx];
          size_t take = (size_t)r < space ? (size_t)r : space;
          if (take > 0u) { memcpy(bufs[idx] + lens[idx], tmp, take); lens[idx] += take; }
          bufs[idx][lens[idx]] = '\0';
        }
      }
    }
  }
}

static int cmd_run(int argc, char **argv) {
  const char *pontoond, *mod, *timeout_s, *trace_pref = NULL;
  unsigned int alarm_s;
  int idx = 6;
  uint32_t n, i, j;
  pid_t pids[MAX_N];
  int in_w[MAX_N], fds[2 * MAX_N];
  uint16_t ports[MAX_N];
  char bufs[2 * MAX_N][BUF_CAP];
  size_t lens[2 * MAX_N];
  char tpaths[MAX_N][512];
  int exits[MAX_N], all_zero = 1, all_ref = 1, any_err = 0, out_match = 1;

  if (argc < 8) {
    fputs("usage: memberrun run PONTOOND MODULE TIMEOUT_MS ALARM_S [--trace PREFIX] PLAN0 PLAN1 [...]\n", stderr);
    return 2;
  }
  pontoond = argv[2]; mod = argv[3]; timeout_s = argv[4];
  alarm_s = (unsigned int)strtoul(argv[5], NULL, 10);
  if (idx + 1 < argc && strcmp(argv[idx], "--trace") == 0) {
    trace_pref = argv[idx + 1];
    idx += 2;
  }
  if (argc <= idx) return 2;
  n = (uint32_t)(argc - idx);
  if (n < 2u || n > MAX_N) return 2;
  if (alarm_s > 0u) alarm(alarm_s);
  signal(SIGPIPE, SIG_IGN);
  memset(bufs, 0, sizeof bufs); memset(lens, 0, sizeof lens);
  for (i = 0u; i < n; i++) { pids[i] = -1; in_w[i] = -1; fds[2u * i] = -1; fds[2u * i + 1u] = -1; }

  for (i = 0u; i < n; i++) {
    const char *tp = NULL;
    if (trace_pref != NULL) {
      snprintf(tpaths[i], sizeof tpaths[i], "%s.%u.trace", trace_pref, (unsigned)i);
      tp = tpaths[i];
    }
    if (!spawn_member(pontoond, mod, argv[idx + (int)i], i, n, timeout_s, tp, NULL,
                      &pids[i], &in_w[i], &fds[2u * i], &fds[2u * i + 1u])) {
      fputs("memberrun: spawn failed\n", stderr);
      reap_procs(pids, in_w, fds, n, 2u * n);
      return 2;
    }
  }
  for (i = 0u; i < n; i++) {
    char line[128] = {0};
    unsigned int p = 0u;
    if (!read_line_fd(fds[2u * i], line, sizeof line, 30000) ||
        sscanf(line, "port %u", &p) != 1 || p == 0u || p > 65535u) {
      fprintf(stderr, "memberrun: bad port line from %u: '%s'\n", (unsigned)i, line);
      reap_procs(pids, in_w, fds, n, 2u * n);
      return 2;
    }
    ports[i] = (uint16_t)p;
  }
  for (i = 0u; i < n; i++) {
    char tbl[512];
    int pos = 0;
    for (j = 0u; j < n; j++) {
      if (j == i) continue;
      pos += snprintf(tbl + pos, sizeof tbl - (size_t)pos, "%u 127.0.0.1:%u\n", (unsigned)j, (unsigned)ports[j]);
    }
    pos += snprintf(tbl + pos, sizeof tbl - (size_t)pos, "go\n");
    (void)write_all(in_w[i], (const unsigned char *)tbl, (size_t)pos);
    close(in_w[i]); in_w[i] = -1;
  }

  drain_fds(fds, bufs, lens, 2u * n);
  for (i = 0u; i < n; i++) {
    int st = 0;
    if (waitpid(pids[i], &st, 0) != pids[i] || !WIFEXITED(st)) exits[i] = 2;
    else exits[i] = WEXITSTATUS(st);
    trim_line(bufs[2u * i]);
    trim_line(bufs[2u * i + 1u]);
    printf("member %u exit=%d out=%s err=%s\n", (unsigned)i, exits[i],
           bufs[2u * i][0] ? bufs[2u * i] : "-",
           bufs[2u * i + 1u][0] ? bufs[2u * i + 1u] : "-");
    if (exits[i] != 0) all_zero = 0;
    if (exits[i] != 1) all_ref = 0;
    if (exits[i] >= 2) any_err = 1;
    if (exits[i] == 0 && (strncmp(bufs[2u * i], "out ", 4u) != 0 || strcmp(bufs[2u * i], bufs[0]) != 0)) {
      out_match = 0;
    }
  }
  if (all_zero) return out_match ? 0 : 2;
  if (any_err) return 2;
  return all_ref ? 1 : 2;
}

static int send_raw_frame(int fd, uint8_t kind, uint32_t rnd, const uint64_t *w, size_t nw) {
  unsigned char buf[64];
  size_t blen = 5u + 8u * nw, i;
  if (4u + blen > sizeof buf) return 0;
  put_be32(buf, (uint32_t)blen);
  buf[4] = kind;
  put_be32(buf + 5, rnd);
  for (i = 0u; i < nw; i++) put_be64(buf + 9u + 8u * i, w[i]);
  return write_all(fd, buf, 4u + blen);
}

static int recv_exact(int fd, unsigned char *b, size_t n, int ms) {
  size_t off = 0u;
  while (off < n) {
    struct pollfd pf;
    int prc;
    ssize_t k;
    pf.fd = fd; pf.events = POLLIN; pf.revents = 0;
    prc = poll(&pf, 1, ms);
    if (prc < 0 && errno == EINTR) continue;
    if (prc <= 0) return 0;
    k = recv(fd, b + off, n - off, 0);
    if (k < 0 && errno == EINTR) continue;
    if (k <= 0) return 0;
    off += (size_t)k;
  }
  return 1;
}

static int cmd_fault(int argc, char **argv) {
  const char *mode, *pontoond, *mod, *plan, *timeout_s;
  pid_t pid = -1;
  int in_w = -1, fds[2] = {-1, -1}, sfd = -1, st = 0, code;
  char line[128] = {0}, tbl[128], bufs[2][BUF_CAP];
  size_t lens[2] = {0u, 0u};
  unsigned int p = 0u;
  struct sockaddr_in a;
  uint64_t hello[4];

  if (argc != 7) {
    fputs("usage: memberrun fault close|timeout|cap|bad-hello|bad-round|bad-done-round|bad-abort PONTOOND MODULE PLAN TIMEOUT_MS\n", stderr);
    return 2;
  }
  mode = argv[2]; pontoond = argv[3]; mod = argv[4]; plan = argv[5]; timeout_s = argv[6];
  alarm(60);
  signal(SIGPIPE, SIG_IGN);
  memset(bufs, 0, sizeof bufs);

  if (!spawn_member(pontoond, mod, plan, 0u, 2u, timeout_s, NULL, NULL, &pid, &in_w, &fds[0], &fds[1])) return 2;
  if (!read_line_fd(fds[0], line, sizeof line, 30000) || sscanf(line, "port %u", &p) != 1 || p == 0u || p > 65535u) {
    reap_procs(&pid, &in_w, fds, 1u, 2u); return 2;
  }
  snprintf(tbl, sizeof tbl, "1 127.0.0.1:1\ngo\n");
  (void)write_all(in_w, (const unsigned char *)tbl, strlen(tbl));
  close(in_w); in_w = -1;

  sfd = socket(AF_INET, SOCK_STREAM, 0);
  if (sfd < 0) { reap_procs(&pid, &in_w, fds, 1u, 2u); return 2; }
  memset(&a, 0, sizeof a);
  a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); a.sin_port = htons((uint16_t)p);
  if (connect(sfd, (struct sockaddr *)&a, sizeof a) != 0) { close(sfd); reap_procs(&pid, &in_w, fds, 1u, 2u); return 2; }

  hello[0] = (strcmp(mode, "bad-hello") == 0) ? 0xDEADBEEFULL : HELLO_MAGIC;
  hello[1] = 1ULL; hello[2] = 1ULL; hello[3] = 2ULL;
  (void)send_raw_frame(sfd, 0u, 0u, hello, 4u);

  if (strcmp(mode, "bad-hello") != 0) {
    unsigned char h[4], body[64];
    uint32_t blen;
    if (!recv_exact(sfd, h, 4u, 5000)) { close(sfd); reap_procs(&pid, &in_w, fds, 1u, 2u); return 2; }
    blen = get_be32(h);
    if (blen > sizeof body || !recv_exact(sfd, body, (size_t)blen, 5000)) { close(sfd); reap_procs(&pid, &in_w, fds, 1u, 2u); return 2; }
    if (strcmp(mode, "close") == 0) {
      unsigned char part[9];
      put_be32(part, 21u); part[4] = 1u; put_be32(part + 5, 1u);
      (void)write_all(sfd, part, sizeof part);
      close(sfd); sfd = -1;
    } else if (strcmp(mode, "cap") == 0) {
      unsigned char over[4];
      put_be32(over, (uint32_t)FRAME_CAP + 1u);
      (void)write_all(sfd, over, sizeof over);
    } else if (strcmp(mode, "bad-round") == 0) {
      uint64_t w = 42ULL;
      (void)send_raw_frame(sfd, 1u, 99u, &w, 1u);
    } else if (strcmp(mode, "bad-done-round") == 0) {
      uint64_t w = 42ULL;
      unsigned char dh[9];
      (void)send_raw_frame(sfd, 1u, 1u, &w, 1u);
      if (!recv_exact(sfd, dh, 9u, 5000)) { close(sfd); reap_procs(&pid, &in_w, fds, 1u, 2u); return 2; }
      (void)send_raw_frame(sfd, 3u, 0u, NULL, 0u);
    } else if (strcmp(mode, "bad-abort") == 0) {
      (void)send_raw_frame(sfd, 2u, 0u, NULL, 0u);
    } else if (strcmp(mode, "timeout") == 0) {
      /* Stall without sending until member times out. */
    } else {
      close(sfd); reap_procs(&pid, &in_w, fds, 1u, 2u); return 2;
    }
  }

  drain_fds(fds, bufs, lens, 2u);
  if (sfd >= 0) close(sfd);
  if (waitpid(pid, &st, 0) != pid || !WIFEXITED(st)) return 2;
  code = WEXITSTATUS(st);
  trim_line(bufs[0]); trim_line(bufs[1]);
  printf("fault %s exit=%d err=%s\n", mode, code, bufs[1][0] ? bufs[1] : "-");
  return code;
}

static int cmd_cli_peer(int argc, char **argv) {
  pid_t pids[2] = {-1, -1}; int in_w[2] = {-1, -1}, fds[4] = {-1, -1, -1, -1}, st0 = 0, st1 = 0, c0, c1;
  char line[128] = {0}, tbl[64], peer_s[64], bufs[4][BUF_CAP]; size_t lens[4] = {0u, 0u, 0u, 0u};
  unsigned int p0 = 0u;
  if (argc != 7) return 2;
  alarm(30); signal(SIGPIPE, SIG_IGN); memset(bufs, 0, sizeof bufs);
  if (!spawn_member(argv[2], argv[3], argv[5], 0u, 2u, argv[4], NULL, NULL, &pids[0], &in_w[0], &fds[0], &fds[1])) return 2;
  if (!read_line_fd(fds[0], line, sizeof line, 30000) || sscanf(line, "port %u", &p0) != 1 || p0 == 0u || p0 > 65535u) {
    reap_procs(pids, in_w, fds, 2u, 4u); return 2;
  }
  snprintf(tbl, sizeof tbl, "1 127.0.0.1:1\ngo\n");
  (void)write_all(in_w[0], (const unsigned char *)tbl, strlen(tbl)); close(in_w[0]); in_w[0] = -1;
  snprintf(peer_s, sizeof peer_s, "0=127.0.0.1:%u", p0);
  if (!spawn_member(argv[2], argv[3], argv[6], 1u, 2u, argv[4], NULL, peer_s, &pids[1], &in_w[1], &fds[2], &fds[3])) {
    reap_procs(pids, in_w, fds, 2u, 4u); return 2;
  }
  close(in_w[1]); in_w[1] = -1;
  drain_fds(fds, bufs, lens, 4u);
  c0 = (waitpid(pids[0], &st0, 0) == pids[0] && WIFEXITED(st0)) ? WEXITSTATUS(st0) : 2;
  c1 = (waitpid(pids[1], &st1, 0) == pids[1] && WIFEXITED(st1)) ? WEXITSTATUS(st1) : 2;
  trim_line(bufs[0]); trim_line(bufs[1]); trim_line(bufs[2]); trim_line(bufs[3]);
  printf("cli-peer exit0=%d exit1=%d out0=%s out1=%s err0=%s err1=%s\n", c0, c1,
         bufs[0][0] ? bufs[0] : "-", bufs[2][0] ? bufs[2] : "-",
         bufs[1][0] ? bufs[1] : "-", bufs[3][0] ? bufs[3] : "-");
  if (c0 >= 2 || c1 >= 2) return 2;
  return (c0 == 0 && c1 == 0 && bufs[1][0] == '\0' && bufs[3][0] == '\0' &&
          strncmp(bufs[0], "out ", 4u) == 0 && strcmp(bufs[0], bufs[2]) == 0) ? 0 : 1;
}

int main(int argc, char **argv) {
  if (argc >= 2 && strcmp(argv[1], "run") == 0) return cmd_run(argc, argv);
  if (argc >= 2 && strcmp(argv[1], "fault") == 0) return cmd_fault(argc, argv);
  if (argc >= 2 && strcmp(argv[1], "cli-peer") == 0) return cmd_cli_peer(argc, argv);
  fputs("usage: memberrun run ... | fault ... | cli-peer ...\n", stderr);
  return 2;
}
