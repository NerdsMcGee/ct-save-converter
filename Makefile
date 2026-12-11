CC      ?= cc
CC_WIN  ?= x86_64-w64-mingw32-gcc
CFLAGS  ?= -O2 -Wall -Wextra
SRC      = src/steam.c src/dump.c

all: ct-steam-dump

ct-steam-dump: $(SRC) src/*.h
	$(CC) $(CFLAGS) -o $@ $(SRC)

ct-steam-dump.exe: $(SRC) src/*.h
	$(CC_WIN) $(CFLAGS) -static -s -o $@ $(SRC)

test: ct-steam-dump
	python3 tests/roundtrip.py ./ct-steam-dump

clean:
	rm -f ct-steam-dump ct-steam-dump.exe

.PHONY: all test clean
