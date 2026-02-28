#include <cassert>
#include <print>

#include "ualink/driver_types.h"
#include "ualink/initiator_driver.h"
#include "ualink/memory_model.h"
#include "ualink/target_driver.h"
#include "ualink/trace.h"
#include "ualink/ualink_endpoint.h"

using namespace ualink;

// =============================================================================
// Driver Types Tests
// =============================================================================

static void test_driver_error_to_string() {
  UALINK_TRACE_SCOPED(__func__);

  assert(to_string(DriverError::Success) == "Success");
  assert(to_string(DriverError::NotConnected) == "Driver not connected to endpoint");
  assert(to_string(DriverError::Timeout) == "Operation timed out");
  assert(to_string(DriverError::QueueFull) == "Request queue is full");

  std::println("test_driver_error_to_string: PASS");
}

static void test_driver_result_success() {
  UALINK_TRACE_SCOPED(__func__);

  DriverResult result{};
  result.error = DriverError::Success;
  result.bytes_transferred = 64;

  assert(result.success());
  assert(static_cast<bool>(result));

  std::println("test_driver_result_success: PASS");
}

static void test_driver_result_failure() {
  UALINK_TRACE_SCOPED(__func__);

  DriverResult result{};
  result.error = DriverError::Timeout;
  result.bytes_transferred = 0;

  assert(!result.success());
  assert(!static_cast<bool>(result));

  std::println("test_driver_result_failure: PASS");
}

static void test_device_handle_defaults() {
  UALINK_TRACE_SCOPED(__func__);

  DeviceHandle handle{};
  assert(handle.local_acc_id == 0);
  assert(handle.remote_acc_id == 0);
  assert(handle.default_vc == 0);

  std::println("test_device_handle_defaults: PASS");
}

static void test_request_descriptor_defaults() {
  UALINK_TRACE_SCOPED(__func__);

  RequestDescriptor req{};
  assert(req.type == RequestDescriptor::Type::Read);
  assert(req.remote_addr == 0);
  assert(req.buffer.empty());
  assert(req.length == 0);
  assert(req.vc == 0);
  assert(req.user_context == nullptr);

  std::println("test_request_descriptor_defaults: PASS");
}

// =============================================================================
// Initiator Driver Tests
// =============================================================================

static void test_initiator_driver_construction() {
  UALINK_TRACE_SCOPED(__func__);

  UaLinkInitiatorDriver::Config config{};
  config.max_outstanding_requests = 32;
  config.default_timeout = std::chrono::milliseconds{500};

  UaLinkInitiatorDriver driver(config);

  assert(!driver.is_connected());
  assert(driver.outstanding_requests() == 0);
  assert(driver.config().max_outstanding_requests == 32);

  std::println("test_initiator_driver_construction: PASS");
}

static void test_initiator_driver_connect_disconnect() {
  UALINK_TRACE_SCOPED(__func__);

  UaLinkInitiatorDriver driver;
  UaLinkEndpoint endpoint;

  assert(!driver.is_connected());

  driver.connect(&endpoint);
  assert(driver.is_connected());

  driver.disconnect();
  assert(!driver.is_connected());

  std::println("test_initiator_driver_connect_disconnect: PASS");
}

static void test_initiator_driver_not_connected_error() {
  UALINK_TRACE_SCOPED(__func__);

  UaLinkInitiatorDriver driver;

  // Try to submit without connecting
  RequestDescriptor req{};
  req.type = RequestDescriptor::Type::Read;
  req.remote_addr = 0x1000;
  std::array<std::byte, 64> buffer{};
  req.buffer = buffer;
  req.length = 64;

  auto result = driver.submit_read(req);
  assert(!result.has_value());
  assert(result.error() == DriverError::NotConnected);

  std::println("test_initiator_driver_not_connected_error: PASS");
}

static void test_initiator_driver_invalid_length() {
  UALINK_TRACE_SCOPED(__func__);

  UaLinkInitiatorDriver driver;
  UaLinkEndpoint endpoint;
  driver.connect(&endpoint);

  // Try invalid length (not beat-aligned)
  RequestDescriptor req{};
  req.type = RequestDescriptor::Type::Read;
  req.remote_addr = 0x1000;
  std::array<std::byte, 64> buffer{};
  req.buffer = buffer;
  req.length = 50;  // Not aligned to 64

  auto result = driver.submit_read(req);
  assert(!result.has_value());
  assert(result.error() == DriverError::InvalidLength);

  std::println("test_initiator_driver_invalid_length: PASS");
}

static void test_initiator_driver_invalid_address() {
  UALINK_TRACE_SCOPED(__func__);

  UaLinkInitiatorDriver driver;
  UaLinkEndpoint endpoint;
  driver.connect(&endpoint);

  // Try invalid address (not beat-aligned)
  RequestDescriptor req{};
  req.type = RequestDescriptor::Type::Read;
  req.remote_addr = 0x1001;  // Not aligned to 64
  std::array<std::byte, 64> buffer{};
  req.buffer = buffer;
  req.length = 64;

  auto result = driver.submit_read(req);
  assert(!result.has_value());
  assert(result.error() == DriverError::InvalidAddress);

  std::println("test_initiator_driver_invalid_address: PASS");
}

