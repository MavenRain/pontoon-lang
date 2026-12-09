#define _POSIX_C_SOURCE 200809L
/* Child process runner (`langc [--kit] mcp`) and per-request workspace file
   packer for `langc-serve` (S17b). Zero default: arms (guard g5). */
#include "child.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "b64.h"
#include "http.h"

static unsigned long workdir_seq = 0;

int serve_sibling_path(const char *argv0, const char *leaf, char *dst, size_t cap) {
  char found[SERVE_WORKDIR_MAX];
  if (argv0 == NULL || argv0[0] == '\0' || leaf == NULL || leaf[0] == '\0' || dst == NULL || cap == 0) return 0;
  dst[0] = '\0';
  const char *slash = strrchr(argv0, '/');
  if (slash == NULL) {
    const char *part = getenv("PATH");
    if (part == NULL) part = "/bin:/usr/bin";
    for (;;) {
      const char *end = strchr(part, ':');
      size_t len = end != NULL ? (size_t)(end - part) : strlen(part);
      if (len < sizeof found) {
        int n = snprintf(found, sizeof found, "%.*s/%s", len > 0 ? (int)len : 1, len > 0 ? part : ".", argv0);
        struct stat st;
        if (n > 0 && (size_t)n < sizeof found && access(found, X_OK) == 0 &&
            stat(found, &st) == 0 && S_ISREG(st.st_mode)) {
          argv0 = found;
          slash = strrchr(argv0, '/');
          break;
        }
      }
      if (end == NULL) return 0;
      part = end + 1;
    }
  }
  size_t dlen = (size_t)(slash - argv0) + 1;
  if (dlen >= cap) return 0;
  int n = snprintf(dst, cap, "%.*s%s", (int)dlen, argv0, leaf);
  return n > 0 && (size_t)n < cap;
}

int serve_workdir_make(const char *work_dir, char *out_dir, size_t cap) {
  if (work_dir == NULL || work_dir[0] == '\0' || out_dir == NULL || cap < 32) return 0;
  size_t wlen = strlen(work_dir);
  while (wlen > 1 && work_dir[wlen - 1] == '/') wlen--;
  long pid = (long)getpid();
  for (int attempt = 0; attempt < 64; attempt++) {
    workdir_seq++;
    int n = snprintf(out_dir, cap, "%.*s/pontoon-%ld-%lu", (int)wlen, work_dir, pid, workdir_seq);
    if (n <= 0 || (size_t)n >= cap) return 0;
    if (mkdir(out_dir, 0700) == 0) return 1;
    if (errno != EEXIST) return 0;
  }
  return 0;
}

void serve_workdir_clean(const char *dir) {
  if (dir == NULL || dir[0] == '\0') return;
  DIR *dp = opendir(dir);
  if (dp != NULL) {
    struct dirent *de;
    while ((de = readdir(dp)) != NULL) {
      if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
      char path[SERVE_WORKDIR_MAX + 256];
      int n = snprintf(path, sizeof path, "%s/%s", dir, de->d_name);
      if (n > 0 && (size_t)n < sizeof path) (void)unlink(path);
    }
    closedir(dp);
  }
  (void)rmdir(dir);
}

