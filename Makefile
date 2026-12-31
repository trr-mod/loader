# Called by build.ps1, which puts the compiler on the PATH and makes the folders.
SHELL := cmd.exe
CXX   := x86_64-w64-mingw32-clang++
FLAGS := -std=c++20 -O2 -ffunction-sections -fdata-sections -Wall -Wextra -fms-extensions -DUNICODE -D_UNICODE -MMD -MP
LINK  := -static -s -Wl,--gc-sections,--no-insert-timestamp
MODS  := $(notdir $(wildcard mods/*))
BAD   := init tick key api dup game steam gog old

obj   = $(patsubst %,build/obj/%.o,$(1))
UTIL := $(call obj,common/util common/modlist)
MODEL := $(UTIL) $(call obj,core/model core/pad core/files core/lang core/lang.rc core/classic)
CORE := $(MODEL) $(call obj,common/sha256 core/keys core/hooks core/input core/views core/game core/peek)
MENU := $(call obj,menu/menu menu/draw menu/window)
LIBS := -lbcrypt -lversion -lgdiplus -lgdi32 -luser32
# dist\ is laid out like the game: a folder for each of the three, with a launcher of its own (build.ps1 copies the rest).
TOMB := dist/1/tomb1.dll dist/2/tomb2.dll dist/3/tomb3.dll
# Not part of what is installed: finds the addresses of another build of the game (tools\xmap.ps1, docs\game-builds.md).
XMAP := build/tools/xmap.exe

.PHONY: all tests
all: $(TOMB) dist/1/trml.dll dist/1/mods/core-menu.dll $(MODS:%=dist/1/mods/%.dll)
tests: all $(patsubst %,build/tests/%_test.exe,menu window views game loader pages) $(BAD:%=build/tests/bad_%.dll) build/tests/generic.dll build/tests/test.dll build/tests/rows.dll $(XMAP)

$(TOMB): $(UTIL) $(call obj,loader/loader loader/loader.rc) loader/loader.def
	$(CXX) -shared $(LINK) -o $@ $^ $(LIBS)

# The menu calls the core's own functions (both work on one list of mods), so all of them are exported.
dist/1/trml.dll: $(CORE) $(call obj,core/mods core/core)
	$(CXX) -shared $(LINK) -Wl,--export-all-symbols -o $@ $^ $(LIBS)
# (looked up at the first call: menu/entry.cpp says where)
dist/1/mods/core-menu.dll: $(MENU) $(call obj,menu/entry menu/menu.rc) dist/1/trml.dll
	$(CXX) -shared $(LINK) -Wl,--delayload=trml.dll -o $@ $^ $(LIBS) -ldelayimp

.SECONDEXPANSION:
$(MODS:%=dist/1/mods/%.dll): dist/1/mods/%.dll: $$(addprefix build/obj/,$$(addsuffix .o,$$(basename $$(wildcard mods/$$*/*.cpp)) $$(wildcard mods/$$*/*.rc)))
	$(CXX) -shared $(LINK) -o $@ $^ $(LIBS)

$(XMAP): $(call obj,tools/xmap/main tools/xmap/image tools/xmap/match tools/xmap/names tools/xmap/kept)
	$(CXX) $(LINK) -municode -o $@ $^

build/tests/menu_test.exe build/tests/window_test.exe: $(call obj,menu/menu menu/draw)
build/tests/window_test.exe build/tests/views_test.exe: $(call obj,core/input core/views)
build/tests/menu_test.exe build/tests/window_test.exe build/tests/views_test.exe: $(MODEL)
build/tests/window_test.exe: $(call obj,menu/window common/sha256)
build/tests/game_test.exe: $(CORE)
build/tests/loader_test.exe: $(UTIL) $(call obj,common/sha256)
build/tests/pages_test.exe: $(CORE) $(call obj,core/mods menu/menu menu/draw)
build/tests/pages_test.exe: LINK += -municode
build/tests/%_test.exe: build/obj/tests/%_test.o
	$(CXX) $(LINK) -o $@ $^ $(LIBS)

build/tests/bad_%.dll: tests/bad_mod.cpp sdk/trml.hpp sdk/trml.h
	$(CXX) $(filter-out -MMD -MP,$(FLAGS)) -DBAD_$* -shared $(LINK) -o $@ $<
build/tests/test.dll: tests/test_mod.cpp sdk/trml.hpp sdk/trml.h common/games.h
	$(CXX) $(filter-out -MMD -MP,$(FLAGS)) -shared $(LINK) -o $@ $<
build/tests/rows.dll: $(call obj,tests/rows/rows tests/rows/rows.rc)
	$(CXX) -shared $(LINK) -o $@ $^ $(LIBS)
build/tests/generic.dll: tests/generic.cpp
	$(CXX) $(filter-out -MMD -MP,$(FLAGS)) -shared $(LINK) -o $@ $<

build/obj/%.o: %.cpp
	$(CXX) $(FLAGS) -c $< -o $@
build/obj/%.rc.o: %.rc common/version.rc $(wildcard lang/*.txt mods/*/lang/*.txt tests/rows/lang/*.txt)
	x86_64-w64-mingw32-windres $< -o $@

.SECONDARY:
-include $(wildcard build/obj/*/*.d build/obj/*/*/*.d)
