CXX      ?= g++
CXXFLAGS ?= -std=c++11 -Wall -Wextra -Iinclude

SRC = src/main.cpp src/DBCParser.cpp src/ASCParser.cpp src/Decoder.cpp src/OutputWriter.cpp src/CompatibilityValidator.cpp
TEST_SRC = tests/test_decoder.cpp src/DBCParser.cpp src/ASCParser.cpp src/Decoder.cpp src/OutputWriter.cpp src/CompatibilityValidator.cpp

all: can_decoder can_decoder_tests

can_decoder: $(SRC)
	$(CXX) $(CXXFLAGS) $(SRC) -o can_decoder

can_decoder_tests: $(TEST_SRC)
	$(CXX) $(CXXFLAGS) $(TEST_SRC) -o can_decoder_tests

test: can_decoder_tests
	./can_decoder_tests

clean:
	rm -f can_decoder can_decoder_tests

.PHONY: all test clean
