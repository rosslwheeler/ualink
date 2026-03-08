#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

#include "ualink/dl_command.h"
#include "ualink/dl_flit.h"
#include "ualink/dl_replay.h"
#include "ualink/trace.h"

namespace ualink::dl {

// =============================================================================
// DlRxController: Implements Figure 6-20 Rx Flow Chart
// =============================================================================
//
// Responsibilities:
// - CRC validation on received flits
// - Sequence number validation (expected vs duplicate vs out-of-order)
// - ACK generation policy
// - Replay Request generation on sequence errors
// - Bad CRC tracking (ambiguous link detection)
// - Replay ignore count management
//
// Rx Ingress Rules (spec 6.6.6):
// - Rx_replay_ignore_count decrements by 1 each flit (saturates at 0)
// - If CRC passes: process ACK/Replay commands and enqueue payload
// - If CRC fails:
//   - Increment Rx_bad_crc_count
//   - If Rx_bad_crc_count >= 7: set Rx_ambiguous = 1
//   - If Rx_replay == 1: increment Rx_unexpected_count
//   - Discard flit
//
// Usage:
//   DlRxController rx;
//
//   // Process received flit
//   auto result = rx.process_flit(flit);
//   if (result.crc_valid) {
//     if (result.is_command) {
//       // Handle command (ACK/Replay Request)
//     } else if (result.is_expected_seq) {
//       // Enqueue payload
//     }
//     if (result.ack_to_send) {
//       send(*result.ack_to_send);
//     }
//   }

// =============================================================================
// Rx State
// =============================================================================

struct RxSequenceState {
  std::uint16_t expected_seq{1};        // Next expected sequence (Rx_expected_seq)
  std::uint16_t last_ack{0};            // Last ACKed sequence (Rx_last_ack)
  std::uint16_t last_seq_calc{0};       // Last calculated sequence (Rx_last_seq_calc)
  std::uint8_t replay_ignore_count{0};  // Flits to ignore during replay (Rx_replay_ignore_count)
  std::uint8_t bad_crc_count{0};        // Consecutive bad CRCs (Rx_bad_crc_count)
  bool ambiguous{false};                // Link ambiguous flag (Rx_ambiguous)
  bool in_replay{false};                // Currently replaying (Rx_replay)
};

// =============================================================================
// Rx Processing Result
// =============================================================================

struct RxFlitResult {
  bool crc_valid{false};                     // CRC check passed
  bool is_command{false};                    // Flit is a command (ACK/Replay Request)
  bool is_expected_seq{false};               // Sequence matches expected (payload valid)
  bool is_duplicate{false};                  // Duplicate sequence (already received)
  std::uint16_t seq_no{0};                   // Sequence number from flit
  std::optional<DlFlit> ack_to_send;         // ACK to send (if policy triggers)
  std::optional<DlFlit> replay_req_to_send;  // Replay Request to send

  // Command processing (if is_command = true)
  std::optional<std::uint16_t> ack_seq;     // ACK sequence from command
  std::optional<std::uint16_t> replay_seq;  // Replay sequence from command
};

// =============================================================================
// DlRxController
// =============================================================================

class DlRxController {
public:
  DlRxController();

  // Process received flit
  // Performs CRC check, sequence validation, generates ACKs/Replay Requests
  [[nodiscard]] RxFlitResult process_flit(const DlFlit& flit, std::uint8_t our_tx_seq_lo) noexcept;

  // Configure ACK policy: ACK every N flits (0 = every flit, 1 = every other flit, etc.)
  void set_ack_every_n_flits(std::size_t n) noexcept { ack_every_n_ = n; }
  [[nodiscard]] std::size_t get_ack_every_n_flits() const noexcept { return ack_every_n_; }

  // Get current Rx state (for debugging/monitoring)
  [[nodiscard]] const RxSequenceState& get_state() const noexcept { return state_; }

  // Reset to initial state
  void reset() noexcept;

  // Statistics
  struct Stats {
    std::size_t flits_received{0};
    std::size_t crc_errors{0};
    std::size_t sequence_errors{0};
    std::size_t duplicates{0};
    std::size_t acks_sent{0};
    std::size_t replay_requests_sent{0};
    std::size_t commands_received{0};
  };

  [[nodiscard]] Stats get_stats() const noexcept { return stats_; }
  void reset_stats() noexcept;

private:
  RxSequenceState state_{};
  Stats stats_{};
  std::size_t ack_every_n_{0};      // 0 = ACK every flit
  std::size_t flits_since_ack_{0};  // Counter for ACK policy

  // Helper: Check if we should send ACK now (based on policy)
  [[nodiscard]] bool should_send_ack() noexcept;

  // Helper: Generate ACK flit
  [[nodiscard]] DlFlit generate_ack(std::uint16_t ack_seq, std::uint8_t our_tx_seq_lo) noexcept;

  // Helper: Generate Replay Request flit
  [[nodiscard]] DlFlit generate_replay_request(std::uint16_t replay_seq,
                                               std::uint8_t our_tx_seq_lo) noexcept;

  // Helper: Check if sequence is expected
  [[nodiscard]] bool is_expected_sequence(std::uint16_t seq) const noexcept;

  // Helper: Check if sequence is duplicate (already received)
  [[nodiscard]] bool is_duplicate_sequence(std::uint16_t seq) const noexcept;

  // Helper: Advance expected sequence
  void advance_expected_seq() noexcept;

  // Helper: Decrement replay ignore count (saturates at 0)
  void tick_replay_ignore_count() noexcept;
};

}  // namespace ualink::dl
