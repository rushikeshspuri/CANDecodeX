import os
import sys

# This generator created the original POC sources. The shipped tree is
# newer than the copies embedded below (it adds the web UI server and
# cascaded multiplexing), so by default we never overwrite existing
# files - doing so would silently downgrade the project. Pass --force
# to regenerate from the embedded snapshots.

force = "--force" in sys.argv


def write_if_missing(path, content):
    if os.path.exists(path) and not force:
        print("SKIP (exists; use --force to overwrite): " + path)
        return
    with open(path, "w") as f:
        f.write(content)


types_h = """#ifndef CANDECODER_TYPES_H
#define CANDECODER_TYPES_H

#include <string>
#include <vector>
#include <map>
#include <cstddef>

namespace candecoder {

// One signal definition parsed from a DBC "SG_" line.
struct Signal {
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
    bool isMultiplexer;   // true for the "M" selector signal
    int multiplexValue;   // -1 = not multiplexed, otherwise the m<N> value
};

// One message definition parsed from a DBC "BO_" line.
struct Message {
    unsigned int id;
    std::string name;
    int dlc;
    std::vector<Signal> signals;
};

// One CAN frame parsed from an ASC line.
struct CanFrame {
    std::string timestamp;             // timestamp text as it appears in the ASC
    unsigned int id;                   // CAN identifier
    std::string direction;             // "Rx" or "Tx" if present
    int dlc;                           // data length code
    std::vector<unsigned char> data;   // raw data bytes
};

// One decoded signal value.
struct DecodedSignal {
    std::string name;
    long long rawValue;      // raw integer after bit extraction
    double physicalValue;    // raw * factor + offset
    std::string unit;
};

struct CanStatistics {
    size_t totalFrames;
    size_t invalidFrames;
    size_t uniqueIds;
    std::map<int, size_t> dlcCounts; // counts of each DLC seen for this ID
    CanStatistics() : totalFrames(0), invalidFrames(0), uniqueIds(0) {}
};

} // namespace candecoder

#endif
"""

validation_types_h = """#ifndef CANDECODER_VALIDATIONTYPES_H
#define CANDECODER_VALIDATIONTYPES_H

#include <string>
#include <vector>
#include <cstddef>

namespace candecoder {

enum class ValidationStatus {
    PASS,
    WARNING,
    REJECT
};

struct CompatibilityResult {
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
"""

validator_h = """#ifndef CANDECODER_COMPATIBILITYVALIDATOR_H
#define CANDECODER_COMPATIBILITYVALIDATOR_H

#include "ValidationTypes.h"
#include "DBCParser.h"
#include <map>
#include <string>

namespace candecoder {

class CompatibilityValidator {
public:
    static CompatibilityResult validate(
        const DBCParser& dbc,
        const std::map<unsigned int, CanStatistics>& ascStatistics);
        
    static std::string statusToString(ValidationStatus status);
};

} // namespace candecoder

#endif
"""

