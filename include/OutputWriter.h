#ifndef CANDECODER_OUTPUTWRITER_H
#define CANDECODER_OUTPUTWRITER_H

/////////////////////////////////////////////////////////////////////
//
//  System Header Files Inclusion
//
/////////////////////////////////////////////////////////////////////

#include <ostream>
#include <string>

/////////////////////////////////////////////////////////////////////
//
//  User-Defined Header Files Inclusion
//
/////////////////////////////////////////////////////////////////////

#include "Types.h"

namespace candecoder {

/////////////////////////////////////////////////////////////////////
//
//  Class Name  :       OutputWriter
//  Description :       It is used to write decoded signal values as
//                      CSV rows to an output stream
//  Author :            Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

class OutputWriter 
{
    public:
        explicit OutputWriter(std::ostream& out);

        void writeHeader();
        void writeRow(const CanFrame& frame, const std::string& messageName,
                    const DecodedSignal& signal);
        void flush();

    private:
        std::ostream& out_;
};

} // namespace candecoder

#endif