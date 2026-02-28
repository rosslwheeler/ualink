#include "ualink/tl_flit_builder.h"

#include <algorithm>

namespace ualink::tl {

std::vector<TlFlitComplete> TlFlitBuilder::build_read_request(const UncompressedRequestField& req) {
  ControlField cf;
  cf.field = req;
  cf.start_sector = 0;

  ControlHalfFlit control = create_single_field_control(cf);
  return sequencer_.add_control(std::move(control));
}

std::vector<TlFlitComplete> TlFlitBuilder::build_write_request(
    const UncompressedRequestField& req, const std::vector<std::array<std::byte, 64>>& data_beats) {
  ControlField cf;
  cf.field = req;
  cf.start_sector = 0;

  ControlHalfFlit control = create_single_field_control(cf);
  auto flits = sequencer_.add_control(std::move(control));

  // Add data half-flits
  auto data_half_flits = beats_to_half_flits(data_beats);
  for (auto& dhf : data_half_flits) {
    auto data_flits = sequencer_.add_data(std::move(dhf));
    flits.insert(flits.end(), data_flits.begin(), data_flits.end());
  }

  return flits;
}

std::vector<TlFlitComplete> TlFlitBuilder::build_read_response(
    const UncompressedResponseField& rsp,
    const std::vector<std::array<std::byte, 64>>& data_beats) {
  ControlField cf;
  cf.field = rsp;
  cf.start_sector = 0;

  ControlHalfFlit control = create_single_field_control(cf);
  auto flits = sequencer_.add_control(std::move(control));

  // Add data half-flits
  auto data_half_flits = beats_to_half_flits(data_beats);
  for (auto& dhf : data_half_flits) {
    auto data_flits = sequencer_.add_data(std::move(dhf));
    flits.insert(flits.end(), data_flits.begin(), data_flits.end());
  }

  return flits;
}

std::vector<TlFlitComplete> TlFlitBuilder::build_write_response(
    const UncompressedResponseField& rsp) {
  ControlField cf;
  cf.field = rsp;
  cf.start_sector = 0;

  ControlHalfFlit control = create_single_field_control(cf);
  return sequencer_.add_control(std::move(control));
}

std::vector<TlFlitComplete> TlFlitBuilder::build_compressed_read_request(
    const CompressedRequestField& req) {
  ControlField cf;
  cf.field = req;
  cf.start_sector = 0;

  ControlHalfFlit control = create_single_field_control(cf);
  return sequencer_.add_control(std::move(control));
}

std::vector<TlFlitComplete> TlFlitBuilder::build_compressed_write_request(
    const CompressedRequestField& req, const std::vector<std::array<std::byte, 64>>& data_beats) {
  ControlField cf;
  cf.field = req;
  cf.start_sector = 0;

  ControlHalfFlit control = create_single_field_control(cf);
  auto flits = sequencer_.add_control(std::move(control));

  // Add data half-flits
  auto data_half_flits = beats_to_half_flits(data_beats);
  for (auto& dhf : data_half_flits) {
    auto data_flits = sequencer_.add_data(std::move(dhf));
    flits.insert(flits.end(), data_flits.begin(), data_flits.end());
  }

  return flits;
}

std::vector<TlFlitComplete> TlFlitBuilder::build_flow_control(const FlowControlNopField& fc) {
  ControlField cf;
  cf.field = fc;
  cf.start_sector = 0;

  ControlHalfFlit control = create_single_field_control(cf);
  return sequencer_.add_control(std::move(control));
}

std::vector<TlFlitComplete> TlFlitBuilder::build_mixed_control(
    const std::vector<ControlField>& fields) {
  ControlHalfFlit control;
  control.fields = fields;
  return sequencer_.add_control(std::move(control));
}

std::vector<DataHalfFlit> TlFlitBuilder::beats_to_half_flits(
    const std::vector<std::array<std::byte, 64>>& data_beats) const {
  std::vector<DataHalfFlit> half_flits;

  for (const auto& beat : data_beats) {
    // Each 64B beat becomes two 32B data half-flits
    DataHalfFlit lower;
    std::copy_n(beat.begin(), kHalfFlitBytes, lower.data.begin());
    half_flits.push_back(lower);

    DataHalfFlit upper;
    std::copy_n(beat.begin() + kHalfFlitBytes, kHalfFlitBytes, upper.data.begin());
    half_flits.push_back(upper);
  }

  return half_flits;
}

ControlHalfFlit TlFlitBuilder::create_single_field_control(const ControlField& field) const {
  ControlHalfFlit control;
  control.fields.push_back(field);
  return control;
}

}  // namespace ualink::tl
