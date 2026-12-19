# Host tests for the display logic. Needs only g++ (or clang++).
#   make -C tests          build and run
#   make -C tests clean
CXX ?= g++
CXXFLAGS ?= -std=c++17 -O1 -g -Wall -Wextra -Wno-unused-parameter -fsanitize=address,undefined

run: test_bms_logic
	./test_bms_logic

test_bms_logic: test_bms_logic.cpp ../firmware/include/bms_logic.h
	$(CXX) $(CXXFLAGS) -o $@ test_bms_logic.cpp

clean:
	rm -f test_bms_logic

.PHONY: run clean