static void set_nonblock(int fd) {
  int flags = fcntl(fd, F_GETFL);
  if (flags >= 0) (void)fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

static void kill_and_reap(pid_t pid) {
  int st = 0;
  (void)kill(pid, SIGKILL);
  while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
}

int serve_child_run(const char *langc_path, int kit_mode, const char *req_line, size_t req_len, int timeout_ms,
                    size_t reply_cap, char **out_buf, size_t *out_len) {
  int in_pipe[2] = {-1, -1};
  int out_pipe[2] = {-1, -1};
  *out_buf = NULL;
  *out_len = 0;
  if (langc_path == NULL || req_line == NULL || req_len == 0 || timeout_ms <= 0 || reply_cap == 0) return 0;
  if (pipe(in_pipe) != 0) return 0;
  if (pipe(out_pipe) != 0) {
    close(in_pipe[0]);
    close(in_pipe[1]);
    return 0;
  }
  pid_t pid = fork();
  if (pid < 0) {
    close(in_pipe[0]);
    close(in_pipe[1]);
    close(out_pipe[0]);
    close(out_pipe[1]);
    return 0;
  }
  if (pid == 0) {
    int devnull = open("/dev/null", O_WRONLY);
    (void)dup2(in_pipe[0], STDIN_FILENO);
    (void)dup2(out_pipe[1], STDOUT_FILENO);
    if (devnull >= 0) {
      (void)dup2(devnull, STDERR_FILENO);
      close(devnull);
    }
    close(in_pipe[0]);
    close(in_pipe[1]);
    close(out_pipe[0]);
    close(out_pipe[1]);
    (void)signal(SIGPIPE, SIG_DFL);
    (void)signal(SIGTERM, SIG_DFL);
    (void)signal(SIGINT, SIG_DFL);
    char *argv_kit[4];
    char *argv_guest[3];
    if (kit_mode) {
      argv_kit[0] = (char *)langc_path;
      argv_kit[1] = (char *)"--kit";
      argv_kit[2] = (char *)"mcp";
      argv_kit[3] = NULL;
      execv(langc_path, argv_kit);
    } else {
      argv_guest[0] = (char *)langc_path;
      argv_guest[1] = (char *)"mcp";
      argv_guest[2] = NULL;
      execv(langc_path, argv_guest);
    }
    _exit(127);
  }
  close(in_pipe[0]);
  close(out_pipe[1]);
  set_nonblock(in_pipe[1]);
  set_nonblock(out_pipe[0]);

  size_t sent = 0;
  size_t cap = 4096;
  size_t len = 0;
  char *buf = malloc(cap);
  int failed = buf == NULL;
  long long deadline = serve_now_ms() + timeout_ms;
  int wfd = in_pipe[1];
  int rfd = out_pipe[0];

  while (!failed && (wfd >= 0 || rfd >= 0)) {
    long long left = deadline - serve_now_ms();
    if (left <= 0) {
      failed = 1;
      break;
    }
    struct pollfd pfds[2];
    nfds_t nf = 0;
    int wi = -1;
    int ri = -1;
    if (wfd >= 0) {
      wi = (int)nf;
      pfds[nf].fd = wfd;
      pfds[nf].events = POLLOUT;
      pfds[nf].revents = 0;
      nf++;
    }
    if (rfd >= 0) {
      ri = (int)nf;
      pfds[nf].fd = rfd;
      pfds[nf].events = POLLIN;
      pfds[nf].revents = 0;
      nf++;
    }
    int prc = poll(pfds, nf, left > 200 ? 200 : (int)left);
    if (prc < 0) {
      if (errno == EINTR) continue;
      failed = 1;
      break;
    }
    if (prc == 0) continue;
    if (wi >= 0 && (pfds[wi].revents & (POLLOUT | POLLERR | POLLHUP))) {
      ssize_t w = write(wfd, req_line + sent, req_len - sent);
      if (w > 0) {
        sent += (size_t)w;
        if (sent == req_len) {
          close(wfd);
          wfd = -1;
        }
      } else if (w < 0 && errno != EAGAIN && errno != EINTR) {
        close(wfd);
        wfd = -1;
        failed = 1;
      }
    }
    if (ri >= 0 && (pfds[ri].revents & (POLLIN | POLLHUP | POLLERR))) {
      char chunk[8192];
      ssize_t r = read(rfd, chunk, sizeof chunk);
      if (r > 0) {
        if ((size_t)r > reply_cap + 1 - len) {
          failed = 1;
        } else {
          if (len + (size_t)r + 1 > cap) {
            size_t ncap = cap;
            while (ncap < len + (size_t)r + 1) ncap *= 2;
            if (ncap > reply_cap + 2) ncap = reply_cap + 2;
            char *nb = realloc(buf, ncap);
            if (nb == NULL) {
              failed = 1;
            } else {
              buf = nb;
              cap = ncap;
            }
          }
          if (!failed) {
            memcpy(buf + len, chunk, (size_t)r);
            len += (size_t)r;
          }
        }
      } else if (r == 0) {
        close(rfd);
        rfd = -1;
      } else if (errno != EAGAIN && errno != EINTR) {
        failed = 1;
      }
    }
  }

  if (wfd >= 0) close(wfd);
  if (rfd >= 0) close(rfd);

  if (failed || sent != req_len) {
    kill_and_reap(pid);
    free(buf);
    return 0;
  }

  int st = 0;
  for (;;) {
    pid_t wp = waitpid(pid, &st, WNOHANG);
    if (wp == pid) break;
    if (wp < 0 && errno != EINTR) {
      failed = 1;
      break;
    }
    if (serve_now_ms() >= deadline) {
      kill_and_reap(pid);
      free(buf);
      return 0;
    }
    (void)poll(NULL, 0, 10);
  }

  if (failed || !WIFEXITED(st) || WEXITSTATUS(st) != 0 || len < 2 || buf[len - 1] != '\n') {
    free(buf);
    return 0;
  }
  buf[len] = '\0';
  *out_buf = buf;
  *out_len = len;
  return 1;
}

int serve_tool_has_files(McpTool tool) {
  switch (tool) {
    case MCP_TOOL_BUILD:
    case MCP_TOOL_T2:
    case MCP_TOOL_T3:
    case MCP_TOOL_T4:
      return 1;
    case MCP_TOOL_CHECK:
    case MCP_TOOL_FMT:
    case MCP_TOOL_EXPLAIN:
    case MCP_TOOL_LIST_BASE:
    case MCP_TOOL_SHOW_LAW:
    case MCP_TOOL_EVAL:
    case MCP_TOOL_REPORT:
      return 0;
  }
  return 0;
}

static int safe_filename(const char *s) {
  if (s == NULL || s[0] == '\0' || s[0] == '.') return 0;
  for (size_t i = 0; s[i] != '\0'; i++) {
    char c = s[i];
    int ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '_' ||
             c == '-';
    if (!ok) return 0;
  }
  return 1;
}

static int read_regular_file(const char *path, size_t max_bytes, unsigned char **out_data, size_t *out_len) {
  *out_data = NULL;
  *out_len = 0;
  struct stat lst;
  if (lstat(path, &lst) != 0 || !S_ISREG(lst.st_mode)) return 0;
  int fd = open(path, O_RDONLY);
  if (fd < 0) return 0;
  struct stat st;
  if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || lst.st_dev != st.st_dev || lst.st_ino != st.st_ino ||
      st.st_size < 0 || (uint64_t)st.st_size > max_bytes) {
    close(fd);
    return 0;
  }
  size_t need = (size_t)st.st_size;
  unsigned char *buf = malloc(need > 0 ? need : 1);
  if (buf == NULL) {
    close(fd);
    return 0;
  }
  size_t got = 0;
  while (got < need) {
    ssize_t r = read(fd, buf + got, need - got);
    if (r < 0 && errno == EINTR) continue;
    if (r <= 0) {
      free(buf);
      close(fd);
      return 0;
    }
    got += (size_t)r;
  }
  close(fd);
  *out_data = buf;
  *out_len = need;
  return 1;
}

