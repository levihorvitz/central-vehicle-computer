# Detailed design — Communication layer

Requirements: `docs/requirements/sw_can_bus.sdoc`, `docs/requirements/sw_can_rx.sdoc`, `docs/requirements/sw_e2e.sdoc`, `docs/requirements/sw_codec.sdoc`. Architecture: [ADR 0001](../adr/0001-cyclic-executive-single-logic-thread.md), [ADR 0004](../adr/0004-e2e-protection.md), [ADR 0005](../adr/0005-no-dynamic-allocation-after-init.md), [ADR 0007](../adr/0007-e2e-profile.md), [ADR 0011](../adr/0011-generated-message-codec.md). Message layout: `icd/central_vehicle_computer.dbc` ([ICD rules](../icd/README.md)).

The communication layer moves CAN frames between the bus and the managers. It has five parts: the bus, the receive path (thread, queue and dispatcher), the interface status, the E2E protection and the message codec. Managers use it as described in the [manager base design](manager_base.md) and the [brakes and lighting design](brakes_and_lighting.md).

## Files

| File | Contents |
| --- | --- |
| `include/comm/can_frame.hpp` | `SCanFrame`, `SReceivedFrame`, `TPayload`, `TMessageId`, `kMaxStandardId`, `kMaxCanDlc` |
| `include/comm/can_bus.hpp` | `ICanBus`, `EBusMode` and the result enums of open, send and receive |
| `include/comm/socket_can_bus.hpp`, `src/comm/socket_can_bus.cpp` | `CSocketCanBus`, the bus on a Linux SocketCAN interface |
| `include/comm/can_rx_queue.hpp` | `TCanRxQueue`, the receive queue (`core::CSpscRingBuffer` of 512 frames) |
| `include/comm/can_rx_thread.hpp`, `src/comm/can_rx_thread.cpp` | `CCanRxThread`, the receive thread |
| `include/comm/can_rx_dispatcher.hpp`, `src/comm/can_rx_dispatcher.cpp` | `CCanRxDispatcher`, the task that hands frames out by identifier |
| `include/comm/interface_status.hpp`, `src/comm/interface_status.cpp` | `CInterfaceStatus` and `EInterfaceStatus` |
| `include/comm/crc8.hpp`, `src/comm/crc8.cpp` | `crc8SaeJ1850()` |
| `include/comm/e2e.hpp`, `src/comm/e2e.cpp` | `e2eCrc()`, the E2E byte positions and `EE2eResult` |
| `include/comm/e2e_sender.hpp`, `src/comm/e2e_sender.cpp` | `CE2eSender` |
| `include/comm/e2e_receiver.hpp`, `src/comm/e2e_receiver.cpp` | `CE2eReceiver` |
| `include/comm/message_codec.hpp`, `src/comm/message_codec.cpp` | The message structs, `decode()` and `encode()`. Generated from the DBC; never edited by hand |
| `tools/codec_generator/` | The codec generator (requirements: `tool_codec_generator.sdoc`) |
| `tests/fakes/fake_can_bus.hpp`, `tests/fakes/fake_can_bus.cpp` | `CFakeCanBus`, an in-memory `ICanBus` for tests only |

All production code is in the namespace `cvc::comm` and is built into the library `cvc_comm`; test helpers are in `cvc::test`.

## Data flow

```mermaid
flowchart LR
    BUS(["vcan0 / can0"]) --> SCB[CSocketCanBus]
    SCB -- "receive()" --> RXT["CCanRxThread<br/>(receive thread)"]
    RXT -- "tryPush()" --> Q[("TCanRxQueue<br/>SPSC, 512 frames")]
    Q -- "tryPop(), up to 256 per cycle" --> DSP[CCanRxDispatcher]
    DSP -- "tryTake(id)" --> MGR["Managers<br/>E2E check, decode"]
    MGR -- "encode, protect, send()" --> SCB
    RXT -. "markLost()" .-> ST[CInterfaceStatus]
    MGR -. "markLost()" .-> ST
```

Everything right of the queue runs on the logic thread, inside the cycle. Only `CCanRxThread::run()` runs on the receive thread.

## Bus

`ICanBus` is the only interface to the bus. The executables use `CSocketCanBus`; unit tests use `CFakeCanBus`. The same contract tests (`tests/support/can_bus_contract.hpp`) run against both: the fake in `comm_tests`, SocketCAN on `vcan0` in `socketcan_tests`.

