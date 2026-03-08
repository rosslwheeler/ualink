#include "ualink/tl_credit_protocol.h"

namespace ualink::tl {

// =============================================================================
// Flow Control Field Processing (Incoming Credits)
// =============================================================================

bool TlCreditProtocol::process_flow_control_field(const FlowControlNopField& fc) noexcept {
  // Add Pool credits from each field (Spec Table 5-38)
  // FC fields always grant Pool credits (not VC-specific)

  if (fc.req_cmd > 0) {
    credit_manager_.add_credits(CreditClass::kReqCmd, CreditType::kPool, 0, fc.req_cmd);
  }

  if (fc.rsp_cmd > 0) {
    credit_manager_.add_credits(CreditClass::kRspCmd, CreditType::kPool, 0, fc.rsp_cmd);
  }

  if (fc.req_data > 0) {
    credit_manager_.add_credits(CreditClass::kReqData, CreditType::kPool, 0, fc.req_data);
  }

  if (fc.rsp_data > 0) {
    credit_manager_.add_credits(CreditClass::kRspData, CreditType::kPool, 0, fc.rsp_data);
  }

  stats_fc_fields_processed_++;
  return true;
}

// =============================================================================
// Credit Return Generation (Outgoing Credits)
// =============================================================================

std::optional<FlowControlNopField> TlCreditProtocol::generate_credit_return() noexcept {
  // Check if any credits are pending return
  if (pending_return_req_cmd_ == 0 && pending_return_rsp_cmd_ == 0 && pending_return_req_data_ == 0
      && pending_return_rsp_data_ == 0) {
    return std::nullopt;
  }

  FlowControlNopField fc;

  // Clamp to field sizes (Spec Table 5-38)
  // req_cmd, rsp_cmd: 6 bits (max 63)
  // req_data, rsp_data: 8 bits (max 255)
  fc.req_cmd =
      static_cast<std::uint8_t>(pending_return_req_cmd_ > 63 ? 63 : pending_return_req_cmd_);
  fc.rsp_cmd =
      static_cast<std::uint8_t>(pending_return_rsp_cmd_ > 63 ? 63 : pending_return_rsp_cmd_);
  fc.req_data =
      static_cast<std::uint8_t>(pending_return_req_data_ > 255 ? 255 : pending_return_req_data_);
  fc.rsp_data =
      static_cast<std::uint8_t>(pending_return_rsp_data_ > 255 ? 255 : pending_return_rsp_data_);

  // Subtract returned credits from pending
  pending_return_req_cmd_ -= fc.req_cmd;
  pending_return_rsp_cmd_ -= fc.rsp_cmd;
  pending_return_req_data_ -= fc.req_data;
  pending_return_rsp_data_ -= fc.rsp_data;

  // Update statistics
  stats_fc_fields_generated_++;
  stats_credits_returned_ += fc.req_cmd + fc.rsp_cmd + fc.req_data + fc.rsp_data;

  return fc;
}

void TlCreditProtocol::mark_for_return(CreditClass cls, std::uint32_t count) noexcept {
  if (count == 0) {
    return;
  }

  switch (cls) {
    case CreditClass::kReqCmd:
      pending_return_req_cmd_ += count;
      break;
    case CreditClass::kRspCmd:
      pending_return_rsp_cmd_ += count;
      break;
    case CreditClass::kReqData:
      pending_return_req_data_ += count;
      break;
    case CreditClass::kRspData:
      pending_return_rsp_data_ += count;
      break;
  }
}

// =============================================================================
// Credit Consumption (Request/Response Issuing)
// =============================================================================

bool TlCreditProtocol::has_credits(CreditClass cls,
                                   CreditType type,
                                   VirtualChannel vc,
                                   std::uint32_t count) const noexcept {
  return credit_manager_.available_credits(cls, type, vc) >= count;
}

bool TlCreditProtocol::consume_credits(CreditClass cls,
                                       CreditType type,
                                       VirtualChannel vc,
                                       std::uint32_t count) noexcept {
  return credit_manager_.consume_credits(cls, type, vc, count);
}

// =============================================================================
// Initial Credit Release Protocol (Spec 5.8)
// =============================================================================

void TlCreditProtocol::add_initial_credits(CreditClass cls, std::uint32_t count) noexcept {
  // Initial credits are always Pool credits (VC 0 for pool)
  credit_manager_.add_credits(cls, CreditType::kPool, 0, count);
}

// =============================================================================
// Reset
// =============================================================================

void TlCreditProtocol::reset() noexcept {
  credit_manager_.reset();

  pending_return_req_cmd_ = 0;
  pending_return_rsp_cmd_ = 0;
  pending_return_req_data_ = 0;
  pending_return_rsp_data_ = 0;

  stats_fc_fields_processed_ = 0;
  stats_fc_fields_generated_ = 0;
  stats_credits_returned_ = 0;
}

}  // namespace ualink::tl
