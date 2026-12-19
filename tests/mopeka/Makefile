# Runs fake Mopeka adverts through ESPHome's real parser and decoder source, on a PC.
#   make -C tests/mopeka ESPHOME=/path/to/venv/lib/python3.x/site-packages
ESPHOME ?= $(shell python3 -c "import esphome,os;print(os.path.dirname(os.path.dirname(esphome.__file__)))" 2>/dev/null)
CXX ?= c++
C = $(ESPHOME)/esphome/components
SRC = test_mopeka.cpp $(C)/mopeka_pro_check/mopeka_pro_check.cpp $(C)/ble_device_base/ble_device.cpp
run: test_mopeka
	./test_mopeka
test_mopeka: $(SRC) ../../firmware/include/bms_logic.h ../../firmware/include/mopeka_fake.h
	$(CXX) -std=c++20 -O1 -g -fsanitize=address,undefined -Istub -I$(ESPHOME) -o $@ $(SRC)
clean:
	rm -rf test_mopeka test_mopeka.dSYM
.PHONY: run clean
