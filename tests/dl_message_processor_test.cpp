#include "ualink/dl_message_processor.h"

#include <cassert>
#include <iostream>

#include "ualink/trace.h"

using namespace ualink::dl;

static void test_process_noop_message() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageProcessor processor;
  bool callback_called = false;

  processor.set_noop_callback([&callback_called](const NoOpMessage& msg) {
    callback_called = true;
    assert(msg.common.mclass == 0b00);
    assert(msg.common.mtype == 0b000);
  });

  // Create and serialize a NoOp message
  NoOpMessage nop{};
  nop.common = make_common(DlBasicMessageType::kNoOp);
  auto dword = serialize_no_op_message(nop);

  // Process the DWord
  bool result = processor.process_dword(dword, 0);
  assert(result);
  assert(callback_called);

  const auto stats = processor.get_stats();
  assert(stats.basic_received == 1);
  assert(stats.deserialization_errors == 0);

  std::cout << "test_process_noop_message: PASS\n";
}

static void test_process_tl_rate_notification() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageProcessor processor;
  bool callback_called = false;
  std::uint16_t received_rate = 0;

  processor.set_tl_rate_callback([&](const TlRateNotification& msg) {
    callback_called = true;
    received_rate = msg.rate;
  });

  // Create TL Rate Notification
  TlRateNotification msg{};
  msg.rate = 0x1234;
  msg.ack = false;
  msg.common = make_common(DlBasicMessageType::kTlRateNotification);
  auto dword = serialize_tl_rate_notification(msg);

  // Process
  bool result = processor.process_dword(dword, 0);
  assert(result);
  assert(callback_called);
  assert(received_rate == 0x1234);

  std::cout << "test_process_tl_rate_notification: PASS\n";
}

static void test_process_device_id_message() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageProcessor processor;
  bool callback_called = false;
  std::uint16_t received_id = 0;

  processor.set_device_id_callback([&](const DeviceIdMessage& msg) {
    callback_called = true;
    received_id = msg.id;
  });

  // Create Device ID message
  DeviceIdMessage msg{};
  msg.id = 0x2AB;  // 10 bits
  msg.type = 0x1;  // 2 bits
  msg.valid = true;
  msg.ack = false;
  msg.common = make_common(DlBasicMessageType::kDeviceIdRequest);
  auto dword = serialize_device_id_message(msg);

  // Process
  bool result = processor.process_dword(dword, 100);
  assert(result);
  assert(callback_called);
  assert(received_id == 0x2AB);

  std::cout << "test_process_device_id_message: PASS\n";
}

static void test_basic_timeout_tracking() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageProcessor processor;

  // Start timeout at time 0
  processor.start_basic_timeout(42, 0);

  // Check at time 0 - should not timeout
  auto result = processor.check_basic_timeout(0, 1);
  assert(result == TimeoutResult::kNoTimeout);

  // Check at time 1 (exactly at timeout boundary) - should timeout
  result = processor.check_basic_timeout(1, 1);
  assert(result == TimeoutResult::kTimeoutExpired);

  const auto stats = processor.get_stats();
  assert(stats.timeouts == 1);

  std::cout << "test_basic_timeout_tracking: PASS\n";
}

static void test_basic_timeout_cancellation() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageProcessor processor;

  // Set up callback to cancel timeout when response received
  processor.set_tl_rate_callback([](const TlRateNotification&) {
    // Timeout cancellation happens automatically in processor
  });

  // Start timeout
  processor.start_basic_timeout(1, 0);

  // Send response (ack=true triggers timeout cancellation)
  TlRateNotification response{};
  response.rate = 0x100;
  response.ack = true;
  response.common = make_common(DlBasicMessageType::kTlRateNotification);
  auto dword = serialize_tl_rate_notification(response);

  processor.process_dword(dword, 0);

  // Check timeout - should be cancelled
  auto result = processor.check_basic_timeout(1000, 1);
  assert(result == TimeoutResult::kNoTimeout);

  const auto stats = processor.get_stats();
  assert(stats.timeouts == 0);

  std::cout << "test_basic_timeout_cancellation: PASS\n";
}

