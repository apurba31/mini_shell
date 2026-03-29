#include "mshell.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int builtin_cd(char **argv) {
  const char *target = NULL;
  if (!argv[1]) {
    target = getenv("HOME");
    if (!target) {
      fprintf(stderr, "cd: HOME not set\n");
      return 1;
    }
  } else if (argv[2]) {
    fprintf(stderr, "cd: too many arguments\n");
    return 1;
  } else {
    target = argv[1];
  }
  if (chdir(target) != 0) {
    perror("cd");
    return 1;
  }
  return 0;
}

static int builtin_exit(char **argv) {
  int code = 0;
  if (argv[1]) {
    if (argv[2]) {
      fprintf(stderr, "exit: too many arguments\n");
      return 2;
    }
    char *end = NULL;
    long v = strtol(argv[1], &end, 10);
    if (end == argv[1] || *end != '\0' || v < 0 || v > 255) {
      fprintf(stderr, "exit: numeric argument required\n");
      return 2;
    }
    code = (int)v;
  }
  exit(code);
}

static int try_run_builtin(Pipeline *p, int *status_out) {
  if (!p || p->count != 1) {
    return 0;
  }
  SimpleCommand *c = &p->cmds[0];
  if (!c->argv || !c->argv[0]) {
    return 0;
  }
  if (c->infile || c->outfile) {
    return 0;
  }
  const char *name = c->argv[0];
  if (strcmp(name, "cd") == 0) {
    *status_out = builtin_cd(c->argv);
    return 1;
  }
  if (strcmp(name, "exit") == 0) {
    builtin_exit(c->argv);
  }
  return 0;
}

int main(void) {
  char line[4096];

  for (;;) {
    printf("$ ");
    fflush(stdout);
    if (!fgets(line, sizeof line, stdin)) {
      break;
    }

    Pipeline pl;
    if (parse_line(line, &pl) != 0) {
      if (errno == EINVAL) {
        fprintf(stderr, "parse error\n");
      } else {
        perror("parse_line");
      }
      continue;
    }

    if (pl.count == 0) {
      continue;
    }

    int st = 0;
    if (try_run_builtin(&pl, &st)) {
      (void)st;
      pipeline_free(&pl);
      continue;
    }

    int wait_st = 0;
    if (run_pipeline(&pl, &wait_st) != 0) {
      pipeline_free(&pl);
      continue;
    }
    (void)wait_st;
    pipeline_free(&pl);
  }

  return 0;
}
