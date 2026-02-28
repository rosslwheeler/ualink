#include "ualink/tl_half_flit.h"

#include <cassert>
#include <print>

using namespace ualink::tl;

// =============================================================================
// Helper Functions
// =============================================================================

static ControlHalfFlit create_nop_control() {
  ControlHalfFlit control;
  ControlField cf;
  cf.field = FlowControlNopField{};
  cf.start_sector = 0;
  control.fields.push_back(cf);
  return control;
}

static ControlHalfFlit create_simple_read_request() {
  ControlHalfFlit control;
  ControlField cf;

  UncompressedRequestField req{};
  req.cmd = 0x03;  // Read command
  req.vchan = 0;
  req.asi = 0;
  req.tag = 42;
  req.pool = false;
  req.attr = 0xFF;  // All bytes enabled
  req.len = 0;      // 1 doubleword
  req.metadata = 0;
  req.addr = 0x1000;
  req.srcaccid = 1;
  req.dstaccid = 2;
  req.cload = false;
  req.cway = 0;
  req.numbeats = 0;  // No data with read request

  cf.field = req;
  cf.start_sector = 0;  // Starts at sector 0, occupies sectors 0-3
  control.fields.push_back(cf);

  return control;
}

static ControlHalfFlit create_write_request_with_data() {
  ControlHalfFlit control;
  ControlField cf;

  UncompressedRequestField req{};
  req.cmd = 0x28;  // Write command
  req.vchan = 0;
  req.asi = 0;
  req.tag = 100;
  req.pool = false;
  req.attr = 0x0F;  // Lower 4 bytes enabled
  req.len = 0;      // 1 doubleword
  req.metadata = 0;
  req.addr = 0x2000;
  req.srcaccid = 1;
  req.dstaccid = 2;
  req.cload = false;
  req.cway = 0;
  req.numbeats = 1;  // 1 beat of data (64B)

  cf.field = req;
  cf.start_sector = 0;
  control.fields.push_back(cf);

  return control;
}

static ControlHalfFlit create_read_response() {
  ControlHalfFlit control;
  ControlField cf;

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
  rsp.spares = 0;

  cf.field = rsp;
  cf.start_sector = 0;  // Starts at sector 0, occupies sectors 0-1
  control.fields.push_back(cf);

  return control;
}

static ControlHalfFlit create_mixed_control() {
  ControlHalfFlit control;

  // Add a compressed response (1 sector) at sector 0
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
    control.fields.push_back(cf);
  }

  // Add a compressed request (2 sectors) at sector 1
  {
    ControlField cf;
    CompressedRequestField req{};
    req.cmd = 0b000;  // Read (compressed)
    req.vchan = 0;
    req.asi = 0;
    req.tag = 20;
    req.pool = false;
    req.len = 0;  // 64B
    req.metadata = 0;
    req.addr = 0x100;
    req.srcaccid = 1;
    req.dstaccid = 2;
    req.cway = 0;
    cf.field = req;
    cf.start_sector = 1;
    control.fields.push_back(cf);
  }

  // Add a flow control (1 sector) at sector 3
  {
    ControlField cf;
    FlowControlNopField fc{};
    fc.req_cmd = 1;
    fc.rsp_cmd = 0;
    fc.req_data = 2;
    fc.rsp_data = 0;
    cf.field = fc;
    cf.start_sector = 3;
    control.fields.push_back(cf);
  }

  return control;
}

// =============================================================================
// Test Cases
// =============================================================================

static void test_control_field_sector_count() {
  std::println("test_control_field_sector_count");

  {
    ControlField cf;
    cf.field = FlowControlNopField{};
    assert(cf.sector_count() == 1);
    assert(cf.ftype() == TlFieldType::kFlowControlNop);
  }

  {
    ControlField cf;
    cf.field = UncompressedRequestField{};
    assert(cf.sector_count() == 4);
    assert(cf.ftype() == TlFieldType::kUncompressedRequest);
  }

  {
    ControlField cf;
    cf.field = UncompressedResponseField{};
    assert(cf.sector_count() == 2);
    assert(cf.ftype() == TlFieldType::kUncompressedResponse);
  }

  {
    ControlField cf;
    cf.field = CompressedRequestField{};
    assert(cf.sector_count() == 2);
    assert(cf.ftype() == TlFieldType::kCompressedRequest);
  }

  {
    ControlField cf;
    cf.field = CompressedSingleBeatReadResponseField{};
    assert(cf.sector_count() == 1);
    assert(cf.ftype() == TlFieldType::kCompressedResponseSingleBeatRead);
  }

  {
    ControlField cf;
    cf.field = CompressedWriteOrMultiBeatReadResponseField{};
    assert(cf.sector_count() == 1);
    assert(cf.ftype() == TlFieldType::kCompressedResponseWriteOrMultiBeatRead);
  }
}

