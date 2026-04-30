CXX ?= g++
CXXFLAGS = -std=c++17 -Wall -Wextra -pthread -O2

SOURCES = lambda_example.cpp functional_example.cpp class_example.cpp library_example.cpp template_example.cpp
TARGETS = $(SOURCES:.cpp=)

DEPS = delegate.hpp

all: $(TARGETS)

%: %.cpp $(DEPS)
	$(CXX) $(CXXFLAGS) $< -o $@

test_delegate: test_delegate.cpp $(DEPS)
	$(CXX) $(CXXFLAGS) -o $@ $<

test: test_delegate
	./test_delegate

clean:
	rm -f $(TARGETS) test_delegate

run: all
	@echo "--- Running Lambda Example ---"
	./lambda_example
	@echo "\n--- Running Functional Example ---"
	./functional_example
	@echo "\n--- Running Class Example ---"
	./class_example
	@echo "\n--- Running Template Example ---"
	./template_example
	@echo "\n--- Running Library Example ---"
	./library_example

.PHONY: all clean run test_delegate test