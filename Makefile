# SPDX-License-Identifier: AGPL-3.0-only
BASE_SRC := base/src
TARGET := build/mpc-calculator
APP_SOURCES := $(wildcard src/*.cpp src/*/*.cpp src/*/*/*.cpp)
include base/base.mk
include src/calculator/calcmanager.mk
OBJECTS += $(CALC_MANAGER_OBJS)
$(TARGET): $(CALC_MANAGER_OBJS)

FONT_FILE := build/deps/jetbrains-mono/JetBrainsMono-Regular.ttf
ifneq ($(wildcard $(FONT_FILE)),)
OBJECTS += build/obj/calculator_font.o
$(TARGET): build/obj/calculator_font.o
build/obj/calculator_font.o: src/calculator/calculator_font.S $(FONT_FILE)
	@mkdir -p $(@D)
	$(CC) -c $< -o $@
endif

# tinyexpr (zlib) parses graph formulas. Pinned and checked in src/calculator/dependencies.py.
# TE_POW_FROM_RIGHT: 2^3^2 = 2^9 and -x^2 = -(x^2), as on paper.
TINYEXPR := build/deps/tinyexpr
OBJECTS += build/obj/tinyexpr.o
$(TARGET): build/obj/tinyexpr.o
build/obj/tinyexpr.o: $(TINYEXPR)/tinyexpr.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -DTE_POW_FROM_RIGHT -c $< -o $@
build/obj/calculator/graph.o: private CPPFLAGS += -isystem $(TINYEXPR)

SPLASH_FILE := build/assets/sampleboot.png
OBJECTS += build/obj/calculator_splash.o
$(TARGET): build/obj/calculator_splash.o

$(SPLASH_FILE): assets/splash/splash4-3.png tools/make_art.py
	python3 tools/make_art.py $@

build/obj/calculator_splash.o: src/calculator/calculator_splash.S $(SPLASH_FILE)
	@mkdir -p $(@D)
	$(CC) -c $< -o $@

TEST_SUPPORT := $(filter-out build/obj/main.o,$(OBJECTS))
TEST_OBJECTS := $(TEST_SUPPORT) build/obj/calculator_test.o
STRESS_OBJECTS := $(TEST_SUPPORT) build/obj/calculator_stress_test.o
ORACLE_OBJECTS := build/obj/calculator/calculator.o $(CALC_MANAGER_OBJS) build/obj/calculator_cli_test.o

# Use a fresh build tree for instrumented tests. Keep the dependency objects unchanged.
ifneq ($(strip $(CALCULATOR_CHECK_FLAGS)),)
$(patsubst src/%.cpp,build/obj/%.o,$(APP_SOURCES)) build/obj/calculator_test.o build/obj/calculator_stress_test.o: private CXXFLAGS += $(CALCULATOR_CHECK_FLAGS)
LDLIBS += $(CALCULATOR_CHECK_FLAGS)
endif
.PHONY: calculator-test
calculator-test: build/calculator-test
	./build/calculator-test

build/calculator-test: $(TEST_OBJECTS)
	$(CXX) $(TEST_OBJECTS) $(LDLIBS) -Wl,--wrap=write,--wrap=mkstemp,--wrap=fsync,--wrap=close -o $@

build/calculator-stress: $(STRESS_OBJECTS)
	$(CXX) $(STRESS_OBJECTS) $(LDLIBS) -o $@

build/calculator-cli: $(ORACLE_OBJECTS)
	$(CXX) $(ORACLE_OBJECTS) $(LDLIBS) -o $@

build/obj/%_test.o: tests/%.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -UNDEBUG -Wall -Wextra -Werror -c $< -o $@

-include $(CALC_MANAGER_OBJS:.o=.d) build/obj/calculator_test.d build/obj/calculator_stress_test.d build/obj/calculator_cli_test.d
