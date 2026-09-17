/////////////////////////////////////////////////////////////////////
//
//  System Header Files Inclusion
//
/////////////////////////////////////////////////////////////////////

#include <cstdlib>
#include <cctype>
#include <sstream>

/////////////////////////////////////////////////////////////////////
//
//  User-Defined Header Files Inclusion
//
/////////////////////////////////////////////////////////////////////

#include "ASCParser.h"

namespace candecoder {

namespace {

/////////////////////////////////////////////////////////////////////
//
//  Function Name :     trim()
//  Description :       It is used to remove leading and trailing
//                      whitespace from a string
//  Input :             String to trim
//  Output :            Trimmed string
//  Author :            Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

std::string trim(const std::string& s) 
{
    size_t first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    size_t last = s.find_last_not_of(" \t\r\n");
    return s.substr(first, last - first + 1);
}

/////////////////////////////////////////////////////////////////////
//
//  Function Name :     parseInt()
//  Description :       It is used to parse a decimal integer from
//                      text
//  Input :             Text to parse, reference to hold the result
//  Output :            true if valid integer, false otherwise
//  Author :            Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

bool parseInt(const std::string& text, int& out) 
{
    if (text.empty()) return false;
    char* end = 0;
    long v = std::strtol(text.c_str(), &end, 10);
    if (end == text.c_str() || *end != '\0') return false;
    out = static_cast<int>(v);
    return true;
}

// True when the text is a valid decimal number (used for timestamps and channels).
/////////////////////////////////////////////////////////////////////
//
//  Function Name :     isNumber()
//  Description :       It is used to check if text is a valid
//                      decimal number
//  Input :             Text to check
//  Output :            true if valid number, false otherwise
//  Author :            Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

bool isNumber(const std::string& text) 
{
    if (text.empty()) return false;
    char* end = 0;
    std::strtod(text.c_str(), &end);
    return end != text.c_str() && *end == '\0';
}

// Case-insensitive string equality (used for the Rx/Tx direction token).
bool iequals(const std::string& a, const std::string& b) 
{
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) 
    {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i]))) return false;
    }
    return true;
}

} // namespace

/////////////////////////////////////////////////////////////////////
//
//  Function Name :     readFrame()
//  Description :       It is used to read the next valid CAN frame
//                      line from the ASC stream
//  Input :             Input stream, reference to hold the parsed
//                      frame
//  Output :            true if a frame was read, false if stream
//                      ended
//  Author :            Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

bool ASCParser::readFrame(std::istream& in, CanFrame& frame) 
{
    std::string line;
    while (std::getline(in, line)) 
    {
        std::string t = trim(line);
        if (t.empty() || t.compare(0, 2, "//") == 0) continue;

        // Frame lines start with a numeric timestamp and channel. Header lines
        // such as "date ...", "Begin Triggerblock ...", "0.000000 Start of
        // measurement" are silently skipped.
        std::istringstream iss(t);
        std::string first, second;
        iss >> first >> second;
        if (!isNumber(first) || !isNumber(second)) continue;

        if (parseFrameLine(t, frame)) 
        {
            return true;
        }
        invalidLines_++;
        warnings_.push_back("Invalid ASC frame skipped: " + t);
    }
    return false;
}

/////////////////////////////////////////////////////////////////////
//
//  Function Name :     parseFrameLine()
//  Description :       It is used to parse a single ASC data-frame
//                      line into a CanFrame
//  Input :             Line to parse, reference to hold the parsed
//                      frame
//  Output :            true if valid data frame, false otherwise
//  Author :            Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

bool ASCParser::parseFrameLine(const std::string& line, CanFrame& frame) 
{
    // Typical Vector ASC data frame:
    //   <timestamp> <channel> <id> <Rx|Tx> d <dlc> <byte0> <byte1> ...
    // Example:
    //   0.001000 1 100 Rx d 8 E8 03 88 13 4E 01 00 00
    std::istringstream iss(line);
    std::string ts, channel, idText, dir, type, dlcText;
    if (!(iss >> ts >> channel >> idText >> dir >> type >> dlcText)) return false;

    if (!isNumber(ts) || !isNumber(channel)) return false;

    // CAN id is hexadecimal; a trailing 'x' marks an extended frame in some logs.
    std::string idClean = idText;
    if (!idClean.empty() && (idClean[idClean.size() - 1] == 'x' || idClean[idClean.size() - 1] == 'X')) 
    {
        idClean.erase(idClean.size() - 1);
    }
    char* end = 0;
    unsigned long idVal = std::strtoul(idClean.c_str(), &end, 16);
    if (end == idClean.c_str() || *end != '\0') return false;

    if (!iequals(dir, "Rx") && !iequals(dir, "Tx")) return false;
    if (type != "d") return false;   // only data frames are decoded in this POC

    int dlc = 0;
    if (!parseInt(dlcText, dlc)) return false;
    if (dlc < 0 || dlc > 8) return false;

    std::vector<unsigned char> data;
    for (int i = 0; i < dlc; ++i) 
    {
        std::string byteText;
        if (!(iss >> byteText)) return false;
        if (byteText.size() != 2) return false;
        char* endByte = 0;
        unsigned long b = std::strtoul(byteText.c_str(), &endByte, 16);
        if (endByte == byteText.c_str() || *endByte != '\0') return false;
        data.push_back(static_cast<unsigned char>(b));
    }

    frame.timestamp = ts;
    frame.id = static_cast<unsigned int>(idVal);
    frame.direction = dir;
    frame.dlc = dlc;
    frame.data = data;
    return true;
}

} // namespace candecoder