static int expected_files(McpTool tool, const char *item_name, char names[2][64], size_t *count) {
  *count = 0;
  switch (tool) {
    case MCP_TOOL_BUILD:
      snprintf(names[0], 64, "module.wasm");
      *count = 1;
      return 1;
    case MCP_TOOL_T2:
      snprintf(names[0], 64, "Nargo.toml");
      snprintf(names[1], 64, "main.nr");
      *count = 2;
      return 1;
    case MCP_TOOL_T3:
      if (!safe_filename(item_name)) return 0;
      if (snprintf(names[0], 64, "%s.json", item_name) >= 64) return 0;
      if (snprintf(names[1], 64, "%s.t3", item_name) >= 64) return 0;
      *count = 2;
      return 1;
    case MCP_TOOL_T4:
      if (!safe_filename(item_name)) return 0;
      if (snprintf(names[0], 64, "%s.json", item_name) >= 64) return 0;
      if (snprintf(names[1], 64, "%s.bristol", item_name) >= 64) return 0;
      *count = 2;
      return 1;
    case MCP_TOOL_CHECK:
    case MCP_TOOL_FMT:
    case MCP_TOOL_EXPLAIN:
    case MCP_TOOL_LIST_BASE:
    case MCP_TOOL_SHOW_LAW:
    case MCP_TOOL_EVAL:
    case MCP_TOOL_REPORT:
      return 0;
  }
  return 0;
}

