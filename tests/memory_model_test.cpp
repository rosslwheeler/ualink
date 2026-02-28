#include "ualink/memory_model.h"

#include <cassert>
#include <iostream>

#include "ualink/trace.h"

using namespace ualink;

static void test_read_block_aligned() {
  UALINK_TRACE_SCOPED(__func__);
  MemoryModel mem;

  // Write a block
  std::array<std::byte, MemoryModel::kBlockSize> write_data;
  for (std::size_t i = 0; i < write_data.size(); ++i) {
    write_data[i] = std::byte{static_cast<unsigned char>(i)};
  }

  bool result = mem.write_block(0, write_data);
  assert(result);

  // Read it back
  std::array<std::byte, MemoryModel::kBlockSize> read_data;
  result = mem.read_block(0, read_data);
  assert(result);
  assert(read_data == write_data);

  std::cout << "test_read_block_aligned: PASS\n";
}

static void test_read_block_unaligned() {
  UALINK_TRACE_SCOPED(__func__);
  MemoryModel mem;

  std::array<std::byte, MemoryModel::kBlockSize> data;

  // Unaligned address should fail
  bool result = mem.read_block(1, data);
  assert(!result);

  result = mem.read_block(63, data);
  assert(!result);

  result = mem.read_block(65, data);
  assert(!result);

  std::cout << "test_read_block_unaligned: PASS\n";
}

static void test_write_block_unaligned() {
  UALINK_TRACE_SCOPED(__func__);
  MemoryModel mem;

  std::array<std::byte, MemoryModel::kBlockSize> data{};

  // Unaligned address should fail
  bool result = mem.write_block(1, data);
  assert(!result);

  result = mem.write_block(63, data);
  assert(!result);

  std::cout << "test_write_block_unaligned: PASS\n";
}

static void test_read_unallocated_block() {
  UALINK_TRACE_SCOPED(__func__);
  MemoryModel mem;

  // Read from unallocated block should return zeros
  std::array<std::byte, MemoryModel::kBlockSize> data;
  data.fill(std::byte{0xFF});  // Fill with non-zero to verify it gets zeroed

  bool result = mem.read_block(128, data);
  assert(result);

  // Should be all zeros
  for (std::size_t i = 0; i < data.size(); ++i) {
    assert(data[i] == std::byte{0});
  }

  std::cout << "test_read_unallocated_block: PASS\n";
}

static void test_read_blocks() {
  UALINK_TRACE_SCOPED(__func__);
  MemoryModel mem;

  // Write 3 consecutive blocks
  for (std::size_t block = 0; block < 3; ++block) {
    std::array<std::byte, MemoryModel::kBlockSize> data;
    data.fill(std::byte{static_cast<unsigned char>(block + 1)});
    bool result = mem.write_block(block * MemoryModel::kBlockSize, data);
    assert(result);
  }

  // Read them back as multiple blocks
  std::vector<std::array<std::byte, MemoryModel::kBlockSize>> data;
  bool result = mem.read_blocks(0, 3, data);
  assert(result);
  assert(data.size() == 3);

  // Verify contents
  for (std::size_t block = 0; block < 3; ++block) {
    for (std::size_t i = 0; i < MemoryModel::kBlockSize; ++i) {
      assert(data[block][i] == std::byte{static_cast<unsigned char>(block + 1)});
    }
  }

  std::cout << "test_read_blocks: PASS\n";
}

static void test_read_blocks_unaligned() {
  UALINK_TRACE_SCOPED(__func__);
  MemoryModel mem;

  std::vector<std::array<std::byte, MemoryModel::kBlockSize>> data;

  // Unaligned start address should fail
  bool result = mem.read_blocks(1, 2, data);
  assert(!result);

  std::cout << "test_read_blocks_unaligned: PASS\n";
}

static void test_write_blocks() {
  UALINK_TRACE_SCOPED(__func__);
  MemoryModel mem;

  // Prepare multiple blocks
  std::vector<std::array<std::byte, MemoryModel::kBlockSize>> write_data(3);
  for (std::size_t block = 0; block < 3; ++block) {
    write_data[block].fill(std::byte{static_cast<unsigned char>(0xA0 + block)});
  }

  // Write them
  bool result = mem.write_blocks(128, write_data);
  assert(result);

  // Read back and verify
  std::vector<std::array<std::byte, MemoryModel::kBlockSize>> read_data;
  result = mem.read_blocks(128, 3, read_data);
  assert(result);
  assert(read_data == write_data);

  std::cout << "test_write_blocks: PASS\n";
}

