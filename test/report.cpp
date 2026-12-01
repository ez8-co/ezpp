#undef NDEBUG
#include "../ezpp.hpp"

#include <cassert>
#include <thread>

void recurse(int depth) {
  EZPP_EX(std::string("quote\"\\\n\0\xff", 10));
  if (depth) recurse(depth - 1);
  else std::this_thread::sleep_for(std::chrono::milliseconds(2));
}

void parent() {
  EZPP();
  EZPP_BEGIN(part);
  recurse(2);
  EZPP_END(part);
}

void described(const std::string& description) {
  EZPP_EX(description);
}

int main() {
  auto& profiler = ezpp::inst();
  parent();
  assert(profiler.snapshot_json().find("\"sites\":[]") != std::string::npos);

  EZPP_ADD_OPTION(EZPP_OPT_FORCE_ENABLE | EZPP_OPT_CALL_TREE);
  parent();
  std::string json = profiler.snapshot_json();
  assert(json.find("\"schema_version\":1") != std::string::npos);
  assert(json.find("\"calls\":3,\"active_calls\":0,\"recursive_calls\":2") != std::string::npos);
  assert(json.find("quote\\\"\\\\\\u000a\\u0000\\u00ff") != std::string::npos);
  assert(json.find("\"id\":5,\"parent_id\":4") != std::string::npos);
  const std::string folded = profiler.folded_stacks();
  assert(folded.find(";recurse (") != std::string::npos);

  EZPP_CLEAR();
  EZPP_REMOVE_OPTION(EZPP_OPT_CALL_TREE);
  parent();
  assert(profiler.folded_stacks().empty());
  EZPP_ADD_OPTION(EZPP_OPT_CALL_TREE);

  std::atomic<bool> entered{false};
  std::atomic<bool> finish{false};
  std::thread worker([&] {
    EZPP();
    entered = true;
    while (!finish) std::this_thread::yield();
  });
  while (!entered) std::this_thread::yield();
  assert(profiler.snapshot_json().find("\"active_calls\":1") != std::string::npos);
  EZPP_CLEAR();
  parent();
  finish = true;
  worker.join();
  assert(profiler.snapshot_json().find("\"active_calls\":1") == std::string::npos);
  assert(profiler.snapshot_json().find("\"id\":5,\"parent_id\":4") != std::string::npos);

  EZPP_CLEAR();
  recurse(0);
  assert(profiler.snapshot_json().find("\"hint\":\"split_scope\"") != std::string::npos);

  EZPP_CLEAR();
  recurse(140);
  json = profiler.snapshot_json();
  assert(json.find("\"dropped_calls\":13") != std::string::npos);
  assert(json.find("\"id\":128,\"parent_id\":127") != std::string::npos);

  EZPP_CLEAR();
  described("first capture");
  EZPP_CLEAR();
  described("second capture");
  json = profiler.snapshot_json();
  assert(json.find("first capture") == std::string::npos);
  assert(json.find("second capture") != std::string::npos);
  assert(!EZPP_SAVE_JSON(""));

  EZPP_CLEAR();
  EZPP_REMOVE_OPTION(EZPP_OPT_CALL_TREE);
  recurse(2);
  json = profiler.snapshot_json();
  const std::string flat_wall = "\"calls\":3,\"active_calls\":0,\"recursive_calls\":2,\"wall_ns\":";
  const auto wall = json.find(flat_wall);
  assert(wall != std::string::npos);
  assert(std::stoll(json.substr(wall + flat_wall.size())) >= 2000000);

  EZPP_CLEAR();
  const auto repeat = [] {
    for (int i = 0; i < 1000; ++i) described("concurrent");
  };
  std::thread other(repeat);
  repeat();
  other.join();
  assert(profiler.snapshot_json().find("\"calls\":2000,\"active_calls\":0") != std::string::npos);
  EZPP_CLEAR();
}
