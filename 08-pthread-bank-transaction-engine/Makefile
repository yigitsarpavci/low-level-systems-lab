# ==============================================================================
# Multithreaded Bank Transaction Engine & Deterministic Replay Verifier
# ==============================================================================

CC       ?= gcc
CFLAGS   ?= -O2 -Wall -Wextra -pedantic
LDFLAGS  ?= -pthread
THREADS  ?= 4

.PHONY: all run test clean help

all: bank

bank: bank_engine.c bank.h
	$(CC) $(CFLAGS) -o bank bank_engine.c $(LDFLAGS)

run: bank
	./bank sample_input.txt $(THREADS)

test: bank
	$(CC) -O2 -g -Wall -Wextra -pedantic -o tests/test_bank tests/test_bank.c $(LDFLAGS)
	./tests/test_bank ./bank

clean:
	rm -f bank tests/test_bank
	rm -rf *.dSYM tests/*.dSYM

help:
	@echo "Pthread Bank Transaction Engine"
	@echo "--------------------------------------------------------"
	@echo "  make          - Compile ./bank binary"
	@echo "  make run      - Run ./bank on sample_input.txt (THREADS=4)"
	@echo "  make test     - Run automated concurrency & replay test suite"
	@echo "  make clean    - Remove compiled binaries"
