# ⚡ server_rpi

![Platform](https://shields.io)
![Language](https://shields.io)
![Architecture](https://shields.io)
![Protocols](https://shields.io)

A deterministic, ultra-low-latency asynchronous gateway server for **Raspberry Pi 4**, engineered to bridge industrial **RS-485 / Modbus RTU** field devices with host PCs over **Ethernet**. Designed from the ground up with **zero-copy** and **zero-allocation** hot paths, lock-free memory pools, and runtime binary packet schemas.

---

## 🚀 Key Architectural Highlights

* **Zero-Copy & Zero-Allocation Data Path:**
  * **`ZCPool<T, CAPACITY>` & `ZCPtr<T>`:** Lock-free, pre-allocated intrusive memory pools using atomic reference counting (`compare_exchange_strong`) to eliminate runtime heap allocations (`new`/`malloc`) and buffer copies.
  * **`AQueue<T, CAPACITY>` & `EventQueue`:** Fixed-capacity ring buffers with move semantics and zero-allocation type-erased event dispatch (`EventSender`).
  * **`ASpinLock` & `SpinLock`:** Adaptive user-space spinlocks with architecture-specific `CPU_RELAX()` (`yield` on ARM/ARM64, `_mm_pause` on x86) to prevent priority inversion under heavy I/O load.
* **Custom High-Performance Networking (`fast_tcp`):**
  * Reactor / worker-per-core architecture (`fast_tcp::Server` & `fast_tcp::Client`) powered by Linux `epoll` and `eventfd` wakeups.
  * **O(1) Session Routing:** 64-bit packed `SessionUniqueId` (`gen` | `worker_id` | `slot_id`) for instant, ABA-safe session lookup across `ThreadPool` workers.
  * **`ServerAgregator`:** Multi-server event aggregation bridging multiple TCP endpoints into a unified RS-485 command pipeline.
* **Deterministic Industrial Fieldbus (`fast_serial`):**
  * **`fast_serial::Serial`:** Non-blocking Linux `termios` UART engine with direct I/O hooks and byte-accurate transmission timing (`WaitTxComplete`).
  * **`fast_serial::RS485`:** Hardware `DE/RE` transceiver direction control via Linux GPIO character device (`/dev/gpiochip0`), dual-priority TX queues (`Priority::HIGH` / `Priority::LOW`), and Modbus silent-interval frame detection.
  * **`fast_serial::Modbus`:** Zero-allocation Modbus RTU frame builder and lookup-table CRC-16 validator (`FC` `0x01`–`0x17` + exception handling).
* **Runtime Binary Packet Schemas (`AutoStruct`):**
  * Dynamically constructs packed binary layouts from JSON definitions at runtime—update RS-485 register maps and packet structures without modifying or recompiling C++ code.
  * Compile-time FNV-1a key hashing (`constexpr HashKey`) for O(1)-overhead `Get<T>()` / `Set<T>()` field access directly over raw byte buffers.
* **Quill-Inspired Lock-Free Async Logger (`Log`):**
  * Per-thread lock-free `SPSCQueue` ring buffers (1 MB per thread, 64-byte cache-line aligned to eliminate false sharing).
  * Binary argument serialization on the hot path with deferred formatting in a background `BackendWorker` thread.
  * Chronological cross-thread log ordering via calibrated hardware timestamp counters (`TSC` / `steady_clock`) and automatic file rotation (`log.txt` → `log.1.txt` ... `log.9.txt`).

---

## 🏗 System Architecture

```text
+-------------------+      Ethernet       +---------------------------------------------+      RS-485       +-------------------+

|                   |  <===============>  |                 server_rpi                  |  <==============> |                   |
|     Host PCs      |    (fast_tcp /      |  [ServerAgregator] ---> [ZCPool / ZCPtr]    |  (fast_serial /   |   Field Devices   |
|  (Multi-Client)   |   epoll + ThreadPool) |  [AutoStruct]      ---> [Priority AQueue]   |   GPIO DE + CRC16)|  (Modbus / Raw)   |
+-------------------+                     |  [Log: Per-Thread Lock-Free SPSC -> Disk]   |                   +-------------------+
                                          +---------------------------------------------+
```

---

## 🧩 Core Modules Overview

| Module / Class | Responsibility |
| :--- | :--- |
| **`ServerAgregator`** | Aggregates events from multiple `fast_tcp::Server` instances and dispatches commands to RS-485 via `ZCPool`. |
| **`fast_tcp::Server` / `Client`** | `epoll`-based async TCP stack with `ThreadPool` worker packs and $O(1)$ `SessionUniqueId` lookup. |
| **`fast_serial::RS485`** | Priority-queued (`HIGH`/`LOW`) RS-485 bus controller with Linux `/dev/gpiochip0` `DE` pin switching. |
| **`fast_serial::Modbus`** | Modbus RTU function code definitions and fast table-driven `CRC-16` generation/verification. |
| **`AutoStruct`** | JSON-driven runtime binary packet parser/serializer with compile-time FNV-1a field hashing. |
| **`ZCPool` / `ZCPtr`** | Pre-allocated, lock-free memory pool with atomic intrusive reference counting. |
| **`Log` / `SPSCQueue`** | Lock-free per-thread binary logger with TSC timestamp sorting and rotating file output. |
| **`SigHandler`** | Atomic Linux signal handler (`SIGINT`, `SIGTERM`, `SIGPIPE` suppression) for graceful shutdown. |

---

## ⚙️ Runtime Packet Definition (`AutoStruct`)

Define binary RS-485 packet layouts in JSON without hardcoding C++ `struct` types. Supported field types: `uint8`, `int8` (`char`), `uint16`, `int16`, `uint32`, `int32`, `float`, `double`.

### JSON Schema Example
```json
[
  { "name": "device_id", "type": "uint8" },
  { "name": "temp",      "type": "float" },
  { "name": "timestamp", "type": "uint32" }
]
```

### Usage in C++
```cpp
AutoStruct packet;

// 1. Build layout from JSON schema
for (const auto& item : schema_json) {
    AutoStruct::FieldType type;
    if (AutoStruct::ParseType(item["type"].get<std::string>(), type)) {
        packet.AddField(item["name"].get<std::string>(), type);
    }
}

// 2. Load raw RX frame from RS-485 / TCP
packet.WriteRaw(rx_bytes, packet.Size());

// 3. Read fields using compile-time FNV-1a hashed keys
uint8_t id = 0;
float temp = 0.0f;
packet.Get("device_id", id);
packet.Get("temp", temp);

// 4. Modify field and access raw buffer for TX
packet.Set("temp", 36.6f);
const uint8_t* tx_buf = packet.Data();
```

---

## 📦 Build & Run (Raspberry Pi OS / Debian ARM64)

### Prerequisites
Ensure you have a C++20-compatible compiler (`g++` / `clang++`), `CMake`, and Linux GPIO/serial headers installed:
```bash
sudo apt update
sudo apt install -y build-essential cmake libgpiod-dev
```

### Build
```bash
git clone https://github.com
cd server_rpi

mkdir build && cd build
cmake -DCMAKE_BUILD_TYPE=Release ..
make -j\$(nproc)
```

### Run
Ensure the user has permissions to access `/dev/ttyAMA*` (or `/dev/ttyUSB*`) and `/dev/gpiochip0` (typically `dialout` and `gpio` groups):
```bash
sudo usermod -aG dialout,gpio \$USER
./server_rpi
```

---

## ⚠️ Disclaimer

This software is provided "as is". Always verify RS-485 bus termination, biasing, and electrical isolation when interfacing Raspberry Pi GPIO/UART pins with industrial hardware.