static void test_channel_negotiation_state_machine() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageProcessor processor;
  std::uint8_t last_command = 0xFF;

  processor.set_control_callback(
      [&](const ChannelNegotiation& msg) { last_command = msg.channel_command; });

  // Initial state should be offline
  assert(processor.get_channel_state() == ChannelState::kOffline);

  // Receive Request command
  ChannelNegotiation request{};
  request.channel_command = 0b0000;  // Request
  request.common = make_common(DlControlMessageType::kChannelOnlineOfflineNegotiation);
  auto dword1 = serialize_channel_negotiation(request);

  processor.process_dword(dword1, 0);
  assert(last_command == 0b0000);
  assert(processor.get_channel_state() == ChannelState::kRequestSent);

  // Receive Ack command
  ChannelNegotiation ack{};
  ack.channel_command = 0b0001;  // Ack
  ack.common = make_common(DlControlMessageType::kChannelOnlineOfflineNegotiation);
  auto dword2 = serialize_channel_negotiation(ack);

  processor.process_dword(dword2, 1);
  assert(last_command == 0b0001);
  assert(processor.get_channel_state() == ChannelState::kOnline);

  const auto stats = processor.get_stats();
  assert(stats.control_received == 2);

  std::cout << "test_channel_negotiation_state_machine: PASS\n";
}

static void test_channel_negotiation_nack() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageProcessor processor;

  // Transition to RequestSent state
  processor.transition_channel_state(ChannelState::kRequestSent, 0);

  // Receive NAck command
  ChannelNegotiation nack{};
  nack.channel_command = 0b0010;  // NAck
  nack.common = make_common(DlControlMessageType::kChannelOnlineOfflineNegotiation);
  auto dword = serialize_channel_negotiation(nack);

  processor.process_dword(dword, 1);

  // Should transition back to offline
  assert(processor.get_channel_state() == ChannelState::kOffline);

  std::cout << "test_channel_negotiation_nack: PASS\n";
}

static void test_uart_reset_messages() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageProcessor processor;
  bool req_callback_called = false;
  bool rsp_callback_called = false;

  processor.set_uart_reset_req_callback(
      [&](const UartStreamResetRequest&) { req_callback_called = true; });

  processor.set_uart_reset_rsp_callback(
      [&](const UartStreamResetResponse&) { rsp_callback_called = true; });

  // Send reset request
  UartStreamResetRequest req{};
  req.stream_id = 0;
  req.common = make_common(DlUartMessageType::kStreamResetRequest);
  auto dword1 = serialize_uart_stream_reset_request(req);

  processor.process_dword(dword1, 0);
  assert(req_callback_called);

  // Send reset response
  UartStreamResetResponse rsp{};
  rsp.stream_id = 0;
  rsp.common = make_common(DlUartMessageType::kStreamResetResponse);
  auto dword2 = serialize_uart_stream_reset_response(rsp);

  processor.process_dword(dword2, 1);
  assert(rsp_callback_called);

  const auto stats = processor.get_stats();
  assert(stats.uart_received == 2);

  std::cout << "test_uart_reset_messages: PASS\n";
}

static void test_uart_credit_update() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageProcessor processor;
  bool callback_called = false;
  std::uint16_t received_data_fc_seq = 0;

  processor.set_uart_credit_callback([&](const UartStreamCreditUpdate& msg) {
    callback_called = true;
    received_data_fc_seq = msg.data_fc_seq;
  });

  // Send credit update
  UartStreamCreditUpdate msg{};
  msg.stream_id = 0;
  msg.data_fc_seq = 0x1FF;  // 9 bits
  msg.common = make_common(DlUartMessageType::kStreamCreditUpdate);
  auto dword = serialize_uart_stream_credit_update(msg);

  processor.process_dword(dword, 0);
  assert(callback_called);
  assert(received_data_fc_seq == 0x1FF);

  std::cout << "test_uart_credit_update: PASS\n";
}

