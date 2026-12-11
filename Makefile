# ps5-native-app-boilerplate - Linux/WSL build entry points.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

SHELL := /bin/bash
.DEFAULT_GOAL := app

-include .env

APP_DEFINITIONS ?=
APP_CXXFLAGS ?=
APP_INCLUDE_PATHS ?=
APP_STATIC_ARCHIVES ?=
APP_IMPORT_STUBS ?=
APP_RUNTIME_MODULES ?=
PACBREW_PACKAGES ?=
PACBREW_INCLUDE_PATHS ?=
PACBREW_STATIC_ARCHIVES ?=
PS5_HOST ?=
FTP_PORT ?= 2121
PS5_FTP_USER ?= anonymous
PS5_FTP_PASSWORD ?= codex
DEPLOY_DRY_RUN ?= 0
TITLE_ID ?=
APP_NAME ?=
APP_CATEGORY ?= game
CONTENT_SUFFIX ?=
HOST_CXX ?= clang++
BUILD_JOBS ?= $(shell nproc 2>/dev/null || echo 2)
USE_CCACHE ?= 1
# Prefix for compile commands; empty with USE_CCACHE=0 or without ccache.
CCACHE := $(if $(filter 0,$(USE_CCACHE)),,$(shell command -v ccache 2>/dev/null))
export BUILD_JOBS USE_CCACHE
HOST_TEST_CXXFLAGS ?= -std=c++20 -O2 -Wall -Wextra -Wpedantic -Werror \
	-ffunction-sections -fdata-sections
HOST_TEST_LDFLAGS ?= -Wl,--gc-sections
GTEST_ARGS ?=
export APP_DEFINITIONS APP_CXXFLAGS APP_INCLUDE_PATHS APP_STATIC_ARCHIVES APP_IMPORT_STUBS APP_RUNTIME_MODULES
export PACBREW_PACKAGES PACBREW_INCLUDE_PATHS PACBREW_STATIC_ARCHIVES
export PS5_HOST FTP_PORT PS5_FTP_USER PS5_FTP_PASSWORD DEPLOY_DRY_RUN
export TITLE_ID APP_NAME APP_CATEGORY CONTENT_SUFFIX

