#include <cmath>
#include <iostream>

#include "delegate.hpp"

float SquareRoot(float val) {
  std::cout << "Calculating square root of " << val << std::endl;
  return std::sqrt(val);
}

float DoubleValue(float val) {
  std::cout << "Calculating double of " << val << std::endl;
  return val * 2.0f;
}

int main() {
  Delegate<float(float)> mathOps;

  mathOps.add(SquareRoot);
  mathOps.add(DoubleValue);

  std::cout << "Broadcasting 16.0f..." << std::endl;
  std::vector<float> results = mathOps.broadcast(16.0f);

  std::cout << "Results: ";
  for (float r : results) {
    std::cout << r << " ";
  }
  std::cout << std::endl;

  mathOps.remove(SquareRoot);
  std::cout << "Remaining listeners: " << mathOps.size() << std::endl;

  return 0;
}