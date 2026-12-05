CC = gcc
CFLAGS = -O2 -Wall -Wextra
BUILD = build
OBJS = $(BUILD)/main.o $(BUILD)/greet.o

greet: $(OBJS)
	$(CC) $(CFLAGS) -o $@ $(OBJS)

$(BUILD)/%.o: src/%.c
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -c -o $@ $<

clean:
	rm -rf $(BUILD) greet

.PHONY: clean
