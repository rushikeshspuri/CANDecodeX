/////////////////////////////////////////////////////////////////////
//
//  CAN decoder - local web UI server.
//
//  This file adds a browser-based front end on top of the existing
//  decoder. It does not change any parsing/decoding logic: it calls
//  the exact same classes (DBCParser, ASCParser, Decoder,
//  CompatibilityValidator, OutputWriter) that src/main.cpp already
//  uses for the CLI. The only difference is the source/sink of data:
//  uploaded file bytes (in-memory streams) instead of file paths,
//  and an HTTP response instead of stdout/a CSV file on disk.
//
//  The HTTP layer is the small, dependency-free MiniHttpServer
//  (src/UiHttpServer.cpp + include/UiHttpServer.h) which uses raw
//  WinSock/POSIX sockets, so no third-party networking library is
//  required on any platform.
//
//  Usage: can_decoder_ui [port]     (default port: 8080)
//  Then open http://localhost:<port> in a browser.
//  Author : Rushikesh Puri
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
#include "UiHttpServer.h"

/////////////////////////////////////////////////////////////////////
//
//  System Header Files Inclusion
//
/////////////////////////////////////////////////////////////////////

#include <sstream>
#include <iostream>
#include <string>
#include <map>
#include <vector>
#include <cstdlib>
#ifdef _WIN32
#include <windows.h>   // for GetModuleFileNameA()
#else
#include <unistd.h>    // for readlink()
#endif
#include <fstream>     // for ifstream (file existence check)

using namespace candecoder;

namespace {

/////////////////////////////////////////////////////////////////////
//
//  Function Name :     executableDirectory()
//  Description :       It is used to return the directory that
//                      contains the running executable. This lets
//                      the UI server find the web/ folder no matter
//                      which directory the binary is started from.
//  Input :             None
//  Output :            The absolute directory containing the running
//                      executable, or "" if it cannot be determined.
//  Author :            Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

std::string executableDirectory()
{
    char buf[4096];
#ifdef _WIN32
    DWORD n = GetModuleFileNameA(NULL, buf, sizeof(buf) - 1);
    if (n == 0)
    {
        return "";
    }
    buf[n] = '\0';
#else
    ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n <= 0)
    {
        return "";
    }
    buf[n] = '\0';
#endif
    std::string exe(buf);
#ifdef _WIN32
    for (size_t i = 0; i < exe.size(); ++i)
    {
        if (exe[i] == '\\') exe[i] = '/';
    }
#endif
    size_t slash = exe.find_last_of('/');
    if (slash == std::string::npos || slash == 0)
    {
        return std::string();
    }
    return exe.substr(0, slash);
}

/////////////////////////////////////////////////////////////////////
//
//  Function Name :     base64Encode()
//  Description :       It is used to encode an arbitrary byte string
//                      as base64 so it can be carried inside an HTTP
//                      header. HTTP headers cannot contain raw
//                      newlines, so the multi-line decode summary is
//                      base64-encoded on the server and decoded back
//                      in web/app.js.
//  Input :             in - raw bytes
//  Output :            base64 text
//  Author :            Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

std::string base64Encode(const std::string& in)
{
    static const char* table =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((in.size() + 2) / 3) * 4);

    size_t i = 0;
    while (i + 3 <= in.size())
    {
        unsigned int n =
            (static_cast<unsigned char>(in[i]) << 16) |
            (static_cast<unsigned char>(in[i + 1]) << 8) |
            static_cast<unsigned char>(in[i + 2]);
        out.push_back(table[(n >> 18) & 63]);
        out.push_back(table[(n >> 12) & 63]);
        out.push_back(table[(n >> 6) & 63]);
        out.push_back(table[n & 63]);
        i += 3;
    }

    if (in.size() - i == 1)
    {
        unsigned int n = static_cast<unsigned char>(in[i]) << 16;
        out.push_back(table[(n >> 18) & 63]);
        out.push_back(table[(n >> 12) & 63]);
        out.push_back('=');
        out.push_back('=');
    }
    else if (in.size() - i == 2)
    {
        unsigned int n =
            (static_cast<unsigned char>(in[i]) << 16) |
            (static_cast<unsigned char>(in[i + 1]) << 8);
        out.push_back(table[(n >> 18) & 63]);
        out.push_back(table[(n >> 12) & 63]);
        out.push_back(table[(n >> 6) & 63]);
        out.push_back('=');
    }
    return out;
}

