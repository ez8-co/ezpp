#include "../ezpp.hpp"

#include <cstdlib>
#include <iostream>
#include <thread>

#ifdef _MSC_VER
#define NOINLINE __declspec(noinline)
#else
#define NOINLINE __attribute__((noinline))
#endif

constexpr unsigned key_space = 1 << 15;

NOINLINE std::vector<unsigned> prepare_queries() {
  EZPP();
  std::vector<unsigned> queries(1 << 15);
  std::uint32_t state = 42;
  for (auto& query : queries) {
    state = state * 1664525u + 1013904223u;
    query = (state >> 12) % key_space;
  }
  return queries;
}

NOINLINE unsigned scan_batch(const std::vector<unsigned>& keys, const std::vector<unsigned>& queries) {
  EZPP();
  unsigned matches = 0;
  for (unsigned value : queries)
    matches += std::find(keys.begin(), keys.end(), value) != keys.end();
  return matches;
}

NOINLINE unsigned index_batch(const std::vector<unsigned char>& index, const std::vector<unsigned>& queries) {
  EZPP();
  unsigned matches = 0;
  for (unsigned value : queries) matches += index[value];
  return matches;
}

NOINLINE void await_batch() {
  EZPP();
  std::this_thread::sleep_for(std::chrono::milliseconds(3));
}

NOINLINE std::uint64_t run_batches(const std::string& kind, bool indexed, long rounds) {
  EZPP();
  std::vector<unsigned> keys;
  for (unsigned i = 0; i < key_space / 4; ++i) keys.push_back((i * 37) % key_space);
  const auto queries = prepare_queries();
  std::vector<unsigned char> index;
  if (indexed) {
    index.resize(key_space);
    for (unsigned key : keys) index[key] = 1;
  }
  std::uint64_t checksum = 0;
  for (long i = 0; i < rounds; ++i) {
    if (kind == "wait") {
      for (int j = 0; j < 50; ++j) await_batch();
    }
    const auto matches = indexed ? index_batch(index, queries) : scan_batch(keys, queries);
    checksum = checksum * 1000003u + matches;
  }
  return checksum;
}

int main(int argc, char** argv) {
  if (argc < 5 || argc > 6) {
    std::cerr << "Usage: profile_case cpu|wait scan|indexed off|flat|tree rounds [profile.json|--wait]\n";
    return 2;
  }
  const std::string kind = argv[1];
  const std::string implementation = argv[2];
  const std::string capture = argv[3];
  char* end = nullptr;
  const long rounds = std::strtol(argv[4], &end, 10);
  if ((kind != "cpu" && kind != "wait") || (implementation != "scan" && implementation != "indexed") ||
      (capture != "off" && capture != "flat" && capture != "tree") || *end || rounds < 1 || rounds > 50000)
    return 2;
  const bool wait_for_collector = argc == 6 && std::string(argv[5]) == "--wait";
  if (wait_for_collector && std::cin.get() != '\n') return 2;

  if (capture != "off") {
    EZPP_ADD_OPTION(EZPP_OPT_FORCE_ENABLE | EZPP_OPT_QUIET);
    if (capture == "tree") EZPP_ADD_OPTION(EZPP_OPT_CALL_TREE);
  }
  const auto start = std::chrono::steady_clock::now();
  const auto checksum = run_batches(kind, implementation == "indexed", rounds);
  const auto duration = std::chrono::steady_clock::now() - start;
  std::cout << "elapsed_ns=" << std::chrono::duration_cast<std::chrono::nanoseconds>(duration).count()
            << " checksum=" << checksum << '\n';
  return argc == 6 && !wait_for_collector && !EZPP_SAVE_JSON(argv[5]) ? 1 : 0;
}
