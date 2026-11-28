# 0a5c-linux

Independent open-source `libfprint-2` driver for the **Broadcom BCM5880** swipe fingerprint sensor (`USB ID 0a5c:5801`, USH / ControlVault 1).

> [!NOTE]
> Broadcom ControlVault 1 (`0a5c:5801`) firmware specifications are proprietary and vary across Dell Latitude/Precision BIOS and USH firmware revisions. The ControlVault wire framing, USB endpoint layout, and biometric state machine are implemented from documented USB descriptors and ControlVault protocol analyses, while exact ControlVault 1 firmware sub-command opcodes should be verified against your hardware using `usbmon` and [`bcm5880-inspect`](tools/bcm5880_inspect.c).

---

## Hardware Overview

| Property | Value |
| :--- | :--- |
| **USB Vendor / Product ID** | `0x0a5c:0x5801` (also matches `0x0a5c:0x5800` and `0x0a5c:0x5802` variants) |
| **USB Standard** | USB 1.1 Full Speed |
| **Claimed Interface** | Interface `0` (`bInterfaceClass = 0xFE`, Application Specific) |
| **Bulk OUT Endpoint** | `0x01` (64-byte max packet size) |
| **Bulk IN Endpoint** | `0x81` (64-byte max packet size) |
| **Interrupt IN Endpoint** | `0x85` (16-byte max packet size) |
| **Scan Type** | Swipe (`FP_SCAN_TYPE_SWIPE`, 5 enrollment stages) |
| **Matching Model** | Match-on-Chip (`verify`, `identify`, `list`, `delete`, `clear_storage`) |

### Smartcard / CCID Coexistence
The BCM5880 is a composite USB device that exposes CCID smartcard and contactless reader interfaces on higher interface numbers. This driver claims **only Interface `0`** and does not issue full-device USB resets during normal `probe`/`open`/`close`, allowing `pcscd` to continue managing smartcard interfaces without interruption.

---

## Protocol & Architecture

### ControlVault Wire Framing
Host-to-USH commands on `0x01` and responses on `0x81` use the 44-byte ControlVault encapsulation header followed by 4-byte-aligned Type-Length-Value (TLV) parameters:

- `+0x00` (`u32`): Protocol version (`1`)
- `+0x04` (`u32`): Total packet length in bytes
- `+0x08` (`u16`): Command ID (`0x0001` Open, `0x0002` Close, `0x0004` GetFwInfo, `0x0007` Cancel, `0x0101`–`0x0109` Fingerprint operations)
- `+0x0a` (`u16`): Flags
- `+0x0c` (`u32`): Library version (`0x00010000`)
- `+0x10` (`u32`): Session handle
- `+0x14` (`u32`): Status code
- `+0x18` (`u32`): Sequence ID
- `+0x28` (`u32`): Parameter count (`num_params`)
- `+0x2c..`: Packed TLV entries (`u32 type`, `u32 len`, payload padded to 4-byte boundary)

Because BCM5880 operates over USB 1.1 Full Speed (`64`-byte bulk endpoints), messages exceeding 64 bytes are segmented across multiple Bulk OUT/IN transfers, and exact 64-byte multiples emit a terminating zero-length packet (ZLP) unless `BCM5880_QUIRK_NO_ZLP` is set.

### Interrupt Notifications & Template Storage
- **Interrupt Endpoint (`0x85`)**: Reports asynchronous swipe readiness, swipe completion, finger-quality retry hints (`TOO_SHORT`, `TOO_FAST`, `CENTER_FINGER`, `REMOVE_FINGER`, `SENSOR_DIRTY`), sensor faults, and cancellation acknowledgements.
- **Template Metadata (`FpPrint`)**: Enrolled prints store a 48-byte CRC-32-verified binary record (`FP58` magic, format version, finger ID, slot ID, and 32-byte ControlVault object handle) inside `FpPrint`'s `fpi-data` property.

---

## Repository Layout

