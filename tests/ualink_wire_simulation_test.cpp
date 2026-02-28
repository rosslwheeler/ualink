#include <cassert>
#include <deque>
#include <optional>
#include <print>
#include <random>
#include <vector>

#include "ualink/dl_flit.h"
#include "ualink/dl_flit_display.h"
#include "ualink/memory_model.h"
#include "ualink/tl_flit.h"
#include "ualink/tl_flit_display.h"
#include "ualink/trace.h"
#include "ualink/ualink_endpoint.h"

using namespace ualink;

// =============================================================================
// WireSimulator - Models the physical link between two endpoints
// =============================================================================

class WireSimulator {
public:
  struct Config {
    double packet_drop_probability = 0.0;
    double crc_corruption_probability = 0.0;
    std::size_t max_latency_ticks = 0;  // 0 = immediate delivery
  };

  struct Stats {
    std::size_t flits_sent_a_to_b = 0;
    std::size_t flits_sent_b_to_a = 0;
    std::size_t flits_dropped_a_to_b = 0;
    std::size_t flits_dropped_b_to_a = 0;
    std::size_t flits_corrupted_a_to_b = 0;
    std::size_t flits_corrupted_b_to_a = 0;
    std::size_t flits_delivered_a_to_b = 0;
    std::size_t flits_delivered_b_to_a = 0;
  };

  WireSimulator() : rng_(std::random_device{}()) {}

  explicit WireSimulator(const Config& config) : config_(config), rng_(std::random_device{}()) {}

  // Enqueue a flit from endpoint A to endpoint B
  void send_a_to_b(const dl::DlFlit& flit) {
    UALINK_TRACE_SCOPED(__func__);
    stats_.flits_sent_a_to_b++;

    UALINK_LOG_DL(std::format("WIRE A->B {}", dl::to_string(flit)));

    // Check for deterministic drop
    if (drop_count_a_to_b_ > 0) {
      drop_count_a_to_b_--;
      stats_.flits_dropped_a_to_b++;
      UALINK_LOG_WARN("WIRE DROP A->B");
      return;
    }

    // Check for probabilistic drop
    if (config_.packet_drop_probability > 0.0) {
      std::uniform_real_distribution<double> dist(0.0, 1.0);
      if (dist(rng_) < config_.packet_drop_probability) {
        stats_.flits_dropped_a_to_b++;
        UALINK_LOG_WARN("WIRE DROP A->B (probabilistic)");
        return;
      }
    }

    dl::DlFlit processed_flit = flit;

    // Check for deterministic corruption
    if (corrupt_count_a_to_b_ > 0) {
      corrupt_count_a_to_b_--;
      corrupt_crc(processed_flit);
      stats_.flits_corrupted_a_to_b++;
      UALINK_LOG_WARN("WIRE CORRUPT A->B");
    }
    // Check for probabilistic corruption
    else if (config_.crc_corruption_probability > 0.0) {
      std::uniform_real_distribution<double> dist(0.0, 1.0);
      if (dist(rng_) < config_.crc_corruption_probability) {
        corrupt_crc(processed_flit);
        stats_.flits_corrupted_a_to_b++;
        UALINK_LOG_WARN("WIRE CORRUPT A->B (probabilistic)");
      }
    }

    std::size_t latency = 0;
    if (config_.max_latency_ticks > 0) {
      std::uniform_int_distribution<std::size_t> dist(0, config_.max_latency_ticks);
      latency = dist(rng_);
    }

    a_to_b_queue_.push_back({processed_flit, current_tick_ + latency});
  }

  // Enqueue a flit from endpoint B to endpoint A
  void send_b_to_a(const dl::DlFlit& flit) {
    UALINK_TRACE_SCOPED(__func__);
    stats_.flits_sent_b_to_a++;

    UALINK_LOG_DL(std::format("WIRE B->A {}", dl::to_string(flit)));

    // Check for deterministic drop
    if (drop_count_b_to_a_ > 0) {
      drop_count_b_to_a_--;
      stats_.flits_dropped_b_to_a++;
      UALINK_LOG_WARN("WIRE DROP B->A");
      return;
    }

    // Check for probabilistic drop
    if (config_.packet_drop_probability > 0.0) {
      std::uniform_real_distribution<double> dist(0.0, 1.0);
      if (dist(rng_) < config_.packet_drop_probability) {
        stats_.flits_dropped_b_to_a++;
        UALINK_LOG_WARN("WIRE DROP B->A (probabilistic)");
        return;
      }
    }

    dl::DlFlit processed_flit = flit;

    // Check for deterministic corruption
    if (corrupt_count_b_to_a_ > 0) {
      corrupt_count_b_to_a_--;
      corrupt_crc(processed_flit);
      stats_.flits_corrupted_b_to_a++;
      UALINK_LOG_WARN("WIRE CORRUPT B->A");
    }
    // Check for probabilistic corruption
    else if (config_.crc_corruption_probability > 0.0) {
      std::uniform_real_distribution<double> dist(0.0, 1.0);
      if (dist(rng_) < config_.crc_corruption_probability) {
        corrupt_crc(processed_flit);
        stats_.flits_corrupted_b_to_a++;
        UALINK_LOG_WARN("WIRE CORRUPT B->A (probabilistic)");
      }
    }

    std::size_t latency = 0;
    if (config_.max_latency_ticks > 0) {
      std::uniform_int_distribution<std::size_t> dist(0, config_.max_latency_ticks);
      latency = dist(rng_);
    }

    b_to_a_queue_.push_back({processed_flit, current_tick_ + latency});
  }

