#include <cassert>
#include <print>

#include "ualink/tl_dl_serializer.h"
#include "ualink/tl_flit_builder.h"

using namespace ualink::tl;
using namespace ualink::dl;

// =============================================================================
// Test Cases
// =============================================================================

static void test_serialize_single_tl_flit() {
  std::println("test_serialize_single_tl_flit");

  TlFlitBuilder builder;
  TlDlSerializer serializer;

  // Create a simple read request
  UncompressedRequestField req{};
  req.cmd = 0x03;  // Read
  req.vchan = 0;
  req.tag = 42;
  req.pool = false;
  req.len = 0;
  req.addr = 0x1000;
  req.srcaccid = 1;
  req.dstaccid = 2;
  req.numbeats = 0;

  auto tl_flits = builder.build_read_request(req);
  assert(tl_flits.size() == 1);

  // Serialize to DL
  auto dl_flit = serializer.serialize_single(tl_flits[0]);

  // Verify stats
  assert(serializer.tl_flits_serialized() == 1);
  assert(serializer.dl_flits_generated() == 1);

  // DL flit should have payload with TL flit data
  // First 64 bytes of payload should contain the TL flit
  assert(dl_flit.payload.size() == kDlPayloadBytes);
}

static void test_serialize_multiple_tl_flits() {
  std::println("test_serialize_multiple_tl_flits");

  TlFlitBuilder builder;
  TlDlSerializer serializer;

  // Create multiple read requests
  std::vector<TlFlitComplete> all_tl_flits;

  for (int i = 0; i < 5; ++i) {
    UncompressedRequestField req{};
    req.cmd = 0x03;
    req.tag = 10 + i;
    req.addr = 0x1000 + (i * 0x100);
    req.srcaccid = 1;
    req.dstaccid = 2;

    auto tl_flits = builder.build_read_request(req);
    all_tl_flits.insert(all_tl_flits.end(), tl_flits.begin(), tl_flits.end());
  }

  assert(all_tl_flits.size() == 5);

  // Serialize all TL flits
  auto dl_flits = serializer.serialize(all_tl_flits);

  // Should fit into 1 DL flit (628 bytes can hold 9 TL flits)
  assert(dl_flits.size() == 1);
  assert(serializer.tl_flits_serialized() == 5);
  assert(serializer.dl_flits_generated() == 1);
}

static void test_serialize_write_with_data() {
  std::println("test_serialize_write_with_data");

  TlFlitBuilder builder;
  TlDlSerializer serializer;

  UncompressedRequestField req{};
  req.cmd = 0x28;  // Write
  req.tag = 100;
  req.len = 0;
  req.addr = 0x2000;
  req.srcaccid = 1;
  req.dstaccid = 2;
  req.numbeats = 1;

  // Create 1 beat of data
  std::vector<std::array<std::byte, 64>> data_beats;
  std::array<std::byte, 64> beat{};
  beat[0] = std::byte{0xAA};
  beat[1] = std::byte{0xBB};
  data_beats.push_back(beat);

  auto tl_flits = builder.build_write_request(req, data_beats);

  // Should generate 2 TL flits (control+data, NOP+data swapped)
  assert(tl_flits.size() == 2);

  // Serialize to DL
  auto dl_flits = serializer.serialize(tl_flits);

  // Should fit into 1 DL flit
  assert(dl_flits.size() == 1);
}

static void test_deserialize_single_tl_flit() {
  std::println("test_deserialize_single_tl_flit");

  TlFlitBuilder builder;
  TlDlSerializer serializer;
  TlDlDeserializer deserializer;

  // Create and serialize
  UncompressedRequestField req{};
  req.cmd = 0x03;
  req.tag = 50;
  req.addr = 0x3000;
  req.srcaccid = 1;
  req.dstaccid = 2;

  auto tl_flits = builder.build_read_request(req);
  auto dl_flit = serializer.serialize_single(tl_flits[0]);

  // Deserialize
  auto recovered_tl_flits = deserializer.deserialize(dl_flit);

  // Should recover 1 TL flit
  assert(recovered_tl_flits.size() == 1);
  assert(deserializer.dl_flits_processed() == 1);
  assert(deserializer.tl_flits_extracted() == 1);

  // Verify structure
  assert(std::holds_alternative<ControlHalfFlit>(recovered_tl_flits[0].lower_half));
}

static void test_round_trip_multiple_flits() {
  std::println("test_round_trip_multiple_flits");

  TlFlitBuilder builder;
  TlDlSerializer serializer;
  TlDlDeserializer deserializer;

  // Create multiple requests
  std::vector<TlFlitComplete> original_tl_flits;

  for (int i = 0; i < 3; ++i) {
    UncompressedRequestField req{};
    req.cmd = 0x03;
    req.tag = 20 + i;
    req.addr = 0x4000 + (i * 0x100);
    req.srcaccid = 1;
    req.dstaccid = 2;

    auto tl_flits = builder.build_read_request(req);
    original_tl_flits.insert(original_tl_flits.end(), tl_flits.begin(), tl_flits.end());
  }

  assert(original_tl_flits.size() == 3);

  // Serialize
  auto dl_flits = serializer.serialize(original_tl_flits);
  assert(dl_flits.size() == 1);

  // Deserialize
  auto recovered_tl_flits = deserializer.deserialize(dl_flits[0]);

  // Should recover all 3 TL flits
  assert(recovered_tl_flits.size() == 3);
}

