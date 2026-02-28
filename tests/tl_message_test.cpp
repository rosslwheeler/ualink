#include "ualink/tl_message.h"

#include <cassert>
#include <print>

using namespace ualink::tl;

// =============================================================================
// Test Cases
// =============================================================================

static void test_nop_message() {
  std::println("test_nop_message");

  auto msg = TlMessageHandler::create_nop();

  assert(msg.type == TlMessageType::kNop);

  // Serialize
  auto bytes = msg.serialize();
  assert(bytes[0] == std::byte{0x00});

  // All payload bytes should be zero
  for (std::size_t i = 1; i < kTlMessageHalfFlitBytes; ++i) {
    assert(bytes[i] == std::byte{0x00});
  }

  // Deserialize
  auto parsed = TlMessageHalfFlit::deserialize(bytes);
  assert(parsed.has_value());
  assert(parsed->type == TlMessageType::kNop);
}

static void test_initial_credit_release_complete_without_shared_mode() {
  std::println("test_initial_credit_release_complete_without_shared_mode");

  auto msg = TlMessageHandler::create_initial_credit_release_complete(false);

  assert(msg.type == TlMessageType::kInitialCreditReleaseComplete);

  // Serialize
  auto bytes = msg.serialize();
  assert(bytes[0] == std::byte{0x01});
  assert(bytes[1] == std::byte{0x00});  // Shared mode bit = 0

  // Deserialize
  auto parsed = TlMessageHalfFlit::deserialize(bytes);
  assert(parsed.has_value());
  assert(parsed->type == TlMessageType::kInitialCreditReleaseComplete);

  // Extract payload
  auto payload = InitialCreditReleaseCompletePayload::from_message(*parsed);
  assert(payload.has_value());
  assert(payload->shared_data_buffer_mode == false);
}

static void test_initial_credit_release_complete_with_shared_mode() {
  std::println("test_initial_credit_release_complete_with_shared_mode");

  auto msg = TlMessageHandler::create_initial_credit_release_complete(true);

  assert(msg.type == TlMessageType::kInitialCreditReleaseComplete);

  // Serialize
  auto bytes = msg.serialize();
  assert(bytes[0] == std::byte{0x01});
  assert(bytes[1] == std::byte{0x01});  // Shared mode bit = 1

  // Deserialize
  auto parsed = TlMessageHalfFlit::deserialize(bytes);
  assert(parsed.has_value());

  // Extract payload
  auto payload = InitialCreditReleaseCompletePayload::from_message(*parsed);
  assert(payload.has_value());
  assert(payload->shared_data_buffer_mode == true);
}

static void test_poisoned_data_message() {
  std::println("test_poisoned_data_message");

  // Create test data
  std::array<std::byte, kTlMessagePayloadBytes> test_data;
  for (std::size_t i = 0; i < test_data.size(); ++i) {
    test_data[i] = static_cast<std::byte>(i & 0xFF);
  }

  auto msg = TlMessageHandler::create_poisoned_data(test_data);

  assert(msg.type == TlMessageType::kPoisonedData);

  // Serialize
  auto bytes = msg.serialize();
  assert(bytes[0] == std::byte{0x20});

  // Verify payload matches test data
  for (std::size_t i = 0; i < kTlMessagePayloadBytes; ++i) {
    assert(bytes[i + 1] == test_data[i]);
  }

  // Deserialize
  auto parsed = TlMessageHalfFlit::deserialize(bytes);
  assert(parsed.has_value());
  assert(parsed->type == TlMessageType::kPoisonedData);

  // Extract payload
  auto payload = PoisonedDataPayload::from_message(*parsed);
  assert(payload.has_value());

  // Verify payload data matches
  for (std::size_t i = 0; i < kTlMessagePayloadBytes; ++i) {
    assert(payload->data[i] == test_data[i]);
  }
}

static void test_message_type_validation() {
  std::println("test_message_type_validation");

  // Valid types
  assert(TlMessageHandler::is_valid_message_type(TlMessageType::kNop));
  assert(TlMessageHandler::is_valid_message_type(TlMessageType::kInitialCreditReleaseComplete));
  assert(TlMessageHandler::is_valid_message_type(TlMessageType::kPoisonedData));

  // Invalid types
  assert(!TlMessageHandler::is_valid_message_type(static_cast<TlMessageType>(0x02)));
  assert(!TlMessageHandler::is_valid_message_type(static_cast<TlMessageType>(0xFF)));
}

static void test_deserialize_invalid_type() {
  std::println("test_deserialize_invalid_type");

  std::array<std::byte, kTlMessageHalfFlitBytes> bytes = {};
  bytes[0] = std::byte{0x99};  // Invalid type

  auto parsed = TlMessageHalfFlit::deserialize(bytes);
  assert(!parsed.has_value());
}

static void test_get_message_type() {
  std::println("test_get_message_type");

  auto nop = TlMessageHandler::create_nop();
  auto type = TlMessageHandler::get_message_type(nop);
  assert(type.has_value());
  assert(*type == TlMessageType::kNop);

  auto credit_msg = TlMessageHandler::create_initial_credit_release_complete(false);
  type = TlMessageHandler::get_message_type(credit_msg);
  assert(type.has_value());
  assert(*type == TlMessageType::kInitialCreditReleaseComplete);

  std::array<std::byte, kTlMessagePayloadBytes> data = {};
  auto poison_msg = TlMessageHandler::create_poisoned_data(data);
  type = TlMessageHandler::get_message_type(poison_msg);
  assert(type.has_value());
  assert(*type == TlMessageType::kPoisonedData);
}

