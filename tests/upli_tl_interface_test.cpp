#include "ualink/upli_tl_interface.h"

#include <cassert>
#include <print>

using namespace ualink;

// =============================================================================
// Test Cases
// =============================================================================

static void test_upli_to_tl_request_conversion() {
  std::println("test_upli_to_tl_request_conversion");

  upli_tl::UpliToTlConverter converter;

  // Create UPLI Request
  upli::UpliRequestFields upli_req{};
  upli_req.req_vld = true;
  upli_req.req_port_id = 0;
  upli_req.req_src_phys_acc_id = 0x100;
  upli_req.req_dst_phys_acc_id = 0x200;
  upli_req.req_tag = 0x123;
  upli_req.req_addr = 0x1000;
  upli_req.req_cmd = 0x01;  // Read
  upli_req.req_len = 4;
  upli_req.req_num_beats = 0;
  upli_req.req_attr = 0xAA;
  upli_req.req_meta_data = 0x55;
  upli_req.req_vc = 2;
  upli_req.req_auth_tag = 0xDEADBEEF;

  // Convert to TL
  auto tl_req = converter.convert_request(upli_req);

  assert(tl_req.has_value());
  assert(tl_req->cmd == upli_req.req_cmd);
  assert(tl_req->vchan == upli_req.req_vc);
  assert(tl_req->tag == upli_req.req_tag);
  assert(tl_req->attr == upli_req.req_attr);
  assert(tl_req->len == upli_req.req_len);
  assert(tl_req->metadata == upli_req.req_meta_data);
  assert(tl_req->addr == upli_req.req_addr);
  assert(tl_req->srcaccid == upli_req.req_src_phys_acc_id);
  assert(tl_req->dstaccid == upli_req.req_dst_phys_acc_id);
  assert(tl_req->numbeats == upli_req.req_num_beats);

  assert(converter.requests_converted() == 1);
}

static void test_upli_to_tl_invalid_request() {
  std::println("test_upli_to_tl_invalid_request");

  upli_tl::UpliToTlConverter converter;

  // Create invalid UPLI Request (vld = false)
  upli::UpliRequestFields upli_req{};
  upli_req.req_vld = false;

  // Convert should fail
  auto tl_req = converter.convert_request(upli_req);

  assert(!tl_req.has_value());
  assert(converter.requests_converted() == 0);
}

static void test_upli_to_tl_data_conversion() {
  std::println("test_upli_to_tl_data_conversion");

  upli_tl::UpliToTlConverter converter;

  // Create UPLI data beat (64 bytes)
  upli::UpliOrigDataFields upli_data{};
  upli_data.orig_data_vld = true;
  upli_data.orig_data_port_id = 0;
  for (std::size_t i = 0; i < 64; ++i) {
    upli_data.data[i] = static_cast<std::byte>(i);
  }

  std::vector<upli::UpliOrigDataFields> upli_beats = {upli_data};

  // Convert to TL (should produce 2 half-flits)
  auto tl_data = converter.convert_data_beats(upli_beats);

  assert(tl_data.size() == 2);

  // Verify lower 32 bytes
  for (std::size_t i = 0; i < 32; ++i) {
    assert(tl_data[0].data[i] == static_cast<std::byte>(i));
  }

  // Verify upper 32 bytes
  for (std::size_t i = 0; i < 32; ++i) {
    assert(tl_data[1].data[i] == static_cast<std::byte>(i + 32));
  }

  assert(converter.data_beats_converted() == 1);
}

static void test_tl_to_upli_read_response_conversion() {
  std::println("test_tl_to_upli_read_response_conversion");

  upli_tl::TlToUpliConverter converter;

  // Create TL Response
  tl::UncompressedResponseField tl_rsp{};
  tl_rsp.vchan = 2;
  tl_rsp.tag = 0x456;
  tl_rsp.pool = true;
  tl_rsp.len = 4;
  tl_rsp.offset = 0;
  tl_rsp.status = 0;    // OK
  tl_rsp.rd_wr = true;  // Read
  tl_rsp.last = true;
  tl_rsp.srcaccid = 0x200;
  tl_rsp.dstaccid = 0x100;

  // Create data beats
  std::vector<std::array<std::byte, 64>> data_beats(1);
  for (std::size_t i = 0; i < 64; ++i) {
    data_beats[0][i] = static_cast<std::byte>(i * 2);
  }

  // Convert to UPLI Read Response
  auto upli_rsp = converter.convert_read_response(tl_rsp, data_beats);

  assert(upli_rsp.rd_rsp_vld == true);
  assert(upli_rsp.rd_rsp_tag == tl_rsp.tag);
  assert(upli_rsp.rd_rsp_status == tl_rsp.status);
  assert(upli_rsp.rd_rsp_vc == tl_rsp.vchan);
  assert(upli_rsp.rd_rsp_pool == tl_rsp.pool);
  assert(upli_rsp.rd_rsp_dst_phys_acc_id == tl_rsp.dstaccid);
  assert(upli_rsp.rd_rsp_src_phys_acc_id == tl_rsp.srcaccid);

  // Verify data was copied
  for (std::size_t i = 0; i < 64; ++i) {
    assert(upli_rsp.data[i] == static_cast<std::byte>(i * 2));
  }

  assert(converter.responses_converted() == 1);
}

