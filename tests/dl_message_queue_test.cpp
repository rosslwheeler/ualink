#include "ualink/dl_message_queue.h"

#include <cassert>
#include <iostream>

#include "ualink/trace.h"

using namespace ualink::dl;

static void test_enqueue_and_stats() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageQueue queue;

  // Enqueue messages from different groups
  NoOpMessage nop{};
  nop.common = make_common(DlBasicMessageType::kNoOp);
  queue.enqueue(nop);

  ChannelNegotiation cn{};
  cn.common = make_common(DlControlMessageType::kChannelOnlineOfflineNegotiation);
  queue.enqueue(cn);

  UartStreamResetRequest uart{};
  uart.common = make_common(DlUartMessageType::kStreamResetRequest);
  queue.enqueue(uart);

  const auto stats = queue.get_stats();
  assert(stats.basic_enqueued == 1);
  assert(stats.control_enqueued == 1);
  assert(stats.uart_enqueued == 1);
  assert(queue.has_pending_messages());

  std::cout << "test_enqueue_and_stats: PASS\n";
}

static void test_round_robin_basic_order() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageQueue queue;

  // Enqueue one from each group
  NoOpMessage nop{};
  nop.common = make_common(DlBasicMessageType::kNoOp);
  queue.enqueue(nop);

  ChannelNegotiation cn{};
  cn.common = make_common(DlControlMessageType::kChannelOnlineOfflineNegotiation);
  queue.enqueue(cn);

  UartStreamCreditUpdate uart{};
  uart.common = make_common(DlUartMessageType::kStreamCreditUpdate);
  queue.enqueue(uart);

  // First pop should be Basic (starting from kNone)
  auto dword1 = queue.pop_next_dword();
  assert(dword1.has_value());
  auto stats = queue.get_stats();
  assert(stats.basic_sent == 1);

  // Second pop should be Control (round-robin after Basic)
  auto dword2 = queue.pop_next_dword();
  assert(dword2.has_value());
  stats = queue.get_stats();
  assert(stats.control_sent == 1);

  // Third pop should be UART (round-robin after Control)
  auto dword3 = queue.pop_next_dword();
  assert(dword3.has_value());
  stats = queue.get_stats();
  assert(stats.uart_sent == 1);

  // Queue should be empty
  assert(!queue.has_pending_messages());

  std::cout << "test_round_robin_basic_order: PASS\n";
}

static void test_round_robin_continues_after_wrap() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageQueue queue;

  // Add messages: Basic, Control, Uart, then another Basic
  for (int i = 0; i < 2; ++i) {
    NoOpMessage nop{};
    nop.common = make_common(DlBasicMessageType::kNoOp);
    queue.enqueue(nop);
  }

  ChannelNegotiation cn{};
  cn.common = make_common(DlControlMessageType::kChannelOnlineOfflineNegotiation);
  queue.enqueue(cn);

  UartStreamCreditUpdate uart{};
  uart.common = make_common(DlUartMessageType::kStreamCreditUpdate);
  queue.enqueue(uart);

  // Pop 3 times: Basic, Control, Uart
  queue.pop_next_dword();
  queue.pop_next_dword();
  queue.pop_next_dword();

  // Next pop should wrap around to Basic again
  auto dword4 = queue.pop_next_dword();
  assert(dword4.has_value());
  const auto stats = queue.get_stats();
  assert(stats.basic_sent == 2);

  std::cout << "test_round_robin_continues_after_wrap: PASS\n";
}

static void test_empty_queue() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageQueue queue;

  assert(!queue.has_pending_messages());

  auto dword = queue.pop_next_dword();
  assert(!dword.has_value());

  std::cout << "test_empty_queue: PASS\n";
}

