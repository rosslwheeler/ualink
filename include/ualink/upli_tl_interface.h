#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "ualink/tl_fields.h"
#include "ualink/tl_half_flit.h"
#include "ualink/trace.h"
#include "ualink/upli_channel.h"

namespace ualink::upli_tl {

// =============================================================================
// UPLI to TL Converter
// =============================================================================

// Converts UPLI Request channel to TL Uncompressed Request field
// Maps UPLI fields to TL fields according to spec
class UpliToTlConverter {
public:
  UpliToTlConverter() = default;

  // Convert UPLI Request to TL Uncompressed Request
  // Returns std::nullopt if request is invalid or unsupported
  [[nodiscard]] std::optional<tl::UncompressedRequestField> convert_request(
      const upli::UpliRequestFields& upli_req) const noexcept;

  // Convert UPLI Originator Data beats to TL Data half-flits
  // Each 64B UPLI beat becomes two 32B TL data half-flits
  [[nodiscard]] std::vector<tl::DataHalfFlit> convert_data_beats(
      const std::vector<upli::UpliOrigDataFields>& upli_data) const noexcept;

  // Statistics
  [[nodiscard]] std::size_t requests_converted() const noexcept {
    return stats_requests_converted_;
  }

  [[nodiscard]] std::size_t data_beats_converted() const noexcept {
    return stats_data_beats_converted_;
  }

  void reset_stats() noexcept {
    stats_requests_converted_ = 0;
    stats_data_beats_converted_ = 0;
  }

private:
  mutable std::size_t stats_requests_converted_{0};
  mutable std::size_t stats_data_beats_converted_{0};
};

// =============================================================================
// TL to UPLI Converter
// =============================================================================

// Converts TL Response fields to UPLI Response channels
class TlToUpliConverter {
public:
  TlToUpliConverter() = default;

  // Convert TL Uncompressed Response to UPLI Read Response
  // For read responses with data
  [[nodiscard]] upli::UpliRdRspFields convert_read_response(
      const tl::UncompressedResponseField& tl_rsp,
      const std::vector<std::array<std::byte, 64>>& data_beats) const noexcept;

  // Convert TL Uncompressed Response to UPLI Write Response
  // For write responses (no data)
  [[nodiscard]] upli::UpliWrRspFields convert_write_response(
      const tl::UncompressedResponseField& tl_rsp) const noexcept;

  // Convert TL Data half-flits back to UPLI data beats
  // Two 32B TL data half-flits combine into one 64B UPLI beat
  [[nodiscard]] std::vector<upli::UpliOrigDataFields> convert_data_half_flits(
      const std::vector<tl::DataHalfFlit>& tl_data) const noexcept;

  // Statistics
  [[nodiscard]] std::size_t responses_converted() const noexcept {
    return stats_responses_converted_;
  }

  [[nodiscard]] std::size_t data_beats_converted() const noexcept {
    return stats_data_beats_converted_;
  }

  void reset_stats() noexcept {
    stats_responses_converted_ = 0;
    stats_data_beats_converted_ = 0;
  }

private:
  mutable std::size_t stats_responses_converted_{0};
  mutable std::size_t stats_data_beats_converted_{0};
};

// =============================================================================
// UPLI-TL Interface Manager
// =============================================================================

// Manages the UPLI-TL interface boundary
// Handles conversion between UPLI beats and TL flits
// Per spec: Each TL endpoint has TWO UPLI interfaces (Port 0 and Port 1)
class UpliTlInterface {
public:
  UpliTlInterface() = default;

  // =========================================================================
  // UPLI → TL (Inbound from accelerator)
  // =========================================================================

  // Process incoming UPLI Request
  // Returns TL Request field if valid
  [[nodiscard]] std::optional<tl::UncompressedRequestField> process_upli_request(
      const upli::UpliRequestFields& upli_req) noexcept;

  // Process incoming UPLI Originator Data
  // Accumulates data beats and returns TL data half-flits when ready
  [[nodiscard]] std::vector<tl::DataHalfFlit> process_upli_data(
      const upli::UpliOrigDataFields& upli_data) noexcept;

  // =========================================================================
  // TL → UPLI (Outbound to accelerator)
  // =========================================================================

  // Process incoming TL Response and generate UPLI Read Response
  [[nodiscard]] upli::UpliRdRspFields generate_upli_read_response(
      const tl::UncompressedResponseField& tl_rsp,
      const std::vector<std::array<std::byte, 64>>& data_beats) noexcept;

  // Process incoming TL Response and generate UPLI Write Response
  [[nodiscard]] upli::UpliWrRspFields generate_upli_write_response(
      const tl::UncompressedResponseField& tl_rsp) noexcept;

  // =========================================================================
  // Port Management (Two UPLI interfaces per TL endpoint)
  // =========================================================================

  // Set active port ID for request routing (0 or 1)
  void set_port_id(std::uint8_t port_id) noexcept { current_port_id_ = port_id; }

  [[nodiscard]] std::uint8_t current_port_id() const noexcept { return current_port_id_; }

  // =========================================================================
  // Statistics
  // =========================================================================

  [[nodiscard]] std::size_t total_requests_processed() const noexcept {
    return stats_requests_processed_;
  }

  [[nodiscard]] std::size_t total_responses_generated() const noexcept {
    return stats_responses_generated_;
  }

  void reset() noexcept {
    upli_to_tl_.reset_stats();
    tl_to_upli_.reset_stats();
    pending_data_beats_.clear();
    current_port_id_ = 0;
    stats_requests_processed_ = 0;
    stats_responses_generated_ = 0;
  }

private:
  // Converters
  UpliToTlConverter upli_to_tl_;
  TlToUpliConverter tl_to_upli_;

  // Data beat accumulation for multi-beat requests
  std::vector<upli::UpliOrigDataFields> pending_data_beats_;

  // Current port ID (0 or 1)
  std::uint8_t current_port_id_{0};

  // Statistics
  std::size_t stats_requests_processed_{0};
  std::size_t stats_responses_generated_{0};
};

}  // namespace ualink::upli_tl
