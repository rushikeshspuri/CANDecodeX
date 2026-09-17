# Regression: Motorola (big-endian) bit extraction is incorrect

## Inputs
- input.dbc: golden `02_motorola` (SG_ signals `7|8@0+`, `7|16@0+`,
  `39|12@0+`, `15|24@0+`, `55|7@0+`, `55|9@0-`)
- input.log: corresponding CAN frames

## Observed
The C++ decoder's RawValue disagrees with the independent expected values
(produced by the cantools-validated Python reference) for every Motorola
signal where the payload was non-trivial. Example (frame 1, byte0=0x12):
- `BE1 : 7|8@0`  -> expected 18 (0x12)  actual 26 (0x1A)
- `BE16 : 7|16@0`-> expected 4660 (0x1234) actual 6699

## Root cause
`Decoder::extractRawBits` / `bitAt` (src/Decoder.cpp) maps DBC Motorola bit
numbers with `bitInByte = 7 - (bitIndex % 8)`. This is a mirrored numbering
that is not the DBC standard. The DBC standard (used by cantools/Vector)
numbers bit N as (byte N/8, bit N%8 where 0=LSB); for Motorola the start bit
is the signal MSB and bits proceed MSB->LSB within a byte then wrap to the
next byte (the "sawtooth"). The mirrored mapping only produces correct
results for byte-row-aligned starts, which is why the bundled examples
looked right.

## Severity
HIGH. Every non-row-aligned Motorola signal in any real DBC is decoded to a
wrong raw value, and hence a wrong physical value.
