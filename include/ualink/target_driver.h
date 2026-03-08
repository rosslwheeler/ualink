#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <unordered_map>
#include <vector>

#include "ualink/driver_types.h"
#include "ualink/memory_model.h"
#include "ualink/ualink_endpoint.h"

namespace ualink {

// Forward declarations
class UaLinkEndpoint;
class MemoryModel;

// =============================================================================
// UaLinkTargetDriver - Driver for receiving requests and sending responses
// =============================================================================

class UaLinkTargetDriver {
public:
  // Configuration
  struct Config {
    DeviceHandle device{};
    MemoryModel* memory{nullptr};  // Backing memory (required)
    bool auto_respond{true};       // Automatically generate responses
  };

  // Statistics
  struct Stats {
    std::size_t requests_received{0};
    std::size_t reads_served{0};
    std::size_t writes_served{0};
    std::size_t bytes_read{0};
    std::size_t bytes_written{0};
    std::size_t errors{0};
    std::size_t custom_handled{0};  // Handled by custom callback
  };

  // Memory region descriptor
  struct MemoryRegion {
    std::uint64_t base_addr{0};
    std::size_t size{0};
    bool read_only{false};
  };

  explicit UaLinkTargetDriver(const Config& config);
  ~UaLinkTargetDriver();

  // Non-copyable, movable
  UaLinkTargetDriver(const UaLinkTargetDriver&) = delete;
  UaLinkTargetDriver& operator=(const UaLinkTargetDriver&) = delete;
  UaLinkTargetDriver(UaLinkTargetDriver&&) noexcept;
  UaLinkTargetDriver& operator=(UaLinkTargetDriver&&) noexcept;

  // === Connection Management ===

  // Connect to an endpoint
  void connect(UaLinkEndpoint* endpoint);

  // Disconnect from endpoint
  void disconnect();

  // Check connection status
  [[nodiscard]] bool is_connected() const noexcept;

  // === Memory Region Management ===

  // Register a memory region as accessible
  void register_region(std::uint64_t base_addr, std::size_t size, bool read_only = false);

  // Unregister a memory region
  void unregister_region(std::uint64_t base_addr);

  // Check if address is within a registered region
  [[nodiscard]] bool is_address_valid(std::uint64_t addr, std::size_t length) const noexcept;

  // Get all registered regions
  [[nodiscard]] std::vector<MemoryRegion> get_regions() const;

  // === Custom Request Handling ===

  // Request callback type
  // Return true if request was handled (response builder populated)
  // Return false to use default memory-based handling
  using RequestCallback = std::function<bool(const IncomingRequest&, ResponseBuilder&)>;

  // Set custom request handler
  void set_request_callback(RequestCallback callback);

  // Clear custom request handler (use default memory handling)
  void clear_request_callback();

  // === Manual Request Processing ===

  // Process an incoming request manually (when auto_respond=false)
  // Returns the response flits to transmit
  [[nodiscard]] std::vector<dl::DlFlit> process_request(const IncomingRequest& request);

  // === Statistics ===

  [[nodiscard]] Stats get_stats() const noexcept;
  void reset_stats() noexcept;

  // === Configuration Access ===

  [[nodiscard]] const Config& config() const noexcept { return config_; }
  [[nodiscard]] const DeviceHandle& device() const noexcept { return config_.device; }
  [[nodiscard]] MemoryModel* memory() const noexcept { return config_.memory; }

  // === Testing Support ===

  // Process a simulation tick
  void process_tick();

  // Set callback for when DL flits are transmitted (responses)
  using FlitTransmitCallback = std::function<void(const dl::DlFlit&)>;
  void set_flit_transmit_callback(FlitTransmitCallback callback);

  // Receive a DL flit from the wire (for manual wire connection)
  void receive_flit(const dl::DlFlit& flit);

private:
  Config config_;
  UaLinkEndpoint* endpoint_{nullptr};
  Stats stats_;

  // Registered memory regions
  std::vector<MemoryRegion> regions_;

  // Custom request handler
  RequestCallback request_callback_;

  // External flit transmit callback
  FlitTransmitCallback flit_transmit_callback_;

  // Internal request handling
  void handle_incoming_request(const IncomingRequest& request);
  [[nodiscard]] std::vector<dl::DlFlit> generate_read_response(const IncomingRequest& request,
                                                               std::span<const std::byte> data,
                                                               std::uint8_t status);
  [[nodiscard]] std::vector<dl::DlFlit> generate_write_response(const IncomingRequest& request,
                                                                std::uint8_t status);

  // Memory access helpers
  [[nodiscard]] bool read_from_memory(std::uint64_t addr, std::span<std::byte> buffer) const;
  [[nodiscard]] bool write_to_memory(std::uint64_t addr, std::span<const std::byte> data);

  // Region lookup
  [[nodiscard]] const MemoryRegion* find_region(std::uint64_t addr,
                                                std::size_t length) const noexcept;
};

}  // namespace ualink
