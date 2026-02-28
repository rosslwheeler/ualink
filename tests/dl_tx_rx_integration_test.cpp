#include <cassert>
#include <print>
#include <vector>

#include "ualink/dl_command.h"
#include "ualink/dl_flit.h"
#include "ualink/dl_rx_controller.h"
#include "ualink/dl_tx_controller.h"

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

// =============================================================================
// Integration Test Cases
// =============================================================================

static void test_basic_tx_rx_flow() {
  std::println("test_basic_tx_rx_flow");

  DlTxController tx;
  DlRxController rx;
  rx.set_ack_every_n_flits(0);  // ACK every flit

  // Tx: Get sequence for first payload
  auto [seq1, should_add1] = tx.get_next_seq_for_payload();
  assert(seq1 == 1);
  assert(should_add1 == true);

  // Create and send flit
  DlFlit flit1 = create_test_payload_flit(seq1);

  // Rx: Process the flit
  auto result1 = rx.process_flit(flit1, tx.get_state().last_seq & 0x7);

  assert(result1.crc_valid == true);
  assert(result1.is_expected_seq == true);
  assert(result1.seq_no == 1);
  assert(result1.ack_to_send.has_value());

  // Verify ACK was generated for sequence 1
  const auto& ack = result1.ack_to_send.value();
  std::uint16_t ack_seq = DlCommandProcessor::deserialize_ack_req_seq(ack);
  assert(ack_seq == 1);

  // Verify both controllers advanced state correctly
  assert(tx.get_state().last_seq == 1);
  assert(rx.get_state().expected_seq == 2);
}

static void test_multiple_payload_flits_with_acks() {
  std::println("test_multiple_payload_flits_with_acks");

  DlTxController tx;
  DlRxController rx;
  rx.set_ack_every_n_flits(0);  // ACK every flit

  // Send 5 payload flits
  for (int i = 0; i < 5; ++i) {
    auto [seq, should_add] = tx.get_next_seq_for_payload();
    assert(seq == i + 1);
    assert(should_add == true);

    DlFlit flit = create_test_payload_flit(seq);
    auto result = rx.process_flit(flit, tx.get_state().last_seq & 0x7);

    assert(result.crc_valid == true);
    assert(result.is_expected_seq == true);
    assert(result.seq_no == seq);
    assert(result.ack_to_send.has_value());

    std::uint16_t ack_seq = DlCommandProcessor::deserialize_ack_req_seq(result.ack_to_send.value());
    assert(ack_seq == seq);
  }

  assert(tx.get_state().last_seq == 5);
  assert(rx.get_state().expected_seq == 6);
  assert(rx.get_stats().acks_sent == 5);
}

static void test_ack_policy_every_n_flits() {
  std::println("test_ack_policy_every_n_flits");

  DlTxController tx;
  DlRxController rx;
  rx.set_ack_every_n_flits(2);  // ACK every 3rd flit

  std::size_t acks_received = 0;

  // Send 10 payload flits
  for (int i = 0; i < 10; ++i) {
    auto [seq, should_add] = tx.get_next_seq_for_payload();
    DlFlit flit = create_test_payload_flit(seq);
    auto result = rx.process_flit(flit, tx.get_state().last_seq & 0x7);

    assert(result.crc_valid == true);
    assert(result.is_expected_seq == true);

    if (result.ack_to_send.has_value()) {
      acks_received++;
      std::uint16_t ack_seq =
          DlCommandProcessor::deserialize_ack_req_seq(result.ack_to_send.value());
      // ACK should be for the current sequence
      assert(ack_seq == seq);
    }
  }

  // Should have received ACKs on flits 3, 6, 9 (every 3rd)
  assert(acks_received == 3);
  assert(rx.get_stats().acks_sent == 3);
}

static void test_sequence_error_triggers_replay_request() {
  std::println("test_sequence_error_triggers_replay_request");

  DlTxController tx;
  DlRxController rx;

  // Send sequence 1, 2, 3 normally
  for (int i = 1; i <= 3; ++i) {
    auto [seq, should_add] = tx.get_next_seq_for_payload();
    DlFlit flit = create_test_payload_flit(seq);
    auto result = rx.process_flit(flit, tx.get_state().last_seq & 0x7);
    assert(result.is_expected_seq == true);
  }

  assert(rx.get_state().expected_seq == 4);

  // Now send sequence 10 (skip 4-9, causing sequence error)
  [[maybe_unused]] auto [seq10, overflow] = tx.get_next_seq_for_payload();
  // Manually create flit with wrong sequence
  DlFlit flit10 = create_test_payload_flit(10);
  auto result = rx.process_flit(flit10, tx.get_state().last_seq & 0x7);

  assert(result.crc_valid == true);
  assert(result.is_expected_seq == false);
  assert(result.is_duplicate == false);
  assert(result.replay_req_to_send.has_value());

  // Verify Replay Request is for expected sequence (4)
  std::uint16_t replay_seq =
      DlCommandProcessor::deserialize_ack_req_seq(result.replay_req_to_send.value());
  assert(replay_seq == 4);

  assert(rx.get_state().in_replay == true);
  assert(rx.get_stats().sequence_errors == 1);
}

