#include "ualink/tl_dl_serializer.h"

#include <algorithm>

namespace ualink::tl {

std::vector<dl::DlFlit> TlDlSerializer::serialize(const std::vector<TlFlitComplete>& tl_flits) {
  std::vector<dl::DlFlit> dl_flits;

  std::size_t tl_index = 0;
  while (tl_index < tl_flits.size()) {
    // Create DL payload buffer
    std::array<std::byte, dl::kDlPayloadBytes> dl_payload{};
    std::array<dl::SegmentHeaderFields, dl::kDlSegmentCount> segment_headers{};

    // Pack as many TL flits as fit
    std::size_t packed =
        pack_tl_flits_into_dl_payload(tl_flits, tl_index, dl_payload, segment_headers);

    // Create DL flit
    dl::DlFlit dl_flit = create_dl_flit(dl_payload, segment_headers);
    dl_flits.push_back(dl_flit);

    tl_index += packed;
    dl_flits_generated_++;
  }

  tl_flits_serialized_ += tl_flits.size();
  return dl_flits;
}

dl::DlFlit TlDlSerializer::serialize_single(const TlFlitComplete& tl_flit) {
  std::vector<TlFlitComplete> tl_flits = {tl_flit};
  auto dl_flits = serialize(tl_flits);
  return dl_flits[0];
}

std::size_t TlDlSerializer::pack_tl_flits_into_dl_payload(
    const std::vector<TlFlitComplete>& tl_flits,
    std::size_t start_index,
    std::span<std::byte, dl::kDlPayloadBytes> dl_payload,
    std::array<dl::SegmentHeaderFields, dl::kDlSegmentCount>& segment_headers) {
  std::size_t payload_offset = 0;
  std::size_t tl_flits_packed = 0;

  // Track which TL flit slot we're on within each segment
  // (segments can hold 2 TL flits each, except segments 3-4)
  std::array<std::size_t, dl::kDlSegmentCount> flit_within_segment{};

  for (std::size_t i = start_index; i < tl_flits.size(); ++i) {
    // Check if we have space for a full TL flit (64 bytes)
    if (payload_offset + dl::kTlFlitBytes > dl::kDlPayloadBytes) {
      break;
    }

    // Serialize the TL flit
    const auto& tl_flit = tl_flits[i];
    auto tl_bytes = tl_flit.serialize();

    // Copy to DL payload
    std::copy(tl_bytes.begin(), tl_bytes.end(), dl_payload.begin() + payload_offset);

    // Update segment headers
    // Each TL flit (64 bytes) spans segments based on position
    // DL segments: [128, 128, 128, 124, 120 bytes]
    // tl_flit0_present = first TL flit in segment
    // tl_flit1_present = second TL flit in segment (if any)
    // message0/message1 = 2-bit field: bit 0 = lower half is message, bit 1 = upper half is message

    // Calculate message field for this TL flit
    std::uint8_t message_field = 0;
    if (tl_flit.lower_is_message)
      message_field |= 0x1;
    if (tl_flit.upper_is_message)
      message_field |= 0x2;

    // Find which segment this TL flit starts in
    std::size_t tl_start_byte = payload_offset;
    std::size_t current_offset = 0;
    for (std::size_t seg = 0; seg < dl::kDlSegmentCount; ++seg) {
      std::size_t seg_end = current_offset + dl::kSegmentPayloadBytes[seg];

      // Check if TL flit starts in this segment
      if (tl_start_byte >= current_offset && tl_start_byte < seg_end) {
        std::size_t flit_slot = flit_within_segment[seg];
        flit_within_segment[seg]++;

        if (flit_slot == 0) {
          // First TL flit in this segment
          segment_headers[seg].tl_flit0_present = true;
          segment_headers[seg].message0 = message_field;
        } else {
          // Second TL flit in this segment
          segment_headers[seg].tl_flit1_present = true;
          segment_headers[seg].message1 = message_field;
        }
        break;
      }

      current_offset = seg_end;
    }

    payload_offset += dl::kTlFlitBytes;
    tl_flits_packed++;
  }

  return tl_flits_packed;
}

dl::DlFlit TlDlSerializer::create_dl_flit(
    std::span<const std::byte, dl::kDlPayloadBytes> payload,
    const std::array<dl::SegmentHeaderFields, dl::kDlSegmentCount>& segment_headers) {
  dl::DlFlit dl_flit;

  // Copy payload
  std::copy(payload.begin(), payload.end(), dl_flit.payload.begin());

  // Serialize segment headers
  for (std::size_t i = 0; i < dl::kDlSegmentCount; ++i) {
    dl_flit.segment_headers[i] = dl::serialize_segment_header(segment_headers[i]);
  }

  // Flit header will be set by DL layer (sequence numbers, etc.)
  // CRC will be calculated by DL layer

  return dl_flit;
}

// =============================================================================
// TL-from-DL Deserializer Implementation
// =============================================================================

std::vector<TlFlitComplete> TlDlDeserializer::deserialize(const dl::DlFlit& dl_flit) {
  // Deserialize segment headers
  std::array<dl::SegmentHeaderFields, dl::kDlSegmentCount> segment_headers;
  for (std::size_t i = 0; i < dl::kDlSegmentCount; ++i) {
    segment_headers[i] = dl::deserialize_segment_header(dl_flit.segment_headers[i]);
  }

  // Extract TL flits from payload
  auto tl_flits = extract_tl_flits_from_dl_payload(dl_flit.payload, segment_headers);

  dl_flits_processed_++;
  tl_flits_extracted_ += tl_flits.size();

  return tl_flits;
}

std::vector<TlFlitComplete> TlDlDeserializer::extract_tl_flits_from_dl_payload(
    std::span<const std::byte, dl::kDlPayloadBytes> dl_payload,
    const std::array<dl::SegmentHeaderFields, dl::kDlSegmentCount>& segment_headers) {
  std::vector<TlFlitComplete> tl_flits;

  std::size_t payload_offset = 0;

  // Lambda to extract and deserialize a single TL flit
  auto extract_tl_flit = [&](std::uint8_t message_field) -> bool {
    if (payload_offset + dl::kTlFlitBytes > dl::kDlPayloadBytes) {
      return false;
    }

    std::array<std::byte, 64> tl_bytes;
    std::copy_n(dl_payload.begin() + payload_offset, 64, tl_bytes.begin());

    // Deserialize TL flit
    TlFlitComplete tl_flit;

    // Extract lower half-flit (first 32 bytes)
    std::array<std::byte, kHalfFlitBytes> lower_bytes;
    std::copy_n(tl_bytes.begin(), kHalfFlitBytes, lower_bytes.begin());

    // Extract upper half-flit (next 32 bytes)
    std::array<std::byte, kHalfFlitBytes> upper_bytes;
    std::copy_n(tl_bytes.begin() + kHalfFlitBytes, kHalfFlitBytes, upper_bytes.begin());

    // Determine type based on message field (2 bits)
    // Bit 0 = lower half is message, Bit 1 = upper half is message
    tl_flit.lower_is_message = (message_field & 0x1) != 0;
    tl_flit.upper_is_message = (message_field & 0x2) != 0;

    if (tl_flit.lower_is_message) {
      tl_flit.lower_half = MessageHalfFlit::deserialize(lower_bytes);
    } else {
      // Try to deserialize as control, fall back to data
      auto control_opt = ControlHalfFlit::deserialize(lower_bytes);
      if (control_opt.has_value()) {
        tl_flit.lower_half = control_opt.value();
      } else {
        tl_flit.lower_half = DataHalfFlit::deserialize(lower_bytes);
      }
    }

    if (tl_flit.upper_is_message) {
      tl_flit.upper_half = MessageHalfFlit::deserialize(upper_bytes);
    } else {
      // Try to deserialize as control, fall back to data
      auto control_opt = ControlHalfFlit::deserialize(upper_bytes);
      if (control_opt.has_value()) {
        tl_flit.upper_half = control_opt.value();
      } else {
        tl_flit.upper_half = DataHalfFlit::deserialize(upper_bytes);
      }
    }

    tl_flits.push_back(tl_flit);
    payload_offset += dl::kTlFlitBytes;
    return true;
  };

  // Scan through segments looking for TL flit boundaries
  for (std::size_t seg = 0; seg < dl::kDlSegmentCount; ++seg) {
    const auto& seg_hdr = segment_headers[seg];

    // Extract first TL flit if present in this segment
    if (seg_hdr.tl_flit0_present) {
      extract_tl_flit(seg_hdr.message0);
    }

    // Extract second TL flit if present in this segment
    if (seg_hdr.tl_flit1_present) {
      extract_tl_flit(seg_hdr.message1);
    }
  }

  return tl_flits;
}

}  // namespace ualink::tl
