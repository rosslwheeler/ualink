#include "ualink/simulated_system.h"

#include <algorithm>
#include <print>
#include <random>

#include "ualink/trace.h"

namespace ualink {

// =============================================================================
// WireSimulator Implementation
// =============================================================================

WireSimulator::WireSimulator() : rng_(std::random_device{}()) {
  UALINK_TRACE_SCOPED(__func__);
}

WireSimulator::WireSimulator(const Config& config) : config_(config), rng_(std::random_device{}()) {
  UALINK_TRACE_SCOPED(__func__);
}

void WireSimulator::send_a_to_b(const dl::DlFlit& flit) {
  UALINK_TRACE_SCOPED(__func__);
  stats_.flits_sent_a_to_b++;

  // Check for deterministic drop
  if (drop_count_a_to_b_ > 0) {
    drop_count_a_to_b_--;
    stats_.flits_dropped_a_to_b++;
    return;
  }

  // Check for probabilistic drop
  if (config_.packet_drop_probability > 0.0) {
    std::uniform_real_distribution<double> dist(0.0, 1.0);
    if (dist(rng_) < config_.packet_drop_probability) {
      stats_.flits_dropped_a_to_b++;
      return;
    }
  }

  dl::DlFlit processed_flit = flit;

  // Check for deterministic corruption
  if (corrupt_count_a_to_b_ > 0) {
    corrupt_count_a_to_b_--;
    corrupt_crc(processed_flit);
    stats_.flits_corrupted_a_to_b++;
  }
  // Check for probabilistic corruption
  else if (config_.crc_corruption_probability > 0.0) {
    std::uniform_real_distribution<double> dist(0.0, 1.0);
    if (dist(rng_) < config_.crc_corruption_probability) {
      corrupt_crc(processed_flit);
      stats_.flits_corrupted_a_to_b++;
    }
  }

  std::size_t latency = 0;
  if (config_.max_latency_ticks > 0) {
    std::uniform_int_distribution<std::size_t> dist(0, config_.max_latency_ticks);
    latency = dist(rng_);
  }

  a_to_b_queue_.push_back({processed_flit, current_tick_ + latency});
}

void WireSimulator::send_b_to_a(const dl::DlFlit& flit) {
  UALINK_TRACE_SCOPED(__func__);
  stats_.flits_sent_b_to_a++;

  // Check for deterministic drop
  if (drop_count_b_to_a_ > 0) {
    drop_count_b_to_a_--;
    stats_.flits_dropped_b_to_a++;
    return;
  }

  // Check for probabilistic drop
  if (config_.packet_drop_probability > 0.0) {
    std::uniform_real_distribution<double> dist(0.0, 1.0);
    if (dist(rng_) < config_.packet_drop_probability) {
      stats_.flits_dropped_b_to_a++;
      return;
    }
  }

  dl::DlFlit processed_flit = flit;

  // Check for deterministic corruption
  if (corrupt_count_b_to_a_ > 0) {
    corrupt_count_b_to_a_--;
    corrupt_crc(processed_flit);
    stats_.flits_corrupted_b_to_a++;
  }
  // Check for probabilistic corruption
  else if (config_.crc_corruption_probability > 0.0) {
    std::uniform_real_distribution<double> dist(0.0, 1.0);
    if (dist(rng_) < config_.crc_corruption_probability) {
      corrupt_crc(processed_flit);
      stats_.flits_corrupted_b_to_a++;
    }
  }

  std::size_t latency = 0;
  if (config_.max_latency_ticks > 0) {
    std::uniform_int_distribution<std::size_t> dist(0, config_.max_latency_ticks);
    latency = dist(rng_);
  }

  b_to_a_queue_.push_back({processed_flit, current_tick_ + latency});
}

void WireSimulator::tick() {
  current_tick_++;
}

bool WireSimulator::has_pending_for_a() const {
  for (const auto& item : b_to_a_queue_) {
    if (item.delivery_time <= current_tick_) {
      return true;
    }
  }
  return false;
}

bool WireSimulator::has_pending_for_b() const {
  for (const auto& item : a_to_b_queue_) {
    if (item.delivery_time <= current_tick_) {
      return true;
    }
  }
  return false;
}

std::optional<dl::DlFlit> WireSimulator::receive_at_a() {
  for (auto it = b_to_a_queue_.begin(); it != b_to_a_queue_.end(); ++it) {
    if (it->delivery_time <= current_tick_) {
      dl::DlFlit flit = it->flit;
      b_to_a_queue_.erase(it);
      stats_.flits_delivered_b_to_a++;
      return flit;
    }
  }
  return std::nullopt;
}

std::optional<dl::DlFlit> WireSimulator::receive_at_b() {
  for (auto it = a_to_b_queue_.begin(); it != a_to_b_queue_.end(); ++it) {
    if (it->delivery_time <= current_tick_) {
      dl::DlFlit flit = it->flit;
      a_to_b_queue_.erase(it);
      stats_.flits_delivered_a_to_b++;
      return flit;
    }
  }
  return std::nullopt;
}

void WireSimulator::set_drop_next_a_to_b(std::size_t count) {
  drop_count_a_to_b_ = count;
}

void WireSimulator::set_drop_next_b_to_a(std::size_t count) {
  drop_count_b_to_a_ = count;
}

void WireSimulator::set_corrupt_next_a_to_b(std::size_t count) {
  corrupt_count_a_to_b_ = count;
}

void WireSimulator::set_corrupt_next_b_to_a(std::size_t count) {
  corrupt_count_b_to_a_ = count;
}

bool WireSimulator::is_empty() const {
  return a_to_b_queue_.empty() && b_to_a_queue_.empty();
}

void WireSimulator::reset_stats() noexcept {
  stats_ = Stats{};
}

void WireSimulator::corrupt_crc(dl::DlFlit& flit) {
  // Flip a bit in the CRC area
  flit.crc[0] ^= std::byte{0xFF};
}

// =============================================================================
// SimulatedSystem Implementation
// =============================================================================

SimulatedSystem::SimulatedSystem() : SimulatedSystem(Config{}) {}

SimulatedSystem::SimulatedSystem(const Config& config) : config_(config), wire_(config.wire) {
  UALINK_TRACE_SCOPED(__func__);

  // Create memory model
  memory_ = std::make_unique<MemoryModel>();

  // Create endpoints
  EndpointConfig endpoint_config{};
  endpoint_config.enable_crc_check = true;
  endpoint_config.enable_ack_nak = true;

  initiator_endpoint_ = std::make_unique<UaLinkEndpoint>(endpoint_config);
  target_endpoint_ = std::make_unique<UaLinkEndpoint>(endpoint_config);

  // Setup drivers
  setup_drivers();

  // Connect wire
  connect_wire();
}

SimulatedSystem::~SimulatedSystem() {
  UALINK_TRACE_SCOPED(__func__);
  // Drivers disconnect in their destructors
}

void SimulatedSystem::setup_drivers() {
  UALINK_TRACE_SCOPED(__func__);

  // Create initiator driver
  UaLinkInitiatorDriver::Config init_config = config_.initiator;
  init_config.device.local_acc_id = 0;
  init_config.device.remote_acc_id = 1;
  initiator_driver_ = std::make_unique<UaLinkInitiatorDriver>(init_config);
  initiator_driver_->connect(initiator_endpoint_.get());

  // Create target driver
  UaLinkTargetDriver::Config target_config = config_.target;
  target_config.device.local_acc_id = 1;
  target_config.device.remote_acc_id = 0;
  target_config.memory = memory_.get();
  target_config.auto_respond = true;
  target_driver_ = std::make_unique<UaLinkTargetDriver>(target_config);
  target_driver_->connect(target_endpoint_.get());

  // Register default memory region
  target_driver_->register_region(0, config_.target_memory_size);
}

void SimulatedSystem::connect_wire() {
  UALINK_TRACE_SCOPED(__func__);

  // Initiator sends to target (A -> B)
  initiator_driver_->set_flit_transmit_callback(
      [this](const dl::DlFlit& flit) { wire_.send_a_to_b(flit); });

  // Target sends to initiator (B -> A)
  target_driver_->set_flit_transmit_callback(
      [this](const dl::DlFlit& flit) { wire_.send_b_to_a(flit); });
}

void SimulatedSystem::run_ticks(std::size_t ticks) {
  UALINK_TRACE_SCOPED(__func__);

  for (std::size_t tick_idx = 0; tick_idx < ticks; ++tick_idx) {
    tick();
  }
}

std::size_t SimulatedSystem::run_until_idle(std::size_t max_ticks) {
  UALINK_TRACE_SCOPED(__func__);

  std::size_t ticks_executed = 0;

  while (ticks_executed < max_ticks) {
    if (is_idle()) {
      break;
    }
    tick();
    ticks_executed++;
  }

  return ticks_executed;
}

std::size_t SimulatedSystem::run_until(std::function<bool()> condition, std::size_t max_ticks) {
  UALINK_TRACE_SCOPED(__func__);

  std::size_t ticks_executed = 0;

  while (ticks_executed < max_ticks) {
    if (condition()) {
      break;
    }
    tick();
    ticks_executed++;
  }

  return ticks_executed;
}

void SimulatedSystem::tick() {
  UALINK_TRACE_SCOPED(__func__);

  // Advance wire time
  wire_.tick();

  // Process wire deliveries
  process_wire_deliveries();

  // Process driver ticks
  initiator_driver_->process_tick();
  target_driver_->process_tick();
}

bool SimulatedSystem::is_idle() const {
  // Check wire has no pending flits
  if (!wire_.is_empty()) {
    return false;
  }

  // Check initiator has no outstanding requests
  if (initiator_driver_->outstanding_requests() > 0) {
    return false;
  }

  return true;
}

SimulatedSystem::Stats SimulatedSystem::get_stats() const {
  Stats stats{};
  stats.wire = wire_.get_stats();
  stats.initiator = initiator_driver_->get_stats();
  stats.target = target_driver_->get_stats();
  return stats;
}

void SimulatedSystem::reset_stats() {
  wire_.reset_stats();
  initiator_driver_->reset_stats();
  target_driver_->reset_stats();
}

void SimulatedSystem::process_wire_deliveries() {
  UALINK_TRACE_SCOPED(__func__);

  // Deliver flits to target (A -> B)
  while (wire_.has_pending_for_b()) {
    auto flit = wire_.receive_at_b();
    if (flit.has_value()) {
      target_driver_->receive_flit(flit.value());
    }
  }

  // Deliver flits to initiator (B -> A)
  while (wire_.has_pending_for_a()) {
    auto flit = wire_.receive_at_a();
    if (flit.has_value()) {
      initiator_endpoint_->receive_flit(flit.value());
    }
  }
}

}  // namespace ualink