static void test_replay_mode_flow() {
  std::println("test_replay_mode_flow");

  DlTxController tx;
  DlRxController rx;

  // Send 3 flits normally
  for (int i = 1; i <= 3; ++i) {
    auto [seq, should_add] = tx.get_next_seq_for_payload();
    assert(should_add == true);  // Should add to replay buffer
    DlFlit flit = create_test_payload_flit(seq);
    (void) rx.process_flit(flit, tx.get_state().last_seq & 0x7);
  }

  // Simulate Rx sending Replay Request for sequence 2
  // (In real scenario, this would be due to a sequence error)

  // Tx enters replay mode
  tx.start_replay();
  assert(tx.is_replaying() == true);

  // During replay, flits should NOT be added to replay buffer
  auto [replay_seq1, should_add1] = tx.get_next_seq_for_payload();
  assert(should_add1 == false);  // Should NOT add during replay

  auto [replay_seq2, should_add2] = tx.get_next_seq_for_payload();
  assert(should_add2 == false);  // Should NOT add during replay

  // Tx finishes replay
  tx.finish_replay();
  assert(tx.is_replaying() == false);

  // After replay, normal operation resumes
  auto [normal_seq, should_add_normal] = tx.get_next_seq_for_payload();
  assert(should_add_normal == true);  // Back to adding to replay buffer
}

static void test_command_flit_exchange() {
  std::println("test_command_flit_exchange");

  DlTxController tx;
  DlRxController rx;

  // Tx sends a payload flit
  auto [seq1, _] = tx.get_next_seq_for_payload();
  DlFlit payload_flit = create_test_payload_flit(seq1);
  auto result1 = rx.process_flit(payload_flit, tx.get_state().last_seq & 0x7);

  assert(result1.is_expected_seq == true);

  // Tx generates an ACK command flit
  DlFlit ack_flit = tx.generate_ack(seq1);

  // Rx processes the ACK command
  auto result2 = rx.process_flit(ack_flit, tx.get_state().last_seq & 0x7);

  assert(result2.crc_valid == true);
  assert(result2.is_command == true);
  assert(result2.ack_seq.has_value());
  assert(result2.ack_seq.value() == seq1);

  // Command flits should not advance expected sequence
  assert(rx.get_state().expected_seq == 2);  // Still expecting seq 2

  // Tx generates a Replay Request command flit
  DlFlit replay_flit = tx.generate_replay_request(1);

  // Rx processes the Replay Request
  auto result3 = rx.process_flit(replay_flit, tx.get_state().last_seq & 0x7);

  assert(result3.crc_valid == true);
  assert(result3.is_command == true);
  assert(result3.replay_seq.has_value());
  assert(result3.replay_seq.value() == 1);
}

static void test_explicit_count_and_command_scheduling() {
  std::println("test_explicit_count_and_command_scheduling");

  DlTxController tx;

  // Initial explicit count should be 0x1F (31)
  assert(tx.get_state().explicit_count == 0x1F);

  // Tick explicit count 31 times
  for (int i = 0; i < 31; ++i) {
    bool should_send_command = tx.tick_explicit_count();
    if (i < 30) {
      assert(should_send_command == false);
    } else {
      // On 31st tick, should hit command opportunity
      assert(should_send_command == true);
      // Count should reset to 0x1F
      assert(tx.get_state().explicit_count == 0x1F);
    }
  }
}

static void test_first_replay_resets_explicit_count() {
  std::println("test_first_replay_resets_explicit_count");

  DlTxController tx;

  // Decrement explicit count a few times
  for (int i = 0; i < 10; ++i) {
    (void) tx.tick_explicit_count();
  }

  std::uint16_t count_before = tx.get_state().explicit_count;
  assert(count_before < 0x1F);

  // Start replay
  tx.start_replay();
  assert(tx.get_state().first_replay == true);

  // First tick during replay should reset count and return true
  bool should_send_command = tx.tick_explicit_count();
  assert(should_send_command == true);
  assert(tx.get_state().explicit_count == 0x1F);
  assert(tx.get_state().first_replay == false);
}

