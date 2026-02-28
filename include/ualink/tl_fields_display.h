#pragma once

#include <format>
#include <string>
#include <string_view>

#include "ualink/tl_fields.h"

namespace ualink::tl {

// Enum-to-string helpers
[[nodiscard]] constexpr std::string_view field_type_name(TlFieldType ftype) noexcept {
  switch (ftype) {
    case TlFieldType::kFlowControlNop:
      return "FC_NOP";
    case TlFieldType::kUncompressedRequest:
      return "UNCOMP_REQ";
    case TlFieldType::kUncompressedResponse:
      return "UNCOMP_RSP";
    case TlFieldType::kCompressedRequest:
      return "COMP_REQ";
    case TlFieldType::kCompressedResponseSingleBeatRead:
      return "COMP_RSP_SINGLE";
    case TlFieldType::kCompressedResponseWriteOrMultiBeatRead:
      return "COMP_RSP_MULTI";
  }
  return "UNKNOWN";
}

// Compact single-line formats (for Tracy/logs)
[[nodiscard]] inline std::string to_string(const UncompressedRequestField& f) {
  return std::format(
      "TL_UNCOMP_REQ cmd={} tag={} addr=0x{:X} len={} vc={}", f.cmd, f.tag, f.addr, f.len, f.vchan);
}

[[nodiscard]] inline std::string to_string(const UncompressedResponseField& f) {
  return std::format("TL_UNCOMP_RSP tag={} status={} len={} vc={} rd_wr={} last={}",
                     f.tag,
                     f.status,
                     f.len,
                     f.vchan,
                     f.rd_wr ? 1 : 0,
                     f.last ? 1 : 0);
}

[[nodiscard]] inline std::string to_string(const CompressedRequestField& f) {
  return std::format(
      "TL_COMP_REQ cmd={} tag={} addr=0x{:X} len={} vc={}", f.cmd, f.tag, f.addr, f.len, f.vchan);
}

[[nodiscard]] inline std::string to_string(const CompressedSingleBeatReadResponseField& f) {
  return std::format("TL_COMP_RSP_SINGLE tag={} vc={} offset={} last={}",
                     f.tag,
                     f.vchan,
                     f.offset,
                     f.last ? 1 : 0);
}

[[nodiscard]] inline std::string to_string(const CompressedWriteOrMultiBeatReadResponseField& f) {
  return std::format(
      "TL_COMP_RSP_MULTI tag={} vc={} len={} rd_wr={}", f.tag, f.vchan, f.len, f.rd_wr ? 1 : 0);
}

[[nodiscard]] inline std::string to_string(const FlowControlNopField& f) {
  return std::format("TL_FC_NOP req_cmd={} rsp_cmd={} req_data={} rsp_data={}",
                     f.req_cmd,
                     f.rsp_cmd,
                     f.req_data,
                     f.rsp_data);
}

// Detailed multi-line formats (for debugging)
[[nodiscard]] inline std::string display(const UncompressedRequestField& f) {
  return std::format(
      "Uncompressed Request Field:\n"
      "  cmd:      {}\n"
      "  vchan:    {}\n"
      "  asi:      {}\n"
      "  tag:      {}\n"
      "  pool:     {}\n"
      "  attr:     0x{:02X}\n"
      "  len:      {}\n"
      "  metadata: 0x{:02X}\n"
      "  addr:     0x{:014X}\n"
      "  srcaccid: {}\n"
      "  dstaccid: {}\n"
      "  cload:    {}\n"
      "  cway:     {}\n"
      "  numbeats: {}",
      f.cmd,
      f.vchan,
      f.asi,
      f.tag,
      f.pool ? "true" : "false",
      f.attr,
      f.len,
      f.metadata,
      f.addr,
      f.srcaccid,
      f.dstaccid,
      f.cload ? "true" : "false",
      f.cway,
      f.numbeats);
}

[[nodiscard]] inline std::string display(const UncompressedResponseField& f) {
  return std::format(
      "Uncompressed Response Field:\n"
      "  vchan:    {}\n"
      "  tag:      {}\n"
      "  pool:     {}\n"
      "  len:      {}\n"
      "  offset:   {}\n"
      "  status:   {}\n"
      "  rd_wr:    {}\n"
      "  last:     {}\n"
      "  srcaccid: {}\n"
      "  dstaccid: {}",
      f.vchan,
      f.tag,
      f.pool ? "true" : "false",
      f.len,
      f.offset,
      f.status,
      f.rd_wr ? "true" : "false",
      f.last ? "true" : "false",
      f.srcaccid,
      f.dstaccid);
}

[[nodiscard]] inline std::string display(const CompressedRequestField& f) {
  return std::format(
      "Compressed Request Field:\n"
      "  cmd:      {}\n"
      "  vchan:    {}\n"
      "  asi:      {}\n"
      "  tag:      {}\n"
      "  pool:     {}\n"
      "  len:      {}\n"
      "  metadata: {}\n"
      "  addr:     0x{:04X}\n"
      "  srcaccid: {}\n"
      "  dstaccid: {}\n"
      "  cway:     {}",
      f.cmd,
      f.vchan,
      f.asi,
      f.tag,
      f.pool ? "true" : "false",
      f.len,
      f.metadata,
      f.addr,
      f.srcaccid,
      f.dstaccid,
      f.cway);
}

[[nodiscard]] inline std::string display(const CompressedSingleBeatReadResponseField& f) {
  return std::format(
      "Compressed Single Beat Read Response Field:\n"
      "  vchan:    {}\n"
      "  tag:      {}\n"
      "  pool:     {}\n"
      "  dstaccid: {}\n"
      "  offset:   {}\n"
      "  last:     {}",
      f.vchan,
      f.tag,
      f.pool ? "true" : "false",
      f.dstaccid,
      f.offset,
      f.last ? "true" : "false");
}

[[nodiscard]] inline std::string display(const CompressedWriteOrMultiBeatReadResponseField& f) {
  return std::format(
      "Compressed Write/Multi-Beat Read Response Field:\n"
      "  vchan:    {}\n"
      "  tag:      {}\n"
      "  pool:     {}\n"
      "  dstaccid: {}\n"
      "  len:      {}\n"
      "  rd_wr:    {}",
      f.vchan,
      f.tag,
      f.pool ? "true" : "false",
      f.dstaccid,
      f.len,
      f.rd_wr ? "true" : "false");
}

[[nodiscard]] inline std::string display(const FlowControlNopField& f) {
  return std::format(
      "Flow Control NOP Field:\n"
      "  req_cmd:  {}\n"
      "  rsp_cmd:  {}\n"
      "  req_data: {}\n"
      "  rsp_data: {}",
      f.req_cmd,
      f.rsp_cmd,
      f.req_data,
      f.rsp_data);
}

}  // namespace ualink::tl