validator_cpp = """#include "CompatibilityValidator.h"
#include <sstream>
#include <iostream>

namespace candecoder {

std::string CompatibilityValidator::statusToString(ValidationStatus status) {
    switch (status) {
        case ValidationStatus::PASS: return "PASS";
        case ValidationStatus::WARNING: return "WARNING";
        case ValidationStatus::REJECT: return "REJECT";
        default: return "UNKNOWN";
    }
}

CompatibilityResult CompatibilityValidator::validate(
    const DBCParser& dbc,
    const std::map<unsigned int, CanStatistics>& ascStatistics) {
    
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

    for (std::map<unsigned int, CanStatistics>::const_iterator it = ascStatistics.begin(); it != ascStatistics.end(); ++it) {
        unsigned int id = it->first;
        const CanStatistics& stats = it->second;
        
        const Message* msg = dbc.findMessage(id);
        if (msg) {
            result.matchedIds++;
            
            // Check DLC mismatches
            for (std::map<int, size_t>::const_iterator dlcIt = stats.dlcCounts.begin(); dlcIt != stats.dlcCounts.end(); ++dlcIt) {
                if (dlcIt->first != msg->dlc) {
                    result.dlcMismatches++;
                }
            }
        } else {
            result.unknownIds++;
        }
    }
    
    // Check for invalid signal definitions in DBC
    const std::map<unsigned int, Message>& messages = dbc.messages();
    for (std::map<unsigned int, Message>::const_iterator it = messages.begin(); it != messages.end(); ++it) {
        const Message& msg = it->second;
        for (size_t i = 0; i < msg.signals.size(); ++i) {
            const Signal& sig = msg.signals[i];
            
            if (sig.startBit < 0) {
                result.invalidSignalDefinitions++;
                result.warnings.push_back("Signal " + sig.name + " has negative start bit.");
            }
            if (sig.length <= 0 || sig.length > 64) {
                result.invalidSignalDefinitions++;
                result.warnings.push_back("Signal " + sig.name + " has invalid length: " + std::to_string(static_cast<long long>(sig.length)));
            }
            // Basic boundary check
            int lastBit = sig.startBit + sig.length - 1;
            if (lastBit >= msg.dlc * 8) {
                result.invalidSignalDefinitions++;
                result.warnings.push_back("Signal " + sig.name + " exceeds payload size.");
            }
        }
    }

    if (result.ascUniqueIds > 0) {
        result.idCoveragePercent = (static_cast<double>(result.matchedIds) / result.ascUniqueIds) * 100.0;
    } else {
        result.idCoveragePercent = 0.0;
    }

    if (result.idCoveragePercent < 10.0 && result.ascUniqueIds > 0) {
        result.status = ValidationStatus::REJECT;
        result.compatible = false;
        result.errors.push_back("Very low ID coverage.");
    } else if (result.idCoveragePercent < 80.0 || result.dlcMismatches > 0 || result.invalidSignalDefinitions > 0) {
        result.status = ValidationStatus::WARNING;
        result.warnings.push_back("Partial ID coverage or structural mismatches found.");
    }

    return result;
}

} // namespace candecoder
"""

