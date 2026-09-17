#include "DBCParser.h"
#include "ASCParser.h"
#include "Decoder.h"
#include "CompatibilityValidator.h"
#include <iostream>
#include <sstream>
#include <vector>

using namespace candecoder;

int main() {
    int passed = 0;
    int failed = 0;

    auto assertEqual = [&](long long expected, long long actual, const std::string& name) {
        if (expected == actual) {
            passed++;
        } else {
            failed++;
            std::cerr << "FAIL: " << name << " (Expected " << expected << ", got " << actual << ")\n";
        }
    };

    // Test 1: Simple Intel extraction
    std::vector<unsigned char> data = {0x01, 0x02, 0x03, 0x04}; // [0x01, 0x02, 0x03, 0x04]
    long long res = Decoder::applySignedness(Decoder::extractRawBits(data, 0, 8, true), 8, false);
    assertEqual(0x01, res, "Intel 8-bit extraction");

    // Test 2: Validation test PASS
    std::string dbcStr = "BO_ 100 Msg1: 8 Vector__XXX\n SG_ Sig1 : 0|8@1+ (1,0) [0|255] \"\" Vector__XXX\n";
    std::istringstream dbcIn(dbcStr);
    DBCParser dbc;
    dbc.parse(dbcIn);
    
    std::map<unsigned int, CanStatistics> stats;
    CanStatistics s;
    s.totalFrames = 1;
    s.dlcCounts[8] = 1;
    stats[100] = s;
    
    CompatibilityResult comp = CompatibilityValidator::validate(dbc, stats);
    assertEqual(100, static_cast<long long>(comp.idCoveragePercent), "Validation PASS Coverage");
    assertEqual(0, static_cast<long long>(comp.status == ValidationStatus::PASS ? 0 : 1), "Validation PASS Status");

    // Test 3: Validation test REJECT
    std::map<unsigned int, CanStatistics> stats2;
    for(int i=0; i<100; i++) {
        stats2[200+i].totalFrames = 1;
        stats2[200+i].dlcCounts[8] = 1;
    }
    
    CompatibilityResult comp2 = CompatibilityValidator::validate(dbc, stats2);
    assertEqual(0, static_cast<long long>(comp2.idCoveragePercent), "Validation REJECT Coverage");
    assertEqual(0, static_cast<long long>(comp2.status == ValidationStatus::REJECT ? 0 : 1), "Validation REJECT Status");

    std::cout << "Tests passed: " << passed << ", failed: " << failed << "\n";
    return failed == 0 ? 0 : 1;
}