static void test_invalid_message_class() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageProcessor processor;

  // Create DWord with reserved mclass (e.g., 0b0011 = 3, which is not Basic/Control/UART)
  // mclass is at bits 5:2 in byte 3 of big-endian dword
  std::array<std::byte, 4> invalid_dword{};
  invalid_dword[3] = std::byte{0b00001100};  // mclass=0b0011 (reserved value) at bits 5:2

  // Process should fail
  bool result = processor.process_dword(invalid_dword, 0);
  assert(!result);

  const auto stats = processor.get_stats();
  assert(stats.deserialization_errors == 1);

  std::cout << "test_invalid_message_class: PASS\n";
}

static void test_stats_reset() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageProcessor processor;

  // Process some messages
  NoOpMessage nop{};
  nop.common = make_common(DlBasicMessageType::kNoOp);
  auto dword = serialize_no_op_message(nop);

  processor.process_dword(dword, 0);
  processor.process_dword(dword, 1);

  auto stats = processor.get_stats();
  assert(stats.basic_received == 2);

  // Reset stats
  processor.reset_stats();

  stats = processor.get_stats();
  assert(stats.basic_received == 0);
  assert(stats.control_received == 0);
  assert(stats.uart_received == 0);
  assert(stats.deserialization_errors == 0);
  assert(stats.timeouts == 0);

  std::cout << "test_stats_reset: PASS\n";
}

static void test_port_id_message() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageProcessor processor;
  bool callback_called = false;
  std::uint16_t received_port = 0;

  processor.set_port_id_callback([&](const PortIdMessage& msg) {
    callback_called = true;
    received_port = msg.port_number;
  });

  // Create Port ID message
  PortIdMessage msg{};
  msg.port_number = 0x789;  // 12 bits
  msg.valid = true;
  msg.ack = false;
  msg.common = make_common(DlBasicMessageType::kPortNumberRequestResponse);
  auto dword = serialize_port_id_message(msg);

  // Process
  bool result = processor.process_dword(dword, 0);
  assert(result);
  assert(callback_called);
  assert(received_port == 0x789);

  std::cout << "test_port_id_message: PASS\n";
}

static void test_multiple_message_types() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageProcessor processor;
  int basic_count = 0;
  int control_count = 0;
  int uart_count = 0;

  processor.set_noop_callback([&](const NoOpMessage&) { basic_count++; });
  processor.set_control_callback([&](const ChannelNegotiation&) { control_count++; });
  processor.set_uart_credit_callback([&](const UartStreamCreditUpdate&) { uart_count++; });

  // Send one of each type
  NoOpMessage nop{};
  nop.common = make_common(DlBasicMessageType::kNoOp);
  processor.process_dword(serialize_no_op_message(nop), 0);

  ChannelNegotiation cn{};
  cn.channel_command = 0b0011;  // Pending
  cn.common = make_common(DlControlMessageType::kChannelOnlineOfflineNegotiation);
  processor.process_dword(serialize_channel_negotiation(cn), 1);

  UartStreamCreditUpdate uart{};
  uart.stream_id = 0;
  uart.data_fc_seq = 100;
  uart.common = make_common(DlUartMessageType::kStreamCreditUpdate);
  processor.process_dword(serialize_uart_stream_credit_update(uart), 2);

  assert(basic_count == 1);
  assert(control_count == 1);
  assert(uart_count == 1);

  const auto stats = processor.get_stats();
  assert(stats.basic_received == 1);
  assert(stats.control_received == 1);
  assert(stats.uart_received == 1);

  std::cout << "test_multiple_message_types: PASS\n";
}

static void test_device_id_timeout_cancel() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageProcessor processor;

  // Set callback - timeout only cancelled if callback is set
  bool callback_called = false;
  processor.set_device_id_callback([&](const DeviceIdMessage&) { callback_called = true; });

  // Start timeout
  processor.start_basic_timeout(1, 0);

  // Device ID response with ack bit set should cancel timeout
  DeviceIdMessage response{};
  response.id = 0x100;
  response.type = 0;
  response.valid = true;
  response.ack = true;  // Response flag
  response.common = make_common(DlBasicMessageType::kDeviceIdRequest);
  auto dword = serialize_device_id_message(response);

  processor.process_dword(dword, 100);

  // Callback should have been called and timeout should be cancelled
  assert(callback_called);
  auto result = processor.check_basic_timeout(1000, 1);
  assert(result == TimeoutResult::kNoTimeout);

  std::cout << "test_device_id_timeout_cancel: PASS\n";
}