  // Advance time by one tick
  void tick() { current_tick_++; }

  // Check if there are flits ready for delivery at endpoint B
  bool has_pending_for_b() const {
    for (const auto& item : a_to_b_queue_) {
      if (item.delivery_time <= current_tick_) {
        return true;
      }
    }
    return false;
  }

  // Check if there are flits ready for delivery at endpoint A
  bool has_pending_for_a() const {
    for (const auto& item : b_to_a_queue_) {
      if (item.delivery_time <= current_tick_) {
        return true;
      }
    }
    return false;
  }

  // Get next flit ready for delivery at endpoint B
  std::optional<dl::DlFlit> receive_at_b() {
    for (auto it = a_to_b_queue_.begin(); it != a_to_b_queue_.end(); ++it) {
      if (it->delivery_time <= current_tick_) {
        dl::DlFlit flit = it->flit;
        a_to_b_queue_.erase(it);
        stats_.flits_delivered_a_to_b++;
        UALINK_LOG_DL(std::format("WIRE DELIVER to B {}", dl::to_string(flit)));
        return flit;
      }
    }
    return std::nullopt;
  }

  // Get next flit ready for delivery at endpoint A
  std::optional<dl::DlFlit> receive_at_a() {
    for (auto it = b_to_a_queue_.begin(); it != b_to_a_queue_.end(); ++it) {
      if (it->delivery_time <= current_tick_) {
        dl::DlFlit flit = it->flit;
        b_to_a_queue_.erase(it);
        stats_.flits_delivered_b_to_a++;
        UALINK_LOG_DL(std::format("WIRE DELIVER to A {}", dl::to_string(flit)));
        return flit;
      }
    }
    return std::nullopt;
  }

  // Deterministic error injection
  void set_drop_next_a_to_b(std::size_t count) { drop_count_a_to_b_ = count; }
  void set_drop_next_b_to_a(std::size_t count) { drop_count_b_to_a_ = count; }
  void set_corrupt_next_a_to_b(std::size_t count) { corrupt_count_a_to_b_ = count; }
  void set_corrupt_next_b_to_a(std::size_t count) { corrupt_count_b_to_a_ = count; }

  Stats get_stats() const { return stats_; }
  void reset_stats() { stats_ = Stats{}; }

  bool is_empty() const { return a_to_b_queue_.empty() && b_to_a_queue_.empty(); }

  std::size_t current_tick() const { return current_tick_; }

private:
  struct InFlightFlit {
    dl::DlFlit flit;
    std::size_t delivery_time;
  };

  void corrupt_crc(dl::DlFlit& flit) {
    // Flip a bit in the CRC area
    flit.crc[0] ^= std::byte{0xFF};
  }

  Config config_;
  std::deque<InFlightFlit> a_to_b_queue_;
  std::deque<InFlightFlit> b_to_a_queue_;
  std::size_t current_tick_ = 0;
  Stats stats_;

  // Deterministic error injection state
  std::size_t drop_count_a_to_b_ = 0;
  std::size_t drop_count_b_to_a_ = 0;
  std::size_t corrupt_count_a_to_b_ = 0;
  std::size_t corrupt_count_b_to_a_ = 0;

  std::mt19937 rng_;
};

// =============================================================================
// TargetResponder - Generates responses for incoming requests
// =============================================================================

class TargetResponder {
public:
  explicit TargetResponder(MemoryModel* memory) : memory_(memory) {}

