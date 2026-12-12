# Cross-compile the Windows executable with MinGW-w64.
CC      = x86_64-w64-mingw32-gcc
CFLAGS  = -O2 -Wall -Wextra
LDFLAGS = -mwindows -s
LDLIBS  = -lole32 -lgdi32 -lshell32
TARGET  = wildstar-launcher.exe
SRC     = $(wildcard src/*.c)

$(TARGET): $(SRC) $(wildcard src/*.h)
	$(CC) $(CFLAGS) $(SRC) $(LDFLAGS) $(LDLIBS) -o $@

clean:
	rm -f $(TARGET)

.PHONY: clean
