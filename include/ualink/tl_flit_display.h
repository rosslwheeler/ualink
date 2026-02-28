#pragma once

#include <format>
#include <string>
#include <string_view>

#include "ualink/tl_flit.h"

namespace ualink::tl {

// Enum-to-string helpers
[[nodiscard]] constexpr std::string_view opcode_name(TlOpcode op) noexcept {
  switch (op) {
    case TlOpcode::kReadRequest:
      return "READ_REQ";
    case TlOpcode::kReadResponse:
      return "READ_RSP";
    case TlOpcode::kWriteRequest:
      return "WRITE_REQ";
    case TlOpcode::kWriteCompletion:
      return "WRITE_COMP";
    case TlOpcode::kMessage:
      return "MESSAGE";
    case TlOpcode::kAtomicRequest:
      return "ATOMIC_REQ";
    case TlOpcode::kAtomicResponse:
      return "ATOMIC_RSP";
    case TlOpcode::kReserved:
      return "RESERVED";
  }
  return "UNKNOWN";
}

[[nodiscard]] constexpr std::string_view message_type_name(TlMessageType type) noexcept {
  switch (type) {
    case TlMessageType::kNone:
      return "NONE";
    case TlMessageType::kStart:
      return "START";
    case TlMessageType::kContinue:
      return "CONTINUE";
    case TlMessageType::kEnd:
      return "END";
  }
  return "UNKNOWN";
}

[[nodiscard]] constexpr std::string_view status_name(std::uint8_t status) noexcept {
  switch (status) {
    case 0:
      return "OK";
    case 1:
      return "ERROR";
    case 2:
      return "RETRY";
    case 3:
      return "TIMEOUT";
    default:
      return "UNKNOWN";
  }
}

// Compact single-line format (for Tracy/logs)
[[nodiscard]] inline std::string to_string(const TlRequestHeader& hdr) {
  return std::format("TL_REQ op={} tag={} addr=0x{:X} size={} half={}",
                     opcode_name(hdr.opcode),
                     hdr.tag,
                     hdr.address,
                     hdr.size,
                     hdr.half_flit ? 1 : 0);
}

[[nodiscard]] inline std::string to_string(const TlResponseHeader& hdr) {
  return std::format("TL_RSP op={} tag={} status={} data_valid={}",
                     opcode_name(hdr.opcode),
                     hdr.tag,
                     status_name(hdr.status),
                     hdr.data_valid ? 1 : 0);
}

[[nodiscard]] inline std::string to_string(const TlReadRequest& req) {
  return std::format("TL_READ_REQ tag={} addr=0x{:X} size={}",
                     req.header.tag,
                     req.header.address,
                     req.header.size);
}

[[nodiscard]] inline std::string to_string(const TlReadResponse& rsp) {
  return std::format("TL_READ_RSP tag={} status={} data_valid={}",
                     rsp.header.tag,
                     status_name(rsp.header.status),
                     rsp.header.data_valid ? 1 : 0);
}

[[nodiscard]] inline std::string to_string(const TlWriteRequest& req) {
  return std::format("TL_WRITE_REQ tag={} addr=0x{:X} size={}",
                     req.header.tag,
                     req.header.address,
                     req.header.size);
}

[[nodiscard]] inline std::string to_string(const TlWriteCompletion& comp) {
  return std::format(
      "TL_WRITE_COMP tag={} status={}", comp.header.tag, status_name(comp.header.status));
}

// Detailed multi-line format (for debugging)
[[nodiscard]] inline std::string display(const TlRequestHeader& hdr) {
  return std::format(
      "TL Request Header:\n"
      "  opcode:    {} ({})\n"
      "  half_flit: {}\n"
      "  size:      {}\n"
      "  tag:       {}\n"
      "  address:   0x{:010X}",
      static_cast<int>(hdr.opcode),
      opcode_name(hdr.opcode),
      hdr.half_flit ? "true" : "false",
      hdr.size,
      hdr.tag,
      hdr.address);
}

[[nodiscard]] inline std::string display(const TlResponseHeader& hdr) {
  return std::format(
      "TL Response Header:\n"
      "  opcode:     {} ({})\n"
      "  half_flit:  {}\n"
      "  status:     {} ({})\n"
      "  tag:        {}\n"
      "  data_valid: {}",
      static_cast<int>(hdr.opcode),
      opcode_name(hdr.opcode),
      hdr.half_flit ? "true" : "false",
      hdr.status,
      status_name(hdr.status),
      hdr.tag,
      hdr.data_valid ? "true" : "false");
}

[[nodiscard]] inline std::string display(const TlReadRequest& req) {
  return std::format(
      "TL Read Request:\n"
      "{}\n"
      "  payload: (none)",
      display(req.header));
}

[[nodiscard]] inline std::string display(const TlReadResponse& rsp) {
  return std::format(
      "TL Read Response:\n"
      "{}\n"
      "  data: [{} bytes]",
      display(rsp.header),
      rsp.data.size());
}

[[nodiscard]] inline std::string display(const TlWriteRequest& req) {
  return std::format(
      "TL Write Request:\n"
      "{}\n"
      "  data: [{} bytes]",
      display(req.header),
      req.data.size());
}

[[nodiscard]] inline std::string display(const TlWriteCompletion& comp) {
  return std::format(
      "TL Write Completion:\n"
      "{}",
      display(comp.header));
}

}  // namespace ualink::tl
