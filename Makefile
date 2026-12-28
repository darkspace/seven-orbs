# Seven Orbs. Needs clang, an OpenGL 3.3 driver and SDL2. On Windows, use the MSYS2 CLANG64 terminal (see README).
# Clang by default; "make clean && make CXX=g++" uses GCC. (Plain ?= would not work: make predefines CXX.)
ifeq ($(origin CXX),default)
CXX      := clang++
endif
# "native" suits only the computer it is built on; to share the program: make clean && make ARCH=x86-64-v3
ARCH     ?= native
CXXFLAGS ?= -O3 -march=$(ARCH)
ifeq ($(OS),Windows_NT)
EXE      := .exe
else
THREADS  := -pthread
endif
CXXFLAGS += -std=c++20 -ffast-math -fno-finite-math-only -Wall -Wextra $(THREADS) -MMD -MP
SDL_CFLAGS := $(shell sdl2-config --cflags)
# -mwindows would hide everything the program prints
SDL_LIBS   := $(filter-out -mwindows,$(shell sdl2-config --libs))
SRC      := main physics site mansion lighthouse ship conservatory render audio
OBJ      := $(SRC:%=build/%.o)
# On Windows the program file gets an icon too, if the tool for it is there.
ifeq ($(OS),Windows_NT)
ifneq ($(shell command -v windres),)
RES      := build/icon.res.o
endif
endif

seven-orbs$(EXE): $(OBJ) $(RES)
	$(CXX) $^ -o $@ $(THREADS) $(SDL_LIBS)

build/%.o: src/%.cpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) $(SDL_CFLAGS) -c $< -o $@
build/render.o: assets/font.bin
build/main.o: assets/icon.rgba
build/icon.res.o: assets/icon.rc assets/icon.ico
	@mkdir -p build
	windres -I assets -O coff $< -o $@

build/physics_test$(EXE): tests/physics_test.cpp build/physics.o build/site.o build/mansion.o build/lighthouse.o build/ship.o build/conservatory.o
	$(CXX) $(CXXFLAGS) $^ -o $@

# Four seeds of every part, six at a time.
PARTS := bombard floors stairs walk lighthouse ship conservatory coast
test: build/physics_test$(EXE)
	@for p in $(PARTS); do for s in 1 2 3 4; do echo $$s $$p; done; done | xargs -P 6 -L 1 sh -c \
	  './build/physics_test $$0 $$1 > build/test-$$1-$$0.txt; r=$$?; cat build/test-$$1-$$0.txt; exit $$r'

# Browser version: one self-contained page, build/web/index.html. Needs the Emscripten SDK (see README).
EMCXX    ?= $(firstword $(shell command -v em++) $(HOME)/emsdk/upstream/emscripten/em++)
WEBFLAGS := -std=c++20 -O3 -msimd128 -ffast-math -fno-finite-math-only -Wall -Wextra -sUSE_SDL=2 -MMD -MP
WEBLINK  := -O3 -sUSE_SDL=2 -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2 -sALLOW_MEMORY_GROWTH -sINITIAL_MEMORY=128MB -sSTACK_SIZE=2MB \
            -sSINGLE_FILE -sENVIRONMENT=web --shell-file web/shell.html
WEBOBJ   := $(SRC:%=build/web/%.o)
web: build/web/index.html
build/web/index.html: $(WEBOBJ) web/shell.html
	$(EMCXX) $(WEBOBJ) -o $@ $(WEBLINK)
build/web/%.o: src/%.cpp
	@mkdir -p build/web
	$(EMCXX) $(WEBFLAGS) -c $< -o $@
build/web/render.o: assets/font.bin

run: seven-orbs$(EXE)
	./seven-orbs$(EXE)

clean:
	rm -rf build seven-orbs seven-orbs.exe
.PHONY: run test web clean
-include $(OBJ:.o=.d) $(WEBOBJ:.o=.d)
