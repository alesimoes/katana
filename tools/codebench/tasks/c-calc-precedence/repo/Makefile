CC ?= gcc
CFLAGS ?= -O2 -Wall -Wextra -Isrc
OBJS = src/lexer.o src/parser.o src/eval.o src/main.o

calc: $(OBJS)
	$(CC) $(CFLAGS) -o $@ $(OBJS) -lm

src/%.o: src/%.c src/ast.h src/lexer.h
	$(CC) $(CFLAGS) -c -o $@ $<

clean:
	rm -f calc src/*.o

.PHONY: clean
