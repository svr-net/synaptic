#pragma once
// The answers a compiled program keeps of a `kept def`, a pure function: asked again with the same arguments it gives what
// it gave. Each thread keeps its own, so nothing is shared and nobody waits; after kMost of them it forgets them all and
// starts anew. What a pure function gives comes from its arguments and from the parts loaded into the program's spaces
// (`fixed S`) alone, so what is kept is forgotten too once a part is loaded or dropped (`parts_changed`).

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <unordered_map>
#include <utility>

namespace conforma {

/// How often parts were loaded into the program's spaces or dropped from them.
inline std::atomic<std::uint64_t> parts_changed{0};

template <class Result, class... Args>
class Kept {
 public:
  static constexpr std::size_t kMost = 16384;

  /// What was given for these arguments, or null.
  const Result* find(const Args&... args) {
    const std::uint64_t now = parts_changed.load(std::memory_order_acquire);
    if (now != seen_) {
      answers_.clear();
      seen_ = now;
      return nullptr;
    }
    const auto at = answers_.find(Asked(args...));
    return at == answers_.end() ? nullptr : &at->second;
  }
  const Result& keep(Result&& answer, const Args&... args) {
    if (answers_.size() >= kMost) answers_.clear();
    return answers_.insert_or_assign(std::tuple<Args...>(args...), std::move(answer)).first->second;
  }

 private:
  template <class T>
  using View = std::conditional_t<std::is_same_v<T, std::string>, std::string_view, T>;
  using Asked = std::tuple<View<Args>...>;
  struct Hash {
    using is_transparent = void;
    template <class... T>
    std::size_t operator()(const std::tuple<T...>& key) const noexcept {
      std::size_t h = 0;
      std::apply([&h](const auto&... x) { ((h = h * 0x9E3779B97F4A7C15u + std::hash<View<std::decay_t<decltype(x)>>>{}(x)), ...); }, key);
      return h ^ h >> 29;
    }
  };
  struct Same {
    using is_transparent = void;
    template <class A, class B>
    bool operator()(const A& a, const B& b) const noexcept {
      return a == b;
    }
  };
  std::unordered_map<std::tuple<Args...>, Result, Hash, Same> answers_;
  std::uint64_t seen_ = ~std::uint64_t{0};
};

}  // namespace conforma
