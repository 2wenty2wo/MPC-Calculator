# SPDX-License-Identifier: AGPL-3.0-only
BASE_SRC := base/src
TARGET := build/mpc-calculator
APP_SOURCES := $(wildcard src/*.cpp src/*/*.cpp src/*/*/*.cpp)
include base/base.mk
