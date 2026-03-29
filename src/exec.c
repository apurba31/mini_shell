#include "mshell.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static int apply_sc_redirections(SimpleCommand *cmd) {
  if (cmd->infile) {
    int fd = open(cmd->infile, O_RDONLY);
    if (fd < 0) {
      perror(cmd->infile);
      return -1;
    }
    if (dup2(fd, STDIN_FILENO) < 0) {
      perror("dup2");
      close(fd);
      return -1;
    }
    close(fd);
  }
  if (cmd->outfile) {
    int flags = O_WRONLY | O_CREAT;
    flags |= cmd->append_out ? O_APPEND : O_TRUNC;
    int fd = open(cmd->outfile, flags, 0644);
    if (fd < 0) {
      perror(cmd->outfile);
      return -1;
    }
    if (dup2(fd, STDOUT_FILENO) < 0) {
      perror("dup2");
      close(fd);
      return -1;
    }
    close(fd);
  }
  return 0;
}

static int run_external_pipeline(Pipeline *p, int *last_status) {
  if (p->count == 0) {
    if (last_status) {
      *last_status = 0;
    }
    return 0;
  }

  pid_t *pids = calloc(p->count, sizeof(pid_t));
  if (!pids) {
    return -1;
  }

  int in_fd = STDIN_FILENO;

  for (size_t i = 0; i < p->count; i++) {
    int pipefd[2];
    int has_pipe = (i < p->count - 1);
    if (has_pipe) {
      if (pipe(pipefd) < 0) {
        perror("pipe");
        for (size_t j = 0; j < i; j++) {
          waitpid(pids[j], NULL, 0);
        }
        free(pids);
        return -1;
      }
    }

    pid_t pid = fork();
    if (pid < 0) {
      perror("fork");
      if (has_pipe) {
        close(pipefd[0]);
        close(pipefd[1]);
      }
      if (in_fd != STDIN_FILENO) {
        close(in_fd);
      }
      for (size_t j = 0; j < i; j++) {
        waitpid(pids[j], NULL, 0);
      }
      free(pids);
      return -1;
    }

    if (pid == 0) {
      if (in_fd != STDIN_FILENO) {
        if (dup2(in_fd, STDIN_FILENO) < 0) {
          perror("dup2");
          _exit(126);
        }
        close(in_fd);
      }
      if (has_pipe) {
        if (dup2(pipefd[1], STDOUT_FILENO) < 0) {
          perror("dup2");
          close(pipefd[0]);
          close(pipefd[1]);
          _exit(126);
        }
        close(pipefd[0]);
        close(pipefd[1]);
      }
      if (apply_sc_redirections(&p->cmds[i]) != 0) {
        _exit(126);
      }
      SimpleCommand *sc = &p->cmds[i];
      char **argv = sc->argv;
      if (!argv || !argv[0]) {
        char *fallback[] = {"/bin/true", NULL};
        execvp(fallback[0], fallback);
        perror("execvp");
        _exit(127);
      }
      execvp(argv[0], argv);
      fprintf(stderr, "%s: ", argv[0]);
      perror("execvp");
      _exit(127);
    }

    pids[i] = pid;

    if (in_fd != STDIN_FILENO) {
      close(in_fd);
    }
    if (has_pipe) {
      close(pipefd[1]);
      in_fd = pipefd[0];
    }
  }

  int st = 0;
  for (size_t i = 0; i < p->count; i++) {
    waitpid(pids[i], &st, 0);
  }
  free(pids);
  if (last_status) {
    *last_status = st;
  }
  return 0;
}

int run_pipeline(Pipeline *p, int *last_status) {
  return run_external_pipeline(p, last_status);
}
