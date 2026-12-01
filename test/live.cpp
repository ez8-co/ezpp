#include "../ezpp_live.hpp"

#include <iostream>
#include <thread>

int main(int argc, char** argv) {
  if (argc > 2) return 2;
  const bool stream_mode = argc == 2 && std::string(argv[1]) == "--stdio";
  const std::string endpoint = argc == 2 ? argv[1] : ezpp::local_endpoint();
  EZPP_ADD_OPTION(EZPP_OPT_FORCE_ENABLE | EZPP_OPT_CALL_TREE | EZPP_OPT_QUIET);
  std::atomic<bool> stop{false};
  std::thread worker([&] {
    while (!stop.load()) {
      EZPP_EX("live worker");
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
  });
  bool served;
  if (stream_mode) {
    served = ezpp::serve_live(std::cin, std::cout);
  } else {
    std::thread listener([&] { served = ezpp::serve_local(endpoint, stop); });
    std::cout << endpoint << std::endl;
    std::cin.get();
    stop = true;
    listener.join();
  }
  stop = true;
  worker.join();
  return served ? 0 : 1;
}
