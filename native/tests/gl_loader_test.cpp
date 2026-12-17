// Exercises the portable entry point without requiring a display server.
#include "ClickFX.hpp"
#include <cstdio>
#include <stdexcept>
#include <string_view>

#ifdef _WIN32
#define TEST_CALL __stdcall
#else
#define TEST_CALL
#endif
namespace {
const unsigned char *TEST_CALL missingContext(unsigned) {
  return nullptr;
}
const unsigned char *TEST_CALL oldContext(unsigned) {
  return reinterpret_cast<const unsigned char *>("2.1 Mock");
}
void TEST_CALL oldVersion(unsigned, int *value) {
  *value = 2;
}

void expectFailure(const std::function<void *(const char *)> &resolver, std::string_view text) {
  try {
    ba::makeGLFrom(resolver);
  } catch (const std::exception &e) {
    if (std::string_view(e.what()).find(text) != std::string_view::npos)
      return;
    throw;
  }
  throw std::runtime_error("Unexpected GL initialization success");
}
} // namespace

int main() try {
  expectFailure({}, "resolver");
  expectFailure([](const char *) -> void * { return nullptr; }, "glGetString");
  expectFailure([](const char *) { return reinterpret_cast<void *>(&missingContext); }, "current");
  expectFailure(
      [](const char *name) -> void * {
        if (std::string_view(name) == "glGetString")
          return reinterpret_cast<void *>(&oldContext);
        if (std::string_view(name) == "glGetIntegerv")
          return reinterpret_cast<void *>(&oldVersion);
        return nullptr;
      },
      "OpenGL 3.3");
} catch (const std::exception &e) {
  std::fprintf(stderr, "%s\n", e.what());
  return 1;
}
