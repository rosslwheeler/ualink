#include "ualink/initiator_driver.h"

#include <algorithm>
#include <cassert>
#include <chrono>
#include <print>

#include "ualink/trace.h"

namespace ualink {

// =============================================================================
// Construction / Destruction
// =============================================================================

UaLinkInitiatorDriver::UaLinkInitiatorDriver() : config_{} {
  UALINK_TRACE_SCOPED(__func__);
}

UaLinkInitiatorDriver::UaLinkInitiatorDriver(const Config& config) : config_(config) {
  UALINK_TRACE_SCOPED(__func__);
}

UaLinkInitiatorDriver::~UaLinkInitiatorDriver() {
  UALINK_TRACE_SCOPED(__func__);
  disconnect();
}

UaLinkInitiatorDriver::UaLinkInitiatorDriver(UaLinkInitiatorDriver&&) noexcept = default;
UaLinkInitiatorDriver& UaLinkInitiatorDriver::operator=(UaLinkInitiatorDriver&&) noexcept = default;

// =============================================================================
// Connection Management
// =============================================================================

void UaLinkInitiatorDriver::connect(UaLinkEndpoint* endpoint) {
  UALINK_TRACE_SCOPED(__func__);

  if (endpoint_ != nullptr) {
    disconnect();
  }

  endpoint_ = endpoint;

  if (endpoint_ != nullptr) {
    // Set up callbacks
    endpoint_->set_read_completion_callback(
        [this](std::uint16_t tag, std::uint8_t status, const std::vector<std::byte>& data) {
          on_read_completion(tag, status, data);
        });

    endpoint_->set_write_completion_callback(
        [this](std::uint16_t tag, std::uint8_t status) { on_write_completion(tag, status); });

    endpoint_->set_transmit_callback([this](const dl::DlFlit& flit) { on_flit_transmit(flit); });
  }
}

void UaLinkInitiatorDriver::disconnect() {
  UALINK_TRACE_SCOPED(__func__);

  if (endpoint_ != nullptr) {
    // Clear callbacks
    endpoint_->set_read_completion_callback(nullptr);
    endpoint_->set_write_completion_callback(nullptr);
    endpoint_->set_transmit_callback(nullptr);
    endpoint_ = nullptr;
  }

  // Cancel pending requests
  for (auto& [tag, pending] : pending_requests_) {
    CompletionDescriptor completion{};
    completion.tag = tag;
    completion.status = 0xFF;  // Cancelled
    completion.bytes_transferred = 0;
    completion.user_context = pending.descriptor.user_context;
    completion.completion_time = std::chrono::steady_clock::now();
    completed_queue_.push_back(completion);
    stats_.errors++;
  }
  pending_requests_.clear();
}

bool UaLinkInitiatorDriver::is_connected() const noexcept {
  return endpoint_ != nullptr;
}

// =============================================================================
// Synchronous API
// =============================================================================

DriverResult UaLinkInitiatorDriver::read_sync(std::uint64_t remote_addr,
                                              std::span<std::byte> buffer,
                                              std::chrono::milliseconds timeout) {
  UALINK_TRACE_SCOPED(__func__);

  DriverResult result{};

  if (!is_connected()) {
    result.error = DriverError::NotConnected;
    return result;
  }

  // Create request descriptor
  RequestDescriptor request{};
  request.type = RequestDescriptor::Type::Read;
  request.remote_addr = remote_addr;
  request.buffer = buffer;
  request.length = buffer.size();
  request.vc = config_.device.default_vc;

  // Submit the request
  auto submit_result = submit_read(request);
  if (!submit_result.has_value()) {
    result.error = submit_result.error();
    return result;
  }

  std::uint16_t tag = submit_result.value();

  // Wait for completion
  auto completion_result = wait_for_completion(tag, effective_timeout(timeout));
  if (!completion_result.has_value()) {
    result.error = completion_result.error();
    stats_.requests_timed_out++;
    return result;
  }

  const auto& completion = completion_result.value();
  result.error = (completion.status == 0) ? DriverError::Success : DriverError::RemoteError;
  result.bytes_transferred = completion.bytes_transferred;
  result.remote_status = completion.status;

  return result;
}

DriverResult UaLinkInitiatorDriver::write_sync(std::uint64_t remote_addr,
                                               std::span<const std::byte> data,
                                               std::chrono::milliseconds timeout) {
  UALINK_TRACE_SCOPED(__func__);

  DriverResult result{};

  if (!is_connected()) {
    result.error = DriverError::NotConnected;
    return result;
  }

  // Create request descriptor (need mutable buffer for descriptor, but we only read from it)
  RequestDescriptor request{};
  request.type = RequestDescriptor::Type::Write;
  request.remote_addr = remote_addr;
  request.buffer = std::span<std::byte>(const_cast<std::byte*>(data.data()), data.size());
  request.length = data.size();
  request.vc = config_.device.default_vc;

  // Submit the request
  auto submit_result = submit_write(request);
  if (!submit_result.has_value()) {
    result.error = submit_result.error();
    return result;
  }

  std::uint16_t tag = submit_result.value();

  // Wait for completion
  auto completion_result = wait_for_completion(tag, effective_timeout(timeout));
  if (!completion_result.has_value()) {
    result.error = completion_result.error();
    stats_.requests_timed_out++;
    return result;
  }

  const auto& completion = completion_result.value();
  result.error = (completion.status == 0) ? DriverError::Success : DriverError::RemoteError;
  result.bytes_transferred = completion.bytes_transferred;
  result.remote_status = completion.status;

  return result;
}

// =============================================================================
// Asynchronous API
// =============================================================================

std::expected<std::uint16_t, DriverError> UaLinkInitiatorDriver::submit_read(
    const RequestDescriptor& request) {
  UALINK_TRACE_SCOPED(__func__);

  if (!is_connected()) {
    return std::unexpected(DriverError::NotConnected);
  }

  // Validate request
  DriverError validation_error = validate_request(request);
  if (validation_error != DriverError::Success) {
    return std::unexpected(validation_error);
  }

  // Check queue capacity
  if (pending_requests_.size() >= config_.max_outstanding_requests) {
    return std::unexpected(DriverError::QueueFull);
  }

  // Send to endpoint
  std::uint16_t tag = endpoint_->send_read_request(
      request.remote_addr, static_cast<std::uint8_t>(request.length / driver::kBeatSize));

  // Track pending request
  PendingRequest pending{};
  pending.descriptor = request;
  pending.tag = tag;
  pending.submit_time = std::chrono::steady_clock::now();
  pending.timeout = config_.default_timeout;
  pending_requests_[tag] = pending;

  stats_.requests_submitted++;

  return tag;
}

std::expected<std::uint16_t, DriverError> UaLinkInitiatorDriver::submit_write(
    const RequestDescriptor& request) {
  UALINK_TRACE_SCOPED(__func__);

  if (!is_connected()) {
    return std::unexpected(DriverError::NotConnected);
  }

  // Validate request
  DriverError validation_error = validate_request(request);
  if (validation_error != DriverError::Success) {
    return std::unexpected(validation_error);
  }

  // Check queue capacity
  if (pending_requests_.size() >= config_.max_outstanding_requests) {
    return std::unexpected(DriverError::QueueFull);
  }

  // Convert buffer to vector for endpoint API
  std::vector<std::byte> data_vec(request.buffer.begin(), request.buffer.begin() + request.length);

  // Send to endpoint
  std::uint16_t tag = endpoint_->send_write_request(
      request.remote_addr, static_cast<std::uint8_t>(request.length / driver::kBeatSize), data_vec);

  // Track pending request
  PendingRequest pending{};
  pending.descriptor = request;
  pending.tag = tag;
  pending.submit_time = std::chrono::steady_clock::now();
  pending.timeout = config_.default_timeout;
  pending_requests_[tag] = pending;

  stats_.requests_submitted++;

  return tag;
}

std::size_t UaLinkInitiatorDriver::poll_completions(std::span<CompletionDescriptor> completions) {
  UALINK_TRACE_SCOPED(__func__);

  std::size_t count = std::min(completions.size(), completed_queue_.size());

  for (std::size_t idx = 0; idx < count; ++idx) {
    completions[idx] = completed_queue_[idx];
  }

  // Remove polled completions
  completed_queue_.erase(completed_queue_.begin(), completed_queue_.begin() + count);

  return count;
}

std::expected<CompletionDescriptor, DriverError> UaLinkInitiatorDriver::wait_for_completion(
    std::uint16_t tag, std::chrono::milliseconds timeout) {
  UALINK_TRACE_SCOPED(__func__);

  auto start_time = std::chrono::steady_clock::now();
  auto effective = effective_timeout(timeout);

  while (true) {
    // Check if already completed
    auto it = std::find_if(completed_queue_.begin(),
                           completed_queue_.end(),
                           [tag](const CompletionDescriptor& c) { return c.tag == tag; });

    if (it != completed_queue_.end()) {
      CompletionDescriptor result = *it;
      completed_queue_.erase(it);
      return result;
    }

    // Check timeout
    auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - start_time);

    if (elapsed >= effective) {
      // Remove from pending if still there
      pending_requests_.erase(tag);
      return std::unexpected(DriverError::Timeout);
    }

    // In simulation, we need external tick advancement
    // This is a busy-wait for real usage, but works for simulation
  }
}

