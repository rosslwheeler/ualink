#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace ualink::tl {

// =============================================================================
// TL Message Types (Spec 5.9, Table 5-28)
// =============================================================================

// TL Message half-flit type codes
enum class TlMessageType : std::uint8_t {
  kNop = 0x00,                           // NOP TL Message half-flit
  kInitialCreditReleaseComplete = 0x01,  // Initial Credit Release Complete
  kPoisonedData = 0x20                   // Poisoned Data (replaces corrupted data)
};

// =============================================================================
// TL Message Half-Flit Structure (Spec 5.1.2)
// =============================================================================

// TL Message half-flit: 32 bytes
// - Byte 0: Message Type (0x00, 0x01, 0x20)
// - Bytes 1-31: Message-specific payload (31 bytes)
constexpr std::size_t kTlMessageHalfFlitBytes = 32;
constexpr std::size_t kTlMessagePayloadBytes = 31;

// TL Message half-flit (generic)
struct TlMessageHalfFlit {
  TlMessageType type = TlMessageType::kNop;
  std::array<std::byte, kTlMessagePayloadBytes> payload = {};

  // Serialize to 32 bytes
  [[nodiscard]] std::array<std::byte, kTlMessageHalfFlitBytes> serialize() const noexcept;

  // Deserialize from 32 bytes
  [[nodiscard]] static std::optional<TlMessageHalfFlit> deserialize(
      std::span<const std::byte, kTlMessageHalfFlitBytes> data) noexcept;
};

// =============================================================================
// 0x01: Initial Credit Release Complete Message (Spec 5.8)
// =============================================================================

// Payload structure for Initial Credit Release Complete message
// This message indicates that initial credit release is complete
// and optionally indicates Shared Data Buffer mode capability
struct InitialCreditReleaseCompletePayload {
  // Bit 0 of byte 1: Shared Data Buffer mode support
  // - 0: Shared Data Buffer mode not supported
  // - 1: Shared Data Buffer mode supported (ReqData/RspData can share pool)
  bool shared_data_buffer_mode = false;

  // Reserved bits (must be zero)
  std::array<std::byte, kTlMessagePayloadBytes - 1> reserved = {};

  // Create message half-flit
  [[nodiscard]] TlMessageHalfFlit to_message() const noexcept;

  // Parse from message half-flit
  [[nodiscard]] static std::optional<InitialCreditReleaseCompletePayload> from_message(
      const TlMessageHalfFlit& msg) noexcept;
};

// =============================================================================
// 0x20: Poisoned Data Message (Spec 5.3)
// =============================================================================

// Payload structure for Poisoned Data message
// This message replaces corrupted TL Data half-flits
// Spec: "Msg Type 0x20 is only legal in half-flits that would otherwise
//        carry Data or Atomic Operands"
struct PoisonedDataPayload {
  // Payload is implementation-specific (31 bytes)
  // May contain error information, debugging data, etc.
  std::array<std::byte, kTlMessagePayloadBytes> data = {};

  // Create message half-flit
  [[nodiscard]] TlMessageHalfFlit to_message() const noexcept;

  // Parse from message half-flit
  [[nodiscard]] static std::optional<PoisonedDataPayload> from_message(
      const TlMessageHalfFlit& msg) noexcept;
};

// =============================================================================
// TL Message Handler
// =============================================================================

// Manages TL message creation and parsing
class TlMessageHandler {
public:
  TlMessageHandler() = default;

  // Create NOP message (0x00)
  [[nodiscard]] static TlMessageHalfFlit create_nop() noexcept;

  // Create Initial Credit Release Complete message (0x01)
  [[nodiscard]] static TlMessageHalfFlit create_initial_credit_release_complete(
      bool shared_data_buffer_mode) noexcept;

  // Create Poisoned Data message (0x20)
  [[nodiscard]] static TlMessageHalfFlit create_poisoned_data(
      std::span<const std::byte, kTlMessagePayloadBytes> data) noexcept;

  // Parse message and extract type
  [[nodiscard]] static std::optional<TlMessageType> get_message_type(
      const TlMessageHalfFlit& msg) noexcept;

  // Validate message type is legal (0x00, 0x01, 0x20)
  [[nodiscard]] static bool is_valid_message_type(TlMessageType type) noexcept;

  // Statistics
  [[nodiscard]] std::size_t messages_created() const noexcept { return stats_messages_created_; }
  [[nodiscard]] std::size_t messages_parsed() const noexcept { return stats_messages_parsed_; }

  void reset_stats() noexcept {
    stats_messages_created_ = 0;
    stats_messages_parsed_ = 0;
  }

  // Track message creation/parsing for instance statistics
  void record_message_created() noexcept { stats_messages_created_++; }
  void record_message_parsed() noexcept { stats_messages_parsed_++; }

private:
  std::size_t stats_messages_created_ = 0;
  std::size_t stats_messages_parsed_ = 0;
};

}  // namespace ualink::tl
