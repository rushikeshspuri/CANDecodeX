# Regression: unsigned 64-bit raw value overflows to negative

## Inputs
- input.dbc: golden `10_64bit` (SG_ U64 : 0|64@1+ (1,0))
- input.log: frame with payload bytes all 0xFF

## Observed
- expected RawValue: 18446744073709551615
- actual    RawValue: -1
(DecodedValue is still 18446744073709551616.00 because the physical path
uses the unsigned `bits`, but the RawValue column is wrong.)

## Root cause
`DecodedSignal::rawValue` is `long long` (include/Types.h) and
`Decoder::applySignedness` returns `static_cast<long long>(bits)` for
length>=64, wrapping uint64 values above INT64_MAX to negative.

## Severity
MEDIUM. Raw value reporting is wrong for unsigned 64-bit signals with the
top bit set; physical value is unaffected.
