# cm108-agc for macOS

Switches off the "AGC" of C-Media USB sound chips (CM108 family) on a Mac, and keeps it off.

## The problem

Many radio interfaces and cheap USB sound cards use a C-Media chip. macOS shows it as
**USB PnP Sound Device**. With some of them the input is far too loud in programs such as WSJT-X,
fldigi or Direwolf: the slider in Audio MIDI Setup gives silence at the very bottom, and a full
meter one step higher.

The chip has a switch that USB Audio calls *Automatic Gain Control*. On the device this was made for
it works as a fixed boost of about 20 dB, and it is on when the device is plugged in. The slider only
adds gain on top of that, from 0 to about +24 dB. Windows has a checkbox for this switch and Linux
has it in `alsamixer`. macOS has no control for it.

This program sends the request that Windows and Linux send. It does not need administrator rights,
and the macOS sound driver keeps working.

## Does it apply to you?

```sh
make
./cm108-agc --status
```

`AGC is on` together with an input that is too loud: try `./cm108-agc --once` and watch the level
meter. The effect is immediate. Unplugging the device undoes it.

| Device | USB ID | Result |
|---|---|---|
| DiY599 LiNK500, macOS 27.2.1 on an Apple M2 | `0d8c:013c` | Works. WSJT-X went from 60 to 40 dB at the lowest slider position. AGC is on again after each replug, and the program switches it off |
| Digirig and others with the same chip | `0d8c:013c`, `0d8c:0012` | Not tested. Please report |

For another C-Media device, find its vendor and product ID with `ioreg -p IOUSB -l` (decimal there)
and pass them in hexadecimal: `./cm108-agc --status --id 0d8c:0014`.

## Install

You need Apple's command line tools (`xcode-select --install`). Connect the device, then:

```sh
git clone https://github.com/pd2um/cm108-agc-mac.git
cd cm108-agc-mac
make install
```

This tests the program on the connected device first and installs nothing if that fails. After that
it runs in the background, starts when you log in, and switches the AGC off each time the device is
connected. The log is `~/Library/Logs/cm108-agc.log`.

Unplugging and plugging in again looks like this:

```
2026-12-14 00:20:19 0d8c:013c disconnected
2026-12-14 00:20:30 0d8c:013c AGC was on, is off
```

`make uninstall` removes it.

## What it does exactly

- Every 5 seconds it looks in the macOS I/O Registry for the listed USB IDs. That sends nothing over
  USB and does not touch other devices.
- When a device appears, it finds the AGC switch of the input in the device's descriptor, reads it,
  and sets it to 0 if needed. It checks again every minute.
- The requests are the standard `GET_CUR` and `SET_CUR` for `AUTOMATIC_GAIN_CONTROL` from the USB
  Audio 1.0 specification, sent to endpoint 0 without opening or claiming the device. Claiming the
  audio interface is what macOS refuses while its own driver has it.
- It writes nothing permanent: no EEPROM, no firmware.

## Limits

- The chip cannot attenuate. If the input is still too loud with AGC off and the slider at the
  bottom, lower the level at the source or use an attenuator in the cable.
- It handles USB Audio 1.0 devices with exactly one AGC switch on the input, and leaves others alone.
- This is an independent project, not connected to C-Media, Apple, DiY599 or Digirig.

## Background

The question was raised, with a first tool, in the Digirig forum thread
[AGC and input gain control on macOS](https://forum.digirig.net/t/agc-and-input-gain-control-on-macos-testers-wanted/10764).
That tool goes through PyUSB, which claims the interface before sending the request, and macOS
refused it there.

## Development

`make test` checks the descriptor parser and runs on any system with a C compiler.

## License

[MIT](LICENSE)