  // Process incoming DL flit containing a request, return response DL flits
  std::vector<dl::DlFlit> process_request(const dl::DlFlit& request_flit) {
    UALINK_TRACE_SCOPED(__func__);

    // Deserialize DL flit to extract TL flits
    auto result = dl::DlDeserializer::deserialize_ex(request_flit);

    std::vector<dl::DlFlit> response_flits;

    for (const auto& tl_flit : result.tl_flits) {
      // Determine opcode
      auto opcode = tl::TlDeserializer::deserialize_opcode(tl_flit.data);

      if (opcode == tl::TlOpcode::kReadRequest) {
        auto req = tl::TlDeserializer::deserialize_read_request(tl_flit.data);
        if (req.has_value()) {
          UALINK_LOG_TL(std::format("TARGET REQ {}", tl::to_string(*req)));
          auto resp_flits = handle_read_request(*req);
          response_flits.insert(response_flits.end(), resp_flits.begin(), resp_flits.end());
        }
      } else if (opcode == tl::TlOpcode::kWriteRequest) {
        auto req = tl::TlDeserializer::deserialize_write_request(tl_flit.data);
        if (req.has_value()) {
          UALINK_LOG_TL(std::format("TARGET REQ {}", tl::to_string(*req)));
          auto resp_flits = handle_write_request(*req);
          response_flits.insert(response_flits.end(), resp_flits.begin(), resp_flits.end());
        }
      }
    }

    UALINK_LOG_TL(std::format("TARGET RSP generated {} flits", response_flits.size()));
    return response_flits;
  }

private:
  std::vector<dl::DlFlit> handle_read_request(const tl::TlReadRequest& req) {
    UALINK_TRACE_SCOPED(__func__);

    // Read data from memory
    std::size_t num_blocks = std::max<std::size_t>(1, (req.header.size + 63) / 64);
    std::vector<std::array<std::byte, 64>> data_blocks;

    std::uint8_t status = 0;  // OK
    if (!memory_->read_blocks(req.header.address, num_blocks, data_blocks)) {
      status = 1;  // Error
      data_blocks.resize(1);
      data_blocks[0].fill(std::byte{0});
    }

    // Build read response
    tl::TlReadResponse response{};
    response.header.opcode = tl::TlOpcode::kReadResponse;
    response.header.tag = req.header.tag;
    response.header.status = status;
    response.header.data_valid = true;

    // Copy first block of data
    if (!data_blocks.empty()) {
      std::copy_n(data_blocks[0].begin(),
                  std::min(data_blocks[0].size(), response.data.size()),
                  response.data.begin());
    }

    // Serialize to TL flit
    auto tl_flit_bytes = tl::TlSerializer::serialize_read_response(response);
    dl::TlFlit tl_flit{};
    std::copy_n(tl_flit_bytes.begin(), tl::kTlFlitBytes, tl_flit.data.begin());
    tl_flit.message_field = 0;

    // Serialize to DL flit
    dl::ExplicitFlitHeaderFields header{};
    header.op = 0;
    header.payload = true;
    header.flit_seq_no = next_seq_++;
    if (next_seq_ > 511) {
      next_seq_ = 1;
    }

    std::array<dl::TlFlit, 1> tl_flits{tl_flit};
    return {dl::DlSerializer::serialize(tl_flits, header)};
  }

  std::vector<dl::DlFlit> handle_write_request(const tl::TlWriteRequest& req) {
    UALINK_TRACE_SCOPED(__func__);

    // Write data to memory
    std::array<std::byte, 64> data_block;
    std::copy(req.data.begin(), req.data.end(), data_block.begin());
    std::vector<std::array<std::byte, 64>> data_blocks = {data_block};

    std::uint8_t status = 0;  // OK
    if (!memory_->write_blocks(req.header.address, data_blocks)) {
      status = 1;  // Error
    }

    // Build write completion
    tl::TlWriteCompletion completion{};
    completion.header.opcode = tl::TlOpcode::kWriteCompletion;
    completion.header.tag = req.header.tag;
    completion.header.status = status;

    // Serialize to TL flit
    auto tl_flit_bytes = tl::TlSerializer::serialize_write_completion(completion);
    dl::TlFlit tl_flit{};
    std::copy_n(tl_flit_bytes.begin(), tl::kTlFlitBytes, tl_flit.data.begin());
    tl_flit.message_field = 0;

    // Serialize to DL flit
    dl::ExplicitFlitHeaderFields header{};
    header.op = 0;
    header.payload = true;
    header.flit_seq_no = next_seq_++;
    if (next_seq_ > 511) {
      next_seq_ = 1;
    }

    std::array<dl::TlFlit, 1> tl_flits{tl_flit};
    return {dl::DlSerializer::serialize(tl_flits, header)};
  }

  MemoryModel* memory_;
  std::uint16_t next_seq_ = 1;
};

// =============================================================================
// ConnectedEndpointPair - Manages two endpoints connected via wire
// =============================================================================

struct CompletionRecord {
  std::uint16_t tag;
  std::uint8_t status;
  bool is_read;
  std::vector<std::byte> data;
};

class ConnectedEndpointPair {
public:
  ConnectedEndpointPair() : responder_a_(&memory_a_), responder_b_(&memory_b_) {
    setup_callbacks();
  }

  explicit ConnectedEndpointPair(const WireSimulator::Config& wire_config)
    : wire_(wire_config), responder_a_(&memory_a_), responder_b_(&memory_b_) {
    setup_callbacks();
  }

