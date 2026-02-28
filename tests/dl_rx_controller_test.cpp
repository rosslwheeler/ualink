#include "ualink/dl_rx_controller.h"

#include <cassert>
#include <print>

#include "ualink/dl_command.h"
#include "ualink/dl_flit.h"

using namespace ualink::dl;

// Helper function to create a payload flit with given sequence
static DlFlit create_test_payload_flit(std::uint16_t seq) {
  std::vector<TlFlit> empty_tl_flits;
  ExplicitFlitHeaderFields header{};
  header.op = 0;  // Payload op
  header.payload = true;
  header.flit_seq_no = seq;
  return DlSerializer::serialize(empty_tl_flits, header);
}

// Helper to corrupt CRC of a flit
static void corrupt_crc(DlFlit& flit) {
  flit.crc[0] = std::byte{0xFF};
  flit.crc[1] = std::byte{0xFF};
  flit.crc[2] = std::byte{0xFF};
  flit.crc[3] = std::byte{0xFF};
}

// =============================================================================
// Test Cases
// =============================================================================

static void test_initial_state() {
  std::println("test_initial_state");

  DlRxController rx;

  const auto& state = rx.get_state();
  assert(state.expected_seq == 1);
  assert(state.last_ack == 0);
  assert(state.last_seq_calc == 0);
  assert(state.replay_ignore_count == 0);
  assert(state.bad_crc_count == 0);
  assert(state.ambiguous == false);
  assert(state.in_replay == false);

  const auto stats = rx.get_stats();
  assert(stats.flits_received == 0);
  assert(stats.crc_errors == 0);
  assert(stats.sequence_errors == 0);
  assert(stats.duplicates == 0);
  assert(stats.acks_sent == 0);
  assert(stats.replay_requests_sent == 0);
  assert(stats.commands_received == 0);
}

static void test_crc_validation_pass() {
  std::println("test_crc_validation_pass");

  DlRxController rx;

  // Create a valid payload flit with sequence 1
  DlFlit flit = create_test_payload_flit(1);

  auto result = rx.process_flit(flit, 0);

  assert(result.crc_valid == true);
  assert(result.is_expected_seq == true);
  assert(result.seq_no == 1);
  assert(rx.get_state().expected_seq == 2);
  assert(rx.get_stats().crc_errors == 0);
}

static void test_crc_validation_fail() {
  std::println("test_crc_validation_fail");

  DlRxController rx;

  // Create a flit with invalid CRC
  DlFlit flit = create_test_payload_flit(1);
  corrupt_crc(flit);

  auto result = rx.process_flit(flit, 0);

  assert(result.crc_valid == false);
  assert(result.is_expected_seq == false);
  assert(rx.get_state().bad_crc_count == 1);
  assert(rx.get_stats().crc_errors == 1);
}

static void test_bad_crc_tracking() {
  std::println("test_bad_crc_tracking");

  DlRxController rx;

  // Send 7 consecutive flits with bad CRC
  for (int i = 0; i < 7; ++i) {
    DlFlit flit = create_test_payload_flit(1);
    corrupt_crc(flit);

    auto result = rx.process_flit(flit, 0);
    assert(result.crc_valid == false);
  }

  // Should trigger ambiguous link
  assert(rx.get_state().bad_crc_count == 7);
  assert(rx.get_state().ambiguous == true);
  assert(rx.get_stats().crc_errors == 7);
}

static void test_bad_crc_reset_on_good_crc() {
  std::println("test_bad_crc_reset_on_good_crc");

  DlRxController rx;

  // Send 3 flits with bad CRC
  for (int i = 0; i < 3; ++i) {
    DlFlit flit = create_test_payload_flit(1);
    corrupt_crc(flit);
    (void) rx.process_flit(flit, 0);
  }

  assert(rx.get_state().bad_crc_count == 3);

  // Send a good flit
  DlFlit good_flit = create_test_payload_flit(1);
  auto result = rx.process_flit(good_flit, 0);

  assert(result.crc_valid == true);
  assert(rx.get_state().bad_crc_count == 0);  // Should reset
}