RUNTIME := runtime/libc.prx
RUNTIME_INPUTS := tools/rebuild-libc.sh tools/build-host-tools.sh tools/ninja-build.sh \
	$(wildcard tooling/native/*.cpp tooling/native/*.hpp) \
	$(wildcard tooling/native/runtime/*.txt)
OPENGL_SDK := .deps/ps5-opengl/current
APP_DEFINITIONS += SDL_MAIN_HANDLED SDL_STATIC_LIB USING_GENERATED_CONFIG_H GL_GLEXT_PROTOTYPES=1
UI_KIT := .deps/ui-kit/stage
APP_INCLUDE_PATHS += include src $(UI_KIT)/src vendor/ps5/sdl/include vendor/ps5/sdl/include/SDL2 $(OPENGL_SDK)/include
APP_INCLUDE_PATHS += .deps/native/harfbuzz/src vendor/stb
# The OpenGL link group brings the C++ runtime (libc++, libc++abi, libunwind).
APP_STATIC_ARCHIVES += vendor/ps5/sdl/lib/libSDL2.a .deps/ps5-opengl/libps5opengl-group.a
APP_IMPORT_STUBS += vendor/ps5/sdk/stubs/libSceOpusDec_stub.a vendor/ps5/sdk/stubs/libSceOpusCeltDec_stub.a \
	$(OPENGL_SDK)/lib/libSceAgc.so $(OPENGL_SDK)/lib/libSceAgcDriver.so
PS5_OPENGL_PREFIX ?=
export PS5_OPENGL_PREFIX
PACBREW_INCLUDE_PATHS += include
PACBREW_STATIC_ARCHIVES += lib/libsqlite3.a
PACBREW_PACKAGES += libcurl

HOST_UNIT_TEST := build/tests/radio_text_tests

.PHONY: preview all app build init doctor test test-deps test-unit test-integration libc deps deps-all deps-verify deps-outdated deps-update deps-bundle pacbrew pacbrew-list assets-check format format-check tidy lint check deploy undeploy clean distclean help

all: app
build: app

init:
	@printf '%s\n' '==> [init] Configuring the application identity in sce_sys/param.json'
	@bash tools/init-project.sh sce_sys/param.json

doctor:
	@printf '%s\n' '==> [doctor] Checking the Linux/WSL host without changing it'
	@bash tools/doctor.sh

test: test-unit test-integration

test-deps:
	@printf '%s\n' '==> [test-deps] Fetching the pinned host-only GoogleTest source'
	@bash tools/setup-test-dependencies.sh >/dev/null

test-unit: $(HOST_UNIT_TEST)
	@printf '%s\n' '==> [test-unit] Running host-native GoogleTest application tests'
	@$(HOST_UNIT_TEST) $(GTEST_ARGS)

$(HOST_UNIT_TEST): tests/test_radio_text.cpp tests/test_import_stubs.cpp src/radio_text.cpp src/radio_text.hpp tests/test_radio_timeshift.cpp src/radio_timeshift.cpp src/radio_timeshift.hpp tests/test_radio_history.cpp src/radio_history.cpp src/radio_history.hpp tests/test_radio_sun.cpp src/radio_sun.cpp src/radio_sun.hpp tests/test_radio_alarm.cpp src/radio_alarm.cpp src/radio_alarm.hpp tooling/native/elf_object.cpp tooling/native/elf_object.hpp tools/setup-test-dependencies.sh | test-deps
	@printf '%s\n' '==> [test-unit] Compiling the host-native GoogleTest binary'
	@mkdir -p -- $(@D)
	@gtest=$$(bash tools/setup-test-dependencies.sh); \
		$(CCACHE) $(HOST_CXX) -std=c++20 -O2 -pthread \
			-isystem "$$gtest/googletest/include" -I"$$gtest/googletest" \
			-c "$$gtest/googletest/src/gtest-all.cc" -o $(@D)/gtest-all.o & \
		$(CCACHE) $(HOST_CXX) -std=c++20 -O2 -pthread \
			-isystem "$$gtest/googletest/include" -I"$$gtest/googletest" \
			-c "$$gtest/googletest/src/gtest_main.cc" -o $(@D)/gtest-main.o & \
		for source in tests/test_radio_text.cpp tests/test_import_stubs.cpp src/radio_text.cpp tooling/native/elf_object.cpp tests/test_radio_timeshift.cpp src/radio_timeshift.cpp tests/test_radio_history.cpp src/radio_history.cpp tests/test_radio_sun.cpp src/radio_sun.cpp tests/test_radio_alarm.cpp src/radio_alarm.cpp; do \
			$(CCACHE) $(HOST_CXX) $(HOST_TEST_CXXFLAGS) -pthread -Isrc -Itooling/native \
				-isystem "$$gtest/googletest/include" \
				-c "$$source" -o "$(@D)/$$(basename "$${source%.*}").o" & \
		done; \
		wait || exit 1; \
		for object in gtest-all gtest-main test_radio_text test_import_stubs radio_text elf_object test_radio_timeshift radio_timeshift test_radio_history radio_history test_radio_sun radio_sun test_radio_alarm radio_alarm; do \
			test -s "$(@D)/$$object.o" || { echo "unit test compile failed: $$object" >&2; exit 1; }; \
		done; \
		$(HOST_CXX) $(HOST_TEST_CXXFLAGS) -pthread \
			$(@D)/test_radio_text.o $(@D)/test_import_stubs.o $(@D)/radio_text.o $(@D)/elf_object.o \
			$(@D)/test_radio_timeshift.o $(@D)/radio_timeshift.o \
			$(@D)/test_radio_history.o $(@D)/radio_history.o \
			$(@D)/test_radio_sun.o $(@D)/radio_sun.o \
			$(@D)/test_radio_alarm.o $(@D)/radio_alarm.o \
			$(@D)/gtest-all.o $(@D)/gtest-main.o \
			$(HOST_TEST_LDFLAGS) -o $@

test-integration:
	@printf '%s\n' '==> [test-integration] Running host tooling, UI, and codec regression tests'
	@python3 -m unittest discover -s tests -p 'test_*.py' -v
	@bash tools/run-radio-checks.sh

# Every pin is in deps.json; tools/deps.py and docs/DEPENDENCIES.md explain the rest.
deps: test-deps
	@printf '%s\n' '==> [deps] Fetching declared native dependencies'
	@bash tools/setup-native-dependencies.sh
	@bash tools/setup-pacbrew-dependencies.sh --environment
	@python3 tools/deps.py fetch --group native --group opengl >/dev/null

deps-all:
	@printf '%s\n' '==> [deps] Fetching every entry of deps.json'
	@python3 tools/deps.py fetch

deps-verify:
	@python3 tools/deps.py verify

deps-outdated:
	@python3 tools/deps.py outdated

# make deps-update NAME=<entry>|all [TO=<tag, branch or commit>]
deps-update:
	@test -n "$(NAME)" || { echo 'usage: make deps-update NAME=<entry>|all [TO=<version>]' >&2; exit 2; }
	@python3 tools/deps.py update $(if $(filter all,$(NAME)),--all,$(NAME)) $(if $(TO),--to $(TO))

deps-bundle:
	@mkdir -p dist
	@python3 tools/deps.py bundle dist/$(notdir $(CURDIR))-source.tar.gz

pacbrew:
	@printf '%s\n' '==> [pacbrew] Fetching the pinned prebuilt ports sysroot'
	@bash tools/setup-pacbrew-dependencies.sh --all

pacbrew-list:
	@printf '%s\n' '==> [pacbrew] Listing available pkg-config modules'
	@bash tools/setup-pacbrew-dependencies.sh --list

assets-check:
	@printf '%s\n' '==> [assets] Validating icon, backgrounds, and selection audio'
	@bash tools/validate-assets.sh

libc:
	@printf '%s\n' '==> [libc] Rebuilding and verifying the clean-room runtime'
	@bash tools/rebuild-libc.sh

$(RUNTIME): $(RUNTIME_INPUTS)
	@printf '%s\n' '==> [libc] Generating the missing or outdated runtime'
	@bash tools/rebuild-libc.sh

opengl:
	@printf '%s\n' '==> [opengl] Preparing the ps5-opengl SDK link group'
	@bash tools/prepare-opengl.sh

app: $(RUNTIME) opengl
	@printf '%s\n' '==> [app] Compiling, linking, signing, and assembling the app folder'
	@bash tools/build.sh Folder

# The interface on this PC against made-up stations: PNGs in build/preview
# (RADIO_REEL=1 adds an animated tour.webp). Needs Mesa's EGL and Pillow.
preview:
	@bash tools/host-preview.sh

deploy:
	@printf '%s\n' '==> [deploy] Building and publishing the app folder over FTP'
	@bash tools/deploy.sh

undeploy:
	@printf '%s\n' '==> [undeploy] Removing staged development files for this title over FTP'
	@bash tools/deploy.sh undeploy

format:
	@printf '%s\n' '==> [format] Formatting C and C++ sources'
	@bash tools/run_clang_format.sh

format-check:
	@printf '%s\n' '==> [format] Checking C and C++ formatting'
	@bash tools/run_clang_format.sh --check

tidy:
	@printf '%s\n' '==> [tidy] Running Clang static analysis'
	@bash tools/run_clang_tidy.sh

lint:
	@printf '%s\n' '==> [lint] Running source, metadata, and shell checks'
	@bash tools/lint.sh

check: lint test app

clean:
	@printf '%s\n' '==> [clean] Removing generated build outputs'
	@rm -rf -- build dist
	@rm -f -- $(RUNTIME)

distclean: clean
	@printf '%s\n' '==> [distclean] Removing downloaded dependency caches'
	@rm -rf -- .deps

help:
	@printf '%s\n' \
	  'make                 Generate libc.prx and build the ProsperoRadio folder' \
	  'make init TITLE_ID=PPSA12345 APP_NAME="My App"  Configure app identity' \
	  'make doctor          Check required and optional Linux/WSL tools' \
	  'make test            Run all host unit and integration tests' \
	  'make test-deps       Fetch verified host-only GoogleTest source' \
	  'make test-unit       Run host-native GoogleTest application tests' \
	  'make test-integration  Run host tooling integration tests' \
	  'make deps            Fetch native dependencies into .deps/' \
	  'make deps-all        Fetch every entry of deps.json' \
	  'make deps-verify     Check fetched dependencies against deps.json' \
	  'make deps-outdated   List entries with a newer upstream release' \
	  'make deps-update NAME=<entry>|all [TO=<version>]  Move pins to newer releases' \
	  'make deps-bundle     Archive the bundled upstream sources into dist/' \
	  'make pacbrew         Fetch the pinned PacBrew ports sysroot' \
	  'make pacbrew-list    List PacBrew pkg-config module names' \
	  'make assets-check    Validate the current presentation assets' \
	  'make libc            Force a deterministic runtime/libc.prx rebuild' \
	  'make format          Apply the shared Clang formatting policy' \
	  'make format-check    Check formatting without modifying files' \
	  'make tidy            Run the shared Clang static-analysis policy' \
	  'make lint            Run format, tidy, metadata, and shell checks' \
	  'make check           Run lint and build the skeleton app' \
	  'make preview         Render the interface on this PC to PNG (build/preview)' \
	  'make deploy PS5_HOST=<address>  Build and FTP-deploy the app folder' \
	  'make undeploy PS5_HOST=<address>  Remove this title from /data/homebrew' \
	  'Build variables:     APP_DEFINITIONS, APP_CXXFLAGS, APP_INCLUDE_PATHS, APP_STATIC_ARCHIVES, APP_IMPORT_STUBS, APP_RUNTIME_MODULES' \
	  'PacBrew variables:   PACBREW_PACKAGES, PACBREW_INCLUDE_PATHS, PACBREW_STATIC_ARCHIVES' \
	  'Deploy variables:    FTP_PORT=2121, DEPLOY_DRY_RUN=0|1' \
	  'Local defaults:      Copy .env.example to the ignored .env file' \
	  'make clean           Remove build/, dist/, and generated libc.prx' \
	  'make distclean       Also remove the ignored .deps/ cache'
