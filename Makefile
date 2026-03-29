CC ?= gcc
CFLAGS ?= -Wall -Wextra -Werror -std=c11 -D_POSIX_C_SOURCE=200809L -Iinclude
LDFLAGS ?=

SRCS := src/main.c src/parser.c src/exec.c
OBJS := $(SRCS:.c=.o)

.PHONY: all clean test

all: mshell

mshell: $(OBJS)
	$(CC) $(CFLAGS) -o $@ $(OBJS) $(LDFLAGS)

src/%.o: src/%.c include/mshell.h
	$(CC) $(CFLAGS) -c -o $@ $<

clean:
	rm -f mshell $(OBJS)

test: mshell
	bash tests/run_tests.sh
