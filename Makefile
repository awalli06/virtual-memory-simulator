CC ?= cc
CFLAGS ?= -Wall -Wextra
.PHONY: all run inputs clean
all: virtual-memory
virtual-memory: virtual_memory.c
	$(CC) $(CFLAGS) $< -o $@
inputs:
	python3 generate_inputs.py
run: all inputs
	./virtual-memory
clean:
	rm -f virtual-memory addresses.txt BACKING_STORE.bin