static void test_tl_to_upli_write_response_conversion() {
  std::println("test_tl_to_upli_write_response_conversion");

  upli_tl::TlToUpliConverter converter;

  // Create TL Response
  tl::UncompressedResponseField tl_rsp{};
  tl_rsp.vchan = 1;
  tl_rsp.tag = 0x789;
  tl_rsp.pool = false;
  tl_rsp.status = 0;     // OK
  tl_rsp.rd_wr = false;  // Write
  tl_rsp.last = true;
  tl_rsp.srcaccid = 0x200;
  tl_rsp.dstaccid = 0x100;

  // Convert to UPLI Write Response
  auto upli_rsp = converter.convert_write_response(tl_rsp);

  assert(upli_rsp.wr_rsp_vld == true);
  assert(upli_rsp.wr_rsp_tag == tl_rsp.tag);
  assert(upli_rsp.wr_rsp_status == tl_rsp.status);
  assert(upli_rsp.wr_rsp_vc == tl_rsp.vchan);
  assert(upli_rsp.wr_rsp_pool == tl_rsp.pool);
  assert(upli_rsp.wr_rsp_dst_phys_acc_id == tl_rsp.dstaccid);
  assert(upli_rsp.wr_rsp_src_phys_acc_id == tl_rsp.srcaccid);

  assert(converter.responses_converted() == 1);
}

static void test_tl_to_upli_data_conversion() {
  std::println("test_tl_to_upli_data_conversion");

  upli_tl::TlToUpliConverter converter;

  // Create two TL data half-flits (32 bytes each)
  std::vector<tl::DataHalfFlit> tl_data(2);

  // Fill lower half-flit
  for (std::size_t i = 0; i < 32; ++i) {
    tl_data[0].data[i] = static_cast<std::byte>(i);
  }

  // Fill upper half-flit
  for (std::size_t i = 0; i < 32; ++i) {
    tl_data[1].data[i] = static_cast<std::byte>(i + 32);
  }

  // Convert to UPLI (should produce 1 beat)
  auto upli_beats = converter.convert_data_half_flits(tl_data);

  assert(upli_beats.size() == 1);
  assert(upli_beats[0].orig_data_vld == true);

  // Verify all 64 bytes
  for (std::size_t i = 0; i < 64; ++i) {
    assert(upli_beats[0].data[i] == static_cast<std::byte>(i));
  }

  assert(converter.data_beats_converted() == 1);
}

static void test_interface_manager_request_processing() {
  std::println("test_interface_manager_request_processing");

  upli_tl::UpliTlInterface interface;

  // Create UPLI Request
  upli::UpliRequestFields upli_req{};
  upli_req.req_vld = true;
  upli_req.req_tag = 0xABC;
  upli_req.req_addr = 0x2000;
  upli_req.req_cmd = 0x01;
  upli_req.req_vc = 1;

  // Process request
  auto tl_req = interface.process_upli_request(upli_req);

  assert(tl_req.has_value());
  assert(tl_req->tag == upli_req.req_tag);
  assert(interface.total_requests_processed() == 1);
}

static void test_interface_manager_data_processing() {
  std::println("test_interface_manager_data_processing");

  upli_tl::UpliTlInterface interface;

  // Create UPLI data beat
  upli::UpliOrigDataFields upli_data{};
  upli_data.orig_data_vld = true;
  for (std::size_t i = 0; i < 64; ++i) {
    upli_data.data[i] = static_cast<std::byte>(i + 100);
  }

  // Process data
  auto tl_data = interface.process_upli_data(upli_data);

  assert(tl_data.size() == 2);  // Two 32B half-flits
}

