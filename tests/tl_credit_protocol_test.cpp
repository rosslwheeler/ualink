#include "ualink/tl_credit_protocol.h"

#include <cassert>
#include <print>

using namespace ualink::tl;

// =============================================================================
// Test Cases
// =============================================================================

static void test_credit_protocol_initial_state() {
  std::println("test_credit_protocol_initial_state");

  TlCreditProtocol protocol;

  // Initial state: no credits available
  assert(!protocol.has_credits(CreditClass::kReqCmd, CreditType::kPool, 0, 1));
  assert(!protocol.has_credits(CreditClass::kRspCmd, CreditType::kPool, 0, 1));
  assert(!protocol.has_credits(CreditClass::kReqData, CreditType::kPool, 0, 1));
  assert(!protocol.has_credits(CreditClass::kRspData, CreditType::kPool, 0, 1));

  // Initial release not complete
  assert(!protocol.initial_release_complete());

  // Statistics at zero
  assert(protocol.total_fc_fields_processed() == 0);
  assert(protocol.total_fc_fields_generated() == 0);
  assert(protocol.total_credits_returned() == 0);
}

static void test_process_flow_control_field() {
  std::println("test_process_flow_control_field");

  TlCreditProtocol protocol;

  // Create FC field with credits
  FlowControlNopField fc;
  fc.req_cmd = 10;
  fc.rsp_cmd = 20;
  fc.req_data = 30;
  fc.rsp_data = 40;

  // Process FC field
  bool success = protocol.process_flow_control_field(fc);
  assert(success);

  // Verify credits were added
  assert(protocol.has_credits(CreditClass::kReqCmd, CreditType::kPool, 0, 10));
  assert(protocol.has_credits(CreditClass::kRspCmd, CreditType::kPool, 0, 20));
  assert(protocol.has_credits(CreditClass::kReqData, CreditType::kPool, 0, 30));
  assert(protocol.has_credits(CreditClass::kRspData, CreditType::kPool, 0, 40));

  assert(protocol.total_fc_fields_processed() == 1);
}

static void test_consume_credits_success() {
  std::println("test_consume_credits_success");

  TlCreditProtocol protocol;

  // Add credits via FC field
  FlowControlNopField fc;
  fc.req_cmd = 50;
  (void) protocol.process_flow_control_field(fc);

  // Consume credits
  bool consumed = protocol.consume_credits(CreditClass::kReqCmd, CreditType::kPool, 0, 10);
  assert(consumed);

  // Verify remaining credits
  assert(protocol.has_credits(CreditClass::kReqCmd, CreditType::kPool, 0, 40));
  assert(!protocol.has_credits(CreditClass::kReqCmd, CreditType::kPool, 0, 41));
}

static void test_consume_credits_insufficient() {
  std::println("test_consume_credits_insufficient");

  TlCreditProtocol protocol;

  // Add 10 credits
  FlowControlNopField fc;
  fc.req_data = 10;
  (void) protocol.process_flow_control_field(fc);

  // Try to consume 20 (should fail)
  bool consumed = protocol.consume_credits(CreditClass::kReqData, CreditType::kPool, 0, 20);
  assert(!consumed);

  // Original credits unchanged
  assert(protocol.has_credits(CreditClass::kReqData, CreditType::kPool, 0, 10));
}

static void test_mark_for_return_and_generate() {
  std::println("test_mark_for_return_and_generate");

  TlCreditProtocol protocol;

  // Mark credits for return
  protocol.mark_for_return(CreditClass::kReqCmd, 5);
  protocol.mark_for_return(CreditClass::kRspCmd, 10);
  protocol.mark_for_return(CreditClass::kReqData, 15);
  protocol.mark_for_return(CreditClass::kRspData, 20);

  // Generate credit return
  auto fc = protocol.generate_credit_return();
  assert(fc.has_value());

  assert(fc->req_cmd == 5);
  assert(fc->rsp_cmd == 10);
  assert(fc->req_data == 15);
  assert(fc->rsp_data == 20);

  assert(protocol.total_fc_fields_generated() == 1);
  assert(protocol.total_credits_returned() == 50);
}

