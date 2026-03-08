#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <optional>
#include <queue>
#include <unordered_map>
#include <vector>

#include "ualink/dl_flit.h"
#include "ualink/error_codes.h"
#include "ualink/tl_credit_protocol.h"
#include "ualink/tl_dl_serializer.h"
#include "ualink/tl_flit_builder.h"
#include "ualink/tl_half_flit.h"
#include "ualink/trace.h"

namespace ualink::tl {

// =============================================================================
// TL Transaction Tracking
// =============================================================================

// Transaction state for tracking in-flight requests/responses
enum class TransactionState : std::uint8_t {
  kPending,    // Waiting for credits to issue
  kIssued,     // Sent on link, waiting for response
  kCompleted,  // Response received
  kTimedOut,   // Transaction timed out
};

// Transaction metadata for tracking
struct Transaction {
  std::uint16_t tag{0};   // Transaction tag (11 bits)
  std::uint8_t vchan{0};  // Virtual channel (2 bits)
  bool pool{false};       // Pool credit indicator
  TransactionState state{TransactionState::kPending};

  // Request info
  std::uint8_t cmd{0};        // Command type
  std::uint64_t addr{0};      // Address (55 bits)
  std::uint8_t len{0};        // Length
  std::uint16_t srcaccid{0};  // Source accelerator ID
  std::uint16_t dstaccid{0};  // Destination accelerator ID

  // Data (for writes)
  std::vector<std::array<std::byte, 64>> data_beats;

  // Credit tracking
  std::uint32_t cmd_credits_consumed{0};
  std::uint32_t data_credits_consumed{0};

  // Statistics
  std::uint64_t issue_time{0};     // Timestamp when issued
  std::uint64_t complete_time{0};  // Timestamp when completed
};

// =============================================================================
// TL Controller
// =============================================================================

// Manages Transaction Layer operations including:
// - Request/response issuing with credit-based flow control
// - Transaction tracking and completion
// - Flow Control field generation and processing
// - Integration with DL layer via serializer
class TlController {
public:
  TlController() = default;

  // =========================================================================
  // Request Issuing (Outbound)
  // =========================================================================

  // Issue a read request
  // Returns transaction tag on success, TlError on failure
  [[nodiscard]] std::expected<std::uint16_t, TlError> issue_read_request(std::uint8_t vchan,
                                                                         bool use_pool,
                                                                         std::uint8_t cmd,
                                                                         std::uint64_t addr,
                                                                         std::uint8_t len,
                                                                         std::uint16_t srcaccid,
                                                                         std::uint16_t dstaccid);

  // Issue a write request with data
  // Returns transaction tag on success, TlError on failure
  [[nodiscard]] std::expected<std::uint16_t, TlError> issue_write_request(
      std::uint8_t vchan,
      bool use_pool,
      std::uint8_t cmd,
      std::uint64_t addr,
      std::uint8_t len,
      std::uint16_t srcaccid,
      std::uint16_t dstaccid,
      const std::vector<std::array<std::byte, 64>>& data_beats);

  // =========================================================================
  // Response Processing (Inbound)
  // =========================================================================

  // Process incoming TL flit
  // Extracts responses, updates transaction state, returns credits
  void process_incoming_tl_flit(const TlFlitComplete& tl_flit);

  // Process incoming DL flit
  // Deserializes TL flits and processes them
  void process_incoming_dl_flit(const dl::DlFlit& dl_flit);

  // =========================================================================
  // Transaction Lifecycle
  // =========================================================================

  // Get transaction by tag
  [[nodiscard]] std::optional<Transaction> get_transaction(std::uint16_t tag) const noexcept;

  // Check if transaction is complete
  [[nodiscard]] bool is_transaction_complete(std::uint16_t tag) const noexcept;

  // Get all completed transactions
  [[nodiscard]] std::vector<Transaction> get_completed_transactions() const noexcept;

  // Clear completed transactions
  void clear_completed_transactions() noexcept;

  // =========================================================================
  // Flow Control
  // =========================================================================

  // Generate Flow Control field to return credits
  // Returns std::nullopt if no credits to return
  [[nodiscard]] std::optional<FlowControlNopField> generate_credit_return() noexcept;

  // Process incoming Flow Control field
  void process_flow_control_field(const FlowControlNopField& fc) noexcept;