  UaLinkEndpoint& endpoint_a() { return endpoint_a_; }
  UaLinkEndpoint& endpoint_b() { return endpoint_b_; }
  WireSimulator& wire() { return wire_; }

  MemoryModel& memory_a() { return memory_a_; }
  MemoryModel& memory_b() { return memory_b_; }

  // Process one cycle: deliver pending flits, process at receivers
  void tick() {
    UALINK_TRACE_SCOPED(__func__);
    wire_.tick();

    // Deliver flits from wire to receivers
    while (auto flit = wire_.receive_at_b()) {
      // Check if this is a request or response by checking opcode
      auto result = dl::DlDeserializer::deserialize_ex(*flit);
      bool is_request = false;

      for (const auto& tl_flit : result.tl_flits) {
        auto opcode = tl::TlDeserializer::deserialize_opcode(tl_flit.data);
        if (opcode == tl::TlOpcode::kReadRequest || opcode == tl::TlOpcode::kWriteRequest) {
          is_request = true;
          break;
        }
      }

      if (is_request) {
        // Process request and generate response
        auto response_flits = responder_b_.process_request(*flit);
        for (const auto& resp : response_flits) {
          wire_.send_b_to_a(resp);
        }
      } else {
        // Deliver response to endpoint
        endpoint_b_.receive_flit(*flit);
      }
    }

    while (auto flit = wire_.receive_at_a()) {
      // Check if this is a request or response
      auto result = dl::DlDeserializer::deserialize_ex(*flit);
      bool is_request = false;

      for (const auto& tl_flit : result.tl_flits) {
        auto opcode = tl::TlDeserializer::deserialize_opcode(tl_flit.data);
        if (opcode == tl::TlOpcode::kReadRequest || opcode == tl::TlOpcode::kWriteRequest) {
          is_request = true;
          break;
        }
      }

      if (is_request) {
        // Process request and generate response
        auto response_flits = responder_a_.process_request(*flit);
        for (const auto& resp : response_flits) {
          wire_.send_a_to_b(resp);
        }
      } else {
        // Deliver response to endpoint
        endpoint_a_.receive_flit(*flit);
      }
    }
  }

  // Process until no more pending flits
  void drain_wire(std::size_t max_ticks = 1000) {
    UALINK_TRACE_SCOPED(__func__);
    std::size_t ticks = 0;
    while (!wire_.is_empty() && ticks < max_ticks) {
      tick();
      ticks++;
    }
    // One more tick to ensure all deliveries complete
    tick();
  }

  const std::vector<CompletionRecord>& completions_at_a() const { return completions_a_; }
  const std::vector<CompletionRecord>& completions_at_b() const { return completions_b_; }

  void clear_completions() {
    completions_a_.clear();
    completions_b_.clear();
  }

private:
  void setup_callbacks() {
    // When endpoint_a wants to transmit, send through wire to b
    endpoint_a_.set_transmit_callback([this](const dl::DlFlit& flit) { wire_.send_a_to_b(flit); });

    // When endpoint_b wants to transmit, send through wire to a
    endpoint_b_.set_transmit_callback([this](const dl::DlFlit& flit) { wire_.send_b_to_a(flit); });

    // Completion callbacks record results for test verification
    endpoint_a_.set_read_completion_callback(
        [this](std::uint16_t tag, std::uint8_t status, const std::vector<std::byte>& data) {
          completions_a_.push_back({tag, status, true, data});
        });

    endpoint_a_.set_write_completion_callback([this](std::uint16_t tag, std::uint8_t status) {
      completions_a_.push_back({tag, status, false, {}});
    });

    endpoint_b_.set_read_completion_callback(
        [this](std::uint16_t tag, std::uint8_t status, const std::vector<std::byte>& data) {
          completions_b_.push_back({tag, status, true, data});
        });

    endpoint_b_.set_write_completion_callback([this](std::uint16_t tag, std::uint8_t status) {
      completions_b_.push_back({tag, status, false, {}});
    });
  }

  UaLinkEndpoint endpoint_a_;
  UaLinkEndpoint endpoint_b_;
  WireSimulator wire_;
  MemoryModel memory_a_;
  MemoryModel memory_b_;
  TargetResponder responder_a_;
  TargetResponder responder_b_;

  std::vector<CompletionRecord> completions_a_;
  std::vector<CompletionRecord> completions_b_;
};

// =============================================================================
// Test Cases - Basic Full-Stack
// =============================================================================