// =============================================================================
// Batch Operations
// =============================================================================

std::size_t UaLinkInitiatorDriver::submit_batch(std::span<const RequestDescriptor> requests,
                                                std::span<std::uint16_t> tags_out) {
  UALINK_TRACE_SCOPED(__func__);

  std::size_t submitted = 0;
  std::size_t max_count = std::min(requests.size(), tags_out.size());

  for (std::size_t idx = 0; idx < max_count; ++idx) {
    const auto& request = requests[idx];

    std::expected<std::uint16_t, DriverError> result;
    if (request.type == RequestDescriptor::Type::Read) {
      result = submit_read(request);
    } else {
      result = submit_write(request);
    }

    if (result.has_value()) {
      tags_out[idx] = result.value();
      submitted++;
    } else {
      break;  // Stop on first failure
    }
  }

  return submitted;
}

// =============================================================================
// Query
// =============================================================================

std::size_t UaLinkInitiatorDriver::outstanding_requests() const noexcept {
  return pending_requests_.size();
}

bool UaLinkInitiatorDriver::is_pending(std::uint16_t tag) const noexcept {
  return pending_requests_.contains(tag);
}

// =============================================================================
// Statistics
// =============================================================================

UaLinkInitiatorDriver::Stats UaLinkInitiatorDriver::get_stats() const noexcept {
  return stats_;
}

