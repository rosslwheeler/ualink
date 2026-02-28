#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <random>

#include "ualink/dl_flit.h"
#include "ualink/driver_types.h"
#include "ualink/initiator_driver.h"
#include "ualink/memory_model.h"
#include "ualink/target_driver.h"
#include "ualink/ualink_endpoint.h"

namespace ualink {

// =============================================================================
// WireSimulator - Models the physical link between two endpoints
// =============================================================================

class WireSimulator {
public:
  struct Config {
    double packet_drop_probability;
    double crc_corruption_probability;
    std::size_t max_latency_ticks;  // 0 = immediate delivery

    Config()
      : packet_drop_probability{0.0}, crc_corruption_probability{0.0}, max_latency_ticks{0} {}
  };

  struct Stats {
    std::size_t flits_sent_a_to_b{0};
    std::size_t flits_sent_b_to_a{0};
    std::size_t flits_dropped_a_to_b{0};
    std::size_t flits_dropped_b_to_a{0};
    std::size_t flits_corrupted_a_to_b{0};
    std::size_t flits_corrupted_b_to_a{0};
    std::size_t flits_delivered_a_to_b{0};
    std::size_t flits_delivered_b_to_a{0};
  };

  WireSimulator();
  explicit WireSimulator(const Config& config);

  // Enqueue flits for transmission
  void send_a_to_b(const dl::DlFlit& flit);
  void send_b_to_a(const dl::DlFlit& flit);

  // Advance simulation time
  void tick();

  // Check for pending deliveries
  [[nodiscard]] bool has_pending_for_a() const;
  [[nodiscard]] bool has_pending_for_b() const;

  // Receive flits that have arrived
  [[nodiscard]] std::optional<dl::DlFlit> receive_at_a();
  [[nodiscard]] std::optional<dl::DlFlit> receive_at_b();

  // Deterministic error injection (for testing)
  void set_drop_next_a_to_b(std::size_t count);
  void set_drop_next_b_to_a(std::size_t count);
  void set_corrupt_next_a_to_b(std::size_t count);
  void set_corrupt_next_b_to_a(std::size_t count);

  // State queries
  [[nodiscard]] bool is_empty() const;
  [[nodiscard]] std::size_t current_tick() const noexcept { return current_tick_; }

  // Statistics
  [[nodiscard]] Stats get_stats() const noexcept { return stats_; }
  void reset_stats() noexcept;

private:
  struct InFlightFlit {
    dl::DlFlit flit;
    std::size_t delivery_time{0};
  };

  void corrupt_crc(dl::DlFlit& flit);

  Config config_;
  std::deque<InFlightFlit> a_to_b_queue_;
  std::deque<InFlightFlit> b_to_a_queue_;
  std::size_t current_tick_{0};
  Stats stats_;

  // Deterministic error injection state
  std::size_t drop_count_a_to_b_{0};
  std::size_t drop_count_b_to_a_{0};
  std::size_t corrupt_count_a_to_b_{0};
  std::size_t corrupt_count_b_to_a_{0};

  std::mt19937 rng_;
};

// =============================================================================
// SimulatedSystem - Complete test harness with initiator, target, and wire
// =============================================================================

class SimulatedSystem {
public:
  struct Config {
    // Wire configuration
    WireSimulator::Config wire;

    // Initiator configuration
    UaLinkInitiatorDriver::Config initiator;

    // Target configuration (memory will be created if nullptr)
    UaLinkTargetDriver::Config target;

    // Initial credits for both endpoints
    std::uint32_t initial_cmd_credits;
    std::uint32_t initial_data_credits;

    // Memory configuration
    std::size_t target_memory_size;

    Config()
      : wire{},
        initiator{},
        target{},
        initial_cmd_credits{32},
        initial_data_credits{64},
        target_memory_size{1024 * 1024} {}  // 1MB default
  };

  SimulatedSystem();
  explicit SimulatedSystem(const Config& config);
  ~SimulatedSystem();

  // Non-copyable, non-movable (owns endpoints)
  SimulatedSystem(const SimulatedSystem&) = delete;
  SimulatedSystem& operator=(const SimulatedSystem&) = delete;
  SimulatedSystem(SimulatedSystem&&) = delete;
  SimulatedSystem& operator=(SimulatedSystem&&) = delete;

  // === Component Access ===

  [[nodiscard]] UaLinkInitiatorDriver& initiator() noexcept { return *initiator_driver_; }
  [[nodiscard]] const UaLinkInitiatorDriver& initiator() const noexcept {
    return *initiator_driver_;
  }

  [[nodiscard]] UaLinkTargetDriver& target() noexcept { return *target_driver_; }
  [[nodiscard]] const UaLinkTargetDriver& target() const noexcept { return *target_driver_; }

  [[nodiscard]] WireSimulator& wire() noexcept { return wire_; }
  [[nodiscard]] const WireSimulator& wire() const noexcept { return wire_; }

  [[nodiscard]] MemoryModel& memory() noexcept { return *memory_; }
  [[nodiscard]] const MemoryModel& memory() const noexcept { return *memory_; }

  // === Simulation Control ===

  // Run simulation for exactly N ticks
  void run_ticks(std::size_t ticks);

  // Run simulation until all queues are empty or max_ticks reached
  // Returns: number of ticks executed
  std::size_t run_until_idle(std::size_t max_ticks = 10000);

  // Run simulation until a specific condition is met
  // Returns: number of ticks executed, or max_ticks if condition never met
  std::size_t run_until(std::function<bool()> condition, std::size_t max_ticks = 10000);

  // Single tick advance
  void tick();

  // === State Queries ===

  // Check if system is idle (no pending flits or requests)
  [[nodiscard]] bool is_idle() const;

  // Get current simulation tick
  [[nodiscard]] std::size_t current_tick() const noexcept { return wire_.current_tick(); }

  // === Statistics ===

  struct Stats {
    WireSimulator::Stats wire;
    UaLinkInitiatorDriver::Stats initiator;
    UaLinkTargetDriver::Stats target;
  };

  [[nodiscard]] Stats get_stats() const;
  void reset_stats();

  // === Fault Injection ===

  // Inject packet drops on next N flits
  void inject_drops_a_to_b(std::size_t count) { wire_.set_drop_next_a_to_b(count); }
  void inject_drops_b_to_a(std::size_t count) { wire_.set_drop_next_b_to_a(count); }

  // Inject CRC corruption on next N flits
  void inject_corruption_a_to_b(std::size_t count) { wire_.set_corrupt_next_a_to_b(count); }
  void inject_corruption_b_to_a(std::size_t count) { wire_.set_corrupt_next_b_to_a(count); }

private:
  // Configuration
  Config config_;

  // Owned components
  std::unique_ptr<MemoryModel> memory_;
  std::unique_ptr<UaLinkEndpoint> initiator_endpoint_;
  std::unique_ptr<UaLinkEndpoint> target_endpoint_;
  std::unique_ptr<UaLinkInitiatorDriver> initiator_driver_;
  std::unique_ptr<UaLinkTargetDriver> target_driver_;

  // Wire simulation
  WireSimulator wire_;

  // Setup helpers
  void setup_endpoints();
  void setup_drivers();
  void connect_wire();

  // Tick processing
  void process_wire_deliveries();
};

}  // namespace ualink
