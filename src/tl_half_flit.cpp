#include "ualink/tl_half_flit.h"

#include <algorithm>
#include <cstring>

namespace ualink::tl {

// =============================================================================
// ControlField Implementation
// =============================================================================

std::size_t ControlField::sector_count() const noexcept {
  return std::visit(
      [](const auto& f) -> std::size_t {
        using T = std::decay_t<decltype(f)>;
        if constexpr (std::is_same_v<T, FlowControlNopField>
                      || std::is_same_v<T, CompressedSingleBeatReadResponseField>
                      || std::is_same_v<T, CompressedWriteOrMultiBeatReadResponseField>) {
          return 1;  // 1 sector = 4 bytes
        } else if constexpr (std::is_same_v<T, UncompressedResponseField>
                             || std::is_same_v<T, CompressedRequestField>) {
          return 2;  // 2 sectors = 8 bytes
        } else if constexpr (std::is_same_v<T, UncompressedRequestField>) {
          return 4;  // 4 sectors = 16 bytes
        }
        return 0;
      },
      field);
}

TlFieldType ControlField::ftype() const noexcept {
  return std::visit(
      [](const auto& f) -> TlFieldType {
        using T = std::decay_t<decltype(f)>;
        if constexpr (std::is_same_v<T, FlowControlNopField>) {
          return TlFieldType::kFlowControlNop;
        } else if constexpr (std::is_same_v<T, UncompressedRequestField>) {
          return TlFieldType::kUncompressedRequest;
        } else if constexpr (std::is_same_v<T, UncompressedResponseField>) {
          return TlFieldType::kUncompressedResponse;
        } else if constexpr (std::is_same_v<T, CompressedRequestField>) {
          return TlFieldType::kCompressedRequest;
        } else if constexpr (std::is_same_v<T, CompressedSingleBeatReadResponseField>) {
          return TlFieldType::kCompressedResponseSingleBeatRead;
        } else if constexpr (std::is_same_v<T, CompressedWriteOrMultiBeatReadResponseField>) {
          return TlFieldType::kCompressedResponseWriteOrMultiBeatRead;
        }
        return TlFieldType::kFlowControlNop;
      },
      field);
}

// =============================================================================
// ControlHalfFlit Implementation
// =============================================================================

bool ControlHalfFlit::has_data_requests() const noexcept {
  for (const auto& cf : fields) {
    // Check if this field implies data half-flits
    // Uncompressed Request with numbeats > 0 implies data
    if (std::holds_alternative<UncompressedRequestField>(cf.field)) {
      const auto& req = std::get<UncompressedRequestField>(cf.field);
      if (req.numbeats > 0) {
        return true;
      }
    }
    // Compressed Request with write command implies data
    if (std::holds_alternative<CompressedRequestField>(cf.field)) {
      const auto& req = std::get<CompressedRequestField>(cf.field);
      // Compressed CMD: 100 = Write, 110 = WriteFull
      if (req.cmd == 0b100 || req.cmd == 0b110) {
        return true;
      }
    }
  }
  return false;
}

std::size_t ControlHalfFlit::data_half_flit_count() const noexcept {
  std::size_t count = 0;

  for (const auto& cf : fields) {
    // Count data half-flits implied by each field
    if (std::holds_alternative<UncompressedRequestField>(cf.field)) {
      const auto& req = std::get<UncompressedRequestField>(cf.field);
      count += req.numbeats;  // numbeats directly indicates 64B beats
    }
    if (std::holds_alternative<UncompressedResponseField>(cf.field)) {
      const auto& rsp = std::get<UncompressedResponseField>(cf.field);
      // Read responses (rd_wr=true) carry data
      // len encoding: 0=64B (1 beat), 1=128B (2 beats), etc.
      if (rsp.rd_wr) {
        count += (rsp.len + 1);
      }
    }
    if (std::holds_alternative<CompressedRequestField>(cf.field)) {
      const auto& req = std::get<CompressedRequestField>(cf.field);
      // Compressed requests with data (Write/WriteFull)
      if (req.cmd == 0b100 || req.cmd == 0b110) {
        // len encoding: 00=64B, 01=128B, 10=192B, 11=256B
        // Number of 64B beats = len + 1
        count += (req.len + 1);
      }
    }
  }

  // Each 64B beat = two 32B data half-flits
  return count * 2;
}

std::array<std::byte, kHalfFlitBytes> ControlHalfFlit::serialize() const {
  std::array<std::byte, kHalfFlitBytes> result{};

  for (const auto& cf : fields) {
    const std::size_t byte_offset = cf.start_sector * kSectorBytes;

    std::visit(
        [&](const auto& f) {
          using T = std::decay_t<decltype(f)>;
          if constexpr (std::is_same_v<T, FlowControlNopField>) {
            auto bytes = serialize_flow_control_nop_field(f);
            std::copy(bytes.begin(), bytes.end(), result.begin() + byte_offset);
          } else if constexpr (std::is_same_v<T, UncompressedRequestField>) {
            auto bytes = serialize_uncompressed_request_field(f);
            std::copy(bytes.begin(), bytes.end(), result.begin() + byte_offset);
          } else if constexpr (std::is_same_v<T, UncompressedResponseField>) {
            auto bytes = serialize_uncompressed_response_field(f);
            std::copy(bytes.begin(), bytes.end(), result.begin() + byte_offset);
          } else if constexpr (std::is_same_v<T, CompressedRequestField>) {
            auto bytes = serialize_compressed_request_field(f);
            std::copy(bytes.begin(), bytes.end(), result.begin() + byte_offset);
          } else if constexpr (std::is_same_v<T, CompressedSingleBeatReadResponseField>) {
            auto bytes = serialize_compressed_single_beat_read_response_field(f);
            std::copy(bytes.begin(), bytes.end(), result.begin() + byte_offset);
          } else if constexpr (std::is_same_v<T, CompressedWriteOrMultiBeatReadResponseField>) {
            auto bytes = serialize_compressed_write_or_multibeat_read_response_field(f);
            std::copy(bytes.begin(), bytes.end(), result.begin() + byte_offset);
          }
        },
        cf.field);
  }

  return result;
}

std::optional<ControlHalfFlit> ControlHalfFlit::deserialize(
    std::span<const std::byte, kHalfFlitBytes> bytes) {
  ControlHalfFlit result;
  std::size_t sector = 0;

  while (sector < kSectorsPerHalfFlit) {
    const std::size_t byte_offset = sector * kSectorBytes;

    // Read FTYPE from high-order 4 bits of first byte
    const std::uint8_t ftype_byte = static_cast<std::uint8_t>(bytes[byte_offset]);
    const std::uint8_t ftype = (ftype_byte >> 4) & 0xF;

    ControlField cf;
    cf.start_sector = sector;

    switch (ftype) {
      case 0x0: {  // Flow Control / NOP (1 sector)
        std::array<std::byte, 4> field_bytes;
        std::copy_n(bytes.begin() + byte_offset, 4, field_bytes.begin());
        auto field_opt = deserialize_flow_control_nop_field(field_bytes);
        if (!field_opt)
          return std::nullopt;
        cf.field = field_opt.value();
        sector += 1;
        break;
      }
      case 0x1: {  // Uncompressed Request (4 sectors)
        if (sector + 4 > kSectorsPerHalfFlit)
          return std::nullopt;
        std::array<std::byte, 16> field_bytes;
        std::copy_n(bytes.begin() + byte_offset, 16, field_bytes.begin());
        auto field_opt = deserialize_uncompressed_request_field(field_bytes);
        if (!field_opt)
          return std::nullopt;
        cf.field = field_opt.value();
        sector += 4;
        break;
      }
      case 0x2: {  // Uncompressed Response (2 sectors)
        if (sector + 2 > kSectorsPerHalfFlit)
          return std::nullopt;
        std::array<std::byte, 8> field_bytes;
        std::copy_n(bytes.begin() + byte_offset, 8, field_bytes.begin());
        auto field_opt = deserialize_uncompressed_response_field(field_bytes);
        if (!field_opt)
          return std::nullopt;
        cf.field = field_opt.value();
        sector += 2;
        break;
      }
      case 0x3: {  // Compressed Request (2 sectors)
        if (sector + 2 > kSectorsPerHalfFlit)
          return std::nullopt;
        std::array<std::byte, 8> field_bytes;
        std::copy_n(bytes.begin() + byte_offset, 8, field_bytes.begin());
        auto field_opt = deserialize_compressed_request_field(field_bytes);
        if (!field_opt)
          return std::nullopt;
        cf.field = field_opt.value();
        sector += 2;
        break;
      }
      case 0x4: {  // Compressed Response Single-Beat Read (1 sector)
        std::array<std::byte, 4> field_bytes;
        std::copy_n(bytes.begin() + byte_offset, 4, field_bytes.begin());
        auto field_opt = deserialize_compressed_single_beat_read_response_field(field_bytes);
        if (!field_opt)
          return std::nullopt;
        cf.field = field_opt.value();
        sector += 1;
        break;
      }
      case 0x5: {  // Compressed Response Write or Multi-Beat Read (1 sector)
        std::array<std::byte, 4> field_bytes;
        std::copy_n(bytes.begin() + byte_offset, 4, field_bytes.begin());
        auto field_opt = deserialize_compressed_write_or_multibeat_read_response_field(field_bytes);
        if (!field_opt)
          return std::nullopt;
        cf.field = field_opt.value();
        sector += 1;
        break;
      }
      default:
        // Unknown FTYPE - treat as NOP and skip 1 sector
        cf.field = FlowControlNopField{};
        sector += 1;
        break;
    }

    result.fields.push_back(cf);
  }

  return result;
}

// =============================================================================
// MessageHalfFlit Implementation
// =============================================================================

std::array<std::byte, kHalfFlitBytes> MessageHalfFlit::serialize() const noexcept {
  std::array<std::byte, kHalfFlitBytes> result{};
  result[0] = static_cast<std::byte>(msg_type);
  std::copy(payload.begin(), payload.end(), result.begin() + 1);
  return result;
}

MessageHalfFlit MessageHalfFlit::deserialize(
    std::span<const std::byte, kHalfFlitBytes> bytes) noexcept {
  MessageHalfFlit result;
  result.msg_type = static_cast<std::uint8_t>(bytes[0]);
  std::copy(bytes.begin() + 1, bytes.end(), result.payload.begin());
  return result;
}

// =============================================================================
// TlFlitComplete Implementation
// =============================================================================

std::array<std::byte, 64> TlFlitComplete::serialize() const {
  std::array<std::byte, 64> result{};

  // Serialize lower half (sectors 0-7)
  std::array<std::byte, kHalfFlitBytes> lower_bytes;
  std::visit([&](const auto& half) { lower_bytes = half.serialize(); }, lower_half);
  std::copy(lower_bytes.begin(), lower_bytes.end(), result.begin());

  // Serialize upper half (sectors 8-15)
  std::array<std::byte, kHalfFlitBytes> upper_bytes;
  std::visit([&](const auto& half) { upper_bytes = half.serialize(); }, upper_half);
  std::copy(upper_bytes.begin(), upper_bytes.end(), result.begin() + kHalfFlitBytes);

  return result;
}

// =============================================================================
// HalfFlitSequencer Implementation
// =============================================================================

std::vector<TlFlitComplete> HalfFlitSequencer::add_control(ControlHalfFlit control) {
  std::vector<TlFlitComplete> flits;

  // Check if this control has data requests
  const std::size_t data_count = control.data_half_flit_count();

  if (data_count == 0) {
    // No data - create flit with mandatory NOP in upper half
    ControlHalfFlit nop_control;
    nop_control.fields.push_back({FlowControlNopField{}, 0});

    flits.push_back(build_flit(std::move(control), std::move(nop_control)));
  } else {
    // Has data - save control and wait for data half-flits
    pending_control_ = std::move(control);
  }

  return flits;
}

std::vector<TlFlitComplete> HalfFlitSequencer::add_data(DataHalfFlit data) {
  std::vector<TlFlitComplete> flits;

  // If we have a pending control waiting for data
  if (pending_control_.has_value()) {
    const std::size_t expected_data_count = pending_control_->data_half_flit_count();

    // Add this data to pending queue
    pending_data_.push_back(std::move(data));

    // Check if we have all the data we need
    if (pending_data_.size() >= expected_data_count) {
      // Generate flits with control + data
      ControlHalfFlit control = std::move(pending_control_.value());
      pending_control_.reset();

      // First flit: control in lower, first data in upper
      if (!pending_data_.empty()) {
        flits.push_back(build_flit(std::move(control), std::move(pending_data_[0])));
        data_index_ = 1;
      }

      // Subsequent flits: data in lower, data in upper
      while (data_index_ + 1 < pending_data_.size()) {
        TlFlitComplete flit;
        flit.lower_half = std::move(pending_data_[data_index_]);
        flit.lower_is_message = false;
        flit.upper_half = std::move(pending_data_[data_index_ + 1]);
        flit.upper_is_message = false;
        flits.push_back(flit);
        data_index_ += 2;
      }

      // Handle swap rule: if final data would be in lower half, swap to upper
      if (data_index_ < pending_data_.size()) {
        // Final data half-flit remains - need to swap to upper half
        TlFlitComplete flit;

        // Create NOP control for lower half
        ControlHalfFlit nop_control;
        nop_control.fields.push_back({FlowControlNopField{}, 0});
        flit.lower_half = std::move(nop_control);
        flit.lower_is_message = false;

        // Swap final data to upper half
        flit.upper_half = std::move(pending_data_[data_index_]);
        flit.upper_is_message = false;

        flits.push_back(flit);
      }

      // Clear pending data
      pending_data_.clear();
      data_index_ = 0;
    }
  } else {
    // No pending control - just queue the data
    pending_data_.push_back(std::move(data));
  }

  return flits;
}

std::vector<TlFlitComplete> HalfFlitSequencer::flush() {
  std::vector<TlFlitComplete> flits;

  // If we have a pending control with no data yet, create NOP flit
  if (pending_control_.has_value()) {
    ControlHalfFlit nop_control;
    nop_control.fields.push_back({FlowControlNopField{}, 0});

    flits.push_back(build_flit(std::move(pending_control_.value()), std::move(nop_control)));
    pending_control_.reset();
  }

  // Clear any pending data
  pending_data_.clear();
  data_index_ = 0;

  return flits;
}

void HalfFlitSequencer::reset() noexcept {
  pending_control_.reset();
  pending_data_.clear();
  data_index_ = 0;
}

TlFlitComplete HalfFlitSequencer::build_flit(ControlHalfFlit control,
                                             std::variant<ControlHalfFlit, DataHalfFlit> upper) {
  TlFlitComplete flit;
  flit.lower_half = std::move(control);
  flit.lower_is_message = false;

  // Visit upper variant and assign to flit.upper_half
  std::visit([&](auto&& val) { flit.upper_half = std::move(val); }, upper);

  flit.upper_is_message = false;
  return flit;
}

}  // namespace ualink::tl
