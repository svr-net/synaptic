// Conforma - work that is done a few pieces at a time.
//
// A function that returns Steps is written as if it did its work at once: where it has pieces that can be shared out on threads it
// says `co_await Pieces{n, body}`, and goes on when body(k) has run for every k < n; `co_await other()` does another such function's
// work first. Whoever holds the Steps has the pieces run (go_on), all of them or a few now and the others later, and between two of
// them the work rests. What comes of it is the same however it is cut.
#pragma once

#include <algorithm>
#include <coroutine>
#include <cstddef>
#include <exception>
#include <functional>
#include <utility>

namespace conforma {

/// body(k) for each k < count; what `body` names must stay until they have run.
struct Pieces {
  std::size_t count = 0;
  const std::function<void(std::size_t)>& body;
};

class Steps {
 public:
  struct promise_type;
  using Handle = std::coroutine_handle<promise_type>;

  struct promise_type {
    promise_type* whole = this;  // the outermost, which has what follows
    Handle inner;                // the one that goes on next
    const std::function<void(std::size_t)>* body = nullptr;
    std::size_t count = 0;  // the pieces to be run before it does
    std::size_t next = 0;   // and those that have run

    Handle outer;  // the one that waits for this one
    std::exception_ptr thrown;

    Steps get_return_object() { return Steps(Handle::from_promise(*this)); }
    std::suspend_always initial_suspend() const noexcept { return {}; }
    auto final_suspend() const noexcept {
      struct ToOuter {
        bool await_ready() const noexcept { return false; }
        std::coroutine_handle<> await_suspend(Handle own) const noexcept {
          const Handle to = own.promise().outer;
          if (!to) return std::noop_coroutine();
          own.promise().whole->inner = to;
          return to;
        }
        void await_resume() const noexcept {}
      };
      return ToOuter{};
    }
    void return_void() const noexcept {}
    void unhandled_exception() noexcept { thrown = std::current_exception(); }

    auto await_transform(const Pieces& pieces) noexcept {
      struct Run {
        promise_type* whole;
        Pieces pieces;
        bool await_ready() const noexcept { return pieces.count == 0; }
        void await_suspend(Handle) const noexcept {
          whole->body = &pieces.body;
          whole->count = pieces.count;
          whole->next = 0;
        }
        void await_resume() const noexcept {}
      };
      return Run{whole, pieces};
    }
    auto await_transform(const Steps& other) noexcept {
      struct Do {
        promise_type* whole;
        Handle other;
        bool await_ready() const noexcept { return false; }
        Handle await_suspend(Handle own) const noexcept {
          other.promise().whole = whole;
          other.promise().outer = own;
          whole->inner = other;
          return other;
        }
        void await_resume() const {
          if (other.promise().thrown) std::rethrow_exception(other.promise().thrown);
        }
      };
      return Do{whole, other.handle_};
    }
  };

  Steps(Steps&& other) noexcept : handle_(std::exchange(other.handle_, {})) {}
  Steps& operator=(Steps&& other) noexcept {
    std::swap(handle_, other.handle_);
    return *this;
  }
  Steps(const Steps&) = delete;
  Steps& operator=(const Steps&) = delete;
  ~Steps() {
    if (handle_) handle_.destroy();
  }

  /// Has the next pieces run by run(n, body), `most` of them at a time, while more() says so: whether all is done. What a piece
  /// throws ends the work: it is not to be gone on with.
  template <class Run, class More>
  bool go_on(std::size_t most, Run&& run, More&& more) {
    promise_type& p = handle_.promise();
    while (true) {
      while (p.next < p.count) {
        const std::size_t from = p.next;
        const std::size_t n = std::min(most, p.count - from);
        const std::function<void(std::size_t)>& body = *p.body;
        run(n, [&body, from](std::size_t k) { body(from + k); });
        p.next += n;
        if (!more()) return false;
      }
      p.next = p.count = 0;
      (p.inner ? p.inner : handle_).resume();
      if (handle_.done()) {
        if (p.thrown) std::rethrow_exception(p.thrown);
        return true;
      }
    }
  }

 private:
  explicit Steps(Handle handle) : handle_(handle) {}
  Handle handle_;
};

}  // namespace conforma
