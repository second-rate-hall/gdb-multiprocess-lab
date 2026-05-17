CC ?= gcc
CFLAGS ?= -g3 -O0 -Wall -Wextra -Wpedantic

.PHONY: all clean run

all: multi_proc_gdb

multi_proc_gdb: main.c
	$(CC) $(CFLAGS) -o $@ $<

run: multi_proc_gdb
	./multi_proc_gdb

clean:
	rm -f multi_proc_gdb
