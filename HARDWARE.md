# Hardware

A Wemos D1 mini sits on a 3 × 7 cm perfboard carrier. D8 drives a small
signal relay through an NPN transistor. The relay switches the 3 V output of a
step-down converter to two filament LEDs.

This page describes **revision 2** (November 2026). In revision 1 the relay
switched the 5 V supply *before* the converter. That wore out the relay contacts
after about five years (see [History](#history)).

## Schematic

![Schematic](docs/schematic.svg)

- **Relay drive:** D8 → R1 (1 kΩ) → Q1 base, with R3 (10 kΩ) pulling the base
  to GND so the relay stays off while the ESP boots. D8 is GPIO15, which must be
  LOW at boot anyway.
- **Coil:** the 3 V coil is fed from the D1 mini's 3V3 through R2 (6.8 Ω). The
  coil gets about 3.2 V × 64.3 / (64.3 + 6.8) ≈ 2.9 V and draws about 45 mA. It
  needs at least 2.25 V to switch.
- **Flyback diode:** D (1N4148) across the coil. The band (cathode) is on the
  R2 / +3V3 side.
- **Converter:** powered from 5 V all the time. Its output goes through both
  relay poles in parallel to the LEDs. Because the converter's input capacitors
  are no longer charged through the contacts, there is no current spike when the
  relay switches on.
- **Shared ground:** the converter's IN− and OUT− must be connected (true for
  ordinary non-isolated buck modules; check with a meter). LED − goes straight to
  OUT−.

## Parts

| Ref | Part                                           | Notes                                            |
| --- | ---------------------------------------------- | ------------------------------------------------ |
| U1  | Wemos D1 mini (ESP8266)                        | Plugs into 2 × 8-pin female headers              |
| K1  | NEC/KEMET UC2-3NJ, DPDT signal relay, 3 V coil | 64.3 Ω coil, must switch at 2.25 V, contacts 1 A |
| Q1  | NPN, TO-92, pinout E-B-C (2N3904 / PN2222)     | A BC547 has C-B-E: turn it around                |
| D   | 1N4148                                         | Flyback diode                                    |
| R1  | 1 kΩ                                           | Base resistor                                    |
| R2  | 6.8 Ω                                          | Coil series resistor                             |
| R3  | 10 kΩ                                          | Base pull-down                                   |
| J1  | 4-way screw terminal                           |                                                  |
| –   | Adjustable step-down module                    | Set to 3.0 V before connecting the LEDs          |
| –   | 2 × 3 V filament LEDs (~10 cm)                 | In parallel                                      |
| –   | Perfboard 3 × 7 cm, hookup wire                |                                                  |

## Board layout

Coordinates use the letters and numbers printed on the perfboard. Columns run
A–Q in both views. Flipping the board top to bottom mirrors the rows, so row 01
is at the top of the top view and at the bottom of the bottom view.

### Top view (components)

![Top view](docs/board-top.svg)

| Part                                              | Holes                                   |
| ------------------------------------------------- | --------------------------------------- |
| D1 mini header (3V3, D8, D7, D6, D5, D0, A0, RST) | A01–H01                                 |
| D1 mini header (5V, G, D4, D3, D2, D1, RX, TX)    | A10–H10                                 |
| R1 1 kΩ                                           | B05–F05                                 |
| R2 6.8 Ω                                          | A06–E06                                 |
| R3 10 kΩ                                          | H05–H09                                 |
| Q1 (flat side facing the diode)                   | C = I04, B = I05, E = I06               |
| D 1N4148                                          | cathode J02, anode J04                  |
| K1 relay (dot at L02)                             | L02, M02, N02, O02 / L04, M04, N04, O04 |
| J1 terminal T1–T4                                 | L10, M10, N10, O10                      |

The D1 mini plugs in with its USB port facing left (towards column A).

### Bottom view (wiring)

![Bottom view](docs/board-bottom.svg)

Orange marks the relay output path (changed in revision 2).

| Net    | Connections                                                                |
| ------ | -------------------------------------------------------------------------- |
| +5 V   | T2 (M10) ↔ D1 5V (A10)                                                     |
| GND    | T1 (L10) ↔ K10 ↔ I08 ↔ Q1 emitter (I06); D1 G (B10) ↔ B09 ↔ R3 (H09) ↔ I08 |
| 3V3    | D1 3V3 (A01) ↔ R2 (A06)                                                    |
| Coil + | R2 (E06) ↔ E02 ↔ diode cathode (J02) ↔ coil pin L04                        |
| Coil − | Q1 collector (I04) ↔ diode anode (J04) ↔ coil pin L02                      |
| D8     | D1 D8 (B01) ↔ R1 (B05)                                                     |
| Base   | R1 (F05) ↔ R3 (H05) ↔ Q1 base (I05)                                        |
| 3 V in | T3 (N10) ↔ COM 1 (N02) ↔ COM 2 (N04)                                       |
| LED +  | T4 (O10) ↔ NO 1 (O02) ↔ NO 2 (O04)                                         |

The NC contacts (M02, M04) are not used.

### Relay contacts

With the coil off, COM (column N) connects to NC (column M). When it's on, COM
connects to NO (column O). Check this with a meter before soldering a
replacement relay: with the power off, N02–M02 should beep and N02–O02 should be
open. If it's the other way round, use column M for the output.

## Terminals and outside wiring

| Terminal | Hole | Function               | Connect to                       |
| -------- | ---- | ---------------------- | -------------------------------- |
| T1       | L10  | GND in                 | Power supply GND, converter IN−  |
| T2       | M10  | +5 V in (D1 mini only) | Power supply +5 V, converter IN+ |
| T3       | N10  | 3 V in                 | Converter OUT+                   |
| T4       | O10  | LED + out              | Both LED anodes                  |

Both LED cathodes connect directly to the converter's OUT−.

## Testing

1. Set the converter output to 3.0 V with no LEDs connected.
2. Power up. T3 should read 3.0 V and T4 0 V.
3. Send `on`: you should hear a click and T4 should read the same as T3, within about 0.05 V.
4. Send `off`: T4 should go back to 0 V.

To tell a hardware fault from a firmware fault, measure D8 (3.3 V on / 0 V off)
and the Q1 collector (about 0.1 V on / 3.3 V off). If both switch correctly but
the output doesn't, the relay is the problem.

## History

- **Revision 1 (2021):** the relay switched both +5 V and GND (one pole each)
  before the step-down converter. Every time it switched on, the converter's
  input capacitors were charged through the contacts. After about five years the
  contacts were worn: the output showed a few volts while off and less than
  5 V while on.
- **Revision 2 (2026):** the converter is always powered, the relay switches
  its 3 V output, and both relay poles share the load. The firmware also stopped
  switching the output on reconnects (see the README).