main_cpp = """#include "ASCParser.h"
#include "DBCParser.h"
#include "Decoder.h"
#include "OutputWriter.h"
#include "CompatibilityValidator.h"

#include <cstddef>
#include <fstream>
#include <iostream>
#include <string>
#include <map>
#include <cstring>

using namespace candecoder;

namespace {

void printUsage(const char* program) {
    std::cerr << "Usage: " << program << " [--validate] <dbc-file> <asc-file> [<output-csv>]\\n"
              << "Example: " << program << " examples/sample.dbc examples/sample.asc output.csv\\n";
}

} // namespace

int main(int argc, char* argv[]) {
    if (argc < 3 || argc > 5) {
        printUsage(argv[0]);
        return 1;
    }

    bool validateOnly = false;
    int argOffset = 1;

    if (std::strcmp(argv[1], "--validate") == 0) {
        validateOnly = true;
        argOffset = 2;
    }

    if (argc - argOffset < 2) {
        printUsage(argv[0]);
        return 1;
    }

    const char* dbcPath = argv[argOffset];
    const char* ascPath = argv[argOffset + 1];
    const char* outPath = (argc - argOffset >= 3) ? argv[argOffset + 2] : "output.csv";

    // 1. Open and parse the DBC file.
    std::ifstream dbcFile(dbcPath);
    if (!dbcFile.is_open()) {
        std::cerr << "ERROR: cannot open DBC file: " << dbcPath << "\\n";
        return 2;
    }
    DBCParser dbcParser;
    if (!dbcParser.parse(dbcFile)) {
        std::cerr << "ERROR: failed to read DBC file: " << dbcPath << "\\n";
        return 2;
    }
    for (size_t i = 0; i < dbcParser.warnings().size(); ++i) {
        std::cerr << "DBC WARNING: " << dbcParser.warnings()[i] << "\\n";
    }
    std::cout << "DBC parsed successfully\\n";

    // 2. Open the ASC file.
    std::ifstream ascFile(ascPath);
    if (!ascFile.is_open()) {
        std::cerr << "ERROR: cannot open ASC file: " << ascPath << "\\n";
        return 2;
    }
    
    std::map<unsigned int, CanStatistics> ascStats;
    ASCParser ascParser;
    CanFrame frame;
    size_t invalidLines = 0;
    
    while (ascParser.readFrame(ascFile, frame)) {
        CanStatistics& s = ascStats[frame.id];
        s.totalFrames++;
        s.dlcCounts[frame.dlc]++;
    }
    invalidLines = ascParser.invalidLineCount();
    
    std::cout << "ASC validation completed\\n\\n";
    
    // 3. Compatibility validation
    CompatibilityResult res = CompatibilityValidator::validate(dbcParser, ascStats);
    
    std::cout << "DBC/ASC Compatibility\\n";
    std::cout << "----------------------------------------\\n";
    std::cout << "ASC unique CAN IDs : " << res.ascUniqueIds << "\\n";
    std::cout << "DBC message IDs    : " << res.dbcMessageIds << "\\n";
    std::cout << "Matched CAN IDs    : " << res.matchedIds << "\\n";
    std::cout << "Unknown CAN IDs    : " << res.unknownIds << "\\n";
    std::cout << "ID Coverage        : " << res.idCoveragePercent << "%\\n";
    std::cout << "DLC mismatches     : " << res.dlcMismatches << "\\n";
    std::cout << "Invalid signals    : " << res.invalidSignalDefinitions << "\\n";
    std::cout << "Range warnings     : " << res.rangeWarnings << "\\n\\n";
    
    std::cout << "Status             : " << CompatibilityValidator::statusToString(res.status) << "\\n\\n";
    
    if (res.status == ValidationStatus::REJECT) {
        std::cout << "ERROR: Supplied DBC is likely incompatible with the ASC data.\\n";
        std::cout << "Decoding was not started.\\n";
        return 3;
    } else if (res.status == ValidationStatus::WARNING) {
        std::cout << "WARNING: CAN IDs match, but decoded values show suspicious behavior.\\n";
        std::cout << "DBC correctness cannot be proven from raw CAN data alone.\\n\\n";
    }
    
    if (validateOnly) {
        return 0;
    }

    // 4. Open Output and Reopen ASC file.
    ascFile.clear();
    ascFile.seekg(0);
    
    std::ofstream csvFile(outPath);
    if (!csvFile.is_open()) {
        std::cerr << "ERROR: cannot open output file: " << outPath << "\\n";
        return 2;
    }

    OutputWriter writer(csvFile);
    writer.writeHeader();

    size_t framesProcessed = 0;
    size_t framesDecoded = 0;
    size_t signalsDecoded = 0;
    size_t unknownIds = 0;
    size_t skippedSignals = 0;

    std::cout << "Decoding...\\n";

    while (ascParser.readFrame(ascFile, frame)) {
        ++framesProcessed;

        const Message* msg = dbcParser.findMessage(frame.id);
        if (msg == 0) {
            ++unknownIds;
            continue;
        }

        DecodeResult result = Decoder::decodeMessage(*msg, frame.data);
        for (size_t i = 0; i < result.warnings.size(); ++i) {
            ++skippedSignals;
        }
        for (size_t i = 0; i < result.signals.size(); ++i) {
            writer.writeRow(frame, msg->name, result.signals[i]);
            ++signalsDecoded;
        }
        ++framesDecoded;
    }
    writer.flush();

    std::cout << "Frames processed   : " << framesProcessed << "\\n";
    std::cout << "Frames decoded     : " << framesDecoded << "\\n";
    std::cout << "Signals decoded    : " << signalsDecoded << "\\n";
    std::cout << "Output written to  : " << outPath << "\\n";

    return 0;
}
"""

write_if_missing("include/Types.h", types_h)
write_if_missing("include/ValidationTypes.h", validation_types_h)
write_if_missing("include/CompatibilityValidator.h", validator_h)
write_if_missing("src/CompatibilityValidator.cpp", validator_cpp)
write_if_missing("src/main.cpp", main_cpp)

# update CMakeLists.txt
cmake = """cmake_minimum_required(VERSION 3.10)
project(can_decoder)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED True)

include_directories(include)

add_executable(can_decoder
    src/DBCParser.cpp
    src/ASCParser.cpp
    src/Decoder.cpp
    src/OutputWriter.cpp
    src/CompatibilityValidator.cpp
    src/main.cpp
)

enable_testing()
add_executable(test_decoder
    src/DBCParser.cpp
    src/ASCParser.cpp
    src/Decoder.cpp
    src/OutputWriter.cpp
    src/CompatibilityValidator.cpp
    tests/test_decoder.cpp
)
add_test(NAME DecoderTest COMMAND test_decoder)
"""
write_if_missing("CMakeLists.txt", cmake)

