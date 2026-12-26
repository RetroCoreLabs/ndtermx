# Plan: one design for the board's serial lines (UART and USB adapter)

Status: steps 1 to 5 built and committed (22 December 2026); the board test of section 4 (points 2 to 4) is not done yet, it waits for Ronny to load the build.

## 1. What was measured

On the ND-120, through the OPCOM tool, the speed loader was asked for 128 words
(`SOH R 000 020 968`). It answered at once. A whole answer is 395 bytes.

| Source | First read (633 s) | Second read (643 s) |
|---|---|---|
| `DATA.LOG` (the line, byte for byte) | 175 bytes came | 113 bytes came |
| Board log `LOG.TXT`, `line: ... in` | 13264 to 13439 = 175 | 13439 to 13552 = 113 |
| Board log, slowest main loop pass | 95.7 ms (`paint` 77.2 ms) | 91.7 ms (`paint` 75.3 ms) |
| Board log, `lost usb` | 0 | 0 |

So the bytes never reached the board's code. The USB serial adapter dropped them from its own
buffer, because nobody read it for about 90 ms. At 115200 baud, about 1000 bytes arrive in
that time.

## 2. Why: how the board is built today

- `src/c/ndtermx-rp2350pc/uart_line.c` (UEXT1 and UEXT2): already right. The UART interrupt
  (`on_uart_irq`) fills a receive ring and empties a send ring, 4096 bytes each
  (`RING_BYTES`, line 43, type `Ring`, line 58). It does not depend on the main loop.
- `src/c/ndtermx-rp2350pc/usb_serial.c` (a USB serial adapter): TinyUSB moves data only inside
  `tuh_task()`. That is called from the main loop only (`usb_keyboard.c:569`) and by the
  storage code while it waits (`usb_storage.c:180`). A slow pass (drawing 70-95 ms) leaves the
  adapter unread. Sending calls `tuh_cdc_write` directly from the main loop
  (`usb_serial.c:95`).
- The same ring is written twice: once in `uart_line.c` (struct `Ring`, 4096 bytes) and again
  in `usb_serial.c` (loose `s_ring`, `s_head`, `s_tail`, 1024 bytes, lines 17-23).

## 3. The design

One rule for every line: **bytes move between the wire and a ring in an interrupt; the main
loop only touches the rings.** UART and USB look the same to the rest of the program.

### 3.1 `byte_ring.c` / `byte_ring.h`: the one ring

- One producer and one consumer, no lock: the producer writes only `head`, the consumer writes
  only `tail` (both `volatile uint32_t`, free-running, size a power of two, index by mask).
  The type and its functions are today's `Ring` of `uart_line.c` moved into its own file.
- Functions: `byte_ring_put` (returns what fitted), `byte_ring_get`, `byte_ring_used`,
  `byte_ring_free`, `byte_ring_clear`; each ring counts what it had to throw away (`lost`).
- Used by `uart_line.c` (receive and send) and by `usb_serial.c` (receive and send). The
  duplicate in `usb_serial.c` goes.
- Plain C with no pico-sdk calls, so it is unit-tested on the PC: wrap-around, full, empty,
  lost count.

### 3.2 `usb_host_task.c`: TinyUSB in its own interrupt

The same method as pico-sdk's own USB console (`pico_stdio_usb/stdio_usb.c`, lines 39-114):

- A repeating timer alarm every 1 ms sets a low-priority user interrupt pending
  (`user_irq_claim_unused`, `irq_set_pending`).
- That interrupt takes a lock (`mutex_try_enter`) and runs `tuh_task()`. If the lock is held,
  it tries again on the next tick. This is what `stdio_usb.c` does.
- Every other call of `tuh_task()` is removed (`usb_keyboard.c:569`, `usb_storage.c:180`).
- Main-loop code that calls a TinyUSB function (the list in 3.4) takes the same lock around the
  call: `usb_host_lock()` and `usb_host_unlock()`. Nothing waits while holding the lock.

