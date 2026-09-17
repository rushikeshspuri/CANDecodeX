/////////////////////////////////////////////////////////////////////
//
//  System Header Files Inclusion
//
/////////////////////////////////////////////////////////////////////

#include <cstdlib>
#include <sstream>

/////////////////////////////////////////////////////////////////////
//
//  User-Defined Header Files Inclusion
//
/////////////////////////////////////////////////////////////////////

#include "DBCParser.h"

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
//  Function Name :     parseUnsigned()
//  Description :       It is used to parse an unsigned decimal
//                      integer from text
//  Input :             Text to parse, reference to hold the result
//  Output :            true if valid unsigned integer, false
//                      otherwise
//  Author :            Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

bool parseUnsigned(const std::string& text, unsigned int& out) 
{
    if (text.empty()) return false;
    char* end = 0;
    unsigned long v = std::strtoul(text.c_str(), &end, 10);
    if (end == text.c_str() || *end != '\0') return false;
    out = static_cast<unsigned int>(v);
    return true;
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

/////////////////////////////////////////////////////////////////////
//
//  Function Name :     parseDouble()
//  Description :       It is used to parse a floating point number
//                      from text
//  Input :             Text to parse, reference to hold the result
//  Output :            true if valid double, false otherwise
//  Author :            Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

bool parseDouble(const std::string& text, double& out) 
{
    if (text.empty()) return false;
    char* end = 0;
    double v = std::strtod(text.c_str(), &end);
    if (end == text.c_str() || *end != '\0') return false;
    out = v;
    return true;
}

// Parse a signed decimal long long (used for SG_MUL_VAL_ selector ranges).
bool parseLongLong(const std::string& text, long long& out) 
{
    if (text.empty()) return false;
    char* end = 0;
    long long v = std::strtoll(text.c_str(), &end, 10);
    if (end == text.c_str() || *end != '\0') return false;
    out = v;
    return true;
}

// True for "M" or "m<digits>" (multiplexer markers in DBC signal lines).
/////////////////////////////////////////////////////////////////////
//
//  Function Name :     isMultiplexerMarker()
//  Description :       It is used to check if text is a DBC
//                      multiplexer marker ("M" or "m<digits>")
//  Input :             Tail text to check
//  Output :            true if a multiplexer marker, false
//                      otherwise
//  Author :            Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

bool isMultiplexerMarker(const std::string& tail) 
{
    if (tail == "M") return true;
    if (tail.size() < 2 || tail[0] != 'm') return false;
    for (size_t i = 1; i < tail.size(); ++i) 
    {
        if (tail[i] < '0' || tail[i] > '9') return false;
    }
    return true;
}

// True for "m<digits>M" (an extended / cascaded multiplexer switch). The
// digits are the selector value (or range start) on the parent switch, and
// the trailing "M" marks this signal as a multiplexer switch itself.
bool isExtendedMultiplexerMarker(const std::string& tail) 
{
    if (tail.size() < 3 || tail[0] != 'm' || tail[tail.size() - 1] != 'M') return false;
    for (size_t i = 1; i + 1 < tail.size(); ++i) 
    {
        if (tail[i] < '0' || tail[i] > '9') return false;
    }
    return true;
}

} // namespace

/////////////////////////////////////////////////////////////////////
//
//  Function Name :     parse()
//  Description :       It is used to parse a DBC stream into
//                      messages and signals
//  Input :             Input stream
//  Output :            true if the stream was read, false if the
//                      stream was invalid
//  Author :            Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

bool DBCParser::parse(std::istream& in) 
{
    if (!in) return false;

    messages_.clear();
    warnings_.clear();
    mulValEntries_.clear();
    currentMessage_ = 0;

    std::string line;
    while (std::getline(in, line)) 
    {
        std::string t = trim(line);
        if (t.empty() || t.compare(0, 2, "//") == 0) continue;

        if (t.compare(0, 4, "BO_ ") == 0) 
        {
            if (!parseMessageLine(t)) 
            {
                warnings_.push_back("Skipped invalid BO_ line: " + t);
            }
        } 
        else if (t.compare(0, 4, "SG_ ") == 0) 
        {
            parseSignalLine(t);
        }
        else if (t.compare(0, 11, "SG_MUL_VAL_") == 0 && t.size() > 11) 
        {
            // SG_MUL_VAL_ <message-id> <multiplexed-signal> <switch> <range list>;
            // (a bare "SG_MUL_VAL_" line is only an NS_ section declaration)
            if (!parseMuxValLine(t)) 
            {
                warnings_.push_back("Skipped invalid SG_MUL_VAL_ line: " + t);
            }
        }
    }

    // Bind multiplexed signals to their parent multiplexer switches using
    // the SG_MUL_VAL_ entries (and DBC implicit rules when absent).
    resolveMultiplexing();
    return true;
}