static void test_initiator_driver_stats() {
  UALINK_TRACE_SCOPED(__func__);

  UaLinkInitiatorDriver driver;
  UaLinkEndpoint endpoint;
  driver.connect(&endpoint);

  auto stats = driver.get_stats();
  assert(stats.requests_submitted == 0);
  assert(stats.requests_completed == 0);
  assert(stats.errors == 0);

  driver.reset_stats();
  stats = driver.get_stats();
  assert(stats.requests_submitted == 0);

  std::println("test_initiator_driver_stats: PASS");
}

// =============================================================================
// Target Driver Tests
// =============================================================================

static void test_target_driver_construction() {
  UALINK_TRACE_SCOPED(__func__);

  MemoryModel memory;
  UaLinkTargetDriver::Config config{};
  config.memory = &memory;
  config.auto_respond = true;

  UaLinkTargetDriver driver(config);

  assert(!driver.is_connected());
  assert(driver.memory() == &memory);

  std::println("test_target_driver_construction: PASS");
}

static void test_target_driver_memory_required() {
  UALINK_TRACE_SCOPED(__func__);

  UaLinkTargetDriver::Config config{};
  config.memory = nullptr;

  bool threw = false;
  try {
    UaLinkTargetDriver driver(config);
  } catch (const std::invalid_argument&) {
    threw = true;
  }

  assert(threw);
  std::println("test_target_driver_memory_required: PASS");
}

static void test_target_driver_region_management() {
  UALINK_TRACE_SCOPED(__func__);

  MemoryModel memory;
  UaLinkTargetDriver::Config config{};
  config.memory = &memory;

  UaLinkTargetDriver driver(config);

  // Register region
  driver.register_region(0x1000, 0x1000);
  assert(driver.is_address_valid(0x1000, 64));
  assert(driver.is_address_valid(0x1F00, 64));
  assert(!driver.is_address_valid(0x2000, 64));  // Past end
  assert(!driver.is_address_valid(0x0000, 64));  // Before start

  // Get regions
  auto regions = driver.get_regions();
  assert(regions.size() == 1);
  assert(regions[0].base_addr == 0x1000);
  assert(regions[0].size == 0x1000);

  // Unregister region
  driver.unregister_region(0x1000);
  regions = driver.get_regions();
  assert(regions.empty());

  std::println("test_target_driver_region_management: PASS");
}

static void test_target_driver_read_only_region() {
  UALINK_TRACE_SCOPED(__func__);

  MemoryModel memory;
  UaLinkTargetDriver::Config config{};
  config.memory = &memory;

  UaLinkTargetDriver driver(config);

  // Register read-only region
  driver.register_region(0x1000, 0x1000, true);

  auto regions = driver.get_regions();
  assert(regions.size() == 1);
  assert(regions[0].read_only);

  std::println("test_target_driver_read_only_region: PASS");
}

static void test_target_driver_overlapping_region_error() {
  UALINK_TRACE_SCOPED(__func__);

  MemoryModel memory;
  UaLinkTargetDriver::Config config{};
  config.memory = &memory;

  UaLinkTargetDriver driver(config);

  driver.register_region(0x1000, 0x1000);

  bool threw = false;
  try {
    driver.register_region(0x1800, 0x1000);  // Overlaps
  } catch (const std::invalid_argument&) {
    threw = true;
  }

  assert(threw);
  std::println("test_target_driver_overlapping_region_error: PASS");
}

static void test_target_driver_stats() {
  UALINK_TRACE_SCOPED(__func__);

  MemoryModel memory;
  UaLinkTargetDriver::Config config{};
  config.memory = &memory;

  UaLinkTargetDriver driver(config);

  auto stats = driver.get_stats();
  assert(stats.requests_received == 0);
  assert(stats.reads_served == 0);
  assert(stats.writes_served == 0);

  driver.reset_stats();
  stats = driver.get_stats();
  assert(stats.requests_received == 0);

  std::println("test_target_driver_stats: PASS");
}

// =============================================================================
// Main
// =============================================================================

int main() {
  std::println("=== Driver Tests ===\n");

  // Driver types tests
  test_driver_error_to_string();
  test_driver_result_success();
  test_driver_result_failure();
  test_device_handle_defaults();
  test_request_descriptor_defaults();

  // Initiator driver tests
  test_initiator_driver_construction();
  test_initiator_driver_connect_disconnect();
  test_initiator_driver_not_connected_error();
  test_initiator_driver_invalid_length();
  test_initiator_driver_invalid_address();
  test_initiator_driver_stats();

  // Target driver tests
  test_target_driver_construction();
  test_target_driver_memory_required();
  test_target_driver_region_management();
  test_target_driver_read_only_region();
  test_target_driver_overlapping_region_error();
  test_target_driver_stats();

  std::println("\n=== All Driver Tests PASSED ===");
  return 0;
}