int serve_pack_files(McpTool tool, const char *item_name, const char *req_dir, const char *child_line,
                     size_t child_len, size_t reply_cap, char **out_buf, size_t *out_len) {
  static const char SUFFIX[] = ",\"isError\":false}}\n";
  size_t sfx_len = sizeof SUFFIX - 1;
  char names[2][64];
  size_t n_files = 0;
  *out_buf = NULL;
  *out_len = 0;
  if (child_line == NULL || child_len < sfx_len || memcmp(child_line + child_len - sfx_len, SUFFIX, sfx_len) != 0) {
    return 0;
  }
  if (!expected_files(tool, item_name, names, &n_files) || n_files == 0) return 0;

  char *b64_data[2] = {NULL, NULL};
  size_t b64_lens[2] = {0, 0};
  size_t total = (child_len - 3) + strlen(",\"files\":[]}}\n");
  int ok = total <= reply_cap + 1;

  for (size_t i = 0; ok && i < n_files; i++) {
    char full[SERVE_WORKDIR_MAX + 96];
    unsigned char *raw = NULL;
    size_t raw_len = 0;
    int pn = snprintf(full, sizeof full, "%s/%s", req_dir, names[i]);
    if (pn <= 0 || (size_t)pn >= sizeof full || !read_regular_file(full, reply_cap, &raw, &raw_len)) {
      ok = 0;
      break;
    }
    size_t elen = b64_encoded_len(raw_len);
    size_t item_overhead = (i > 0 ? 1 : 0) + strlen("{\"name\":\"\",\"encoding\":\"base64\",\"data\":\"\"}") + strlen(names[i]);
    if (elen == (size_t)-1 || item_overhead > reply_cap + 1 - total || elen > reply_cap + 1 - total - item_overhead) {
      free(raw);
      ok = 0;
      break;
    }
    b64_data[i] = malloc(elen + 1);
    if (b64_data[i] == NULL || !b64_encode(raw, raw_len, b64_data[i], elen + 1, &b64_lens[i])) {
      free(raw);
      ok = 0;
      break;
    }
    free(raw);
    total += item_overhead + b64_lens[i];
  }

  if (ok) {
    char *res = malloc(total + 1);
    if (res == NULL) {
      ok = 0;
    } else {
      size_t pos = 0;
      memcpy(res, child_line, child_len - 3);
      pos += child_len - 3;
      memcpy(res + pos, ",\"files\":[", 10);
      pos += 10;
      for (size_t i = 0; i < n_files; i++) {
        if (i > 0) res[pos++] = ',';
        int hn = snprintf(res + pos, total + 1 - pos, "{\"name\":\"%s\",\"encoding\":\"base64\",\"data\":\"", names[i]);
        pos += (size_t)hn;
        memcpy(res + pos, b64_data[i], b64_lens[i]);
        pos += b64_lens[i];
        memcpy(res + pos, "\"}", 2);
        pos += 2;
      }
      memcpy(res + pos, "]}}\n", 4);
      pos += 4;
      res[pos] = '\0';
      *out_buf = res;
      *out_len = pos;
    }
  }
  free(b64_data[0]);
  free(b64_data[1]);
  return ok;
}