/////////////////////////////////////////////////////////////////////
//
//  Function Name :     parseMessageLine()
//  Description :       It is used to parse a BO_ line into a new
//                      Message and set it as the current message
//  Input :             Line to parse
//  Output :            true if valid BO_ line, false otherwise
//  Author :            Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

bool DBCParser::parseMessageLine(const std::string& line) 
{
    // Format: BO_ <id> <name>: <dlc> <transmitter>
    std::istringstream iss(line);
    std::string keyword, idText, nameColon, dlcText;
    if (!(iss >> keyword >> idText >> nameColon >> dlcText)) return false;
    if (keyword != "BO_") return false;

    unsigned int id = 0;
    if (!parseUnsigned(idText, id)) return false;

    // Bit 31 marks an extended CAN id in DBC files; clear it for matching.
    id &= 0x1FFFFFFFu;

    if (nameColon.empty() || nameColon[nameColon.size() - 1] != ':') return false;
    std::string name = nameColon.substr(0, nameColon.size() - 1);
    if (name.empty()) return false;

    int dlc = 0;
    if (!parseInt(dlcText, dlc)) return false;
    if (dlc < 0 || dlc > 8) 
    {
        warnings_.push_back("Message '" + name + "' has unusual DLC " + dlcText + "; keeping it");
    }

    Message msg;
    msg.id = id;
    msg.name = name;
    msg.dlc = dlc;

    messages_[id] = msg;
    currentMessage_ = &messages_[id];
    return true;
}

/////////////////////////////////////////////////////////////////////
//
//  Function Name :     parseSignalLine()
//  Description :       It is used to parse an SG_ line into a
//                      Signal and add it to the current message
//  Input :             Line to parse
//  Output :            true if valid SG_ line, false otherwise
//  Author :            Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

