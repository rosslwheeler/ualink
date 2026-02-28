#include "ualink/tl_controller.h"

#include <algorithm>

namespace ualink::tl {

// =============================================================================
// Request Issuing (Outbound)
// =============================================================================

std::expected<std::uint16_t, TlError> TlController::issue_read_request(std::uint8_t vchan,
                                                                       bool use_pool,
                                                                       std::uint8_t cmd,
                                                                       std::uint64_t addr,
                                                                       std::uint8_t len,
                                                                       std::uint16_t srcaccid,
                                                                       std::uint16_t dstaccid) {
  // Check credits
  if (!has_sufficient_credits(vchan, use_pool, false, 0)) {
    return std::unexpected(TlError::NoCommandCredits);
  }

  // Allocate tag and create transaction
  std::uint16_t tag = allocate_tag();

  Transaction txn;
  txn.tag = tag;
  txn.vchan = vchan;
  txn.pool = use_pool;
  txn.cmd = cmd;
  txn.addr = addr;
  txn.len = len;
  txn.srcaccid = srcaccid;
  txn.dstaccid = dstaccid;
  txn.state = TransactionState::kPending;

  // Consume credits
  if (!consume_credits_for_request(txn, false, 0)) {
    return std::unexpected(TlError::NoCommandCredits);
  }

  // Build request field
  UncompressedRequestField req;
  req.cmd = cmd;
  req.vchan = vchan;
  req.tag = tag;
  req.pool = use_pool;
  req.len = len;
  req.addr = addr;
  req.srcaccid = srcaccid;
  req.dstaccid = dstaccid;

  // Build TL flits
  auto flits = flit_builder_.build_read_request(req);

  // Queue flits for transmission
  for (auto& flit : flits) {
    pending_tx_flits_.push(std::move(flit));
  }

  // Update transaction state
  txn.state = TransactionState::kIssued;
  transactions_[tag] = txn;

  stats_requests_issued_++;
  return tag;
}

std::expected<std::uint16_t, TlError> TlController::issue_write_request(
    std::uint8_t vchan,
    bool use_pool,
    std::uint8_t cmd,
    std::uint64_t addr,
    std::uint8_t len,
    std::uint16_t srcaccid,
    std::uint16_t dstaccid,
    const std::vector<std::array<std::byte, 64>>& data_beats) {
  // Check credits (command + data)
  if (!has_sufficient_credits(vchan, use_pool, true, data_beats.size())) {
    return std::unexpected(TlError::NoCommandCredits);
  }

  // Allocate tag and create transaction
  std::uint16_t tag = allocate_tag();

  Transaction txn;
  txn.tag = tag;
  txn.vchan = vchan;
  txn.pool = use_pool;
  txn.cmd = cmd;
  txn.addr = addr;
  txn.len = len;
  txn.srcaccid = srcaccid;
  txn.dstaccid = dstaccid;
  txn.data_beats = data_beats;
  txn.state = TransactionState::kPending;

  // Consume credits
  if (!consume_credits_for_request(txn, true, data_beats.size())) {
    return std::unexpected(TlError::NoDataCredits);
  }

  // Build request field
  UncompressedRequestField req;
  req.cmd = cmd;
  req.vchan = vchan;
  req.tag = tag;
  req.pool = use_pool;
  req.len = len;
  req.addr = addr;
  req.srcaccid = srcaccid;
  req.dstaccid = dstaccid;

  // Build TL flits
  auto flits = flit_builder_.build_write_request(req, data_beats);

  // Queue flits for transmission
  for (auto& flit : flits) {
    pending_tx_flits_.push(std::move(flit));
  }

  // Update transaction state
  txn.state = TransactionState::kIssued;
  transactions_[tag] = txn;

  stats_requests_issued_++;
  return tag;
}

// =============================================================================
// Response Processing (Inbound)
// =============================================================================

void TlController::process_incoming_tl_flit(const TlFlitComplete& tl_flit) {
  // Process lower half
  if (std::holds_alternative<ControlHalfFlit>(tl_flit.lower_half)) {
    const auto& control = std::get<ControlHalfFlit>(tl_flit.lower_half);
    process_control_half_flit(control);
  }

  // Process upper half
  if (std::holds_alternative<ControlHalfFlit>(tl_flit.upper_half)) {
    const auto& control = std::get<ControlHalfFlit>(tl_flit.upper_half);
    process_control_half_flit(control);
  }
}

void TlController::process_incoming_dl_flit(const dl::DlFlit& dl_flit) {
  // Deserialize TL flits from DL flit
  auto tl_flits = deserializer_.deserialize(dl_flit);

  // Process each TL flit
  for (const auto& tl_flit : tl_flits) {
    process_incoming_tl_flit(tl_flit);
  }
}

void TlController::process_control_half_flit(const ControlHalfFlit& control) noexcept {
  for (const auto& field : control.fields) {
    // Check field type
    if (std::holds_alternative<FlowControlNopField>(field.field)) {
      // Flow Control field
      const auto& fc = std::get<FlowControlNopField>(field.field);
      process_flow_control_field(fc);
    } else if (std::holds_alternative<UncompressedResponseField>(field.field)) {
      // Uncompressed response
      const auto& rsp = std::get<UncompressedResponseField>(field.field);
      // TODO: Extract data beats if this is a read response
      std::vector<std::array<std::byte, 64>> data_beats;
      process_response_field(rsp, data_beats);
    }
    // TODO: Handle compressed responses
  }
}

void TlController::process_response_field(
    const UncompressedResponseField& rsp,
    const std::vector<std::array<std::byte, 64>>& data_beats) noexcept {
  // Find transaction by tag
  auto it = transactions_.find(rsp.tag);
  if (it == transactions_.end()) {
    // Unknown tag, ignore
    return;
  }

  Transaction& txn = it->second;

  // Update transaction state
  txn.state = TransactionState::kCompleted;

  // Return credits
  return_credits_for_transaction(txn);

  stats_responses_received_++;

  // Invoke callbacks
  if (rsp.rd_wr) {
    // Read response
    if (read_response_callback_) {
      read_response_callback_(rsp.tag, rsp.status, data_beats);
    }
  } else {
    // Write response
    if (write_response_callback_) {
      write_response_callback_(rsp.tag, rsp.status);
    }
  }
}

// =============================================================================
// Transaction Lifecycle
// =============================================================================

std::optional<Transaction> TlController::get_transaction(std::uint16_t tag) const noexcept {
  auto it = transactions_.find(tag);
  if (it == transactions_.end()) {
    return std::nullopt;
  }
  return it->second;
}

bool TlController::is_transaction_complete(std::uint16_t tag) const noexcept {
  auto it = transactions_.find(tag);
  if (it == transactions_.end()) {
    return false;
  }
  return it->second.state == TransactionState::kCompleted;
}

std::vector<Transaction> TlController::get_completed_transactions() const noexcept {
  std::vector<Transaction> completed;
  for (const auto& [tag, txn] : transactions_) {
    if (txn.state == TransactionState::kCompleted) {
      completed.push_back(txn);
    }
  }
  return completed;
}

void TlController::clear_completed_transactions() noexcept {
  for (auto it = transactions_.begin(); it != transactions_.end();) {
    if (it->second.state == TransactionState::kCompleted) {
      it = transactions_.erase(it);
    } else {
      ++it;
    }
  }
}

// =============================================================================
// Flow Control
// =============================================================================

std::optional<FlowControlNopField> TlController::generate_credit_return() noexcept {
  auto fc = credit_protocol_.generate_credit_return();
  if (fc.has_value()) {
    stats_fc_fields_sent_++;
  }
  return fc;
}

void TlController::process_flow_control_field(const FlowControlNopField& fc) noexcept {
  [[maybe_unused]] const bool result = credit_protocol_.process_flow_control_field(fc);
  stats_fc_fields_received_++;
}

// =============================================================================
// Flit Generation (Outbound)
// =============================================================================

std::vector<TlFlitComplete> TlController::generate_tl_flits() noexcept {
  std::vector<TlFlitComplete> flits;

  // Generate Flow Control flit if credits need returning
  auto fc = generate_credit_return();
  if (fc.has_value()) {
    auto fc_flits = flit_builder_.build_flow_control(*fc);
    for (auto& flit : fc_flits) {
      flits.push_back(std::move(flit));
    }
  }

  // Add pending TX flits
  while (!pending_tx_flits_.empty()) {
    flits.push_back(std::move(pending_tx_flits_.front()));
    pending_tx_flits_.pop();
  }

  return flits;
}

std::vector<dl::DlFlit> TlController::generate_dl_flits() noexcept {
  auto tl_flits = generate_tl_flits();
  if (tl_flits.empty()) {
    return {};
  }
  return serializer_.serialize(tl_flits);
}

// =============================================================================
// Initial Credit Release Protocol
// =============================================================================

void TlController::add_initial_credits(CreditClass cls, std::uint32_t count) noexcept {
  credit_protocol_.add_initial_credits(cls, count);
}

void TlController::set_initial_release_complete() noexcept {
  credit_protocol_.set_initial_release_complete();
}

TlMessageHalfFlit TlController::generate_initial_credit_release_complete(
    bool shared_mode) const noexcept {
  return credit_protocol_.generate_initial_credit_release_complete(shared_mode);
}

bool TlController::initial_release_complete() const noexcept {
  return credit_protocol_.initial_release_complete();
}

// =============================================================================
// Reset
// =============================================================================

void TlController::reset() noexcept {
  credit_protocol_.reset();
  transactions_.clear();
  next_tag_ = 0;

  while (!pending_tx_flits_.empty()) {
    pending_tx_flits_.pop();
  }

  serializer_.reset_stats();
  deserializer_.reset_stats();

  stats_requests_issued_ = 0;
  stats_responses_received_ = 0;
  stats_fc_fields_sent_ = 0;
  stats_fc_fields_received_ = 0;
}

// =============================================================================
// Helper Functions
// =============================================================================

std::uint16_t TlController::allocate_tag() noexcept {
  // Simple sequential allocation (11 bits, wraps at 2048)
  std::uint16_t tag = next_tag_;
  next_tag_ = (next_tag_ + 1) & 0x7FF;  // 11-bit mask
  return tag;
}

bool TlController::has_sufficient_credits(std::uint8_t vchan,
                                          bool use_pool,
                                          bool is_write,
                                          std::size_t data_beat_count) const noexcept {
  CreditType credit_type = use_pool ? CreditType::kPool : CreditType::kVirtualChannel;

  // Check command credits
  CreditClass cmd_class = is_write ? CreditClass::kReqCmd : CreditClass::kReqCmd;
  if (!credit_protocol_.has_credits(cmd_class, credit_type, vchan, 1)) {
    return false;
  }

  // Check data credits for writes
  if (is_write && data_beat_count > 0) {
    // Each data beat (64B) requires 1 data credit
    if (!credit_protocol_.has_credits(CreditClass::kReqData,
                                      credit_type,
                                      vchan,
                                      static_cast<std::uint32_t>(data_beat_count))) {
      return false;
    }
  }

  return true;
}

bool TlController::consume_credits_for_request(Transaction& txn,
                                               bool is_write,
                                               std::size_t data_beat_count) noexcept {
  CreditType credit_type = txn.pool ? CreditType::kPool : CreditType::kVirtualChannel;

  // Consume command credit
  CreditClass cmd_class = is_write ? CreditClass::kReqCmd : CreditClass::kReqCmd;
  if (!credit_protocol_.consume_credits(cmd_class, credit_type, txn.vchan, 1)) {
    return false;
  }
  txn.cmd_credits_consumed = 1;

  // Consume data credits for writes
  if (is_write && data_beat_count > 0) {
    auto data_credits = static_cast<std::uint32_t>(data_beat_count);
    if (!credit_protocol_.consume_credits(
            CreditClass::kReqData, credit_type, txn.vchan, data_credits)) {
      // Rollback command credit
      credit_protocol_.credit_manager().return_credits(cmd_class, credit_type, txn.vchan, 1);
      return false;
    }
    txn.data_credits_consumed = data_credits;
  }

  return true;
}

void TlController::return_credits_for_transaction(const Transaction& txn) noexcept {
  // Mark credits for return to remote side
  if (txn.cmd_credits_consumed > 0) {
    credit_protocol_.mark_for_return(CreditClass::kRspCmd, txn.cmd_credits_consumed);
  }

  if (txn.data_credits_consumed > 0) {
    credit_protocol_.mark_for_return(CreditClass::kRspData, txn.data_credits_consumed);
  }
}

}  // namespace ualink::tl
