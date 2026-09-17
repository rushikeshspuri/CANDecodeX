/////////////////////////////////////////////////////////////////////
//
//  System Header Files Inclusion
//
/////////////////////////////////////////////////////////////////////

#include <sstream>
#include <iostream>

/////////////////////////////////////////////////////////////////////
//
//  User-Defined Header Files Inclusion
//
/////////////////////////////////////////////////////////////////////

#include "CompatibilityValidator.h"

namespace candecoder {

/////////////////////////////////////////////////////////////////////
//
//  Function Name :     statusToString()
//  Description :       It is used to convert a ValidationStatus
//                      value to its display string
//  Input :             Validation status
//  Output :            "PASS", "WARNING", "REJECT" or "UNKNOWN"
//  Author :            Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

std::string CompatibilityValidator::statusToString(ValidationStatus status) 
{
    switch (status) 
    {
        case ValidationStatus::PASS: return "PASS";
        case ValidationStatus::WARNING: return "WARNING";
        case ValidationStatus::REJECT: return "REJECT";
        default: return "UNKNOWN";
    }
}

/////////////////////////////////////////////////////////////////////
//
//  Function Name :     validate()
//  Description :       It is used to check a parsed DBC against
//                      per-ID statistics gathered from an ASC log
//                      and report ID coverage, DLC mismatches, and
//                      invalid signal definitions
//  Input :             Parsed DBC, per-CAN-ID statistics from the
//                      ASC log
//  Output :            CompatibilityResult with status, coverage,
//                      warnings and errors
//  Author :            Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

CompatibilityResult CompatibilityValidator::validate(
    const DBCParser& dbc,
    const std::map<unsigned int, CanStatistics>& ascStatistics) 
    {
    
    CompatibilityResult result;
    result.compatible = true;
    result.status = ValidationStatus::PASS;
    result.ascUniqueIds = ascStatistics.size();
    result.dbcMessageIds = dbc.messages().size();
    result.matchedIds = 0;
    result.unknownIds = 0;
    result.dlcMismatches = 0;
    result.invalidSignalDefinitions = 0;
    result.rangeWarnings = 0;

    for (std::map<unsigned int, CanStatistics>::const_iterator it = ascStatistics.begin(); it != ascStatistics.end(); ++it) 
    {
        unsigned int id = it->first;
        const CanStatistics& stats = it->second;
        
        const Message* msg = dbc.findMessage(id);
        if (msg) 
        {
            result.matchedIds++;
            
            // Check DLC mismatches
            for (std::map<int, size_t>::const_iterator dlcIt = stats.dlcCounts.begin(); dlcIt != stats.dlcCounts.end(); ++dlcIt) 
            {
                if (dlcIt->first != msg->dlc) 
                {
                    result.dlcMismatches++;
                }
            }
        } 
        else 
        {
            result.unknownIds++;
        }
    }
    
    // Check for invalid signal definitions in DBC
    const std::map<unsigned int, Message>& messages = dbc.messages();
    for (std::map<unsigned int, Message>::const_iterator it = messages.begin(); it != messages.end(); ++it) 
    {
        const Message& msg = it->second;
        for (size_t i = 0; i < msg.signals.size(); ++i) 
        {
            const Signal& sig = msg.signals[i];
            
            if (sig.startBit < 0) 
            {
                result.invalidSignalDefinitions++;
                result.warnings.push_back("Signal " + sig.name + " has negative start bit.");
            }
            if (sig.length <= 0 || sig.length > 64) 
            {
                result.invalidSignalDefinitions++;
                result.warnings.push_back("Signal " + sig.name + " has invalid length: " + std::to_string(static_cast<long long>(sig.length)));
            }
            // Boundary check, honoring byte order. A Motorola signal spans the
            // bytes of its "sawtooth", not simply [startBit, startBit+length).
            bool fits = true;
            if (sig.length > 0)
            {
                int bytes = msg.dlc * 8;
                if (sig.littleEndian)
                {
                    fits = (sig.startBit + sig.length) <= bytes;
                }
                else
                {
                    int byteIndex = sig.startBit / 8;
                    int firstByteBits = (sig.startBit % 8) + 1;
                    fits = byteIndex < msg.dlc &&
                           (sig.length <= firstByteBits ||
                            byteIndex + 1 + (sig.length - firstByteBits + 7) / 8 <= msg.dlc);
                }
            }
            if (!fits) 
            {
                result.invalidSignalDefinitions++;
                result.warnings.push_back("Signal " + sig.name + " exceeds payload size.");
            }
        }
    }

    if (result.ascUniqueIds > 0) 
    {
        result.idCoveragePercent = (static_cast<double>(result.matchedIds) / result.ascUniqueIds) * 100.0;
    } 
    else 
    {
        result.idCoveragePercent = 0.0;
    }

    if (result.idCoveragePercent < 10.0 && result.ascUniqueIds > 0) {
        result.status = ValidationStatus::REJECT;
        result.compatible = false;
        result.errors.push_back("Very low ID coverage.");
    } 
    else if (result.idCoveragePercent < 80.0 || result.dlcMismatches > 0 || result.invalidSignalDefinitions > 0) {
        result.status = ValidationStatus::WARNING;
        result.warnings.push_back("Partial ID coverage or structural mismatches found.");
    }

    return result;
}

} // namespace candecoder