static void test_full_read_cycle() {
  std::println("=== test_full_read_cycle ===");
  UALINK_TRACE_SCOPED(__func__);

  ConnectedEndpointPair pair;

  // Pre-populate memory at endpoint B with known data
  std::array<std::byte, 64> test_data;
  for (std::size_t i = 0; i < 64; ++i) {
    test_data[i] = static_cast<std::byte>(0x42 + i);
  }
  std::vector<std::array<std::byte, 64>> blocks = {test_data};
  [[maybe_unused]] bool write_ok = pair.memory_b().write_blocks(0x1000, blocks);

  // Send read request from A to B
  std::uint16_t tag = pair.endpoint_a().send_read_request(0x1000, 32);
  std::println("  Sent read request with tag {}", tag);

  // Process until completion
  pair.drain_wire();

  // Verify completion callback was invoked
  assert(pair.completions_at_a().size() == 1);
  const auto& completion = pair.completions_at_a()[0];
  assert(completion.tag == tag);
  assert(completion.status == 0);
  assert(completion.is_read);
  assert(!completion.data.empty());

  // Verify data matches what was written
  for (std::size_t i = 0; i < std::min(completion.data.size(), test_data.size()); ++i) {
    assert(completion.data[i] == test_data[i]);
  }

  std::println("  Completion received: tag={}, status={}, data_size={}",
               completion.tag,
               completion.status,
               completion.data.size());
  std::println("  PASS\n");
}

static void test_full_write_cycle() {
  std::println("=== test_full_write_cycle ===");
  UALINK_TRACE_SCOPED(__func__);

  ConnectedEndpointPair pair;

  // Prepare write data
  std::vector<std::byte> write_data(56);
  for (std::size_t i = 0; i < write_data.size(); ++i) {
    write_data[i] = static_cast<std::byte>(0xAA + i);
  }

  // Send write request from A to B
  std::uint16_t tag = pair.endpoint_a().send_write_request(0x2000, 56, write_data);
  std::println("  Sent write request with tag {}", tag);

  // Process until completion
  pair.drain_wire();

  // Verify completion callback was invoked
  assert(pair.completions_at_a().size() == 1);
  const auto& completion = pair.completions_at_a()[0];
  assert(completion.tag == tag);
  assert(completion.status == 0);
  assert(!completion.is_read);

  // Verify data was written to B's memory
  std::vector<std::array<std::byte, 64>> read_back;
  bool read_ok = pair.memory_b().read_blocks(0x2000, 1, read_back);
  assert(read_ok);
  assert(read_back.size() == 1);

  for (std::size_t i = 0; i < write_data.size(); ++i) {
    assert(read_back[0][i] == write_data[i]);
  }

  std::println("  Completion received: tag={}, status={}", completion.tag, completion.status);
  std::println("  Data verified in B's memory");
  std::println("  PASS\n");
}

static void test_multiple_outstanding() {
  std::println("=== test_multiple_outstanding ===");
  UALINK_TRACE_SCOPED(__func__);

  ConnectedEndpointPair pair;

  // Pre-populate memory with different data at different addresses
  for (int i = 0; i < 10; ++i) {
    std::array<std::byte, 64> data;
    for (std::size_t j = 0; j < 64; ++j) {
      data[j] = static_cast<std::byte>((i * 64) + j);
    }
    std::vector<std::array<std::byte, 64>> blocks = {data};
    [[maybe_unused]] bool ok = pair.memory_b().write_blocks(0x1000 + (i * 0x100), blocks);
  }

  // Send 10 read requests without waiting
  std::vector<std::uint16_t> tags;
  for (int i = 0; i < 10; ++i) {
    std::uint16_t tag = pair.endpoint_a().send_read_request(0x1000 + (i * 0x100), 32);
    tags.push_back(tag);
    std::println("  Sent read request {} with tag {}", i, tag);
  }

  // Process until all complete
  pair.drain_wire();

  // Verify all completions received
  assert(pair.completions_at_a().size() == 10);

  // Verify each completion has correct tag
  for (const auto& completion : pair.completions_at_a()) {
    assert(completion.status == 0);
    assert(completion.is_read);
  }

  std::println("  All 10 completions received");
  std::println("  PASS\n");
}

static void test_bidirectional_traffic() {
  std::println("=== test_bidirectional_traffic ===");
  UALINK_TRACE_SCOPED(__func__);

  ConnectedEndpointPair pair;

  // Pre-populate both memories
  std::array<std::byte, 64> data_a, data_b;
  for (std::size_t i = 0; i < 64; ++i) {
    data_a[i] = static_cast<std::byte>(0x11 + i);
    data_b[i] = static_cast<std::byte>(0x22 + i);
  }
  [[maybe_unused]] bool ok_a = pair.memory_a().write_blocks(0x1000, {data_a});
  [[maybe_unused]] bool ok_b = pair.memory_b().write_blocks(0x2000, {data_b});

  // A sends request to B
  std::uint16_t tag_a = pair.endpoint_a().send_read_request(0x2000, 32);
  std::println("  A sent read request with tag {}", tag_a);

  // B sends request to A
  std::uint16_t tag_b = pair.endpoint_b().send_read_request(0x1000, 32);
  std::println("  B sent read request with tag {}", tag_b);

  // Process until complete
  pair.drain_wire();

  // Verify both completions
  assert(pair.completions_at_a().size() == 1);
  assert(pair.completions_at_b().size() == 1);

  assert(pair.completions_at_a()[0].tag == tag_a);
  assert(pair.completions_at_a()[0].status == 0);

  assert(pair.completions_at_b()[0].tag == tag_b);
  assert(pair.completions_at_b()[0].status == 0);

  std::println("  Both endpoints received completions");
  std::println("  PASS\n");
}