static void test_uart_stream_transport_multi_dword() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageQueue queue;

  // Create UART Stream Transport with 3 payload DWords
  UartStreamTransportMessage msg{};
  msg.stream_id = 0;
  msg.common = make_common(DlUartMessageType::kStreamTransportMessage);
  msg.payload_dwords = {0x11111111U, 0x22222222U, 0x33333333U};

  queue.enqueue(msg);

  // First pop: header DWord
  auto dword1 = queue.pop_next_dword();
  assert(dword1.has_value());
  assert(queue.has_pending_messages());  // Payload DWords still pending

  // Second pop: first payload DWord (blocking other groups)
  auto dword2 = queue.pop_next_dword();
  assert(dword2.has_value());
  assert(queue.has_pending_messages());

  // Third pop: second payload DWord
  auto dword3 = queue.pop_next_dword();
  assert(dword3.has_value());
  assert(queue.has_pending_messages());

  // Fourth pop: third payload DWord
  auto dword4 = queue.pop_next_dword();
  assert(dword4.has_value());
  assert(!queue.has_pending_messages());  // Now empty

  const auto stats = queue.get_stats();
  assert(stats.uart_sent == 1);  // One message sent
  assert(stats.uart_multi_flit_count == 1);

  std::cout << "test_uart_stream_transport_multi_dword: PASS\n";
}

static void test_uart_blocking_other_groups() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageQueue queue;

  // Enqueue UART Stream Transport (multi-DWord)
  UartStreamTransportMessage uart{};
  uart.stream_id = 0;
  uart.common = make_common(DlUartMessageType::kStreamTransportMessage);
  uart.payload_dwords = {0xAAAAAAAAU, 0xBBBBBBBBU};
  queue.enqueue(uart);

  // Pop UART header first to start the multi-dword transport
  auto dword1 = queue.pop_next_dword();
  assert(dword1.has_value());

  // NOW enqueue Basic and Control - they should be blocked during UART transport
  NoOpMessage nop{};
  nop.common = make_common(DlBasicMessageType::kNoOp);
  queue.enqueue(nop);

  ChannelNegotiation cn{};
  cn.common = make_common(DlControlMessageType::kChannelOnlineOfflineNegotiation);
  queue.enqueue(cn);

  // Pop 2: UART payload[0] - Basic/Control should be blocked
  auto dword2 = queue.pop_next_dword();
  assert(dword2.has_value());
  auto stats = queue.get_stats();
  assert(stats.basic_sent == 0);  // Not sent yet
  assert(stats.control_sent == 0);

  // Pop 3: UART payload[1] - Last UART DWord
  auto dword3 = queue.pop_next_dword();
  assert(dword3.has_value());

  // Pop 4: Now Basic/Control should be unblocked - round-robin from Basic
  auto dword4 = queue.pop_next_dword();
  assert(dword4.has_value());
  stats = queue.get_stats();
  assert(stats.basic_sent == 1);  // Basic sent after UART completes

  // Pop 5: Control
  auto dword5 = queue.pop_next_dword();
  assert(dword5.has_value());
  stats = queue.get_stats();
  assert(stats.control_sent == 1);

  assert(!queue.has_pending_messages());

  std::cout << "test_uart_blocking_other_groups: PASS\n";
}

static void test_serialization_roundtrip() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageQueue queue;

  // Enqueue a TL Rate Notification
  TlRateNotification msg{};
  msg.rate = 0x1234;
  msg.ack = true;
  msg.common = make_common(DlBasicMessageType::kTlRateNotification);
  queue.enqueue(msg);

  // Pop and verify serialization
  auto dword = queue.pop_next_dword();
  assert(dword.has_value());

  // Deserialize and verify (basic check: just ensure deserialization succeeds)
  auto deserialized = deserialize_tl_rate_notification(*dword);
  assert(deserialized.has_value());
  assert(deserialized->rate == msg.rate);
  assert(deserialized->ack == msg.ack);

  std::cout << "test_serialization_roundtrip: PASS\n";
}

