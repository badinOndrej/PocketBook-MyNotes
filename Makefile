# Makefile for NotesApp

OUT = notes_app.app
SIM_OUT = notes_app_sim
SRC = notes_app.cpp app.cpp ui.cpp storage.cpp export.cpp utils.cpp
SIM_SRC = $(SRC) sim/inkview_sim.cpp
STD = -std=gnu++14
LDFLAGS = -Wl,--no-as-needed -Wl,--copy-dt-needed-entries -lm -Wl,--as-needed -linkview -lsqlite3 -lpthread
SIM_CFLAGS = -Isim -I. $(shell pkg-config --cflags sdl2 SDL2_ttf 2>/dev/null)
SIM_LDFLAGS = $(shell pkg-config --libs sdl2 SDL2_ttf 2>/dev/null || echo "-lSDL2 -lSDL2_ttf") -lpng -ldl -lm -lpthread

SDKPATH_FILE := sdkpath.txt
SDKDIR := $(shell if [ -f $(SDKPATH_FILE) ]; then cat $(SDKPATH_FILE); fi)

all: $(OUT)

$(OUT): $(SRC)
	@if [ -z "$(strip $(SDKDIR))" ]; then echo "$(SDKPATH_FILE) not found or empty — create it with the SDK base path" >&2; exit 1; fi
	$(SDKDIR)/usr/bin/arm-obreey-linux-gnueabi-g++ $(SRC) -o $(OUT) $(STD) $(LDFLAGS)

sim: $(SIM_OUT)

$(SIM_OUT): $(SIM_SRC) sim/inkview.h sim/sqlite3.h
	g++ $(SIM_SRC) -o $(SIM_OUT) $(STD) -O2 $(SIM_CFLAGS) $(SIM_LDFLAGS)

run-sim: $(SIM_OUT)
	./$(SIM_OUT)

clean:
	rm -f $(OUT) $(SIM_OUT)

run: $(OUT)
	./$(OUT)

.PHONY: all clean run sim run-sim