| Operation | Result |
| --- | --- |
| `open(name, mode)` | `kOpened`, `kAlreadyOpen` (state unchanged), or `kFailed` (empty or too long name, no such interface, socket error). The mode is fixed until `close()` (`SW_CAN_003`) |
| `close()` | Closes the socket; does nothing if not open (`SW_CAN_005`) |
| `send(frame)` | `kAccepted`, `kNotOpen`, `kInvalidFrame`, `kNotPermitted`, `kBufferFull`, `kInterfaceLost` or `kBusOff` |
| `receive(frame, timeout)` | `kReceived`, `kTimeout`, `kNotOpen` or `kInterfaceLost` |
| `droppedFrames()` | Frames the kernel dropped because the socket's receive buffer was full (`SW_CAN_013`) |
| `isBusOff()`, `busOffCount()` | Whether the controller is bus-off now, and how many times it went bus-off since `open()` (`SW_CAN_019`, `SW_CAN_022`) |

**Send** checks, in this order: open, interface not lost, identifier at most `0x7FF` and DLC at most 8 (`SW_CAN_007`), in real-vehicle mode an OBD-II request identifier, `0x7DF` or `0x7E0` to `0x7E7` (`SW_CAN_009`), and not bus-off (`SW_CAN_020`). It then calls `::send()` with `MSG_DONTWAIT`, so it never waits (`SW_CAN_016`): `EAGAIN` or `ENOBUFS` give `kBufferFull`, any other error gives `kInterfaceLost`. `kAccepted` means the kernel took the frame, not that it was acknowledged on the bus (`SW_CAN_006`).

**Receive** waits with `::poll()` up to the timeout (`SW_CAN_008`), then reads one frame with `::recvmsg()`. It skips extended, remote and error frames (`SW_CAN_002`, `SW_CAN_011`) and keeps waiting until the deadline, so a skipped frame never ends the call early. Each delivered frame is stamped with `IClock::now()` at the time it was read (`SW_CAN_012`), the same clock the scheduler uses. With `SO_RXQ_OVFL` enabled, once the kernel has dropped frames for the socket it attaches its running drop count to received frames, and the bus keeps the latest value.

**Lost interface.** A `poll()` error, `POLLERR`, `POLLHUP` or `POLLNVAL`, or a failed read or send other than the cases above, sets an atomic flag. From then on every send and receive returns `kInterfaceLost` at once, until `close()` (`SW_CAN_017`, `SW_CAN_018`). The flag is needed because SocketCAN reports the error once: whichever thread sees it first consumes it.

**Bus-off** ([ADR 0025](../adr/0025-can-bus-off.md)). `open()` asks the kernel for the controller's error frames with `CAN_RAW_ERR_FILTER`: `CAN_ERR_BUSOFF`, `CAN_ERR_RESTARTED` and `CAN_ERR_CRTL`. `receive()` reads them like any frame and never delivers them (`SW_CAN_011`); `handleErrorFrame()` follows the controller with them:

| The kernel reports | `isBusOff()` | `busOffCount()` |
| --- | --- | --- |
| `CAN_ERR_BUSOFF` | true | +1, unless already bus-off (`SW_CAN_022`) |
| `CAN_ERR_RESTARTED` (after `restart-ms`, or `ip link set <interface> type can restart`) | false | |
| `CAN_ERR_CRTL` with `CAN_ERR_CRTL_ACTIVE` in `data[1]` (a controller that recovers by itself) | false | |
| Any other frame received | false: a bus-off controller receives nothing (`SW_CAN_021`) | |

Both are atomics, written on the receive thread and read on the logic thread: by `send()`, which returns `kBusOff` without calling the kernel, and by the health monitor through `CSystemHealthCounters::busOff()` (`SW_HLT_008`). `open()` starts with no bus-off and a count of 0.

`CSocketCanBus` does not configure the interface (bit rate, up or down, automatic restart after bus-off); the operating system does that, with `scripts/setup_can.sh` for a real adapter.

## Receive thread and queue

`CCanRxThread::start()` creates a `std::thread` that calls `bus.receive()` in a loop with a 10 ms timeout (`kReceiveTimeout`). Each received frame is pushed into `TCanRxQueue`; if the queue is full the frame is discarded and `discardedFrames()` goes up (`SW_CANRX_004`). The loop ends when:

