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
#include <random>
#include <string>
#include <utility>
#include <vector>

namespace cdp
{
    // --------------------------------------------------------
    // PORTABLE RANDOMNESS (algorithm v2)
    // --------------------------------------------------------
    //
    // std::mt19937_64 itself is fully defined by the C++
    // standard: the same seed gives the same numbers with every
    // compiler. But std::shuffle and std::uniform_int_distribution
    // are NOT defined exactly, so MSVC, GCC and Clang produce
    // different results from the same generator.
    //
    // So CDP v2 uses only the raw generator output, plus these
    // two small functions whose behaviour we define ourselves.
    //

    // Returns a uniformly random whole number in [0, n).
    // Throws if n is 0. Uses rejection sampling (see cdp_core.cpp).
    std::uint64_t uniformBelow(std::mt19937_64& rng, std::uint64_t n);

    // Fisher-Yates shuffle with uniformBelow.
    //
    // Walks from the last element down to the second. Each
    // element is swapped with a randomly chosen element at or
    // before it. Every ordering is equally likely, and the
    // result is identical on every compiler for the same seed.
    //
    // It is a "template", so it works for a vector of any type
    // (positions, file paths, planet pairs, ...). Templates must
    // be written in the header so the compiler can see the code.
    template <typename T>
    void fisherYatesShuffle(std::vector<T>& items, std::mt19937_64& rng)
    {
        if (items.size() < 2)
        {
            return;
        }

        for (std::size_t i = items.size() - 1; i >= 1; --i)
        {
            const std::size_t j =
                static_cast<std::size_t>(
                    uniformBelow(rng, static_cast<std::uint64_t>(i) + 1)
                );

            std::swap(items[i], items[j]);
        }
    }

    // --------------------------------------------------------
    // CELESTIAL SEED
    // --------------------------------------------------------
    //
    // The planet distances come from cdp::getPlanetDistance in
    // cdp_celestial.h (the only part that needs CSPICE).
    //

    // Rounds a distance in km to the nearest whole km.
    // Throws if the value cannot be a planet distance.
    std::int64_t roundDistanceKm(double distanceKm);

    // SplitMix64: a published 64-bit mixing function.
    // NOT cryptography; only used to build the v2 seed.
    std::uint64_t splitmix64(std::uint64_t value);

    // Algorithm v2 seed: whole-km distances and messageNum,
    // combined with SplitMix64 into a full 64-bit seed.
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

    // Embeds raw bits (each 0 or 1) at the positions chosen by
    // "seed", with no length header. encodeMessage uses it after
    // adding the header; fixed-size frames use it directly.
    // Throws if the cover has too few eligible positions.
    std::string encodeBits(
        const std::string& coverText,
        const std::vector<int>& bits,
        std::uint64_t seed
    );

    // Reads "count" raw bits at the positions chosen by "seed",
    // without parsing a length header. Used by the toolkit's
    // negative controls to measure the bit-error rate of a
    // wrong seed. Throws if there are fewer eligible positions
    // than "count".
    std::vector<int> extractBits(
        const std::string& text,
        std::uint64_t seed,
        std::size_t count
    );
}