static void test_control_half_flit_serialize_deserialize() {
  std::println("test_control_half_flit_serialize_deserialize");

  // Create a simple NOP control
  ControlHalfFlit control = create_nop_control();

  // Serialize
  auto bytes = control.serialize();
  assert(bytes.size() == kHalfFlitBytes);

  // Deserialize
  auto control_opt = ControlHalfFlit::deserialize(bytes);
  assert(control_opt.has_value());

  // Verify fields match - NOP has ftype=0, so zero-padded remaining sectors
  // will also be parsed as NOPs. We just verify at least 1 field and it's NOP.
  assert(control_opt->fields.size() >= 1);
  assert(std::holds_alternative<FlowControlNopField>(control_opt->fields[0].field));
}

static void test_control_half_flit_has_data_requests() {
  std::println("test_control_half_flit_has_data_requests");

  // Read request - no data
  {
    auto control = create_simple_read_request();
    assert(control.has_data_requests() == false);
    assert(control.data_half_flit_count() == 0);
  }

  // Write request - has data
  {
    auto control = create_write_request_with_data();
    assert(control.has_data_requests() == true);
    assert(control.data_half_flit_count() == 2);  // 1 beat * 2 half-flits
  }

  // Response - has_data_requests() is false (only checks REQUEST fields)
  // but data_half_flit_count() returns the data implied by read response
  {
    auto control = create_read_response();
    assert(control.has_data_requests() == false);  // Checks requests only
    // Read response with len=0 means 1 beat = 2 data half-flits
    assert(control.data_half_flit_count() == 2);
  }
}

static void test_control_half_flit_data_count() {
  std::println("test_control_half_flit_data_count");

  ControlHalfFlit control;
  ControlField cf;

  // Write with 2 beats (128B)
  UncompressedRequestField req{};
  req.cmd = 0x28;
  req.numbeats = 2;
  cf.field = req;
  cf.start_sector = 0;
  control.fields.push_back(cf);

  assert(control.data_half_flit_count() == 4);  // 2 beats * 2 half-flits
}

static void test_message_half_flit_serialize_deserialize() {
  std::println("test_message_half_flit_serialize_deserialize");

  MessageHalfFlit msg;
  msg.msg_type = 0x01;               // Initial Credit Release Complete
  msg.payload[0] = std::byte{0x01};  // Shared data buffer mode enabled
  msg.payload[1] = std::byte{0xAB};

  // Serialize
  auto bytes = msg.serialize();
  assert(bytes.size() == kHalfFlitBytes);
  assert(bytes[0] == std::byte{0x01});
  assert(bytes[1] == std::byte{0x01});
  assert(bytes[2] == std::byte{0xAB});

  // Deserialize
  auto msg2 = MessageHalfFlit::deserialize(bytes);
  assert(msg2.msg_type == 0x01);
  assert(msg2.payload[0] == std::byte{0x01});
  assert(msg2.payload[1] == std::byte{0xAB});
}

static void test_tl_flit_complete_serialize() {
  std::println("test_tl_flit_complete_serialize");

  TlFlitComplete flit;

  // Lower half: control (NOP)
  flit.lower_half = create_nop_control();
  flit.lower_is_message = false;

  // Upper half: control (NOP)
  flit.upper_half = create_nop_control();
  flit.upper_is_message = false;

  // Serialize
  auto bytes = flit.serialize();
  assert(bytes.size() == 64);

  // Check message indicators
  assert(flit.message_indicators() == 0b00);
}

static void test_tl_flit_complete_with_message() {
  std::println("test_tl_flit_complete_with_message");

  TlFlitComplete flit;

  // Lower half: control
  flit.lower_half = create_nop_control();
  flit.lower_is_message = false;

  // Upper half: message
  MessageHalfFlit msg;
  msg.msg_type = 0x20;  // Poisoned Data
  flit.upper_half = msg;
  flit.upper_is_message = true;

  // Check message indicators
  assert(flit.message_indicators() == 0b10);  // M1 set, M0 clear
}

static void test_half_flit_sequencer_simple_control_no_data() {
  std::println("test_half_flit_sequencer_simple_control_no_data");

  HalfFlitSequencer sequencer;

  // Add a read request (no data)
  auto control = create_simple_read_request();
  auto flits = sequencer.add_control(std::move(control));

  // Should generate 1 flit immediately (control + mandatory NOP)
  assert(flits.size() == 1);

  // Lower half should be control
  assert(std::holds_alternative<ControlHalfFlit>(flits[0].lower_half));

  // Upper half should be control (mandatory NOP)
  assert(std::holds_alternative<ControlHalfFlit>(flits[0].upper_half));

  // No pending state
  assert(!sequencer.has_pending());
}

