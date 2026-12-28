// c++ -std=c++17 -pthread -Isrc tools/test_desktop_session.cpp -o /tmp/test_desktop_session
#include "desktop_session.h"
#include <cassert>
#include <chrono>
#include <future>

int main() {
  using namespace desktopsession;
  const std::string test = "spatialhub-test-" + std::to_string(getpid());
  assert(Channel::ask(test, Request::Status) == State::Absent);
  {
    Channel service, duplicate;
    assert(service.open(test) && !duplicate.open(test));
    assert(Channel::ask(test + "-other", Request::Desktop) == State::Absent);
    auto exercise = [&](Request request, State expected) {
      auto task = std::async(std::launch::async, [&] { return Channel::ask(test, request); });
      Request actual = Request::Status;
      while (task.wait_for(std::chrono::milliseconds(1)) != std::future_status::ready) {
        const auto action = service.poll([&](Request received) {
          assert(received == request);
          return expected;
        });
        if (action != Request::Status) actual = action;
      }
      assert(task.get() == expected);
      assert(actual == (expected == State::Busy ? Request::Status : request));
    };
    exercise(Request::Console, State::Console);
    exercise(Request::Status, State::Console);
    exercise(Request::Desktop, State::Busy);
    exercise(Request::Desktop, State::Desktop);
    exercise(Request::Status, State::Waiting);
    exercise(Request::Supersede, State::Desktop);
  }
  assert(Channel::ask(test, Request::Desktop) == State::Absent);
  std::puts("PASS single owner, session scope, busy editor, handoff cancellation and cleanup");
}