- `stop()` is requested: the thread finishes within one receive timeout, well inside the 100 ms of `SW_CANRX_008`;
- the bus reports `kInterfaceLost`: the thread marks the interface status as lost and stops, because every later receive would return at once and the loop would spin (`SW_CANRX_010`);
- the bus reports `kNotOpen`.

`isRunning()` turns false in all three cases. A second `start()` while running fails; `start()` after the thread has ended joins the old thread first.

`TCanRxQueue` is a single-producer, single-consumer ring buffer (`core::CSpscRingBuffer`) with 512 slots, the smallest power of two above the 426 frames of `SW_CANRX_003`. The receive thread only pushes and the dispatcher only pops, so neither ever waits for the other (`SW_CANRX_006`). The queue is a member of `app::CCentralVehicleComputer`, which the program gives static storage ([main design](main.md)).

## Receive dispatcher

`CCanRxDispatcher` is a `core::ITask`. `app::CCentralVehicleComputer` registers it with the scheduler before every manager, so the frames of a cycle are handed out before any manager runs (`SW_CANRX_014`).

- **Registration.** Each manager calls `registerId(id)` from its `init()`, before the first `step()`. It fails without side effects for an identifier already registered, above `0x7FF`, after 32 identifiers, or once dispatching has started (`SW_CANRX_015`).
- **`step()`** pops up to 256 frames (`SW_CANRX_005`) and puts each one in the queue of its identifier, in order (`SW_CANRX_013`). A frame of an unregistered identifier is counted in `unregisteredFrames()` and dropped (`SW_CANRX_018`). Each identifier queue holds 4 frames; when it is full, the new frame is dropped and counted in `discardedFrames(id)` (`SW_CANRX_016`, `SW_CANRX_017`).
- **`tryTake(id, frame)`** gives the owner of the identifier its oldest waiting frame.

The lookup is a 2048-entry table indexed by identifier, so finding the queue of a frame is O(1). All tables are fixed-size members (`SW_CANRX_019`).

## Interface status

`CInterfaceStatus` holds `kAvailable` or `kLost` in a lock-free `std::atomic`, so the logic thread reads it at any time without waiting (`SW_CANRX_009`). `markLost()` is called by the receive thread (`SW_CANRX_010`) or by a manager whose send returned `kInterfaceLost` (`SW_CANRX_011`). Nothing sets it back to `kAvailable` (`SW_CANRX_012`).

## E2E protection

Every message carries a 4-bit alive counter in the low nibble of byte 6 and a CRC-8 SAE J1850 in byte 7 (ADR 0007).

- `crc8SaeJ1850()` computes the CRC: polynomial `0x1D`, initial value `0xFF`, final XOR `0xFF` (`SW_E2E_001`).
- `e2eCrc(id, payload)` runs it over the identifier, low byte first, and payload bytes 0 to 6 (`SW_E2E_002`).
- `CE2eSender::protect(payload)` writes the counter and then the CRC, and leaves every other bit as it was (`SW_E2E_003`, `SW_E2E_004`). One sender per message the computer sends.
- `CE2eReceiver::check(payload)` returns `kCorrupted`, `kRepeated`, `kLost` (with `lostMessages()`) or `kOk` (`SW_E2E_005` to `SW_E2E_009`). One receiver per message received.

The E2E classes check only the payload. The manager base checks the DLC before calling `check()` and decides what to do with each result ([manager base design](manager_base.md)).

## Message codec

The codec is generated from the DBC by `tools/codec_generator` (ADR 0011). For each message it provides a struct with `kId` (`SW_CODEC_006`), `decode(payload, message)` and `encode(message, payload)`. The alive counter and the CRC are not in the structs; the E2E layer owns them.

ADR 0011 left two decisions to this design:

**C++ types of signal values.**

| DBC signal | C++ type | Example |
| --- | --- | --- |
| 1 bit, no value table | `bool` | `SBrakeStatus::brakePedalPressed` |
| With a value table | `enum class` with `std::uint8_t` underlying type; one enumerator per name | `EEngineState`, `EVehicleState` |
| Any other | `float`, in physical units | `SEngineStatus::engineSpeedRpm` |

Physical values are `float`: `SW_CODEC_002` fixes encoding in single precision, and every raw value in the DBC (at most 16 bits) converts to a `float` without losing a step. The unit is part of the field name: `engineSpeedRpm`, `brakePressureBar`.