static void test_multiple_messages_same_group() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageQueue queue;

  // Enqueue 3 Basic messages
  for (int i = 0; i < 3; ++i) {
    NoOpMessage nop{};
    nop.common = make_common(DlBasicMessageType::kNoOp);
    queue.enqueue(nop);
  }

  // All should be serviced in FIFO order within the Basic group
  for (int i = 0; i < 3; ++i) {
    auto dword = queue.pop_next_dword();
    assert(dword.has_value());
  }

  const auto stats = queue.get_stats();
  assert(stats.basic_sent == 3);
  assert(!queue.has_pending_messages());

  std::cout << "test_multiple_messages_same_group: PASS\n";
}

static void test_device_id_message_serialization() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageQueue queue;

  DeviceIdMessage msg{};
  msg.id = 0x234;  // 10 bits max (0x3FF)
  msg.type = 0x02;
  msg.ack = true;
  msg.valid = true;
  msg.common = make_common(DlBasicMessageType::kDeviceIdRequest);
  queue.enqueue(msg);

  auto dword = queue.pop_next_dword();
  assert(dword.has_value());

  // Verify it deserializes back correctly
  auto result = deserialize_device_id_message(*dword);
  assert(result.has_value());
  assert(result->id == msg.id);
  assert(result->type == msg.type);
  assert(result->ack == msg.ack);
  assert(result->valid == msg.valid);

  std::cout << "test_device_id_message_serialization: PASS\n";
}

static void test_port_id_message_serialization() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageQueue queue;

  PortIdMessage msg{};
  msg.port_number = 0x0678;  // 12 bits max (0xFFF)
  msg.ack = true;
  msg.valid = true;
  msg.common = make_common(DlBasicMessageType::kPortNumberRequestResponse);
  queue.enqueue(msg);

  auto dword = queue.pop_next_dword();
  assert(dword.has_value());

  // Verify it deserializes back correctly
  auto result = deserialize_port_id_message(*dword);
  assert(result.has_value());
  assert(result->port_number == msg.port_number);
  assert(result->ack == msg.ack);
  assert(result->valid == msg.valid);

  std::cout << "test_port_id_message_serialization: PASS\n";
}

static void test_reset_stats() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageQueue queue;

  // Enqueue and dequeue some messages
  NoOpMessage nop{};
  nop.common = make_common(DlBasicMessageType::kNoOp);
  queue.enqueue(nop);

  ChannelNegotiation cn{};
  cn.common = make_common(DlControlMessageType::kChannelOnlineOfflineNegotiation);
  queue.enqueue(cn);

  (void) queue.pop_next_dword();
  (void) queue.pop_next_dword();

  auto stats = queue.get_stats();
  assert(stats.basic_enqueued == 1);
  assert(stats.control_enqueued == 1);
  assert(stats.basic_sent == 1);
  assert(stats.control_sent == 1);

  // Reset stats
  queue.reset_stats();

  stats = queue.get_stats();
  assert(stats.basic_enqueued == 0);
  assert(stats.control_enqueued == 0);
  assert(stats.basic_sent == 0);
  assert(stats.control_sent == 0);

  std::cout << "test_reset_stats: PASS\n";
}

static void test_uart_credit_update_serialization() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageQueue queue;

  UartStreamCreditUpdate msg{};
  msg.stream_id = 0;        // Only stream 0 supported
  msg.data_fc_seq = 0x1FF;  // 12 bits
  msg.common = make_common(DlUartMessageType::kStreamCreditUpdate);
  queue.enqueue(msg);

  auto dword = queue.pop_next_dword();
  assert(dword.has_value());

  // Verify deserialization
  auto result = deserialize_uart_stream_credit_update(*dword);
  assert(result.has_value());
  assert(result->stream_id == msg.stream_id);
  assert(result->data_fc_seq == msg.data_fc_seq);

  std::cout << "test_uart_credit_update_serialization: PASS\n";
}

