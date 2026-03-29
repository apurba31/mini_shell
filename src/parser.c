#include "mshell.h"

#include <ctype.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

static void trim_inplace(char *s) {
  char *start = s;
  while (*start && isspace((unsigned char)*start)) {
    start++;
  }
  if (start != s) {
    memmove(s, start, strlen(start) + 1);
  }
  size_t n = strlen(s);
  while (n > 0 && isspace((unsigned char)s[n - 1])) {
    s[--n] = '\0';
  }
}

static char *dup_segment(const char *start, size_t len) {
  char *out = malloc(len + 1);
  if (!out) {
    return NULL;
  }
  memcpy(out, start, len);
  out[len] = '\0';
  trim_inplace(out);
  return out;
}

/* Split `line` on `|` not inside quotes. Fills *segments and *count. Caller frees. */
static int split_pipes(const char *line, char ***segments, size_t *count) {
  *segments = NULL;
  *count = 0;
  size_t cap = 0;
  size_t len = strlen(line);
  size_t seg_start = 0;
  int in_quote = 0;
  char quote_ch = '\0';

  for (size_t i = 0; i <= len; i++) {
    unsigned char c = (unsigned char)line[i];
    if (i == len || (c == '\n' && !in_quote)) {
      if (in_quote) {
        free(*segments);
        *segments = NULL;
        *count = 0;
        errno = EINVAL;
        return -1;
      }
      size_t seg_len = i - seg_start;
      char *seg = dup_segment(line + seg_start, seg_len);
      if (!seg) {
        for (size_t j = 0; j < *count; j++) {
          free((*segments)[j]);
        }
        free(*segments);
        *segments = NULL;
        *count = 0;
        return -1;
      }
      if (*count + 1 > cap) {
        cap = cap ? cap * 2 : 8;
        char **ns = realloc(*segments, cap * sizeof(char *));
        if (!ns) {
          free(seg);
          for (size_t j = 0; j < *count; j++) {
            free((*segments)[j]);
          }
          free(*segments);
          *segments = NULL;
          *count = 0;
          return -1;
        }
        *segments = ns;
      }
      (*segments)[*count] = seg;
      (*count)++;
      break;
    }

    if (!in_quote) {
      if (c == '"' || c == '\'') {
        in_quote = 1;
        quote_ch = (char)c;
      } else if (c == '|') {
        size_t seg_len = i - seg_start;
        char *seg = dup_segment(line + seg_start, seg_len);
        if (!seg) {
          for (size_t j = 0; j < *count; j++) {
            free((*segments)[j]);
          }
          free(*segments);
          *segments = NULL;
          *count = 0;
          return -1;
        }
        if (*count + 1 > cap) {
          cap = cap ? cap * 2 : 8;
          char **ns = realloc(*segments, cap * sizeof(char *));
          if (!ns) {
            free(seg);
            for (size_t j = 0; j < *count; j++) {
              free((*segments)[j]);
            }
            free(*segments);
            *segments = NULL;
            *count = 0;
            return -1;
          }
          *segments = ns;
        }
        (*segments)[*count] = seg;
        (*count)++;
        seg_start = i + 1;
      }
    } else {
      if (c == quote_ch) {
        in_quote = 0;
        quote_ch = '\0';
      }
    }
  }
  return 0;
}

static int append_word(char ***words, size_t *wcount, size_t *wcap, const char *w) {
  if (*wcount + 1 >= *wcap) {
    size_t nc = *wcap ? *wcap * 2 : 8;
    char **nw = realloc(*words, nc * sizeof(char *));
    if (!nw) {
      return -1;
    }
    *words = nw;
    *wcap = nc;
  }
  (*words)[*wcount] = strdup(w);
  if (!(*words)[*wcount]) {
    return -1;
  }
  (*wcount)++;
  return 0;
}

/* Tokenize one segment into words; honors " and ' quotes. */
static int tokenize_segment(const char *seg, char ***words, size_t *wcount) {
  *words = NULL;
  *wcount = 0;
  size_t wcap = 0;
  const char *p = seg;
  while (*p) {
    while (*p && isspace((unsigned char)*p)) {
      p++;
    }
    if (!*p) {
      break;
    }
    if (*p == '"' || *p == '\'') {
      char q = *p++;
      const char *start = p;
      while (*p) {
        if (q == '"' && *p == '\\' && p[1]) {
          p += 2;
          continue;
        }
        if (*p == q) {
          break;
        }
        p++;
      }
      if (!*p && q) {
        errno = EINVAL;
        goto fail;
      }
      size_t tok_len = (size_t)(p - start);
      char *tok = malloc(tok_len + 1);
      if (!tok) {
        goto fail;
      }
      if (q == '"') {
        const char *s = start;
        char *d = tok;
        while (s < p) {
          if (*s == '\\' && s + 1 < p) {
            s++;
            *d++ = *s++;
          } else {
            *d++ = *s++;
          }
        }
        *d = '\0';
      } else {
        memcpy(tok, start, tok_len);
        tok[tok_len] = '\0';
      }
      if (append_word(words, wcount, &wcap, tok) != 0) {
        free(tok);
        goto fail;
      }
      free(tok);
      if (*p == q) {
        p++;
      }
      continue;
    }
    const char *wstart = p;
    while (*p && !isspace((unsigned char)*p) && *p != '"' && *p != '\'') {
      p++;
    }
    size_t wl = (size_t)(p - wstart);
    char *word = malloc(wl + 1);
    if (!word) {
      goto fail;
    }
    memcpy(word, wstart, wl);
    word[wl] = '\0';
    if (append_word(words, wcount, &wcap, word) != 0) {
      free(word);
      goto fail;
    }
    free(word);
  }
  if (*wcount + 1 > wcap) {
    size_t nc = wcap ? wcap * 2 : 8;
    while (nc < *wcount + 1) {
      nc *= 2;
    }
    char **nw = realloc(*words, nc * sizeof(char *));
    if (!nw) {
      goto fail;
    }
    *words = nw;
    wcap = nc;
  }
  if (*words) {
    (*words)[*wcount] = NULL;
  }
  return 0;

fail:
  for (size_t i = 0; i < *wcount; i++) {
    free((*words)[i]);
  }
  free(*words);
  *words = NULL;
  *wcount = 0;
  return -1;
}