bool DBCParser::parseSignalLine(const std::string& line) 
{
    // Format: SG_ <name> : <start>|<len>@<order><sign> (<factor>,<offset>) [<min>|<max>] "<unit>" <receivers>
    // Multiplexed signals look like: SG_ <name> M : ...  or  SG_ <name> m0 : ...
    if (currentMessage_ == 0) 
    {
        warnings_.push_back("SG_ line appears before any BO_ line: " + line);
        return false;
    }

    std::string t = line.substr(4);          // drop "SG_ "
    size_t colon = t.find(':');
    if (colon == std::string::npos) 
    {
        warnings_.push_back("Skipped invalid SG_ line: " + line);
        return false;
    }

    std::string left = trim(t.substr(0, colon));
    std::string right = trim(t.substr(colon + 1));
    if (left.empty() || right.empty()) 
    {
        warnings_.push_back("Skipped invalid SG_ line: " + line);
        return false;
    }

    // Multiplexer markers in the name part:
    //   "Name M"    -> this signal is the (root) multiplexer selector
    //   "Name m3"   -> this signal is active when the selector equals 3
    //   "Name m3M"  -> this signal is BOTH multiplexed (value/range 3..) on a
    //                  parent switch AND is itself a sub multiplexer switch
    bool isMultiplexer = false;
    bool isExtendedMultiplexer = false;
    int multiplexValue = -1;
    std::string signalName = left;
    size_t space = left.find_last_of(" \t");
    if (space != std::string::npos) 
    {
        std::string tail = left.substr(space + 1);
        if (tail == "M") {
            isMultiplexer = true;
            signalName = trim(left.substr(0, space));
        } else if (isExtendedMultiplexerMarker(tail)) {
            isMultiplexer = true;
            isExtendedMultiplexer = true;
            multiplexValue = std::atoi(tail.c_str() + 1);
            signalName = trim(left.substr(0, space));
        } else if (isMultiplexerMarker(tail)) {
            multiplexValue = std::atoi(tail.c_str() + 1);
            signalName = trim(left.substr(0, space));
        }
    }

    // Tokenize the right-hand side.
    std::vector<std::string> tokens;
    std::istringstream iss(right);
    std::string tok;
    while (iss >> tok) tokens.push_back(tok);
    if (tokens.size() < 3) 
    {
        warnings_.push_back("Skipped invalid SG_ line: " + line);
        return false;
    }

    // Token 0: <start>|<length>@<order><sign>   e.g. 0|16@1+
    const std::string& def = tokens[0];
    size_t bar = def.find('|');
    size_t at = def.find('@');
    if (bar == std::string::npos || at == std::string::npos || at <= bar || def.size() < at + 2) 
    {
        warnings_.push_back("Skipped invalid SG_ line: " + line);
        return false;
    }

    Signal sig;
    sig.name = signalName;
    sig.isMultiplexer = isMultiplexer;
    sig.isExtendedMultiplexer = isExtendedMultiplexer;
    sig.multiplexValue = multiplexValue;
    if (!parseInt(def.substr(0, bar), sig.startBit)) 
    {
        warnings_.push_back("Skipped invalid SG_ line: " + line);
        return false;
    }
    if (!parseInt(def.substr(bar + 1, at - bar - 1), sig.length)) 
    {
        warnings_.push_back("Skipped invalid SG_ line: " + line);
        return false;
    }
    char order = def[at + 1];
    char sign = def[def.size() - 1];
    if (order != '0' && order != '1') 
    {
        warnings_.push_back("Skipped invalid SG_ line: " + line);
        return false;
    }
    if (sign != '+' && sign != '-') 
    {
        warnings_.push_back("Skipped invalid SG_ line: " + line);
        return false;
    }
    sig.littleEndian = (order == '1');   // @1 = Intel little-endian, @0 = Motorola big-endian
    sig.isSigned = (sign == '-');

    if (sig.startBit < 0 || sig.length <= 0 || sig.length > 64) 
    {
        warnings_.push_back("Skipped invalid SG_ line: " + line);
        return false;
    }

    // Token 1: (factor,offset)
    const std::string& scale = tokens[1];
    if (scale.size() < 3 || scale[0] != '(' || scale[scale.size() - 1] != ')') 
    {
        warnings_.push_back("Skipped invalid SG_ line: " + line);
        return false;
    }
    std::string inner = scale.substr(1, scale.size() - 2);
    size_t comma = inner.find(',');
    if (comma == std::string::npos) {
        warnings_.push_back("Skipped invalid SG_ line: " + line);
        return false;
    }
    if (!parseDouble(inner.substr(0, comma), sig.factor) ||
        !parseDouble(inner.substr(comma + 1), sig.offset)) 
    {
        warnings_.push_back("Skipped invalid SG_ line: " + line);
        return false;
    }

    // Token 2: [min|max] (optional in some DBC files)
    sig.minimum = 0.0;
    sig.maximum = 0.0;
    const std::string& range = tokens[2];
    if (range.size() >= 3 && range[0] == '[' && range[range.size() - 1] == ']') 
    {
        std::string rinner = range.substr(1, range.size() - 2);
        size_t rbar = rinner.find('|');
        if (rbar != std::string::npos) {
            double mn = 0.0, mx = 0.0;
            if (parseDouble(rinner.substr(0, rbar), mn) &&
                parseDouble(rinner.substr(rbar + 1), mx)) 
            {
                sig.minimum = mn;
                sig.maximum = mx;
            }
        }
    }

    // Token 3: "unit" (optional)
    sig.unit = "";
    if (tokens.size() >= 4) 
    {
        const std::string& unitTok = tokens[3];
        if (unitTok.size() >= 2 && unitTok[0] == '"' && unitTok[unitTok.size() - 1] == '"') 
        {
            sig.unit = unitTok.substr(1, unitTok.size() - 2);
        }
    }

    currentMessage_->signals.push_back(sig);
    return true;
}

///////////////////////////////////////////////////////////////////
//
//  Function Name :     parseMuxValLine()
//  Description :       It is used to parse one SG_MUL_VAL_ line into
//                      a MuxValEntry that binds a multiplexed signal
//                      to its parent switch and selector range(s)
//  Input :             Line to parse
//  Output :            true if valid SG_MUL_VAL_ line, false otherwise
//  Author :            Rushikesh Puri
//
///////////////////////////////////////////////////////////////////

bool DBCParser::parseMuxValLine(const std::string& line) 
{
    // Format: SG_MUL_VAL_ <canid> <multiplexed-signal> <switch> <ranges>;
    //   ranges       := <range> [ ',' <range> ]*
    //   range        := <min>-<max>  |  <single>
    std::istringstream iss(line);
    std::string keyword, idText, sigName, switchName;
    if (!(iss >> keyword >> idText >> sigName >> switchName)) return false;
    if (keyword != "SG_MUL_VAL_") return false;

    unsigned int canId = 0;
    if (!parseUnsigned(idText, canId)) return false;
    canId &= 0x1FFFFFFFu;

    std::string rangesText;
    iss >> rangesText;
    if (rangesText.empty()) return false;
    if (!rangesText.empty() && rangesText[rangesText.size() - 1] == ';') 
    {
        rangesText.erase(rangesText.size() - 1);
    }

    MuxValEntry entry;
    entry.canId = canId;
    entry.signalName = sigName;
    entry.switchName = switchName;

    std::istringstream rss(rangesText);
    std::string piece;
    while (std::getline(rss, piece, ',')) 
    {
        piece = trim(piece);
        if (piece.empty()) continue;
        size_t dash = piece.find('-');
        long long lo = 0, hi = 0;
        if (dash == std::string::npos) 
        {
            if (!parseLongLong(piece, lo)) return false;
            hi = lo;
        } 
        else 
        {
            if (!parseLongLong(piece.substr(0, dash), lo)) return false;
            if (!parseLongLong(piece.substr(dash + 1), hi)) return false;
        }
        entry.ranges.push_back(std::make_pair(lo, hi));
    }
    if (entry.ranges.empty()) return false;

    mulValEntries_.push_back(entry);
    return true;
}

