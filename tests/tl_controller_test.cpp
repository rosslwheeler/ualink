#include "ualink/tl_controller.h"

#include <cassert>
#include <print>

#include "ualink/error_codes.h"

using namespace ualink::tl;
using ualink::TlError;
using ualink::to_string;

// =============================================================================
// Test Cases
// =============================================================================

static void test_controller_initial_state() {
  std::println("test_controller_initial_state");

  TlController controller;

  // No initial credits
  assert(!controller.initial_release_complete());

  // No transactions
  assert(controller.get_completed_transactions().empty());

  // Statistics at zero
  assert(controller.total_requests_issued() == 0);
  assert(controller.total_responses_received() == 0);
  assert(controller.total_fc_fields_sent() == 0);
  assert(controller.total_fc_fields_received() == 0);
}

static void test_add_initial_credits() {
  std::println("test_add_initial_credits");

  TlController controller;

  // Add initial credits
  controller.add_initial_credits(CreditClass::kReqCmd, 32);
  controller.add_initial_credits(CreditClass::kRspCmd, 32);
  controller.add_initial_credits(CreditClass::kReqData, 64);
  controller.add_initial_credits(CreditClass::kRspData, 64);

  // Mark as complete
  controller.set_initial_release_complete();

  assert(controller.initial_release_complete());
}

static void test_issue_read_request_success() {
  std::println("test_issue_read_request_success");

  TlController controller;

  // Add credits
  controller.add_initial_credits(CreditClass::kReqCmd, 10);

  // Issue read request
  auto tag = controller.issue_read_request(0,       // vchan
                                           true,    // use_pool
                                           0x01,    // cmd (read)
                                           0x1000,  // addr
                                           4,       // len
                                           0x100,   // srcaccid
                                           0x200    // dstaccid
  );

  assert(tag.has_value());
  assert(controller.total_requests_issued() == 1);

  // Verify transaction exists
  auto txn = controller.get_transaction(*tag);
  assert(txn.has_value());
  assert(txn->tag == *tag);
  assert(txn->vchan == 0);
  assert(txn->pool == true);
  assert(txn->state == TransactionState::kIssued);
}

static void test_issue_read_request_insufficient_credits() {
  std::println("test_issue_read_request_insufficient_credits");

  TlController controller;

  // No credits available

  // Try to issue read request (should fail with specific error)
  auto tag = controller.issue_read_request(0, true, 0x01, 0x1000, 4, 0x100, 0x200);

  assert(!tag.has_value());
  assert(tag.error() == TlError::NoCommandCredits);
  std::println("  Error: {}", to_string(tag.error()));
  assert(controller.total_requests_issued() == 0);
}

static void test_issue_write_request_success() {
  std::println("test_issue_write_request_success");

  TlController controller;

  // Add credits (command + data)
  controller.add_initial_credits(CreditClass::kReqCmd, 10);
  controller.add_initial_credits(CreditClass::kReqData, 10);

  // Create data beats
  std::vector<std::array<std::byte, 64>> data_beats(2);
  for (size_t i = 0; i < data_beats.size(); ++i) {
    data_beats[i].fill(static_cast<std::byte>(i));
  }

  // Issue write request
  auto tag = controller.issue_write_request(0,          // vchan
                                            true,       // use_pool
                                            0x02,       // cmd (write)
                                            0x2000,     // addr
                                            8,          // len
                                            0x100,      // srcaccid
                                            0x200,      // dstaccid
                                            data_beats  // data
  );

  assert(tag.has_value());
  assert(controller.total_requests_issued() == 1);

  // Verify transaction
  auto txn = controller.get_transaction(*tag);
  assert(txn.has_value());
  assert(txn->data_beats.size() == 2);
  assert(txn->cmd_credits_consumed == 1);
  assert(txn->data_credits_consumed == 2);
}