void UaLinkInitiatorDriver::reset_stats() noexcept {
  stats_ = Stats{};
}

// =============================================================================
// Testing Support
// =============================================================================

void UaLinkInitiatorDriver::process_tick() {
  UALINK_TRACE_SCOPED(__func__);

  auto now = std::chrono::steady_clock::now();

  // Check for timed-out requests
  std::vector<std::uint16_t> timed_out_tags;

  for (const auto& [tag, pending] : pending_requests_) {
    auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - pending.submit_time);

    if (elapsed >= pending.timeout) {
      timed_out_tags.push_back(tag);
    }
  }

  // Move timed-out requests to completion queue
  for (std::uint16_t tag : timed_out_tags) {
    auto it = pending_requests_.find(tag);
    if (it != pending_requests_.end()) {
      CompletionDescriptor completion{};
      completion.tag = tag;
      completion.status = 0xFF;  // Timeout status
      completion.bytes_transferred = 0;
      completion.user_context = it->second.descriptor.user_context;
      completion.completion_time = now;
      completed_queue_.push_back(completion);

      pending_requests_.erase(it);
      stats_.requests_timed_out++;
      stats_.errors++;
    }
  }
}

void UaLinkInitiatorDriver::set_flit_transmit_callback(FlitTransmitCallback callback) {
  flit_transmit_callback_ = std::move(callback);
}

