#include "ualink/tl_credit_manager.h"

#include <cassert>
#include <initializer_list>
#include <print>

using namespace ualink::tl;

// =============================================================================
// Test Cases
// =============================================================================

static void test_credit_manager_initial_state() {
  std::println("test_credit_manager_initial_state");

  TlCreditManager mgr;

  // All credits should start at zero
  for (auto cls :
       {CreditClass::kReqCmd, CreditClass::kRspCmd, CreditClass::kReqData, CreditClass::kRspData}) {
    // Pool credits
    assert(mgr.available_credits(cls, CreditType::kPool, 0) == 0);

    // VC credits
    for (VirtualChannel vc = 0; vc < 4; ++vc) {
      assert(mgr.available_credits(cls, CreditType::kVirtualChannel, vc) == 0);
    }
  }

  // Initial release not complete
  assert(!mgr.initial_release_complete());

  // Statistics at zero
  assert(mgr.total_credits_added() == 0);
  assert(mgr.total_credits_consumed() == 0);
  assert(mgr.total_credits_returned() == 0);
}

static void test_add_pool_credits() {
  std::println("test_add_pool_credits");

  TlCreditManager mgr;

  // Add 10 pool credits for ReqCmd
  mgr.add_credits(CreditClass::kReqCmd, CreditType::kPool, 0, 10);

  assert(mgr.available_credits(CreditClass::kReqCmd, CreditType::kPool, 0) == 10);
  assert(mgr.total_credits_added() == 10);

  // Add 5 more
  mgr.add_credits(CreditClass::kReqCmd, CreditType::kPool, 0, 5);

  assert(mgr.available_credits(CreditClass::kReqCmd, CreditType::kPool, 0) == 15);
  assert(mgr.total_credits_added() == 15);
}

static void test_add_vc_credits() {
  std::println("test_add_vc_credits");

  TlCreditManager mgr;

  // Add VC credits for each VC
  for (VirtualChannel vc = 0; vc < 4; ++vc) {
    mgr.add_credits(CreditClass::kRspData, CreditType::kVirtualChannel, vc, vc + 1);
  }

  // Verify each VC has correct credits
  assert(mgr.available_credits(CreditClass::kRspData, CreditType::kVirtualChannel, 0) == 1);
  assert(mgr.available_credits(CreditClass::kRspData, CreditType::kVirtualChannel, 1) == 2);
  assert(mgr.available_credits(CreditClass::kRspData, CreditType::kVirtualChannel, 2) == 3);
  assert(mgr.available_credits(CreditClass::kRspData, CreditType::kVirtualChannel, 3) == 4);

  assert(mgr.total_credits_added() == 10);
}

static void test_consume_credits_success() {
  std::println("test_consume_credits_success");

  TlCreditManager mgr;

  // Add credits
  mgr.add_credits(CreditClass::kReqCmd, CreditType::kPool, 0, 10);

  // Consume 3 credits
  bool success = mgr.consume_credits(CreditClass::kReqCmd, CreditType::kPool, 0, 3);

  assert(success);
  assert(mgr.available_credits(CreditClass::kReqCmd, CreditType::kPool, 0) == 7);
  assert(mgr.consumed_credits(CreditClass::kReqCmd, CreditType::kPool, 0) == 3);
  assert(mgr.total_credits_consumed() == 3);
}

static void test_consume_credits_insufficient() {
  std::println("test_consume_credits_insufficient");

  TlCreditManager mgr;

  // Add 5 credits
  mgr.add_credits(CreditClass::kReqData, CreditType::kVirtualChannel, 1, 5);

  // Try to consume 10 (should fail)
  bool success = mgr.consume_credits(CreditClass::kReqData, CreditType::kVirtualChannel, 1, 10);

  assert(!success);
  // Available credits should be unchanged
  assert(mgr.available_credits(CreditClass::kReqData, CreditType::kVirtualChannel, 1) == 5);
  assert(mgr.consumed_credits(CreditClass::kReqData, CreditType::kVirtualChannel, 1) == 0);
  assert(mgr.total_credits_consumed() == 0);
}

static void test_return_credits() {
  std::println("test_return_credits");

  TlCreditManager mgr;

  // Add and consume credits
  mgr.add_credits(CreditClass::kRspCmd, CreditType::kPool, 0, 20);
  [[maybe_unused]] bool consumed =
      mgr.consume_credits(CreditClass::kRspCmd, CreditType::kPool, 0, 8);

  assert(mgr.available_credits(CreditClass::kRspCmd, CreditType::kPool, 0) == 12);
  assert(mgr.consumed_credits(CreditClass::kRspCmd, CreditType::kPool, 0) == 8);

  // Return 5 credits
  mgr.return_credits(CreditClass::kRspCmd, CreditType::kPool, 0, 5);

  assert(mgr.available_credits(CreditClass::kRspCmd, CreditType::kPool, 0) == 17);
  assert(mgr.consumed_credits(CreditClass::kRspCmd, CreditType::kPool, 0) == 3);
  assert(mgr.returned_credits(CreditClass::kRspCmd, CreditType::kPool, 0) == 5);
  assert(mgr.total_credits_returned() == 5);
}

