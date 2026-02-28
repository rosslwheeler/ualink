#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

#include "ualink/tl_credit_manager.h"
#include "ualink/tl_fields.h"
#include "ualink/tl_message.h"

namespace ualink::tl {

// =============================================================================
// TL Credit Protocol Manager
// =============================================================================

// Manages credit-based flow control per Spec 5.8
// Coordinates between:
// - Flow Control fields (FC/NOP fields for credit returns)
// - TL Credit Manager (tracks available/consumed credits)
// - TL Message Handler (Initial Credit Release Complete message)
//
// Responsibilities:
// 1. Parse incoming Flow Control fields and add credits to manager
// 2. Generate outgoing Flow Control fields for returning credits
// 3. Track credit consumption when issuing requests/responses/data
// 4. Manage initial credit release protocol state
class TlCreditProtocol {
public:
  TlCreditProtocol() = default;

  // =========================================================================
  // Flow Control Field Processing (Incoming Credits)
  // =========================================================================

  // Process incoming Flow Control field and add credits
  // Returns true if credits were added successfully
  //
  // FC fields contain credit counts per class (Spec Table 5-38):
  // - req_cmd: 6 bits (0-63)
  // - rsp_cmd: 6 bits (0-63)
  // - req_data: 8 bits (0-255)
  // - rsp_data: 8 bits (0-255)
  //
  // Credits are always Pool credits (not VC-specific)
  [[nodiscard]] bool process_flow_control_field(const FlowControlNopField& fc) noexcept;

  // =========================================================================
  // Credit Return Generation (Outgoing Credits)
  // =========================================================================

  // Generate Flow Control field to return credits
  // Returns std::nullopt if no credits need to be returned
  //
  // This should be called periodically to return consumed credits
  // back to the remote side as requests/responses complete
  [[nodiscard]] std::optional<FlowControlNopField> generate_credit_return() noexcept;

  // Mark credits as available for return
  // Call this when processing of a request/response completes
  void mark_for_return(CreditClass cls, std::uint32_t count) noexcept;

  // =========================================================================
  // Credit Consumption (Request/Response Issuing)
  // =========================================================================

  // Check if sufficient credits are available to issue a request
  // count: for commands = 1, for data = number of 64B buffers
  [[nodiscard]] bool has_credits(CreditClass cls,
                                 CreditType type,
                                 VirtualChannel vc,
                                 std::uint32_t count) const noexcept;

  // Consume credits when issuing a request/response/data
  // Returns true if credits were successfully consumed
  // Returns false if insufficient credits available
  [[nodiscard]] bool consume_credits(CreditClass cls,
                                     CreditType type,
                                     VirtualChannel vc,
                                     std::uint32_t count) noexcept;

  // =========================================================================
  // Initial Credit Release Protocol (Spec 5.8)
  // =========================================================================

  // Add initial credits (called during startup/initialization)
  // Initial credits are always Pool credits
  void add_initial_credits(CreditClass cls, std::uint32_t count) noexcept;

  // Check if initial credit release is complete
  // (All credit classes have received initial credits)
  [[nodiscard]] bool initial_release_complete() const noexcept {
    return credit_manager_.initial_release_complete();
  }

  // Mark initial credit release as complete
  void set_initial_release_complete() noexcept { credit_manager_.set_initial_release_complete(); }

  // Generate Initial Credit Release Complete message (0x01)
  // shared_mode: true if Shared Data Buffer mode is supported
  [[nodiscard]] TlMessageHalfFlit generate_initial_credit_release_complete(
      bool shared_mode) const noexcept {
    return TlMessageHandler::create_initial_credit_release_complete(shared_mode);
  }

  // =========================================================================
  // Credit Manager Access
  // =========================================================================

  // Get reference to underlying credit manager (for queries/debugging)
  [[nodiscard]] const TlCreditManager& credit_manager() const noexcept { return credit_manager_; }

  [[nodiscard]] TlCreditManager& credit_manager() noexcept { return credit_manager_; }

  // =========================================================================
  // Statistics
  // =========================================================================

  [[nodiscard]] std::size_t total_fc_fields_processed() const noexcept {
    return stats_fc_fields_processed_;
  }

  [[nodiscard]] std::size_t total_fc_fields_generated() const noexcept {
    return stats_fc_fields_generated_;
  }

  [[nodiscard]] std::size_t total_credits_returned() const noexcept {
    return stats_credits_returned_;
  }

  // Reset all state
  void reset() noexcept;

private:
  // Underlying credit manager
  TlCreditManager credit_manager_;

  // Credits pending return (per class)
  // These accumulate as requests/responses complete
  // and are returned via Flow Control fields
  std::uint32_t pending_return_req_cmd_{0};
  std::uint32_t pending_return_rsp_cmd_{0};
  std::uint32_t pending_return_req_data_{0};
  std::uint32_t pending_return_rsp_data_{0};

  // Statistics
  std::size_t stats_fc_fields_processed_{0};
  std::size_t stats_fc_fields_generated_{0};
  std::size_t stats_credits_returned_{0};
};

}  // namespace ualink::tl