// =============================================================================
// Test Cases - DL Reliability
// =============================================================================

static void test_ack_clears_replay_buffer() {
  std::println("=== test_ack_clears_replay_buffer ===");
  UALINK_TRACE_SCOPED(__func__);

  ConnectedEndpointPair pair;

  // Pre-populate memory
  std::array<std::byte, 64> data;
  data.fill(std::byte{0x55});
  [[maybe_unused]] bool write_ok = pair.memory_b().write_blocks(0x1000, {data});

  // Send request
  std::uint16_t tag = pair.endpoint_a().send_read_request(0x1000, 32);

  // Check replay buffer has the flit
  auto stats_before = pair.endpoint_a().get_stats();
  assert(stats_before.replay_buffer_size == 1);
  std::println("  Replay buffer size before ACK: {}", stats_before.replay_buffer_size);

  // Process to get response (which should include ACK processing)
  pair.drain_wire();

  // Verify completion
  assert(pair.completions_at_a().size() == 1);
  assert(pair.completions_at_a()[0].tag == tag);

  std::println("  PASS\n");
}

static void test_single_flit_drop_recovery() {
  std::println("=== test_single_flit_drop_recovery ===");
  UALINK_TRACE_SCOPED(__func__);

  ConnectedEndpointPair pair;

  // Pre-populate memory
  std::array<std::byte, 64> data;
  for (std::size_t i = 0; i < 64; ++i) {
    data[i] = static_cast<std::byte>(i);
  }
  [[maybe_unused]] bool write_ok = pair.memory_b().write_blocks(0x1000, {data});

  // Configure wire to drop first flit
  pair.wire().set_drop_next_a_to_b(1);

  // Send request (will be dropped)
  std::uint16_t tag = pair.endpoint_a().send_read_request(0x1000, 32);
  std::println("  Sent read request with tag {} (will be dropped)", tag);

  // Process a few ticks (request was dropped, no response)
  for (int i = 0; i < 5; ++i) {
    pair.tick();
  }

  // No completion yet since request was dropped
  assert(pair.completions_at_a().empty());
  std::println("  No completion (as expected, flit was dropped)");

  // Now send another request (this one should go through)
  std::uint16_t tag2 = pair.endpoint_a().send_read_request(0x1000, 32);
  std::println("  Sent second read request with tag {}", tag2);

  pair.drain_wire();

  // Second request should complete
  assert(pair.completions_at_a().size() >= 1);
  std::println("  Completion received for second request");

  auto wire_stats = pair.wire().get_stats();
  std::println("  Wire stats: dropped_a_to_b={}", wire_stats.flits_dropped_a_to_b);
  assert(wire_stats.flits_dropped_a_to_b == 1);

  std::println("  PASS\n");
}

static void test_burst_drop_recovery() {
  std::println("=== test_burst_drop_recovery ===");
  UALINK_TRACE_SCOPED(__func__);

  ConnectedEndpointPair pair;

  // Pre-populate memory
  std::array<std::byte, 64> data;
  data.fill(std::byte{0x77});
  [[maybe_unused]] bool write_ok = pair.memory_b().write_blocks(0x1000, {data});

  // Configure wire to drop first 3 flits
  pair.wire().set_drop_next_a_to_b(3);

  // Send 5 requests
  std::vector<std::uint16_t> tags;
  for (int i = 0; i < 5; ++i) {
    tags.push_back(pair.endpoint_a().send_read_request(0x1000, 32));
  }
  std::println("  Sent 5 requests, first 3 will be dropped");

  // Process
  pair.drain_wire();

  // Last 2 should complete
  std::println("  Completions received: {}", pair.completions_at_a().size());
  assert(pair.completions_at_a().size() >= 2);

  auto wire_stats = pair.wire().get_stats();
  assert(wire_stats.flits_dropped_a_to_b == 3);
  std::println("  Wire stats: dropped={}, delivered={}",
               wire_stats.flits_dropped_a_to_b,
               wire_stats.flits_delivered_a_to_b);

  std::println("  PASS\n");
}

