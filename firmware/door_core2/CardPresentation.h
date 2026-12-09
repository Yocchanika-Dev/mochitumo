#pragma once

namespace terminal {

// Arm only after several empty polls, including after boot. One missed read
// must not turn a continuously held card into a second presentation.
class CardPresentation {
 public:
  bool poll(bool present) {
    if (!present) {
      if (emptyPolls_ < requiredEmptyPolls) ++emptyPolls_;
      return false;
    }
    const bool fresh = emptyPolls_ == requiredEmptyPolls;
    emptyPolls_ = 0;
    return fresh;
  }

 private:
  static constexpr unsigned requiredEmptyPolls = 5;
  unsigned emptyPolls_ = 0;
};

}  // namespace terminal
