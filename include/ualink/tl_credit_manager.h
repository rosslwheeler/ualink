#pragma once

#include <cstddef>
#include <cstdint>

namespace ualink::tl {

// =============================================================================
// TL Credit Types (Spec 5.8)
// =============================================================================

// Credit class identifies which type of buffer the credit reserves
enum class CreditClass : std::uint8_t {
  kReqCmd = 0,   // Request command (control fields)
  kRspCmd = 1,   // Response command (control fields)
  kReqData = 2,  // Request data (64B buffers for write data)
  kRspData = 3   // Response data (64B buffers for read response data)
};

// Credit type indicates whether credit is pool or VC-specific
enum class CreditType : std::uint8_t {
  kVirtualChannel = 0,  // VC credit (tied to specific VC)
  kPool = 1             // Pool credit (usable for any VC)
};

// Virtual channel identifier (0-3)
using VirtualChannel = std::uint8_t;

// =============================================================================
// Credit State Per Class/Type/VC
// =============================================================================

// Tracks credits for a specific class+type+vc combination
struct CreditState {
  std::uint32_t available = 0;  // Credits currently available to issue
  std::uint32_t consumed = 0;   // Credits consumed (waiting to be returned)
  std::uint32_t returned = 0;   // Credits returned (statistics)

  // Add credits (from FC fields or initial release)
  void add(std::uint32_t count) noexcept { available += count; }

  // Consume credits (when issuing request/response/data)
  // Returns true if sufficient credits were available
  [[nodiscard]] bool consume(std::uint32_t count) noexcept {
    if (available < count) {
      return false;
    }
    available -= count;
    consumed += count;
    return true;
  }

  // Return credits (when processing completed requests/responses)
  void return_credits(std::uint32_t count) noexcept {
    consumed -= count;
    available += count;
    returned += count;
  }

  // Reset all counters
  void reset() noexcept {
    available = 0;
    consumed = 0;
    returned = 0;
  }
};

// =============================================================================
// TL Credit Manager
// =============================================================================

// Manages TL credits per Spec 5.8
// Tracks 4 credit classes (ReqCmd, RspCmd, ReqData, RspData)
// Each class has Pool credits and per-VC credits (VC 0-3)
class TlCreditManager {
public:
  TlCreditManager() = default;

  // Add credits from Flow Control field (Spec 5.8)
  // Used during initial credit release and ongoing credit returns
  void add_credits(CreditClass cls,
                   CreditType type,
                   VirtualChannel vc,
                   std::uint32_t count) noexcept;

  // Consume credits when issuing request/response/data
  // Returns true if sufficient credits were available
  // For data: count is number of 64B buffers (each = 2 data half-flits)
  [[nodiscard]] bool consume_credits(CreditClass cls,
                                     CreditType type,
                                     VirtualChannel vc,
                                     std::uint32_t count) noexcept;

  // Return credits when request/response/data is processed
  // Must use same type/vc as originally consumed
  void return_credits(CreditClass cls,
                      CreditType type,
                      VirtualChannel vc,
                      std::uint32_t count) noexcept;

  // Query available credits
  [[nodiscard]] std::uint32_t available_credits(CreditClass cls,
                                                CreditType type,
                                                VirtualChannel vc) const noexcept;

  // Query consumed credits (for statistics/debugging)
  [[nodiscard]] std::uint32_t consumed_credits(CreditClass cls,
                                               CreditType type,
                                               VirtualChannel vc) const noexcept;

  // Query returned credits (for statistics)
  [[nodiscard]] std::uint32_t returned_credits(CreditClass cls,
                                               CreditType type,
                                               VirtualChannel vc) const noexcept;

  // Check if initial credit release is complete
  // (Implementation-specific: at least one credit added to each class)
  [[nodiscard]] bool initial_release_complete() const noexcept;

  // Mark initial credit release as complete
  void set_initial_release_complete() noexcept { initial_release_done_ = true; }

  // Reset all credit state
  void reset() noexcept;

  // Statistics
  [[nodiscard]] std::size_t total_credits_added() const noexcept { return stats_credits_added_; }
  [[nodiscard]] std::size_t total_credits_consumed() const noexcept {
    return stats_credits_consumed_;
  }
  [[nodiscard]] std::size_t total_credits_returned() const noexcept {
    return stats_credits_returned_;
  }

private:
  // Credit state: [class][type][vc]
  // - 4 classes (ReqCmd, RspCmd, ReqData, RspData)
  // - 2 types (Pool, VC)
  // - 4 VCs (0-3) for VC type, index 0 for Pool type
  static constexpr std::size_t kNumClasses = 4;
  static constexpr std::size_t kNumTypes = 2;
  static constexpr std::size_t kNumVCs = 4;

  CreditState credits_[kNumClasses][kNumTypes][kNumVCs] = {};

  // Initial release tracking
  bool initial_release_done_ = false;

  // Statistics
  std::size_t stats_credits_added_ = 0;
  std::size_t stats_credits_consumed_ = 0;
  std::size_t stats_credits_returned_ = 0;

  // Helper to get credit state
  [[nodiscard]] CreditState& get_state(CreditClass cls,
                                       CreditType type,
                                       VirtualChannel vc) noexcept {
    auto cls_idx = static_cast<std::size_t>(cls);
    auto type_idx = static_cast<std::size_t>(type);
    auto vc_idx = (type == CreditType::kPool) ? 0 : static_cast<std::size_t>(vc);
    return credits_[cls_idx][type_idx][vc_idx];
  }

  [[nodiscard]] const CreditState& get_state(CreditClass cls,
                                             CreditType type,
                                             VirtualChannel vc) const noexcept {
    auto cls_idx = static_cast<std::size_t>(cls);
    auto type_idx = static_cast<std::size_t>(type);
    auto vc_idx = (type == CreditType::kPool) ? 0 : static_cast<std::size_t>(vc);
    return credits_[cls_idx][type_idx][vc_idx];
  }
};

}  // namespace ualink::tl
