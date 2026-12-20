# Machenike L8 Max

The Machenike L8 Max is a 2.4 GHz mouse made by ITON. BatteryHub reads it through its
vendor HID collection without changing any settings.

## Device and protocol source

- Vendor: `0x369B`; the L8 Max enumerates as PID `0x0044` or `0x0043`.
- Product string reported by the receiver: `L8 Max`.
- Collection: usage page `0xFFA0`, usage `0x0002` (`col05`), 64-byte input and output reports.
- Connection: NearLink (星闪) receiver operating in the 2.4 GHz band. The UI labels the transport
  as `NearLink receiver` so it is not confused with an ordinary 2.4 GHz dongle.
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
| `r[2]` | Status / work mode; `0` while asleep | `01` |
| `r[3]` | Status companion field, zero while asleep | `03` |
| `r[8]` | Battery percentage, 0–100 | `20` = 32% |
| `r[15..17]` | Firmware version | `01 00 37` = 1.0.55 |

The other documented fields are not needed for the battery reading. A sleeping or unlinked device
returns zeroes after `A1 50`; that reply is treated as no reading rather than 0%.

## Behavior

- Only the `A0 50` status query is sent.
- The display name is `Machenike L8 Max`; the receiver's raw product string only contains `L8 Max`.
- The operation uses a 500 ms bounded request/response timeout.
- A matching receiver/product is reserved after transport failure so generic fallbacks do not
  misreport it; no battery entry is added until a valid awake reply arrives.
- PID changes between `0043` and `0044` keep the same stable `machenike:l8max` key.

## Verification

On the development machine the receiver enumerated as `369B:0044`, returned the captured frame
above, and reported 32% with firmware 1.0.55. The device was not tested below 25%, while charging,
or with the other product IDs from the official table.
