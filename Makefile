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

TEST_OBJECTS := $(filter-out build/obj/main.o,$(OBJECTS)) build/obj/calculator_test.o
.PHONY: calculator-test
calculator-test: build/calculator-test
	./build/calculator-test

build/calculator-test: $(TEST_OBJECTS)
	$(CXX) $(TEST_OBJECTS) $(LDLIBS) -o $@

build/obj/calculator_test.o: tests/calculator.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -UNDEBUG -Wall -Wextra -Werror -c $< -o $@

-include $(CALC_MANAGER_OBJS:.o=.d) build/obj/calculator_test.d
