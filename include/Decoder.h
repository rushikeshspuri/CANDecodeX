#ifndef CANDECODER_DECODER_H
#define CANDECODER_DECODER_H

/////////////////////////////////////////////////////////////////////
//
//  System Header Files Inclusion
//
/////////////////////////////////////////////////////////////////////

#include <cstdint>
#include <string>
#include <vector>

/////////////////////////////////////////////////////////////////////
//
//  User-Defined Header Files Inclusion
//
/////////////////////////////////////////////////////////////////////

#include "Types.h"

namespace candecoder {

// Result of decoding one message payload.
struct DecodeResult 
{
    std::vector<DecodedSignal> signals;
    std::vector<std::string> warnings;
};

/////////////////////////////////////////////////////////////////////
//
//  Class Name  :       Decoder
//  Description :       It is used to decode CAN message signals from
//                      raw payload bytes using DBC signal definitions
//  Author :            Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

class Decoder 
{
    public:
        // Decode all signals of a message from raw payload bytes.
        // Signals that do not fit into the payload are skipped with a warning.
        static DecodeResult decodeMessage(const Message& message,
                                        const std::vector<unsigned char>& data);

        // Extract a raw bit field from the payload.
        // littleEndian=true uses Intel (DBC @1) numbering, false uses Motorola (DBC @0).
        static uint64_t extractRawBits(const std::vector<unsigned char>& data,
                                    int startBit, int length, bool littleEndian);

        // Convert an extracted field to a signed or unsigned raw value.
        static long long applySignedness(uint64_t bits, int length, bool isSigned);
};

} // namespace candecoder

#endif