static void test_port_id_timeout_cancel() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageProcessor processor;

  // Set callback - timeout only cancelled if callback is set
  bool callback_called = false;
  processor.set_port_id_callback([&](const PortIdMessage&) { callback_called = true; });

  // Start timeout
  processor.start_basic_timeout(1, 0);

  // Port ID response with ack bit set should cancel timeout
  PortIdMessage response{};
  response.port_number = 0x200;
  response.valid = true;
  response.ack = true;  // Response flag
  response.common = make_common(DlBasicMessageType::kPortNumberRequestResponse);
  auto dword = serialize_port_id_message(response);

  processor.process_dword(dword, 100);

  // Callback should have been called and timeout should be cancelled
  assert(callback_called);
  auto result = processor.check_basic_timeout(1000, 1);
  assert(result == TimeoutResult::kNoTimeout);

  std::cout << "test_port_id_timeout_cancel: PASS\n";
}

static void test_unknown_basic_message_type() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageProcessor processor;

  // Create a DWord with mclass=0 (basic) but invalid mtype=0b111
  // mclass is bits 5:2 = 0000, mtype is bits 8:6 = 111
  std::array<std::byte, 4> dword{};
  // Set mclass=0 (bits 5:2 of byte 3)
  dword[3] = std::byte{0x00};
  // Set mtype=111 (bit 8 is LSB of byte 2, bits 7:6 are MSBs of byte 3)
  dword[2] = std::byte{0x01};                                                // bit 8 = 1
  dword[3] = static_cast<std::byte>(std::to_integer<int>(dword[3]) | 0xC0);  // bits 7:6 = 11

  // Should fail with deserialization error (unknown mtype throws)
  bool result = processor.process_dword(dword, 0);
  assert(!result);

  const auto stats = processor.get_stats();
  assert(stats.deserialization_errors == 1);

  std::cout << "test_unknown_basic_message_type: PASS\n";
}

static void test_unknown_control_message_type() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageProcessor processor;

  // Create a DWord with mclass=8 (control) but invalid mtype!=4
  // mclass is bits 5:2 = 1000 = 0b1000 << 2 = 0x20 in byte 3
  std::array<std::byte, 4> dword{};
  dword[3] = std::byte{0x20};  // mclass=8
  // Set mtype to something other than 0b100 (e.g., 0b000)
  // mtype is bits 8:6

  // Should fail with deserialization error
  bool result = processor.process_dword(dword, 0);
  assert(!result);

  const auto stats = processor.get_stats();
  assert(stats.deserialization_errors == 1);

  std::cout << "test_unknown_control_message_type: PASS\n";
}

static void test_channel_state_transitions() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageProcessor processor;

  // Test transition_channel_state
  processor.transition_channel_state(ChannelState::kOnline, 1000);
  assert(processor.get_channel_state() == ChannelState::kOnline);

  processor.transition_channel_state(ChannelState::kOffline, 2000);
  assert(processor.get_channel_state() == ChannelState::kOffline);

  std::cout << "test_channel_state_transitions: PASS\n";
}

static void test_uart_stream_transport_start() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageProcessor processor;

  // Create a stream transport header (mclass=1, mtype=0)
  // mclass 0001 at bits 5:2 of byte 3 = 0b0100 = 0x04
  std::array<std::byte, 4> dword{};
  dword[3] = std::byte{0x04};  // mclass=1
  // mtype=0 means bits 8:6 are 000

  // Process - this starts reassembly
  bool result = processor.process_dword(dword, 0);
  assert(result);

  const auto stats = processor.get_stats();
  assert(stats.uart_received == 1);

  std::cout << "test_uart_stream_transport_start: PASS\n";
}

