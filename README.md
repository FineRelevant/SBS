# School Bell System (SBS)

Bare-metal C firmware for ESP32-C6 automated school bell controller (ESP-IDF).

## Architecture & Features

- **Pure C & Direct Register Access**: Direct MMIO manipulation (`IO_MUX`, `GPIO_OUT_W1TS/W1TC`) without heavy C++ abstractions or dynamic heap allocations.
- **NVS Binary Storage**: Configuration and schedule are stored directly as a static struct blob in NVS (`storage.c`).
- **Day-of-Week Bitmask**: Each schedule entry uses a 7-bit mask (`Mon–Sun`), closing the unimplemented day-selection limitation.
- **Isolated Network Module (`ENABLE_SOCKET_MODULE`)**: Standalone WPA2-PSK Soft-AP (`SBS-Config`, `192.168.4.1`) with a raw LwIP TCP socket on port 80 for live schedule updates and browser-based RTC time sync. Can be completely compiled out via a single preprocessor flag for air-gapped operation.

## Hardware Mapping

| Function | GPIO | Register / Notes |
| --- | --- | --- |
| Bell output | GPIO 20 | Direct MMIO (`0x60091008` / `0x6009100C`), active-high |

## Build & Flash

```bash
idf.py set-target esp32c6
idf.py build
idf.py -p /dev/ttyUSB0 flash monitor
```
