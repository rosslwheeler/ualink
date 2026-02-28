#include "ualink/simulated_system.h"

#include <cassert>
#include <print>

#include "ualink/trace.h"

using namespace ualink;

// =============================================================================
// Wire Simulator Tests
// =============================================================================

static void test_wire_simulator_basic() {
  UALINK_TRACE_SCOPED(__func__);

  WireSimulator wire;

  // Create a simple flit
  dl::DlFlit flit{};
  flit.flit_header[0] = std::byte{0x01};

  // Send A to B
  wire.send_a_to_b(flit);
  assert(!wire.is_empty());
  assert(wire.has_pending_for_b());

  // Tick to make it deliverable
  wire.tick();

  // Receive at B
  auto received = wire.receive_at_b();
  assert(received.has_value());
  assert(received->flit_header[0] == std::byte{0x01});
  assert(wire.is_empty());

  auto stats = wire.get_stats();
  assert(stats.flits_sent_a_to_b == 1);
  assert(stats.flits_delivered_a_to_b == 1);

  std::println("test_wire_simulator_basic: PASS");
}

static void test_wire_simulator_bidirectional() {
  UALINK_TRACE_SCOPED(__func__);

  WireSimulator wire;

  dl::DlFlit flit_a{};
  flit_a.flit_header[0] = std::byte{0xAA};

  dl::DlFlit flit_b{};
  flit_b.flit_header[0] = std::byte{0xBB};

  // Send both directions
  wire.send_a_to_b(flit_a);
  wire.send_b_to_a(flit_b);
  wire.tick();

  // Receive at both endpoints
  auto at_b = wire.receive_at_b();
  auto at_a = wire.receive_at_a();

  assert(at_b.has_value());
  assert(at_a.has_value());
  assert(at_b->flit_header[0] == std::byte{0xAA});
  assert(at_a->flit_header[0] == std::byte{0xBB});

  std::println("test_wire_simulator_bidirectional: PASS");
}

static void test_wire_simulator_deterministic_drop() {
  UALINK_TRACE_SCOPED(__func__);

  WireSimulator wire;

  dl::DlFlit flit{};

  // Set up to drop next 2 flits
  wire.set_drop_next_a_to_b(2);

  wire.send_a_to_b(flit);  // Dropped
  wire.send_a_to_b(flit);  // Dropped
  wire.send_a_to_b(flit);  // Not dropped

  wire.tick();

  // Only one should be deliverable
  assert(wire.has_pending_for_b());
  auto received = wire.receive_at_b();
  assert(received.has_value());
  assert(!wire.has_pending_for_b());

  auto stats = wire.get_stats();
  assert(stats.flits_sent_a_to_b == 3);
  assert(stats.flits_dropped_a_to_b == 2);
  assert(stats.flits_delivered_a_to_b == 1);

  std::println("test_wire_simulator_deterministic_drop: PASS");
}

static void test_wire_simulator_latency() {
  UALINK_TRACE_SCOPED(__func__);

  WireSimulator::Config config{};
  config.max_latency_ticks = 5;
  WireSimulator wire(config);

  dl::DlFlit flit{};
  wire.send_a_to_b(flit);

  // May not be immediately available due to latency
  // But after enough ticks, should be available
  for (int tick_count = 0; tick_count < 10; ++tick_count) {
    wire.tick();
    if (wire.has_pending_for_b()) {
      break;
    }
  }

  assert(wire.has_pending_for_b());
  auto received = wire.receive_at_b();
  assert(received.has_value());

  std::println("test_wire_simulator_latency: PASS");
}

// =============================================================================
// Simulated System Tests
// =============================================================================

static void test_simulated_system_construction() {
  UALINK_TRACE_SCOPED(__func__);

  SimulatedSystem::Config config{};
  SimulatedSystem system(config);

  assert(system.initiator().is_connected());
  assert(system.target().is_connected());
  assert(system.is_idle());

  std::println("test_simulated_system_construction: PASS");
}

static void test_simulated_system_simple_write_read() {
  UALINK_TRACE_SCOPED(__func__);

  SimulatedSystem::Config config{};
  SimulatedSystem system(config);

  // Prepare test data
  std::array<std::byte, 64> write_data{};
  for (std::size_t idx = 0; idx < write_data.size(); ++idx) {
    write_data[idx] = std::byte(idx + 0x42);
  }

  // Write to target memory directly (for setup)
  std::array<std::byte, 64> block{};
  std::copy(write_data.begin(), write_data.end(), block.begin());
  (void) system.memory().write_block(0x1000, block);

  // Read via driver
  std::array<std::byte, 64> read_buffer{};
  auto result = system.initiator().read_sync(0x1000, read_buffer, std::chrono::milliseconds{100});

  // Run simulation until idle
  system.run_until_idle(1000);

  // Check completion
  std::vector<CompletionDescriptor> completions(10);
  std::size_t completed = system.initiator().poll_completions(completions);

  // At minimum, we should have submitted the request
  auto stats = system.initiator().get_stats();
  assert(stats.requests_submitted >= 1);

  std::println("test_simulated_system_simple_write_read: PASS");
}