static void test_uart_unknown_mtype() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageProcessor processor;

  // Create UART message (mclass=1) with unknown mtype (e.g., 0b010)
  std::array<std::byte, 4> dword{};
  dword[3] = std::byte{0x04};  // mclass=1
  // Set mtype=010: bit 8 from byte 2 LSB, bits 7:6 from byte 3
  dword[3] = static_cast<std::byte>(std::to_integer<int>(dword[3]) | 0x80);  // bit 7=1
  // bit 8=0, bit 6=0 -> mtype=010

  // Should fail with unknown message type
  bool result = processor.process_dword(dword, 0);
  assert(!result);

  const auto stats = processor.get_stats();
  assert(stats.deserialization_errors == 1);

  std::cout << "test_uart_unknown_mtype: PASS\n";
}

static void test_uart_transport_reassembly_interrupt() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageProcessor processor;
  bool transport_callback_called = false;

  processor.set_uart_transport_callback(
      [&](const UartStreamTransportMessage&) { transport_callback_called = true; });

  // Start a stream transport (mclass=1, mtype=0)
  std::array<std::byte, 4> transport_dword{};
  transport_dword[3] = std::byte{0x04};  // mclass=1, mtype=0

  processor.process_dword(transport_dword, 0);

  // Now send a different UART message type (credit update) to interrupt
  UartStreamCreditUpdate credit{};
  credit.stream_id = 0;
  credit.data_fc_seq = 100;
  credit.common = make_common(DlUartMessageType::kStreamCreditUpdate);
  auto credit_dword = serialize_uart_stream_credit_update(credit);

  processor.process_dword(credit_dword, 1);

  std::cout << "test_uart_transport_reassembly_interrupt: PASS\n";
}

static void test_channel_pending_command() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageProcessor processor;

  // Start in RequestSent state
  processor.transition_channel_state(ChannelState::kRequestSent, 0);

  // Send Pending command (no state change)
  ChannelNegotiation pending{};
  pending.channel_command = 0b0011;  // Pending
  pending.common = make_common(DlControlMessageType::kChannelOnlineOfflineNegotiation);
  auto dword = serialize_channel_negotiation(pending);

  processor.process_dword(dword, 100);

  // Should still be in RequestSent state
  assert(processor.get_channel_state() == ChannelState::kRequestSent);

  std::cout << "test_channel_pending_command: PASS\n";
}

static void test_channel_ack_during_nack_state() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageProcessor processor;

  // Start in Online state
  processor.transition_channel_state(ChannelState::kOnline, 0);

  // Receive Ack command (no state change when online)
  ChannelNegotiation ack{};
  ack.channel_command = 0b0001;  // Ack
  ack.common = make_common(DlControlMessageType::kChannelOnlineOfflineNegotiation);
  auto dword = serialize_channel_negotiation(ack);

  processor.process_dword(dword, 100);

  // Should still be Online
  assert(processor.get_channel_state() == ChannelState::kOnline);

  std::cout << "test_channel_ack_during_nack_state: PASS\n";
}

static void test_request_while_online() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageProcessor processor;

  // Start in Online state
  processor.transition_channel_state(ChannelState::kOnline, 0);

  // Receive Request command (ignored when already online)
  ChannelNegotiation request{};
  request.channel_command = 0b0000;  // Request
  request.common = make_common(DlControlMessageType::kChannelOnlineOfflineNegotiation);
  auto dword = serialize_channel_negotiation(request);

  processor.process_dword(dword, 100);

  // Should still be Online (Request only affects Offline state)
  assert(processor.get_channel_state() == ChannelState::kOnline);

  std::cout << "test_request_while_online: PASS\n";
}

static void test_ack_while_offline() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageProcessor processor;

  // Start in Offline state
  assert(processor.get_channel_state() == ChannelState::kOffline);

  // Receive Ack command (ignored when offline)
  ChannelNegotiation ack{};
  ack.channel_command = 0b0001;  // Ack
  ack.common = make_common(DlControlMessageType::kChannelOnlineOfflineNegotiation);
  auto dword = serialize_channel_negotiation(ack);

  processor.process_dword(dword, 100);

  // Should still be Offline
  assert(processor.get_channel_state() == ChannelState::kOffline);

  std::cout << "test_ack_while_offline: PASS\n";
}