static void test_uart_reset_request_serialization() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageQueue queue;

  UartStreamResetRequest msg{};
  msg.stream_id = 0;  // Only stream 0 supported
  msg.common = make_common(DlUartMessageType::kStreamResetRequest);
  queue.enqueue(msg);

  auto dword = queue.pop_next_dword();
  assert(dword.has_value());

  // Verify deserialization
  auto result = deserialize_uart_stream_reset_request(*dword);
  assert(result.has_value());
  assert(result->stream_id == msg.stream_id);

  std::cout << "test_uart_reset_request_serialization: PASS\n";
}

static void test_uart_reset_response_serialization() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageQueue queue;

  UartStreamResetResponse msg{};
  msg.stream_id = 0;  // Only stream 0 supported
  msg.common = make_common(DlUartMessageType::kStreamResetResponse);
  queue.enqueue(msg);

  auto dword = queue.pop_next_dword();
  assert(dword.has_value());

  // Verify deserialization
  auto result = deserialize_uart_stream_reset_response(*dword);
  assert(result.has_value());
  assert(result->stream_id == msg.stream_id);

  std::cout << "test_uart_reset_response_serialization: PASS\n";
}

static void test_channel_negotiation_serialization() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageQueue queue;

  ChannelNegotiation msg{};
  msg.channel_command = 0b0001;  // ACK
  msg.common = make_common(DlControlMessageType::kChannelOnlineOfflineNegotiation);
  queue.enqueue(msg);

  auto dword = queue.pop_next_dword();
  assert(dword.has_value());

  // Verify deserialization
  auto result = deserialize_channel_negotiation(*dword);
  assert(result.has_value());
  assert(result->channel_command == msg.channel_command);

  std::cout << "test_channel_negotiation_serialization: PASS\n";
}

static void test_uart_transport_single_payload() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageQueue queue;

  // Create UART Stream Transport with single payload dword (minimum)
  UartStreamTransportMessage msg{};
  msg.stream_id = 0;
  msg.common = make_common(DlUartMessageType::kStreamTransportMessage);
  msg.payload_dwords = {0x12345678U};  // Minimum 1 dword

  queue.enqueue(msg);

  // First pop: header DWord
  auto dword1 = queue.pop_next_dword();
  assert(dword1.has_value());
  assert(queue.has_pending_messages());  // Payload dword still pending

  // Second pop: payload DWord
  auto dword2 = queue.pop_next_dword();
  assert(dword2.has_value());
  assert(!queue.has_pending_messages());  // Now empty

  std::cout << "test_uart_transport_single_payload: PASS\n";
}

static void test_skip_groups_without_messages() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageQueue queue;

  // Only enqueue in Control group
  ChannelNegotiation cn{};
  cn.common = make_common(DlControlMessageType::kChannelOnlineOfflineNegotiation);
  queue.enqueue(cn);

  // Pop should skip Basic (empty) and go to Control
  auto dword = queue.pop_next_dword();
  assert(dword.has_value());

  auto stats = queue.get_stats();
  assert(stats.control_sent == 1);
  assert(stats.basic_sent == 0);

  std::cout << "test_skip_groups_without_messages: PASS\n";
}

static void test_uart_only_messages() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageQueue queue;

  // Only enqueue UART messages
  UartStreamCreditUpdate uart1{};
  uart1.stream_id = 0;
  uart1.data_fc_seq = 0x100;
  uart1.common = make_common(DlUartMessageType::kStreamCreditUpdate);
  queue.enqueue(uart1);

  UartStreamCreditUpdate uart2{};
  uart2.stream_id = 0;
  uart2.data_fc_seq = 0x200;
  uart2.common = make_common(DlUartMessageType::kStreamCreditUpdate);
  queue.enqueue(uart2);

  // Both should be popped in FIFO order
  auto dword1 = queue.pop_next_dword();
  assert(dword1.has_value());
  auto dword2 = queue.pop_next_dword();
  assert(dword2.has_value());

  auto stats = queue.get_stats();
  assert(stats.uart_sent == 2);
  assert(!queue.has_pending_messages());

  std::cout << "test_uart_only_messages: PASS\n";
}