**How decode reports an invalid signal.** A signal that can carry a raw value the DBC does not allow is a `std::optional`. Decode leaves it empty when the raw value is above the one that corresponds to the DBC maximum, or has no name in the value table (`SW_CODEC_003`). A signal whose every raw value is valid (a `bool`, `CoolantTemp` with 256 values for −40 to 215 °C, `VehicleState` with four names for two bits) is a plain value, so a manager never checks what cannot fail. The generator decides this from the DBC; the DBC minimum must map to raw 0.

**Encode** checks every value against the DBC range, and that every `std::optional` has a value. On the first invalid value it returns `kInvalidValue` and leaves the payload unchanged (`SW_CODEC_004`). Otherwise it writes every signal, sets unused bits to 0 and keeps the E2E bits (`SW_CODEC_005`), so `protect()` is called after `encode()`.

## Sending a message

There is no transmit queue and no transmit thread. The manager that owns a message sends it from the logic thread, in this order:

1. Fill the message struct and call `encode()`.
2. Call `protect()` on its `CE2eSender`.
3. Call `ICanBus::send()`. On `kInterfaceLost`, call `CInterfaceStatus::markLost()`. Count any failure, `kBusOff` included; there is no retry, because the next cycle sends again.

`CLightingManager::sendCommand()` is the first example. In real-vehicle mode the bus rejects every identifier the units use, so these sends return `kNotPermitted` and are counted: on the car the computer only listens, apart from OBD-II requests (`SYS_SAFE_001`).

## Memory and threads

| Object | Called from |
| --- | --- |
| `ICanBus::receive()` | Receive thread only |
| `ICanBus::send()` | Logic thread only |
| `ICanBus::open()`, `close()` | `app::CCentralVehicleComputer`, before the receive thread starts and after it stops (`SW_CAN_015`) |
| `CCanRxThread::start()`, `stop()` | `app::CCentralVehicleComputer` |
| `CCanRxThread::discardedFrames()`, `ICanBus::droppedFrames()`, `ICanBus::isBusOff()`, `ICanBus::busOffCount()`, `CInterfaceStatus` | Any thread (atomics) |
| `CCanRxDispatcher`, `CE2eSender`, `CE2eReceiver`, codec | Logic thread only; plain members, no locks |

Nothing in this layer allocates after initialisation (ADR 0005): `CSocketCanBus` uses fixed buffers on the stack (`SW_CAN_014`); the queues and dispatcher tables are `std::array` members (`SW_CANRX_007`, `SW_CANRX_019`); E2E and the codec work on the caller's payload (`SW_E2E_010`, `SW_CODEC_007`). Only `CCanRxThread::start()` allocates, when it creates the thread at start-up. Tests check this with `tests/support/allocation_counter.hpp`.

## Requirement coverage

### Bus (`sw_can_bus.sdoc`)

| Requirement | Where |
| --- | --- |
| `SW_CAN_001` Classic CAN frames | `SCanFrame`, `send()`, `receive()` |
| `SW_CAN_002` Standard identifiers only | `send()`, `receive()` skips `CAN_EFF_FLAG` |
| `SW_CAN_003` Open by interface name and mode | `open()`, `EBusMode`, `EOpenResult` |
| `SW_CAN_004` Operations on a bus that is not open | `kNotOpen` in `send()`, `receive()` |
| `SW_CAN_005` Close | `close()`, destructor |
| `SW_CAN_006` Send | `send()` |
| `SW_CAN_007` Reject invalid frames on send | `send()`, `kInvalidFrame` |
| `SW_CAN_008` Receive with timeout | `receive()`, `::poll()` |
| `SW_CAN_009` Transmit restriction in real-vehicle mode | `send()`, `isObdRequestId()`, `kNotPermitted` |
| `SW_CAN_010` Receive order | `receive()`, one raw socket read in order |
| `SW_CAN_011` Filter non-data frames | `receive()` skips `CAN_RTR_FLAG`, `CAN_ERR_FLAG` |
| `SW_CAN_012` Receive timestamp | `receive()`, `SReceivedFrame::timestamp` |
| `SW_CAN_013` Dropped frame count | `SO_RXQ_OVFL`, `droppedFrames()` |
| `SW_CAN_014` No dynamic allocation | `CSocketCanBus` |
| `SW_CAN_015` Concurrent send and receive | atomics in `CSocketCanBus` |
| `SW_CAN_016` Send does not block | `MSG_DONTWAIT`, `kBufferFull` |
| `SW_CAN_017` Interface lost while open | `latchInterfaceLost()` |
| `SW_CAN_018` Interface lost is latched | `interfaceLost_` |
| `SW_CAN_019` Bus-off reported | `CAN_RAW_ERR_FILTER` in `open()`, `handleErrorFrame()`, `isBusOff()` |
| `SW_CAN_020` No send while bus-off | `send()`, `kBusOff` |
| `SW_CAN_021` Recovery from bus-off | `handleErrorFrame()`, `leaveBusOff()` in `receive()` |
| `SW_CAN_022` Bus-off count | `busOffs_`, `busOffCount()` |