### 3.3 The USB line with the same shape as the UART line

- Receive: `tuh_cdc_rx_cb` (now inside the interrupt) puts bytes into the receive ring. That is
  what it does today, only with the shared ring, and the ring grows to 4096 like the UART's.
- Send: `usb_serial_write` (main loop) only puts bytes into a send ring. The interrupt, after
  `tuh_task()`, moves what fits from the send ring with `tuh_cdc_write` and
  `tuh_cdc_write_flush`. The main loop never calls TinyUSB to send.
- Both directions count lost bytes, shown in the log line `lost usb` (receive and send).
- `serial_rp2350pc.c` keeps one interface for both lines; it already calls
  `usb_serial_write` or `uart_line_write` (lines 106 and 110).

### 3.4 What runs in the interrupt from then on, and what it may touch

TinyUSB callbacks now run inside the interrupt. Each may only fill a ring or a queue, or set a
flag; nothing draws, logs to the card or writes flash.

| Callback | File | Today | Change |
|---|---|---|---|
| `tuh_cdc_rx_cb` | usb_serial.c:267 | fills ring | shared ring |
| `tuh_cdc_mount_cb`, `tuh_cdc_umount_cb` | usb_serial.c:176, 258 | starts line coding, logs | check each call it makes; logging only through the RAM log |
| `tuh_hid_report_received_cb` | usb_keyboard.c:478 | keys into a queue (main.c:92) | check the queue is safe from an interrupt |
| `tuh_mount_cb`, `tuh_umount_cb`, `tuh_hid_mount_cb`, `tuh_hid_umount_cb` | usb_keyboard.c:87-461 | descriptors, notes | same check |
| `tuh_msc_mount_cb`, `tuh_msc_umount_cb` | usb_storage.c:112, 134 | notes the stick | same check |

Main-loop TinyUSB calls that get the lock: `tuh_cdc_set_line_coding`, `tuh_cdc_connect`,
`tuh_cdc_mounted`, `tuh_cdc_itf_get_info` (usb_serial.c), `tuh_descriptor_get_*`,
`tuh_hid_receive_report` (usb_keyboard.c), `tuh_msc_*` reads and writes (usb_storage.c),
`tuh_vid_pid_get` (usb_devices.c). Each will be read before it is changed; the list above is
from a search, not yet read line by line.

The storage code today waits for a transfer by calling `tuh_task()` in a loop
(usb_storage.c:180). After the change it starts the transfer under the lock, lets go of the
lock, and waits for its callback flag while the interrupt does the work.

### 3.5 What stays as it is

- Core 1 stays HDMI only (`hdmi.c`); nothing is moved there.
- The UART line keeps its interrupt; it only switches to the shared ring.
- The USB device mode at start-up (`usb_log_device.c`, `tud_task`) is a different mode of the
  one USB controller and is not part of this change.
- No DMA: the USB controller already moves packets by itself; what failed is that nobody asked
  for them. DMA would only be added if a measurement shows a need.

## 4. How it is checked

1. PC unit tests for `byte_ring` (all 36 test programs still pass).
2. Board log: a new value, the longest gap between two `tuh_task()` runs, logged every 2 s
   next to `slowest pass`. Expected about 1 ms, against about 90 ms now.
3. ND-120, speed loader running, Data log on: Memory, Space (128 words). `DATA.LOG` must
   show all 395 bytes, `in` must rise by 395, `lost usb` stays 0.
4. A fast upload, a download through the loader, the keyboard, the stick and the SD card
   still work.

## 5. Order of work, one commit each

1. `byte_ring.c/.h` with its PC tests.
2. `uart_line.c` on `byte_ring` (no change in behaviour).
3. `usb_serial.c` on `byte_ring`, receive and send rings, sending moved out of the main loop.
4. `usb_host_task.c`: the 1 ms interrupt and the lock; every caller in 3.4 moved to it.
5. The log value of step 4.2, then the board test (Ronny loads only on his word).
