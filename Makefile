CFLAGS ?= -O2
WARNINGS = -std=c99 -Wall -Wextra

cm108-agc: src/main.c src/descriptor.c src/descriptor.h
	$(CC) $(WARNINGS) $(CFLAGS) -o $@ src/main.c src/descriptor.c \
		-framework CoreFoundation -framework IOKit

test:
	$(CC) $(WARNINGS) -g -fsanitize=address,undefined -o test_descriptor \
		tests/test_descriptor.c src/descriptor.c
	./test_descriptor

install: cm108-agc
	sh install.sh

uninstall:
	sh install.sh --remove

clean:
	rm -rf cm108-agc test_descriptor test_descriptor.dSYM

.PHONY: test install uninstall clean