static void test_write_blocks_unaligned() {
  UALINK_TRACE_SCOPED(__func__);
  MemoryModel mem;

  std::vector<std::array<std::byte, MemoryModel::kBlockSize>> data(2);

  // Unaligned start address should fail
  bool result = mem.write_blocks(1, data);
  assert(!result);

  std::cout << "test_write_blocks_unaligned: PASS\n";
}

static void test_read_bytes_within_block() {
  UALINK_TRACE_SCOPED(__func__);
  MemoryModel mem;

  // Write a block with known pattern
  std::array<std::byte, MemoryModel::kBlockSize> block_data;
  for (std::size_t i = 0; i < block_data.size(); ++i) {
    block_data[i] = std::byte{static_cast<unsigned char>(i)};
  }
  bool result = mem.write_block(0, block_data);
  assert(result);

  // Read bytes from the middle of the block
  std::vector<std::byte> data;
  result = mem.read_bytes(10, 20, data);
  assert(result);
  assert(data.size() == 20);

  for (std::size_t i = 0; i < 20; ++i) {
    assert(data[i] == std::byte{static_cast<unsigned char>(10 + i)});
  }

  std::cout << "test_read_bytes_within_block: PASS\n";
}

static void test_read_bytes_across_blocks() {
  UALINK_TRACE_SCOPED(__func__);
  MemoryModel mem;

  // Write two consecutive blocks
  std::array<std::byte, MemoryModel::kBlockSize> block0, block1;
  block0.fill(std::byte{0x11});
  block1.fill(std::byte{0x22});
  (void) mem.write_block(0, block0);
  (void) mem.write_block(64, block1);

  // Read across block boundary (last 10 bytes of block 0 + first 10 bytes of block 1)
  std::vector<std::byte> data;
  bool result = mem.read_bytes(54, 20, data);
  assert(result);
  assert(data.size() == 20);

  // First 10 bytes should be 0x11, next 10 should be 0x22
  for (std::size_t i = 0; i < 10; ++i) {
    assert(data[i] == std::byte{0x11});
  }
  for (std::size_t i = 10; i < 20; ++i) {
    assert(data[i] == std::byte{0x22});
  }

  std::cout << "test_read_bytes_across_blocks: PASS\n";
}

static void test_read_bytes_unallocated() {
  UALINK_TRACE_SCOPED(__func__);
  MemoryModel mem;

  // Read from unallocated memory should return zeros
  std::vector<std::byte> data;
  bool result = mem.read_bytes(1000, 100, data);
  assert(result);
  assert(data.size() == 100);

  for (const auto& byte : data) {
    assert(byte == std::byte{0});
  }

  std::cout << "test_read_bytes_unallocated: PASS\n";
}

static void test_write_bytes_within_block() {
  UALINK_TRACE_SCOPED(__func__);
  MemoryModel mem;

  // Write some bytes to the middle of a block
  std::vector<std::byte> write_data(10, std::byte{0xAB});
  bool result = mem.write_bytes(20, write_data);
  assert(result);

  // Read back the whole block
  std::array<std::byte, MemoryModel::kBlockSize> block;
  result = mem.read_block(0, block);
  assert(result);

  // Verify: 0-19 should be zero, 20-29 should be 0xAB, 30-63 should be zero
  for (std::size_t i = 0; i < 20; ++i) {
    assert(block[i] == std::byte{0});
  }
  for (std::size_t i = 20; i < 30; ++i) {
    assert(block[i] == std::byte{0xAB});
  }
  for (std::size_t i = 30; i < 64; ++i) {
    assert(block[i] == std::byte{0});
  }

  std::cout << "test_write_bytes_within_block: PASS\n";
}