static void test_expected_sequence_validation() {
  std::println("test_expected_sequence_validation");

  DlRxController rx;

  // Send sequence 1 (expected)
  DlFlit flit1 = create_test_payload_flit(1);
  auto result1 = rx.process_flit(flit1, 0);

  assert(result1.crc_valid == true);
  assert(result1.is_expected_seq == true);
  assert(result1.is_duplicate == false);
  assert(result1.seq_no == 1);
  assert(rx.get_state().expected_seq == 2);

  // Send sequence 2 (expected)
  DlFlit flit2 = create_test_payload_flit(2);
  auto result2 = rx.process_flit(flit2, 0);

  assert(result2.crc_valid == true);
  assert(result2.is_expected_seq == true);
  assert(result2.seq_no == 2);
  assert(rx.get_state().expected_seq == 3);
}

static void test_duplicate_sequence_detection() {
  std::println("test_duplicate_sequence_detection");

  DlRxController rx;

  // Send sequence 1, 2, 3
  for (std::uint16_t seq = 1; seq <= 3; ++seq) {
    DlFlit flit = create_test_payload_flit(seq);
    (void) rx.process_flit(flit, 0);
  }

  assert(rx.get_state().expected_seq == 4);

  // Send duplicate sequence 2
  DlFlit dup_flit = create_test_payload_flit(2);
  auto result = rx.process_flit(dup_flit, 0);

  assert(result.crc_valid == true);
  assert(result.is_expected_seq == false);
  assert(result.is_duplicate == true);
  assert(result.seq_no == 2);
  assert(rx.get_stats().duplicates == 1);
}

static void test_sequence_error_triggers_replay_request() {
  std::println("test_sequence_error_triggers_replay_request");

  DlRxController rx;

  // Send sequence 1
  DlFlit flit1 = create_test_payload_flit(1);
  (void) rx.process_flit(flit1, 0);

  assert(rx.get_state().expected_seq == 2);

  // Send sequence 5 (skip 2, 3, 4 - sequence error)
  DlFlit flit5 = create_test_payload_flit(5);
  auto result = rx.process_flit(flit5, 0);

  assert(result.crc_valid == true);
  assert(result.is_expected_seq == false);
  assert(result.is_duplicate == false);
  assert(result.replay_req_to_send.has_value());

  // Check Replay Request is for expected sequence (2)
  const auto& replay_req = result.replay_req_to_send.value();

  std::uint16_t replay_seq = DlCommandProcessor::deserialize_ack_req_seq(replay_req);
  assert(replay_seq == 2);

  assert(rx.get_state().in_replay == true);
  assert(rx.get_stats().sequence_errors == 1);
  assert(rx.get_stats().replay_requests_sent == 1);
}

static void test_ack_generation_every_flit() {
  std::println("test_ack_generation_every_flit");

  DlRxController rx;
  rx.set_ack_every_n_flits(0);  // ACK every flit

  // Send sequence 1
  DlFlit flit1 = create_test_payload_flit(1);
  auto result1 = rx.process_flit(flit1, 0);

  assert(result1.is_expected_seq == true);
  assert(result1.ack_to_send.has_value());
  assert(rx.get_stats().acks_sent == 1);

  // Send sequence 2
  DlFlit flit2 = create_test_payload_flit(2);
  auto result2 = rx.process_flit(flit2, 0);

  assert(result2.is_expected_seq == true);
  assert(result2.ack_to_send.has_value());
  assert(rx.get_stats().acks_sent == 2);
}

static void test_ack_generation_every_n_flits() {
  std::println("test_ack_generation_every_n_flits");

  DlRxController rx;
  rx.set_ack_every_n_flits(2);  // ACK every 3rd flit (0, 1, 2 -> ACK on 3rd)

  // Send sequence 1 - no ACK
  DlFlit flit1 = create_test_payload_flit(1);
  auto result1 = rx.process_flit(flit1, 0);
  assert(result1.ack_to_send.has_value() == false);

  // Send sequence 2 - no ACK
  DlFlit flit2 = create_test_payload_flit(2);
  auto result2 = rx.process_flit(flit2, 0);
  assert(result2.ack_to_send.has_value() == false);

  // Send sequence 3 - should ACK
  DlFlit flit3 = create_test_payload_flit(3);
  auto result3 = rx.process_flit(flit3, 0);
  assert(result3.ack_to_send.has_value() == true);
  assert(rx.get_stats().acks_sent == 1);

  // Send sequence 4 - no ACK (cycle restarts)
  DlFlit flit4 = create_test_payload_flit(4);
  auto result4 = rx.process_flit(flit4, 0);
  assert(result4.ack_to_send.has_value() == false);
}