  // =========================================================================
  // Flit Generation (Outbound)
  // =========================================================================

  // Generate TL flits from pending requests
  // Generates FC fields if credits need returning
  // Returns TL flits ready for serialization
  [[nodiscard]] std::vector<TlFlitComplete> generate_tl_flits() noexcept;

  // Generate DL flits from pending requests
  // Convenience method that generates TL flits and serializes to DL
  [[nodiscard]] std::vector<dl::DlFlit> generate_dl_flits() noexcept;

  // =========================================================================
  // Initial Credit Release Protocol
  // =========================================================================

  // Add initial credits for a credit class
  void add_initial_credits(CreditClass cls, std::uint32_t count) noexcept;

  // Mark initial credit release as complete
  void set_initial_release_complete() noexcept;

  // Generate Initial Credit Release Complete message
  // shared_mode: true if Shared Data Buffer mode supported
  [[nodiscard]] TlMessageHalfFlit generate_initial_credit_release_complete(
      bool shared_mode) const noexcept;

  // Check if initial credit release is complete
  [[nodiscard]] bool initial_release_complete() const noexcept;

  // =========================================================================
  // Response Callbacks
  // =========================================================================

  // Register callback for read response completion
  // Called when read response is received with data
  using ReadResponseCallback =
      std::function<void(std::uint16_t tag,
                         std::uint8_t status,
                         const std::vector<std::array<std::byte, 64>>& data_beats)>;

  void set_read_response_callback(ReadResponseCallback callback) noexcept {
    read_response_callback_ = std::move(callback);
  }

  // Register callback for write response completion
  // Called when write response is received
  using WriteResponseCallback = std::function<void(std::uint16_t tag, std::uint8_t status)>;

  void set_write_response_callback(WriteResponseCallback callback) noexcept {
    write_response_callback_ = std::move(callback);
  }

  // =========================================================================
  // Statistics
  // =========================================================================

  [[nodiscard]] std::size_t total_requests_issued() const noexcept {
    return stats_requests_issued_;
  }

  [[nodiscard]] std::size_t total_responses_received() const noexcept {
    return stats_responses_received_;
  }

  [[nodiscard]] std::size_t total_fc_fields_sent() const noexcept { return stats_fc_fields_sent_; }

  [[nodiscard]] std::size_t total_fc_fields_received() const noexcept {
    return stats_fc_fields_received_;
  }

  // Reset all state
  void reset() noexcept;

private:
  // Credit protocol manager
  TlCreditProtocol credit_protocol_;

  // Flit builder for creating TL flits
  TlFlitBuilder flit_builder_;

  // Serializer for TL→DL conversion
  TlDlSerializer serializer_;

  // Deserializer for DL→TL conversion
  TlDlDeserializer deserializer_;

  // Transaction tracking
  std::unordered_map<std::uint16_t, Transaction> transactions_;
  std::uint16_t next_tag_{0};

  // Pending TL flits to send
  std::queue<TlFlitComplete> pending_tx_flits_;

  // Response callbacks
  ReadResponseCallback read_response_callback_;
  WriteResponseCallback write_response_callback_;

  // Statistics
  std::size_t stats_requests_issued_{0};
  std::size_t stats_responses_received_{0};
  std::size_t stats_fc_fields_sent_{0};
  std::size_t stats_fc_fields_received_{0};

  // Helper: Allocate a new transaction tag
  [[nodiscard]] std::uint16_t allocate_tag() noexcept;

  // Helper: Check if sufficient credits available for request
  [[nodiscard]] bool has_sufficient_credits(std::uint8_t vchan,
                                            bool use_pool,
                                            bool is_write,
                                            std::size_t data_beat_count) const noexcept;

  // Helper: Consume credits for a request
  [[nodiscard]] bool consume_credits_for_request(Transaction& txn,
                                                 bool is_write,
                                                 std::size_t data_beat_count) noexcept;

  // Helper: Return credits when request completes
  void return_credits_for_transaction(const Transaction& txn) noexcept;

  // Helper: Process control half-flit
  void process_control_half_flit(const ControlHalfFlit& control) noexcept;

  // Helper: Process response field
  void process_response_field(const UncompressedResponseField& rsp,
                              const std::vector<std::array<std::byte, 64>>& data_beats) noexcept;
};

}  // namespace ualink::tl