static void test_generate_credit_return_when_none_pending() {
  std::println("test_generate_credit_return_when_none_pending");

  TlCreditProtocol protocol;

  // Try to generate without any pending returns
  auto fc = protocol.generate_credit_return();
  assert(!fc.has_value());

  assert(protocol.total_fc_fields_generated() == 0);
}

static void test_credit_return_clamping() {
  std::println("test_credit_return_clamping");

  TlCreditProtocol protocol;

  // Mark more credits than fit in FC field
  // req_cmd, rsp_cmd: 6 bits (max 63)
  // req_data, rsp_data: 8 bits (max 255)
  protocol.mark_for_return(CreditClass::kReqCmd, 100);   // Exceeds 63
  protocol.mark_for_return(CreditClass::kRspCmd, 70);    // Exceeds 63
  protocol.mark_for_return(CreditClass::kReqData, 300);  // Exceeds 255
  protocol.mark_for_return(CreditClass::kRspData, 260);  // Exceeds 255

  // Generate first FC field (clamped)
  auto fc1 = protocol.generate_credit_return();
  assert(fc1.has_value());
  assert(fc1->req_cmd == 63);    // Clamped
  assert(fc1->rsp_cmd == 63);    // Clamped
  assert(fc1->req_data == 255);  // Clamped
  assert(fc1->rsp_data == 255);  // Clamped

  // Generate second FC field (remaining)
  auto fc2 = protocol.generate_credit_return();
  assert(fc2.has_value());
  assert(fc2->req_cmd == 37);   // 100 - 63
  assert(fc2->rsp_cmd == 7);    // 70 - 63
  assert(fc2->req_data == 45);  // 300 - 255
  assert(fc2->rsp_data == 5);   // 260 - 255

  // No more credits to return
  auto fc3 = protocol.generate_credit_return();
  assert(!fc3.has_value());
}

static void test_add_initial_credits() {
  std::println("test_add_initial_credits");

  TlCreditProtocol protocol;

  // Add initial credits to each class
  protocol.add_initial_credits(CreditClass::kReqCmd, 32);
  protocol.add_initial_credits(CreditClass::kRspCmd, 32);
  protocol.add_initial_credits(CreditClass::kReqData, 64);
  protocol.add_initial_credits(CreditClass::kRspData, 64);

  // Verify credits are available as Pool credits
  assert(protocol.has_credits(CreditClass::kReqCmd, CreditType::kPool, 0, 32));
  assert(protocol.has_credits(CreditClass::kRspCmd, CreditType::kPool, 0, 32));
  assert(protocol.has_credits(CreditClass::kReqData, CreditType::kPool, 0, 64));
  assert(protocol.has_credits(CreditClass::kRspData, CreditType::kPool, 0, 64));
}

static void test_initial_credit_release_complete() {
  std::println("test_initial_credit_release_complete");

  TlCreditProtocol protocol;

  assert(!protocol.initial_release_complete());

  // Mark as complete
  protocol.set_initial_release_complete();

  assert(protocol.initial_release_complete());
}

static void test_generate_initial_credit_release_complete_message() {
  std::println("test_generate_initial_credit_release_complete_message");

  TlCreditProtocol protocol;

  // Generate message without shared mode
  auto msg1 = protocol.generate_initial_credit_release_complete(false);
  auto bytes1 = msg1.serialize();
  assert(bytes1[0] == std::byte{0x01});
  assert(bytes1[1] == std::byte{0x00});  // Shared mode bit = 0

  // Generate message with shared mode
  auto msg2 = protocol.generate_initial_credit_release_complete(true);
  auto bytes2 = msg2.serialize();
  assert(bytes2[0] == std::byte{0x01});
  assert(bytes2[1] == std::byte{0x01});  // Shared mode bit = 1
}