// =============================================================================
// Internal Callbacks
// =============================================================================

void UaLinkInitiatorDriver::on_read_completion(std::uint16_t tag,
                                               std::uint8_t status,
                                               const std::vector<std::byte>& data) {
  UALINK_TRACE_SCOPED(__func__);

  auto it = pending_requests_.find(tag);
  if (it == pending_requests_.end()) {
    // Unexpected completion - ignore
    stats_.errors++;
    return;
  }

  const auto& pending = it->second;

  // Copy data to user buffer
  std::size_t copy_size = std::min(data.size(), pending.descriptor.buffer.size());
  if (copy_size > 0 && !pending.descriptor.buffer.empty()) {
    std::copy_n(data.begin(), copy_size, pending.descriptor.buffer.begin());
  }

  // Create completion descriptor
  CompletionDescriptor completion{};
  completion.tag = tag;
  completion.status = status;
  completion.bytes_transferred = copy_size;
  completion.user_context = pending.descriptor.user_context;
  completion.completion_time = std::chrono::steady_clock::now();

  completed_queue_.push_back(completion);
  pending_requests_.erase(it);

  stats_.requests_completed++;
  stats_.bytes_read += copy_size;

  if (status != 0) {
    stats_.errors++;
  }
}

void UaLinkInitiatorDriver::on_write_completion(std::uint16_t tag, std::uint8_t status) {
  UALINK_TRACE_SCOPED(__func__);

  auto it = pending_requests_.find(tag);
  if (it == pending_requests_.end()) {
    // Unexpected completion - ignore
    stats_.errors++;
    return;
  }

  const auto& pending = it->second;

  // Create completion descriptor
  CompletionDescriptor completion{};
  completion.tag = tag;
  completion.status = status;
  completion.bytes_transferred = (status == 0) ? pending.descriptor.length : 0;
  completion.user_context = pending.descriptor.user_context;
  completion.completion_time = std::chrono::steady_clock::now();

  completed_queue_.push_back(completion);
  pending_requests_.erase(it);

  stats_.requests_completed++;
  if (status == 0) {
    stats_.bytes_written += pending.descriptor.length;
  } else {
    stats_.errors++;
  }
}

void UaLinkInitiatorDriver::on_flit_transmit(const dl::DlFlit& flit) {
  UALINK_TRACE_SCOPED(__func__);

  // Forward to external callback if set (for wire connection)
  if (flit_transmit_callback_) {
    flit_transmit_callback_(flit);
  }
}

// =============================================================================
// Validation Helpers
// =============================================================================

DriverError UaLinkInitiatorDriver::validate_request(
    const RequestDescriptor& request) const noexcept {
  // Check buffer
  if (request.buffer.empty() && request.length > 0) {
    return DriverError::InvalidBuffer;
  }

  // Check length
  if (request.length == 0) {
    return DriverError::InvalidLength;
  }

  if (request.length > driver::kMaxTransferSize) {
    return DriverError::InvalidLength;
  }

  // Check alignment (must be beat-aligned for now)
  if (request.length % driver::kBeatSize != 0) {
    return DriverError::InvalidLength;
  }

  if (request.remote_addr % driver::kBeatSize != 0) {
    return DriverError::InvalidAddress;
  }

  return DriverError::Success;
}

std::chrono::milliseconds UaLinkInitiatorDriver::effective_timeout(
    std::chrono::milliseconds timeout) const noexcept {
  if (timeout.count() == 0) {
    return config_.default_timeout;
  }
  return timeout;
}

}  // namespace ualink
