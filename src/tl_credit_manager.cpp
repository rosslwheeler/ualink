#include "ualink/tl_credit_manager.h"

namespace ualink::tl {

void TlCreditManager::add_credits(CreditClass cls,
                                  CreditType type,
                                  VirtualChannel vc,
                                  std::uint32_t count) noexcept {
  if (count == 0) {
    return;
  }

  auto& state = get_state(cls, type, vc);
  state.add(count);
  stats_credits_added_ += count;
}

bool TlCreditManager::consume_credits(CreditClass cls,
                                      CreditType type,
                                      VirtualChannel vc,
                                      std::uint32_t count) noexcept {
  if (count == 0) {
    return true;
  }

  auto& state = get_state(cls, type, vc);
  if (state.consume(count)) {
    stats_credits_consumed_ += count;
    return true;
  }
  return false;
}

void TlCreditManager::return_credits(CreditClass cls,
                                     CreditType type,
                                     VirtualChannel vc,
                                     std::uint32_t count) noexcept {
  if (count == 0) {
    return;
  }

  auto& state = get_state(cls, type, vc);
  state.return_credits(count);
  stats_credits_returned_ += count;
}

std::uint32_t TlCreditManager::available_credits(CreditClass cls,
                                                 CreditType type,
                                                 VirtualChannel vc) const noexcept {
  const auto& state = get_state(cls, type, vc);
  return state.available;
}

std::uint32_t TlCreditManager::consumed_credits(CreditClass cls,
                                                CreditType type,
                                                VirtualChannel vc) const noexcept {
  const auto& state = get_state(cls, type, vc);
  return state.consumed;
}

std::uint32_t TlCreditManager::returned_credits(CreditClass cls,
                                                CreditType type,
                                                VirtualChannel vc) const noexcept {
  const auto& state = get_state(cls, type, vc);
  return state.returned;
}

bool TlCreditManager::initial_release_complete() const noexcept {
  return initial_release_done_;
}

void TlCreditManager::reset() noexcept {
  for (std::size_t cls = 0; cls < kNumClasses; ++cls) {
    for (std::size_t type = 0; type < kNumTypes; ++type) {
      for (std::size_t vc = 0; vc < kNumVCs; ++vc) {
        credits_[cls][type][vc].reset();
      }
    }
  }

  initial_release_done_ = false;
  stats_credits_added_ = 0;
  stats_credits_consumed_ = 0;
  stats_credits_returned_ = 0;
}

}  // namespace ualink::tl
