# UALink 200 Beginner's Guide

A comprehensive guide to getting started with the UALink 200 behavioral model.

## Table of Contents

1. [Introduction](#introduction)
2. [Prerequisites & Setup](#prerequisites--setup)
3. [Protocol Stack Deep Dive](#protocol-stack-deep-dive)
4. [Getting Started with SimulatedSystem](#getting-started-with-simulatedsystem)
5. [Synchronous vs Asynchronous Operations](#synchronous-vs-asynchronous-operations)
6. [Transaction Tags & Virtual Channels](#transaction-tags--virtual-channels)
7. [Credit-Based Flow Control](#credit-based-flow-control)
8. [Batch Operations](#batch-operations)
9. [Target Driver & Memory Model](#target-driver--memory-model)
10. [Fault Injection & Reliability Testing](#fault-injection--reliability-testing)
11. [Tracing & Debugging](#tracing--debugging)
12. [Next Steps](#next-steps)

---

## Introduction

### What is UALink 200?

UALink 200 is a high-bandwidth, low-latency interconnect protocol designed for AI accelerator communication. This repository provides a **flit-accurate behavioral model** of the complete protocol stack in C++23, suitable for:

- **Functional simulation**: Test your accelerator firmware without hardware
- **Driver development**: Build and test drivers against a working protocol stack
- **Protocol analysis**: Understand UALink behavior at the flit level
- **Reliability testing**: Inject faults to verify error handling

### Use Cases

| Use Case | Description |
|----------|-------------|
| Driver testing | Test initiator/target drivers without real hardware |
| Protocol learning | Study how credits, flits, and transactions work |
| Integration testing | Verify end-to-end data flow with fault injection |
| Performance modeling | Measure latencies and throughput in simulation |

### Architecture Overview

The UALink 200 stack consists of three layers:

```mermaid
graph TD
    UPLI["<b>UPLI (Protocol Level Interface)</b><br/>High-level read/write/atomic message abstraction<br/>What you see: Simple read/write commands"]
    TL["<b>TL (Transaction Layer)</b><br/>Credit-based flow control, 64B flits, transaction tracking<br/>What it does: Manages in-flight transactions and credits"]
    DL["<b>DL (Data Link Layer)</b><br/>640B flit serialization, CRC, replay, ACK/NAK, pacing<br/>What it does: Reliable transmission over the physical link"]

    UPLI <--> TL
    TL <--> DL
```

### System Component Diagram

```mermaid
graph TB
    subgraph "Initiator Side"
        APP[Application Code]
        ID[UaLinkInitiatorDriver]
        IE[UaLinkEndpoint]
        subgraph "Protocol Stack"
            IU[UPLI Layer]
            IT[TL Layer]
            IDL[DL Layer]
        end
    end

    subgraph "Wire"
        WS[WireSimulator]
    end

    subgraph "Target Side"
        TD[UaLinkTargetDriver]
        TE[UaLinkEndpoint]
        subgraph "Protocol Stack "
            TU[UPLI Layer]
            TT[TL Layer]
            TDL[DL Layer]
        end
        MEM[MemoryModel]
    end

    APP --> ID
    ID --> IE
    IE --> IU
    IU --> IT
    IT --> IDL
    IDL <--> WS
    WS <--> TDL
    TDL --> TT
    TT --> TU
    TU --> TE
    TE --> TD
    TD --> MEM
```

---

## Prerequisites & Setup

### System Requirements

| Requirement | Minimum | Recommended |
|-------------|---------|-------------|
| **Compiler** | GCC 13+ or Clang 17+ | GCC 14+ |
| **CMake** | 3.20+ | 3.28+ |
| **Standard** | C++23 | C++23 |

### Building the Project

**Quick Start:**
```bash
# Clone and build
cd ualink
make build

# Run all tests
make test

# Clean build artifacts
make clean
```

**Manual Build:**
```bash
cmake -S . -B build
cmake --build build
```

**Build with Options:**
```bash
# Enable code coverage
cmake -S . -B build-coverage -DENABLE_COVERAGE=ON

# Enable AddressSanitizer
cmake -S . -B build-asan -DENABLE_ASAN=ON

# Disable Tracy profiler
cmake -S . -B build -DUALINK_ENABLE_TRACY=OFF
```

### Project Directory Structure

```mermaid
graph TD
    ROOT[ualink/]
    INC[include/ualink/<br/>Public headers]
    SRC[src/<br/>Implementation files]
    TESTS[tests/<br/>Test executables]
    DOCS[docs/<br/>Documentation]
    TRACY[third-party/tracy/<br/>Tracy profiler]

    ROOT --> INC
    ROOT --> SRC
    ROOT --> TESTS
    ROOT --> DOCS
    ROOT --> TRACY

    INC --> SIM_H[simulated_system.h<br/>Start here!]
    INC --> INIT_H[initiator_driver.h<br/>Request sender]
    INC --> TGT_H[target_driver.h<br/>Request handler]
    INC --> DRV_H[driver_types.h<br/>Shared types]
    INC --> EP_H[ualink_endpoint.h<br/>Low-level protocol stack]
    INC --> DL_H["dl_*.h<br/>Data Link layer"]
    INC --> TL_H["tl_*.h<br/>Transaction layer"]
    INC --> UPLI_H["upli_*.h<br/>Protocol Level Interface"]
```

### Running Tests

```bash
# Run all 37+ tests
ctest --output-on-failure --test-dir build

# Run a specific test
./build/simulated_system_test
./build/ualink_endpoint_test
```

---

## Protocol Stack Deep Dive

### Read Request Flow

The following diagram shows the complete journey of a read request through the UALink stack:

```mermaid
sequenceDiagram
    participant App as Application
    participant Init as Initiator Driver
    participant IUPLI as UPLI (Initiator)
    participant ITL as TL (Initiator)
    participant IDL as DL (Initiator)
    participant Wire as Wire Simulator
    participant TDL as DL (Target)
    participant TTL as TL (Target)
    participant TUPLI as UPLI (Target)
    participant Tgt as Target Driver
    participant Mem as Memory

    App->>Init: read_sync(addr, buffer)
    Init->>IUPLI: Create read request
    Note over IUPLI: Assign tag, check credits
    IUPLI->>ITL: UPLI Read Message
    Note over ITL: Package into 64B TL flit
    ITL->>IDL: TL Flit (ReqCmd)
    Note over IDL: Pack into 640B DL flit, add CRC
    IDL->>Wire: DL Flit
    Note over Wire: Simulate transmission
    Wire->>TDL: DL Flit
    Note over TDL: Validate CRC, send ACK
    TDL->>TTL: TL Flit
    TTL->>TUPLI: UPLI Read Message
    TUPLI->>Tgt: IncomingRequest
    Tgt->>Mem: read_block(addr)
    Mem-->>Tgt: Data
    Tgt->>TUPLI: Response with data
    TUPLI->>TTL: UPLI Read Response
    Note over TTL: Package into TL flit
    TTL->>TDL: TL Flit (RspData)
    Note over TDL: Pack into DL flit, add CRC
    TDL->>Wire: DL Flit
    Wire->>IDL: DL Flit
    Note over IDL: Validate CRC, send ACK
    IDL->>ITL: TL Flit
    ITL->>IUPLI: UPLI Read Response
    IUPLI->>Init: Completion with data
    Init-->>App: DriverResult (success)
```

### Write Request Flow

Write requests flow similarly, but data travels from initiator to target:

```mermaid
sequenceDiagram
    participant App as Application
    participant Init as Initiator Driver
    participant IUPLI as UPLI (Initiator)
    participant ITL as TL (Initiator)
    participant IDL as DL (Initiator)
    participant Wire as Wire Simulator
    participant TDL as DL (Target)
    participant TTL as TL (Target)
    participant TUPLI as UPLI (Target)
    participant Tgt as Target Driver
    participant Mem as Memory

    App->>Init: write_sync(addr, data)
    Init->>IUPLI: Create write request
    Note over IUPLI: Assign tag, check credits
    IUPLI->>ITL: UPLI Write Message + Data
    Note over ITL: Package into TL flits (cmd + data)
    ITL->>IDL: TL Flits (ReqCmd + ReqData)
    Note over IDL: Pack into 640B DL flit(s)
    IDL->>Wire: DL Flit(s)
    Wire->>TDL: DL Flit(s)
    Note over TDL: Validate CRC, send ACK
    TDL->>TTL: TL Flits
    TTL->>TUPLI: UPLI Write Message
    TUPLI->>Tgt: IncomingRequest + data
    Tgt->>Mem: write_block(addr, data)
    Mem-->>Tgt: Success
    Tgt->>TUPLI: Write completion
    TUPLI->>TTL: UPLI Write Response
    TTL->>TDL: TL Flit (RspCmd)
    TDL->>Wire: DL Flit
    Wire->>IDL: DL Flit
    IDL->>ITL: TL Flit
    ITL->>IUPLI: Write Response
    IUPLI->>Init: Completion
    Init-->>App: DriverResult (success)
```

### DL Retry Flow (Packet Drop Recovery)

When a DL flit is dropped or corrupted, the replay mechanism recovers:

```mermaid
sequenceDiagram
    participant IDL as DL (Initiator)
    participant RB as Replay Buffer
    participant Wire as Wire Simulator
    participant TDL as DL (Target)

    IDL->>RB: Store flit (seq=5)
    IDL->>Wire: DL Flit (seq=5)
    Note over Wire: Packet dropped!
    Wire--xTDL: Lost

    Note over TDL: Timeout waiting for seq=5
    TDL->>Wire: NAK (expected seq=5)
    Wire->>IDL: NAK (seq=5)

    Note over IDL: NAK received, replay from seq=5
    IDL->>RB: Get flit (seq=5)
    RB-->>IDL: Flit data
    IDL->>Wire: DL Flit (seq=5) [RETRY]
    Wire->>TDL: DL Flit (seq=5)
    Note over TDL: CRC valid
    TDL->>Wire: ACK (seq=5)
    Wire->>IDL: ACK (seq=5)
    Note over IDL: Remove from replay buffer
    IDL->>RB: Release flit (seq=5)
```

### UPLI Layer (Protocol Level Interface)

The UPLI layer provides the high-level API that accelerators use. It abstracts away all the complexity of transactions, credits, and flits.

**Key Operations:**
- **Read**: Request data from a remote address
- **Write**: Send data to a remote address
- **Atomic**: Read-modify-write operations (compare-swap, fetch-add, etc.)

**What happens under the hood:**
1. Your read/write request is packaged into a UPLI message
2. The message is assigned a transaction tag for tracking
3. Credits are checked to ensure the remote can accept the request
4. The request flows down to TL for transmission

### Transaction Layer (TL)

The TL layer manages the flow of transactions between endpoints using **credit-based flow control**.

**Key Concepts:**
- **64-byte flits**: Transactions are broken into 64-byte units called TL flits
- **Transaction tags**: Each request gets a unique 16-bit tag (0-65535)
- **Credits**: Tokens that control how many requests can be in flight

**Credit Classes:**
| Class | Direction | Purpose |
|-------|-----------|---------|
| ReqCmd | Initiator → Target | Request command credits |
| RspCmd | Target → Initiator | Response command credits |
| ReqData | Initiator → Target | Write data credits |
| RspData | Target → Initiator | Read data credits |

### Data Link Layer (DL)

The DL layer handles reliable transmission over the physical link.

**Key Features:**
- **640-byte flits**: TL flits are packed into 640-byte DL flits for transmission
- **CRC-32**: Each flit includes a 32-bit CRC for error detection
- **Replay buffer**: Up to 512 flits are buffered for retransmission
- **ACK/NAK**: Receiver acknowledges successful receipt or requests replay

**DL Flit Structure:**
```mermaid
graph TD
    subgraph DL_FLIT["DL Flit - 640 bytes"]
        HDR["Flit Header (16 bytes)"]
        SEG["Segment Headers (112 bytes)<br/>describes up to 10 TL flits"]
        PAY["Payload (512 bytes)<br/>contains the TL flit data"]
        TOT["Total: 640 bytes per DL flit"]
    end

    HDR --> SEG --> PAY --> TOT
```

```mermaid
block-beta
    columns 1
    block:header["Flit Header (16 bytes)"]
        columns 4
        seq["Seq Num<br/>2B"]
        ack["ACK/NAK<br/>2B"]
        crc["CRC-32<br/>4B"]
        ctrl["Control<br/>8B"]
    end
    block:segments["Segment Headers (112 bytes)"]
        columns 5
        s1["Seg 0"]
        s2["Seg 1"]
        s3["..."]
        s4["Seg 9"]
        s5["(up to 10 TL flits)"]
    end
    block:payload["Payload (512 bytes)"]
        columns 8
        t1["TL Flit 0<br/>64B"]
        t2["TL Flit 1<br/>64B"]
        t3["TL Flit 2<br/>64B"]
        t4["..."]
        t5["..."]
        t6["..."]
        t7["..."]
        t8["TL Flit 7<br/>64B"]
    end
```

---

## Getting Started with SimulatedSystem

The `SimulatedSystem` class is the **recommended starting point** for all users. It creates a complete test environment with:

- An initiator endpoint (sends requests)
- A target endpoint (handles requests)
- A wire simulator (connects them)
- A memory model (backing storage for the target)

```mermaid
graph LR
    subgraph SimulatedSystem
        subgraph "Initiator"
            ID[InitiatorDriver]
            IE[Endpoint]
        end

        WS[WireSimulator<br/>---<br/>Drop injection<br/>CRC corruption<br/>Latency]

        subgraph "Target"
            TE[Endpoint]
            TD[TargetDriver]
            MM[MemoryModel<br/>1MB]
        end

        ID --> IE
        IE <--> WS
        WS <--> TE
        TE --> TD
        TD --> MM
    end

    App[Your Code] --> ID
    App -.-> |"memory().write_block()"| MM
```

### Your First Program

```cpp
#include "ualink/simulated_system.h"
#include <array>
#include <print>

using namespace ualink;

int main() {
    // 1. Create a simulated system with default configuration
    SimulatedSystem::Config config{};
    SimulatedSystem system(config);

    // 2. Write some test data directly into target memory
    std::array<std::byte, 64> write_data{};
    for (std::size_t i = 0; i < write_data.size(); ++i) {
        write_data[i] = static_cast<std::byte>(i + 0x42);
    }
    system.memory().write_block(0x1000, write_data);

    // 3. Read the data back using the initiator driver
    std::array<std::byte, 64> read_buffer{};
    auto result = system.initiator().read_sync(
        0x1000,                            // Remote address
        read_buffer,                        // Buffer to receive data
        std::chrono::milliseconds{100}     // Timeout
    );

    // 4. Run simulation to completion
    system.run_until_idle(1000);

    // 5. Check the result
    if (result.success()) {
        std::println("Read {} bytes successfully", result.bytes_transferred);
    } else {
        std::println("Read failed: {}", to_string(result.error));
    }

    return 0;
}
```

### SimulatedSystem Configuration

```cpp
SimulatedSystem::Config config{};

// Wire simulation settings
config.wire.packet_drop_probability = 0.0;      // No drops by default
config.wire.crc_corruption_probability = 0.0;   // No corruption
config.wire.max_latency_ticks = 0;              // Immediate delivery

// Credit settings
config.initial_cmd_credits = 32;   // Command credits per class
config.initial_data_credits = 64;  // Data credits per class

// Target memory size
config.target_memory_size = 1024 * 1024;  // 1MB (default)
```

### Simulation Control

```cpp
SimulatedSystem system(config);

// Run for exactly N ticks
system.run_ticks(100);

// Run until all queues are empty (or max_ticks reached)
std::size_t ticks_run = system.run_until_idle(10000);

// Run until a custom condition is met
std::size_t ticks = system.run_until(
    [&]() { return system.initiator().outstanding_requests() == 0; },
    10000  // max ticks
);

// Check current simulation time
std::size_t current = system.current_tick();

// Check if system is idle
bool idle = system.is_idle();
```

---

## Synchronous vs Asynchronous Operations

### When to Use Each

| API Style | Best For |
|-----------|----------|
| **Synchronous** | Simple programs, debugging, sequential access |
| **Asynchronous** | High throughput, multiple concurrent requests |

```mermaid
graph TB
    subgraph "Synchronous Flow"
        S1[read_sync] --> S2[Block until complete]
        S2 --> S3[Return result]
    end

    subgraph "Asynchronous Flow"
        A1[submit_read] --> A2[Return tag immediately]
        A2 --> A3[Do other work...]
        A3 --> A4[run_until_idle]
        A4 --> A5[poll_completions]
        A5 --> A6[Process results]
    end
```

### Synchronous API

The synchronous API blocks until the operation completes or times out.

```cpp
// Synchronous read
std::array<std::byte, 64> buffer{};
auto result = system.initiator().read_sync(
    0x1000,                           // Address
    buffer,                           // Destination buffer
    std::chrono::milliseconds{100}    // Timeout (0 = default timeout)
);

if (result.success()) {
    std::println("Read {} bytes", result.bytes_transferred);
} else {
    std::println("Error: {}", to_string(result.error));
}

// Synchronous write
std::array<std::byte, 64> data{};
auto write_result = system.initiator().write_sync(
    0x2000,                           // Address
    data,                             // Source data
    std::chrono::milliseconds{100}
);
```

### Asynchronous API

The asynchronous API returns immediately and lets you poll for completions.

```cpp
// 1. Create a request descriptor
RequestDescriptor request{};
request.type = RequestDescriptor::Type::Read;
request.remote_addr = 0x1000;
request.buffer = buffer;
request.length = 64;
request.vc = 0;                    // Virtual channel 0
request.user_context = nullptr;   // Optional context for tracking

// 2. Submit the request (returns transaction tag)
auto tag_result = system.initiator().submit_read(request);
if (!tag_result) {
    std::println("Submit failed: {}", to_string(tag_result.error()));
    return;
}
std::uint16_t tag = tag_result.value();
std::println("Submitted request with tag {}", tag);

// 3. Run simulation to process the request
system.run_until_idle(1000);

// 4. Poll for completions
std::vector<CompletionDescriptor> completions(10);
std::size_t num_completed = system.initiator().poll_completions(completions);

for (std::size_t i = 0; i < num_completed; ++i) {
    const auto& comp = completions[i];
    std::println("Tag {} completed: status={}, bytes={}",
                 comp.tag, comp.status, comp.bytes_transferred);
}
```

### Waiting for Specific Requests

```cpp
// Wait for a specific tag to complete
auto tag = system.initiator().submit_read(request).value();

// This blocks until the specific tag completes
auto completion_result = system.initiator().wait_for_completion(
    tag,
    std::chrono::milliseconds{1000}
);

if (completion_result) {
    std::println("Completed with {} bytes", completion_result->bytes_transferred);
}
```

### Checking Outstanding Requests

```cpp
// How many requests are still pending?
std::size_t pending = system.initiator().outstanding_requests();

// Is a specific tag still pending?
bool still_waiting = system.initiator().is_pending(tag);
```

---

## Transaction Tags & Virtual Channels

### Understanding Transaction Tags

Every request in UALink gets a unique **transaction tag** (0-65535). Tags are used to:

- Match responses to their original requests
- Track multiple concurrent requests
- Enable out-of-order completion

### Transaction Lifecycle

```mermaid
stateDiagram-v2
    [*] --> Allocated: submit_read/write()
    Allocated --> Pending: Request sent
    Pending --> InFlight: DL flit transmitted
    InFlight --> Pending: NAK received (retry)
    InFlight --> Completed: Response received
    Completed --> [*]: poll_completions()

    note right of Pending
        Waiting for credits
        or DL availability
    end note

    note right of InFlight
        In replay buffer
        until ACK received
    end note
```

```cpp
// Tags are returned when you submit a request
auto tag = system.initiator().submit_read(request).value();

// You can check if a tag is still pending
if (system.initiator().is_pending(tag)) {
    std::println("Tag {} is still in flight", tag);
}

// Completions include the tag for matching
std::vector<CompletionDescriptor> completions(10);
system.initiator().poll_completions(completions);
for (const auto& comp : completions) {
    std::println("Tag {} completed", comp.tag);
}
```

### Tag Exhaustion

With 65536 possible tags, exhaustion is rare but possible under extreme load:

```cpp
auto tag_result = system.initiator().submit_read(request);
if (!tag_result) {
    if (tag_result.error() == DriverError::TagExhausted) {
        // Wait for some completions before submitting more
        system.run_ticks(100);
        system.initiator().poll_completions(completions);
        // Retry...
    }
}
```

### Virtual Channels

UALink supports 4 **virtual channels** (0-3) for prioritization and deadlock avoidance.

```cpp
// Configure default VC in device handle
DeviceHandle device{};
device.local_acc_id = 1;
device.remote_acc_id = 2;
device.default_vc = 0;  // Default virtual channel

// Or specify VC per-request
RequestDescriptor request{};
request.vc = 2;  // Use VC 2 for this request
```

**Virtual Channel Guidelines:**

| VC | Typical Use |
|----|-------------|
| 0 | General traffic (default) |
| 1 | Low-priority background transfers |
| 2 | High-priority commands |
| 3 | Reserved/special |

---

## Credit-Based Flow Control

### How Credits Work

Credits prevent a sender from overwhelming a receiver. Before sending:

1. Sender checks if it has credits for that message type
2. If credits available, decrement and send
3. If no credits, wait until receiver grants more
4. Receiver sends credit returns as it processes messages

### Credit Flow Diagram

```mermaid
sequenceDiagram
    participant Init as Initiator TL
    participant Tgt as Target TL

    Note over Init: Initial credits: ReqCmd=32

    Init->>Tgt: Read Request (consumes 1 ReqCmd credit)
    Note over Init: ReqCmd credits: 31

    Init->>Tgt: Read Request (consumes 1 ReqCmd credit)
    Note over Init: ReqCmd credits: 30

    Note over Tgt: Process request, free buffer space

    Tgt-->>Init: Credit Return (+2 ReqCmd)
    Note over Init: ReqCmd credits: 32

    Init->>Tgt: Write Request (consumes 1 ReqCmd + 1 ReqData)
    Note over Init: ReqCmd: 31, ReqData: 63

    Tgt->>Init: Read Response (consumes 1 RspData)
    Note over Tgt: RspData credits: 63

    Init-->>Tgt: Credit Return (+1 RspData)
    Note over Tgt: RspData credits: 64
```

### Credit Classes

```mermaid
graph LR
    subgraph "Initiator → Target"
        RC[ReqCmd<br/>Request Commands]
        RD[ReqData<br/>Write Data]
    end

    subgraph "Target → Initiator"
        SC[RspCmd<br/>Response Commands]
        SD[RspData<br/>Read Data]
    end

    RC --> |"Read/Write requests"| T[Target]
    RD --> |"Write payload"| T
    I[Initiator] --> |"Read responses"| SD
    I --> |"Write completions"| SC
```

```mermaid
graph LR
    I[Initiator] -->|"ReqCmd (request commands)"| T[Target]
    T -->|"RspCmd (response commands)"| I
    I -->|"ReqData (write data)"| T
    T -->|"RspData (read data)"| I
```

### Configuring Initial Credits

```cpp
SimulatedSystem::Config config{};
config.initial_cmd_credits = 32;   // ReqCmd/RspCmd credits
config.initial_data_credits = 64;  // ReqData/RspData credits
```

### Observing Credit Flow

```cpp
// Get endpoint statistics (includes credit information)
auto stats = system.get_stats();
std::println("Requests submitted: {}", stats.initiator.requests_submitted);
std::println("Requests completed: {}", stats.initiator.requests_completed);
```

### Credit Exhaustion (Backpressure)

When credits are exhausted, new requests will fail:

```cpp
auto result = system.initiator().submit_read(request);
if (!result && result.error() == DriverError::QueueFull) {
    // Backpressure - wait for completions to free credits
    system.run_until_idle(100);
    // Credits are returned when responses are processed
}
```

---

## Batch Operations

### When to Use Batches

Batch operations are ideal when you need to:

- Transfer large amounts of data efficiently
- Minimize per-request overhead
- Submit multiple related requests atomically

### Submitting Batch Requests

```cpp
// Prepare multiple buffers
std::array<std::byte, 64> buf1{}, buf2{}, buf3{};

// Create request descriptors
std::array<RequestDescriptor, 3> requests{};

requests[0].type = RequestDescriptor::Type::Read;
requests[0].remote_addr = 0x1000;
requests[0].buffer = buf1;
requests[0].length = 64;

requests[1].type = RequestDescriptor::Type::Read;
requests[1].remote_addr = 0x1040;
requests[1].buffer = buf2;
requests[1].length = 64;

requests[2].type = RequestDescriptor::Type::Read;
requests[2].remote_addr = 0x1080;
requests[2].buffer = buf3;
requests[2].length = 64;

// Submit batch
std::array<std::uint16_t, 3> tags{};
std::size_t submitted = system.initiator().submit_batch(requests, tags);

std::println("Submitted {} of {} requests", submitted, requests.size());
for (std::size_t i = 0; i < submitted; ++i) {
    std::println("  Request {} got tag {}", i, tags[i]);
}
```

### Bulk Memory Transfer Example

```cpp
// Transfer 4KB in 64-byte chunks
constexpr std::size_t kBlockSize = 64;
constexpr std::size_t kTotalSize = 4096;
constexpr std::size_t kNumBlocks = kTotalSize / kBlockSize;

std::vector<std::array<std::byte, kBlockSize>> buffers(kNumBlocks);
std::vector<RequestDescriptor> requests(kNumBlocks);
std::vector<std::uint16_t> tags(kNumBlocks);

for (std::size_t i = 0; i < kNumBlocks; ++i) {
    requests[i].type = RequestDescriptor::Type::Read;
    requests[i].remote_addr = 0x1000 + i * kBlockSize;
    requests[i].buffer = buffers[i];
    requests[i].length = kBlockSize;
}

// Submit all at once
system.initiator().submit_batch(requests, tags);

// Process all requests
system.run_until_idle(10000);

// Check all completions
std::vector<CompletionDescriptor> completions(kNumBlocks);
std::size_t completed = system.initiator().poll_completions(completions);
std::println("Completed {} of {} transfers", completed, kNumBlocks);
```

---

## Target Driver & Memory Model

### Setting Up a Target

The target driver handles incoming requests and serves data from its memory model.

```cpp
// The SimulatedSystem creates a target automatically, but you can also
// create targets manually:

// Create a memory model (backing storage)
MemoryModel memory(1024 * 1024);  // 1MB

// Configure target
UaLinkTargetDriver::Config target_config{};
target_config.device.local_acc_id = 2;
target_config.device.remote_acc_id = 1;
target_config.memory = &memory;
target_config.auto_respond = true;  // Automatically handle requests

UaLinkTargetDriver target(target_config);
```

### Pre-populating Target Memory

```cpp
// Write test data into target memory
std::array<std::byte, 64> data{};
for (std::size_t i = 0; i < data.size(); ++i) {
    data[i] = static_cast<std::byte>(i);
}
system.memory().write_block(0x1000, data);

// Read it back to verify
std::array<std::byte, 64> verify{};
system.memory().read_block(0x1000, verify);
```

### Memory Region Registration

Targets can restrict which addresses are accessible:

```cpp
// Register an accessible memory region
system.target().register_region(
    0x1000,     // Base address
    0x10000,    // Size (64KB)
    false       // read_only = false (read/write)
);

// Register a read-only region
system.target().register_region(0x100000, 0x1000, true);

// Check if an address is valid
bool valid = system.target().is_address_valid(0x1000, 64);
```

### Custom Request Handling

For advanced use cases, you can intercept and handle requests yourself:

```cpp
// Set a custom callback
system.target().set_request_callback(
    [](const IncomingRequest& req, ResponseBuilder& response) -> bool {
        std::println("Received {} to address 0x{:x}",
                     req.cmd == 0x01 ? "READ" : "WRITE",
                     req.addr);

        // Option 1: Handle it ourselves
        if (req.addr == 0xDEAD) {
            response.set_status(0xFF);  // Error status
            return true;  // We handled it
        }

        // Option 2: Let default handler process it
        return false;
    }
);

// Clear callback to restore default handling
system.target().clear_request_callback();
```

---

## Fault Injection & Reliability Testing

### Why Inject Faults?

Fault injection helps you:

- Test error handling code paths
- Verify retransmission logic works
- Ensure your driver handles link errors gracefully

### Fault Types and Recovery

```mermaid
flowchart TD
    subgraph "Fault Types"
        DROP[Packet Drop]
        CRC[CRC Corruption]
        LAT[Latency]
    end

    subgraph "Detection"
        DROP --> TIMEOUT[Timeout at receiver]
        CRC --> CRCFAIL[CRC validation fails]
        LAT --> DELAY[Delayed delivery]
    end

    subgraph "Recovery"
        TIMEOUT --> NAK[Send NAK]
        CRCFAIL --> NAK
        NAK --> REPLAY[Replay from buffer]
        REPLAY --> RETX[Retransmit flit]
        DELAY --> OK[Normal processing]
    end

    RETX --> SUCCESS[Successful delivery]
    OK --> SUCCESS
```

### Wire Simulator Configuration

```cpp
// Probabilistic fault injection
SimulatedSystem::Config config{};
config.wire.packet_drop_probability = 0.01;      // 1% drop rate
config.wire.crc_corruption_probability = 0.001;  // 0.1% corruption
config.wire.max_latency_ticks = 5;               // Random latency 0-5 ticks
```

### Deterministic Fault Injection

For reproducible tests, inject faults at specific points:

```cpp
SimulatedSystem system(config);

// Drop the next 2 flits from initiator to target
system.inject_drops_a_to_b(2);

// Corrupt the next flit from target to initiator
system.inject_corruption_b_to_a(1);
```

### Testing Retransmission

```cpp
// This test verifies that the replay buffer works
void test_retransmission() {
    SimulatedSystem::Config config{};
    SimulatedSystem system(config);

    // Pre-populate memory
    std::array<std::byte, 64> data{};
    system.memory().write_block(0x1000, data);

    // Inject a drop
    system.inject_drops_a_to_b(1);

    // Submit a read
    std::array<std::byte, 64> buffer{};
    RequestDescriptor req{};
    req.type = RequestDescriptor::Type::Read;
    req.remote_addr = 0x1000;
    req.buffer = buffer;
    req.length = 64;

    system.initiator().submit_read(req);

    // Run simulation (replay should occur)
    system.run_until_idle(1000);

    // Verify the drop was recorded
    auto stats = system.get_stats();
    assert(stats.wire.flits_dropped_a_to_b == 1);

    // Request should still complete (via retransmission)
    std::vector<CompletionDescriptor> completions(1);
    system.initiator().poll_completions(completions);
}
```

### Observing Fault Statistics

```cpp
auto stats = system.get_stats();

std::println("Wire Statistics:");
std::println("  A->B: sent={}, delivered={}, dropped={}, corrupted={}",
             stats.wire.flits_sent_a_to_b,
             stats.wire.flits_delivered_a_to_b,
             stats.wire.flits_dropped_a_to_b,
             stats.wire.flits_corrupted_a_to_b);

std::println("  B->A: sent={}, delivered={}, dropped={}, corrupted={}",
             stats.wire.flits_sent_b_to_a,
             stats.wire.flits_delivered_b_to_a,
             stats.wire.flits_dropped_b_to_a,
             stats.wire.flits_corrupted_b_to_a);

// Reset stats for next measurement
system.reset_stats();
```

---

## Tracing & Debugging

### Tracy Profiler Integration

All functions in the codebase are instrumented with Tracy profiler macros.

**Enable Tracy in your build:**
```bash
cmake -S . -B build -DUALINK_ENABLE_TRACY=ON
cmake --build build
```

**Run with Tracy capture:**
```bash
# Terminal 1: Start Tracy capture
tracy-capture -o output.tracy

# Terminal 2: Run your program
./build/my_test

# View the trace
tracy output.tracy
```

### Using UALINK_TRACE_SCOPED

When writing your own code, add tracing:

```cpp
#include "ualink/trace.h"

void my_function() {
    UALINK_TRACE_SCOPED(__func__);

    // Your code here...
    // The trace will show time spent in this function
}
```

### Common Debugging Techniques

**1. Check request/response matching:**
```cpp
auto tag = system.initiator().submit_read(request).value();
std::println("Submitted tag {}", tag);

system.run_until_idle(1000);

std::vector<CompletionDescriptor> completions(10);
auto count = system.initiator().poll_completions(completions);
for (std::size_t i = 0; i < count; ++i) {
    std::println("Completed tag {}: status={}",
                 completions[i].tag, completions[i].status);
}
```

**2. Verify memory contents:**
```cpp
std::array<std::byte, 64> verify{};
system.memory().read_block(address, verify);
// Inspect verify contents
```

**3. Monitor wire traffic:**
```cpp
system.run_ticks(1);  // Step one tick at a time
auto stats = system.get_stats();
std::println("Flits in flight: A->B={}, B->A={}",
             stats.wire.flits_sent_a_to_b - stats.wire.flits_delivered_a_to_b,
             stats.wire.flits_sent_b_to_a - stats.wire.flits_delivered_b_to_a);
```

**4. Run with AddressSanitizer:**
```bash
cmake -S . -B build-asan -DENABLE_ASAN=ON
cmake --build build-asan
ASAN_OPTIONS=detect_leaks=1 ./build-asan/my_test
```

---

## Next Steps

### Further Reading

| Document | Description |
|----------|-------------|
| [coding-standards.md](coding-standards.md) | C++23 style guide and conventions |
| [phase4-upli-design.md](phase4-upli-design.md) | UPLI layer design documentation |
| [dl-message-handler-design.md](dl-message-handler-design.md) | Data Link layer architecture |
| [plan.md](plan.md) | Development roadmap and phases |
| UALink200_Specification_v1.0.pdf | Official protocol specification |

### Explore the Tests

The test files in `tests/` are excellent examples of API usage:

| Test File | What It Demonstrates |
|-----------|---------------------|
| `simulated_system_test.cpp` | Full system setup, read/write, fault injection |
| `driver_test.cpp` | Initiator and target driver APIs |
| `ualink_endpoint_test.cpp` | Low-level endpoint operations |
| `ualink_end_to_end_test.cpp` | Complete protocol flow |
| `ualink_wire_simulation_test.cpp` | Wire simulator features |

### Low-Level API

For advanced users, the `UaLinkEndpoint` class provides direct access to the protocol stack:

```cpp
#include "ualink/ualink_endpoint.h"

// Low-level endpoint creation
UaLinkEndpoint::Config ep_config{};
ep_config.device.local_acc_id = 1;
ep_config.device.remote_acc_id = 2;

UaLinkEndpoint endpoint(ep_config);

// Direct transaction submission
endpoint.send_read_request(address, length, tag, vc);
endpoint.send_write_request(address, data, tag, vc);

// Flit handling
dl::DlFlit flit = endpoint.get_next_flit();
endpoint.receive_flit(incoming_flit);
```

---

## Quick Reference

### Common Types

```cpp
// Device identification
struct DeviceHandle {
    std::uint16_t local_acc_id;   // Our accelerator ID (10 bits)
    std::uint16_t remote_acc_id;  // Remote accelerator ID (10 bits)
    std::uint8_t default_vc;      // Default virtual channel (0-3)
};

// Request description
struct RequestDescriptor {
    Type type;                     // Read or Write
    std::uint64_t remote_addr;     // Target address
    std::span<std::byte> buffer;   // Data buffer
    std::size_t length;            // Transfer length
    std::uint8_t vc;               // Virtual channel
    void* user_context;            // Your tracking data
};

// Completion result
struct CompletionDescriptor {
    std::uint16_t tag;             // Transaction tag
    std::uint8_t status;           // 0 = success
    std::size_t bytes_transferred;
    void* user_context;            // From request
};
```

### Error Codes

```cpp
enum class DriverError {
    Success,          // No error
    NotConnected,     // Driver not connected to endpoint
    QueueFull,        // Too many outstanding requests
    Timeout,          // Operation timed out
    InvalidAddress,   // Bad remote address
    InvalidLength,    // Invalid transfer length
    InvalidBuffer,    // Null or misaligned buffer
    RemoteError,      // Remote returned error status
    LinkDown,         // Link is down
    CrcError,         // CRC validation failed
    TagExhausted,     // No transaction tags available
    Cancelled,        // Request was cancelled
};
```

### Key Constants

```cpp
namespace ualink::driver {
    constexpr std::size_t kDefaultMaxOutstandingRequests = 64;
    constexpr std::chrono::milliseconds kDefaultTimeout{1000};
    constexpr std::size_t kBeatSize = 64;       // TL flit size
    constexpr std::size_t kMaxTransferSize = 256;  // 4 beats
}
```
