# Host simulator: real screens + LVGL 9.6 on the PC, driven by simulated taps.
# LVGL ?= path to an lvgl v9.6.0 checkout (git clone --depth 1 -b v9.6.0 https://github.com/lvgl/lvgl)
LVGL ?= /tmp/lvgl
OUT ?= shots
CFLAGS = -O1 -g -I. -I$(LVGL) -DLV_CONF_INCLUDE_SIMPLE
CXXFLAGS = $(CFLAGS) -std=c++17 -Istub -I../../firmware/include -fsanitize=address,undefined
LV_SRC := $(shell find $(LVGL)/src -name '*.c')
LV_OBJ := $(patsubst $(LVGL)/src/%.c,build/lvgl/%.o,$(LV_SRC))

all: run
build/lvgl/%.o: $(LVGL)/src/%.c lv_conf.h
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) -c $< -o $@
build/liblvgl.a: $(LV_OBJ)
	ar rcs $@ $^
build/sim: sim.cpp build/liblvgl.a ../../firmware/include/bms_ui.h ../../firmware/include/bms_logic.h
	$(CXX) $(CXXFLAGS) sim.cpp build/liblvgl.a -lm -o $@
run: build/sim
	@mkdir -p $(OUT)
	ASAN_OPTIONS=detect_leaks=0 ./build/sim $(OUT)
	python3 topng.py $(OUT)
clean:
	rm -rf build $(OUT)
.PHONY: all run clean
