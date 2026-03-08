#pragma once

#include <format>
#include <string>
#include <string_view>

#include "ualink/upli_message.h"

namespace ualink::upli {

// Enum-to-string helpers
[[nodiscard]] constexpr std::string_view opcode_name(UpliOpcode op) noexcept {
  switch (op) {
    case UpliOpcode::kReadRequest:
      return "READ_REQ";
    case UpliOpcode::kReadResponse:
      return "READ_RSP";
    case UpliOpcode::kWriteRequest:
      return "WRITE_REQ";
    case UpliOpcode::kWriteCompletion:
      return "WRITE_COMP";
    case UpliOpcode::kMessage:
      return "MESSAGE";
    case UpliOpcode::kAtomicRequest:
      return "ATOMIC_REQ";
    case UpliOpcode::kAtomicResponse:
      return "ATOMIC_RSP";
    case UpliOpcode::kReserved:
      return "RESERVED";
  }
  return "UNKNOWN";
}

[[nodiscard]] constexpr std::string_view priority_name(UpliPriority prio) noexcept {
  switch (prio) {
    case UpliPriority::kLow:
      return "LOW";
    case UpliPriority::kMedium:
      return "MEDIUM";
    case UpliPriority::kHigh:
      return "HIGH";
    case UpliPriority::kCritical:
      return "CRITICAL";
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
[[nodiscard]] inline std::string to_string(const UpliMessageHeader& hdr) {
  return std::format("UPLI_MSG op={} prio={} vc={} tag={} addr=0x{:X} size={}",
                     opcode_name(hdr.opcode),
                     priority_name(hdr.priority),
                     hdr.vc,
                     hdr.tag,
                     hdr.address,
                     hdr.size);
}

[[nodiscard]] inline std::string to_string(const UpliResponseHeader& hdr) {
  return std::format("UPLI_RSP op={} prio={} vc={} tag={} status={} data_valid={}",
                     opcode_name(hdr.opcode),
                     priority_name(hdr.priority),
                     hdr.vc,
                     hdr.tag,
                     status_name(hdr.status),
                     hdr.data_valid ? 1 : 0);
}

[[nodiscard]] inline std::string to_string(const UpliReadRequest& req) {
  return std::format("UPLI_READ_REQ tag={} addr=0x{:X} size={} vc={}",
                     req.header.tag,
                     req.header.address,
                     req.header.size,
                     req.header.vc);
}

[[nodiscard]] inline std::string to_string(const UpliReadResponse& rsp) {
  return std::format("UPLI_READ_RSP tag={} status={} data_valid={}",
                     rsp.header.tag,
                     status_name(rsp.header.status),
                     rsp.header.data_valid ? 1 : 0);
}

[[nodiscard]] inline std::string to_string(const UpliWriteRequest& req) {
  return std::format("UPLI_WRITE_REQ tag={} addr=0x{:X} size={} vc={}",
                     req.header.tag,
                     req.header.address,
                     req.header.size,
                     req.header.vc);
}

[[nodiscard]] inline std::string to_string(const UpliWriteCompletion& comp) {
  return std::format(
      "UPLI_WRITE_COMP tag={} status={}", comp.header.tag, status_name(comp.header.status));
}

// Detailed multi-line format (for debugging)
[[nodiscard]] inline std::string display(const UpliMessageHeader& hdr) {
  return std::format(
      "UPLI Message Header:\n"
      "  opcode:   {} ({})\n"
      "  priority: {} ({})\n"
      "  vc:       {}\n"
      "  size:     {}\n"
      "  tag:      {}\n"
      "  address:  0x{:010X}",
      static_cast<int>(hdr.opcode),
      opcode_name(hdr.opcode),
      static_cast<int>(hdr.priority),
      priority_name(hdr.priority),
      hdr.vc,
      hdr.size,
      hdr.tag,
      hdr.address);
}

[[nodiscard]] inline std::string display(const UpliResponseHeader& hdr) {
  return std::format(
      "UPLI Response Header:\n"
      "  opcode:     {} ({})\n"
      "  priority:   {} ({})\n"
      "  vc:         {}\n"
      "  status:     {} ({})\n"
      "  tag:        {}\n"
      "  data_valid: {}",
      static_cast<int>(hdr.opcode),
      opcode_name(hdr.opcode),
      static_cast<int>(hdr.priority),
      priority_name(hdr.priority),
      hdr.vc,
      hdr.status,
      status_name(hdr.status),
      hdr.tag,
      hdr.data_valid ? "true" : "false");
}

[[nodiscard]] inline std::string display(const UpliReadRequest& req) {
  return std::format(
      "UPLI Read Request:\n"
      "{}",
      display(req.header));
}

[[nodiscard]] inline std::string display(const UpliReadResponse& rsp) {
  return std::format(
      "UPLI Read Response:\n"
      "{}\n"
      "  data: [{} bytes]",
      display(rsp.header),
      rsp.data.size());
}

[[nodiscard]] inline std::string display(const UpliWriteRequest& req) {
  return std::format(
      "UPLI Write Request:\n"
      "{}\n"
      "  data: [{} bytes]",
      display(req.header),
      req.data.size());
}

[[nodiscard]] inline std::string display(const UpliWriteCompletion& comp) {
  return std::format(
      "UPLI Write Completion:\n"
      "{}",
      display(comp.header));
}

}  // namespace ualink::upli