- `src/core/` — Standalone C11 protocol codec, USB bulk framing/reassembly, interrupt decoder, and deterministic biometric state machine (`bcm5880_types.h`, `bcm5880_proto.[ch]`, `bcm5880_state.[ch]`).
- `src/shell/` — `libfprint-2` `FpDevice` driver (`bcm5880_driver.[ch]`), `libfprint-2-tod-1` module entry (`bcm5880_tod_entry.c`), conditional header shim (`fpi_bcm5880_shim.h`), and standalone test runtime (`fpi_bcm5880_mock.c`).
- `tools/bcm5880_inspect.c` — CLI tool (`bcm5880-inspect`) to encode probe packets and decode raw ControlVault / `0x85` interrupt hex captures.
- `tests/` — Unit and simulated hardware integration tests (`test_proto.c`, `test_state_machine.c`, `test_driver_shell.c`).
- `packaging/udev/` — udev rule disabling USB autosuspend on `0a5c:5800`, `0a5c:5801`, and `0a5c:5802` and binding Interface `0`.
- `scripts/integrate-libfprint.sh` — Helper script to copy the driver into an upstream `libfprint` source tree.

---

## Building & Running Tests

### CMake + Ninja (Standalone Library, CLI Tool, & Test Suite)
```bash
cmake -B build -GNinja -DCMAKE_BUILD_TYPE=Debug -DBCM5880_ENABLE_SANITIZERS=ON
ninja -C build
ctest --test-dir build --output-on-failure -V
```

If `libfprint-2-tod-1` development headers are installed (`pkg-config --exists libfprint-2-tod-1`), CMake automatically builds `libfprint-2-tod1-bcm5880.so`.

### Meson
```bash
meson setup builddir
ninja -C builddir
meson test -C builddir -v

# To build and install the libfprint-2-tod-1 plugin:
meson setup builddir-tod -Dtod=true
ninja -C builddir-tod
sudo ninja -C builddir-tod install
```

---

## Upstream `libfprint` Integration

To compile `bcm5880` directly into an upstream `libfprint` checkout:

```bash
./scripts/integrate-libfprint.sh /path/to/libfprint
```

Follow the printed instructions to register `'bcm5880'` in `libfprint/meson.build` and configure with `-Ddrivers=bcm5880`.

### Installing udev Rules
```bash
sudo cp packaging/udev/60-libfprint-2-device-bcm5880.rules /etc/udev/rules.d/
sudo udevadm control --reload-rules
sudo udevadm trigger --subsystem-match=usb
```

---

## Hardware Debugging & Packet Capture

1. **Runtime Hex Tracing**: Set `FP_BCM5880_TRACE_HEX=1` in `fprintd`'s environment to log all Bulk OUT/IN and Interrupt IN packets via `fp_dbg`.
2. **Decode Captures with `bcm5880-inspect`**:
   ```bash
   # Print the raw hex bytes of the initial GET_FW_INFO probe packet
   ./build/bcm5880-inspect encode-probe

   # Decode a captured ControlVault Bulk IN/OUT hex payload
   ./build/bcm5880-inspect decode-cv "$(./build/bcm5880-inspect encode-probe)"

   # Decode a 16-byte Interrupt IN (0x85) notification
   ./build/bcm5880-inspect decode-intr 03032800630000000000000000000000
   ```
3. **Kernel `usbmon` Capture**:
   ```bash
   sudo modprobe usbmon
   lsusb -d 0a5c:5801
   # Capture on the matching bus in Wireshark or tcpdump -i usbmon<BUS>
   ```

---

## License & Trademarks

- **Project License**: Licensed under the **GNU Lesser General Public License v2.1 or later** (`LGPL-2.1-or-later`). See [LICENSE](LICENSE).
- **Third-Party Dependencies**: No proprietary vendor firmware, SDK headers, or binary blobs are redistributed in this repository. When compiled as an in-tree driver or `libfprint-2-tod-1` plugin, it links against `libfprint-2`, `GLib`, and `libgusb`, all of which are licensed under `LGPL-2.1-or-later`.
- **Trademarks**: This project is an independent clean-room implementation and is not affiliated with, endorsed by, or supported by Broadcom Inc. or Dell Inc. Broadcom, BCM5880, ControlVault, Dell, and Linux are trademarks or registered trademarks of their respective owners, used strictly for hardware identification.
