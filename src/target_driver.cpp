#include "ualink/target_driver.h"

#include <algorithm>
#include <cassert>
#include <print>

#include "ualink/dl_flit.h"
#include "ualink/tl_flit.h"
#include "ualink/trace.h"

namespace ualink {

// =============================================================================
// Construction / Destruction
// =============================================================================

UaLinkTargetDriver::UaLinkTargetDriver(const Config& config) : config_(config) {
  UALINK_TRACE_SCOPED(__func__);

  if (config_.memory == nullptr) {
    throw std::invalid_argument("MemoryModel is required for UaLinkTargetDriver");
  }
}

UaLinkTargetDriver::~UaLinkTargetDriver() {
  UALINK_TRACE_SCOPED(__func__);
  disconnect();
}

UaLinkTargetDriver::UaLinkTargetDriver(UaLinkTargetDriver&&) noexcept = default;
UaLinkTargetDriver& UaLinkTargetDriver::operator=(UaLinkTargetDriver&&) noexcept = default;

// =============================================================================
// Connection Management
// =============================================================================

void UaLinkTargetDriver::connect(UaLinkEndpoint* endpoint) {
  UALINK_TRACE_SCOPED(__func__);

  if (endpoint_ != nullptr) {
    disconnect();
  }

  endpoint_ = endpoint;

  if (endpoint_ != nullptr) {
    // Set up transmit callback for responses
    endpoint_->set_transmit_callback([this](const dl::DlFlit& flit) {
      if (flit_transmit_callback_) {
        flit_transmit_callback_(flit);
      }
    });
  }
}

void UaLinkTargetDriver::disconnect() {
  UALINK_TRACE_SCOPED(__func__);

  if (endpoint_ != nullptr) {
    endpoint_->set_transmit_callback(nullptr);
    endpoint_ = nullptr;
  }
}

bool UaLinkTargetDriver::is_connected() const noexcept {
  return endpoint_ != nullptr;
}

// =============================================================================
// Memory Region Management
// =============================================================================

void UaLinkTargetDriver::register_region(std::uint64_t base_addr,
                                         std::size_t size,
                                         bool read_only) {
  UALINK_TRACE_SCOPED(__func__);

  // Check for overlapping regions
  for (const auto& region : regions_) {
    std::uint64_t region_end = region.base_addr + region.size;
    std::uint64_t new_end = base_addr + size;

    if (base_addr < region_end && new_end > region.base_addr) {
      throw std::invalid_argument("Memory region overlaps with existing region");
    }
  }

  MemoryRegion region{};
  region.base_addr = base_addr;
  region.size = size;
  region.read_only = read_only;
  regions_.push_back(region);
}

void UaLinkTargetDriver::unregister_region(std::uint64_t base_addr) {
  UALINK_TRACE_SCOPED(__func__);

  auto it = std::find_if(regions_.begin(), regions_.end(), [base_addr](const MemoryRegion& r) {
    return r.base_addr == base_addr;
  });

  if (it != regions_.end()) {
    regions_.erase(it);
  }
}

bool UaLinkTargetDriver::is_address_valid(std::uint64_t addr, std::size_t length) const noexcept {
  return find_region(addr, length) != nullptr;
}

std::vector<UaLinkTargetDriver::MemoryRegion> UaLinkTargetDriver::get_regions() const {
  return regions_;
}

// =============================================================================
// Custom Request Handling
// =============================================================================

void UaLinkTargetDriver::set_request_callback(RequestCallback callback) {
  request_callback_ = std::move(callback);
}

void UaLinkTargetDriver::clear_request_callback() {
  request_callback_ = nullptr;
}

// =============================================================================
// Manual Request Processing
// =============================================================================

std::vector<dl::DlFlit> UaLinkTargetDriver::process_request(const IncomingRequest& request) {
  UALINK_TRACE_SCOPED(__func__);

  stats_.requests_received++;

  // Check for custom handler first
  if (request_callback_) {
    ResponseBuilder builder;
    if (request_callback_(request, builder)) {
      stats_.custom_handled++;

      // Generate response based on builder
      if (request.cmd == 0x01) {  // Read
        return generate_read_response(request, builder.data(), builder.status());
      } else {
        return generate_write_response(request, builder.status());
      }
    }
  }

  // Default memory-based handling
  if (request.cmd == 0x01) {  // Read
    // Check region access
    if (!regions_.empty() && !is_address_valid(request.addr, request.length)) {
      stats_.errors++;
      return generate_read_response(request, {}, 0x01);  // Error status
    }

    // Read from memory
    std::vector<std::byte> data(request.length);
    if (!read_from_memory(request.addr, data)) {
      stats_.errors++;
      return generate_read_response(request, {}, 0x01);  // Error status
    }

    stats_.reads_served++;
    stats_.bytes_read += request.length;
    return generate_read_response(request, data, 0x00);  // Success

  } else if (request.cmd == 0x02) {  // Write
    // Check region access
    const MemoryRegion* region = find_region(request.addr, request.length);
    if (!regions_.empty() && region == nullptr) {
      stats_.errors++;
      return generate_write_response(request, 0x01);  // Error status
    }

    // Check read-only
    if (region != nullptr && region->read_only) {
      stats_.errors++;
      return generate_write_response(request, 0x02);  // Read-only error
    }

    // Write to memory
    if (!write_to_memory(request.addr, request.data)) {
      stats_.errors++;
      return generate_write_response(request, 0x01);  // Error status
    }

    stats_.writes_served++;
    stats_.bytes_written += request.data.size();
    return generate_write_response(request, 0x00);  // Success
  }

  // Unknown command
  stats_.errors++;
  return {};
}

// =============================================================================
// Statistics
// =============================================================================

UaLinkTargetDriver::Stats UaLinkTargetDriver::get_stats() const noexcept {
  return stats_;
}

void UaLinkTargetDriver::reset_stats() noexcept {
  stats_ = Stats{};
}

// =============================================================================
// Testing Support
// =============================================================================

void UaLinkTargetDriver::process_tick() {
  UALINK_TRACE_SCOPED(__func__);
  // No periodic work needed for target driver currently
}

void UaLinkTargetDriver::set_flit_transmit_callback(FlitTransmitCallback callback) {
  flit_transmit_callback_ = std::move(callback);
}

void UaLinkTargetDriver::receive_flit(const dl::DlFlit& flit) {
  UALINK_TRACE_SCOPED(__func__);

  // Deserialize DL flit to extract TL flits
  auto result = dl::DlDeserializer::deserialize_ex(flit);

  for (const auto& tl_flit : result.tl_flits) {
    // Determine opcode
    auto opcode = tl::TlDeserializer::deserialize_opcode(tl_flit.data);

    if (opcode == tl::TlOpcode::kReadRequest) {
      auto req = tl::TlDeserializer::deserialize_read_request(tl_flit.data);
      if (req.has_value()) {
        IncomingRequest incoming{};
        incoming.tag = req->header.tag;
        incoming.cmd = 0x01;  // Read
        incoming.addr = req->header.address;
        incoming.length = std::max<std::size_t>(1, req->header.size) * driver::kBeatSize;
        incoming.vc = 0;  // TODO: extract from flit

        if (config_.auto_respond) {
          auto response_flits = process_request(incoming);
          for (const auto& resp_flit : response_flits) {
            if (flit_transmit_callback_) {
              flit_transmit_callback_(resp_flit);
            }
          }
        }
      }
    } else if (opcode == tl::TlOpcode::kWriteRequest) {
      auto req = tl::TlDeserializer::deserialize_write_request(tl_flit.data);
      if (req.has_value()) {
        IncomingRequest incoming{};
        incoming.tag = req->header.tag;
        incoming.cmd = 0x02;  // Write
        incoming.addr = req->header.address;
        incoming.length = req->data.size();
        incoming.vc = 0;

        // Copy write data
        std::vector<std::byte> data_copy(req->data.begin(), req->data.end());
        incoming.data = data_copy;

        if (config_.auto_respond) {
          auto response_flits = process_request(incoming);
          for (const auto& resp_flit : response_flits) {
            if (flit_transmit_callback_) {
              flit_transmit_callback_(resp_flit);
            }
          }
        }
      }
    }
  }
}

// =============================================================================
// Internal Response Generation
// =============================================================================

std::vector<dl::DlFlit> UaLinkTargetDriver::generate_read_response(const IncomingRequest& request,
                                                                   std::span<const std::byte> data,
                                                                   std::uint8_t status) {
  UALINK_TRACE_SCOPED(__func__);

  // Build TL read response
  tl::TlReadResponse response{};
  response.header.opcode = tl::TlOpcode::kReadResponse;
  response.header.tag = request.tag;
  response.header.status = status;
  response.header.data_valid = !data.empty();

  // Copy data to response
  if (!data.empty()) {
    std::size_t copy_size = std::min(data.size(), response.data.size());
    std::copy_n(data.begin(), copy_size, response.data.begin());
  }

  // Serialize to TL flit
  auto tl_flit_bytes = tl::TlSerializer::serialize_read_response(response);
  dl::TlFlit tl_flit{};
  std::copy_n(tl_flit_bytes.begin(), tl::kTlFlitBytes, tl_flit.data.begin());
  tl_flit.message_field = 0;

  // Serialize to DL flit
  static std::uint16_t next_seq = 1;
  dl::ExplicitFlitHeaderFields header{};
  header.op = 0;
  header.payload = true;
  header.flit_seq_no = next_seq++;
  if (next_seq > 511) {
    next_seq = 1;
  }

  std::array<dl::TlFlit, 1> tl_flits{tl_flit};
  return {dl::DlSerializer::serialize(tl_flits, header)};
}

std::vector<dl::DlFlit> UaLinkTargetDriver::generate_write_response(const IncomingRequest& request,
                                                                    std::uint8_t status) {
  UALINK_TRACE_SCOPED(__func__);

  // Build TL write completion
  tl::TlWriteCompletion completion{};
  completion.header.opcode = tl::TlOpcode::kWriteCompletion;
  completion.header.tag = request.tag;
  completion.header.status = status;

  // Serialize to TL flit
  auto tl_flit_bytes = tl::TlSerializer::serialize_write_completion(completion);
  dl::TlFlit tl_flit{};
  std::copy_n(tl_flit_bytes.begin(), tl::kTlFlitBytes, tl_flit.data.begin());
  tl_flit.message_field = 0;

  // Serialize to DL flit
  static std::uint16_t next_seq = 1;
  dl::ExplicitFlitHeaderFields header{};
  header.op = 0;
  header.payload = true;
  header.flit_seq_no = next_seq++;
  if (next_seq > 511) {
    next_seq = 1;
  }

  std::array<dl::TlFlit, 1> tl_flits{tl_flit};
  return {dl::DlSerializer::serialize(tl_flits, header)};
}

// =============================================================================
// Memory Access Helpers
// =============================================================================

bool UaLinkTargetDriver::read_from_memory(std::uint64_t addr, std::span<std::byte> buffer) const {
  UALINK_TRACE_SCOPED(__func__);

  if (config_.memory == nullptr) {
    return false;
  }

  std::size_t num_blocks = (buffer.size() + driver::kBeatSize - 1) / driver::kBeatSize;
  std::vector<std::array<std::byte, driver::kBeatSize>> blocks;

  if (!config_.memory->read_blocks(addr, num_blocks, blocks)) {
    return false;
  }

  // Copy blocks to buffer
  std::size_t offset = 0;
  for (const auto& block : blocks) {
    std::size_t copy_size = std::min(block.size(), buffer.size() - offset);
    std::copy_n(block.begin(), copy_size, buffer.begin() + offset);
    offset += copy_size;
  }

  return true;
}

bool UaLinkTargetDriver::write_to_memory(std::uint64_t addr, std::span<const std::byte> data) {
  UALINK_TRACE_SCOPED(__func__);

  if (config_.memory == nullptr) {
    return false;
  }

  // Convert to blocks
  std::vector<std::array<std::byte, driver::kBeatSize>> blocks;
  std::size_t offset = 0;

  while (offset < data.size()) {
    std::array<std::byte, driver::kBeatSize> block{};
    std::size_t copy_size = std::min(driver::kBeatSize, data.size() - offset);
    std::copy_n(data.begin() + offset, copy_size, block.begin());
    blocks.push_back(block);
    offset += copy_size;
  }

  return config_.memory->write_blocks(addr, blocks);
}

// =============================================================================
// Region Lookup
// =============================================================================

const UaLinkTargetDriver::MemoryRegion* UaLinkTargetDriver::find_region(
    std::uint64_t addr, std::size_t length) const noexcept {
  for (const auto& region : regions_) {
    std::uint64_t region_end = region.base_addr + region.size;
    std::uint64_t access_end = addr + length;

    if (addr >= region.base_addr && access_end <= region_end) {
      return &region;
    }
  }
  return nullptr;
}

}  // namespace ualink
