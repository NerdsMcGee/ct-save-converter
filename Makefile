CC       ?= cc
CC_WIN   ?= x86_64-w64-mingw32-gcc
WINDRES  ?= x86_64-w64-mingw32-windres
CFLAGS   ?= -O2 -Wall -Wextra
CORE      = src/steam.c src/ctconv.c src/saves.c src/io.c src/cli.c

all: ct-save-converter

# command-line build (Linux/macOS/MSYS2): used by the tests
ct-save-converter: $(CORE) src/cli_main.c src/*.h
	$(CC) $(CFLAGS) -o $@ $(CORE) src/cli_main.c

# Windows: GUI, or command line when run with arguments
ct-save-converter.exe: $(CORE) src/main_win.c src/*.h res/app.rc res/app.manifest
	$(WINDRES) -I res res/app.rc -O coff -o app.res
	$(CC_WIN) $(CFLAGS) -municode -mwindows -static -s \
	  -o $@ $(CORE) src/main_win.c app.res -lcomdlg32 -lcomctl32 -lshell32 -lole32
	rm -f app.res

tables:
	python3 tools/gen_tables.py

test: ct-save-converter
	python3 tests/test_all.py ./ct-save-converter

clean:
	rm -f ct-save-converter ct-save-converter.exe app.res

.PHONY: all tables test clean