### Receive path (`sw_can_rx.sdoc`)

| Requirement | Where |
| --- | --- |
| `SW_CANRX_001` Receive thread | `CCanRxThread::run()` |
| `SW_CANRX_002` Order and content | `CSpscRingBuffer` |
| `SW_CANRX_003` Queue capacity | `kRxQueueCapacity` (512) |
| `SW_CANRX_004` Full queue | `CSpscRingBuffer::tryPush()`, `CCanRxThread::discardedFrames()` |
| `SW_CANRX_005` Frames per cycle | `CCanRxDispatcher::step()`, `kMaxFramesPerCycle` |
| `SW_CANRX_006` No waiting between threads | `CSpscRingBuffer` |
| `SW_CANRX_007` No allocation while running | `CCanRxThread::run()`, `CSpscRingBuffer` |
| `SW_CANRX_008` Start and stop | `CCanRxThread::start()`, `stop()`, `kReceiveTimeout` |
| `SW_CANRX_009` Interface status | `CInterfaceStatus::get()` |
| `SW_CANRX_010` Interface lost while receiving | `CCanRxThread::run()` |
| `SW_CANRX_011` Interface lost while sending | the sending manager, e.g. `CLightingManager::sendCommand()` |
| `SW_CANRX_012` Lost status is kept | `CInterfaceStatus::markLost()` |
| `SW_CANRX_013` Dispatch by identifier | `CCanRxDispatcher::step()`, `tryTake()` |
| `SW_CANRX_014` Dispatch before managers | task order in `app::CCentralVehicleComputer` |
| `SW_CANRX_015` Identifier registration | `CCanRxDispatcher::registerId()` |
| `SW_CANRX_016` Identifier queue capacity | `kIdentifierQueueCapacity` (4) |
| `SW_CANRX_017` Full identifier queue | `CCanRxDispatcher::dispatch()`, `discardedFrames()` |
| `SW_CANRX_018` Unregistered identifier | `CCanRxDispatcher::dispatch()`, `unregisteredFrames()` |
| `SW_CANRX_019` No allocation while dispatching | `CCanRxDispatcher` |

### E2E (`sw_e2e.sdoc`)

| Requirement | Where |
| --- | --- |
| `SW_E2E_001` CRC algorithm | `crc8SaeJ1850()` |
| `SW_E2E_002` CRC coverage | `e2eCrc()` |
| `SW_E2E_003` Alive counter | `CE2eSender::protect()` |
| `SW_E2E_004` Protected bytes | `CE2eSender::protect()` |
| `SW_E2E_005` Corrupted message | `CE2eReceiver::check()` |
| `SW_E2E_006` Repeated message | `CE2eReceiver::check()` |
| `SW_E2E_007` Lost messages | `CE2eReceiver::check()`, `lostMessages()` |
| `SW_E2E_008` First message | `CE2eReceiver::check()` |
| `SW_E2E_009` State after rejection | `CE2eReceiver::check()` |
| `SW_E2E_010` No dynamic allocation | `crc8SaeJ1850()`, `CE2eSender`, `CE2eReceiver` |

### Codec (`sw_codec.sdoc`)

| Requirement | Where |
| --- | --- |
| `SW_CODEC_001` Message layout | generated `decode()`, `encode()` |
| `SW_CODEC_002` Physical values | `toPhysical()`, `toRaw()` (`std::lrint`) |
| `SW_CODEC_003` Invalid received values | `std::optional` fields, `decode()` |
| `SW_CODEC_004` Invalid values to send | `encode()`, `EEncodeResult::kInvalidValue` |
| `SW_CODEC_005` Unused bits and E2E fields | `encode()`, `kE2eBits` |
| `SW_CODEC_006` Message identifiers | `kId` in every message struct |
| `SW_CODEC_007` No memory allocation | generated code |
