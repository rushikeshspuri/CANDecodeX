#ifndef CANDECODER_DBCPARSER_H
#define CANDECODER_DBCPARSER_H

/////////////////////////////////////////////////////////////////////
//
//  System Header Files Inclusion
//
/////////////////////////////////////////////////////////////////////

#include <istream>
#include <map>
#include <string>
#include <vector>

/////////////////////////////////////////////////////////////////////
//
//  User-Defined Header Files Inclusion
//
/////////////////////////////////////////////////////////////////////

#include "Types.h"

namespace candecoder {

////////////////////////////////////////////////////////////////
////
////  Class Name  :       DBCParser
////  Description :       It is used to read a DBC file and store its
////                      message/signal definitions in memory. Only
////                      BO_ and SG_ sections are parsed; other DBC
////                      sections are ignored
////  Author :            Rushikesh Puri
////
//////////////////////////////////////////////////////////////////

class DBCParser 
{
    public:
        bool parse(std::istream& in);
        const Message* findMessage(unsigned int id) const;
        const std::map<unsigned int, Message>& messages() const { return messages_; }
        const std::vector<std::string>& warnings() const { return warnings_; }

    private:
        bool parseMessageLine(const std::string& line);
        bool parseSignalLine(const std::string& line);
        bool parseMuxValLine(const std::string& line);
        void resolveMultiplexing();

        std::map<unsigned int, Message> messages_;
        Message* currentMessage_;          // message that the next SG_ line belongs to
        std::vector<std::string> warnings_;

        // SG_MUL_VAL_ entries collected during line parsing. Each entry
        // binds one multiplexed signal to its parent switch and the
        // (inclusive, possibly multi-range) selector values that activate it.
        struct MuxValEntry {
            unsigned int canId;
            std::string signalName;
            std::string switchName;
            std::vector<std::pair<long long, long long>> ranges;
        };
        std::vector<MuxValEntry> mulValEntries_;
};

} // namespace candecoder

#endif