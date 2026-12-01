#undef NDEBUG
#include "../ezpp.hpp"

#include <cassert>
#include <coroutine>
#include <thread>

class task {
public:
  struct promise_type {
    task get_return_object() {
      return task(std::coroutine_handle<promise_type>::from_promise(*this));
    }
    std::suspend_always initial_suspend() noexcept { return {}; }
    std::suspend_always final_suspend() noexcept { return {}; }
    void return_void() noexcept {}
    void unhandled_exception() { std::terminate(); }
  };

  task(const task&) = delete;
  ~task() { profile_.destroy(handle_); }
  void resume() { profile_.resume(handle_); }
  bool done() const { return handle_.done(); }

private:
  explicit task(std::coroutine_handle<promise_type> handle) : handle_(handle) {}

  ezpp::coroutine_context profile_;
  std::coroutine_handle<promise_type> handle_;
};

void after_wait(bool recurse) {
  EZPP();
  if (recurse) after_wait(false);
}

task job() {
  EZPP();
  co_await std::suspend_always{};
  after_wait(true);
}

void unrelated() { EZPP(); }

int main() {
  EZPP_ADD_OPTION(EZPP_OPT_FORCE_ENABLE | EZPP_OPT_CALL_TREE | EZPP_OPT_QUIET);
  auto& profiler = ezpp::inst();
  ezpp::detail::ticks suspended;
  {
    auto first = job();
    auto cancelled = job();
    first.resume();
    cancelled.resume();
    assert(profiler.snapshot_json().find("\"calls\":2,\"active_calls\":2,\"recursive_calls\":0") != std::string::npos);
    const auto start = ezpp::detail::now_ns();
    unrelated();
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
    suspended = ezpp::detail::now_ns() - start;
    std::thread worker([&] { first.resume(); });
    worker.join();
    assert(first.done() && !cancelled.done());
  }

  const auto json = profiler.snapshot_json();
  assert(json.find("\"calls\":2,\"active_calls\":0,\"recursive_calls\":0") != std::string::npos);
  assert(json.find("\"calls\":2,\"active_calls\":0,\"recursive_calls\":1") != std::string::npos);
  assert(json.find("\"dropped_calls\":0") != std::string::npos);
  assert(json.find("\"id\":2,\"parent_id\":0,\"site_id\":2") != std::string::npos);
  assert(json.find("\"id\":3,\"parent_id\":1,\"site_id\":3") != std::string::npos);
  const auto folded = profiler.folded_stacks();
  assert(folded.find(";after_wait (") != std::string::npos);
  assert(folded.find(";unrelated (") == std::string::npos);
  const auto capture = json.find("\"captured_ns\":");
  assert(capture != std::string::npos);
  assert(std::stoll(json.substr(capture + sizeof("\"captured_ns\":") - 1)) >= suspended);

  EZPP_CLEAR();
  {
    auto stale = job();
    stale.resume();
    EZPP_CLEAR();
  }
  assert(profiler.snapshot_json().find("\"sites\":[]") != std::string::npos);

  EZPP_REMOVE_OPTION(EZPP_OPT_CALL_TREE);
  auto first = job();
  auto second = job();
  first.resume();
  second.resume();
  assert(profiler.snapshot_json().find("\"calls\":2,\"active_calls\":2,\"recursive_calls\":0") != std::string::npos);
}
