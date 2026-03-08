#include "ualink/tl_flit_builder.h"

#include <cassert>
#include <print>

using namespace ualink::tl;

// =============================================================================
// Test Cases
// =============================================================================

static void test_build_read_request() {
  std::println("test_build_read_request");

  TlFlitBuilder builder;

  UncompressedRequestField req{};
  req.cmd = 0x03;  // Read
  req.vchan = 0;
  req.tag = 42;
  req.pool = false;
  req.attr = 0xFF;
  req.len = 3;  // 4 doublewords = 32 bytes
  req.addr = 0x1000;
  req.srcaccid = 1;
  req.dstaccid = 2;
  req.numbeats = 0;  // No data with read request

  auto flits = builder.build_read_request(req);

  // Should get 1 flit: control + mandatory NOP
  assert(flits.size() == 1);

  // Lower half should be control
  assert(std::holds_alternative<ControlHalfFlit>(flits[0].lower_half));

  // Upper half should be control (mandatory NOP)
  assert(std::holds_alternative<ControlHalfFlit>(flits[0].upper_half));
}

static void test_build_write_request_single_beat() {
  std::println("test_build_write_request_single_beat");

  TlFlitBuilder builder;

  UncompressedRequestField req{};
  req.cmd = 0x28;  // Write
  req.vchan = 0;
  req.tag = 100;
  req.pool = false;
  req.attr = 0x0F;
  req.len = 0;  // 1 doubleword
  req.addr = 0x2000;
  req.srcaccid = 1;
  req.dstaccid = 2;
  req.numbeats = 1;  // 1 beat of data

  // Create 1 beat of data (64 bytes)
  std::vector<std::array<std::byte, 64>> data_beats;
  std::array<std::byte, 64> beat1{};
  beat1[0] = std::byte{0xAA};
  beat1[1] = std::byte{0xBB};
  data_beats.push_back(beat1);

  auto flits = builder.build_write_request(req, data_beats);

  // Should get 2 flits:
  // Flit 0: control + data_lower
  // Flit 1: NOP control + data_upper (swap rule)
  assert(flits.size() == 2);

  // First flit: control in lower, data in upper
  assert(std::holds_alternative<ControlHalfFlit>(flits[0].lower_half));
  assert(std::holds_alternative<DataHalfFlit>(flits[0].upper_half));

  // Second flit: NOP control in lower, data in upper (swapped)
  assert(std::holds_alternative<ControlHalfFlit>(flits[1].lower_half));
  assert(std::holds_alternative<DataHalfFlit>(flits[1].upper_half));
}

static void test_build_write_request_multi_beat() {
  std::println("test_build_write_request_multi_beat");

  TlFlitBuilder builder;

  UncompressedRequestField req{};
  req.cmd = 0x28;  // Write
  req.vchan = 0;
  req.tag = 200;
  req.pool = false;
  req.len = 15;  // 16 doublewords = 128 bytes
  req.addr = 0x3000;
  req.srcaccid = 1;
  req.dstaccid = 2;
  req.numbeats = 2;  // 2 beats of data

  // Create 2 beats of data
  std::vector<std::array<std::byte, 64>> data_beats;
  for (int i = 0; i < 2; ++i) {
    std::array<std::byte, 64> beat{};
    beat[0] = std::byte{static_cast<std::uint8_t>(0xA0 + i)};
    data_beats.push_back(beat);
  }

  auto flits = builder.build_write_request(req, data_beats);

  // Should get 3 flits:
  // Flit 0: control + data[0].lower
  // Flit 1: data[0].upper + data[1].lower
  // Flit 2: NOP control + data[1].upper (swap)
  assert(flits.size() == 3);
}

static void test_build_read_response() {
  std::println("test_build_read_response");

  TlFlitBuilder builder;

  UncompressedResponseField rsp{};
  rsp.vchan = 0;
  rsp.tag = 42;
  rsp.pool = false;
  rsp.len = 0;
  rsp.offset = 0;
  rsp.status = 0;    // OKAY
  rsp.rd_wr = true;  // Read response
  rsp.last = true;
  rsp.srcaccid = 2;
  rsp.dstaccid = 1;

  // Create 1 beat of response data
  std::vector<std::array<std::byte, 64>> data_beats;
  std::array<std::byte, 64> beat{};
  beat[0] = std::byte{0xDD};
  beat[1] = std::byte{0xEE};
  data_beats.push_back(beat);

  auto flits = builder.build_read_response(rsp, data_beats);

  // Should get 2 flits (control + 2 data half-flits with swap)
  assert(flits.size() == 2);
}

static void test_build_write_response() {
  std::println("test_build_write_response");

  TlFlitBuilder builder;

  UncompressedResponseField rsp{};
  rsp.vchan = 0;
  rsp.tag = 100;
  rsp.pool = false;
  rsp.status = 0;     // OKAY
  rsp.rd_wr = false;  // Write response
  rsp.last = false;
  rsp.srcaccid = 2;
  rsp.dstaccid = 1;

  auto flits = builder.build_write_response(rsp);

  // Should get 1 flit: control + mandatory NOP
  assert(flits.size() == 1);
}

