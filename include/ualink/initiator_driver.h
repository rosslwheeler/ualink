#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <span>
#include <unordered_map>
#include <vector>

#include "ualink/driver_types.h"
#include "ualink/ualink_endpoint.h"

namespace ualink {

// Forward declarations
class UaLinkEndpoint;

// =============================================================================
// UaLinkInitiatorDriver - Driver for sending requests and receiving responses
// =============================================================================

class UaLinkInitiatorDriver {
public:
  // Configuration
  struct Config {
    DeviceHandle device;
    std::size_t max_outstanding_requests;
    std::chrono::milliseconds default_timeout;

    Config()
      : device{}, max_outstanding_requests{64}, default_timeout{std::chrono::milliseconds{1000}} {}
  };

  // Statistics
  struct Stats {
    std::size_t requests_submitted{0};
    std::size_t requests_completed{0};
    std::size_t requests_timed_out{0};
    std::size_t bytes_read{0};
    std::size_t bytes_written{0};
    std::size_t errors{0};
  };

  UaLinkInitiatorDriver();
  explicit UaLinkInitiatorDriver(const Config& config);
  ~UaLinkInitiatorDriver();

  // Non-copyable, movable
  UaLinkInitiatorDriver(const UaLinkInitiatorDriver&) = delete;
  UaLinkInitiatorDriver& operator=(const UaLinkInitiatorDriver&) = delete;
  UaLinkInitiatorDriver(UaLinkInitiatorDriver&&) noexcept;
  UaLinkInitiatorDriver& operator=(UaLinkInitiatorDriver&&) noexcept;

  // === Connection Management ===

  // Connect to an endpoint (takes ownership of flit transmission)
  void connect(UaLinkEndpoint* endpoint);

  // Disconnect from endpoint
  void disconnect();

  // Check connection status
  [[nodiscard]] bool is_connected() const noexcept;

  // === Synchronous API (blocking) ===

  // Synchronous read - blocks until completion or timeout
  [[nodiscard]] DriverResult read_sync(
      std::uint64_t remote_addr,
      std::span<std::byte> buffer,
      std::chrono::milliseconds timeout = std::chrono::milliseconds{0});

  // Synchronous write - blocks until completion or timeout
  [[nodiscard]] DriverResult write_sync(
      std::uint64_t remote_addr,
      std::span<const std::byte> data,
      std::chrono::milliseconds timeout = std::chrono::milliseconds{0});

  // === Asynchronous API (non-blocking) ===

  // Submit a read request
  // Returns: transaction tag on success, error on failure
  [[nodiscard]] std::expected<std::uint16_t, DriverError> submit_read(
      const RequestDescriptor& request);

  // Submit a write request
  // Returns: transaction tag on success, error on failure
  [[nodiscard]] std::expected<std::uint16_t, DriverError> submit_write(
      const RequestDescriptor& request);

  // Poll for completions (non-blocking)
  // Returns: number of completions written to output span
  std::size_t poll_completions(std::span<CompletionDescriptor> completions);

  // Wait for specific tag to complete (blocking)
  [[nodiscard]] std::expected<CompletionDescriptor, DriverError> wait_for_completion(
      std::uint16_t tag, std::chrono::milliseconds timeout);

  // === Batch Operations ===

  // Submit multiple requests in batch
  // Returns: number of requests successfully submitted
  std::size_t submit_batch(std::span<const RequestDescriptor> requests,
                           std::span<std::uint16_t> tags_out);

  // === Query ===

  // Get number of outstanding (pending) requests
  [[nodiscard]] std::size_t outstanding_requests() const noexcept;

  // Check if a specific tag is pending
  [[nodiscard]] bool is_pending(std::uint16_t tag) const noexcept;

  // === Statistics ===

  [[nodiscard]] Stats get_stats() const noexcept;
  void reset_stats() noexcept;

  // === Configuration Access ===

  [[nodiscard]] const Config& config() const noexcept { return config_; }
  [[nodiscard]] const DeviceHandle& device() const noexcept { return config_.device; }

  // === Testing Support ===

  // Process a simulation tick (advances internal state)
  // Call this in simulation loop to check for timeouts
  void process_tick();

  // Set callback for when DL flits are transmitted
  using FlitTransmitCallback = std::function<void(const dl::DlFlit&)>;
  void set_flit_transmit_callback(FlitTransmitCallback callback);

private:
  // Internal request tracking
  struct PendingRequest {
    RequestDescriptor descriptor;
    std::uint16_t tag{0};
    std::chrono::steady_clock::time_point submit_time{};
    std::chrono::milliseconds timeout{0};
  };

  Config config_;
  UaLinkEndpoint* endpoint_{nullptr};
  Stats stats_;

  // Pending requests indexed by tag
  std::unordered_map<std::uint16_t, PendingRequest> pending_requests_;

  // Completed requests waiting to be polled
  std::vector<CompletionDescriptor> completed_queue_;

  // External flit transmit callback (for wire connection)
  FlitTransmitCallback flit_transmit_callback_;

  // Internal callbacks
  void on_read_completion(std::uint16_t tag,
                          std::uint8_t status,
                          const std::vector<std::byte>& data);
  void on_write_completion(std::uint16_t tag, std::uint8_t status);
  void on_flit_transmit(const dl::DlFlit& flit);

  // Validation helpers
  [[nodiscard]] DriverError validate_request(const RequestDescriptor& request) const noexcept;
  [[nodiscard]] std::chrono::milliseconds effective_timeout(
      std::chrono::milliseconds timeout) const noexcept;
};

}  // namespace ualink
