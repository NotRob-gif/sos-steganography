// ============================================================
// CDP CORE - SHARED ALGORITHM
// ============================================================
//
// One copy of the CDP algorithm, used by:
//
//   Main.cpp                  (Phase 1 proof of concept)
//   testing-toolkit/Main.cpp  (Phase 2 batch experiments)
//
// This header only DECLARES the functions (name + inputs +
// output). The code that does the work is in cdp_core.cpp.
//
// Everything is inside "namespace cdp", so callers write
// cdp::encodeMessage(...). That makes it obvious which code
// comes from the shared core.
//

#pragma once   // Include this file only once per .cpp file.

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace cdp
{
    // --------------------------------------------------------
    // CELESTIAL SEED
    // --------------------------------------------------------
    //
    // getPlanetDistance needs the SPICE kernels to be loaded
    // with furnsh_c() first.
    //
    // CSPICE's SpiceDouble is just another name for double.
    //
    double getPlanetDistance(const char* target, double et);

    std::uint64_t reduceToSeedRange(long double value);

    std::uint64_t deriveCelestialSeed(
        double distance1,
        double distance2,
        std::uint64_t messageNum
    );

    // --------------------------------------------------------
    // FILE HELPERS
    // --------------------------------------------------------
    //
    // Files are read and written in binary mode, so the bytes
    // on disk are exactly the bytes in the string.
    //
    std::string readTextFile(const std::filesystem::path& path);

    void writeTextFile(
        const std::filesystem::path& path,
        const std::string& text
    );

    // --------------------------------------------------------
    // CARRIER LETTERS: b <-> d and p <-> q
    // --------------------------------------------------------
    bool isEligibleCharacter(char character);

    std::vector<std::size_t> findEligiblePositions(const std::string& text);

    // --------------------------------------------------------
    // PAYLOAD FORMAT: [32-bit length][8 bits per message byte]
    // --------------------------------------------------------
    std::vector<int> messageToBits(const std::string& message);

    // b/p = 0, d/q = 1. Keeps uppercase letters uppercase.
    char writeBit(char original, int bit);

    // Returns 0 for b/p, 1 for d/q, and -1 for any other character.
    int readBit(char character);

    // --------------------------------------------------------
    // EMBED / EXTRACT (DYSLEXIC JITTER)
    // --------------------------------------------------------
    //
    // Both throw std::runtime_error if the text does not have
    // enough b/d/p/q positions. Neither function prints anything.
    //
    std::string encodeMessage(
        const std::string& coverText,
        const std::string& message,
        std::uint64_t seed
    );

    std::string decodeMessage(
        const std::string& encodedText,
        std::uint64_t seed
    );
}
