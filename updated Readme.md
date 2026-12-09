# Bare-Metal Bluetooth Speaker — STM32F407, no HAL

A complete Bluetooth speaker built from the register level up on the STM32F407G Discovery board:
no HAL, no LL drivers, no RTOS. Audio streams from a phone to an ESP32 (Bluetooth Classic A2DP sink),
over I2S into the STM32, through a zero-copy DMA audio pipeline, and out to the on-board CS43L22 DAC.

Built ~4 months into learning embedded systems, starting from almost no C experience.


## Highlights

- **Zero-copy audio engine:** 8 fixed audio blocks passed between three lock-free SPSC queues. Samples are never copied, only block pointers move.
- **Double-buffered DMA on both I2S buses:** I2S2 receives from the ESP32, I2S3 transmits to the DAC, with no CPU involvement per sample.
- **One clock master:** the STM32 generates every I2S clock from PLLI2S, so the receive and transmit sides can never drift apart. The ESP32 runs as an I2S slave.
- **Graceful overrun/underrun handling:** the DMA never stalls; the engine plays silence or discards stale audio instead.
- **Register-level drivers** for GPIO, RCC, I2C (interrupt-driven state machine), SPI/I2S, DMA, NVIC/SCB and SysTick.
- **Bare-metal debugging suite:** decoded fault handlers, ITM printf with no heap, and a lightweight assert.

## System Overview

    Phone ──A2DP──▶ ESP32 (A2DP sink, I2S slave)
                         │ I2S
                         ▼
             STM32F407  I2S2 RX ──DMA──▶ raw queue
                                            │  main loop
                                            ▼
                    I2S3 TX ◀──DMA── processed queue
                    (master, MCLK 12.288 MHz)
                         │
                         ▼
                   CS43L22 DAC ──▶ 5 V amplifier ──▶ speaker

ESP32 firmware: I simply used an example project which sense i2s data with the esp32. ()

## The Audio Engine

The core of the project is a block-based pipeline built around three single-producer/single-consumer queues.

**Blocks.** 8 blocks of 2048 `int16_t` samples (1024 stereo frames, about 21 ms at 48 kHz).

**Block lifecycle**

    empty ──(RX DMA fills)──▶ raw ──(main loop processes)──▶ processed ──(TX DMA plays)──▶ empty

- **RX DMA complete interrupt:** pushes the filled block to the raw queue and programs the idle DMA buffer with a new empty block.
- **Main loop:** moves blocks from raw to processed. This is where DSP will plug in.
- **TX DMA complete interrupt:** returns the played block to the empty queue and programs the idle DMA buffer with the next processed block.

**Underrun** (no processed block ready): TX plays a shared silence block, so the DAC always has valid data.

**Overrun** (no empty block available): RX writes into a dump block, and the main loop reclaims the oldest raw
block to keep latency low. This is the only path that needs a critical section, because the empty queue
temporarily gains a second producer.

**Concurrency and memory**

- Queue indices are published only after the slot is written, separated by `DMB` barriers.
- Engine state and queues live in CCM RAM for fast CPU access. Audio blocks live in main SRAM, because DMA cannot reach CCM on the F407.
- Clock drift between the phone and the STM32 is absorbed by the overrun/underrun handling.

## Clocking

- **Audio master clock:** 12.288 MHz from PLLI2S (RM0090 §28.4.4, Table 128), 48 kHz, 16-bit stereo.
- The STM32 is master for both I2S buses, so input and output share one clock domain.
- **System clock:** [16 MHz HSI / update if changed]

## Drivers

### I2C (interrupt-driven)
A state machine in the event interrupt handles START, address, transmit and receive phases, including the
STM32F4's strict ACK/POS/STOP timing for 1-, 2- and N-byte reads. Data is passed through SPSC queues.

### I2S + DMA
I2S is configured on the SPI peripherals. DMA runs in double-buffer mode, and the transfer-complete callbacks
hand buffers to the audio engine.

### CS43L22 DAC
Full datasheet bring-up: reset pin (PD4), the required initialization sequence, then clocking and interface
configuration over I2C. MCLK is running before the DAC is powered up.

| Register | Address | Value | Setting |
|---|---|---|---|
| Power Control 2 | `0x04` | `0xAF` | Headphone A/B on, speaker off |
| Clocking Control | `0x05` | `0xA0` | Auto-detect, 4–50 kHz |
| Interface Control 1 | `0x06` | `0x07` | Slave, I2S standard, 16-bit |
| Power Control 1 | `0x02` | `0x9E` | Power up |