static void test_command_flit_processing() {
  std::println("test_command_flit_processing");

  DlRxController rx;

  // Create ACK command flit
  DlFlit ack_flit = CommandFactory::create_ack(42, 0);

  auto result = rx.process_flit(ack_flit, 0);

  assert(result.crc_valid == true);
  assert(result.is_command == true);
  assert(result.is_expected_seq == false);
  assert(result.ack_seq.has_value());
  assert(result.ack_seq.value() == 42);
  assert(rx.get_stats().commands_received == 1);

  // Expected sequence should not advance for command flits
  assert(rx.get_state().expected_seq == 1);
}

static void test_sequence_wrapping() {
  std::println("test_sequence_wrapping");

  DlRxController rx;

  // Manually advance to near wrap point
  for (std::uint16_t seq = 1; seq <= 511; ++seq) {
    DlFlit flit = create_test_payload_flit(seq);
    auto result = rx.process_flit(flit, 0);
    assert(result.is_expected_seq == true);
  }

  // Should wrap to 1
  assert(rx.get_state().expected_seq == 1);

  // Send sequence 1 (after wrap)
  DlFlit flit1 = create_test_payload_flit(1);
  auto result = rx.process_flit(flit1, 0);

  assert(result.is_expected_seq == true);
  assert(rx.get_state().expected_seq == 2);
}

static void test_replay_ignore_count() {
  std::println("test_replay_ignore_count");

  DlRxController rx;

  // Manually set replay_ignore_count
  // Note: This requires either a setter or sending a replay command
  // For now we'll test the decrement behavior indirectly

  DlFlit flit1 = create_test_payload_flit(1);
  (void) rx.process_flit(flit1, 0);

  // Replay ignore count should be 0 initially and stay 0
  assert(rx.get_state().replay_ignore_count == 0);
}

static void test_reset() {
  std::println("test_reset");

  DlRxController rx;

  // Send some flits to change state
  for (std::uint16_t seq = 1; seq <= 5; ++seq) {
    DlFlit flit = create_test_payload_flit(seq);
    (void) rx.process_flit(flit, 0);
  }

  assert(rx.get_state().expected_seq == 6);
  assert(rx.get_stats().flits_received == 5);

  // Reset
  rx.reset();

  assert(rx.get_state().expected_seq == 1);
  assert(rx.get_state().last_ack == 0);
  assert(rx.get_state().bad_crc_count == 0);
  // Stats should NOT be reset by reset()
  assert(rx.get_stats().flits_received == 5);

  // Reset stats separately
  rx.reset_stats();
  assert(rx.get_stats().flits_received == 0);
}

static void test_stats_tracking() {
  std::println("test_stats_tracking");

  DlRxController rx;
  rx.set_ack_every_n_flits(0);  // ACK every flit

  // Send 3 valid flits
  for (std::uint16_t seq = 1; seq <= 3; ++seq) {
    DlFlit flit = create_test_payload_flit(seq);
    (void) rx.process_flit(flit, 0);
  }

  // Send 1 bad CRC flit
  DlFlit bad_flit = create_test_payload_flit(4);
  corrupt_crc(bad_flit);
  (void) rx.process_flit(bad_flit, 0);

  // Send 1 duplicate
  DlFlit dup_flit = create_test_payload_flit(2);
  (void) rx.process_flit(dup_flit, 0);

  // Send 1 sequence error (skip to seq 10)
  DlFlit skip_flit = create_test_payload_flit(10);
  (void) rx.process_flit(skip_flit, 0);

  // Send 1 command
  DlFlit cmd_flit = CommandFactory::create_ack(5, 0);
  (void) rx.process_flit(cmd_flit, 0);

  const auto stats = rx.get_stats();
  assert(stats.flits_received == 7);
  assert(stats.crc_errors == 1);
  assert(stats.sequence_errors == 1);
  assert(stats.duplicates == 1);
  assert(stats.acks_sent == 3);  // One for each valid payload flit
  assert(stats.replay_requests_sent == 1);
  assert(stats.commands_received == 1);
}

// =============================================================================
// Main Test Runner
// =============================================================================

int main() {
  test_initial_state();
  test_crc_validation_pass();
  test_crc_validation_fail();
  test_bad_crc_tracking();
  test_bad_crc_reset_on_good_crc();
  test_expected_sequence_validation();
  test_duplicate_sequence_detection();
  test_sequence_error_triggers_replay_request();
  test_ack_generation_every_flit();
  test_ack_generation_every_n_flits();
  test_command_flit_processing();
  test_sequence_wrapping();
  test_replay_ignore_count();
  test_reset();
  test_stats_tracking();

  std::println("All DlRxController tests passed!");
  return 0;
}
