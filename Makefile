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
