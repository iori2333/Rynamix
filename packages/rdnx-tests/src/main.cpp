#include <exception>
#include <print>

int testMain();
int main() try { return testMain(); } catch (const std::exception &error) {
  std::println(stderr, "{}", error.what());
  return 1;
}