## Hardware & Pinout

- **MCU:** STM32F407G Discovery
- **Bluetooth:** ESP32 [model] as A2DP sink
- **DAC:** Cirrus Logic CS43L22 (on board)
- **Amp:** 5 V audio amplifier on a separate supply

| Bus | Signal | Pin |
|---|---|---|
| I2C1 (DAC control) | SCL / SDA | PB6 / PB9 (AF4) |
| I2S3 (to DAC) | WS / MCK / SCK / SD | PA4 / PC7 / PC10 / PC12 (AF6) |
| I2S2 (from ESP32) | WS / SCK / SD | [pins] |


## Debugging Suite

Bare-metal debugging without a heap, without a UART, and without bloating the binary.
When something crashes, the firmware reports what failed, why, and where.

### Decoded Fault Handlers

Usage, bus and memory management faults are explicitly enabled and routed to dedicated handlers
instead of a generic HardFault. On a fault, the handler:

1. **Identifies the fault type**, e.g. `[USAGE FAULT DETECTED]`, and prints the stacked registers.
2. **Decodes the cause** from the Configurable Fault Status Register (`CFSR`) into a readable reason.
3. **Reports the faulting address** from `BFAR` or `MMFAR` when the hardware marks it valid.
4. **Halts safely**: clears the status bits and parks in a `nop` loop so nothing else runs.

| Fault | Causes decoded |
|---|---|
| **Usage** | Divide by zero, unaligned access, no coprocessor, invalid PC load (`EXC_RETURN`), invalid state (EPSR), undefined instruction |
| **Bus** | Instruction bus error, precise data error (with address), imprecise data error, stacking, unstacking, FP lazy-state preservation |
| **MemManage** | Instruction access violation, data access violation (with address), stacking, unstacking, FP lazy-state preservation |

**HardFault as a last resort.** Because the configurable faults have their own handlers, reaching
HardFault is itself diagnostic. The handler reads `HFSR` to report why:

- **`FORCED`:** a configurable fault couldn't be handled by its own handler. For example, it occurred inside a fault handler, while faults were masked, or in code running at the same or higher priority than the fault handler.
- **`VECTTBL`:** a bus fault while reading the vector table, usually a corrupted vector table pointer or a bad memory map.
- **`DEBUGEVT`:** a debug event, such as a breakpoint instruction, with no debugger attached.

### ITM printf

Standard `printf` pulls in a large chunk of the C library and relies on dynamic memory. This project replaces it:

- **Formatting:** a lightweight printf adapted from Marco Paland's library that formats entirely on the stack, with no heap allocation at all.
- **Transport:** output goes over the Cortex-M Instrumentation Trace Macrocell (ITM) through the SWO pin, straight to the debugger. No UART, no extra pins, and much faster than a serial port.

### `BARE_ASSERT()`

A drop-in assert that halts and prints the file and line over ITM:

    BARE_ASSERT(self->rx_queue != NULL);

Removing the standard library assert reduced the binary size by about 3×.

<details>
<summary>Viewing ITM output in VS Code (Cortex-Debug + OpenOCD)</summary>

Set `cpuFrequency` to match the system clock, and adjust the OpenOCD paths for your machine.

    {
        "executable": "./build/Debug/BLE_speaker_bare_metal.elf",
        "name": "Debug with ST-Link",
        "request": "launch",
        "type": "cortex-debug",
        "servertype": "openocd",
        "configFiles": ["interface/stlink.cfg", "target/stm32f4x.cfg"],
        "swoConfig": {
            "enabled": true,
            "cpuFrequency": 16000000,
            "swoFrequency": 2000000,
            "source": "probe",
            "decoders": [{ "type": "console", "label": "ITM", "port": 0 }]
        }
    }

</details>

## Build & Flash

    cmake --preset Debug
    cmake --build --preset Debug

Flash and debug with OpenOCD and an ST-Link (VS Code + Cortex-Debug). For ITM output, set `cpuFrequency`
to match the system clock in `launch.json`. Adjust the OpenOCD paths for your machine.

## Status

Complete and working. My current project is **Lobo**, a fixed-wing flight controller on the STM32H7. [link]