#include "../ezpp.hpp"

#include <cstdlib>
#include <iostream>
#include <thread>

template<unsigned bit>
void walk(unsigned path, unsigned depth) {
  EZPP();
  if (depth == 0) return;
  if (path & 1) walk<1>(path >> 1, depth - 1);
  else walk<0>(path >> 1, depth - 1);
}

void scope() { EZPP(); }

int main(int argc, char** argv) {
  if (argc != 2) return 2;
  const std::string mode = argv[1];
  const bool tree = mode == "tree";
  const bool recursive = mode == "flat_recursive";
  const int workers = mode == "flat4" ? 4 : 1;
  if (!tree && !recursive && mode != "flat4" && mode != "flat1") return 2;
  EZPP_ADD_OPTION(EZPP_OPT_FORCE_ENABLE | EZPP_OPT_QUIET);
  if (tree) {
    EZPP_ADD_OPTION(EZPP_OPT_CALL_TREE);
    for (unsigned path = 0; path < 1024; ++path) walk<0>(path, 10);
  } else if (recursive) {
    walk<0>(0, 10);
  } else {
    scope();
  }

  const auto start = std::chrono::steady_clock::now();
  if (tree || recursive) {
    for (unsigned i = 0; i < 200000; ++i) walk<0>(tree ? (i * 37) % 1024 : 0, 10);
  } else if (workers == 1) {
    for (int i = 0; i < 2000000; ++i) scope();
  } else {
    std::vector<std::thread> threads;
    for (int t = 0; t < workers; ++t) {
      threads.emplace_back([] { for (int i = 0; i < 400000; ++i) scope(); });
    }
    for (auto& thread : threads) thread.join();
  }
  const auto elapsed = std::chrono::steady_clock::now() - start;
  const auto entries = tree || recursive ? 2200000 : workers == 1 ? 2000000 : 1600000;
  std::cout << std::chrono::duration<double, std::nano>(elapsed).count() / entries << '\n';
}