static void test_interface_manager_read_response_generation() {
  std::println("test_interface_manager_read_response_generation");

  upli_tl::UpliTlInterface interface;
  interface.set_port_id(1);

  // Create TL Response
  tl::UncompressedResponseField tl_rsp{};
  tl_rsp.tag = 0xDEF;
  tl_rsp.vchan = 2;
  tl_rsp.status = 0;
  tl_rsp.rd_wr = true;

  std::vector<std::array<std::byte, 64>> data_beats(1);

  // Generate UPLI Read Response
  auto upli_rsp = interface.generate_upli_read_response(tl_rsp, data_beats);

  assert(upli_rsp.rd_rsp_vld == true);
  assert(upli_rsp.rd_rsp_port_id == 1);
  assert(upli_rsp.rd_rsp_tag == tl_rsp.tag);
  assert(interface.total_responses_generated() == 1);
}

static void test_interface_manager_write_response_generation() {
  std::println("test_interface_manager_write_response_generation");

  upli_tl::UpliTlInterface interface;
  interface.set_port_id(0);

  // Create TL Response
  tl::UncompressedResponseField tl_rsp{};
  tl_rsp.tag = 0x111;
  tl_rsp.vchan = 0;
  tl_rsp.status = 0;
  tl_rsp.rd_wr = false;

  // Generate UPLI Write Response
  auto upli_rsp = interface.generate_upli_write_response(tl_rsp);

  assert(upli_rsp.wr_rsp_vld == true);
  assert(upli_rsp.wr_rsp_port_id == 0);
  assert(upli_rsp.wr_rsp_tag == tl_rsp.tag);
  assert(interface.total_responses_generated() == 1);
}

static void test_interface_manager_port_management() {
  std::println("test_interface_manager_port_management");

  upli_tl::UpliTlInterface interface;

  // Default port is 0
  assert(interface.current_port_id() == 0);

  // Set port to 1
  interface.set_port_id(1);
  assert(interface.current_port_id() == 1);

  // Set port back to 0
  interface.set_port_id(0);
  assert(interface.current_port_id() == 0);
}

static void test_interface_manager_reset() {
  std::println("test_interface_manager_reset");

  upli_tl::UpliTlInterface interface;

  // Process some requests
  upli::UpliRequestFields upli_req{};
  upli_req.req_vld = true;
  [[maybe_unused]] auto result = interface.process_upli_request(upli_req);

  interface.set_port_id(1);

  // Reset
  interface.reset();

  // Verify state cleared
  assert(interface.total_requests_processed() == 0);
  assert(interface.total_responses_generated() == 0);
  assert(interface.current_port_id() == 0);
}

static void test_round_trip_conversion() {
  std::println("test_round_trip_conversion");

  upli_tl::UpliToTlConverter upli_to_tl;
  upli_tl::TlToUpliConverter tl_to_upli;

  // Create UPLI Request
  upli::UpliRequestFields original_req{};
  original_req.req_vld = true;
  original_req.req_tag = 0x555;
  original_req.req_addr = 0x3000;
  original_req.req_cmd = 0x02;
  original_req.req_vc = 3;
  original_req.req_src_phys_acc_id = 0x111;
  original_req.req_dst_phys_acc_id = 0x222;

  // Convert to TL
  auto tl_req = upli_to_tl.convert_request(original_req);
  assert(tl_req.has_value());

  // Simulate TL Response
  tl::UncompressedResponseField tl_rsp{};
  tl_rsp.tag = tl_req->tag;
  tl_rsp.vchan = tl_req->vchan;
  tl_rsp.status = 0;
  tl_rsp.rd_wr = false;
  tl_rsp.srcaccid = tl_req->dstaccid;
  tl_rsp.dstaccid = tl_req->srcaccid;

  // Convert back to UPLI
  auto upli_rsp = tl_to_upli.convert_write_response(tl_rsp);

  // Verify round-trip
  assert(upli_rsp.wr_rsp_tag == original_req.req_tag);
  assert(upli_rsp.wr_rsp_vc == original_req.req_vc);
  assert(upli_rsp.wr_rsp_dst_phys_acc_id == original_req.req_src_phys_acc_id);
  assert(upli_rsp.wr_rsp_src_phys_acc_id == original_req.req_dst_phys_acc_id);
}

// =============================================================================
// Main Test Runner
// =============================================================================

int main() {
  test_upli_to_tl_request_conversion();
  test_upli_to_tl_invalid_request();
  test_upli_to_tl_data_conversion();
  test_tl_to_upli_read_response_conversion();
  test_tl_to_upli_write_response_conversion();
  test_tl_to_upli_data_conversion();
  test_interface_manager_request_processing();
  test_interface_manager_data_processing();
  test_interface_manager_read_response_generation();
  test_interface_manager_write_response_generation();
  test_interface_manager_port_management();
  test_interface_manager_reset();
  test_round_trip_conversion();

  std::println("All UPLI-TL interface tests passed!");
  return 0;
}