static void test_half_flit_sequencer_control_with_data() {
  std::println("test_half_flit_sequencer_control_with_data");

  HalfFlitSequencer sequencer;

  // Add a write request with data
  auto control = create_write_request_with_data();
  auto flits = sequencer.add_control(std::move(control));

  // Should NOT generate flits immediately (waiting for data)
  assert(flits.size() == 0);

  // Should have pending state
  assert(sequencer.has_pending());
}

static void test_half_flit_sequencer_flush() {
  std::println("test_half_flit_sequencer_flush");

  HalfFlitSequencer sequencer;

  // Add a write request with data
  auto control = create_write_request_with_data();
  (void) sequencer.add_control(std::move(control));

  // Flush
  auto flits = sequencer.flush();

  // Should generate 1 flit with mandatory NOP
  assert(flits.size() == 1);

  // No pending state
  assert(!sequencer.has_pending());
}

static void test_half_flit_sequencer_reset() {
  std::println("test_half_flit_sequencer_reset");

  HalfFlitSequencer sequencer;

  // Add a write request with data
  auto control = create_write_request_with_data();
  (void) sequencer.add_control(std::move(control));

  assert(sequencer.has_pending());

  // Reset
  sequencer.reset();

  // No pending state
  assert(!sequencer.has_pending());
}

static void test_mixed_control_fields() {
  std::println("test_mixed_control_fields");

  auto control = create_mixed_control();

  // Should have 3 fields
  assert(control.fields.size() == 3);

  // Serialize and deserialize
  auto bytes = control.serialize();
  auto control_opt = ControlHalfFlit::deserialize(bytes);
  assert(control_opt.has_value());

  // Should recover all 3 fields
  assert(control_opt->fields.size() >= 3);
}

static void test_data_half_flit_serialize_deserialize() {
  std::println("test_data_half_flit_serialize_deserialize");

  DataHalfFlit data;
  data.data[0] = std::byte{0xDE};
  data.data[1] = std::byte{0xAD};
  data.data[2] = std::byte{0xBE};
  data.data[3] = std::byte{0xEF};

  // Serialize
  auto bytes = data.serialize();
  assert(bytes.size() == kHalfFlitBytes);
  assert(bytes[0] == std::byte{0xDE});
  assert(bytes[1] == std::byte{0xAD});
  assert(bytes[2] == std::byte{0xBE});
  assert(bytes[3] == std::byte{0xEF});

  // Deserialize
  auto data2 = DataHalfFlit::deserialize(bytes);
  assert(data2.data[0] == std::byte{0xDE});
  assert(data2.data[1] == std::byte{0xAD});
  assert(data2.data[2] == std::byte{0xBE});
  assert(data2.data[3] == std::byte{0xEF});
}

static void test_half_flit_sequencer_data_sequencing() {
  std::println("test_half_flit_sequencer_data_sequencing");

  HalfFlitSequencer sequencer;

  // Add a write request with 1 beat of data (2 data half-flits)
  auto control = create_write_request_with_data();
  auto control_flits = sequencer.add_control(std::move(control));

  // Should not generate flits yet (waiting for data)
  assert(control_flits.size() == 0);
  assert(sequencer.has_pending());

  // Add first data half-flit
  DataHalfFlit data1;
  data1.data[0] = std::byte{0x11};
  auto flits1 = sequencer.add_data(std::move(data1));

  // Still waiting for second data half-flit
  assert(flits1.size() == 0);
  assert(sequencer.has_pending());

  // Add second data half-flit
  DataHalfFlit data2;
  data2.data[0] = std::byte{0x22};
  auto flits2 = sequencer.add_data(std::move(data2));

  // Should generate 1 flit: control + data1 in first flit, data2 swapped to upper half of second
  // flit Wait, for 2 data half-flits: control+data1, then we need swap rule Actually: 1 beat = 2
  // half-flits, so we get control+data1 in upper, then data2 needs to swap
  assert(flits2.size() == 2);

  // First flit: control in lower, data1 in upper
  assert(std::holds_alternative<ControlHalfFlit>(flits2[0].lower_half));
  assert(std::holds_alternative<DataHalfFlit>(flits2[0].upper_half));

  // Second flit: NOP control in lower (swap rule), data2 in upper
  assert(std::holds_alternative<ControlHalfFlit>(flits2[1].lower_half));
  assert(std::holds_alternative<DataHalfFlit>(flits2[1].upper_half));

  // No pending state
  assert(!sequencer.has_pending());
}