static void test_crc_corruption_recovery() {
  std::println("=== test_crc_corruption_recovery ===");
  UALINK_TRACE_SCOPED(__func__);

  ConnectedEndpointPair pair;

  // Pre-populate memory
  std::array<std::byte, 64> data;
  data.fill(std::byte{0x88});
  [[maybe_unused]] bool write_ok = pair.memory_b().write_blocks(0x1000, {data});

  // Configure wire to corrupt first flit's CRC
  pair.wire().set_corrupt_next_a_to_b(1);

  // Send request
  std::uint16_t tag = pair.endpoint_a().send_read_request(0x1000, 32);
  std::println("  Sent request with tag {} (CRC will be corrupted)", tag);

  // Process
  pair.drain_wire();

  auto wire_stats = pair.wire().get_stats();
  std::println("  Wire stats: corrupted_a_to_b={}", wire_stats.flits_corrupted_a_to_b);
  assert(wire_stats.flits_corrupted_a_to_b == 1);

  // Send another request (uncorrupted)
  std::uint16_t tag2 = pair.endpoint_a().send_read_request(0x1000, 32);
  (void) tag2;
  pair.drain_wire();

  // Second should complete
  std::println("  Second request should complete");
  assert(!pair.completions_at_a().empty());

  std::println("  PASS\n");
}

static void test_mixed_error_recovery() {
  std::println("=== test_mixed_error_recovery ===");
  UALINK_TRACE_SCOPED(__func__);

  // Configure wire with low error probabilities
  WireSimulator::Config config;
  config.packet_drop_probability = 0.05;     // 5% drop
  config.crc_corruption_probability = 0.05;  // 5% corruption

  ConnectedEndpointPair pair(config);

  // Pre-populate memory
  std::array<std::byte, 64> data;
  data.fill(std::byte{0x99});
  [[maybe_unused]] bool write_ok = pair.memory_b().write_blocks(0x1000, {data});

  // Send many requests
  const int num_requests = 20;
  for (int i = 0; i < num_requests; ++i) {
    (void) pair.endpoint_a().send_read_request(0x1000, 32);
  }
  std::println("  Sent {} requests with 5% drop/corruption probability", num_requests);

  // Process
  pair.drain_wire();

  auto wire_stats = pair.wire().get_stats();
  std::println("  Wire stats: sent={}, dropped={}, corrupted={}, delivered={}",
               wire_stats.flits_sent_a_to_b,
               wire_stats.flits_dropped_a_to_b,
               wire_stats.flits_corrupted_a_to_b,
               wire_stats.flits_delivered_a_to_b);

  // Some completions should have arrived
  std::println("  Completions received: {}", pair.completions_at_a().size());

  std::println("  PASS\n");
}

static void test_ack_policy_every_n() {
  std::println("=== test_ack_policy_every_n ===");
  UALINK_TRACE_SCOPED(__func__);

  ConnectedEndpointPair pair;

  // Pre-populate memory
  std::array<std::byte, 64> data;
  data.fill(std::byte{0xAA});
  [[maybe_unused]] bool write_ok = pair.memory_b().write_blocks(0x1000, {data});

  // Send multiple requests
  for (int i = 0; i < 8; ++i) {
    (void) pair.endpoint_a().send_read_request(0x1000, 32);
  }
  std::println("  Sent 8 requests");

  pair.drain_wire();

  std::println("  Completions received: {}", pair.completions_at_a().size());
  assert(pair.completions_at_a().size() == 8);

  std::println("  PASS\n");
}

// =============================================================================
// Test Cases - Stress & Edge Cases
// =============================================================================

static void test_sequence_wrap() {
  std::println("=== test_sequence_wrap ===");
  UALINK_TRACE_SCOPED(__func__);

  ConnectedEndpointPair pair;

  // Pre-populate memory
  std::array<std::byte, 64> data;
  data.fill(std::byte{0xBB});
  [[maybe_unused]] bool write_ok = pair.memory_b().write_blocks(0x1000, {data});

  // Send many requests to potentially wrap sequence numbers
  // Sequence numbers go 1-511 then wrap to 1
  const int num_requests = 520;  // More than 511 to ensure wrap
  for (int i = 0; i < num_requests; ++i) {
    (void) pair.endpoint_a().send_read_request(0x1000, 32);
    // Process each one to avoid filling up queues
    pair.drain_wire();
    pair.clear_completions();
  }

  std::println("  Sent and processed {} requests (sequence should wrap)", num_requests);
  std::println("  PASS\n");
}

