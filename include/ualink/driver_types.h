#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <utility>

namespace ualink {

// =============================================================================
// Device Handle - Connection to remote endpoint
// =============================================================================

struct DeviceHandle {
  std::uint16_t local_acc_id{0};   // Our accelerator ID (10 bits)
  std::uint16_t remote_acc_id{0};  // Remote accelerator ID (10 bits)
  std::uint8_t default_vc{0};      // Default virtual channel (2 bits, 0-3)
};

// =============================================================================
// Request Descriptor - Describes a single I/O request
// =============================================================================

struct RequestDescriptor {
  enum class Type : std::uint8_t {
    Read,
    Write,
  };

  Type type{Type::Read};
  std::uint64_t remote_addr{0};   // Target memory address
  std::span<std::byte> buffer{};  // Local buffer for read data or write source
  std::size_t length{0};          // Transfer length in bytes
  std::uint8_t vc{0};             // Virtual channel (0-3)
  void* user_context{nullptr};    // Opaque context for completion matching
};

// =============================================================================
// Completion Descriptor - Result of a completed request
// =============================================================================

struct CompletionDescriptor {
  std::uint16_t tag{0};              // Transaction tag
  std::uint8_t status{0};            // Status code (0 = success)
  std::size_t bytes_transferred{0};  // Actual bytes transferred
  void* user_context{nullptr};       // From original request
  std::chrono::steady_clock::time_point completion_time{};
};

// =============================================================================
// Driver Errors
// =============================================================================

enum class DriverError : std::uint8_t {
  Success,         // No error
  NotConnected,    // Driver not connected to endpoint
  QueueFull,       // Request queue is full
  Timeout,         // Operation timed out
  InvalidAddress,  // Invalid remote address
  InvalidLength,   // Invalid transfer length
  InvalidBuffer,   // Invalid buffer (null or misaligned)
  RemoteError,     // Remote endpoint returned error status
  LinkDown,        // Link is down
  CrcError,        // CRC validation failed
  TagExhausted,    // No transaction tags available
  Cancelled,       // Request was cancelled
};

[[nodiscard]] constexpr std::string_view to_string(DriverError err) noexcept {
  switch (err) {
    case DriverError::Success:
      return "Success";
    case DriverError::NotConnected:
      return "Driver not connected to endpoint";
    case DriverError::QueueFull:
      return "Request queue is full";
    case DriverError::Timeout:
      return "Operation timed out";
    case DriverError::InvalidAddress:
      return "Invalid remote address";
    case DriverError::InvalidLength:
      return "Invalid transfer length";
    case DriverError::InvalidBuffer:
      return "Invalid buffer";
    case DriverError::RemoteError:
      return "Remote endpoint returned error";
    case DriverError::LinkDown:
      return "Link is down";
    case DriverError::CrcError:
      return "CRC validation failed";
    case DriverError::TagExhausted:
      return "No transaction tags available";
    case DriverError::Cancelled:
      return "Request was cancelled";
  }
  std::unreachable();
}

// =============================================================================
// Driver Result - Result of synchronous operations
// =============================================================================

struct DriverResult {
  DriverError error{DriverError::NotConnected};
  std::size_t bytes_transferred{0};
  std::uint8_t remote_status{0};

  [[nodiscard]] constexpr bool success() const noexcept { return error == DriverError::Success; }

  [[nodiscard]] constexpr explicit operator bool() const noexcept { return success(); }
};

// =============================================================================
// Incoming Request - For target driver request handling
// =============================================================================

struct IncomingRequest {
  std::uint16_t tag{0};
  std::uint8_t cmd{0};                // Command type (read=0x01, write=0x02)
  std::uint64_t addr{0};              // Request address
  std::size_t length{0};              // Transfer length
  std::uint16_t src_acc_id{0};        // Source accelerator ID
  std::uint16_t dst_acc_id{0};        // Destination accelerator ID
  std::uint8_t vc{0};                 // Virtual channel
  std::span<const std::byte> data{};  // Write data (empty for reads)
};

// =============================================================================
// Response Builder - For target driver response generation
// =============================================================================

class ResponseBuilder {
public:
  void set_status(std::uint8_t status) noexcept { status_ = status; }
  void set_data(std::span<const std::byte> data) noexcept { data_ = data; }

  [[nodiscard]] std::uint8_t status() const noexcept { return status_; }
  [[nodiscard]] std::span<const std::byte> data() const noexcept { return data_; }

private:
  std::uint8_t status_{0};
  std::span<const std::byte> data_{};
};

// =============================================================================
// Constants
// =============================================================================

namespace driver {

// Maximum outstanding requests per driver
inline constexpr std::size_t kDefaultMaxOutstandingRequests = 64;

// Default timeout for synchronous operations
inline constexpr std::chrono::milliseconds kDefaultTimeout{1000};

// UALink beat size (64 bytes)
inline constexpr std::size_t kBeatSize = 64;

// Maximum transfer size (4 beats = 256 bytes per single request)
inline constexpr std::size_t kMaxTransferSize = 4 * kBeatSize;

}  // namespace driver

}  // namespace ualink