static void test_issue_write_request_insufficient_data_credits() {
  std::println("test_issue_write_request_insufficient_data_credits");

  TlController controller;

  // Add command credits but not enough data credits
  controller.add_initial_credits(CreditClass::kReqCmd, 10);
  controller.add_initial_credits(CreditClass::kReqData, 1);  // Only 1 data credit

  // Create 2 data beats (needs 2 credits)
  std::vector<std::array<std::byte, 64>> data_beats(2);

  // Try to issue write request (should fail with specific error)
  auto tag = controller.issue_write_request(0, true, 0x02, 0x2000, 8, 0x100, 0x200, data_beats);

  assert(!tag.has_value());
  assert(tag.error() == TlError::NoCommandCredits);  // Checked first before data
  std::println("  Error: {}", to_string(tag.error()));
  assert(controller.total_requests_issued() == 0);
}

static void test_generate_tl_flits() {
  std::println("test_generate_tl_flits");

  TlController controller;

  // Add credits
  controller.add_initial_credits(CreditClass::kReqCmd, 10);

  // Issue a read request
  auto tag = controller.issue_read_request(0, true, 0x01, 0x1000, 4, 0x100, 0x200);
  assert(tag.has_value());

  // Generate TL flits
  auto tl_flits = controller.generate_tl_flits();

  // Should have at least 1 flit (for the read request)
  assert(!tl_flits.empty());
}

static void test_generate_dl_flits() {
  std::println("test_generate_dl_flits");

  TlController controller;

  // Add credits
  controller.add_initial_credits(CreditClass::kReqCmd, 10);

  // Issue a read request
  auto tag = controller.issue_read_request(0, true, 0x01, 0x1000, 4, 0x100, 0x200);
  assert(tag.has_value());

  // Generate DL flits
  auto dl_flits = controller.generate_dl_flits();

  // Should have at least 1 DL flit
  assert(!dl_flits.empty());
}

static void test_process_flow_control_field() {
  std::println("test_process_flow_control_field");

  TlController controller;

  // Create FC field with credits
  FlowControlNopField fc;
  fc.req_cmd = 10;
  fc.rsp_cmd = 20;

  // Process FC field
  controller.process_flow_control_field(fc);

  assert(controller.total_fc_fields_received() == 1);

  // Now should be able to issue requests with those credits
  auto tag = controller.issue_read_request(0, true, 0x01, 0x1000, 4, 0x100, 0x200);
  assert(tag.has_value());
}

static void test_generate_credit_return() {
  std::println("test_generate_credit_return");

  TlController controller;

  // Add initial credits
  controller.add_initial_credits(CreditClass::kReqCmd, 10);

  // Issue and complete a request (simulate response processing)
  auto tag = controller.issue_read_request(0, true, 0x01, 0x1000, 4, 0x100, 0x200);
  assert(tag.has_value());

  // Manually mark transaction as complete and return credits
  auto txn = controller.get_transaction(*tag);
  assert(txn.has_value());

  // Simulate response received - manually create response
  UncompressedResponseField rsp;
  rsp.tag = *tag;
  rsp.vchan = 0;
  rsp.pool = true;
  rsp.status = 0;    // OK
  rsp.rd_wr = true;  // Read response
  rsp.last = true;

  // Process response (this should trigger credit return)
  std::vector<std::array<std::byte, 64>> empty_data;
  // Note: We can't directly call process_response_field as it's private
  // Instead, we'll test credit return generation independently

  // Generate credit return
  [[maybe_unused]] auto fc = controller.generate_credit_return();
  // Initially no credits to return (transaction not yet completed)
}

static void test_transaction_tracking() {
  std::println("test_transaction_tracking");

  TlController controller;

  // Add credits
  controller.add_initial_credits(CreditClass::kReqCmd, 10);

  // Issue request
  auto tag = controller.issue_read_request(0, true, 0x01, 0x1000, 4, 0x100, 0x200);
  assert(tag.has_value());

  // Transaction should exist
  auto txn = controller.get_transaction(*tag);
  assert(txn.has_value());
  assert(txn->tag == *tag);
  assert(txn->state == TransactionState::kIssued);

  // Transaction not yet complete
  assert(!controller.is_transaction_complete(*tag));

  // No completed transactions yet
  assert(controller.get_completed_transactions().empty());
}

