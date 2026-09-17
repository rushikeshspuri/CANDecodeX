#ifndef CANDECODER_COMPATIBILITYVALIDATOR_H
#define CANDECODER_COMPATIBILITYVALIDATOR_H

/////////////////////////////////////////////////////////////////////
//
//  System Header Files Inclusion
//
/////////////////////////////////////////////////////////////////////

#include <map>
#include <string>

/////////////////////////////////////////////////////////////////////
//
//  User-Defined Header Files Inclusion
//
/////////////////////////////////////////////////////////////////////

#include "ValidationTypes.h"
#include "DBCParser.h"

namespace candecoder {

/////////////////////////////////////////////////////////////////////
//
//  Class Name  :       CompatibilityValidator
//  Description :       It is used to check whether a parsed DBC's
//                      message definitions are compatible with the
//                      CAN IDs and DLCs seen in an ASC log
//  Author :            Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

class CompatibilityValidator 
{
    public:
        static CompatibilityResult validate(
            const DBCParser& dbc,
            const std::map<unsigned int, CanStatistics>& ascStatistics);
            
        static std::string statusToString(ValidationStatus status);
};

} // namespace candecoder

#endif