static void test_write_bytes_across_blocks() {
  UALINK_TRACE_SCOPED(__func__);
  MemoryModel mem;

  // Write across block boundary
  std::vector<std::byte> write_data(20, std::byte{0xCD});
  bool result = mem.write_bytes(54, write_data);  // Spans byte 54-73 (blocks 0 and 1)
  assert(result);

  // Read both blocks and verify
  std::array<std::byte, MemoryModel::kBlockSize> block0, block1;
  (void) mem.read_block(0, block0);
  (void) mem.read_block(64, block1);

  // Block 0: bytes 54-63 should be 0xCD
  for (std::size_t i = 54; i < 64; ++i) {
    assert(block0[i] == std::byte{0xCD});
  }

  // Block 1: bytes 0-9 should be 0xCD
  for (std::size_t i = 0; i < 10; ++i) {
    assert(block1[i] == std::byte{0xCD});
  }

  std::cout << "test_write_bytes_across_blocks: PASS\n";
}

static void test_write_bytes_read_modify_write() {
  UALINK_TRACE_SCOPED(__func__);
  MemoryModel mem;

  // First write a full block
  std::array<std::byte, MemoryModel::kBlockSize> initial;
  initial.fill(std::byte{0x55});
  (void) mem.write_block(0, initial);

  // Then write bytes in the middle (should read-modify-write)
  std::vector<std::byte> overlay(10, std::byte{0xAA});
  bool result = mem.write_bytes(20, overlay);
  assert(result);

  // Read back and verify
  std::array<std::byte, MemoryModel::kBlockSize> block;
  (void) mem.read_block(0, block);

  // 0-19 and 30-63 should still be 0x55
  for (std::size_t i = 0; i < 20; ++i) {
    assert(block[i] == std::byte{0x55});
  }
  for (std::size_t i = 30; i < 64; ++i) {
    assert(block[i] == std::byte{0x55});
  }
  // 20-29 should be 0xAA
  for (std::size_t i = 20; i < 30; ++i) {
    assert(block[i] == std::byte{0xAA});
  }

  std::cout << "test_write_bytes_read_modify_write: PASS\n";
}

static void test_statistics() {
  UALINK_TRACE_SCOPED(__func__);
  MemoryModel mem;

  assert(mem.total_reads() == 0);
  assert(mem.total_writes() == 0);
  assert(mem.allocated_blocks() == 0);

  // Write a block
  std::array<std::byte, MemoryModel::kBlockSize> data{};
  (void) mem.write_block(0, data);
  assert(mem.total_writes() == 1);
  assert(mem.allocated_blocks() == 1);

  // Write another block
  (void) mem.write_block(64, data);
  assert(mem.total_writes() == 2);
  assert(mem.allocated_blocks() == 2);

  // Read a block
  (void) mem.read_block(0, data);
  assert(mem.total_reads() == 1);

  // Read bytes (counts as one read)
  std::vector<std::byte> bytes;
  (void) mem.read_bytes(0, 10, bytes);
  assert(mem.total_reads() == 2);

  // Write bytes (counts as one write)
  (void) mem.write_bytes(0, bytes);
  assert(mem.total_writes() == 3);

  std::cout << "test_statistics: PASS\n";
}

static void test_clear() {
  UALINK_TRACE_SCOPED(__func__);
  MemoryModel mem;

  // Write some data
  std::array<std::byte, MemoryModel::kBlockSize> data;
  data.fill(std::byte{0xFF});
  (void) mem.write_block(0, data);
  (void) mem.write_block(64, data);

  assert(mem.allocated_blocks() == 2);
  assert(mem.total_writes() == 2);

  // Clear
  mem.clear();

  assert(mem.allocated_blocks() == 0);
  assert(mem.total_reads() == 0);
  assert(mem.total_writes() == 0);

  // Data should be gone (read returns zeros)
  std::array<std::byte, MemoryModel::kBlockSize> read_data;
  (void) mem.read_block(0, read_data);
  for (const auto& byte : read_data) {
    assert(byte == std::byte{0});
  }

  std::cout << "test_clear: PASS\n";
}

int main() {
  UALINK_TRACE_SCOPED(__func__);

  test_read_block_aligned();
  test_read_block_unaligned();
  test_write_block_unaligned();
  test_read_unallocated_block();

  test_read_blocks();
  test_read_blocks_unaligned();
  test_write_blocks();
  test_write_blocks_unaligned();

  test_read_bytes_within_block();
  test_read_bytes_across_blocks();
  test_read_bytes_unallocated();

  test_write_bytes_within_block();
  test_write_bytes_across_blocks();
  test_write_bytes_read_modify_write();

  test_statistics();
  test_clear();

  std::cout << "\nAll memory model tests passed!\n";
  return 0;
}
