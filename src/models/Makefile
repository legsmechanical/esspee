CXX ?= c++
CC ?= cc
OUT ?= ../../build/esspee-host
HOST_HEADERS := ../dsp/host
DAISY := vendor/daisy
LGPL := vendor/daisy-lgpl
DM404 := vendor/dm404
VENDOR_HEADERS := $(wildcard $(DM404)/*.h $(DAISY)/*/*.h $(LGPL)/*/*.h)
MEASURED := ../dsp
VENDOR_CPPFLAGS := -I$(DM404) -I$(DAISY) -I$(LGPL) -I$(MEASURED) \
	$(addprefix -I,$(sort $(dir $(filter-out $(DM404)/%,$(VENDOR_HEADERS)))))
DAISY_SOURCES := $(wildcard $(DAISY)/*/*.cpp)
LGPL_SOURCES := $(wildcard $(LGPL)/*/*.cpp)
MODEL_SOURCES := $(wildcard $(DM404)/*.cpp)
TARGET_SYSTEM ?= $(shell uname -s)
CXXFLAGS ?= -O2 -std=c++17
CFLAGS ?= -O2 -std=c11 -Wall -Wextra -Werror
MODULE := $(OUT)/esspee.so
LIBRARY := $(OUT)/libesspee-daisy.so
TEST := $(OUT)/test_esspee_models

ifeq ($(TARGET_SYSTEM),Darwin)
	SHARED := -dynamiclib
	LIB_ID := -Wl,-install_name,@rpath/libesspee-daisy.so
	RPATH := -Wl,-rpath,@loader_path
	EXPORTS := -Wl,-exported_symbol,_move_audio_fx_init_v2
	DL :=
else
	SHARED := -shared -Wl,-z,defs
	LIB_ID := -Wl,-soname,libesspee-daisy.so
	RPATH := -Wl,-rpath,'$$ORIGIN'
	EXPORTS := -Wl,--version-script=exports.map
	DL := -ldl
endif

.PHONY: all test

all: $(MODULE)

$(OUT):
	mkdir -p "$@"

$(LIBRARY): $(LGPL_SOURCES) $(VENDOR_HEADERS) Makefile | $(OUT)
	$(CXX) $(CXXFLAGS) $(VENDOR_CPPFLAGS) -include stddef.h -fPIC $(SHARED) $(LIB_ID) -o "$@" $(LGPL_SOURCES) $(LDFLAGS)

# The Ko-Da-Ma measured from the hardware is C.
$(OUT)/ko_da_ma.o: $(MEASURED)/ko_da_ma.c $(wildcard $(MEASURED)/*.h $(MEASURED)/*.inc) Makefile | $(OUT)
	$(CC) -O2 -std=c11 -Wall -Wextra -I$(MEASURED) -fPIC -fvisibility=hidden -c -o "$@" $<

$(MODULE): module.cpp catalog.inc labels.inc $(OUT)/ko_da_ma.o $(wildcard $(MEASURED)/*.inc) $(DAISY_SOURCES) $(MODEL_SOURCES) $(VENDOR_HEADERS) $(wildcard $(HOST_HEADERS)/*.h) $(LIBRARY) exports.map Makefile
	$(CXX) $(CXXFLAGS) $(VENDOR_CPPFLAGS) -I$(HOST_HEADERS) -fPIC -fvisibility=hidden \
		-fvisibility-inlines-hidden $(SHARED) $(EXPORTS) $(RPATH) -o "$@" \
		module.cpp $(DAISY_SOURCES) $(MODEL_SOURCES) "$(OUT)/ko_da_ma.o" "$(LIBRARY)" -lm $(LDFLAGS)

$(TEST): tests/test_dm404.c $(wildcard $(HOST_HEADERS)/*.h) Makefile | $(OUT)
	$(CC) $(CFLAGS) -I$(HOST_HEADERS) -o "$@" tests/test_dm404.c $(DL) -lm $(LDFLAGS)

test: $(MODULE) $(TEST)
	"$(TEST)" "$(MODULE)"