static void test_sequence_wrapping_integration() {
  std::println("test_sequence_wrapping_integration");

  DlTxController tx;
  DlRxController rx;

  // Manually advance Tx to sequence 510
  for (int i = 0; i < 510; ++i) {
    (void) tx.get_next_seq_for_payload();
  }

  assert(tx.get_state().last_seq == 510);

  // Send sequences 511, then wrap to 1
  auto [seq511, _] = tx.get_next_seq_for_payload();
  assert(seq511 == 511);

  auto [seq1, __] = tx.get_next_seq_for_payload();
  assert(seq1 == 1);  // Wrapped!

  // Rx side: manually advance to match
  for (int i = 1; i <= 511; ++i) {
    DlFlit flit = create_test_payload_flit(i);
    auto result = rx.process_flit(flit, 0);
    assert(result.is_expected_seq == true);
  }

  // Rx should now expect sequence 1 (wrapped)
  assert(rx.get_state().expected_seq == 1);

  // Send wrapped sequence 1
  DlFlit flit1 = create_test_payload_flit(1);
  auto result = rx.process_flit(flit1, 0);
  assert(result.is_expected_seq == true);
  assert(rx.get_state().expected_seq == 2);
}

static void test_duplicate_detection_integration() {
  std::println("test_duplicate_detection_integration");

  DlTxController tx;
  DlRxController rx;

  // Send sequences 1, 2, 3
  for (int i = 1; i <= 3; ++i) {
    auto [seq, _] = tx.get_next_seq_for_payload();
    DlFlit flit = create_test_payload_flit(seq);
    auto result = rx.process_flit(flit, tx.get_state().last_seq & 0x7);
    assert(result.is_expected_seq == true);
  }

  assert(rx.get_state().expected_seq == 4);

  // Re-send sequence 2 (duplicate)
  DlFlit dup_flit = create_test_payload_flit(2);
  auto result = rx.process_flit(dup_flit, tx.get_state().last_seq & 0x7);

  assert(result.crc_valid == true);
  assert(result.is_expected_seq == false);
  assert(result.is_duplicate == true);
  assert(rx.get_stats().duplicates == 1);

  // Expected sequence should not advance
  assert(rx.get_state().expected_seq == 4);
}

static void test_nop_flit_sequence_reuse() {
  std::println("test_nop_flit_sequence_reuse");

  DlTxController tx;

  // Send first payload (seq 1)
  auto [seq1, should_add1] = tx.get_next_seq_for_payload();
  assert(seq1 == 1);
  assert(should_add1 == true);
  assert(tx.get_state().last_seq == 1);

  // Get NOP sequence (should reuse 1)
  std::uint16_t nop_seq = tx.get_seq_for_nop();
  assert(nop_seq == 1);
  assert(tx.get_state().last_seq == 1);  // Unchanged

  // Next payload should be seq 2
  auto [seq2, should_add2] = tx.get_next_seq_for_payload();
  assert(seq2 == 2);
}

static void test_stats_consistency() {
  std::println("test_stats_consistency");

  DlTxController tx;
  DlRxController rx;
  rx.set_ack_every_n_flits(0);

  // Send 10 payload flits
  for (int i = 0; i < 10; ++i) {
    auto [seq, _] = tx.get_next_seq_for_payload();
    DlFlit flit = create_test_payload_flit(seq);
    (void) rx.process_flit(flit, tx.get_state().last_seq & 0x7);
  }

  // Generate 2 ACKs from Tx
  (void) tx.generate_ack(5);
  (void) tx.generate_ack(10);

  // Generate 1 Replay Request from Tx
  (void) tx.generate_replay_request(1);

  // Check Tx stats
  auto tx_stats = tx.get_stats();
  assert(tx_stats.payload_flits_sent == 10);
  assert(tx_stats.ack_flits_sent == 2);
  assert(tx_stats.replay_req_flits_sent == 1);

  // Check Rx stats
  auto rx_stats = rx.get_stats();
  assert(rx_stats.flits_received == 10);
  assert(rx_stats.acks_sent == 10);  // ACK every flit policy
  assert(rx_stats.crc_errors == 0);
  assert(rx_stats.sequence_errors == 0);
}

// =============================================================================
// Main Test Runner
// =============================================================================

int main() {
  test_basic_tx_rx_flow();
  test_multiple_payload_flits_with_acks();
  test_ack_policy_every_n_flits();
  test_sequence_error_triggers_replay_request();
  test_replay_mode_flow();
  test_command_flit_exchange();
  test_explicit_count_and_command_scheduling();
  test_first_replay_resets_explicit_count();
  test_sequence_wrapping_integration();
  test_duplicate_detection_integration();
  test_nop_flit_sequence_reuse();
  test_stats_consistency();

  std::println("All Tx/Rx integration tests passed!");
  return 0;
}
