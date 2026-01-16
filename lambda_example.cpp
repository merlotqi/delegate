#include <iostream>
#include <string>

#include "delegate.hpp"

int main() {
  Delegate<void(std::string)> onMessageReceived;

  auto handle1 = onMessageReceived.add([](std::string msg) { std::cout << "Lambda 1 received: " << msg << std::endl; });

  int count = 0;
  auto handle2 = onMessageReceived.add([&count](std::string msg) {
    count++;
    std::cout << "Lambda 2 (Count: " << count << "): " << msg << std::endl;
  });

  onMessageReceived.broadcast("Hello Delegates!");

  onMessageReceived.remove(handle1);

  std::cout << "--- After removing handle1 ---" << std::endl;
  onMessageReceived("Second Message");

  return 0;
}