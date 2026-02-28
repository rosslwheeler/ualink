#pragma once

#include <format>
#include <string>
#include <string_view>

#include "ualink/dl_flit.h"

namespace ualink::dl {

// Enum-to-string helpers for DL opcodes
// DL op field (3 bits): 0=explicit data, 1=ACK, 2=NAK, 3=replay request, etc.
[[nodiscard]] constexpr std::string_view dl_op_name(std::uint8_t op) noexcept {
  switch (op) {
    case 0:
      return "DATA";
    case 1:
      return "ACK";
    case 2:
      return "NAK";
    case 3:
      return "REPLAY_REQ";
    case 4:
      return "IDLE";
    case 5:
      return "INIT";
    case 6:
      return "INIT_ACK";
    case 7:
      return "RESERVED";
    default:
      return "UNKNOWN";
  }
}

// Compact single-line format (for Tracy/logs)
[[nodiscard]] inline std::string to_string(const ExplicitFlitHeaderFields& hdr) {
  return std::format(
      "DL_HDR op={} payload={} seq={}", dl_op_name(hdr.op), hdr.payload ? 1 : 0, hdr.flit_seq_no);
}

[[nodiscard]] inline std::string to_string(const CommandFlitHeaderFields& hdr) {
  return std::format("DL_CMD op={} payload={} ack_seq={} seq_lo={}",
                     dl_op_name(hdr.op),
                     hdr.payload ? 1 : 0,
                     hdr.ack_req_seq,
                     hdr.flit_seq_lo);
}

[[nodiscard]] inline std::string to_string(const SegmentHeaderFields& hdr) {
  return std::format("DL_SEG alt={} tl0={} msg0={} tl1={} msg1={}",
                     hdr.dl_alt_sector ? 1 : 0,
                     hdr.tl_flit0_present ? 1 : 0,
                     hdr.message0,
                     hdr.tl_flit1_present ? 1 : 0,
                     hdr.message1);
}

[[nodiscard]] inline std::string to_string(const DlFlit& flit) {
  auto header =
      deserialize_explicit_flit_header(std::span<const std::byte, 3>{flit.flit_header.data(), 3});
  std::size_t tl_count = 0;
  for (std::size_t seg_idx = 0; seg_idx < kDlSegmentCount; ++seg_idx) {
    auto seg_hdr = deserialize_segment_header(flit.segment_headers[seg_idx]);
    if (seg_hdr.tl_flit0_present) {
      ++tl_count;
    }
    if (seg_hdr.tl_flit1_present) {
      ++tl_count;
    }
  }
  return std::format(
      "DL_FLIT op={} seq={} tl_flits={}", dl_op_name(header.op), header.flit_seq_no, tl_count);
}

[[nodiscard]] inline std::string to_string(const TlFlit& flit) {
  return std::format("TL_FLIT msg_field={} data=[{} bytes]", flit.message_field, flit.data.size());
}

// Detailed multi-line format (for debugging)
[[nodiscard]] inline std::string display(const ExplicitFlitHeaderFields& hdr) {
  return std::format(
      "DL Explicit Flit Header:\n"
      "  op:          {} ({})\n"
      "  payload:     {}\n"
      "  flit_seq_no: {}",
      hdr.op,
      dl_op_name(hdr.op),
      hdr.payload ? "true" : "false",
      hdr.flit_seq_no);
}

[[nodiscard]] inline std::string display(const CommandFlitHeaderFields& hdr) {
  return std::format(
      "DL Command Flit Header:\n"
      "  op:          {} ({})\n"
      "  payload:     {}\n"
      "  ack_req_seq: {}\n"
      "  flit_seq_lo: {}",
      hdr.op,
      dl_op_name(hdr.op),
      hdr.payload ? "true" : "false",
      hdr.ack_req_seq,
      hdr.flit_seq_lo);
}

[[nodiscard]] inline std::string display(const SegmentHeaderFields& hdr) {
  return std::format(
      "DL Segment Header:\n"
      "  dl_alt_sector:   {}\n"
      "  tl_flit0_present: {}\n"
      "  message0:        {}\n"
      "  tl_flit1_present: {}\n"
      "  message1:        {}",
      hdr.dl_alt_sector ? "true" : "false",
      hdr.tl_flit0_present ? "true" : "false",
      hdr.message0,
      hdr.tl_flit1_present ? "true" : "false",
      hdr.message1);
}

[[nodiscard]] inline std::string display(const DlFlit& flit) {
  auto header =
      deserialize_explicit_flit_header(std::span<const std::byte, 3>{flit.flit_header.data(), 3});

  std::string result = std::format(
      "DL Flit:\n"
      "  Flit Header:\n"
      "    op:          {} ({})\n"
      "    payload:     {}\n"
      "    flit_seq_no: {}\n"
      "  Segment Headers:",
      header.op,
      dl_op_name(header.op),
      header.payload ? "true" : "false",
      header.flit_seq_no);

  for (std::size_t seg_idx = 0; seg_idx < kDlSegmentCount; ++seg_idx) {
    auto seg_hdr = deserialize_segment_header(flit.segment_headers[seg_idx]);
    result += std::format("\n    [{}] alt={} tl0={} msg0={} tl1={} msg1={}",
                          seg_idx,
                          seg_hdr.dl_alt_sector ? 1 : 0,
                          seg_hdr.tl_flit0_present ? 1 : 0,
                          seg_hdr.message0,
                          seg_hdr.tl_flit1_present ? 1 : 0,
                          seg_hdr.message1);
  }

  // CRC as hex
  result += std::format("\n  CRC: 0x{:02X}{:02X}{:02X}{:02X}",
                        static_cast<unsigned>(flit.crc[0]),
                        static_cast<unsigned>(flit.crc[1]),
                        static_cast<unsigned>(flit.crc[2]),
                        static_cast<unsigned>(flit.crc[3]));

  return result;
}

}  // namespace ualink::dl