/////////////////////////////////////////////////////////////////////
//
//  Function Name :     decodeToCsv()
//  Description :       It is used to run the same DBC/ASC decode
//                      pipeline as the CLI (src/main.cpp), but on
//                      in-memory file contents instead of file
//                      paths, and returns the resulting CSV as a
//                      string instead of writing it to disk.
//  Input :             dbcText - contents of the uploaded .dbc file
//                      ascText - contents of the uploaded .asc file
//                      summaryOut - filled with a short human
//                      readable summary of what happened
//  Output :            The decoded CSV text. Empty string if the
//                      DBC could not be parsed or validation
//                      rejected the pair (see summaryOut for why).
//  Author :            Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

std::string decodeToCsv(const std::string& dbcText,
                        const std::string& ascText,
                        std::string& summaryOut)
{
    std::ostringstream summary;

    // 1. Parse the DBC file (same call as main.cpp).
    std::istringstream dbcStream(dbcText);
    DBCParser dbcParser;
    if (!dbcParser.parse(dbcStream))
    {
        summary << "ERROR: failed to read DBC file.\n";
        summaryOut = summary.str();
        return "";
    }
    for (size_t i = 0; i < dbcParser.warnings().size(); ++i)
    {
        summary << "DBC WARNING: " << dbcParser.warnings()[i] << "\n";
    }

    // 2. First pass over the ASC data to gather per-ID statistics
    //    (same as main.cpp).
    std::istringstream ascStatsStream(ascText);
    std::map<unsigned int, CanStatistics> ascStats;
    ASCParser statsParser;
    CanFrame frame;

    while (statsParser.readFrame(ascStatsStream, frame))
    {
        CanStatistics& s = ascStats[frame.id];
        s.totalFrames++;
        s.dlcCounts[frame.dlc]++;
    }

    // 3. Compatibility validation (same as main.cpp).
    CompatibilityResult res = CompatibilityValidator::validate(dbcParser, ascStats);

    summary << "DBC/ASC Compatibility\n";
    summary << "ASC unique CAN IDs : " << res.ascUniqueIds << "\n";
    summary << "DBC message IDs    : " << res.dbcMessageIds << "\n";
    summary << "Matched CAN IDs    : " << res.matchedIds << "\n";
    summary << "Unknown CAN IDs    : " << res.unknownIds << "\n";
    summary << "ID Coverage        : " << res.idCoveragePercent << "%\n";
    summary << "DLC mismatches     : " << res.dlcMismatches << "\n";
    summary << "Invalid signals    : " << res.invalidSignalDefinitions << "\n";
    summary << "Range warnings     : " << res.rangeWarnings << "\n";
    summary << "Status             : " << CompatibilityValidator::statusToString(res.status) << "\n";

    if (res.status == ValidationStatus::REJECT)
    {
        summary << "ERROR: Supplied DBC is likely incompatible with the ASC data. Decoding was not started.\n";
        summaryOut = summary.str();
        return "";
    }

    // 4. Second pass: decode every frame and write CSV rows
    //    (same as main.cpp), but into an in-memory stream instead
    //    of a file on disk.
    std::istringstream ascDecodeStream(ascText);
    ASCParser decodeParser;
    std::ostringstream csvStream;
    OutputWriter writer(csvStream);
    writer.writeHeader();

    size_t framesProcessed = 0;
    size_t framesDecoded = 0;
    size_t signalsDecoded = 0;
    size_t unknownIds = 0;

    while (decodeParser.readFrame(ascDecodeStream, frame))
    {
        ++framesProcessed;

        const Message* msg = dbcParser.findMessage(frame.id);
        if (msg == 0)
        {
            ++unknownIds;
            continue;
        }

        DecodeResult result = Decoder::decodeMessage(*msg, frame.data);
        for (size_t i = 0; i < result.signals.size(); ++i)
        {
            if (result.signals[i].isMultiplexer) continue;
            writer.writeRow(frame, msg->name, result.signals[i]);
            ++signalsDecoded;
        }
        ++framesDecoded;
    }
    writer.flush();

    summary << "Frames processed   : " << framesProcessed << "\n";
    summary << "Frames decoded     : " << framesDecoded << "\n";
    summary << "Signals decoded    : " << signalsDecoded << "\n";
    summary << "Unknown CAN IDs    : " << unknownIds << "\n";

    summaryOut = summary.str();
    return csvStream.str();
}

} // namespace

