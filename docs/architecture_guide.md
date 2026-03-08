# UALink 200 Architecture Guide

## Overview

This project is a flit-accurate functional behavioral model of a UALink 200 interconnect chip, implemented in C++23. UALink is a high-bandwidth, low-latency interconnect designed for scale-up AI accelerator communication. The model goes beyond a pure protocol implementation — it is a complete chip-level simulation including a three-layer protocol stack, sparse memory modeling, bidirectional wire simulation with fault injection, pacing control, and a deterministic test harness for protocol validation and driver development.

### Protocol Stack

- **UPLI (Protocol Level Interface)** — The application-facing layer that provides high-level read, write, and atomic memory operations. UPLI translates application requests into TL-layer transactions and delivers responses back. Supports per-VC and pool credit management.
- **TL (Transaction Layer)** — Manages credit-based flow control, tag-based transaction tracking, and packs messages into 64-byte flits. The TL layer ensures the sender never overwhelms the receiver by consuming and returning credits.
- **DL (Data Link Layer)** — Serializes TL flits into 640-byte DL flits for wire transmission. Handles CRC-32 integrity checking, sequence numbering, ACK/NAK protocol, a 512-entry replay buffer for reliability, and pacing control.

### Hardware Simulation

- **Memory Model** — Sparse, byte-addressable host memory simulation with 64-byte block organization (UALink beat size) for target-side storage.
- **Wire Simulator** — Bidirectional packet transport with configurable packet drop probability, CRC corruption injection, latency simulation, and deterministic error injection for testing.
- **Error Injection** — Pluggable error policies (random, periodic, burst) supporting CRC corruption, packet drops, sequence duplication, and sequence skips.
- **Pacing Control** — TX rate limiting and RX backpressure tracking with configurable policies (flit-based, byte-based, buffer occupancy).

### Simulation Harness

The `UaLinkEndpoint` class integrates all subsystems into a single chip model. The `SimulatedSystem` test harness connects an initiator driver, target driver, wire simulator, and memory model for deterministic end-to-end simulation with `run_until_idle()` and `run_until(condition)` control.

The diagrams below illustrate the architecture from end-to-end topology down to individual data structures and protocol sequences.

---

## End-to-End Topology

Two endpoints communicate over a bidirectional wire simulator that can inject drops, corruption, and latency. The initiator (Endpoint A) issues requests that traverse down through its UPLI → TL → DL stack, cross the wire, and arrive at the target (Endpoint B) which processes them against a memory model and returns responses along the reverse path.

```mermaid
graph LR
    subgraph "Endpoint A - Initiator"
        A_APP[Application]
        A_UPLI[UPLI]
        A_TL[TL Controller]
        A_DL_TX[DL TX]
        A_DL_RX[DL RX]
    end

    subgraph "Wire Simulator"
        WIRE_AB[A to B Channel<br/>drop/corrupt/latency]
        WIRE_BA[B to A Channel<br/>drop/corrupt/latency]
    end

    subgraph "Endpoint B - Target"
        B_DL_RX[DL RX]
        B_DL_TX[DL TX]
        B_TL[TL Controller]
        B_UPLI[UPLI]
        B_MEM[MemoryModel]
    end

    A_APP --> A_UPLI
    A_UPLI --> A_TL
    A_TL --> A_DL_TX
    A_DL_TX --> WIRE_AB
    WIRE_AB --> B_DL_RX
    B_DL_RX --> B_TL
    B_TL --> B_UPLI
    B_UPLI --> B_MEM

    B_MEM --> B_UPLI
    B_UPLI --> B_TL
    B_TL --> B_DL_TX
    B_DL_TX --> WIRE_BA
    WIRE_BA --> A_DL_RX
    A_DL_RX --> A_TL
    A_TL --> A_UPLI
    A_UPLI --> A_APP
```

---

## Layer Structure

The full component breakdown within each layer. The UPLI layer defines request/response field types and a credit interface. The TL layer contains the controller, credit manager, flit builder, half-flit sequencer, and message handler. The TL-DL bridge serializes 64B TL flits into 640B DL flit payloads. The DL layer handles TX/RX control, replay buffering, command framing, pacing, error injection, and CRC computation.

