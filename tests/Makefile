# Desktop unit tests: the component against stub ESPHome headers and real EH-60 messages.
CXX ?= c++
CXXFLAGS ?= -std=gnu++20 -Wall -Wextra -Werror -Wno-unused-parameter -Wno-unused-const-variable
SRC = ../components/ouman_eh60

test: test_ouman_eh60
	./test_ouman_eh60

test_ouman_eh60: test_ouman_eh60.cpp $(SRC)/ouman_eh60.cpp $(SRC)/ouman_eh60.h $(SRC)/ouman_parse.cpp $(SRC)/ouman_parse.h
	$(CXX) $(CXXFLAGS) -Istubs -I$(SRC) -o $@ test_ouman_eh60.cpp $(SRC)/ouman_eh60.cpp $(SRC)/ouman_parse.cpp

clean:
	rm -f test_ouman_eh60

.PHONY: test clean
