#include "ualink/dl_messages.h"

#include <array>
#include <cassert>
#include <cstdint>
#include <vector>

#include "ualink/trace.h"

using namespace ualink::dl;

int main() {
  UALINK_TRACE_SCOPED(__func__);

  {
    UartStreamResetRequest msg{};
    msg.all_streams = true;
    msg.stream_id = 0;
    msg.common = make_common(DlUartMessageType::kStreamResetRequest);

    const auto bytes = serialize_uart_stream_reset_request(msg);

    bit_fields::NetworkBitReader r(bytes);
    const auto parsed = r.deserialize(kUartStreamResetRequestFormat);
    const std::array<bit_fields::ExpectedField, 7> expected{{
        {"_reserved_hi", 0U},
        {"all_streams", 1U},
        {"stream_id", msg.stream_id},
        {"mtype", msg.common.mtype},
        {"mclass", msg.common.mclass},
        {"_reserved", 0U},
        {"compressed", 0U},
    }};
    r.assert_expected(parsed, expected);

    const auto roundtrip = deserialize_uart_stream_reset_request(bytes);
    assert(roundtrip.has_value());
    assert(roundtrip->all_streams == msg.all_streams);
    assert(roundtrip->stream_id == msg.stream_id);
    assert(roundtrip->common.mtype == msg.common.mtype);
    assert(roundtrip->common.mclass == msg.common.mclass);
  }

  {
    UartStreamResetResponse msg{};
    msg.status = 0x6;
    msg.all_streams = false;
    msg.stream_id = 0;
    msg.common = make_common(DlUartMessageType::kStreamResetResponse);

    const auto bytes = serialize_uart_stream_reset_response(msg);

    bit_fields::NetworkBitReader r(bytes);
    const auto parsed = r.deserialize(kUartStreamResetResponseFormat);
    const std::array<bit_fields::ExpectedField, 8> expected{{
        {"_reserved_hi", 0U},
        {"status", msg.status},
        {"all_streams", 0U},
        {"stream_id", msg.stream_id},
        {"mtype", msg.common.mtype},
        {"mclass", msg.common.mclass},
        {"_reserved", 0U},
        {"compressed", 0U},
    }};
    r.assert_expected(parsed, expected);

    const auto roundtrip = deserialize_uart_stream_reset_response(bytes);
    assert(roundtrip.has_value());
    assert(roundtrip->status == msg.status);
    assert(roundtrip->all_streams == msg.all_streams);
    assert(roundtrip->stream_id == msg.stream_id);
    assert(roundtrip->common.mtype == msg.common.mtype);
    assert(roundtrip->common.mclass == msg.common.mclass);
  }

  {
    UartStreamCreditUpdate msg{};
    msg.data_fc_seq = 0xAAA;
    msg.stream_id = 0;
    msg.common = make_common(DlUartMessageType::kStreamCreditUpdate);

    const auto bytes = serialize_uart_stream_credit_update(msg);

    bit_fields::NetworkBitReader r(bytes);
    const auto parsed = r.deserialize(kUartStreamCreditUpdateFormat);
    const std::array<bit_fields::ExpectedField, 7> expected{{
        {"data_fc_seq", msg.data_fc_seq},
        {"_reserved_hi", 0U},
        {"stream_id", msg.stream_id},
        {"mtype", msg.common.mtype},
        {"mclass", msg.common.mclass},
        {"_reserved", 0U},
        {"compressed", 0U},
    }};
    r.assert_expected(parsed, expected);

    const auto roundtrip = deserialize_uart_stream_credit_update(bytes);
    assert(roundtrip.has_value());
    assert(roundtrip->data_fc_seq == msg.data_fc_seq);
    assert(roundtrip->stream_id == msg.stream_id);
    assert(roundtrip->common.mtype == msg.common.mtype);
    assert(roundtrip->common.mclass == msg.common.mclass);
  }

  {
    UartStreamTransportMessage msg{};
    msg.stream_id = 0;
    msg.common = make_common(DlUartMessageType::kStreamTransportMessage);
    msg.payload_dwords = {0x11223344U, 0xAABBCCDDU};

    const auto bytes = serialize_uart_stream_transport_message(msg);
    assert(bytes.size() == 12);

    // Verify DW0 header bits.
    std::array<std::byte, 4> dw0{};
    for (std::size_t i = 0; i < 4; ++i) {
      dw0[i] = bytes[i];
    }

    bit_fields::NetworkBitReader r(dw0);
    const auto parsed = r.deserialize(kUartStreamTransportHeaderFormat);
    const std::array<bit_fields::ExpectedField, 7> expected{{
        {"length", 1U},
        {"_reserved_hi", 0U},
        {"stream_id", msg.stream_id},
        {"mtype", msg.common.mtype},
        {"mclass", msg.common.mclass},
        {"_reserved", 0U},
        {"compressed", 0U},
    }};
    r.assert_expected(parsed, expected);

    const auto roundtrip = deserialize_uart_stream_transport_message(bytes);
    assert(roundtrip.has_value());
    assert(roundtrip->stream_id == msg.stream_id);
    assert(roundtrip->common.mtype == msg.common.mtype);
    assert(roundtrip->common.mclass == msg.common.mclass);
    assert(roundtrip->payload_dwords == msg.payload_dwords);
  }

  {
    TlRateNotification msg{};
    msg.rate = 0x4321;
    msg.ack = true;
    msg.common = make_common(DlBasicMessageType::kTlRateNotification);

    const auto bytes = serialize_tl_rate_notification(msg);

    bit_fields::NetworkBitReader r(bytes);
    const auto parsed = r.deserialize(kTlRateNotificationFormat);
    const std::array<bit_fields::ExpectedField, 8> expected{{
        {"rate", msg.rate},
        {"_reserved0", 0U},
        {"ack", 1U},
        {"_reserved1", 0U},
        {"mtype", msg.common.mtype},
        {"mclass", msg.common.mclass},
        {"_reserved2", 0U},
        {"compressed", 0U},
    }};
    r.assert_expected(parsed, expected);

    const auto roundtrip = deserialize_tl_rate_notification(bytes);
    assert(roundtrip.has_value());
    assert(roundtrip->rate == msg.rate);
    assert(roundtrip->ack == msg.ack);
    assert(roundtrip->common.mtype == msg.common.mtype);
    assert(roundtrip->common.mclass == msg.common.mclass);
  }

  {
    VendorDefinedPacketTypeLength msg{};
    msg.vendor_id = 0xBEEF;
    msg.type = 0x12;
    msg.length = 0x34;

    const auto bytes = serialize_vendor_defined_packet_type_length(msg);

    bit_fields::NetworkBitReader r(bytes);
    const auto parsed = r.deserialize(kVendorDefinedPacketTypeLengthFormat);
    const std::array<bit_fields::ExpectedField, 3> expected{{
        {"vendor_id", msg.vendor_id},
        {"type", msg.type},
        {"length", msg.length},
    }};
    r.assert_expected(parsed, expected);

    const auto roundtrip = deserialize_vendor_defined_packet_type_length(bytes);
    assert(roundtrip.vendor_id == msg.vendor_id);
    assert(roundtrip.type == msg.type);
    assert(roundtrip.length == msg.length);
  }

  // Test compressed bit rejection for deserialize functions
  {
    std::array<std::byte, 4> bytes{};
    bytes[3] = std::byte{0x01};  // Set compressed bit

    // All deserialize functions should return nullopt for compressed=1
    assert(!deserialize_uart_stream_reset_request(bytes).has_value());
    assert(!deserialize_uart_stream_reset_response(bytes).has_value());
    assert(!deserialize_uart_stream_credit_update(bytes).has_value());
    assert(!deserialize_tl_rate_notification(bytes).has_value());
    assert(!deserialize_device_id_message(bytes).has_value());
    assert(!deserialize_port_id_message(bytes).has_value());
    assert(!deserialize_no_op_message(bytes).has_value());
    assert(!deserialize_channel_negotiation(bytes).has_value());
  }

  // Test UART stream transport with compressed bit
  {
    std::vector<std::byte> bytes(8);
    bytes[3] = std::byte{0x01};  // Set compressed bit
    assert(!deserialize_uart_stream_transport_message(bytes).has_value());
  }

  // Test UART stream transport edge cases
  {
    // Too small buffer
    std::vector<std::byte> small(4);
    assert(!deserialize_uart_stream_transport_message(small).has_value());

    // Non-aligned size
    std::vector<std::byte> unaligned(9);
    assert(!deserialize_uart_stream_transport_message(unaligned).has_value());

    // Insufficient payload bytes
    std::vector<std::byte> insufficient(8);
    insufficient[0] = std::byte{0x10};  // length=1 (2 payload dwords needed = 8 more bytes)
    assert(!deserialize_uart_stream_transport_message(insufficient).has_value());
  }

  // Test DeviceIdMessage round-trip
  {
    DeviceIdMessage msg{};
    msg.valid = true;
    msg.type = 0x02;
    msg.id = 0x123;
    msg.ack = true;
    msg.common = make_common(DlBasicMessageType::kDeviceIdRequest);

    const auto bytes = serialize_device_id_message(msg);

    const auto roundtrip = deserialize_device_id_message(bytes);
    assert(roundtrip.has_value());
    assert(roundtrip->valid == msg.valid);
    assert(roundtrip->type == msg.type);
    assert(roundtrip->id == msg.id);
    assert(roundtrip->ack == msg.ack);
  }

  // Test PortIdMessage round-trip
  {
    PortIdMessage msg{};
    msg.valid = true;
    msg.port_number = 0x456;
    msg.ack = false;
    msg.common = make_common(DlBasicMessageType::kPortNumberRequestResponse);

    const auto bytes = serialize_port_id_message(msg);

    const auto roundtrip = deserialize_port_id_message(bytes);
    assert(roundtrip.has_value());
    assert(roundtrip->valid == msg.valid);
    assert(roundtrip->port_number == msg.port_number);
    assert(roundtrip->ack == msg.ack);
  }

  // Test NoOpMessage round-trip
  {
    NoOpMessage msg{};
    msg.common = make_common(DlBasicMessageType::kNoOp);

    const auto bytes = serialize_no_op_message(msg);

    const auto roundtrip = deserialize_no_op_message(bytes);
    assert(roundtrip.has_value());
    assert(roundtrip->common.mtype == msg.common.mtype);
    assert(roundtrip->common.mclass == msg.common.mclass);
  }

  // Test ChannelNegotiation round-trip
  {
    ChannelNegotiation msg{};
    msg.channel_command = 0b0001;  // ACK
    msg.channel_response = 0b0010;
    msg.channel_target = 0b0011;
    msg.common = make_common(DlControlMessageType::kChannelOnlineOfflineNegotiation);

    const auto bytes = serialize_channel_negotiation(msg);

    const auto roundtrip = deserialize_channel_negotiation(bytes);
    assert(roundtrip.has_value());
    assert(roundtrip->channel_command == msg.channel_command);
    assert(roundtrip->channel_response == msg.channel_response);
    assert(roundtrip->channel_target == msg.channel_target);
  }

  // Test validation exceptions
  {
    // Invalid mclass
    try {
      NoOpMessage msg{};
      msg.common.mclass = 0x10;  // 4 bits max
      [[maybe_unused]] const auto bytes = serialize_no_op_message(msg);
      assert(false && "Should have thrown");
    } catch (const std::invalid_argument&) {
      // Expected
    }

    // Invalid mtype
    try {
      NoOpMessage msg{};
      msg.common.mtype = 0x08;  // 3 bits max
      [[maybe_unused]] const auto bytes = serialize_no_op_message(msg);
      assert(false && "Should have thrown");
    } catch (const std::invalid_argument&) {
      // Expected
    }

    // Invalid device ID type
    try {
      DeviceIdMessage msg{};
      msg.type = 0x04;  // 2 bits max
      msg.common = make_common(DlBasicMessageType::kDeviceIdRequest);
      [[maybe_unused]] const auto bytes = serialize_device_id_message(msg);
      assert(false && "Should have thrown");
    } catch (const std::invalid_argument&) {
      // Expected
    }

    // Invalid device ID id
    try {
      DeviceIdMessage msg{};
      msg.id = 0x400;  // 10 bits max
      msg.common = make_common(DlBasicMessageType::kDeviceIdRequest);
      [[maybe_unused]] const auto bytes = serialize_device_id_message(msg);
      assert(false && "Should have thrown");
    } catch (const std::invalid_argument&) {
      // Expected
    }

    // Invalid port number
    try {
      PortIdMessage msg{};
      msg.port_number = 0x1000;  // 12 bits max
      msg.common = make_common(DlBasicMessageType::kPortNumberRequestResponse);
      [[maybe_unused]] const auto bytes = serialize_port_id_message(msg);
      assert(false && "Should have thrown");
    } catch (const std::invalid_argument&) {
      // Expected
    }

    // Invalid UART stream reset response status
    try {
      UartStreamResetResponse msg{};
      msg.status = 0x08;  // 3 bits max
      msg.common = make_common(DlUartMessageType::kStreamResetResponse);
      [[maybe_unused]] const auto bytes = serialize_uart_stream_reset_response(msg);
      assert(false && "Should have thrown");
    } catch (const std::invalid_argument&) {
      // Expected
    }

    // Invalid UART stream reset response stream_id (only 0 allowed)
    try {
      UartStreamResetResponse msg{};
      msg.stream_id = 1;
      msg.common = make_common(DlUartMessageType::kStreamResetResponse);
      [[maybe_unused]] const auto bytes = serialize_uart_stream_reset_response(msg);
      assert(false && "Should have thrown");
    } catch (const std::invalid_argument&) {
      // Expected
    }

    // Invalid UART stream reset request stream_id
    try {
      UartStreamResetRequest msg{};
      msg.stream_id = 1;
      msg.common = make_common(DlUartMessageType::kStreamResetRequest);
      [[maybe_unused]] const auto bytes = serialize_uart_stream_reset_request(msg);
      assert(false && "Should have thrown");
    } catch (const std::invalid_argument&) {
      // Expected
    }

    // Invalid UART stream credit update data_fc_seq
    try {
      UartStreamCreditUpdate msg{};
      msg.data_fc_seq = 0x1000;  // 12 bits max
      msg.common = make_common(DlUartMessageType::kStreamCreditUpdate);
      [[maybe_unused]] const auto bytes = serialize_uart_stream_credit_update(msg);
      assert(false && "Should have thrown");
    } catch (const std::invalid_argument&) {
      // Expected
    }

    // Invalid UART stream credit update stream_id
    try {
      UartStreamCreditUpdate msg{};
      msg.stream_id = 1;
      msg.common = make_common(DlUartMessageType::kStreamCreditUpdate);
      [[maybe_unused]] const auto bytes = serialize_uart_stream_credit_update(msg);
      assert(false && "Should have thrown");
    } catch (const std::invalid_argument&) {
      // Expected
    }

    // Invalid UART stream transport stream_id
    try {
      UartStreamTransportMessage msg{};
      msg.stream_id = 1;
      msg.payload_dwords = {1};
      msg.common = make_common(DlUartMessageType::kStreamTransportMessage);
      [[maybe_unused]] const auto bytes = serialize_uart_stream_transport_message(msg);
      assert(false && "Should have thrown");
    } catch (const std::invalid_argument&) {
      // Expected
    }

    // Empty payload for UART stream transport
    try {
      UartStreamTransportMessage msg{};
      msg.common = make_common(DlUartMessageType::kStreamTransportMessage);
      [[maybe_unused]] const auto bytes = serialize_uart_stream_transport_message(msg);
      assert(false && "Should have thrown");
    } catch (const std::invalid_argument&) {
      // Expected
    }

    // Too large payload for UART stream transport
    try {
      UartStreamTransportMessage msg{};
      msg.payload_dwords.resize(33);  // Max 32
      msg.common = make_common(DlUartMessageType::kStreamTransportMessage);
      [[maybe_unused]] const auto bytes = serialize_uart_stream_transport_message(msg);
      assert(false && "Should have thrown");
    } catch (const std::invalid_argument&) {
      // Expected
    }

    // Invalid channel negotiation command
    try {
      ChannelNegotiation msg{};
      msg.channel_command = 0x05;  // Max valid is 0x03
      msg.common = make_common(DlControlMessageType::kChannelOnlineOfflineNegotiation);
      [[maybe_unused]] const auto bytes = serialize_channel_negotiation(msg);
      assert(false && "Should have thrown");
    } catch (const std::invalid_argument&) {
      // Expected
    }

    // Invalid channel negotiation response (out of 4-bit range)
    try {
      ChannelNegotiation msg{};
      msg.channel_response = 0x10;  // 4 bits max
      msg.common = make_common(DlControlMessageType::kChannelOnlineOfflineNegotiation);
      [[maybe_unused]] const auto bytes = serialize_channel_negotiation(msg);
      assert(false && "Should have thrown");
    } catch (const std::invalid_argument&) {
      // Expected
    }
  }

  return 0;
}
