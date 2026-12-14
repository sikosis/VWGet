NAME = VWGet
TYPE = APP
APP_MIME_SIG = application/x-vnd.slema-vwget
TARGET_DIR = .

SRCS = haiku/VWGet.cpp haiku/Download.cpp haiku/AboutWindow.cpp
RDEFS = haiku/VWGet.rdef
LIBS = be tracker curl $(STDCPPLIBS)
CXXFLAGS += -std=c++17 $(shell pkg-config --cflags libcurl)
WARNINGS = ALL

DEVEL_DIRECTORY := $(shell findpaths -r "makefile_engine" B_FIND_PATH_DEVELOP_DIRECTORY)
include $(DEVEL_DIRECTORY)/etc/makefile-engine

# List the object inputs explicitly for Shinko's build analysis.
$(OBJ_DIR)/VWGet.o: haiku/VWGet.cpp
$(OBJ_DIR)/Download.o: haiku/Download.cpp
$(OBJ_DIR)/AboutWindow.o: haiku/AboutWindow.cpp
$(OBJ_DIR)/VWGet.rsrc: artwork/VWGet.hvif

.PHONY: run
run: $(TARGET)
	"$(abspath $(TARGET))"

PACKAGE_INFO := packaging/PackageInfo.in
PACKAGE_NAME := $(shell sed -n 's/^name //p' $(PACKAGE_INFO))
PACKAGE_VERSION := $(shell sed -n 's/.*short_info = "VWGet v\([0-9][0-9]*\.[0-9][0-9]*\)".*/\1/p' $(RDEFS))
PACKAGE_REVISION ?= 1
PACKAGE_ARCH ?= $(shell getarch 2>/dev/null)
HPKG_OUTPUT_DIR ?= $(abspath dist)

.PHONY: hpkg
hpkg: $(TARGET) $(PACKAGE_INFO) LICENSE
	@set -eu; \
	command -v package >/dev/null 2>&1 || { echo "Haiku's package command was not found." >&2; exit 1; }; \
	test -n "$(PACKAGE_VERSION)" || { echo "Cannot read the version from $(RDEFS)." >&2; exit 1; }; \
	test -n "$(PACKAGE_ARCH)" || { echo "Cannot determine the package architecture with getarch." >&2; exit 1; }; \
	case "$(PACKAGE_REVISION)" in \
		''|0*|*[!0-9]*) echo "PACKAGE_REVISION must be a positive integer without leading zeroes." >&2; exit 1 ;; \
	esac; \
	mkdir -p "$(HPKG_OUTPUT_DIR)"; \
	filename="$(PACKAGE_NAME)-$(PACKAGE_VERSION)-$(PACKAGE_REVISION)-$(PACKAGE_ARCH).hpkg"; \
	output="$(HPKG_OUTPUT_DIR)/$$filename"; \
	if [ -e "$$output" ] || [ -L "$$output" ]; then \
		echo "Package already exists: $$output. Use a new PACKAGE_REVISION." >&2; exit 1; \
	fi; \
	stage=$$(mktemp -d "$(HPKG_OUTPUT_DIR)/.vwget-package.XXXXXX"); \
	trap 'rm -rf "$$stage"' EXIT; \
	trap 'exit 1' HUP INT TERM; \
	mkdir -p "$$stage/root/apps" "$$stage/root/bin" \
		"$$stage/root/data/deskbar/menu/Applications" "$$stage/root/data/licenses/VWGet"; \
	copyattr --data -- "$(TARGET)" "$$stage/root/apps/VWGet"; \
	ln -s ../apps/VWGet "$$stage/root/bin/VWGet"; \
	ln -s ../../../../apps/VWGet "$$stage/root/data/deskbar/menu/Applications/VWGet"; \
	cp LICENSE "$$stage/root/data/licenses/VWGet/LICENSE"; \
	sed -e 's/@VERSION@/$(PACKAGE_VERSION)/g' -e 's/@REVISION@/$(PACKAGE_REVISION)/g' \
		-e 's/@ARCH@/$(PACKAGE_ARCH)/g' "$(PACKAGE_INFO)" > "$$stage/root/.PackageInfo"; \
	package create -C "$$stage/root" "$$stage/$$filename"; \
	mv -n "$$stage/$$filename" "$$output"; \
	test ! -e "$$stage/$$filename" || { echo "Package already exists: $$output." >&2; exit 1; }; \
	echo "Created $$output"; \
	if command -v umami >/dev/null 2>&1; then \
		umami publish "$$output" || { \
			status=$$?; \
			printf 'Publish failed. Retry with: umami publish "%s"\n' "$$output" >&2; \
			exit "$$status"; \
		}; \
	else \
		echo "umami was not found in PATH. Package saved locally." >&2; \
	fi
