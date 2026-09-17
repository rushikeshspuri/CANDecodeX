/////////////////////////////////////////////////////////////////////
//
//  CAN decoder POC - main entry point.
//
//  Usage: can_decoder [--validate] <dbc-file> <asc-file> [<output-csv>]
//
//  Flow: parse DBC -> stream ASC frame by frame to gather per-ID
//  statistics -> run DBC/ASC compatibility validation -> (if not
//  --validate) stream the ASC file again -> match CAN ID -> decode
//  signals using DBC definitions -> write CSV -> print summary.
//
/////////////////////////////////////////////////////////////////////

/////////////////////////////////////////////////////////////////////
//
//  User-Defined Header Files Inclusion
//
/////////////////////////////////////////////////////////////////////

#include "ASCParser.h"
#include "DBCParser.h"
#include "Decoder.h"
#include "OutputWriter.h"
#include "CompatibilityValidator.h"

/////////////////////////////////////////////////////////////////////
//
//  System Header Files Inclusion
//
/////////////////////////////////////////////////////////////////////

#include <cstddef>
#include <fstream>
#include <iostream>
#include <string>
#include <map>
#include <cstring>

using namespace candecoder;

namespace {

/////////////////////////////////////////////////////////////////////
//
//  Function Name :     printUsage()
//  Description :       It is used to print command-line usage
//                      information
//  Input :             Program name
//  Output :            None
//  Author :            Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

void printUsage(const char* program) 
{
    std::cerr << "Usage: " << program << " [--validate] <dbc-file> <asc-file> [<output-csv>]\n"
              << "Example: " << program << " examples/sample.dbc examples/sample.asc output.csv\n";
}

} // namespace

/////////////////////////////////////////////////////////////////////
//
//  Function Name :     main()
//  Description :       It is used to parse a DBC file, validate its
//                      compatibility against an ASC log, and (unless
//                      --validate is given) decode the log and write
//                      the results to CSV
//  Input :             Command-line arguments (optional --validate,
//                      dbc-file, asc-file, optional output-csv)
//  Output :            0 on success, non-zero on error or rejected
//                      validation
//  Author :            Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

int main(int argc, char* argv[]) 
{
    if (argc < 3 || argc > 5) 
    {
        printUsage(argv[0]);
        return 1;
    }

    bool validateOnly = false;
    int argOffset = 1;

    if (std::strcmp(argv[1], "--validate") == 0) 
    {
        validateOnly = true;
        argOffset = 2;
    }

    if (argc - argOffset < 2) 
    {
        printUsage(argv[0]);
        return 1;
    }

    const char* dbcPath = argv[argOffset];
    const char* ascPath = argv[argOffset + 1];
    const char* outPath = (argc - argOffset >= 3) ? argv[argOffset + 2] : "output.csv";

    // 1. Open and parse the DBC file.
    std::ifstream dbcFile(dbcPath);
    if (!dbcFile.is_open()) 
    {
        std::cerr << "ERROR: cannot open DBC file: " << dbcPath << "\n";
        return 2;
    }
    DBCParser dbcParser;
    if (!dbcParser.parse(dbcFile)) 
    {
        std::cerr << "ERROR: failed to read DBC file: " << dbcPath << "\n";
        return 2;
    }
    for (size_t i = 0; i < dbcParser.warnings().size(); ++i) 
    {
        std::cerr << "DBC WARNING: " << dbcParser.warnings()[i] << "\n";
    }
    std::cout << "DBC parsed successfully\n";

    // 2. Open the ASC file.
    std::ifstream ascFile(ascPath);
    if (!ascFile.is_open()) 
    {
        std::cerr << "ERROR: cannot open ASC file: " << ascPath << "\n";
        return 2;
    }
    
    std::map<unsigned int, CanStatistics> ascStats;
    ASCParser ascParser;
    CanFrame frame;
    size_t invalidLines = 0;
    
    while (ascParser.readFrame(ascFile, frame)) 
    {
        CanStatistics& s = ascStats[frame.id];
        s.totalFrames++;
        s.dlcCounts[frame.dlc]++;   // Count the number of frames with each DLC
    }
    invalidLines = ascParser.invalidLineCount();
    
    std::cout << "ASC validation completed\n\n";
    
    // 3. Compatibility validation
    CompatibilityResult res = CompatibilityValidator::validate(dbcParser, ascStats);
    
    std::cout << "DBC/ASC Compatibility\n";
    std::cout << "----------------------------------------\n";
    std::cout << "ASC unique CAN IDs : " << res.ascUniqueIds << "\n";
    std::cout << "DBC message IDs    : " << res.dbcMessageIds << "\n";
    std::cout << "Matched CAN IDs    : " << res.matchedIds << "\n";
    std::cout << "Unknown CAN IDs    : " << res.unknownIds << "\n";
    std::cout << "ID Coverage        : " << res.idCoveragePercent << "%\n";
    std::cout << "DLC mismatches     : " << res.dlcMismatches << "\n";
    std::cout << "Invalid signals    : " << res.invalidSignalDefinitions << "\n";
    std::cout << "Range warnings     : " << res.rangeWarnings << "\n\n";
    
    std::cout << "Status             : " << CompatibilityValidator::statusToString(res.status) << "\n\n";
    
    if (res.status == ValidationStatus::REJECT) 
    {
        std::cout << "ERROR: Supplied DBC is likely incompatible with the ASC data.\n";
        std::cout << "Decoding was not started.\n";
        return 3;
    } 
    else if (res.status == ValidationStatus::WARNING) 
    {
        std::cout << "WARNING: DBC/ASC compatibility needs review.\n";

        if (res.unknownIds > 0)
        {
            std::cout << "Reason: " << res.unknownIds
                    << " ASC CAN ID(s) are not defined in the supplied DBC.\n";
        }

        if (res.dlcMismatches > 0)
        {
            std::cout << "Reason: " << res.dlcMismatches
                    << " DLC mismatch(es) were detected.\n";
        }

        if (res.invalidSignalDefinitions > 0)
        {
            std::cout << "Reason: " << res.invalidSignalDefinitions
                    << " invalid signal definition(s) were detected.\n";
        }

        std::cout << "\n";
    }
    
    if (validateOnly) 
    {
        return 0;
    }

    // 4. Open Output and Reopen ASC file.
    ascFile.clear();
    ascFile.seekg(0);
    
    std::ofstream csvFile(outPath);
    if (!csvFile.is_open()) 
    {
        std::cerr << "ERROR: cannot open output file: " << outPath << "\n";
        return 2;
    }

    OutputWriter writer(csvFile);
    writer.writeHeader();

    size_t framesProcessed = 0;
    size_t framesDecoded = 0;
    size_t signalsDecoded = 0;
    size_t unknownIds = 0;
    size_t skippedSignals = 0;

    std::cout << "Decoding...\n";

    while (ascParser.readFrame(ascFile, frame)) 
    {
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
            if (result.signals[i].isMultiplexer) continue;
            writer.writeRow(frame, msg->name, result.signals[i]);
            ++signalsDecoded;
        }
        ++framesDecoded;
    }
    
    writer.flush();

    std::cout << "Frames processed   : " << framesProcessed << "\n";
    std::cout << "Frames decoded     : " << framesDecoded << "\n";
    std::cout << "Signals decoded    : " << signalsDecoded << "\n";
    std::cout << "Output written to  : " << outPath << "\n";

    return 0;
}