```mermaid
graph TB
    subgraph "Application Layer"
        APP[Application / Driver]
    end

    subgraph "UPLI Layer"
        UPLI_REQ[UpliRdReqFields<br/>UpliWrReqFields]
        UPLI_RSP[UpliRdRspFields<br/>UpliWrRspFields]
        UPLI_CRED[UpliCredit]
        UPLI_IF[UpliTlInterface]
    end

    subgraph "TL Layer"
        TL_CTRL[TlController]
        TL_CRED_MGR[TlCreditManager]
        TL_CRED_PROTO[TlCreditProtocol]
        TL_FLIT_BUILD[TlFlitBuilder]
        TL_HALF[HalfFlitSequencer]
        TL_MSG[TlMessageHandler]
    end

    subgraph "TL-DL Bridge"
        SERIALIZER[TlDlSerializer]
    end

    subgraph "DL Layer"
        DL_TX[DlTxController]
        DL_RX[DlRxController]
        DL_REPLAY[DlReplayBuffer]
        DL_CMD[DlCommandFactory]
        DL_PACING[DlPacingController]
        DL_ERR[DlErrorInjector]
        DL_CRC[CRC32]
    end

    subgraph "Wire"
        WIRE[Physical Link<br/>640B DL Flits]
    end

    APP --> UPLI_REQ
    APP --> UPLI_RSP
    UPLI_REQ --> UPLI_IF
    UPLI_RSP --> UPLI_IF
    UPLI_CRED --> UPLI_IF

    UPLI_IF --> TL_CTRL
    TL_CTRL --> TL_CRED_PROTO
    TL_CRED_PROTO --> TL_CRED_MGR
    TL_CTRL --> TL_FLIT_BUILD
    TL_FLIT_BUILD --> TL_HALF
    TL_CTRL --> TL_MSG

    TL_CTRL --> SERIALIZER

    SERIALIZER --> DL_TX
    DL_TX --> DL_REPLAY
    DL_TX --> DL_CMD
    DL_TX --> DL_PACING
    DL_TX --> DL_CRC

    DL_RX --> DL_CRC
    DL_RX --> DL_CMD
    DL_RX --> SERIALIZER

    DL_TX --> WIRE
    WIRE --> DL_RX
```

---

## Flit Structure

Data is packaged in a hierarchy of flit structures. A DL flit is 640 bytes total: a 3-byte header, 5-byte segment headers, a 628-byte payload, and a 4-byte CRC-32. The payload carries 9-10 TL flits, each 64 bytes. Each TL flit is split into a lower half-flit (32 bytes, control) and an upper half-flit (32 bytes, data or NOP).

```mermaid
graph TB
    subgraph "DL Flit - 640 bytes"
        HDR[Flit Header<br/>3 bytes]
        SEG_HDR[Segment Headers<br/>5 bytes]
        PAYLOAD[Payload<br/>628 bytes]
        CRC[CRC-32<br/>4 bytes]
    end

    subgraph "Payload contains 9-10 TL Flits"
        TL1[TL Flit 1<br/>64 bytes]
        TL2[TL Flit 2<br/>64 bytes]
        TL3[...]
        TL9[TL Flit 9<br/>64 bytes]
    end

    subgraph "TL Flit - 64 bytes"
        LOWER[Lower Half-Flit<br/>32 bytes<br/>Control]
        UPPER[Upper Half-Flit<br/>32 bytes<br/>Data or NOP]
    end

    HDR --> SEG_HDR
    SEG_HDR --> PAYLOAD
    PAYLOAD --> CRC

    PAYLOAD -.-> TL1
    PAYLOAD -.-> TL2
    PAYLOAD -.-> TL3
    PAYLOAD -.-> TL9

    TL1 -.-> LOWER
    TL1 -.-> UPPER
```

---

## Request Flow

The TX path for a read request. The application calls into UPLI, which converts the request into TL fields. The TL controller checks available credits, allocates a transaction tag, and builds a TL flit. The serializer packs TL flits into a 640B DL payload. The DL TX controller assigns a sequence number, stores a copy in the replay buffer for reliability, computes the CRC, and transmits the flit over the wire.