static void test_uart_interleave_blocked() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageQueue queue;

  // Start multi-dword UART transport
  UartStreamTransportMessage uart{};
  uart.stream_id = 0;
  uart.common = make_common(DlUartMessageType::kStreamTransportMessage);
  uart.payload_dwords = {0x11111111U};
  queue.enqueue(uart);

  // Pop header to start transport
  auto dword1 = queue.pop_next_dword();
  assert(dword1.has_value());

  // Try to enqueue more UART during transport
  UartStreamCreditUpdate credit{};
  credit.stream_id = 0;
  credit.common = make_common(DlUartMessageType::kStreamCreditUpdate);
  queue.enqueue(credit);

  // Next pop should be payload, not the new credit message
  auto dword2 = queue.pop_next_dword();
  assert(dword2.has_value());

  // Now pop the credit message
  auto dword3 = queue.pop_next_dword();
  assert(dword3.has_value());

  std::cout << "test_uart_interleave_blocked: PASS\n";
}

static void test_tl_rate_notification_serialization() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageQueue queue;

  TlRateNotification msg{};
  msg.rate = 0x5555;
  msg.ack = false;
  msg.common = make_common(DlBasicMessageType::kTlRateNotification);
  queue.enqueue(msg);

  auto dword = queue.pop_next_dword();
  assert(dword.has_value());

  auto result = deserialize_tl_rate_notification(*dword);
  assert(result.has_value());
  assert(result->rate == msg.rate);
  assert(result->ack == msg.ack);

  std::cout << "test_tl_rate_notification_serialization: PASS\n";
}

static void test_pop_from_none_group() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageQueue queue;

  // Empty queue - pop returns nullopt
  auto result = queue.pop_next_dword();
  assert(!result.has_value());

  std::cout << "test_pop_from_none_group: PASS\n";
}

static void test_all_groups_round_robin() {
  UALINK_TRACE_SCOPED(__func__);

  DlMessageQueue queue;

  // Add 2 messages to each group
  for (int i = 0; i < 2; ++i) {
    NoOpMessage nop{};
    nop.common = make_common(DlBasicMessageType::kNoOp);
    queue.enqueue(nop);

    ChannelNegotiation cn{};
    cn.common = make_common(DlControlMessageType::kChannelOnlineOfflineNegotiation);
    queue.enqueue(cn);

    UartStreamCreditUpdate uart{};
    uart.stream_id = 0;
    uart.common = make_common(DlUartMessageType::kStreamCreditUpdate);
    queue.enqueue(uart);
  }

  // Pop all 6 messages
  for (int i = 0; i < 6; ++i) {
    auto dword = queue.pop_next_dword();
    assert(dword.has_value());
  }

  auto stats = queue.get_stats();
  assert(stats.basic_sent == 2);
  assert(stats.control_sent == 2);
  assert(stats.uart_sent == 2);
  assert(!queue.has_pending_messages());

  std::cout << "test_all_groups_round_robin: PASS\n";
}

int main() {
  UALINK_TRACE_SCOPED(__func__);

  test_enqueue_and_stats();
  test_round_robin_basic_order();
  test_round_robin_continues_after_wrap();
  test_empty_queue();
  test_uart_stream_transport_multi_dword();
  test_uart_blocking_other_groups();
  test_serialization_roundtrip();
  test_multiple_messages_same_group();
  test_device_id_message_serialization();
  test_port_id_message_serialization();
  test_reset_stats();
  test_uart_credit_update_serialization();
  test_uart_reset_request_serialization();
  test_uart_reset_response_serialization();
  test_channel_negotiation_serialization();
  test_uart_transport_single_payload();
  test_skip_groups_without_messages();
  test_uart_only_messages();
  test_uart_interleave_blocked();
  test_tl_rate_notification_serialization();
  test_pop_from_none_group();
  test_all_groups_round_robin();

  std::cout << "\nAll DlMessageQueue tests passed!\n";
  return 0;
}