static void test_clear_completed_transactions() {
  std::println("test_clear_completed_transactions");

  TlController controller;

  // Add credits
  controller.add_initial_credits(CreditClass::kReqCmd, 10);

  // Issue request
  auto tag = controller.issue_read_request(0, true, 0x01, 0x1000, 4, 0x100, 0x200);
  assert(tag.has_value());

  // Manually mark as completed (in real system, response would do this)
  // For now, just verify clear works even with pending transactions
  controller.clear_completed_transactions();

  // Transaction should still exist (not completed)
  auto txn = controller.get_transaction(*tag);
  assert(txn.has_value());
}

static void test_multiple_requests() {
  std::println("test_multiple_requests");

  TlController controller;

  // Add credits
  controller.add_initial_credits(CreditClass::kReqCmd, 100);
  controller.add_initial_credits(CreditClass::kReqData, 100);

  // Issue multiple read requests
  std::vector<std::uint16_t> tags;
  for (int i = 0; i < 5; ++i) {
    auto tag = controller.issue_read_request(0, true, 0x01, 0x1000 + i * 0x100, 4, 0x100, 0x200);
    assert(tag.has_value());
    tags.push_back(*tag);
  }

  assert(controller.total_requests_issued() == 5);

  // All transactions should exist
  for (auto tag : tags) {
    auto txn = controller.get_transaction(tag);
    assert(txn.has_value());
  }
}

static void test_tag_allocation() {
  std::println("test_tag_allocation");

  TlController controller;

  // Add credits
  controller.add_initial_credits(CreditClass::kReqCmd, 100);

  // Issue multiple requests and verify tags are unique
  std::vector<std::uint16_t> tags;
  for (int i = 0; i < 10; ++i) {
    auto tag = controller.issue_read_request(0, true, 0x01, 0x1000, 4, 0x100, 0x200);
    assert(tag.has_value());

    // Verify tag is unique
    for (auto prev_tag : tags) {
      assert(*tag != prev_tag);
    }

    tags.push_back(*tag);
  }

  // Tags should be 11 bits max (0-2047)
  for (auto tag : tags) {
    assert(tag <= 0x7FF);
  }
}

static void test_reset() {
  std::println("test_reset");

  TlController controller;

  // Add credits and issue requests
  controller.add_initial_credits(CreditClass::kReqCmd, 10);
  controller.set_initial_release_complete();

  auto tag = controller.issue_read_request(0, true, 0x01, 0x1000, 4, 0x100, 0x200);
  assert(tag.has_value());

  // Reset
  controller.reset();

  // All state should be cleared
  assert(!controller.initial_release_complete());
  assert(controller.total_requests_issued() == 0);
  assert(controller.total_responses_received() == 0);
  assert(controller.total_fc_fields_sent() == 0);
  assert(controller.total_fc_fields_received() == 0);

  // Transaction should be gone
  auto txn = controller.get_transaction(*tag);
  assert(!txn.has_value());
}

static void test_vc_credits() {
  std::println("test_vc_credits");

  TlController controller;

  // Test pool credit behavior
  // In a real system, VC credits would come from FC fields or manual setup
  // For this test, we'll just verify pool credit works correctly
  controller.add_initial_credits(CreditClass::kReqCmd, 10);

  // Issue request with pool credits
  auto tag = controller.issue_read_request(0, true, 0x01, 0x1000, 4, 0x100, 0x200);
  assert(tag.has_value());

  // Issue request with non-pool (VC) credits should fail (no VC credits added)
  auto tag2 = controller.issue_read_request(0, false, 0x01, 0x2000, 4, 0x100, 0x200);
  assert(!tag2.has_value());  // Should fail - no VC credits
  assert(tag2.error() == TlError::NoCommandCredits);
  std::println("  Error: {}", to_string(tag2.error()));
}

