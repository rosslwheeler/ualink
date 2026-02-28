#pragma once

#include <format>
#include <string>
#include <string_view>

#include "ualink/dl_messages.h"

namespace ualink::dl {

// Enum-to-string helpers
[[nodiscard]] constexpr std::string_view message_class_name(DlMessageClass mclass) noexcept {
  switch (mclass) {
    case DlMessageClass::kBasic:
      return "BASIC";
    case DlMessageClass::kUart:
      return "UART";
    case DlMessageClass::kControl:
      return "CONTROL";
  }
  return "UNKNOWN";
}

[[nodiscard]] constexpr std::string_view basic_message_type_name(
    DlBasicMessageType mtype) noexcept {
  switch (mtype) {
    case DlBasicMessageType::kNoOp:
      return "NO_OP";
    case DlBasicMessageType::kTlRateNotification:
      return "TL_RATE";
    case DlBasicMessageType::kDeviceIdRequest:
      return "DEVICE_ID";
    case DlBasicMessageType::kPortNumberRequestResponse:
      return "PORT_NUMBER";
  }
  return "UNKNOWN";
}

[[nodiscard]] constexpr std::string_view uart_message_type_name(DlUartMessageType mtype) noexcept {
  switch (mtype) {
    case DlUartMessageType::kStreamTransportMessage:
      return "STREAM_TRANSPORT";
    case DlUartMessageType::kStreamCreditUpdate:
      return "STREAM_CREDIT";
    case DlUartMessageType::kStreamResetRequest:
      return "STREAM_RESET_REQ";
    case DlUartMessageType::kStreamResetResponse:
      return "STREAM_RESET_RSP";
  }
  return "UNKNOWN";
}

[[nodiscard]] constexpr std::string_view control_message_type_name(
    DlControlMessageType mtype) noexcept {
  switch (mtype) {
    case DlControlMessageType::kChannelOnlineOfflineNegotiation:
      return "CHANNEL_NEGOTIATION";
  }
  return "UNKNOWN";
}

// Compact single-line formats (for Tracy/logs)
[[nodiscard]] inline std::string to_string(const DlMsgCommon& common) {
  return std::format("DL_MSG mclass={} mtype={}", common.mclass, common.mtype);
}

[[nodiscard]] inline std::string to_string(const UartStreamResetRequest& msg) {
  return std::format("DL_UART_RESET_REQ stream={} all={}", msg.stream_id, msg.all_streams ? 1 : 0);
}

[[nodiscard]] inline std::string to_string(const UartStreamResetResponse& msg) {
  return std::format("DL_UART_RESET_RSP stream={} all={} status={}",
                     msg.stream_id,
                     msg.all_streams ? 1 : 0,
                     msg.status);
}

[[nodiscard]] inline std::string to_string(const UartStreamTransportMessage& msg) {
  return std::format(
      "DL_UART_TRANSPORT stream={} payload_dwords={}", msg.stream_id, msg.payload_dwords.size());
}

[[nodiscard]] inline std::string to_string(const UartStreamCreditUpdate& msg) {
  return std::format("DL_UART_CREDIT stream={} data_fc_seq={}", msg.stream_id, msg.data_fc_seq);
}

[[nodiscard]] inline std::string to_string(const TlRateNotification& msg) {
  return std::format("DL_TL_RATE rate={} ack={}", msg.rate, msg.ack ? 1 : 0);
}

[[nodiscard]] inline std::string to_string(const DeviceIdMessage& msg) {
  return std::format("DL_DEVICE_ID valid={} type={} id={} ack={}",
                     msg.valid ? 1 : 0,
                     msg.type,
                     msg.id,
                     msg.ack ? 1 : 0);
}

[[nodiscard]] inline std::string to_string(const PortIdMessage& msg) {
  return std::format(
      "DL_PORT_ID valid={} port={} ack={}", msg.valid ? 1 : 0, msg.port_number, msg.ack ? 1 : 0);
}

[[nodiscard]] inline std::string to_string(const NoOpMessage& msg) {
  (void) msg;
  return "DL_NO_OP";
}

[[nodiscard]] inline std::string to_string(const ChannelNegotiation& msg) {
  return std::format("DL_CHANNEL_NEG target={} cmd={} rsp={}",
                     msg.channel_target,
                     msg.channel_command,
                     msg.channel_response);
}

[[nodiscard]] inline std::string to_string(const VendorDefinedPacketTypeLength& msg) {
  return std::format(
      "DL_VENDOR vendor_id=0x{:04X} type={} len={}", msg.vendor_id, msg.type, msg.length);
}

// Detailed multi-line formats (for debugging)
[[nodiscard]] inline std::string display(const DlMsgCommon& common) {
  return std::format(
      "DL Message Common:\n"
      "  mclass: {}\n"
      "  mtype:  {}",
      common.mclass,
      common.mtype);
}

[[nodiscard]] inline std::string display(const UartStreamResetRequest& msg) {
  return std::format(
      "UART Stream Reset Request:\n"
      "  stream_id:   {}\n"
      "  all_streams: {}",
      msg.stream_id,
      msg.all_streams ? "true" : "false");
}

[[nodiscard]] inline std::string display(const UartStreamResetResponse& msg) {
  return std::format(
      "UART Stream Reset Response:\n"
      "  stream_id:   {}\n"
      "  all_streams: {}\n"
      "  status:      {}",
      msg.stream_id,
      msg.all_streams ? "true" : "false",
      msg.status);
}

[[nodiscard]] inline std::string display(const UartStreamTransportMessage& msg) {
  return std::format(
      "UART Stream Transport Message:\n"
      "  stream_id:      {}\n"
      "  payload_dwords: {}",
      msg.stream_id,
      msg.payload_dwords.size());
}

[[nodiscard]] inline std::string display(const UartStreamCreditUpdate& msg) {
  return std::format(
      "UART Stream Credit Update:\n"
      "  stream_id:   {}\n"
      "  data_fc_seq: {}",
      msg.stream_id,
      msg.data_fc_seq);
}

[[nodiscard]] inline std::string display(const TlRateNotification& msg) {
  return std::format(
      "TL Rate Notification:\n"
      "  rate: {}\n"
      "  ack:  {}",
      msg.rate,
      msg.ack ? "true" : "false");
}

[[nodiscard]] inline std::string display(const DeviceIdMessage& msg) {
  return std::format(
      "Device ID Message:\n"
      "  valid: {}\n"
      "  type:  {}\n"
      "  id:    {}\n"
      "  ack:   {}",
      msg.valid ? "true" : "false",
      msg.type,
      msg.id,
      msg.ack ? "true" : "false");
}

[[nodiscard]] inline std::string display(const PortIdMessage& msg) {
  return std::format(
      "Port ID Message:\n"
      "  valid:       {}\n"
      "  port_number: {}\n"
      "  ack:         {}",
      msg.valid ? "true" : "false",
      msg.port_number,
      msg.ack ? "true" : "false");
}

[[nodiscard]] inline std::string display(const NoOpMessage& msg) {
  (void) msg;
  return "No-Op Message (no fields)";
}

[[nodiscard]] inline std::string display(const ChannelNegotiation& msg) {
  return std::format(
      "Channel Negotiation:\n"
      "  channel_target:   {}\n"
      "  channel_command:  {}\n"
      "  channel_response: {}",
      msg.channel_target,
      msg.channel_command,
      msg.channel_response);
}

[[nodiscard]] inline std::string display(const VendorDefinedPacketTypeLength& msg) {
  return std::format(
      "Vendor Defined Packet Type/Length:\n"
      "  vendor_id: 0x{:04X}\n"
      "  type:      {}\n"
      "  length:    {}",
      msg.vendor_id,
      msg.type,
      msg.length);
}

}  // namespace ualink::dl