static void test_credit_isolation_between_classes() {
  std::println("test_credit_isolation_between_classes");

  TlCreditManager mgr;

  // Add credits to different classes
  mgr.add_credits(CreditClass::kReqCmd, CreditType::kPool, 0, 10);
  mgr.add_credits(CreditClass::kRspCmd, CreditType::kPool, 0, 20);
  mgr.add_credits(CreditClass::kReqData, CreditType::kPool, 0, 30);
  mgr.add_credits(CreditClass::kRspData, CreditType::kPool, 0, 40);

  // Verify isolation
  assert(mgr.available_credits(CreditClass::kReqCmd, CreditType::kPool, 0) == 10);
  assert(mgr.available_credits(CreditClass::kRspCmd, CreditType::kPool, 0) == 20);
  assert(mgr.available_credits(CreditClass::kReqData, CreditType::kPool, 0) == 30);
  assert(mgr.available_credits(CreditClass::kRspData, CreditType::kPool, 0) == 40);
}

static void test_credit_isolation_between_vcs() {
  std::println("test_credit_isolation_between_vcs");

  TlCreditManager mgr;

  // Add different amounts to each VC
  mgr.add_credits(CreditClass::kReqData, CreditType::kVirtualChannel, 0, 5);
  mgr.add_credits(CreditClass::kReqData, CreditType::kVirtualChannel, 1, 10);
  mgr.add_credits(CreditClass::kReqData, CreditType::kVirtualChannel, 2, 15);
  mgr.add_credits(CreditClass::kReqData, CreditType::kVirtualChannel, 3, 20);

  // Consume from VC 1
  [[maybe_unused]] bool consumed2 =
      mgr.consume_credits(CreditClass::kReqData, CreditType::kVirtualChannel, 1, 3);

  // Verify isolation
  assert(mgr.available_credits(CreditClass::kReqData, CreditType::kVirtualChannel, 0) == 5);
  assert(mgr.available_credits(CreditClass::kReqData, CreditType::kVirtualChannel, 1) == 7);
  assert(mgr.available_credits(CreditClass::kReqData, CreditType::kVirtualChannel, 2) == 15);
  assert(mgr.available_credits(CreditClass::kReqData, CreditType::kVirtualChannel, 3) == 20);
}

static void test_pool_vs_vc_isolation() {
  std::println("test_pool_vs_vc_isolation");

  TlCreditManager mgr;

  // Add pool credits
  mgr.add_credits(CreditClass::kReqCmd, CreditType::kPool, 0, 100);

  // Add VC credits
  mgr.add_credits(CreditClass::kReqCmd, CreditType::kVirtualChannel, 0, 50);

  // Pool and VC should be independent
  assert(mgr.available_credits(CreditClass::kReqCmd, CreditType::kPool, 0) == 100);
  assert(mgr.available_credits(CreditClass::kReqCmd, CreditType::kVirtualChannel, 0) == 50);

  // Consume from pool
  [[maybe_unused]] bool consumed3 =
      mgr.consume_credits(CreditClass::kReqCmd, CreditType::kPool, 0, 20);

  // VC credits should be unchanged
  assert(mgr.available_credits(CreditClass::kReqCmd, CreditType::kPool, 0) == 80);
  assert(mgr.available_credits(CreditClass::kReqCmd, CreditType::kVirtualChannel, 0) == 50);
}

static void test_data_credit_granularity() {
  std::println("test_data_credit_granularity");

  TlCreditManager mgr;

  // Add 10 data credits (each = 64B buffer = 2 data half-flits)
  mgr.add_credits(CreditClass::kReqData, CreditType::kPool, 0, 10);

  // Write with 3 beats (3 * 64B) requires 3 data credits
  bool success = mgr.consume_credits(CreditClass::kReqData, CreditType::kPool, 0, 3);
  assert(success);
  assert(mgr.available_credits(CreditClass::kReqData, CreditType::kPool, 0) == 7);

  // Write with 8 beats requires 8 credits (should fail, only 7 available)
  success = mgr.consume_credits(CreditClass::kReqData, CreditType::kPool, 0, 8);
  assert(!success);
}

static void test_initial_release_complete() {
  std::println("test_initial_release_complete");

  TlCreditManager mgr;

  assert(!mgr.initial_release_complete());

  // Mark as complete
  mgr.set_initial_release_complete();

  assert(mgr.initial_release_complete());
}

static void test_reset() {
  std::println("test_reset");

  TlCreditManager mgr;

  // Add and consume credits
  mgr.add_credits(CreditClass::kReqCmd, CreditType::kPool, 0, 50);
  [[maybe_unused]] bool consumed4 =
      mgr.consume_credits(CreditClass::kReqCmd, CreditType::kPool, 0, 10);
  mgr.return_credits(CreditClass::kReqCmd, CreditType::kPool, 0, 5);
  mgr.set_initial_release_complete();

  // Reset
  mgr.reset();

  // All state should be cleared
  assert(mgr.available_credits(CreditClass::kReqCmd, CreditType::kPool, 0) == 0);
  assert(mgr.consumed_credits(CreditClass::kReqCmd, CreditType::kPool, 0) == 0);
  assert(mgr.returned_credits(CreditClass::kReqCmd, CreditType::kPool, 0) == 0);
  assert(!mgr.initial_release_complete());
  assert(mgr.total_credits_added() == 0);
  assert(mgr.total_credits_consumed() == 0);
  assert(mgr.total_credits_returned() == 0);
}

