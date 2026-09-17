/////////////////////////////////////////////////////////////////////
//
//  System Header Files Inclusion
//
/////////////////////////////////////////////////////////////////////

#include <iomanip>
#include <sstream>

/////////////////////////////////////////////////////////////////////
//
//  User-Defined Header Files Inclusion
//
/////////////////////////////////////////////////////////////////////

#include "OutputWriter.h"

namespace candecoder {

namespace {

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
//  Function Name :     OutputWriter() [Constructor]
//  Description :       It is used to initialise the object of
//                      OutputWriter class with the output stream
//  Input :             Output stream reference
//  Output :            None
//  Author :            Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

OutputWriter::OutputWriter(std::ostream& out) : out_(out) {}

/////////////////////////////////////////////////////////////////////
//
//  Function Name :     writeHeader()
//  Description :       It is used to write the CSV header row
//  Input :             None
//  Output :            None
//  Author :            Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

void OutputWriter::writeHeader() 
{
    out_ << "Timestamp,CAN_ID,Message,Signal,RawValue,DecodedValue,Unit\n";
}

/////////////////////////////////////////////////////////////////////
//
//  Function Name :     writeRow()
//  Description :       It is used to write one decoded signal as a
//                      CSV row
//  Input :             CAN frame, message name, decoded signal
//  Output :            None
//  Author :            Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

void OutputWriter::writeRow(const CanFrame& frame, const std::string& messageName,
                            const DecodedSignal& signal) 
{
    out_ << frame.timestamp << ","
         << toHex(frame.id) << ","
         << messageName << ","
         << signal.name << ",";
    if (signal.isSigned) out_ << signal.rawValue;
    else out_ << signal.rawUnsignedValue;
    out_ << ","
         << std::fixed << std::setprecision(2) << signal.physicalValue << ","
         << signal.unit << "\n";
}

/////////////////////////////////////////////////////////////////////
//
//  Function Name :     flush()
//  Description :       It is used to flush the output stream
//  Input :             None
//  Output :            None
//  Author :            Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

void OutputWriter::flush() { out_.flush(); }

} // namespace candecoder