CC ?= cc
CFLAGS ?= -O2 -std=c11 -Wall -Wextra -Wpedantic -Werror
CPPFLAGS := -Isrc/dsp
HOST_DIR := build/legacy-host
HOST_SO := $(HOST_DIR)/esspee.so
HOST_TEST := $(HOST_DIR)/test_esspee
SPECTRAL_TEST := $(HOST_DIR)/test_kdm_spectral
SCATTER_TEST := $(HOST_DIR)/test_scatter
SCATTER_PROBE := $(HOST_DIR)/scatter_probe
HADOU_TEST := $(HOST_DIR)/test_hadou
SLICER_TEST := $(HOST_DIR)/test_slicer

.PHONY: all test test-models test-legacy package cross install clean

all:
	$(MAKE) -C src/models all

$(HOST_DIR):
	mkdir -p $@

$(HOST_SO): src/dsp/esspee.c src/dsp/ko_da_ma.c src/dsp/ko_da_ma.h src/dsp/ko_da_ma_h_damp.inc src/dsp/ko_da_ma_l_damp.inc src/dsp/scatter.c src/dsp/scatter.h src/dsp/ha_dou.c src/dsp/ha_dou.h src/dsp/slicer.c src/dsp/slicer.h src/dsp/slicer_tables.inc src/dsp/esspee_dsp.h src/dsp/host/audio_fx_api_v2.h src/dsp/host/plugin_api_v1.h | $(HOST_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC -fvisibility=hidden -shared -o $@ src/dsp/esspee.c src/dsp/ko_da_ma.c src/dsp/scatter.c src/dsp/ha_dou.c src/dsp/slicer.c -lm

$(HOST_TEST): tests/test_esspee.c src/dsp/esspee_dsp.h src/dsp/host/audio_fx_api_v2.h src/dsp/host/plugin_api_v1.h | $(HOST_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ tests/test_esspee.c -ldl -lm

$(SPECTRAL_TEST): tests/test_kdm_spectral.c tests/fixtures/kdm_h_damp_spectral.inc tests/fixtures/kdm_l_damp_spectral.inc src/dsp/ko_da_ma.c src/dsp/ko_da_ma.h src/dsp/ko_da_ma_h_damp.inc src/dsp/ko_da_ma_l_damp.inc src/dsp/esspee_dsp.h | $(HOST_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ tests/test_kdm_spectral.c -lm

$(SCATTER_TEST): tests/test_scatter.c src/dsp/scatter.c src/dsp/scatter.h src/dsp/esspee_dsp.h | $(HOST_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ tests/test_scatter.c -lm

$(SCATTER_PROBE): tests/scatter_probe.c src/dsp/scatter.c src/dsp/scatter.h src/dsp/esspee_dsp.h | $(HOST_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ tests/scatter_probe.c -lm

$(HADOU_TEST): tests/test_hadou.c src/dsp/host/plugin_api_v1.h src/dsp/host/audio_fx_api_v2.h | $(HOST_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ tests/test_hadou.c -ldl -lm

$(SLICER_TEST): tests/test_slicer.c src/dsp/slicer.c src/dsp/slicer.h src/dsp/slicer_tables.inc src/dsp/esspee_dsp.h src/dsp/host/plugin_api_v1.h src/dsp/host/audio_fx_api_v2.h | $(HOST_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ tests/test_slicer.c src/dsp/slicer.c -ldl -lm

test: test-models test-legacy
	python3 tests/test_release_metadata.py

test-models:
	$(MAKE) -C src/models test

test-legacy: $(HOST_SO) $(HOST_TEST) $(SPECTRAL_TEST) $(SCATTER_TEST) $(HADOU_TEST) $(SLICER_TEST)
	python3 tests/test_manifest.py
	$(HOST_TEST) $(HOST_SO)
	$(SPECTRAL_TEST)
	$(SCATTER_TEST)
	$(HADOU_TEST) $(HOST_SO)
	$(SLICER_TEST) $(HOST_SO)

cross:
	./scripts/build.sh

package: cross

install: cross
	./scripts/install.sh

clean:
	rm -rf build dist