static void test_serialize_flow_control() {
  std::println("test_serialize_flow_control");

  TlFlitBuilder builder;
  TlDlSerializer serializer;

  FlowControlNopField fc{};
  fc.req_cmd = 2;
  fc.rsp_cmd = 1;
  fc.req_data = 4;
  fc.rsp_data = 3;

  auto tl_flits = builder.build_flow_control(fc);
  assert(tl_flits.size() == 1);

  [[maybe_unused]] auto dl_flit = serializer.serialize_single(tl_flits[0]);

  // Should have serialized successfully
  assert(serializer.tl_flits_serialized() >= 1);
}

static void test_serialize_many_tl_flits_multiple_dl_flits() {
  std::println("test_serialize_many_tl_flits_multiple_dl_flits");

  TlFlitBuilder builder;
  TlDlSerializer serializer;

  // Create 20 read requests (will need multiple DL flits)
  std::vector<TlFlitComplete> all_tl_flits;

  for (int i = 0; i < 20; ++i) {
    UncompressedRequestField req{};
    req.cmd = 0x03;
    req.tag = i;
    req.addr = 0x5000 + (i * 0x40);
    req.srcaccid = 1;
    req.dstaccid = 2;

    auto tl_flits = builder.build_read_request(req);
    all_tl_flits.insert(all_tl_flits.end(), tl_flits.begin(), tl_flits.end());
  }

  assert(all_tl_flits.size() == 20);

  // Serialize
  auto dl_flits = serializer.serialize(all_tl_flits);

  // 628 bytes / 64 bytes = 9.8 TL flits per DL flit
  // 20 TL flits / 9 per DL flit ≈ 3 DL flits
  assert(dl_flits.size() >= 2 && dl_flits.size() <= 3);
  assert(serializer.tl_flits_serialized() == 20);
}

static void test_stats_reset() {
  std::println("test_stats_reset");

  TlDlSerializer serializer;
  TlDlDeserializer deserializer;

  // Do some work
  TlFlitBuilder builder;
  UncompressedRequestField req{};
  req.cmd = 0x03;
  auto tl_flits = builder.build_read_request(req);
  auto dl_flit = serializer.serialize_single(tl_flits[0]);
  [[maybe_unused]] auto recovered = deserializer.deserialize(dl_flit);

  assert(serializer.tl_flits_serialized() >= 1);
  assert(deserializer.tl_flits_extracted() >= 1);

  // Reset stats
  serializer.reset_stats();
  deserializer.reset_stats();

  assert(serializer.tl_flits_serialized() == 0);
  assert(serializer.dl_flits_generated() == 0);
  assert(deserializer.dl_flits_processed() == 0);
  assert(deserializer.tl_flits_extracted() == 0);
}

static void test_mixed_requests_and_responses() {
  std::println("test_mixed_requests_and_responses");

  TlFlitBuilder builder;
  TlDlSerializer serializer;
  TlDlDeserializer deserializer;

  std::vector<TlFlitComplete> all_tl_flits;

  // Add a read request
  {
    UncompressedRequestField req{};
    req.cmd = 0x03;
    req.tag = 1;
    req.addr = 0x1000;
    req.srcaccid = 1;
    req.dstaccid = 2;
    auto tl_flits = builder.build_read_request(req);
    all_tl_flits.insert(all_tl_flits.end(), tl_flits.begin(), tl_flits.end());
  }

  // Add a write response
  {
    UncompressedResponseField rsp{};
    rsp.vchan = 0;
    rsp.tag = 2;
    rsp.status = 0;
    rsp.rd_wr = false;
    rsp.srcaccid = 2;
    rsp.dstaccid = 1;
    auto tl_flits = builder.build_write_response(rsp);
    all_tl_flits.insert(all_tl_flits.end(), tl_flits.begin(), tl_flits.end());
  }

  // Serialize and deserialize
  auto dl_flits = serializer.serialize(all_tl_flits);
  assert(dl_flits.size() == 1);

  auto recovered_tl_flits = deserializer.deserialize(dl_flits[0]);
  assert(recovered_tl_flits.size() == 2);
}

// =============================================================================
// Main Test Runner
// =============================================================================

int main() {
  test_serialize_single_tl_flit();
  test_serialize_multiple_tl_flits();
  test_serialize_write_with_data();
  test_deserialize_single_tl_flit();
  test_round_trip_multiple_flits();
  test_serialize_flow_control();
  test_serialize_many_tl_flits_multiple_dl_flits();
  test_stats_reset();
  test_mixed_requests_and_responses();

  std::println("All TL-DL integration tests passed!");
  return 0;
}
