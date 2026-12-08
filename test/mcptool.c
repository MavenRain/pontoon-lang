/* mcptool: the MCP rows of test/gate.sh (S16a, Q-S16-6 (a); the port of
 * permit-lang test/mcptool.c).
 *
 * `mcptool DIR/NAME.in ...` runs each row. `build/langc mcp` (`build/langc
 * --kit mcp` when NAME starts with kit-) reads NAME.in on stdin. Its stdout
 * must equal DIR/NAME.out byte for byte, its stderr must be empty and it must
 * exit 0. The method is the one of evolve-lang test/mcp.c: `system` runs the
 * server with the three streams redirected. mcptool prints a FAIL line for
 * each bad row, then `mcp rows: N passed`. It exits 0 when there is a row and
 * each row passes, else 1. The --transport mode checks framing and a
 * closed stdout pipe. Run it from the repo root.
 */
#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "mcp.h"

#define OUT_PATH "build/mcptool.out"
#define ERR_PATH "build/mcptool.err"

/* same_bytes returns 1 when the files at a and b open and hold the same
 * bytes. */
static int same_bytes(const char *a, const char *b) {
  FILE *fa = fopen(a, "rb");
  FILE *fb = fopen(b, "rb");
  int same = 0;
  if (fa != NULL && fb != NULL) {
    int ca = fgetc(fa);
    int cb = fgetc(fb);
    while (ca == cb && ca != EOF) {
      ca = fgetc(fa);
      cb = fgetc(fb);
    }
    same = ca == cb;
  }
  if (fa != NULL) {
    fclose(fa);
  }
  if (fb != NULL) {
    fclose(fb);
  }
  return same;
}

/* is_empty returns 1 when the file at path opens and holds no byte. */
static int is_empty(const char *path) {
  FILE *f = fopen(path, "rb");
  int empty = 0;
  if (f != NULL) {
    empty = fgetc(f) == EOF;
    fclose(f);
  }
  return empty;
}

/* run_row runs the row of the request file in and returns 1 when it passes. */
static int run_row(const char *in) {
  char want[512];
  char command[1024];
  size_t len = strlen(in);
  const char *slash = strrchr(in, '/');
  const char *base = slash == NULL ? in : slash + 1;
  const char *mode = strncmp(base, "kit-", 4) == 0 ? "--kit " : "";
  int n;
  int status;
  if (len < 4 || strcmp(in + len - 3, ".in") != 0 || len + 2 > sizeof want) {
    printf("FAIL mcp %s: the name does not end in .in, or it is too long\n", in);
    return 0;
  }
  memcpy(want, in, len - 3);
  memcpy(want + len - 3, ".out", 5);
  n = snprintf(command, sizeof command, "build/langc %smcp <%s >%s 2>%s", mode, in, OUT_PATH, ERR_PATH);
  if (n < 0 || (size_t)n >= sizeof command) {
    printf("FAIL mcp %s: the command is too long\n", in);
    return 0;
  }
  status = system(command);
  if (status == -1 || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
    printf("FAIL mcp %s: langc mcp did not exit 0 (status %d)\n", in, status);
    return 0;
  }
  if (!same_bytes(want, OUT_PATH)) {
    printf("FAIL mcp %s: the stdout is not %s\n", in, want);
    return 0;
  }
  if (!is_empty(ERR_PATH)) {
    printf("FAIL mcp %s: the stderr is not empty\n", in);
    return 0;
  }
  return 1;
}

static int run_server(FILE *input, int output_fd) {
  pid_t pid = fork();
  if (pid < 0) return -1;
  if (pid == 0) {
    if (dup2(fileno(input), STDIN_FILENO) < 0 || dup2(output_fd, STDOUT_FILENO) < 0 ||
        signal(SIGPIPE, SIG_DFL) == SIG_ERR) _exit(127);
    execl("build/langc", "build/langc", "mcp", (char *)NULL);
    _exit(127);
  }
  int status;
  pid_t waited;
  do {
    waited = waitpid(pid, &status, 0);
  } while (waited < 0 && errno == EINTR);
  return waited == pid && WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

static int check_transport(void) {
  static const char ping[] = "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"ping\"}";
  static const char pong[] = "{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{}}\n";
  static const char parse_error[] = "{\"jsonrpc\":\"2.0\",\"id\":null,\"error\":{\"code\":-32700,\"message\":\"Parse error\"}}\n";
  FILE *input = tmpfile();
  FILE *output = tmpfile();
  int ok = 0;
  if (input != NULL && output != NULL) {
    fputs(ping, input);
    for (size_t i = sizeof ping - 1; i < MCP_LINE_MAX_BYTES; i++) fputc(' ', input);
    fputs("\r\n", input);
    fputs(ping, input);
    for (size_t i = sizeof ping - 1; i <= MCP_LINE_MAX_BYTES; i++) fputc(' ', input);
    fputs("\r\n", input);
    fputs(ping, input);
    rewind(input);
    int status = run_server(input, fileno(output));
    rewind(output);
    char expected[sizeof pong * 2 + sizeof parse_error];
    int len = snprintf(expected, sizeof expected, "%s%s%s", pong, parse_error, pong);
    char actual[sizeof expected];
    size_t count = fread(actual, 1, sizeof actual, output);
    int framing_ok = status == 0 && len > 0 && count == (size_t)len && memcmp(actual, expected, count) == 0;
    if (!framing_ok) puts("FAIL mcp transport: CRLF exact limit or oversized line recovery");

    int fds[2];
    int pipe_ok = 0;
    if (pipe(fds) == 0) {
      close(fds[0]);
      rewind(input);
      pipe_ok = run_server(input, fds[1]) == 2;
      close(fds[1]);
    }
    if (!pipe_ok) puts("FAIL mcp transport: closed stdout must exit 2");
    ok = framing_ok && pipe_ok;
  } else {
    puts("FAIL mcp transport: cannot open temporary streams");
  }
  if (input != NULL) fclose(input);
  if (output != NULL) fclose(output);
  if (ok) puts("mcp transport: passed");
  return ok ? 0 : 1;
}

int main(int argc, char **argv) {
  if (argc == 2 && strcmp(argv[1], "--transport") == 0) return check_transport();
  int passed = 0;
  int i;
  for (i = 1; i < argc; i++) {
    passed += run_row(argv[i]);
  }
  printf("mcp rows: %d passed\n", passed);
  return argc > 1 && passed == argc - 1 ? 0 : 1;
}