/////////////////////////////////////////////////////////////////////
//
//  Function Name :     main()
//  Description :       It is used to start a local HTTP server that
//                      serves the UI page and a /decode endpoint.
//                      This is a separate executable from the CLI
//                      (see src/main.cpp) - the CLI is unchanged.
//  Input :             Optional port number (argv[1])
//  Output :            0 on normal exit
//  Author :            Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

int main(int argc, char* argv[])
{
    int port = 8080;
    if (argc > 1)
    {
        port = std::atoi(argv[1]);
        if (port <= 0)
        {
            port = 8080;
        }
    }

    MiniHttpServer server;

    // Serve the UI page and any static assets (CSS/JS) from web/.
    // --- Resolve web/ directory robustly ---
    // First try relative to the executable itself (works no matter which
    // directory the user is standing in), then fall back to common
    // relative paths. If none match, the server still starts and the
    // browser gets a clear message from /health + the JS connection
    // check instead of an endless blank page.
    const std::string exeDir = executableDirectory();
    std::vector<std::string> candidates;
    if (!exeDir.empty())
    {
        candidates.push_back(exeDir + "/web");       // build/<cfg>/web (CMake POST_BUILD copy)
        candidates.push_back(exeDir + "/../web");    // project root web/ when run from build/
    }
    candidates.push_back("./web");       // run manually from project root
    candidates.push_back("../web");      // fallback
    candidates.push_back("../../web");   // fallback

    bool webMounted = false;
    for (size_t i = 0; i < candidates.size(); ++i) {
        std::string indexPath = candidates[i] + "/index.html";
        std::ifstream test(indexPath.c_str());
        if (test.good()) {
            server.set_mount_point("/", candidates[i]);
            webMounted = true;
            std::cout << "[UiServer] Serving web files from: " << candidates[i] << std::endl;
            break;
        }
    }
    if (!webMounted) {
        std::cerr << "[UiServer] WARNING: Could not find the 'web' directory!" << std::endl;
        std::cerr << "[UiServer] The page will not load until 'web/index.html' is reachable." << std::endl;
    }

    // Simple health endpoint used by the browser on page load so the UI
    // can display a clear "server not reachable" message instead of a
    // blank/loading screen. Does not touch any decoder logic.
    server.Get("/health", [](const HttpRequest&, HttpResponse& res)
    {
        res.set_content("ok", "text/plain");
    });

    // POST /decode : accepts two uploaded files ("dbc" and "asc"),
    // runs the same decode pipeline the CLI uses, and returns the
    // CSV as plain text.
    server.Post("/decode", [](const HttpRequest& req, HttpResponse& res)
    {
        if (!req.hasFile("dbc") || !req.hasFile("asc"))
        {
            res.status = 400;
            res.set_content("ERROR: please choose both a DBC file and an ASC file.", "text/plain");
            return;
        }

        const std::string& dbcText = req.fileContent("dbc");
        const std::string& ascText = req.fileContent("asc");

        std::string summary;
        std::string csv = decodeToCsv(dbcText, ascText, summary);

        if (csv.empty())
        {
            res.status = 422;
            res.set_content(summary, "text/plain");
            return;
        }

        // Custom header so the browser JS can show the run summary above
        // the results table without a second request. HTTP headers can't
        // contain raw newlines, so the multi-line summary is base64-encoded
        // here and decoded back in web/app.js.
        res.set_header("X-Decode-Summary", base64Encode(summary));
        res.set_content(csv, "text/csv");
    });

    std::cout << "CAN Decoder UI running at http://localhost:" << port << "\n";
    std::cout << "Press Ctrl+C to stop.\n";

    server.listen("0.0.0.0", port);

    return 0;
}