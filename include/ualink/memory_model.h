#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace ualink {

// =============================================================================
// Simple Memory Model
// =============================================================================

// Simulates a simple byte-addressable memory for testing UALink transactions
// Memory is organized in 64-byte blocks for efficient UALink beat transfers
class MemoryModel {
public:
  static constexpr std::size_t kBlockSize = 64;  // UALink beat size

  MemoryModel() = default;

  // Read a 64-byte block from memory
  // Returns true if read successful, false if address invalid
  [[nodiscard]] bool read_block(std::uint64_t addr,
                                std::array<std::byte, kBlockSize>& data) const noexcept;

  // Write a 64-byte block to memory
  // Returns true if write successful, false if address invalid
  [[nodiscard]] bool write_block(std::uint64_t addr,
                                 const std::array<std::byte, kBlockSize>& data) noexcept;

  // Read multiple blocks (for multi-beat reads)
  [[nodiscard]] bool read_blocks(
      std::uint64_t start_addr,
      std::size_t num_blocks,
      std::vector<std::array<std::byte, kBlockSize>>& data) const noexcept;

  // Write multiple blocks (for multi-beat writes)
  [[nodiscard]] bool write_blocks(
      std::uint64_t start_addr,
      const std::vector<std::array<std::byte, kBlockSize>>& data) noexcept;

  // Read arbitrary bytes (not necessarily block-aligned)
  [[nodiscard]] bool read_bytes(std::uint64_t addr,
                                std::size_t count,
                                std::vector<std::byte>& data) const noexcept;

  // Write arbitrary bytes (not necessarily block-aligned)
  [[nodiscard]] bool write_bytes(std::uint64_t addr, const std::vector<std::byte>& data) noexcept;

  // Clear all memory
  void clear() noexcept {
    memory_.clear();
    stats_reads_ = 0;
    stats_writes_ = 0;
  }

  // Statistics
  [[nodiscard]] std::size_t total_reads() const noexcept { return stats_reads_; }

  [[nodiscard]] std::size_t total_writes() const noexcept { return stats_writes_; }

  [[nodiscard]] std::size_t allocated_blocks() const noexcept { return memory_.size(); }

private:
  // Convert address to block index
  [[nodiscard]] static std::uint64_t addr_to_block(std::uint64_t addr) noexcept {
    return addr / kBlockSize;
  }

  // Convert address to offset within block
  [[nodiscard]] static std::size_t addr_to_offset(std::uint64_t addr) noexcept {
    return static_cast<std::size_t>(addr % kBlockSize);
  }

  // Sparse memory storage (only allocates blocks that are written)
  // Key: block index, Value: 64-byte block
  std::unordered_map<std::uint64_t, std::array<std::byte, kBlockSize>> memory_;

  // Statistics
  mutable std::size_t stats_reads_{0};
  std::size_t stats_writes_{0};
};

}  // namespace ualink
