/////////////////////////////////////////////////////////////////////
//
//  System Header Files Inclusion
//
/////////////////////////////////////////////////////////////////////

#include <sstream>

/////////////////////////////////////////////////////////////////////
//
//  User-Defined Header Files Inclusion
//
/////////////////////////////////////////////////////////////////////

#include "Decoder.h"

namespace candecoder {

namespace {

/////////////////////////////////////////////////////////////////////
//
//  Function Name :     bitAt()
//  Description :       It is used to return one bit from the
//                      payload using DBC bit numbering (Intel or
//                      Motorola)
//  Input :             Payload bytes, bit index, byte order flag
//  Output :            The bit value (0 or 1)
//  Author :            Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

// Returns bit `bitInByte` (0 = LSB .. 7 = MSB) of payload byte `byteIndex`.
// DBC bit numbering maps bit number N to byte N/8, bit N%8 (0 = LSB).
int bitAt(const std::vector<unsigned char>& data, int byteIndex, int bitInByte) 
{
    if (byteIndex < 0 || byteIndex >= static_cast<int>(data.size())) return 0;
    return (data[byteIndex] >> bitInByte) & 1;
}

// True when the whole signal (startBit, length, byte order) lies inside the
// payload. For Motorola signals the DBC "sawtooth" numbering must be walked,
// so a linear (startBit + length) check is not sufficient.
bool signalFits(const std::vector<unsigned char>& data, const Signal& sig) 
{
    if (sig.startBit < 0 || sig.length <= 0 || data.empty()) return false;
    int bytes = static_cast<int>(data.size());
    if (sig.littleEndian) 
    {
        return (sig.startBit + sig.length) <= bytes * 8;
    }
    // Motorola: startBit is the MSB. Bits are consumed MSB->LSB within the
    // first byte, then wrap to the MSB of the next byte.
    int byteIndex = sig.startBit / 8;
    int firstByteBits = (sig.startBit % 8) + 1;
    if (byteIndex >= bytes) return false;
    if (sig.length <= firstByteBits) return true;
    int extraBytes = (sig.length - firstByteBits + 7) / 8;
    return (byteIndex + 1 + extraBytes) <= bytes;
}

/////////////////////////////////////////////////////////////////////
//
//  Function Name :     toHex()
//  Description :       It is used to format a value as an
//                      uppercase hex string
//  Input :             Value to format
//  Output :            Hex string, e.g. "0x1A2"
//  Author :            Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

std::string toHex(unsigned int value) 
{
    std::ostringstream oss;
    oss << "0x" << std::uppercase << std::hex << value;
    return oss.str();
}

} // namespace

/////////////////////////////////////////////////////////////////////
//
//  Function Name :     extractRawBits()
//  Description :       It is used to extract a raw bit field from
//                      the payload, honoring byte order
//  Input :             Payload bytes, start bit, length, byte
//                      order flag
//  Output :            The extracted raw bits
//  Author :            Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

uint64_t Decoder::extractRawBits(const std::vector<unsigned char>& data,
                                 int startBit, int length, bool littleEndian) 
{
    uint64_t raw = 0;
    if (littleEndian) 
    {
        // Intel: bit number N is byte N/8, bit N%8 (0 = LSB). The signal
        // grows upwards in bit number, so the first extracted bit is the LSB.
        for (int k = 0; k < length; ++k) 
        {
            int n = startBit + k;
            if (bitAt(data, n / 8, n % 8)) raw |= (uint64_t(1) << k);
        }
    } 
    else 
    {
        // Motorola: startBit is the MSB of the signal. Bits proceed MSB->LSB
        // within a byte and wrap to the MSB of the next byte (the DBC
        // "sawtooth"). The first extracted bit is therefore the MSB.
        int byteIndex = startBit / 8;
        int bitInByte = startBit % 8;
        for (int k = 0; k < length; ++k) 
        {
            raw <<= 1;
            if (bitAt(data, byteIndex, bitInByte)) raw |= uint64_t(1);
            if (bitInByte == 0) 
            {
                byteIndex += 1;
                bitInByte = 7;
            } 
            else 
            {
                bitInByte -= 1;
            }
        }
    }
    return raw;
}

/////////////////////////////////////////////////////////////////////
//
//  Function Name :     applySignedness()
//  Description :       It is used to apply two's complement sign
//                      extension to a raw bit field
//  Input :             Raw bits, field length, signed flag
//  Output :            The signed (or unsigned) value
//  Author :            Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

long long Decoder::applySignedness(uint64_t bits, int length, bool isSigned) 
{
    if (!isSigned || length >= 64) return static_cast<long long>(bits);
    // Two's complement: when the sign bit (top bit of the field) is set,
    // extend it across the remaining high bits.
    uint64_t signMask = uint64_t(1) << (length - 1);
    if (bits & signMask) 
    {
        bits |= ~((uint64_t(1) << length) - 1);
    }
    return static_cast<long long>(bits);
}

/////////////////////////////////////////////////////////////////////
//
//  Function Name :     decodeMessage()
//  Description :       It is used to decode all signals of a
//                      message from raw payload bytes, honoring
//                      the multiplexer selector if present
//  Input :             Message definition, payload bytes
//  Output :            DecodeResult with decoded signals and
//                      warnings
//  Author :            Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

namespace {

///////////////////////////////////////////////////////////////////
//
//  Function Name :     valueInRanges()
//  Description :       It is used to test whether a decoded selector
//                      raw value activates a multiplexed signal
//  Input :             Selector value, activation ranges, fallback
//                      single multiplex value
//  Output :            true if the signal is active
//  Author :            Rushikesh Puri
//
///////////////////////////////////////////////////////////////////

bool valueInRanges(long long value,
                   const std::vector<std::pair<long long, long long> >& ranges,
                   int multiplexValue) 
{
    if (ranges.empty()) 
    {
        if (multiplexValue < 0) return true;   // no selection criteria
        return value == static_cast<long long>(multiplexValue);
    }
    for (size_t i = 0; i < ranges.size(); ++i) 
    {
        if (value >= ranges[i].first && value <= ranges[i].second) return true;
    }
    return false;
}

} // namespace

///////////////////////////////////////////////////////////////////
//
//  Function Name :     decodeMessage()
//  Description :       It is used to decode all active signals of a
//                      message from raw payload bytes, honoring
//                      (possibly cascaded / SG_MUL_VAL_) multiplexing
//  Input :             Message definition, payload bytes
//  Output :            DecodeResult with decoded signals and
//                      warnings
//  Author :            Rushikesh Puri
//
///////////////////////////////////////////////////////////////////

DecodeResult Decoder::decodeMessage(const Message& message,
                                    const std::vector<unsigned char>& data) 
{
    DecodeResult result;
    const size_t n = message.signals.size();

    // emitted[i]   : signal i has already been resolved.
    // switchValues : decoded raw selector value per multiplexer switch.
    // switchReady  : whether that selector's value is known this frame.
    std::vector<bool> emitted(n, false);
    std::map<std::string, long long> switchValues;
    std::map<std::string, bool> switchReady;

    bool progress = true;
    while (progress) 
    {
        progress = false;

        for (size_t i = 0; i < n; ++i) 
        {
            if (emitted[i]) continue;
            const Signal& sig = message.signals[i];

            // Multiplexed signals are only active once their parent switch
            // has been decoded and the selector value matches the signal's
            // activation ranges (SG_MUL_VAL_ or implicit m<N>).
            if (!sig.muxSwitchName.empty()) 
            {
                std::map<std::string, bool>::iterator ready = switchReady.find(sig.muxSwitchName);
                if (ready == switchReady.end() || !ready->second) continue;
                std::map<std::string, long long>::const_iterator parentVal =
                    switchValues.find(sig.muxSwitchName);
                if (parentVal == switchValues.end()) continue;
                if (!valueInRanges(parentVal->second, sig.muxRanges, sig.multiplexValue)) 
                {
                    continue;
                }
            }

            if (!signalFits(data, sig)) 
            {
                result.warnings.push_back(
                    "Signal '" + sig.name + "' of message " + toHex(message.id) +
                    " does not fit in the payload; skipped");
                emitted[i] = true;
                progress = true;
                continue;
            }

            uint64_t bits = extractRawBits(data, sig.startBit, sig.length, sig.littleEndian);
            long long raw = applySignedness(bits, sig.length, sig.isSigned);

            // A multiplexer switch selects its children; keep its value so
            // multiplexed children can activate on the next iteration.
            if (sig.isMultiplexer) 
            {
                switchValues[sig.name] = raw;
                switchReady[sig.name] = true;
            }

            DecodedSignal out;
            out.name = sig.name;
            out.rawValue = raw;
            out.rawUnsignedValue = bits;
            out.isSigned = sig.isSigned;
            out.isMultiplexer = sig.isMultiplexer;
            // physical_value = raw_value * factor + offset
            double rawAsDouble = sig.isSigned ? static_cast<double>(raw)
                                               : static_cast<double>(bits);
            out.physicalValue = rawAsDouble * sig.factor + sig.offset;
            out.unit = sig.unit;
            result.signals.push_back(out);

            emitted[i] = true;
            progress = true;
        }
    }
    return result;
}

} // namespace candecoder