static void test_build_compressed_read_request() {
  std::println("test_build_compressed_read_request");

  TlFlitBuilder builder;

  CompressedRequestField req{};
  req.cmd = 0b000;  // Compressed Read
  req.vchan = 0;
  req.tag = 50;
  req.pool = false;
  req.len = 0;  // 64B
  req.metadata = 0;
  req.addr = 0x100;
  req.srcaccid = 1;
  req.dstaccid = 2;
  req.cway = 0;

  auto flits = builder.build_compressed_read_request(req);

  // Should get 1 flit: control + mandatory NOP
  assert(flits.size() == 1);
}

static void test_build_compressed_write_request() {
  std::println("test_build_compressed_write_request");

  TlFlitBuilder builder;

  CompressedRequestField req{};
  req.cmd = 0b100;  // Compressed Write
  req.vchan = 0;
  req.tag = 60;
  req.pool = false;
  req.len = 0;  // 64B (encoded as 00)
  req.metadata = 0;
  req.addr = 0x200;
  req.srcaccid = 1;
  req.dstaccid = 2;
  req.cway = 0;

  // Create 1 beat of data
  std::vector<std::array<std::byte, 64>> data_beats;
  std::array<std::byte, 64> beat{};
  beat[0] = std::byte{0xCC};
  data_beats.push_back(beat);

  auto flits = builder.build_compressed_write_request(req, data_beats);

  // Should get 2 flits (control + 2 data half-flits with swap)
  assert(flits.size() == 2);
}

static void test_build_flow_control() {
  std::println("test_build_flow_control");

  TlFlitBuilder builder;

  FlowControlNopField fc{};
  fc.req_cmd = 2;
  fc.rsp_cmd = 1;
  fc.req_data = 4;
  fc.rsp_data = 3;

  auto flits = builder.build_flow_control(fc);

  // Should get 1 flit: FC control + mandatory NOP
  assert(flits.size() == 1);
}

static void test_build_mixed_control() {
  std::println("test_build_mixed_control");

  TlFlitBuilder builder;

  std::vector<ControlField> fields;

  // Add a compressed response at sector 0
  {
    ControlField cf;
    CompressedSingleBeatReadResponseField rsp{};
    rsp.vchan = 0;
    rsp.tag = 10;
    rsp.pool = false;
    rsp.dstaccid = 1;
    rsp.offset = 0;
    rsp.last = true;
    cf.field = rsp;
    cf.start_sector = 0;
    fields.push_back(cf);
  }

  // Add a flow control at sector 1
  {
    ControlField cf;
    FlowControlNopField fc{};
    fc.req_cmd = 1;
    cf.field = fc;
    cf.start_sector = 1;
    fields.push_back(cf);
  }

  auto flits = builder.build_mixed_control(fields);

  // Should get 1 flit: mixed control + mandatory NOP
  assert(flits.size() == 1);
}

static void test_beats_to_half_flits_conversion() {
  std::println("test_beats_to_half_flits_conversion");

  TlFlitBuilder builder;

  // Create a simple write to test data conversion
  UncompressedRequestField req{};
  req.cmd = 0x28;
  req.numbeats = 1;

  std::vector<std::array<std::byte, 64>> data_beats;
  std::array<std::byte, 64> beat{};

  // Fill with pattern
  for (int i = 0; i < 64; ++i) {
    beat[i] = std::byte{static_cast<std::uint8_t>(i)};
  }
  data_beats.push_back(beat);

  auto flits = builder.build_write_request(req, data_beats);

  // Verify data was split correctly into two half-flits
  assert(flits.size() == 2);

  // Check first data half-flit (upper half of first flit)
  auto& first_flit_upper = flits[0].upper_half;
  assert(std::holds_alternative<DataHalfFlit>(first_flit_upper));
  const auto& data1 = std::get<DataHalfFlit>(first_flit_upper);
  assert(data1.data[0] == std::byte{0});
  assert(data1.data[31] == std::byte{31});

  // Check second data half-flit (upper half of second flit, swapped)
  auto& second_flit_upper = flits[1].upper_half;
  assert(std::holds_alternative<DataHalfFlit>(second_flit_upper));
  const auto& data2 = std::get<DataHalfFlit>(second_flit_upper);
  assert(data2.data[0] == std::byte{32});
  assert(data2.data[31] == std::byte{63});
}

// =============================================================================
// Main Test Runner
// =============================================================================

int main() {
  test_build_read_request();
  test_build_write_request_single_beat();
  test_build_write_request_multi_beat();
  test_build_read_response();
  test_build_write_response();
  test_build_compressed_read_request();
  test_build_compressed_write_request();
  test_build_flow_control();
  test_build_mixed_control();
  test_beats_to_half_flits_conversion();

  std::println("All TL flit builder tests passed!");
  return 0;
}
