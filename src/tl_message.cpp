#include "ualink/tl_message.h"

#include <algorithm>
#include <cstring>

namespace ualink::tl {

// =============================================================================
// TL Message Half-Flit Serialization
// =============================================================================

std::array<std::byte, kTlMessageHalfFlitBytes> TlMessageHalfFlit::serialize() const noexcept {
  std::array<std::byte, kTlMessageHalfFlitBytes> result = {};

  // Byte 0: Message Type
  result[0] = static_cast<std::byte>(type);

  // Bytes 1-31: Payload
  std::copy(payload.begin(), payload.end(), result.begin() + 1);

  return result;
}

std::optional<TlMessageHalfFlit> TlMessageHalfFlit::deserialize(
    std::span<const std::byte, kTlMessageHalfFlitBytes> data) noexcept {
  TlMessageHalfFlit msg;

  // Extract type
  msg.type = static_cast<TlMessageType>(data[0]);

  // Validate message type
  if (!TlMessageHandler::is_valid_message_type(msg.type)) {
    return std::nullopt;
  }

  // Extract payload
  std::copy(data.begin() + 1, data.end(), msg.payload.begin());

  return msg;
}

// =============================================================================
// Initial Credit Release Complete Message (0x01)
// =============================================================================

TlMessageHalfFlit InitialCreditReleaseCompletePayload::to_message() const noexcept {
  TlMessageHalfFlit msg;
  msg.type = TlMessageType::kInitialCreditReleaseComplete;

  // Byte 0 of payload (byte 1 of message): Shared Data Buffer mode bit
  msg.payload[0] = static_cast<std::byte>(shared_data_buffer_mode ? 1 : 0);

  // Remaining bytes: reserved (already zeroed)
  std::copy(reserved.begin(), reserved.end(), msg.payload.begin() + 1);

  return msg;
}

std::optional<InitialCreditReleaseCompletePayload>
InitialCreditReleaseCompletePayload::from_message(const TlMessageHalfFlit& msg) noexcept {
  if (msg.type != TlMessageType::kInitialCreditReleaseComplete) {
    return std::nullopt;
  }

  InitialCreditReleaseCompletePayload payload;

  // Extract Shared Data Buffer mode bit
  payload.shared_data_buffer_mode = (static_cast<std::uint8_t>(msg.payload[0]) & 0x01) != 0;

  // Extract reserved bytes
  std::copy(msg.payload.begin() + 1, msg.payload.end(), payload.reserved.begin());

  return payload;
}

// =============================================================================
// Poisoned Data Message (0x20)
// =============================================================================

TlMessageHalfFlit PoisonedDataPayload::to_message() const noexcept {
  TlMessageHalfFlit msg;
  msg.type = TlMessageType::kPoisonedData;

  // Copy payload data
  std::copy(data.begin(), data.end(), msg.payload.begin());

  return msg;
}

std::optional<PoisonedDataPayload> PoisonedDataPayload::from_message(
    const TlMessageHalfFlit& msg) noexcept {
  if (msg.type != TlMessageType::kPoisonedData) {
    return std::nullopt;
  }

  PoisonedDataPayload payload;

  // Extract payload data
  std::copy(msg.payload.begin(), msg.payload.end(), payload.data.begin());

  return payload;
}

// =============================================================================
// TL Message Handler
// =============================================================================

TlMessageHalfFlit TlMessageHandler::create_nop() noexcept {
  TlMessageHalfFlit msg;
  msg.type = TlMessageType::kNop;
  // Payload remains zero-initialized
  return msg;
}

TlMessageHalfFlit TlMessageHandler::create_initial_credit_release_complete(
    bool shared_data_buffer_mode) noexcept {
  InitialCreditReleaseCompletePayload payload;
  payload.shared_data_buffer_mode = shared_data_buffer_mode;
  return payload.to_message();
}

TlMessageHalfFlit TlMessageHandler::create_poisoned_data(
    std::span<const std::byte, kTlMessagePayloadBytes> data) noexcept {
  PoisonedDataPayload payload;
  std::copy(data.begin(), data.end(), payload.data.begin());
  return payload.to_message();
}

std::optional<TlMessageType> TlMessageHandler::get_message_type(
    const TlMessageHalfFlit& msg) noexcept {
  if (is_valid_message_type(msg.type)) {
    return msg.type;
  }
  return std::nullopt;
}

bool TlMessageHandler::is_valid_message_type(TlMessageType type) noexcept {
  switch (type) {
    case TlMessageType::kNop:
    case TlMessageType::kInitialCreditReleaseComplete:
    case TlMessageType::kPoisonedData:
      return true;
    default:
      return false;
  }
}

}  // namespace ualink::tl
