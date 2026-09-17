#ifndef CANDECODER_TYPES_H
#define CANDECODER_TYPES_H

/////////////////////////////////////////////////////////////////////
//
//  System Header Files Inclusion
//
/////////////////////////////////////////////////////////////////////

#include <string>
#include <vector>
#include <map>
#include <cstddef>
#include <cstdint>

namespace candecoder {

/////////////////////////////////////////////////////////////////////
//
//  Struct Name :       Signal
//  Description :       It is used to hold one signal definition
//                      parsed from a DBC "SG_" line
//  Author :            Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

struct Signal 
{
    std::string name;
    int startBit;        // DBC start bit (Intel: LSB of signal, Motorola: MSB of signal)
    int length;          // signal length in bits
    bool littleEndian;   // true = Intel (@1), false = Motorola (@0)
    bool isSigned;       // true = '-' in DBC, false = '+'
    double factor;
    double offset;
    double minimum;
    double maximum;
    std::string unit;
    bool isMultiplexer;   // true for the "M" selector signal (or "m<N>M")
    bool isExtendedMultiplexer; // true for "m<N>M" (sub-multiplexer)
    int multiplexValue;   // -1 = not multiplexed, otherwise the m<N> value

    // Cascaded multiplexing support (populated by resolveMultiplexing()):
    //   muxSwitchName: name of the parent switch that selects this signal
    //                  (empty string = always active / root-level switch)
    //   muxRanges: inclusive (min,max) ranges on the parent switch's raw value
    //              for which this signal is active (empty = always active)
    std::string muxSwitchName;
    std::vector<std::pair<long long, long long>> muxRanges;
};

/////////////////////////////////////////////////////////////////////
//
//  Struct Name :       Message
//  Description :       It is used to hold one message definition
//                      parsed from a DBC "BO_" line
//  Author :            Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

struct Message 
{
    unsigned int id;
    std::string name;
    int dlc;
    std::vector<Signal> signals;
};

/////////////////////////////////////////////////////////////////////
//
//  Struct Name :       CanFrame
//  Description :       It is used to hold one CAN frame parsed from
//                      an ASC line
//  Author :            Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

struct CanFrame 
{
    std::string timestamp;             // timestamp text as it appears in the ASC
    unsigned int id;                   // CAN identifier
    std::string direction;             // "Rx" or "Tx" if present
    int dlc;                           // data length code
    std::vector<unsigned char> data;   // raw data bytes
};

/////////////////////////////////////////////////////////////////////
//
//  Struct Name :       DecodedSignal
//  Description :       It is used to hold one decoded signal value
//  Author :            Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

struct DecodedSignal 
{
    std::string name;
    long long rawValue;      // raw integer after bit extraction and sign extension
    uint64_t rawUnsignedValue; // raw bits treated as unsigned (used for unsigned signals)
    bool isSigned;           // true when the signal is signed (two's complement)
    bool isMultiplexer;      // true for M/m<M>/m<N>M selector signals
    double physicalValue;    // raw * factor + offset
    std::string unit;
};

/////////////////////////////////////////////////////////////////////
//
//  Struct Name :       CanStatistics
//  Description :       It is used to hold per-CAN-ID frame counts
//                      gathered from an ASC log, used for DBC/ASC
//                      compatibility validation
//  Author :            Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

struct CanStatistics 
{
    size_t totalFrames;
    size_t invalidFrames;
    size_t uniqueIds;
    std::map<int, size_t> dlcCounts; // counts of each DLC seen for this ID
    CanStatistics() : totalFrames(0), invalidFrames(0), uniqueIds(0) {}
};

} // namespace candecoder

#endif