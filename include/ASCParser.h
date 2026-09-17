#ifndef CANDECODER_ASCPARSER_H
#define CANDECODER_ASCPARSER_H

/////////////////////////////////////////////////////////////////////
//
//  System Header Files Inclusion
//
/////////////////////////////////////////////////////////////////////

#include <istream>
#include <string>
#include <vector>

/////////////////////////////////////////////////////////////////////
//
//  User-Defined Header Files Inclusion
//
/////////////////////////////////////////////////////////////////////

#include "Types.h"

namespace candecoder {

/////////////////////////////////////////////////////////////////////
//
//  Class Name  :       ASCParser
//  Description :       It is used to read CAN frames from an ASC log
//                      one line at a time. The caller drives the
//                      loop, so the whole file is never held in
//                      memory
//  Author :            Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

class ASCParser 
{
    public:
        // Read the next valid data frame from the stream.
        // Returns true when a frame was read, false at end of input.
        // Invalid frame lines are counted and reported through warnings().
        bool readFrame(std::istream& in, CanFrame& frame);

        size_t invalidLineCount() const { return invalidLines_; }
        const std::vector<std::string>& warnings() const { return warnings_; }

    private:
        bool parseFrameLine(const std::string& line, CanFrame& frame);

        size_t invalidLines_ = 0;   // initialized to 0; incremented for every invalid frame line
        std::vector<std::string> warnings_;
};

} // namespace candecoder

#endif