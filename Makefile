# Mansion Breaker. Needs clang, an OpenGL 4.6 driver and SDL2. On Windows, use the MSYS2 CLANG64 terminal (see README).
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
SRC      := main physics mansion render audio
OBJ      := $(SRC:%=build/%.o)

mansion$(EXE): $(OBJ)
	$(CXX) $^ -o $@ $(THREADS) $(SDL_LIBS)

build/%.o: src/%.cpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) $(SDL_CFLAGS) -c $< -o $@
build/render.o: assets/font.bin

build/physics_test$(EXE): tests/physics_test.cpp build/physics.o build/mansion.o
	$(CXX) $(CXXFLAGS) $^ -o $@

# Four seeds, two at a time.
test: build/physics_test$(EXE)
	@seq 1 4 | xargs -P 2 -I{} sh -c './build/physics_test {} > build/seed{}.txt; r=$$?; cat build/seed{}.txt; exit $$r'

run: mansion$(EXE)
	./mansion$(EXE)

clean:
	rm -rf build mansion mansion.exe
.PHONY: run test clean
-include $(OBJ:.o=.d)