static void free_words(char **words) {
  if (!words) {
    return;
  }
  for (size_t i = 0; words[i]; i++) {
    free(words[i]);
  }
  free(words);
}

static int build_simple_command(char **words, SimpleCommand *cmd) {
  cmd->argv = NULL;
  cmd->infile = NULL;
  cmd->outfile = NULL;
  cmd->append_out = 0;

  size_t w = 0;
  while (words[w]) {
    w++;
  }
  char **out = calloc(w + 1, sizeof(char *));
  if (!out) {
    return -1;
  }
  size_t oi = 0;
  for (size_t i = 0; i < w; i++) {
    if (strcmp(words[i], "<") == 0) {
      if (i + 1 >= w || cmd->infile) {
        free(out);
        errno = EINVAL;
        return -1;
      }
      cmd->infile = strdup(words[i + 1]);
      if (!cmd->infile) {
        free(out);
        return -1;
      }
      i++;
      continue;
    }
    if (strcmp(words[i], ">>") == 0) {
      if (i + 1 >= w || cmd->outfile) {
        free(cmd->infile);
        free(out);
        errno = EINVAL;
        return -1;
      }
      cmd->outfile = strdup(words[i + 1]);
      if (!cmd->outfile) {
        free(cmd->infile);
        free(out);
        return -1;
      }
      cmd->append_out = 1;
      i++;
      continue;
    }
    if (strcmp(words[i], ">") == 0) {
      if (i + 1 >= w || cmd->outfile) {
        free(cmd->infile);
        free(out);
        errno = EINVAL;
        return -1;
      }
      cmd->outfile = strdup(words[i + 1]);
      if (!cmd->outfile) {
        free(cmd->infile);
        free(out);
        return -1;
      }
      cmd->append_out = 0;
      i++;
      continue;
    }
    out[oi] = strdup(words[i]);
    if (!out[oi]) {
      free(cmd->infile);
      free(cmd->outfile);
      for (size_t k = 0; k < oi; k++) {
        free(out[k]);
      }
      free(out);
      return -1;
    }
    oi++;
  }
  out[oi] = NULL;
  cmd->argv = out;
  return 0;
}

void pipeline_free(Pipeline *p) {
  if (!p || !p->cmds) {
    return;
  }
  for (size_t i = 0; i < p->count; i++) {
    SimpleCommand *c = &p->cmds[i];
    if (c->argv) {
      for (size_t j = 0; c->argv[j]; j++) {
        free(c->argv[j]);
      }
      free(c->argv);
    }
    free(c->infile);
    free(c->outfile);
  }
  free(p->cmds);
  p->cmds = NULL;
  p->count = 0;
}

int parse_line(const char *line, Pipeline *out) {
  out->cmds = NULL;
  out->count = 0;

  if (!line) {
    return 0;
  }
  while (*line && isspace((unsigned char)*line)) {
    line++;
  }
  if (!*line || *line == '#') {
    return 0;
  }

  char **segments = NULL;
  size_t seg_count = 0;
  if (split_pipes(line, &segments, &seg_count) != 0) {
    return -1;
  }

  SimpleCommand *cmds = calloc(seg_count, sizeof(SimpleCommand));
  if (!cmds) {
    for (size_t i = 0; i < seg_count; i++) {
      free(segments[i]);
    }
    free(segments);
    return -1;
  }

  for (size_t s = 0; s < seg_count; s++) {
    char **words = NULL;
    size_t wcount = 0;
    if (tokenize_segment(segments[s], &words, &wcount) != 0) {
      for (size_t j = 0; j < s; j++) {
        SimpleCommand *c = &cmds[j];
        if (c->argv) {
          for (size_t k = 0; c->argv[k]; k++) {
            free(c->argv[k]);
          }
          free(c->argv);
        }
        free(c->infile);
        free(c->outfile);
      }
      free(cmds);
      for (size_t i = 0; i < seg_count; i++) {
        free(segments[i]);
      }
      free(segments);
      return -1;
    }
    free(segments[s]);
    if (build_simple_command(words, &cmds[s]) != 0) {
      free_words(words);
      for (size_t j = 0; j < s; j++) {
        SimpleCommand *c = &cmds[j];
        if (c->argv) {
          for (size_t k = 0; c->argv[k]; k++) {
            free(c->argv[k]);
          }
          free(c->argv);
        }
        free(c->infile);
        free(c->outfile);
      }
      free(cmds);
      for (size_t t = s + 1; t < seg_count; t++) {
        free(segments[t]);
      }
      free(segments);
      return -1;
    }
    free_words(words);
  }
  free(segments);

  out->cmds = cmds;
  out->count = seg_count;
  return 0;
}