static void test_round_trip_nop() {
  std::println("test_round_trip_nop");

  auto original = TlMessageHandler::create_nop();
  auto bytes = original.serialize();
  auto parsed = TlMessageHalfFlit::deserialize(bytes);

  assert(parsed.has_value());
  assert(parsed->type == original.type);

  // Verify all payload bytes are preserved
  for (std::size_t i = 0; i < kTlMessagePayloadBytes; ++i) {
    assert(parsed->payload[i] == original.payload[i]);
  }
}

static void test_round_trip_credit_release() {
  std::println("test_round_trip_credit_release");

  auto original = TlMessageHandler::create_initial_credit_release_complete(true);
  auto bytes = original.serialize();
  auto parsed = TlMessageHalfFlit::deserialize(bytes);

  assert(parsed.has_value());
  assert(parsed->type == original.type);

  auto original_payload = InitialCreditReleaseCompletePayload::from_message(original);
  auto parsed_payload = InitialCreditReleaseCompletePayload::from_message(*parsed);

  assert(original_payload.has_value());
  assert(parsed_payload.has_value());
  assert(parsed_payload->shared_data_buffer_mode == original_payload->shared_data_buffer_mode);
}

static void test_round_trip_poisoned_data() {
  std::println("test_round_trip_poisoned_data");

  std::array<std::byte, kTlMessagePayloadBytes> test_data;
  for (std::size_t i = 0; i < test_data.size(); ++i) {
    test_data[i] = static_cast<std::byte>((i * 7) & 0xFF);
  }

  auto original = TlMessageHandler::create_poisoned_data(test_data);
  auto bytes = original.serialize();
  auto parsed = TlMessageHalfFlit::deserialize(bytes);

  assert(parsed.has_value());
  assert(parsed->type == original.type);

  auto original_payload = PoisonedDataPayload::from_message(original);
  auto parsed_payload = PoisonedDataPayload::from_message(*parsed);

  assert(original_payload.has_value());
  assert(parsed_payload.has_value());

  for (std::size_t i = 0; i < kTlMessagePayloadBytes; ++i) {
    assert(parsed_payload->data[i] == original_payload->data[i]);
  }
}

static void test_message_size() {
  std::println("test_message_size");

  auto msg = TlMessageHandler::create_nop();
  auto bytes = msg.serialize();

  // TL Message half-flit must be exactly 32 bytes
  assert(bytes.size() == 32);
  assert(kTlMessageHalfFlitBytes == 32);
  assert(kTlMessagePayloadBytes == 31);
}

static void test_wrong_type_extraction() {
  std::println("test_wrong_type_extraction");

  // Try to extract Credit Release from NOP
  auto nop = TlMessageHandler::create_nop();
  auto credit_payload = InitialCreditReleaseCompletePayload::from_message(nop);
  assert(!credit_payload.has_value());

  // Try to extract Poisoned Data from NOP
  auto poison_payload = PoisonedDataPayload::from_message(nop);
  assert(!poison_payload.has_value());

  // Try to extract NOP from Credit Release
  auto credit_msg = TlMessageHandler::create_initial_credit_release_complete(true);
  auto nop_from_credit = (credit_msg.type == TlMessageType::kNop);
  assert(!nop_from_credit);
}

static void test_handler_statistics() {
  std::println("test_handler_statistics");

  TlMessageHandler handler;

  assert(handler.messages_created() == 0);
  assert(handler.messages_parsed() == 0);

  handler.record_message_created();
  handler.record_message_created();
  handler.record_message_parsed();

  assert(handler.messages_created() == 2);
  assert(handler.messages_parsed() == 1);

  handler.reset_stats();

  assert(handler.messages_created() == 0);
  assert(handler.messages_parsed() == 0);
}

static void test_poisoned_data_with_zeros() {
  std::println("test_poisoned_data_with_zeros");

  std::array<std::byte, kTlMessagePayloadBytes> zero_data = {};

  auto msg = TlMessageHandler::create_poisoned_data(zero_data);
  auto bytes = msg.serialize();

  assert(bytes[0] == std::byte{0x20});
  for (std::size_t i = 1; i < kTlMessageHalfFlitBytes; ++i) {
    assert(bytes[i] == std::byte{0x00});
  }

  auto parsed = TlMessageHalfFlit::deserialize(bytes);
  assert(parsed.has_value());

  auto payload = PoisonedDataPayload::from_message(*parsed);
  assert(payload.has_value());

  for (const auto& byte : payload->data) {
    assert(byte == std::byte{0x00});
  }
}

static void test_credit_release_reserved_bits() {
  std::println("test_credit_release_reserved_bits");

  InitialCreditReleaseCompletePayload payload;
  payload.shared_data_buffer_mode = true;

  // Reserved bytes should be zero
  for (const auto& byte : payload.reserved) {
    assert(byte == std::byte{0x00});
  }

  auto msg = payload.to_message();
  auto bytes = msg.serialize();

  // Verify reserved bytes are zero in serialized form
  for (std::size_t i = 2; i < kTlMessageHalfFlitBytes; ++i) {
    assert(bytes[i] == std::byte{0x00});
  }
}

// =============================================================================
// Main Test Runner
// =============================================================================

int main() {
  test_nop_message();
  test_initial_credit_release_complete_without_shared_mode();
  test_initial_credit_release_complete_with_shared_mode();
  test_poisoned_data_message();
  test_message_type_validation();
  test_deserialize_invalid_type();
  test_get_message_type();
  test_round_trip_nop();
  test_round_trip_credit_release();
  test_round_trip_poisoned_data();
  test_message_size();
  test_wrong_type_extraction();
  test_handler_statistics();
  test_poisoned_data_with_zeros();
  test_credit_release_reserved_bits();

  std::println("All TL message tests passed!");
  return 0;
}
