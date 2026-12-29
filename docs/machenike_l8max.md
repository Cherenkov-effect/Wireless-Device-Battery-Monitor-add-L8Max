# Machenike L8 Max

The Machenike L8 Max is a tri-mode mouse made by ITON. BatteryHub reads it over its NearLink
receiver or USB cable through the vendor HID collection without changing any settings.

## Device and protocol source

- Vendor: `0x369B`; the NearLink receiver enumerates as PID `0x0044` or `0x0043`. The wired
  mouse was observed as `369B:0043`.
- Product string: `L8 Max`.
- Collection: usage page `0xFFA0`, usage `0x0002` (`col05`), 64-byte input and output reports.
- Connection: the status reply selects the transport. The UI labels it `NearLink receiver` for
  the NearLink (星闪) receiver in the 2.4 GHz band, or `USB cable` in wired mode.
- Protocol source: the official L8 Driver (`Iton_HIDMOU_Com_x86.dll`), command
  `report_device_status` (`0x50`). Captured and verified on an L8 Max with firmware `1.0.55`.

The official driver uses the same status command on a table of 12 ITON `0x369B` product IDs:
`00A3`, `00B4`, `0013`, `0014`, `0053`, `0054`, `0043`, `0044`, `0133`, `0154`, `0123`,
and `0144`. This driver uses that exact table. Other `369B` devices, including the Thunderobot
ML903 NearLink family, use a different command and are deliberately not probed.

## Request

Send a full 64-byte output report on `FFA0:0002`:

```text
A0 50 00 00 00 00 00 00 ...
```

`A0` is the output report ID and `50` is `report_device_status`. The remaining bytes are zero.

## Reply

An awake L8 Max returns 64 bytes with `A1 50` at the start. A captured reply reporting 32% is:

```text
A1 50 01 03 0D 02 04 25 20 44 03 04 02 06 04 01 00 37 ...
```

| Byte | Meaning | Example |
| --- | --- | --- |
| `r[0]` | Input report ID | `A1` |
| `r[1]` | Command echo | `50` |
| `r[2]` | Link mode: 0 = asleep/unlinked, 1 = NearLink receiver, 2 = USB cable | `01` |
| `r[3]` | Status companion field, zero while asleep | `03` |
| `r[8]` | Bit 7 = charging; bits 0–6 = battery percentage only when the reply is usable | `20` = 32%, not charging |
| `r[15..17]` | Firmware version | `01 00 37` = 1.0.55 |

The other documented fields are not needed for the battery reading. A sleeping or unlinked device
reports mode zero and is treated as no reading rather than 0%. Unknown mode values and a masked
percentage above 100 are also rejected.

The wired mouse returned this frame while the official L8 Driver displayed its cable and charging
icons:

```text
A1 50 02 03 0D 02 04 25 BC 44 03 04 02 06 04 01 00 37 ...
```

Here mode `02` selects the USB cable and `BC` = `0x80 | 0x3C`. The high bit establishes charging,
but repeated readings showed that the low bits are not a live battery percentage on this path.

On firmware 1.0.55 the mouse reported a flat 60% throughout wired charging. Plugging the cable in
at 20-something percent made the reading jump immediately to 60%; switching back to NearLink then
reported 98%. The same wired plateau recurred in later charging sessions. The receiver's ordinary
discharging readings, by contrast, form smooth curves from 100% downwards. `BC` therefore means
"charging on the USB cable"; its low seven bits must not be recorded or displayed as 60% state of
charge.

## Behavior

- Only the `A0 50` status query is sent.
- The display name is `Machenike L8 Max`; the raw product string only contains `L8 Max`.
- The link label comes from reply byte 2, and the charging state comes from bit 7 of byte 8.
- A wired charging reply sets charging and leaves the percentage unknown. The UI keeps the last
  valid percentage dimmed, records no new history sample, and makes no charge-time, runtime or low-
  or full-charge estimate from the fixed wired value. With no previous valid reading it shows only the
  compact charging state on the taskbar, without adding explanatory text.
- The operation uses a 500 ms bounded request/response timeout.
- A matching receiver/product is reserved after transport failure so generic fallbacks do not
  misreport it; no battery entry is added until a valid awake reply arrives.
- Switching between receiver and cable, or between PID `0043` and `0044`, keeps the same stable
  `machenike:l8max` key and history.

## Verification

On the development machine the receiver enumerated as `369B:0044`, returned the captured frame
above, and reported 32% while discharging with firmware 1.0.55. The device was not tested below
25% or with the other product IDs from the official table. Wired mode was captured on the same mouse
and firmware as `369B:0043`: the official L8 Driver displayed its cable and charging icons, while
the battery history repeatedly showed an immediate, sustained jump to about 60% that disappeared
when switched back to NearLink. Synthetic regression cases cover wired charging with low-bit values
0 and 100, wired non-charging replies, invalid masked percentages, zero status with stale data,
unknown transports, and continuation of the stable key across receiver and cable modes.
