#include "ualink/error_codes.h"

#include <cassert>
#include <iostream>
#include <string_view>

#include "ualink/trace.h"

using namespace ualink;

static void test_tl_error_to_string() {
  UALINK_TRACE_SCOPED(__func__);

  // Test all TlError values have proper string representations
  assert(to_string(TlError::NoCommandCredits) == "No command credits available");
  assert(to_string(TlError::NoDataCredits) == "No data credits available");
  assert(to_string(TlError::InvalidVirtualChannel) == "Invalid virtual channel");
  assert(to_string(TlError::InvalidAddress) == "Invalid address");
  assert(to_string(TlError::InvalidLength) == "Invalid length");
  assert(to_string(TlError::InvalidCommand) == "Invalid command");
  assert(to_string(TlError::TagExhausted) == "All tags exhausted");
  assert(to_string(TlError::TagNotFound) == "Tag not found");
  assert(to_string(TlError::InvalidResponse) == "Invalid response");

  std::cout << "test_tl_error_to_string: PASS\n";
}

static void test_mem_error_to_string() {
  UALINK_TRACE_SCOPED(__func__);

  // Test all MemError values have proper string representations
  assert(to_string(MemError::BadAlignment) == "Address not properly aligned");
  assert(to_string(MemError::OutOfRange) == "Address out of valid range");
  assert(to_string(MemError::InvalidBlockSize) == "Invalid block size");

  std::cout << "test_mem_error_to_string: PASS\n";
}

static void test_conv_error_to_string() {
  UALINK_TRACE_SCOPED(__func__);

  // Test all ConvError values have proper string representations
  assert(to_string(ConvError::InvalidRequest) == "Invalid request");
  assert(to_string(ConvError::InvalidData) == "Invalid data");
  assert(to_string(ConvError::FieldOutOfRange) == "Field value out of range");
  assert(to_string(ConvError::UnsupportedCommand) == "Unsupported command");
  assert(to_string(ConvError::MissingData) == "Missing required data");

  std::cout << "test_conv_error_to_string: PASS\n";
}

static void test_tl_error_enum_values() {
  UALINK_TRACE_SCOPED(__func__);

  // Verify enum values are distinct
  assert(static_cast<int>(TlError::NoCommandCredits) != static_cast<int>(TlError::NoDataCredits));
  assert(static_cast<int>(TlError::InvalidVirtualChannel)
         != static_cast<int>(TlError::InvalidAddress));
  assert(static_cast<int>(TlError::InvalidLength) != static_cast<int>(TlError::InvalidCommand));
  assert(static_cast<int>(TlError::TagExhausted) != static_cast<int>(TlError::TagNotFound));

  std::cout << "test_tl_error_enum_values: PASS\n";
}

static void test_error_string_not_empty() {
  UALINK_TRACE_SCOPED(__func__);

  // Ensure all error strings are non-empty
  assert(!to_string(TlError::NoCommandCredits).empty());
  assert(!to_string(TlError::InvalidResponse).empty());
  assert(!to_string(MemError::BadAlignment).empty());
  assert(!to_string(MemError::InvalidBlockSize).empty());
  assert(!to_string(ConvError::InvalidRequest).empty());
  assert(!to_string(ConvError::MissingData).empty());

  std::cout << "test_error_string_not_empty: PASS\n";
}

static void test_constexpr_to_string() {
  UALINK_TRACE_SCOPED(__func__);

  // Verify to_string is constexpr by using it in constexpr context
  constexpr std::string_view tl_err = to_string(TlError::NoCommandCredits);
  constexpr std::string_view mem_err = to_string(MemError::BadAlignment);
  constexpr std::string_view conv_err = to_string(ConvError::InvalidRequest);

  assert(tl_err.length() > 0);
  assert(mem_err.length() > 0);
  assert(conv_err.length() > 0);

  std::cout << "test_constexpr_to_string: PASS\n";
}

int main() {
  UALINK_TRACE_SCOPED(__func__);

  test_tl_error_to_string();
  test_mem_error_to_string();
  test_conv_error_to_string();
  test_tl_error_enum_values();
  test_error_string_not_empty();
  test_constexpr_to_string();

  std::cout << "\nAll error codes tests passed!\n";
  return 0;
}