static void test_credit_manager_access() {
  std::println("test_credit_manager_access");

  TlCreditProtocol protocol;

  // Add credits
  FlowControlNopField fc;
  fc.req_cmd = 100;
  (void) protocol.process_flow_control_field(fc);

  // Access credit manager directly
  const auto& mgr = protocol.credit_manager();
  assert(mgr.available_credits(CreditClass::kReqCmd, CreditType::kPool, 0) == 100);
}

static void test_multiple_fc_field_processing() {
  std::println("test_multiple_fc_field_processing");

  TlCreditProtocol protocol;

  // Process multiple FC fields
  FlowControlNopField fc1;
  fc1.req_cmd = 10;
  fc1.rsp_cmd = 20;

  FlowControlNopField fc2;
  fc2.req_data = 30;
  fc2.rsp_data = 40;

  FlowControlNopField fc3;
  fc3.req_cmd = 5;
  fc3.req_data = 10;

  (void) protocol.process_flow_control_field(fc1);
  (void) protocol.process_flow_control_field(fc2);
  (void) protocol.process_flow_control_field(fc3);

  // Verify credits accumulated
  assert(protocol.has_credits(CreditClass::kReqCmd, CreditType::kPool, 0, 15));
  assert(protocol.has_credits(CreditClass::kRspCmd, CreditType::kPool, 0, 20));
  assert(protocol.has_credits(CreditClass::kReqData, CreditType::kPool, 0, 40));
  assert(protocol.has_credits(CreditClass::kRspData, CreditType::kPool, 0, 40));

  assert(protocol.total_fc_fields_processed() == 3);
}

static void test_consume_and_return_cycle() {
  std::println("test_consume_and_return_cycle");

  TlCreditProtocol protocol;

  // Add initial credits
  FlowControlNopField fc;
  fc.req_cmd = 50;
  (void) protocol.process_flow_control_field(fc);

  // Consume credits
  bool consumed = protocol.consume_credits(CreditClass::kReqCmd, CreditType::kPool, 0, 10);
  assert(consumed);
  assert(protocol.has_credits(CreditClass::kReqCmd, CreditType::kPool, 0, 40));

  // Mark for return
  protocol.mark_for_return(CreditClass::kReqCmd, 10);

  // Generate credit return
  auto fc_return = protocol.generate_credit_return();
  assert(fc_return.has_value());
  assert(fc_return->req_cmd == 10);

  // Process the return as if we received it back
  // (In real system, remote side would send this back)
  (void) protocol.process_flow_control_field(*fc_return);

  // Credits should be back to 50
  assert(protocol.has_credits(CreditClass::kReqCmd, CreditType::kPool, 0, 50));
}

static void test_reset() {
  std::println("test_reset");

  TlCreditProtocol protocol;

  // Add credits and process FC fields
  FlowControlNopField fc;
  fc.req_cmd = 100;
  (void) protocol.process_flow_control_field(fc);

  (void) protocol.consume_credits(CreditClass::kReqCmd, CreditType::kPool, 0, 10);
  protocol.mark_for_return(CreditClass::kReqCmd, 5);
  protocol.set_initial_release_complete();

  // Reset
  protocol.reset();

  // All state should be cleared
  assert(!protocol.has_credits(CreditClass::kReqCmd, CreditType::kPool, 0, 1));
  assert(!protocol.initial_release_complete());
  assert(protocol.total_fc_fields_processed() == 0);
  assert(protocol.total_fc_fields_generated() == 0);
  assert(protocol.total_credits_returned() == 0);

  // No credits to return
  auto fc_return = protocol.generate_credit_return();
  assert(!fc_return.has_value());
}

static void test_zero_credit_fc_field() {
  std::println("test_zero_credit_fc_field");

  TlCreditProtocol protocol;

  // Process FC field with all zeros
  FlowControlNopField fc;
  fc.req_cmd = 0;
  fc.rsp_cmd = 0;
  fc.req_data = 0;
  fc.rsp_data = 0;

  bool success = protocol.process_flow_control_field(fc);
  assert(success);

  // No credits should be available
  assert(!protocol.has_credits(CreditClass::kReqCmd, CreditType::kPool, 0, 1));

  assert(protocol.total_fc_fields_processed() == 1);
}

