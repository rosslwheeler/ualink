#pragma once

#include <vector>

#include "ualink/dl_flit.h"
#include "ualink/tl_flit_builder.h"
#include "ualink/trace.h"

namespace ualink::tl {

// =============================================================================
// TL-to-DL Serializer
// =============================================================================

// Serializes TL flits into DL flits
// Handles the TL→DL conversion including:
// - Packing multiple 64B TL flits into a single 640B DL flit payload
// - Managing segment headers with TL flit presence indicators
// - Message field propagation
class TlDlSerializer {
public:
  TlDlSerializer() = default;

  // Serialize TL flits into DL flits
  // Takes a vector of TL flits and packs them into DL flit payloads
  // A DL flit can hold up to 9-10 TL flits (628 bytes / 64 bytes ≈ 9.8)
  // Returns vector of DL flits ready for CRC and transmission
  [[nodiscard]] std::vector<dl::DlFlit> serialize(const std::vector<TlFlitComplete>& tl_flits);

  // Serialize a single TL flit into a DL flit
  // Useful for testing or when only one TL flit is available
  [[nodiscard]] dl::DlFlit serialize_single(const TlFlitComplete& tl_flit);

  // Get statistics
  [[nodiscard]] std::size_t tl_flits_serialized() const noexcept { return tl_flits_serialized_; }

  [[nodiscard]] std::size_t dl_flits_generated() const noexcept { return dl_flits_generated_; }

  // Reset statistics
  void reset_stats() noexcept {
    tl_flits_serialized_ = 0;
    dl_flits_generated_ = 0;
  }

private:
  std::size_t tl_flits_serialized_{0};
  std::size_t dl_flits_generated_{0};

  // Pack TL flits into DL payload
  // Returns number of TL flits packed
  [[nodiscard]] std::size_t pack_tl_flits_into_dl_payload(
      const std::vector<TlFlitComplete>& tl_flits,
      std::size_t start_index,
      std::span<std::byte, dl::kDlPayloadBytes> dl_payload,
      std::array<dl::SegmentHeaderFields, dl::kDlSegmentCount>& segment_headers);

  // Create a DL flit with given payload and segment headers
  [[nodiscard]] dl::DlFlit create_dl_flit(
      std::span<const std::byte, dl::kDlPayloadBytes> payload,
      const std::array<dl::SegmentHeaderFields, dl::kDlSegmentCount>& segment_headers);
};

// =============================================================================
// TL-from-DL Deserializer
// =============================================================================

// Deserializes TL flits from DL flit payloads
class TlDlDeserializer {
public:
  TlDlDeserializer() = default;

  // Deserialize TL flits from a DL flit
  // Extracts TL flits from DL payload based on segment headers
  [[nodiscard]] std::vector<TlFlitComplete> deserialize(const dl::DlFlit& dl_flit);

  // Get statistics
  [[nodiscard]] std::size_t dl_flits_processed() const noexcept { return dl_flits_processed_; }

  [[nodiscard]] std::size_t tl_flits_extracted() const noexcept { return tl_flits_extracted_; }

  // Reset statistics
  void reset_stats() noexcept {
    dl_flits_processed_ = 0;
    tl_flits_extracted_ = 0;
  }

private:
  std::size_t dl_flits_processed_{0};
  std::size_t tl_flits_extracted_{0};

  // Extract TL flits from DL payload
  [[nodiscard]] std::vector<TlFlitComplete> extract_tl_flits_from_dl_payload(
      std::span<const std::byte, dl::kDlPayloadBytes> dl_payload,
      const std::array<dl::SegmentHeaderFields, dl::kDlSegmentCount>& segment_headers);
};

}  // namespace ualink::tl
