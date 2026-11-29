# SPDX-License-Identifier: AGPL-3.0-only
# Copyright (C) 2026 Kerem Kilic (Ellic Studio)
# Microsoft CalcManager (MIT) object list + flags for the calculator app.
# Include from the top-level Makefile after base.mk:
#   include src/calculator/calcmanager.mk
#   OBJECTS += $(CALC_MANAGER_OBJS)
#   $(TARGET): $(CALC_MANAGER_OBJS)
#
# Does NOT touch global CPPFLAGS (JUCE .c files must not see the C++ shim).

CALC_MANAGER_ROOT ?= build/deps/calculator/src/CalcManager
CALC_MANAGER_OBJDIR ?= build/obj/calcmanager

CALC_MANAGER_CPPFLAGS := -isystem $(CALC_MANAGER_ROOT) -isystem $(CALC_MANAGER_ROOT)/Ratpack \
	-include src/calculator/calcmanager_shim.h

CALC_MANAGER_SRCS := \
	$(CALC_MANAGER_ROOT)/CalculatorHistory.cpp \
	$(CALC_MANAGER_ROOT)/CalculatorManager.cpp \
	$(CALC_MANAGER_ROOT)/ExpressionCommand.cpp \
	$(CALC_MANAGER_ROOT)/CEngine/calc.cpp \
	$(CALC_MANAGER_ROOT)/CEngine/CalcInput.cpp \
	$(CALC_MANAGER_ROOT)/CEngine/CalcUtils.cpp \
	$(CALC_MANAGER_ROOT)/CEngine/History.cpp \
	$(CALC_MANAGER_ROOT)/CEngine/Number.cpp \
	$(CALC_MANAGER_ROOT)/CEngine/Rational.cpp \
	$(CALC_MANAGER_ROOT)/CEngine/RationalMath.cpp \
	$(CALC_MANAGER_ROOT)/CEngine/scicomm.cpp \
	$(CALC_MANAGER_ROOT)/CEngine/scidisp.cpp \
	$(CALC_MANAGER_ROOT)/CEngine/scifunc.cpp \
	$(CALC_MANAGER_ROOT)/CEngine/scioper.cpp \
	$(CALC_MANAGER_ROOT)/CEngine/sciset.cpp \
	$(CALC_MANAGER_ROOT)/Ratpack/basex.cpp \
	$(CALC_MANAGER_ROOT)/Ratpack/conv.cpp \
	$(CALC_MANAGER_ROOT)/Ratpack/exp.cpp \
	$(CALC_MANAGER_ROOT)/Ratpack/fact.cpp \
	$(CALC_MANAGER_ROOT)/Ratpack/itrans.cpp \
	$(CALC_MANAGER_ROOT)/Ratpack/itransh.cpp \
	$(CALC_MANAGER_ROOT)/Ratpack/logic.cpp \
	$(CALC_MANAGER_ROOT)/Ratpack/num.cpp \
	$(CALC_MANAGER_ROOT)/Ratpack/rat.cpp \
	$(CALC_MANAGER_ROOT)/Ratpack/support.cpp \
	$(CALC_MANAGER_ROOT)/Ratpack/trans.cpp \
	$(CALC_MANAGER_ROOT)/Ratpack/transh.cpp

CALC_MANAGER_OBJS := $(patsubst $(CALC_MANAGER_ROOT)/%.cpp,$(CALC_MANAGER_OBJDIR)/%.o,$(CALC_MANAGER_SRCS))

$(CALC_MANAGER_OBJDIR)/%.o: $(CALC_MANAGER_ROOT)/%.cpp src/calculator/calcmanager.mk src/calculator/calcmanager-state.patch
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CALC_MANAGER_CPPFLAGS) $(CXXFLAGS) -Wno-unknown-pragmas -Wno-unused-parameter -Wno-sign-compare -Wno-switch -c "$<" -o "$@"

# Calculator app translation units need CalcManager include paths.
build/obj/calculator/%.o: src/calculator/%.cpp src/calculator/calcmanager.mk src/calculator/calcmanager-state.patch
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CALC_MANAGER_CPPFLAGS) $(CXXFLAGS) -Wall -Wextra -Werror -c $< -o $@