static void test_mark_for_return_zero_credits() {
  std::println("test_mark_for_return_zero_credits");

  TlCreditProtocol protocol;

  // Mark zero credits for return
  protocol.mark_for_return(CreditClass::kReqCmd, 0);

  // Should generate nothing
  auto fc = protocol.generate_credit_return();
  assert(!fc.has_value());
}

static void test_data_credit_granularity() {
  std::println("test_data_credit_granularity");

  TlCreditProtocol protocol;

  // Add 100 data credits
  FlowControlNopField fc;
  fc.req_data = 100;
  (void) protocol.process_flow_control_field(fc);

  // Each data credit = 64B buffer = 2 data half-flits
  // Write with 3 beats (3 * 64B) requires 3 data credits
  assert(protocol.has_credits(CreditClass::kReqData, CreditType::kPool, 0, 3));

  bool consumed = protocol.consume_credits(CreditClass::kReqData, CreditType::kPool, 0, 3);
  assert(consumed);

  assert(protocol.has_credits(CreditClass::kReqData, CreditType::kPool, 0, 97));
}

static void test_vc_credits() {
  std::println("test_vc_credits");

  TlCreditProtocol protocol;

  // Manually add VC credits via credit manager
  protocol.credit_manager().add_credits(CreditClass::kReqCmd, CreditType::kVirtualChannel, 1, 20);

  // Check VC credits
  assert(protocol.has_credits(CreditClass::kReqCmd, CreditType::kVirtualChannel, 1, 20));

  // Consume VC credits
  bool consumed = protocol.consume_credits(CreditClass::kReqCmd, CreditType::kVirtualChannel, 1, 5);
  assert(consumed);

  assert(protocol.has_credits(CreditClass::kReqCmd, CreditType::kVirtualChannel, 1, 15));
}

static void test_mixed_pool_and_vc_credits() {
  std::println("test_mixed_pool_and_vc_credits");

  TlCreditProtocol protocol;

  // Add Pool credits via FC field
  FlowControlNopField fc;
  fc.req_cmd = 50;
  (void) protocol.process_flow_control_field(fc);

  // Add VC credits manually
  protocol.credit_manager().add_credits(CreditClass::kReqCmd, CreditType::kVirtualChannel, 2, 30);

  // Pool and VC credits are independent
  assert(protocol.has_credits(CreditClass::kReqCmd, CreditType::kPool, 0, 50));
  assert(protocol.has_credits(CreditClass::kReqCmd, CreditType::kVirtualChannel, 2, 30));

  // Consume from Pool
  bool consumed1 = protocol.consume_credits(CreditClass::kReqCmd, CreditType::kPool, 0, 10);
  assert(consumed1);

  // VC credits unchanged
  assert(protocol.has_credits(CreditClass::kReqCmd, CreditType::kVirtualChannel, 2, 30));
}

// =============================================================================
// Main Test Runner
// =============================================================================

int main() {
  test_credit_protocol_initial_state();
  test_process_flow_control_field();
  test_consume_credits_success();
  test_consume_credits_insufficient();
  test_mark_for_return_and_generate();
  test_generate_credit_return_when_none_pending();
  test_credit_return_clamping();
  test_add_initial_credits();
  test_initial_credit_release_complete();
  test_generate_initial_credit_release_complete_message();
  test_credit_manager_access();
  test_multiple_fc_field_processing();
  test_consume_and_return_cycle();
  test_reset();
  test_zero_credit_fc_field();
  test_mark_for_return_zero_credits();
  test_data_credit_granularity();
  test_vc_credits();
  test_mixed_pool_and_vc_credits();

  std::println("All TL credit protocol tests passed!");
  return 0;
}
