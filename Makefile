NAME = VWGet
TYPE = APP
APP_MIME_SIG = application/x-vnd.slema-vwget
TARGET_DIR = .

SRCS = haiku/VWGet.cpp haiku/Download.cpp
RDEFS = haiku/VWGet.rdef
LIBS = be tracker curl $(STDCPPLIBS)
COMPILER_FLAGS = -std=c++17 $(shell pkg-config --cflags libcurl)
WARNINGS = ALL

DEVEL_DIRECTORY := $(shell findpaths -r "makefile_engine" B_FIND_PATH_DEVELOP_DIRECTORY)
include $(DEVEL_DIRECTORY)/etc/makefile-engine

$(OBJ_DIR)/VWGet.rsrc: artwork/VWGet.hvif