static void test_zero_credit_operations() {
  std::println("test_zero_credit_operations");

  TlCreditManager mgr;

  // Add 10 credits
  mgr.add_credits(CreditClass::kRspData, CreditType::kPool, 0, 10);

  // Add 0 credits (should be no-op)
  mgr.add_credits(CreditClass::kRspData, CreditType::kPool, 0, 0);
  assert(mgr.available_credits(CreditClass::kRspData, CreditType::kPool, 0) == 10);

  // Consume 0 credits (should succeed)
  bool success = mgr.consume_credits(CreditClass::kRspData, CreditType::kPool, 0, 0);
  assert(success);
  assert(mgr.available_credits(CreditClass::kRspData, CreditType::kPool, 0) == 10);

  // Return 0 credits (should be no-op)
  mgr.return_credits(CreditClass::kRspData, CreditType::kPool, 0, 0);
  assert(mgr.available_credits(CreditClass::kRspData, CreditType::kPool, 0) == 10);
}

static void test_multiple_consume_and_return_cycles() {
  std::println("test_multiple_consume_and_return_cycles");

  TlCreditManager mgr;

  // Add 20 credits
  mgr.add_credits(CreditClass::kReqCmd, CreditType::kVirtualChannel, 2, 20);

  // Cycle 1: consume 5, return 3
  [[maybe_unused]] bool consumed5 =
      mgr.consume_credits(CreditClass::kReqCmd, CreditType::kVirtualChannel, 2, 5);
  assert(mgr.available_credits(CreditClass::kReqCmd, CreditType::kVirtualChannel, 2) == 15);
  mgr.return_credits(CreditClass::kReqCmd, CreditType::kVirtualChannel, 2, 3);
  assert(mgr.available_credits(CreditClass::kReqCmd, CreditType::kVirtualChannel, 2) == 18);

  // Cycle 2: consume 7, return 7
  [[maybe_unused]] bool consumed6 =
      mgr.consume_credits(CreditClass::kReqCmd, CreditType::kVirtualChannel, 2, 7);
  assert(mgr.available_credits(CreditClass::kReqCmd, CreditType::kVirtualChannel, 2) == 11);
  mgr.return_credits(CreditClass::kReqCmd, CreditType::kVirtualChannel, 2, 7);
  assert(mgr.available_credits(CreditClass::kReqCmd, CreditType::kVirtualChannel, 2) == 18);

  // Verify consumed tracking
  assert(mgr.consumed_credits(CreditClass::kReqCmd, CreditType::kVirtualChannel, 2) == 2);
  assert(mgr.returned_credits(CreditClass::kReqCmd, CreditType::kVirtualChannel, 2) == 10);
}

static void test_all_classes_and_vcs() {
  std::println("test_all_classes_and_vcs");

  TlCreditManager mgr;

  // Add credits to all combinations
  for (auto cls :
       {CreditClass::kReqCmd, CreditClass::kRspCmd, CreditClass::kReqData, CreditClass::kRspData}) {
    // Pool
    mgr.add_credits(cls, CreditType::kPool, 0, 100);

    // All VCs
    for (VirtualChannel vc = 0; vc < 4; ++vc) {
      mgr.add_credits(cls, CreditType::kVirtualChannel, vc, 50);
    }
  }

  // Verify all are set correctly
  for (auto cls :
       {CreditClass::kReqCmd, CreditClass::kRspCmd, CreditClass::kReqData, CreditClass::kRspData}) {
    assert(mgr.available_credits(cls, CreditType::kPool, 0) == 100);
    for (VirtualChannel vc = 0; vc < 4; ++vc) {
      assert(mgr.available_credits(cls, CreditType::kVirtualChannel, vc) == 50);
    }
  }

  // Total added = 4 classes * (1 pool + 4 VCs) * credits
  // = 4 * 5 * (100 pool + 4*50 VCs) / 5 per class
  // = 4 * (100 + 200) = 1200
  assert(mgr.total_credits_added() == 1200);
}

// =============================================================================
// Main Test Runner
// =============================================================================

int main() {
  test_credit_manager_initial_state();
  test_add_pool_credits();
  test_add_vc_credits();
  test_consume_credits_success();
  test_consume_credits_insufficient();
  test_return_credits();
  test_credit_isolation_between_classes();
  test_credit_isolation_between_vcs();
  test_pool_vs_vc_isolation();
  test_data_credit_granularity();
  test_initial_release_complete();
  test_reset();
  test_zero_credit_operations();
  test_multiple_consume_and_return_cycles();
  test_all_classes_and_vcs();

  std::println("All TL credit manager tests passed!");
  return 0;
}