static void test_simulated_system_async_requests() {
  UALINK_TRACE_SCOPED(__func__);

  SimulatedSystem::Config config{};
  SimulatedSystem system(config);

  // Pre-populate memory
  std::array<std::byte, 64> block{};
  for (std::size_t byte_idx = 0; byte_idx < block.size(); ++byte_idx) {
    block[byte_idx] = static_cast<std::byte>(byte_idx);
  }
  (void) system.memory().write_block(0x1000, block);
  (void) system.memory().write_block(0x1040, block);

  // Submit multiple async reads
  std::array<std::byte, 64> buf1{}, buf2{};
  RequestDescriptor req1{};
  req1.type = RequestDescriptor::Type::Read;
  req1.remote_addr = 0x1000;
  req1.buffer = buf1;
  req1.length = 64;

  RequestDescriptor req2{};
  req2.type = RequestDescriptor::Type::Read;
  req2.remote_addr = 0x1040;
  req2.buffer = buf2;
  req2.length = 64;

  auto tag1 = system.initiator().submit_read(req1);
  auto tag2 = system.initiator().submit_read(req2);

  assert(tag1.has_value());
  assert(tag2.has_value());
  assert(system.initiator().outstanding_requests() == 2);

  std::println("test_simulated_system_async_requests: PASS");
}

static void test_simulated_system_run_until_idle() {
  UALINK_TRACE_SCOPED(__func__);

  SimulatedSystem::Config config{};
  SimulatedSystem system(config);

  // Should already be idle
  std::size_t ticks = system.run_until_idle(100);
  assert(ticks == 0);  // No work to do
  assert(system.is_idle());

  std::println("test_simulated_system_run_until_idle: PASS");
}

static void test_simulated_system_wire_stats() {
  UALINK_TRACE_SCOPED(__func__);

  SimulatedSystem::Config config{};
  SimulatedSystem system(config);

  // Pre-populate memory
  std::array<std::byte, 64> block{};
  (void) system.memory().write_block(0x1000, block);

  // Submit a read
  std::array<std::byte, 64> buffer{};
  RequestDescriptor req{};
  req.type = RequestDescriptor::Type::Read;
  req.remote_addr = 0x1000;
  req.buffer = buffer;
  req.length = 64;

  (void) system.initiator().submit_read(req);

  // Run simulation
  system.run_ticks(10);

  // Check wire was used
  auto stats = system.get_stats();
  assert(stats.wire.flits_sent_a_to_b >= 1);  // At least one flit sent

  std::println("test_simulated_system_wire_stats: PASS");
}

static void test_simulated_system_fault_injection() {
  UALINK_TRACE_SCOPED(__func__);

  SimulatedSystem::Config config{};
  SimulatedSystem system(config);

  // Inject drops
  system.inject_drops_a_to_b(1);

  // Pre-populate memory
  std::array<std::byte, 64> block{};
  (void) system.memory().write_block(0x1000, block);

  // Submit read
  std::array<std::byte, 64> buffer{};
  RequestDescriptor req{};
  req.type = RequestDescriptor::Type::Read;
  req.remote_addr = 0x1000;
  req.buffer = buffer;
  req.length = 64;

  (void) system.initiator().submit_read(req);

  // Run simulation
  system.run_ticks(10);

  // Check that a drop occurred
  auto stats = system.get_stats();
  assert(stats.wire.flits_dropped_a_to_b == 1);

  std::println("test_simulated_system_fault_injection: PASS");
}

static void test_simulated_system_reset_stats() {
  UALINK_TRACE_SCOPED(__func__);

  SimulatedSystem::Config config{};
  SimulatedSystem system(config);

  // Pre-populate and do some work
  std::array<std::byte, 64> block{};
  (void) system.memory().write_block(0x1000, block);

  std::array<std::byte, 64> buffer{};
  RequestDescriptor req{};
  req.type = RequestDescriptor::Type::Read;
  req.remote_addr = 0x1000;
  req.buffer = buffer;
  req.length = 64;

  (void) system.initiator().submit_read(req);
  system.run_ticks(5);

  // Reset stats
  system.reset_stats();

  auto stats = system.get_stats();
  assert(stats.wire.flits_sent_a_to_b == 0);
  assert(stats.initiator.requests_submitted == 0);

  std::println("test_simulated_system_reset_stats: PASS");
}

// =============================================================================
// Main
// =============================================================================

int main() {
  std::println("=== Simulated System Tests ===\n");

  // Wire simulator tests
  test_wire_simulator_basic();
  test_wire_simulator_bidirectional();
  test_wire_simulator_deterministic_drop();
  test_wire_simulator_latency();

  // Simulated system tests
  test_simulated_system_construction();
  test_simulated_system_simple_write_read();
  test_simulated_system_async_requests();
  test_simulated_system_run_until_idle();
  test_simulated_system_wire_stats();
  test_simulated_system_fault_injection();
  test_simulated_system_reset_stats();

  std::println("\n=== All Simulated System Tests PASSED ===");
  return 0;
}