///////////////////////////////////////////////////////////////////
//
//  Function Name :     resolveMultiplexing()
//  Description :       It is used to bind every multiplexed signal to
//                      the parent switch that selects it and to the
//                      selector values (ranges) that activate it.
//                      SG_MUL_VAL_ entries take precedence; when a
//                      signal has no SG_MUL_VAL_ entry the standard
//                      DBC implicit rules are used:
//                        - the "M" signal is the root switch
//                        - an "m<N>M" signal is a sub switch; every
//                          later "m<V>" with V >= N belongs to it
//                        - other "m<V>" signals belong to the root
//                          switch
//  Author :            Rushikesh Puri
//
///////////////////////////////////////////////////////////////////

void DBCParser::resolveMultiplexing() 
{
    for (std::map<unsigned int, Message>::iterator mi = messages_.begin();
         mi != messages_.end(); ++mi) 
    {
        Message& msg = mi->second;
        Signal* rootSwitch = 0;
        Signal* extendedSwitch = 0;

        // Pass 1: walk signals in declaration order and apply the implicit
        // DBC fallback bindings.
        for (size_t i = 0; i < msg.signals.size(); ++i) 
        {
            Signal& sig = msg.signals[i];
            if (sig.isMultiplexer && !sig.isExtendedMultiplexer) 
            {
                // Plain "M" root switch: always active, no parent.
                rootSwitch = &sig;
                sig.muxSwitchName = "";
                sig.muxRanges.clear();
            }
            else if (sig.isMultiplexer && sig.isExtendedMultiplexer) 
            {
                // "m<N>M": sub switch. Unless SG_MUL_VAL_ says otherwise it
                // belongs to the nearest preceding sub switch whose start is
                // <= N, else to the root switch. Its default activation range
                // is [N, 255].
                Signal* parent = 0;
                if (extendedSwitch != 0 && sig.multiplexValue >= extendedSwitch->multiplexValue) 
                {
                    parent = extendedSwitch;
                } 
                else if (rootSwitch != 0) 
                {
                    parent = rootSwitch;
                }
                sig.muxSwitchName = parent ? parent->name : "";
                sig.muxRanges.clear();
                sig.muxRanges.push_back(std::make_pair(
                    static_cast<long long>(sig.multiplexValue), 255LL));
                extendedSwitch = &sig;
            }
            else if (sig.multiplexValue >= 0) 
            {
                // Plain "m<V>": belongs to the nearest preceding sub switch if
                // V is inside its range, otherwise to the root switch.
                Signal* parent = 0;
                if (extendedSwitch != 0 &&
                    sig.multiplexValue >= extendedSwitch->multiplexValue) 
                {
                    parent = extendedSwitch;
                } 
                else if (rootSwitch != 0) 
                {
                    parent = rootSwitch;
                }
                sig.muxSwitchName = parent ? parent->name : "";
                sig.muxRanges.clear();
                sig.muxRanges.push_back(std::make_pair(
                    static_cast<long long>(sig.multiplexValue),
                    static_cast<long long>(sig.multiplexValue)));
            }
            else 
            {
                // Plain always-active signal.
                sig.muxSwitchName = "";
                sig.muxRanges.clear();
            }
        }

        // Pass 2: apply SG_MUL_VAL_ overrides (they are authoritative).
        for (size_t e = 0; e < mulValEntries_.size(); ++e) 
        {
            const MuxValEntry& entry = mulValEntries_[e];
            if (entry.canId != msg.id) continue;
            for (size_t i = 0; i < msg.signals.size(); ++i) 
            {
                Signal& sig = msg.signals[i];
                if (sig.name != entry.signalName) continue;
                sig.muxSwitchName = entry.switchName;
                sig.muxRanges = entry.ranges;
                break;
            }
        }
    }
}

/////////////////////////////////////////////////////////////////////
//
//  Function Name :     findMessage()
//  Description :       It is used to look up a Message by its CAN
//                      id
//  Input :             CAN id to find
//  Output :            Pointer to the Message, or null if not found
//  Author :            Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

const Message* DBCParser::findMessage(unsigned int id) const 
{
    std::map<unsigned int, Message>::const_iterator it = messages_.find(id);
    if (it == messages_.end()) return 0;
    return &it->second;
}

} // namespace candecoder