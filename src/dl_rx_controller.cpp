#include "ualink/dl_rx_controller.h"

#include <algorithm>
#include <array>
#include <stdexcept>

#include "ualink/crc.h"

namespace ualink::dl {

DlRxController::DlRxController() {
  UALINK_TRACE_SCOPED(__func__);
  reset();
}

RxFlitResult DlRxController::process_flit(const DlFlit& flit, std::uint8_t our_tx_seq_lo) noexcept {
  UALINK_TRACE_SCOPED(__func__);

  RxFlitResult result{};
  stats_.flits_received++;

  // Step 1: Decrement replay_ignore_count (saturates at 0)
  tick_replay_ignore_count();

  // Step 2: CRC validation
  // Verify CRC over flit_header + segment_headers + payload
  constexpr std::size_t kCrcCoveredBytes = 3 + kDlSegmentCount + kDlPayloadBytes;
  std::array<std::byte, kCrcCoveredBytes> crc_buffer{};

  std::copy_n(flit.flit_header.begin(), 3, crc_buffer.begin());
  std::copy_n(flit.segment_headers.begin(), kDlSegmentCount, crc_buffer.begin() + 3);
  std::copy_n(flit.payload.begin(), kDlPayloadBytes, crc_buffer.begin() + 3 + kDlSegmentCount);

  result.crc_valid = verify_crc32(crc_buffer, flit.crc);

  if (!result.crc_valid) {
    // CRC failed - handle bad CRC tracking
    stats_.crc_errors++;
    state_.bad_crc_count++;

    // Check for ambiguous link (7+ consecutive bad CRCs)
    if (state_.bad_crc_count >= 7) {
      state_.ambiguous = true;
    }

    // If in replay and CRC fails, track unexpected count
    if (state_.in_replay) {
      // Rx_unexpected_count would increment here (not tracked in this controller)
    }

    // Discard flit
    return result;
  }

  // CRC passed - reset bad CRC counter
  state_.bad_crc_count = 0;

  // Step 3: Try to deserialize as command flit first
  // Command flits have payload=false and op in {0b010, 0b011}
  CommandFlitHeaderFields cmd_header{};
  try {
    cmd_header = deserialize_command_flit_header(flit.flit_header);
    if (!cmd_header.payload) {
      // This is a command flit
      result.is_command = true;
      stats_.commands_received++;

      const auto op = static_cast<DlCommandOp>(cmd_header.op);

      if (op == DlCommandOp::kAck) {
        result.ack_seq = cmd_header.ack_req_seq;
      } else if (op == DlCommandOp::kReplayRequest) {
        result.replay_seq = cmd_header.ack_req_seq;
      }

      // Commands don't consume sequence numbers for payload validation
      return result;
    }
  } catch (...) {
    // Not a command flit, try explicit flit
  }

  // Step 4: Deserialize as explicit (payload) flit
  const ExplicitFlitHeaderFields exp_header = deserialize_explicit_flit_header(flit.flit_header);
  result.seq_no = exp_header.flit_seq_no;

  // Step 5: Sequence validation for payload flits
  if (is_expected_sequence(result.seq_no)) {
    result.is_expected_seq = true;

    // Update state
    state_.last_seq_calc = result.seq_no;
    advance_expected_seq();

    // Check if we should send ACK
    if (should_send_ack()) {
      result.ack_to_send = generate_ack(state_.last_seq_calc, our_tx_seq_lo);
    }

  } else if (is_duplicate_sequence(result.seq_no)) {
    result.is_duplicate = true;
    stats_.duplicates++;

  } else {
    // Sequence error - send Replay Request
    stats_.sequence_errors++;

    // Generate Replay Request for expected sequence
    result.replay_req_to_send = generate_replay_request(state_.expected_seq, our_tx_seq_lo);

    // Enter replay mode
    state_.in_replay = true;
  }

  return result;
}

void DlRxController::reset() noexcept {
  UALINK_TRACE_SCOPED(__func__);
  state_ = RxSequenceState{};
  state_.expected_seq = 1;  // Start expecting sequence 1
  flits_since_ack_ = 0;
}

void DlRxController::reset_stats() noexcept {
  UALINK_TRACE_SCOPED(__func__);
  stats_ = Stats{};
}

// =============================================================================
// Private Helpers
// =============================================================================

bool DlRxController::should_send_ack() noexcept {
  UALINK_TRACE_SCOPED(__func__);

  flits_since_ack_++;

  // ACK policy: 0 = every flit, N = every (N+1) flits
  if (ack_every_n_ == 0) {
    flits_since_ack_ = 0;
    return true;
  }

  if (flits_since_ack_ > ack_every_n_) {
    flits_since_ack_ = 0;
    return true;
  }

  return false;
}

DlFlit DlRxController::generate_ack(std::uint16_t ack_seq, std::uint8_t our_tx_seq_lo) noexcept {
  UALINK_TRACE_SCOPED(__func__);

  state_.last_ack = ack_seq;
  stats_.acks_sent++;

  return CommandFactory::create_ack(ack_seq, our_tx_seq_lo);
}

DlFlit DlRxController::generate_replay_request(std::uint16_t replay_seq,
                                               std::uint8_t our_tx_seq_lo) noexcept {
  UALINK_TRACE_SCOPED(__func__);

  stats_.replay_requests_sent++;

  return CommandFactory::create_replay_request(replay_seq, our_tx_seq_lo);
}

bool DlRxController::is_expected_sequence(std::uint16_t seq) const noexcept {
  return seq == state_.expected_seq;
}

bool DlRxController::is_duplicate_sequence(std::uint16_t seq) const noexcept {
  // Duplicate if sequence is less than expected (accounting for wrap)
  // Simple check: if seq < expected_seq (considering wrap at 511)

  if (state_.expected_seq == 1) {
    // If we're expecting 1, any other valid seq (2-511) is not a duplicate
    return false;
  }

  // Check if seq is in the range [1, expected_seq)
  if (seq < state_.expected_seq) {
    return true;
  }

  // Handle wrap case: if expected is low (e.g., 5) and seq is high (e.g., 510)
  // then seq is likely a duplicate from before wrap
  if (state_.expected_seq < 256 && seq > 256) {
    return true;
  }

  return false;
}

void DlRxController::advance_expected_seq() noexcept {
  // Sequence numbers wrap: 511 → 1
  if (state_.expected_seq >= 511) {
    state_.expected_seq = 1;
  } else {
    state_.expected_seq++;
  }
}

void DlRxController::tick_replay_ignore_count() noexcept {
  if (state_.replay_ignore_count > 0) {
    state_.replay_ignore_count--;
  }
}

}  // namespace ualink::dl
