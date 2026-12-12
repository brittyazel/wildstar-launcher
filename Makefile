# Cross-compile the Windows executable with MinGW-w64.
CC      = x86_64-w64-mingw32-gcc
WINDRES = x86_64-w64-mingw32-windres
CFLAGS  = -O2 -Wall -Wextra
LDFLAGS = -mwindows -s
LDLIBS  = -lole32 -lgdi32 -lshell32
TARGET  = wildstar-launcher.exe
SRC     = $(wildcard src/*.c)
RES_OBJ = resources.o

$(TARGET): $(SRC) $(wildcard src/*.h) $(RES_OBJ)
	$(CC) $(CFLAGS) $(SRC) $(RES_OBJ) $(LDFLAGS) $(LDLIBS) -o $@

# Embedded resources (icon, fonts, manifest); paths in the .rc are relative to the repo root.
$(RES_OBJ): src/resources.rc src/resource_ids.h src/app.manifest $(wildcard assets/fonts/*.ttf) $(wildcard assets/images/*.ico)
	$(WINDRES) -I src src/resources.rc -O coff -o $@

clean:
	rm -f $(TARGET) $(RES_OBJ)

.PHONY: clean
