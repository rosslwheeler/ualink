#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <variant>
#include <vector>

#include "ualink/tl_fields.h"
#include "ualink/trace.h"

namespace ualink::tl {

// Half-flit size in bytes (32B)
constexpr std::size_t kHalfFlitBytes = 32;

// Sector size in bytes (4B)
constexpr std::size_t kSectorBytes = 4;

// Number of sectors per half-flit
constexpr std::size_t kSectorsPerHalfFlit = kHalfFlitBytes / kSectorBytes;  // 8 sectors

// =============================================================================
// Half-Flit Kinds (5.1.1)
// =============================================================================

enum class HalfFlitKind {
  kControl,   // Control half-flit (requests/responses/FC)
  kData,      // Data half-flit (read/write data)
  kMessage,   // Message half-flit (TL messages)
  kAuthTags,  // Authentication Tags half-flit (when auth enabled)
};

// =============================================================================
// Control Half-Flit Field Variant
// =============================================================================

// A control field can be one of several types (identified by FTYPE)
// Each type has a specific sector footprint
struct ControlField {
  std::variant<FlowControlNopField,                         // 1 sector (FTYPE=0x0)
               UncompressedRequestField,                    // 4 sectors (FTYPE=0x1)
               UncompressedResponseField,                   // 2 sectors (FTYPE=0x2)
               CompressedRequestField,                      // 2 sectors (FTYPE=0x3)
               CompressedSingleBeatReadResponseField,       // 1 sector (FTYPE=0x4)
               CompressedWriteOrMultiBeatReadResponseField  // 1 sector (FTYPE=0x5)
               >
      field;

  std::size_t start_sector{0};  // Which sector this field starts at (0-7)

  // Get the sector footprint of this field
  [[nodiscard]] std::size_t sector_count() const noexcept;

  // Get the FTYPE of this field
  [[nodiscard]] TlFieldType ftype() const noexcept;
};

// =============================================================================
// Control Half-Flit
// =============================================================================

// A Control half-flit contains up to 8 sectors worth of control fields
// Fields are packed into sectors subject to alignment rules
struct ControlHalfFlit {
  std::vector<ControlField> fields;

  // Check if this control half-flit implies data half-flits to follow
  [[nodiscard]] bool has_data_requests() const noexcept;

  // Get the number of data half-flits implied by this control half-flit
  [[nodiscard]] std::size_t data_half_flit_count() const noexcept;

  // Serialize this control half-flit to 32 bytes
  [[nodiscard]] std::array<std::byte, kHalfFlitBytes> serialize() const;

  // Deserialize a control half-flit from 32 bytes
  [[nodiscard]] static std::optional<ControlHalfFlit> deserialize(
      std::span<const std::byte, kHalfFlitBytes> bytes);
};

// =============================================================================
// Data Half-Flit
// =============================================================================

// A Data half-flit contains 32 bytes of payload data
struct DataHalfFlit {
  std::array<std::byte, kHalfFlitBytes> data{};

  // Serialize (trivial - just return the data)
  [[nodiscard]] std::array<std::byte, kHalfFlitBytes> serialize() const noexcept { return data; }

  // Deserialize (trivial - just copy the data)
  [[nodiscard]] static DataHalfFlit deserialize(
      std::span<const std::byte, kHalfFlitBytes> bytes) noexcept {
    DataHalfFlit result;
    std::copy(bytes.begin(), bytes.end(), result.data.begin());
    return result;
  }
};

// =============================================================================
// Message Half-Flit
// =============================================================================

// A Message half-flit contains a 1-byte message type + 31-byte payload
struct MessageHalfFlit {
  std::uint8_t msg_type{0};  // 0x00 = NOP, 0x01 = Initial Credit Release, 0x20 = Poisoned Data
  std::array<std::byte, kHalfFlitBytes - 1> payload{};

  // Serialize to 32 bytes
  [[nodiscard]] std::array<std::byte, kHalfFlitBytes> serialize() const noexcept;

  // Deserialize from 32 bytes
  [[nodiscard]] static MessageHalfFlit deserialize(
      std::span<const std::byte, kHalfFlitBytes> bytes) noexcept;
};

// =============================================================================
// TL Flit Structure
// =============================================================================

// A TL flit consists of:
// - Lower 32B half-flit (sectors 0-7)
// - Upper 32B half-flit (sectors 8-15)
// - Message indicator bits (M0 for lower, M1 for upper)
struct TlFlitComplete {
  // Lower half-flit (sectors 0-7)
  std::variant<ControlHalfFlit, DataHalfFlit, MessageHalfFlit> lower_half;
  bool lower_is_message{false};  // M0 bit

  // Upper half-flit (sectors 8-15)
  std::variant<ControlHalfFlit, DataHalfFlit, MessageHalfFlit> upper_half;
  bool upper_is_message{false};  // M1 bit

  // Serialize to 64 bytes + message indicators
  [[nodiscard]] std::array<std::byte, 64> serialize() const;

  // Get message indicator field (2 bits: M1 | M0)
  [[nodiscard]] std::uint8_t message_indicators() const noexcept {
    return (upper_is_message ? 0b10 : 0) | (lower_is_message ? 0b01 : 0);
  }
};

// =============================================================================
// Half-Flit Sequencer
// =============================================================================

// The Half-Flit Sequencer implements the complex sequencing rules from 5.1.1
// - Lower half is Control
// - Upper half is Data (or mandatory NOP Control)
// - Data half-flits follow Control fields in sector order
// - Swap rule: final Data half-flit swaps to upper if it would fall in lower
class HalfFlitSequencer {
public:
  HalfFlitSequencer() = default;

  // Add a control half-flit to the sequence
  // Returns the number of TL flits generated (may be 0 or 1+)
  [[nodiscard]] std::vector<TlFlitComplete> add_control(ControlHalfFlit control);

  // Add a data half-flit to the sequence
  // Returns any complete TL flits generated
  // Data half-flits are paired with pending control or queued
  [[nodiscard]] std::vector<TlFlitComplete> add_data(DataHalfFlit data);

  // Flush any pending data half-flits
  // Returns any complete TL flits
  [[nodiscard]] std::vector<TlFlitComplete> flush();

  // Reset sequencer state
  void reset() noexcept;

  // Check if sequencer has pending state
  [[nodiscard]] bool has_pending() const noexcept {
    return pending_control_.has_value() || !pending_data_.empty();
  }

private:
  // Pending control half-flit waiting for its data
  std::optional<ControlHalfFlit> pending_control_;

  // Pending data half-flits waiting to be paired
  std::vector<DataHalfFlit> pending_data_;

  // Current position in pending_data_ for next pairing
  std::size_t data_index_{0};

  // Build a complete TL flit from control + data/nop
  [[nodiscard]] TlFlitComplete build_flit(ControlHalfFlit control,
                                          std::variant<ControlHalfFlit, DataHalfFlit> upper);
};

}  // namespace ualink::tl
