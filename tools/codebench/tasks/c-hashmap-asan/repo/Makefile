CC ?= gcc
CFLAGS ?= -O2 -Wall -Wextra -g

wordcount: wordcount.o hashmap.o
	$(CC) $(CFLAGS) -o $@ $^

%.o: %.c hashmap.h
	$(CC) $(CFLAGS) -c $<

clean:
	rm -f *.o wordcount