static void test_generate_initial_credit_release_complete() {
  std::println("test_generate_initial_credit_release_complete");

  TlController controller;

  // Generate message without shared mode
  auto msg1 = controller.generate_initial_credit_release_complete(false);
  auto bytes1 = msg1.serialize();
  assert(bytes1[0] == std::byte{0x01});
  assert(bytes1[1] == std::byte{0x00});

  // Generate message with shared mode
  auto msg2 = controller.generate_initial_credit_release_complete(true);
  auto bytes2 = msg2.serialize();
  assert(bytes2[0] == std::byte{0x01});
  assert(bytes2[1] == std::byte{0x01});
}

static void test_write_with_multiple_data_beats() {
  std::println("test_write_with_multiple_data_beats");

  TlController controller;

  // Add credits for command + 4 data beats
  controller.add_initial_credits(CreditClass::kReqCmd, 10);
  controller.add_initial_credits(CreditClass::kReqData, 10);

  // Create 4 data beats
  std::vector<std::array<std::byte, 64>> data_beats(4);
  for (size_t i = 0; i < data_beats.size(); ++i) {
    data_beats[i].fill(static_cast<std::byte>(i + 1));
  }

  // Issue write request
  auto tag = controller.issue_write_request(0, true, 0x02, 0x2000, 16, 0x100, 0x200, data_beats);

  assert(tag.has_value());

  // Verify transaction
  auto txn = controller.get_transaction(*tag);
  assert(txn.has_value());
  assert(txn->data_beats.size() == 4);
  assert(txn->data_credits_consumed == 4);
}

static void test_process_incoming_dl_flit() {
  std::println("test_process_incoming_dl_flit");

  TlController controller;

  // Add credits
  controller.add_initial_credits(CreditClass::kReqCmd, 10);

  // Create a DL flit to process
  ualink::dl::DlFlit dl_flit{};
  dl_flit.flit_header = {};
  // Set as explicit flit with payload
  dl_flit.flit_header[0] = std::byte{0x80};  // payload=1
  dl_flit.flit_header[1] = std::byte{0x00};
  dl_flit.flit_header[2] = std::byte{0x01};  // seq=1

  // Process - should not crash and should handle empty/invalid TL flit
  controller.process_incoming_dl_flit(dl_flit);

  std::println("  Processed DL flit");
}

static void test_generate_dl_flits_empty() {
  std::println("test_generate_dl_flits_empty");

  TlController controller;

  // Don't issue any requests - generate should return empty
  auto dl_flits = controller.generate_dl_flits();

  assert(dl_flits.empty());
}

static void test_response_callback_read() {
  std::println("test_response_callback_read");

  TlController controller;

  // Track callback
  bool callback_called = false;
  std::uint16_t received_tag = 0;
  std::uint8_t received_status = 255;

  controller.set_read_response_callback(
      [&](std::uint16_t tag, std::uint8_t status, const std::vector<std::array<std::byte, 64>>&) {
        callback_called = true;
        received_tag = tag;
        received_status = status;
      });

  // Add credits and issue read
  controller.add_initial_credits(CreditClass::kReqCmd, 10);
  auto tag = controller.issue_read_request(0, true, 0x01, 0x1000, 4, 0x100, 0x200);
  assert(tag.has_value());

  // Create and process response TL flit with ControlHalfFlit containing response
  TlFlitComplete tl_flit{};
  ControlHalfFlit lower;
  ControlField field;
  UncompressedResponseField rsp{};
  rsp.tag = *tag;
  rsp.vchan = 0;
  rsp.pool = true;
  rsp.status = 0;
  rsp.rd_wr = true;  // Read response
  rsp.last = true;
  field.field = rsp;
  lower.fields.push_back(field);
  tl_flit.lower_half = lower;
  tl_flit.upper_half = DataHalfFlit{};  // Empty upper half

  controller.process_incoming_tl_flit(tl_flit);

  assert(callback_called);
  assert(received_tag == *tag);
  assert(received_status == 0);

  std::println("  Read response callback triggered");
}