static void test_nack_while_offline() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageProcessor processor;

  // Start in Offline state
  assert(processor.get_channel_state() == ChannelState::kOffline);

  // Receive NAck command (ignored when offline)
  ChannelNegotiation nack{};
  nack.channel_command = 0b0010;  // NAck
  nack.common = make_common(DlControlMessageType::kChannelOnlineOfflineNegotiation);
  auto dword = serialize_channel_negotiation(nack);

  processor.process_dword(dword, 100);

  // Should still be Offline
  assert(processor.get_channel_state() == ChannelState::kOffline);

  std::cout << "test_nack_while_offline: PASS\n";
}

static void test_timeout_not_waiting() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageProcessor processor;

  // Don't start a timeout
  // Check timeout should return NoTimeout when not waiting
  auto result = processor.check_basic_timeout(1000, 1);
  assert(result == TimeoutResult::kNoTimeout);

  const auto stats = processor.get_stats();
  assert(stats.timeouts == 0);

  std::cout << "test_timeout_not_waiting: PASS\n";
}

static void test_no_callback_set() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageProcessor processor;
  // Don't set any callbacks

  // Process messages - should not crash
  NoOpMessage nop{};
  nop.common = make_common(DlBasicMessageType::kNoOp);
  bool result = processor.process_dword(serialize_no_op_message(nop), 0);
  assert(result);

  // TL rate with no callback
  TlRateNotification rate{};
  rate.rate = 100;
  rate.ack = false;
  rate.common = make_common(DlBasicMessageType::kTlRateNotification);
  result = processor.process_dword(serialize_tl_rate_notification(rate), 1);
  assert(result);

  // Device ID with no callback
  DeviceIdMessage dev{};
  dev.id = 0x100;
  dev.type = 0;
  dev.valid = true;
  dev.ack = false;
  dev.common = make_common(DlBasicMessageType::kDeviceIdRequest);
  result = processor.process_dword(serialize_device_id_message(dev), 2);
  assert(result);

  // Port ID with no callback
  PortIdMessage port{};
  port.port_number = 0x200;
  port.valid = true;
  port.ack = false;
  port.common = make_common(DlBasicMessageType::kPortNumberRequestResponse);
  result = processor.process_dword(serialize_port_id_message(port), 3);
  assert(result);

  // Channel negotiation with no callback
  ChannelNegotiation cn{};
  cn.channel_command = 0;
  cn.common = make_common(DlControlMessageType::kChannelOnlineOfflineNegotiation);
  result = processor.process_dword(serialize_channel_negotiation(cn), 4);
  assert(result);

  std::cout << "test_no_callback_set: PASS\n";
}

int main() {
  UALINK_TRACE_SCOPED(__func__);

  test_process_noop_message();
  test_process_tl_rate_notification();
  test_process_device_id_message();
  test_basic_timeout_tracking();
  test_basic_timeout_cancellation();
  test_channel_negotiation_state_machine();
  test_channel_negotiation_nack();
  test_uart_reset_messages();
  test_uart_credit_update();
  test_invalid_message_class();
  test_stats_reset();
  test_port_id_message();
  test_multiple_message_types();

  test_device_id_timeout_cancel();
  test_port_id_timeout_cancel();
  test_unknown_basic_message_type();
  test_unknown_control_message_type();
  test_channel_state_transitions();
  test_uart_stream_transport_start();
  test_uart_unknown_mtype();
  test_uart_transport_reassembly_interrupt();
  test_channel_pending_command();
  test_channel_ack_during_nack_state();
  test_request_while_online();
  test_ack_while_offline();
  test_nack_while_offline();
  test_timeout_not_waiting();
  test_no_callback_set();

  std::cout << "\nAll DlMessageProcessor tests passed!\n";
  return 0;
}