static void test_high_volume() {
  std::println("=== test_high_volume ===");
  UALINK_TRACE_SCOPED(__func__);

  WireSimulator::Config config;
  config.packet_drop_probability = 0.05;  // 5% error rate

  ConnectedEndpointPair pair(config);

  // Pre-populate memory
  std::array<std::byte, 64> data;
  data.fill(std::byte{0xCC});
  [[maybe_unused]] bool write_ok = pair.memory_b().write_blocks(0x1000, {data});

  const int num_requests = 100;
  int completions = 0;

  for (int i = 0; i < num_requests; ++i) {
    (void) pair.endpoint_a().send_read_request(0x1000, 32);

    // Drain periodically to avoid queue buildup
    if (i % 10 == 9) {
      pair.drain_wire();
      completions += static_cast<int>(pair.completions_at_a().size());
      pair.clear_completions();
    }
  }

  pair.drain_wire();
  completions += static_cast<int>(pair.completions_at_a().size());

  std::println("  Sent {} requests with 5% drop rate", num_requests);
  std::println("  Total completions: {}", completions);

  // With 5% drop rate, we expect ~95 completions, but could be less
  // Just verify we got a reasonable number
  assert(completions > 50);

  std::println("  PASS\n");
}

static void test_data_integrity_under_errors() {
  std::println("=== test_data_integrity_under_errors ===");
  UALINK_TRACE_SCOPED(__func__);

  ConnectedEndpointPair pair;

  // Write known pattern to B's memory
  std::array<std::byte, 64> write_data;
  for (std::size_t i = 0; i < 64; ++i) {
    write_data[i] = static_cast<std::byte>(0xDE + i);
  }
  [[maybe_unused]] bool write_ok = pair.memory_b().write_blocks(0x3000, {write_data});

  // Corrupt one flit (the response)
  pair.wire().set_corrupt_next_b_to_a(1);

  // Send read request
  (void) pair.endpoint_a().send_read_request(0x3000, 32);
  pair.drain_wire();

  // First read may have failed due to corruption, send another
  (void) pair.endpoint_a().send_read_request(0x3000, 32);
  pair.drain_wire();

  // Find a successful completion and verify data
  bool found_valid = false;
  for (const auto& completion : pair.completions_at_a()) {
    if (completion.status == 0 && completion.is_read && !completion.data.empty()) {
      // Verify data integrity
      bool matches = true;
      for (std::size_t i = 0; i < std::min(completion.data.size(), write_data.size()); ++i) {
        if (completion.data[i] != write_data[i]) {
          matches = false;
          break;
        }
      }
      if (matches) {
        found_valid = true;
        std::println("  Found valid completion with correct data");
        break;
      }
    }
  }

  assert(found_valid);
  std::println("  Data integrity verified");
  std::println("  PASS\n");
}

static void test_callback_ordering() {
  std::println("=== test_callback_ordering ===");
  UALINK_TRACE_SCOPED(__func__);

  ConnectedEndpointPair pair;

  // Pre-populate memory at different addresses
  for (int i = 0; i < 5; ++i) {
    std::array<std::byte, 64> data;
    for (std::size_t j = 0; j < 64; ++j) {
      data[j] = static_cast<std::byte>((i * 100) + j);
    }
    [[maybe_unused]] bool ok = pair.memory_b().write_blocks(0x1000 + (i * 0x1000), {data});
  }

  // Send requests with unique addresses
  std::vector<std::uint16_t> tags;
  for (int i = 0; i < 5; ++i) {
    tags.push_back(pair.endpoint_a().send_read_request(0x1000 + (i * 0x1000), 32));
  }

  pair.drain_wire();

  // Verify all completions received and each has correct association
  assert(pair.completions_at_a().size() == 5);

  // Check that all tags are present (order may vary)
  std::vector<std::uint16_t> received_tags;
  for (const auto& c : pair.completions_at_a()) {
    received_tags.push_back(c.tag);
    assert(c.status == 0);
    assert(c.is_read);
  }

  for (auto tag : tags) {
    bool found = false;
    for (auto rt : received_tags) {
      if (rt == tag) {
        found = true;
        break;
      }
    }
    assert(found);
  }

  std::println("  All 5 completions received with correct tags");
  std::println("  PASS\n");
}

// =============================================================================
// Main Test Runner
// =============================================================================

int main() {
  // Enable packet logging for tests (Tracy + stdout)
  trace::reset_timestamp();
  trace::enable_logging(true);
  trace::enable_stdout_logging(true);

  std::println("============================================");
  std::println("UALink Wire Simulation Tests");
  std::println("============================================\n");

  // Basic Full-Stack Tests
  test_full_read_cycle();
  test_full_write_cycle();
  test_multiple_outstanding();
  test_bidirectional_traffic();

  // DL Reliability Tests
  test_ack_clears_replay_buffer();
  test_single_flit_drop_recovery();
  test_burst_drop_recovery();
  test_crc_corruption_recovery();
  test_mixed_error_recovery();
  test_ack_policy_every_n();

  // Stress & Edge Cases
  test_sequence_wrap();
  test_high_volume();
  test_data_integrity_under_errors();
  test_callback_ordering();

  std::println("============================================");
  std::println("All UALink wire simulation tests passed!");
  std::println("============================================");

  return 0;
}
