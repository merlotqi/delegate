CXX = g++
CXXFLAGS = -std=c++17 -Wall -Wextra -pthread -O2

SOURCES = lambda_example.cpp functional_example.cpp class_example.cpp
TARGETS = $(SOURCES:.cpp=)

DEPS = delegate.hpp

all: $(TARGETS)

%: %.cpp $(DEPS)
	$(CXX) $(CXXFLAGS) $< -o $@

clean:
	rm -f $(TARGETS)

run: all
	@echo "--- Running Lambda Example ---"
	./lambda_example
	@echo "\n--- Running Functional Example ---"
	./functional_example
	@echo "\n--- Running Class Example ---"
	./class_example

.PHONY: all clean run