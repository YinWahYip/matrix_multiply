# Build and run on macOS / Linux.  (Windows: see README.md)
CC     = cc
CFLAGS = -O2 -std=c11 -Wall
OUT    = results/mac

matmul: matmul.c
	$(CC) $(CFLAGS) -o matmul matmul.c -lm

test: matmul
	./matmul test

run: matmul
	mkdir -p $(OUT)
	./matmul perm | tee $(OUT)/perm.csv
	./matmul tile | tee $(OUT)/tile.csv

clean:
	rm -f matmul

.PHONY: test run clean