static void test_half_flit_sequencer_multi_beat_write() {
  std::println("test_half_flit_sequencer_multi_beat_write");

  HalfFlitSequencer sequencer;

  // Create a write request with 2 beats (4 data half-flits)
  ControlHalfFlit control;
  ControlField cf;
  UncompressedRequestField req{};
  req.cmd = 0x28;    // Write
  req.numbeats = 2;  // 2 beats = 4 data half-flits
  req.tag = 200;
  cf.field = req;
  cf.start_sector = 0;
  control.fields.push_back(cf);

  (void) sequencer.add_control(std::move(control));

  // Add 4 data half-flits
  for (int i = 0; i < 4; ++i) {
    DataHalfFlit data;
    data.data[0] = std::byte{static_cast<std::uint8_t>(0xA0 + i)};
    auto flits = sequencer.add_data(std::move(data));

    if (i < 3) {
      // Not all data yet
      assert(flits.size() == 0 || i == 3);
    }
  }

  // After 4th data half-flit, should have generated flits
  // Flit 1: control + data0
  // Flit 2: data1 + data2
  // Flit 3: NOP + data3 (swap rule)
  assert(!sequencer.has_pending());
}

static void test_half_flit_sequencer_swap_rule() {
  std::println("test_half_flit_sequencer_swap_rule");

  HalfFlitSequencer sequencer;

  // Create write with 3 data half-flits (odd number triggers swap)
  ControlHalfFlit control;
  ControlField cf;
  UncompressedRequestField req{};
  req.cmd = 0x28;
  req.numbeats = 2;  // Actually let's use 1 beat + partial = 3 half-flits for testing
  // Note: spec doesn't allow partial beats, but we can test the swap logic
  // Let's use 2 beats = 4 half-flits for proper test
  req.numbeats = 2;
  cf.field = req;
  cf.start_sector = 0;
  control.fields.push_back(cf);

  auto control_flits = sequencer.add_control(std::move(control));
  assert(control_flits.size() == 0);

  // Add data half-flits one by one
  std::vector<TlFlitComplete> all_flits;
  for (int i = 0; i < 4; ++i) {
    DataHalfFlit data;
    data.data[0] = std::byte{static_cast<std::uint8_t>(i)};
    auto flits = sequencer.add_data(std::move(data));
    all_flits.insert(all_flits.end(), flits.begin(), flits.end());
  }

  // Should have 3 flits total:
  // Flit 0: control + data[0]
  // Flit 1: data[1] + data[2]
  // Flit 2: NOP control + data[3] (swapped)
  assert(all_flits.size() == 3);

  // Check flit 2 has NOP in lower and data in upper (swap rule)
  assert(std::holds_alternative<ControlHalfFlit>(all_flits[2].lower_half));
  assert(std::holds_alternative<DataHalfFlit>(all_flits[2].upper_half));
}

static void test_control_half_flit_sector_alignment() {
  std::println("test_control_half_flit_sector_alignment");

  ControlHalfFlit control;

  // Add 4-sector request at sector 0
  {
    ControlField cf;
    cf.field = UncompressedRequestField{};
    cf.start_sector = 0;
    control.fields.push_back(cf);
  }

  // Add 2-sector response at sector 4
  {
    ControlField cf;
    cf.field = UncompressedResponseField{};
    cf.start_sector = 4;
    control.fields.push_back(cf);
  }

  // Add 1-sector FC at sector 6
  {
    ControlField cf;
    cf.field = FlowControlNopField{};
    cf.start_sector = 6;
    control.fields.push_back(cf);
  }

  // Add 1-sector compressed response at sector 7
  {
    ControlField cf;
    cf.field = CompressedSingleBeatReadResponseField{};
    cf.start_sector = 7;
    control.fields.push_back(cf);
  }

  // Total sectors used: 4 + 2 + 1 + 1 = 8 (full half-flit)
  assert(control.fields.size() == 4);

  // Serialize and deserialize
  auto bytes = control.serialize();
  auto control_opt = ControlHalfFlit::deserialize(bytes);
  assert(control_opt.has_value());

  // Should have at least 4 fields
  assert(control_opt->fields.size() >= 4);
}

// =============================================================================
// Main Test Runner
// =============================================================================

int main() {
  test_control_field_sector_count();
  test_control_half_flit_serialize_deserialize();
  test_control_half_flit_has_data_requests();
  test_control_half_flit_data_count();
  test_message_half_flit_serialize_deserialize();
  test_tl_flit_complete_serialize();
  test_tl_flit_complete_with_message();
  test_half_flit_sequencer_simple_control_no_data();
  test_half_flit_sequencer_control_with_data();
  test_half_flit_sequencer_flush();
  test_half_flit_sequencer_reset();
  test_mixed_control_fields();
  test_data_half_flit_serialize_deserialize();
  test_half_flit_sequencer_data_sequencing();
  test_half_flit_sequencer_multi_beat_write();
  test_half_flit_sequencer_swap_rule();
  test_control_half_flit_sector_alignment();

  std::println("All TL half-flit tests passed!");
  return 0;
}
