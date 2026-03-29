#ifndef MSHELL_H
#define MSHELL_H

#include <stddef.h>

typedef struct {
  char **argv;
  char *infile;
  char *outfile;
  int append_out;
} SimpleCommand;

typedef struct {
  SimpleCommand *cmds;
  size_t count;
} Pipeline;

void pipeline_free(Pipeline *p);

/* Returns 0 on success, -1 on allocation/parse error. Empty line -> count 0. */
int parse_line(const char *line, Pipeline *out);

/* Runs pipeline; sets *last_status to wait status (like waitpid). */
int run_pipeline(Pipeline *p, int *last_status);

#endif