```mermaid
sequenceDiagram
    participant App as Application
    participant UPLI as UpliTlInterface
    participant TL as TlController
    participant SER as TlDlSerializer
    participant TX as DlTxController
    participant Wire as Physical Link

    App->>UPLI: send_read_request(addr, len)
    UPLI->>UPLI: Convert to TlRequestFields
    UPLI->>TL: issue_read_request()
    TL->>TL: Check credits (TlCreditProtocol)
    TL->>TL: Allocate tag
    TL->>TL: Build TL flit (TlFlitBuilder)
    TL->>SER: serialize TL flits
    SER->>SER: Pack into 640B DL payload
    SER->>TX: DL flit ready
    TX->>TX: Assign sequence number
    TX->>TX: Add to replay buffer
    TX->>TX: Compute CRC
    TX->>Wire: Transmit DL flit
```

---

## Response Flow

The RX path for a read response. The DL RX controller receives a flit from the wire, validates the CRC, checks the sequence number for ordering, and generates an ACK if needed. The serializer extracts and deserializes TL flits. The TL controller matches the response to the original request tag, returns consumed credits, and delivers the response back up through UPLI to the application.

```mermaid
sequenceDiagram
    participant Wire as Physical Link
    participant RX as DlRxController
    participant SER as TlDlSerializer
    participant TL as TlController
    participant UPLI as UpliTlInterface
    participant App as Application

    Wire->>RX: Receive DL flit
    RX->>RX: Validate CRC
    RX->>RX: Check sequence number
    RX->>RX: Generate ACK (if needed)
    RX->>SER: Extract payload
    SER->>SER: Deserialize TL flits
    SER->>TL: TL flits extracted
    TL->>TL: Match response to tag
    TL->>TL: Return credits
    TL->>TL: Mark transaction complete
    TL->>UPLI: Response callback
    UPLI->>UPLI: Convert to UPLI response
    UPLI->>App: read_response(data)
```

---

## Credit-Based Flow Control

The TL layer uses a credit-based protocol to prevent buffer overflow at the receiver. During initialization, the target releases an initial pool of credits (separately for request command, request data, response command, and response data channels). During normal operation, the initiator consumes a credit before sending each message. After processing, credits are returned via flow-control fields piggybacked on flits traveling in the reverse direction.

```mermaid
sequenceDiagram
    participant Init as Initiator TL
    participant Tgt as Target TL

    Note over Init,Tgt: Initial Credit Release
    Tgt->>Init: FC field (req_cmd=32, req_data=64)
    Tgt->>Init: FC field (rsp_cmd=32, rsp_data=64)
    Tgt->>Init: Initial Credit Release Complete msg

    Note over Init,Tgt: Normal Operation
    Init->>Init: Consume req_cmd credit
    Init->>Tgt: Read Request
    Tgt->>Tgt: Process request
    Tgt->>Tgt: Consume rsp_data credit
    Tgt->>Init: Read Response + Data
    Init->>Init: Mark req_cmd for return
    Init->>Tgt: FC field (req_cmd=1)
    Tgt->>Tgt: Mark rsp_data for return
    Tgt->>Init: FC field (rsp_data=1)
```

---

## DL Reliability State Machine

The DL layer guarantees reliable delivery through sequence numbering and a replay buffer. In Normal mode, transmitted payload flits are stored in the replay buffer and retired upon receiving ACKs. When the receiver detects a gap or CRC error, it sends a Replay Request. The DL TX controller enters Replay mode, retransmitting buffered flits starting from the requested sequence number, then returns to Normal mode once the buffer is exhausted.

```mermaid
stateDiagram-v2
    [*] --> Normal

    Normal --> Normal: TX payload flit<br/>add to replay buffer
    Normal --> Normal: RX ACK<br/>retire from buffer
    Normal --> Replay: RX Replay Request

    Replay --> Replay: TX from replay buffer
    Replay --> Normal: All replayed<br/>Tx_replay = 0

    state Normal {
        [*] --> Sending
        Sending --> Sending: seq++ add to buffer
        Sending --> CommandOpp: explicit_count lte 0
        CommandOpp --> Sending: Send ACK cmd flit
    }

    state Replay {
        [*] --> FirstReplay
        FirstReplay --> Replaying: Set Tx_first_replay
        Replaying --> Replaying: Send buffered flits
        Replaying --> [*]: Buffer exhausted
    }
```