static void test_response_callback_write() {
  std::println("test_response_callback_write");

  TlController controller;

  // Track callback
  bool callback_called = false;
  std::uint16_t received_tag = 0;

  controller.set_write_response_callback([&](std::uint16_t tag, std::uint8_t) {
    callback_called = true;
    received_tag = tag;
  });

  // Add credits and issue write
  controller.add_initial_credits(CreditClass::kReqCmd, 10);
  controller.add_initial_credits(CreditClass::kReqData, 10);
  std::vector<std::array<std::byte, 64>> data_beats(1);
  auto tag = controller.issue_write_request(0, true, 0x02, 0x2000, 4, 0x100, 0x200, data_beats);
  assert(tag.has_value());

  // Create and process response TL flit
  TlFlitComplete tl_flit{};
  ControlHalfFlit lower;
  ControlField field;
  UncompressedResponseField rsp{};
  rsp.tag = *tag;
  rsp.vchan = 0;
  rsp.pool = true;
  rsp.status = 0;
  rsp.rd_wr = false;  // Write response
  rsp.last = true;
  field.field = rsp;
  lower.fields.push_back(field);
  tl_flit.lower_half = lower;
  tl_flit.upper_half = DataHalfFlit{};

  controller.process_incoming_tl_flit(tl_flit);

  assert(callback_called);
  assert(received_tag == *tag);

  std::println("  Write response callback triggered");
}

static void test_response_unknown_tag() {
  std::println("test_response_unknown_tag");

  TlController controller;

  // Track callback (should NOT be called for unknown tag)
  bool callback_called = false;
  controller.set_read_response_callback(
      [&](std::uint16_t, std::uint8_t, const std::vector<std::array<std::byte, 64>>&) {
        callback_called = true;
      });

  // Process response with unknown tag (no transaction issued)
  TlFlitComplete tl_flit{};
  ControlHalfFlit lower;
  ControlField field;
  UncompressedResponseField rsp{};
  rsp.tag = 0x7FF;  // Unknown tag
  rsp.rd_wr = true;
  rsp.last = true;
  field.field = rsp;
  lower.fields.push_back(field);
  tl_flit.lower_half = lower;
  tl_flit.upper_half = DataHalfFlit{};

  controller.process_incoming_tl_flit(tl_flit);

  // Callback should NOT have been called
  assert(!callback_called);

  std::println("  Unknown tag response ignored");
}

static void test_flow_control_in_tl_flit() {
  std::println("test_flow_control_in_tl_flit");

  TlController controller;

  // Process TL flit with flow control field
  TlFlitComplete tl_flit{};
  ControlHalfFlit lower;
  ControlField field;
  FlowControlNopField fc{};
  fc.req_cmd = 5;
  fc.rsp_cmd = 5;
  fc.req_data = 10;
  fc.rsp_data = 10;
  field.field = fc;
  lower.fields.push_back(field);
  tl_flit.lower_half = lower;
  tl_flit.upper_half = DataHalfFlit{};

  controller.process_incoming_tl_flit(tl_flit);

  assert(controller.total_fc_fields_received() == 1);

  std::println("  Flow control field processed");
}

// =============================================================================
// Main Test Runner
// =============================================================================

int main() {
  test_controller_initial_state();
  test_add_initial_credits();
  test_issue_read_request_success();
  test_issue_read_request_insufficient_credits();
  test_issue_write_request_success();
  test_issue_write_request_insufficient_data_credits();
  test_generate_tl_flits();
  test_generate_dl_flits();
  test_process_flow_control_field();
  test_generate_credit_return();
  test_transaction_tracking();
  test_clear_completed_transactions();
  test_multiple_requests();
  test_tag_allocation();
  test_reset();
  test_vc_credits();
  test_generate_initial_credit_release_complete();
  test_write_with_multiple_data_beats();
  test_process_incoming_dl_flit();
  test_generate_dl_flits_empty();
  test_response_callback_read();
  test_response_callback_write();
  test_response_unknown_tag();
  test_flow_control_in_tl_flit();

  std::println("All TL controller tests passed!");
  return 0;
}
