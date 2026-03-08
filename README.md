# ualink

Virtual UALink 200 chip implementation - a complete behavioral model of the UALink 200 protocol stack in C++23.

## Overview

This repository implements a flit-accurate behavioral model of the UALink 200 specification, suitable for functional simulation, driver development, and protocol testing.

### Protocol Stack

| Layer | Purpose | Key Components |
|-------|---------|----------------|
| **UPLI** | Protocol Level Interface | Accelerator-facing API for read/write/atomic operations |
| **TL** | Transaction Layer | Credit-based flow control, 64B flits, transaction tracking |
| **DL** | Data Link Layer | 640B flits, CRC, replay buffer, ACK/NAK reliability |

### Key Features

- **Flit-accurate**: Correct 640B DL flits and 64B TL flits with proper field layouts
- **Reliability**: CRC-32 generation/validation, 512-flit replay buffer, ACK/NAK
- **Flow control**: Credit-based (ReqCmd, RspCmd, ReqData, RspData)
- **Wire simulation**: Packet drop, CRC corruption, and latency injection
- **Driver layer**: Sync/async APIs for initiator and target endpoints

## Requirements

- **C++23 compatible compiler**:
  - GCC 14+ (recommended for full `<print>` support)
  - GCC 13+ (minimum)
  - Clang 17+
  - MSVC 19.37+ (Visual Studio 2022 17.7+)
- **CMake** 3.20+

## Build

```bash
make build          # Configure and build
make test           # Build and run all tests
make clean          # Remove build directory
```

Or manually:
```bash
cmake -S . -B build
cmake --build build
```

### Build Options

| Option | Default | Description |
|--------|---------|-------------|
| `UALINK_ENABLE_TRACY` | ON | Enable Tracy profiler integration |
| `ENABLE_COVERAGE` | OFF | Enable code coverage instrumentation (gcov/lcov) |
| `ENABLE_ASAN` | OFF | Enable AddressSanitizer and UndefinedBehaviorSanitizer |

Example with options:
```bash
cmake -S . -B build -DENABLE_COVERAGE=ON
cmake -S . -B build-asan -DENABLE_ASAN=ON
```

## Test

```bash
make test
```

Or manually:
```bash
ctest --output-on-failure --test-dir build
```

37 test executables covering:
- DL layer (flit serialization, CRC, replay, pacing, error injection)
- TL layer (credit management, half-flits, transactions)
- UPLI layer (channels, credits, messages)
- Integration tests (TL-DL, end-to-end, wire simulation)
- Driver tests (initiator, target, simulated system)

## Code Coverage

Build with coverage enabled and generate HTML report:
```bash
cmake -S . -B build-coverage -DENABLE_COVERAGE=ON
cmake --build build-coverage
cd build-coverage && ctest && cmake --build . --target coverage
# Open coverage/html/index.html
```

## Memory Safety Testing

Run tests with AddressSanitizer:
```bash
cmake -S . -B build-asan -DENABLE_ASAN=ON
cmake --build build-asan
cd build-asan && ASAN_OPTIONS=detect_leaks=1 ctest --output-on-failure
```

## Architecture

```mermaid
graph TD
    APP[Application]

    subgraph DL["Driver Layer"]
        INIT["UaLinkInitiatorDriver<br/>- sync read/write<br/>- async submit/poll"]
        TGT["UaLinkTargetDriver<br/>- memory regions<br/>- request callbacks"]
    end

    subgraph EP["UaLinkEndpoint"]
        EP_DESC["UPLI → TL → DL integration<br/>Tag allocation, transaction tracking"]
    end

    subgraph WS["WireSimulator (for testing)"]
        WS_DESC["Bidirectional flit transport<br/>Drop, corruption, latency injection"]
    end

    APP --> DL
    DL --> EP
    EP --> WS
```

## Directory Structure

```
include/ualink/     # Public headers
  dl_*.h            # Data Link layer
  tl_*.h            # Transaction layer
  upli_*.h          # Protocol Level Interface
  driver_types.h    # Driver core types
  initiator_driver.h
  target_driver.h
  simulated_system.h

src/                # Implementation files

tests/              # Test executables
  *_test.cpp        # Unit and integration tests

third-party/tracy/  # Tracy profiler (submodule)
```

## Usage Example

```cpp
#include "ualink/simulated_system.h"

using namespace ualink;

// Create a simulated system with initiator and target
SimulatedSystem::Config config{};
SimulatedSystem system(config);

// Write data to target memory
std::array<std::byte, 64> data{};
system.memory().write_block(0x1000, data);

// Read via initiator driver (synchronous)
std::array<std::byte, 64> buffer{};
auto result = system.initiator().read_sync(0x1000, buffer);

// Or use async API
auto tag = system.initiator().submit_read(request);
system.run_until_idle(1000);

std::vector<CompletionDescriptor> completions(10);
system.initiator().poll_completions(completions);
```

## Tracing

All functions are instrumented with Tracy profiler macros (`UALINK_TRACE_SCOPED`). Enable Tracy capture to profile execution.
