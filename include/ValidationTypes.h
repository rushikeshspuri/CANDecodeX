#ifndef CANDECODER_VALIDATIONTYPES_H
#define CANDECODER_VALIDATIONTYPES_H

/////////////////////////////////////////////////////////////////////
//
//  System Header Files Inclusion
//
/////////////////////////////////////////////////////////////////////

#include <string>
#include <vector>
#include <cstddef>

namespace candecoder {

/////////////////////////////////////////////////////////////////////
//
//  Enum Name   :       ValidationStatus
//  Description :       It is used to represent the outcome of a
//                      DBC/ASC compatibility check
//  Author :            Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

enum class ValidationStatus 
{
    PASS,
    WARNING,
    REJECT
};

/////////////////////////////////////////////////////////////////////
//
//  Struct Name :       CompatibilityResult
//  Description :       It is used to hold the outcome and details of
//                      a DBC/ASC compatibility check
//  Author :            Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

struct CompatibilityResult 
{
    bool compatible;
    ValidationStatus status;
    double idCoveragePercent;
    size_t ascUniqueIds;
    size_t dbcMessageIds;
    size_t matchedIds;
    size_t unknownIds;
    size_t dlcMismatches;
    size_t invalidSignalDefinitions;
    size_t rangeWarnings;
    std::vector<std::string> warnings;
    std::vector<std::string> errors;
};

} // namespace candecoder

#endif