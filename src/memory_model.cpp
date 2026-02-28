#include "ualink/memory_model.h"

#include <algorithm>

namespace ualink {

bool MemoryModel::read_block(std::uint64_t addr,
                             std::array<std::byte, kBlockSize>& data) const noexcept {
  // Address must be block-aligned
  if (addr % kBlockSize != 0) {
    return false;
  }

  std::uint64_t block_idx = addr_to_block(addr);
  auto it = memory_.find(block_idx);

  if (it != memory_.end()) {
    // Block exists, copy data
    data = it->second;
  } else {
    // Block not allocated, return zeros
    data.fill(std::byte{0});
  }

  stats_reads_++;
  return true;
}

bool MemoryModel::write_block(std::uint64_t addr,
                              const std::array<std::byte, kBlockSize>& data) noexcept {
  // Address must be block-aligned
  if (addr % kBlockSize != 0) {
    return false;
  }

  std::uint64_t block_idx = addr_to_block(addr);
  memory_[block_idx] = data;

  stats_writes_++;
  return true;
}

bool MemoryModel::read_blocks(std::uint64_t start_addr,
                              std::size_t num_blocks,
                              std::vector<std::array<std::byte, kBlockSize>>& data) const noexcept {
  // Address must be block-aligned
  if (start_addr % kBlockSize != 0) {
    return false;
  }

  data.clear();
  data.reserve(num_blocks);

  for (std::size_t i = 0; i < num_blocks; ++i) {
    std::array<std::byte, kBlockSize> block;
    std::uint64_t addr = start_addr + (i * kBlockSize);

    if (!read_block(addr, block)) {
      return false;
    }

    data.push_back(block);
  }

  return true;
}

bool MemoryModel::write_blocks(
    std::uint64_t start_addr, const std::vector<std::array<std::byte, kBlockSize>>& data) noexcept {
  // Address must be block-aligned
  if (start_addr % kBlockSize != 0) {
    return false;
  }

  for (std::size_t i = 0; i < data.size(); ++i) {
    std::uint64_t addr = start_addr + (i * kBlockSize);

    if (!write_block(addr, data[i])) {
      return false;
    }
  }

  return true;
}

bool MemoryModel::read_bytes(std::uint64_t addr,
                             std::size_t count,
                             std::vector<std::byte>& data) const noexcept {
  data.clear();
  data.reserve(count);

  std::size_t bytes_read = 0;
  while (bytes_read < count) {
    std::uint64_t block_idx = addr_to_block(addr + bytes_read);
    std::size_t offset = addr_to_offset(addr + bytes_read);
    std::size_t bytes_in_block = std::min(kBlockSize - offset, count - bytes_read);

    auto it = memory_.find(block_idx);
    if (it != memory_.end()) {
      // Block exists, copy data
      for (std::size_t i = 0; i < bytes_in_block; ++i) {
        data.push_back(it->second[offset + i]);
      }
    } else {
      // Block not allocated, return zeros
      for (std::size_t i = 0; i < bytes_in_block; ++i) {
        data.push_back(std::byte{0});
      }
    }

    bytes_read += bytes_in_block;
  }

  stats_reads_++;
  return true;
}

bool MemoryModel::write_bytes(std::uint64_t addr, const std::vector<std::byte>& data) noexcept {
  std::size_t bytes_written = 0;
  while (bytes_written < data.size()) {
    std::uint64_t block_idx = addr_to_block(addr + bytes_written);
    std::size_t offset = addr_to_offset(addr + bytes_written);
    std::size_t bytes_in_block = std::min(kBlockSize - offset, data.size() - bytes_written);

    // Read-modify-write for partial block updates
    std::array<std::byte, kBlockSize> block;
    auto it = memory_.find(block_idx);
    if (it != memory_.end()) {
      block = it->second;
    } else {
      block.fill(std::byte{0});
    }

    // Update the block
    for (std::size_t i = 0; i < bytes_in_block; ++i) {
      block[offset + i] = data[bytes_written + i];
    }

    memory_[block_idx] = block;
    bytes_written += bytes_in_block;
  }

  stats_writes_++;
  return true;
}

}  // namespace ualink
