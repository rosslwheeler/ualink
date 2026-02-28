#include "ualink/upli_tl_interface.h"

#include <algorithm>

namespace ualink::upli_tl {

// =============================================================================
// UPLI to TL Converter Implementation
// =============================================================================

std::optional<tl::UncompressedRequestField> UpliToTlConverter::convert_request(
    const upli::UpliRequestFields& upli_req) const noexcept {
  // Validate request
  if (!upli_req.req_vld) {
    return std::nullopt;
  }

  tl::UncompressedRequestField tl_req;

  // Direct field mappings
  tl_req.cmd = upli_req.req_cmd;
  tl_req.vchan = upli_req.req_vc;
  tl_req.tag = upli_req.req_tag;
  tl_req.attr = upli_req.req_attr;
  tl_req.len = upli_req.req_len;
  tl_req.metadata = upli_req.req_meta_data;
  tl_req.addr = upli_req.req_addr;
  tl_req.srcaccid = upli_req.req_src_phys_acc_id;
  tl_req.dstaccid = upli_req.req_dst_phys_acc_id;
  tl_req.numbeats = upli_req.req_num_beats;

  // Default values for TL-specific fields
  tl_req.pool = false;   // Default to VC credit
  tl_req.asi = 0;        // Address Space Identifier (default)
  tl_req.cload = false;  // Cache load hint (default)
  tl_req.cway = 0;       // Cache way hint (default)

  stats_requests_converted_++;
  return tl_req;
}

std::vector<tl::DataHalfFlit> UpliToTlConverter::convert_data_beats(
    const std::vector<upli::UpliOrigDataFields>& upli_data) const noexcept {
  std::vector<tl::DataHalfFlit> tl_data;

  for (const auto& upli_beat : upli_data) {
    if (!upli_beat.orig_data_vld) {
      continue;
    }

    // Each 64B UPLI beat becomes two 32B TL data half-flits
    // Lower 32 bytes
    tl::DataHalfFlit lower;
    std::copy_n(upli_beat.data.begin(), 32, lower.data.begin());
    tl_data.push_back(lower);

    // Upper 32 bytes
    tl::DataHalfFlit upper;
    std::copy_n(upli_beat.data.begin() + 32, 32, upper.data.begin());
    tl_data.push_back(upper);

    stats_data_beats_converted_++;
  }

  return tl_data;
}

// =============================================================================
// TL to UPLI Converter Implementation
// =============================================================================

upli::UpliRdRspFields TlToUpliConverter::convert_read_response(
    const tl::UncompressedResponseField& tl_rsp,
    const std::vector<std::array<std::byte, 64>>& data_beats) const noexcept {
  upli::UpliRdRspFields upli_rsp;

  // Direct field mappings
  upli_rsp.rd_rsp_vld = true;
  upli_rsp.rd_rsp_port_id = 0;  // Set by caller based on routing
  upli_rsp.rd_rsp_tag = tl_rsp.tag;
  upli_rsp.rd_rsp_status = tl_rsp.status;
  upli_rsp.rd_rsp_vc = tl_rsp.vchan;
  upli_rsp.rd_rsp_pool = tl_rsp.pool;
  upli_rsp.rd_rsp_dst_phys_acc_id = tl_rsp.dstaccid;
  upli_rsp.rd_rsp_src_phys_acc_id = tl_rsp.srcaccid;
  upli_rsp.rd_rsp_data_error = false;  // TODO: Extract from TL poison indication
  upli_rsp.rd_rsp_auth_tag = 0;        // TODO: Extract from TL auth tags

  // Copy first data beat if available
  if (!data_beats.empty()) {
    std::copy(data_beats[0].begin(), data_beats[0].end(), upli_rsp.data.begin());
  }

  stats_responses_converted_++;
  return upli_rsp;
}

upli::UpliWrRspFields TlToUpliConverter::convert_write_response(
    const tl::UncompressedResponseField& tl_rsp) const noexcept {
  upli::UpliWrRspFields upli_rsp;

  // Direct field mappings
  upli_rsp.wr_rsp_vld = true;
  upli_rsp.wr_rsp_port_id = 0;  // Set by caller based on routing
  upli_rsp.wr_rsp_tag = tl_rsp.tag;
  upli_rsp.wr_rsp_status = tl_rsp.status;
  upli_rsp.wr_rsp_vc = tl_rsp.vchan;
  upli_rsp.wr_rsp_pool = tl_rsp.pool;
  upli_rsp.wr_rsp_dst_phys_acc_id = tl_rsp.dstaccid;
  upli_rsp.wr_rsp_src_phys_acc_id = tl_rsp.srcaccid;
  upli_rsp.wr_rsp_attr = 0;      // TODO: Map TL attributes
  upli_rsp.wr_rsp_auth_tag = 0;  // TODO: Extract from TL auth tags

  stats_responses_converted_++;
  return upli_rsp;
}

std::vector<upli::UpliOrigDataFields> TlToUpliConverter::convert_data_half_flits(
    const std::vector<tl::DataHalfFlit>& tl_data) const noexcept {
  std::vector<upli::UpliOrigDataFields> upli_data;

  // Two 32B TL data half-flits combine into one 64B UPLI beat
  for (std::size_t i = 0; i + 1 < tl_data.size(); i += 2) {
    upli::UpliOrigDataFields upli_beat;
    upli_beat.orig_data_vld = true;
    upli_beat.orig_data_port_id = 0;  // Set by caller
    upli_beat.orig_data_error = false;

    // Lower 32 bytes from first half-flit
    std::copy(tl_data[i].data.begin(), tl_data[i].data.end(), upli_beat.data.begin());

    // Upper 32 bytes from second half-flit
    std::copy(tl_data[i + 1].data.begin(), tl_data[i + 1].data.end(), upli_beat.data.begin() + 32);

    upli_data.push_back(upli_beat);
    stats_data_beats_converted_++;
  }

  return upli_data;
}

// =============================================================================
// UPLI-TL Interface Manager Implementation
// =============================================================================

std::optional<tl::UncompressedRequestField> UpliTlInterface::process_upli_request(
    const upli::UpliRequestFields& upli_req) noexcept {
  auto tl_req = upli_to_tl_.convert_request(upli_req);
  if (tl_req.has_value()) {
    stats_requests_processed_++;
  }
  return tl_req;
}

std::vector<tl::DataHalfFlit> UpliTlInterface::process_upli_data(
    const upli::UpliOrigDataFields& upli_data) noexcept {
  if (!upli_data.orig_data_vld) {
    return {};
  }

  // Accumulate data beat
  pending_data_beats_.push_back(upli_data);

  // Convert accumulated beats to TL data half-flits
  auto tl_data = upli_to_tl_.convert_data_beats(pending_data_beats_);

  // Clear accumulated beats after conversion
  pending_data_beats_.clear();

  return tl_data;
}

upli::UpliRdRspFields UpliTlInterface::generate_upli_read_response(
    const tl::UncompressedResponseField& tl_rsp,
    const std::vector<std::array<std::byte, 64>>& data_beats) noexcept {
  auto upli_rsp = tl_to_upli_.convert_read_response(tl_rsp, data_beats);
  upli_rsp.rd_rsp_port_id = current_port_id_;

  stats_responses_generated_++;
  return upli_rsp;
}

upli::UpliWrRspFields UpliTlInterface::generate_upli_write_response(
    const tl::UncompressedResponseField& tl_rsp) noexcept {
  auto upli_rsp = tl_to_upli_.convert_write_response(tl_rsp);
  upli_rsp.wr_rsp_port_id = current_port_id_;

  stats_responses_generated_++;
  return upli_rsp;
}

}  // namespace ualink::upli_tl
