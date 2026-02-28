#pragma once

#include <optional>
#include <vector>

#include "ualink/tl_half_flit.h"
#include "ualink/trace.h"

namespace ualink::tl {

// =============================================================================
// TL Flit Builder
// =============================================================================

// High-level builder for constructing TL flits from requests/responses
// Handles the complexity of control field packing and data sequencing
class TlFlitBuilder {
public:
  TlFlitBuilder() = default;

  // Build TL flits for a read request (no data)
  // Returns 1 flit: control + mandatory NOP
  [[nodiscard]] std::vector<TlFlitComplete> build_read_request(const UncompressedRequestField& req);

  // Build TL flits for a write request with data
  // Returns 1+ flits depending on data size
  // data_beats: vector of 64-byte data beats
  [[nodiscard]] std::vector<TlFlitComplete> build_write_request(
      const UncompressedRequestField& req,
      const std::vector<std::array<std::byte, 64>>& data_beats);

  // Build TL flits for a read response with data
  // Returns 1+ flits depending on data size
  [[nodiscard]] std::vector<TlFlitComplete> build_read_response(
      const UncompressedResponseField& rsp,
      const std::vector<std::array<std::byte, 64>>& data_beats);

  // Build TL flits for a write response (no data)
  // Returns 1 flit: control + mandatory NOP
  [[nodiscard]] std::vector<TlFlitComplete> build_write_response(
      const UncompressedResponseField& rsp);

  // Build TL flits for compressed read request (no data)
  [[nodiscard]] std::vector<TlFlitComplete> build_compressed_read_request(
      const CompressedRequestField& req);

  // Build TL flits for compressed write request with data
  [[nodiscard]] std::vector<TlFlitComplete> build_compressed_write_request(
      const CompressedRequestField& req, const std::vector<std::array<std::byte, 64>>& data_beats);

  // Build TL flits for a flow control update (NOP or credits)
  [[nodiscard]] std::vector<TlFlitComplete> build_flow_control(const FlowControlNopField& fc);

  // Build TL flits for mixed control fields
  // Automatically handles field packing and NOP insertion
  [[nodiscard]] std::vector<TlFlitComplete> build_mixed_control(
      const std::vector<ControlField>& fields);

private:
  HalfFlitSequencer sequencer_;

  // Convert 64-byte beats to 32-byte data half-flits
  [[nodiscard]] std::vector<DataHalfFlit> beats_to_half_flits(
      const std::vector<std::array<std::byte, 64>>& data_beats) const;

  // Create a control half-flit with a single field
  [[nodiscard]] ControlHalfFlit create_single_field_control(const ControlField& field) const;
};

}  // namespace ualink::tl
