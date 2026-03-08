#pragma once

#include <cstdint>
#include <string_view>
#include <utility>

namespace ualink {

// =============================================================================
// TL Controller Errors
// =============================================================================

enum class TlError : std::uint8_t {
  NoCommandCredits,
  NoDataCredits,
  InvalidVirtualChannel,
  InvalidAddress,
  InvalidLength,
  InvalidCommand,
  TagExhausted,
  TagNotFound,
  InvalidResponse,
};

constexpr std::string_view to_string(TlError err) noexcept {
  switch (err) {
    case TlError::NoCommandCredits:
      return "No command credits available";
    case TlError::NoDataCredits:
      return "No data credits available";
    case TlError::InvalidVirtualChannel:
      return "Invalid virtual channel";
    case TlError::InvalidAddress:
      return "Invalid address";
    case TlError::InvalidLength:
      return "Invalid length";
    case TlError::InvalidCommand:
      return "Invalid command";
    case TlError::TagExhausted:
      return "All tags exhausted";
    case TlError::TagNotFound:
      return "Tag not found";
    case TlError::InvalidResponse:
      return "Invalid response";
  }
  std::unreachable();
}

// =============================================================================
// Memory Model Errors
// =============================================================================

enum class MemError : std::uint8_t {
  BadAlignment,
  OutOfRange,
  InvalidBlockSize,
};

constexpr std::string_view to_string(MemError err) noexcept {
  switch (err) {
    case MemError::BadAlignment:
      return "Address not properly aligned";
    case MemError::OutOfRange:
      return "Address out of valid range";
    case MemError::InvalidBlockSize:
      return "Invalid block size";
  }
  std::unreachable();
}

// =============================================================================
// UPLI-TL Conversion Errors
// =============================================================================

enum class ConvError : std::uint8_t {
  InvalidRequest,
  InvalidData,
  FieldOutOfRange,
  UnsupportedCommand,
  MissingData,
};

constexpr std::string_view to_string(ConvError err) noexcept {
  switch (err) {
    case ConvError::InvalidRequest:
      return "Invalid request";
    case ConvError::InvalidData:
      return "Invalid data";
    case ConvError::FieldOutOfRange:
      return "Field value out of range";
    case ConvError::UnsupportedCommand:
      return "Unsupported command";
    case ConvError::MissingData:
      return "Missing required data";
  }
  std::unreachable();
}

}  // namespace ualink
