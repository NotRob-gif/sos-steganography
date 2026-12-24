// ============================================================
// CDP CORE
// ============================================================
//
// The CDP algorithm, shared by:
//
//   Main.cpp                  (Phase 1 proof of concept)
//   testing-toolkit/Main.cpp  (Phase 2 batch experiments)
//
// This file is plain, portable C++: it does not use CSPICE, so
// the CDP-Tests project can build it without any kernels.
// The CSPICE part lives in cdp_celestial.cpp.
//
// Keep this file free of std::cout. Callers decide what to print.
//

#include "cdp_core.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <iterator>
#include <random>
#include <stdexcept>

namespace fs = std::filesystem;

namespace cdp
{


// ============================================================
// 0. PORTABLE BOUNDED RANDOM NUMBER (algorithm v2)
// ============================================================
//
// Goal: a random whole number in [0, n) where every value is
// exactly equally likely, computed the same way everywhere.
//
// The generator gives 64-bit numbers x in [0, 2^64).
// "x % n" alone is slightly biased when 2^64 is not a multiple
// of n: the smallest few remainders would come up one extra
// time. The fix ("rejection sampling"):
//
//   threshold = 2^64 mod n
//
// Throw away (redraw) any x below threshold. The remaining
// x values, from threshold up to 2^64 - 1, are a whole number
// of copies of 0..n-1, so x % n is perfectly fair.
//
// 2^64 does not fit in a uint64_t, so we compute
// "2^64 mod n" as (0 - n) % n. Unsigned arithmetic wraps
// around, so 0 - n is 2^64 - n, and (2^64 - n) % n equals
// 2^64 mod n.
//
// When n is a power of two, threshold is 0 and nothing is
// ever thrown away.
//
std::uint64_t uniformBelow(
    std::mt19937_64& rng,
    std::uint64_t n
)
{
    if (n == 0)
    {
        throw std::invalid_argument(
            "uniformBelow: n must be at least 1."
        );
    }

    const std::uint64_t threshold =
        (std::uint64_t{0} - n) % n;

    for (;;)
    {
        const std::uint64_t x = rng();

        if (x >= threshold)
        {
            return x % n;
        }
    }
}


// ============================================================
// 1. ROUND A DISTANCE TO WHOLE KILOMETRES (algorithm v2)
// ============================================================
//
// CSPICE returns distances as double values such as
// 266934430.698832 km. The last few digits can differ by tiny
// amounts between compilers, CPUs, CSPICE versions or kernel
// files, and algorithm v1 turned exactly those digits into
// the seed.
//
// v2 rounds each distance to the nearest whole kilometre
// first, then only uses whole numbers.
//
// This makes a platform difference very unlikely to matter,
// but not impossible: if a distance lands within about
// 0.0000001 km of a .5 km boundary, a tiny difference can
// still round it the other way. Pinning the CSPICE version
// and kernel files (setup_dependencies.ps1) keeps the inputs
// themselves identical.
//
std::int64_t roundDistanceKm(
    double distanceKm
)
{
    // Planet distances are positive and far below 1e15 km.
    // Anything else means the input is broken.
    if (!std::isfinite(distanceKm) ||
        distanceKm < 0.0 ||
        distanceKm > 1.0e15)
    {
        throw std::invalid_argument(
            "roundDistanceKm: distance is not a valid "
            "planet distance."
        );
    }

    return
        static_cast<std::int64_t>(
            std::llround(distanceKm)
        );
}


// ============================================================
// 2. SPLITMIX64 MIXER
// ============================================================
//
// SplitMix64 is a small, published, fully specified function
// that turns a 64-bit number into a very different-looking
// 64-bit number. Changing one input bit changes about half of
// the output bits.
//
// It is NOT cryptography and must never be used as such. It
// is only used to combine whole numbers into a well-spread
// seed in a way every compiler computes identically (unsigned
// 64-bit arithmetic wraps around in a defined way).
//
// Constants are from Steele, Lea and Flood (2014), as used in
// java.util.SplittableRandom.
//
std::uint64_t splitmix64(
    std::uint64_t value
)
{
    std::uint64_t z =
        value + 0x9E3779B97F4A7C15ULL;

    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;

    return z ^ (z >> 31);
}


// ============================================================
// 3. CELESTIAL SEED (algorithm v2)
// ============================================================
//
// Inputs:
//
//   distance1, distance2 : planet distances in km (from CSPICE)
//   messageNum           : message counter
//
// Steps:
//
//   km1 = round distance1 to whole km
//   km2 = round distance2 to whole km
//     ↓
//   mix messageNum with a fixed "domain" constant
//     ↓
//   mix in km2
//     ↓
//   mix in km1
//     ↓
//   64-bit seed
//
// The domain constant is the 8 ASCII bytes "CDP-v2-s". It
// keeps these seeds separate from any other place that might
// mix the same numbers with SplitMix64.
//
// v1 used long double arithmetic and fmod, which gave
// different seeds on different compilers (about 29% of the
// Phase 2 seeds would change), and only about 32 bits of seed.
// v2 uses only whole-number operations and a full 64-bit seed.
//
std::uint64_t deriveCelestialSeed(
    double distance1,
    double distance2,
    std::uint64_t messageNum
)
{
    const std::uint64_t DOMAIN_CONSTANT =
        0x4344502D76322D73ULL;   // "CDP-v2-s"

    const std::uint64_t km1 =
        static_cast<std::uint64_t>(
            roundDistanceKm(distance1)
        );

    const std::uint64_t km2 =
        static_cast<std::uint64_t>(
            roundDistanceKm(distance2)
        );

    std::uint64_t seed =
        splitmix64(messageNum ^ DOMAIN_CONSTANT);

    seed = splitmix64(km2 ^ seed);
    seed = splitmix64(km1 ^ seed);

    return seed;
}


// ============================================================
// 4. READ TEXT FILE
// ============================================================
//
// Reads an entire text file into one std::string.
//
// Used for the hidden message, cover texts and toolkit
// covers. Binary mode keeps the bytes exactly as they are on
// disk (no line-ending conversion).
//
std::string readTextFile(const fs::path& path)
{
    std::ifstream file(path, std::ios::binary);

    if (!file)
    {
        throw std::runtime_error(
            "Could not open file: " + path.string()
        );
    }

    return std::string(
        (std::istreambuf_iterator<char>(file)),
        std::istreambuf_iterator<char>()
    );
}


// ============================================================
// 5. WRITE TEXT FILE
// ============================================================
//
// Used to create:
//
// encoded_cover.txt
// recovered.txt
//
void writeTextFile(
    const fs::path& path,
    const std::string& text
)
{
    std::ofstream file(path, std::ios::binary);

    if (!file)
    {
        throw std::runtime_error(
            "Could not create file: " + path.string()
        );
    }

    file.write(
        text.data(),
        static_cast<std::streamsize>(text.size())
    );

    // Opening the file is not enough: a full disk only shows up
    // when the data is really written. close() forces that, so
    // a lost file is reported instead of passing silently.
    file.close();

    if (!file)
    {
        throw std::runtime_error(
            "Could not write file: " + path.string()
        );
    }
}


// ============================================================
// 6. CHECK IF CHARACTER CAN HOLD A CDP BIT
// ============================================================
//
// Current experimental letter pairs:
//
// b <-> d
// p <-> q
//
// These letters act as our possible carrier positions.
//
bool isEligibleCharacter(char character)
{
    char lower =
        static_cast<char>(
            std::tolower(
                static_cast<unsigned char>(
                    character
                )
            )
        );

    return
        lower == 'b' ||
        lower == 'd' ||
        lower == 'p' ||
        lower == 'q';
}


// ============================================================
// 7. FIND ALL ELIGIBLE POSITIONS
// ============================================================
//
// Goes through cover.txt and records the location of every:
//
// b
// d
// p
// q
//
// These positions are later shuffled by the celestial seed.
//
std::vector<std::size_t> findEligiblePositions(
    const std::string& text
)
{
    std::vector<std::size_t> positions;

    positions.reserve(
        text.size() / 5
    );

    for (
        std::size_t i = 0;
        i < text.size();
        ++i
    )
    {
        if (isEligibleCharacter(text[i]))
        {
            positions.push_back(i);
        }
    }

    return positions;
}


// ============================================================
// 8. CONVERT SECRET MESSAGE INTO BITS
// ============================================================
//
// Format:
//
// [32-bit message length][message bytes]
//
// The first 32 bits tell the decoder how many characters
// are hidden.
//
// Each normal message character then requires 8 bits.
//
std::vector<int> messageToBits(
    const std::string& message
)
{
    if (message.size() > UINT32_MAX)
    {
        throw std::runtime_error(
            "Message is too large."
        );
    }

    std::vector<int> bits;

    bits.reserve(
        32 + message.size() * 8
    );

    std::uint32_t messageLength =
        static_cast<std::uint32_t>(
            message.size()
        );

    for (int bit = 31; bit >= 0; --bit)
    {
        bits.push_back(
            (messageLength >> bit) & 1
        );
    }

    for (unsigned char character : message)
    {
        for (int bit = 7; bit >= 0; --bit)
        {
            bits.push_back(
                (character >> bit) & 1
            );
        }
    }

    return bits;
}


// ============================================================
// 9. WRITE ONE HIDDEN BIT INTO A CHARACTER
// ============================================================
//
// Mapping:
//
// b = 0
// d = 1
//
// p = 0
// q = 1
//
// Example:
//
// original letter = b
//
// bit 0 -> b
// bit 1 -> d
//
char writeBit(
    char original,
    int bit
)
{
    const bool uppercase =
        std::isupper(
            static_cast<unsigned char>(
                original
            )
        ) != 0;

    const char lower =
        static_cast<char>(
            std::tolower(
                static_cast<unsigned char>(
                    original
                )
            )
        );

    char result = original;

    if (lower == 'b' || lower == 'd')
    {
        result =
            bit == 0
            ? 'b'
            : 'd';
    }
    else if (
        lower == 'p' ||
        lower == 'q'
    )
    {
        result =
            bit == 0
            ? 'p'
            : 'q';
    }

    if (uppercase)
    {
        result =
            static_cast<char>(
                std::toupper(
                    static_cast<unsigned char>(
                        result
                    )
                )
            );
    }

    return result;
}


// ============================================================
// 10. READ ONE HIDDEN BIT
// ============================================================
//
// Reverse mapping:
//
// b = 0
// p = 0
//
// d = 1
// q = 1
//
int readBit(char character)
{
    const char lower =
        static_cast<char>(
            std::tolower(
                static_cast<unsigned char>(
                    character
                )
            )
        );

    if (
        lower == 'b' ||
        lower == 'p'
    )
    {
        return 0;
    }

    if (
        lower == 'd' ||
        lower == 'q'
    )
    {
        return 1;
    }

    return -1;
}


// ============================================================
// 11. ENCODE MESSAGE INTO COVER TEXT
// ============================================================
//
// PROCESS:
//
// hidden message
//      ↓
// convert message to bits
//      ↓
// find b/d/p/q locations
//      ↓
// celestial seed
//      ↓
// shuffle positions
//      ↓
// write secret bits
//
// The shuffled position order is our current implementation
// of DYSLEXIC JITTER.
//
// encodeMessage adds the 32-bit length header and then hands
// the bits to encodeBits, which does the embedding.
//
std::string encodeMessage(
    const std::string& coverText,
    const std::string& message,
    std::uint64_t seed
)
{
    return encodeBits(
        coverText,
        messageToBits(message),
        seed
    );
}


// ============================================================
// 11b. ENCODE RAW BITS INTO COVER TEXT
// ============================================================
//
// Writes any sequence of bits (each 0 or 1) at the positions
// chosen by the seed. No length header is added.
//
// Used by encodeMessage (which adds the header itself) and by
// fixed-size frames, where the receiver already knows how many
// bits to read (Phase 4).
//
std::string encodeBits(
    const std::string& coverText,
    const std::vector<int>& bits,
    std::uint64_t seed
)
{
    std::vector<std::size_t> positions =
        findEligiblePositions(
            coverText
        );

    if (bits.size() > positions.size())
    {
        throw std::runtime_error(
            "Cover does not have enough "
            "eligible b/d/p/q positions."
        );
    }

    // ========================================================
    // DYSLEXIC JITTER
    // ========================================================
    //
    // Same seed = same shuffled position order.
    //
    // Different seed = different shuffled position order.
    //
    std::mt19937_64 randomGenerator(seed);

    fisherYatesShuffle(
        positions,
        randomGenerator
    );

    std::string encodedText =
        coverText;

    for (
        std::size_t i = 0;
        i < bits.size();
        ++i
    )
    {
        const std::size_t selected =
            positions[i];

        encodedText[selected] =
            writeBit(
                encodedText[selected],
                bits[i]
            );
    }

    return encodedText;
}


// ============================================================
// 12. DECODE MESSAGE FROM COVER TEXT
// ============================================================
//
// Receiver recreates the SAME shuffled position order using
// the same seed.
//
// First:
//
// recover 32-bit message length.
//
// Then:
//
// recover the message itself.
//
std::string decodeMessage(
    const std::string& encodedText,
    std::uint64_t seed
)
{
    std::vector<std::size_t> positions =
        findEligiblePositions(
            encodedText
        );

    if (positions.size() < 32)
    {
        throw std::runtime_error(
            "Not enough eligible positions "
            "for a message header."
        );
    }

    std::mt19937_64 randomGenerator(seed);

    fisherYatesShuffle(
        positions,
        randomGenerator
    );

    std::uint32_t messageLength = 0;

    for (int i = 0; i < 32; ++i)
    {
        const int bit =
            readBit(
                encodedText[
                    positions[
                        static_cast<std::size_t>(i)
                    ]
                ]
            );

        if (bit < 0)
        {
            throw std::runtime_error(
                "Invalid bit while decoding header."
            );
        }

        messageLength =
            (messageLength << 1) |
            static_cast<std::uint32_t>(bit);
    }

    const std::size_t requiredBits =
        32 +
        static_cast<std::size_t>(
            messageLength
        ) * 8;

    if (requiredBits > positions.size())
    {
        throw std::runtime_error(
            "Decoded message length exceeds "
            "available capacity."
        );
    }

    // Extra safety against absurd wrong-seed header values.
    // (With today's covers the capacity check above fails first.)
    const std::uint32_t MAX_MESSAGE_LENGTH = 100000;

    if (messageLength > MAX_MESSAGE_LENGTH)
    {
        throw std::runtime_error(
            "Decoded message length is unreasonable."
        );
    }

    std::string recovered;

    recovered.reserve(
        messageLength
    );

    std::size_t positionIndex = 32;

    for (
        std::uint32_t characterIndex = 0;
        characterIndex < messageLength;
        ++characterIndex
    )
    {
        unsigned char character = 0;

        for (int bitIndex = 0; bitIndex < 8; ++bitIndex)
        {
            const int bit =
                readBit(
                    encodedText[
                        positions[
                            positionIndex
                        ]
                    ]
                );

            if (bit < 0)
            {
                throw std::runtime_error(
                    "Invalid bit while decoding payload."
                );
            }

            character =
                static_cast<unsigned char>(
                    (character << 1) |
                    bit
                );

            ++positionIndex;
        }

        recovered.push_back(
            static_cast<char>(
                character
            )
        );
    }

    return recovered;
}

// ============================================================
// 13. EXTRACT RAW BITS (for negative controls)
// ============================================================
//
// Reads "count" bits at the positions chosen by "seed", without
// interpreting them as a length header or message.
//
// decodeMessage() stops as soon as the 32-bit length header
// looks wrong, so a wrong seed is usually "rejected" before any
// message bits are read. That says very little about how well
// the placement hides the message. With extractBits we can read
// the same number of bits as the real message and count how many
// differ (the bit-error rate). For a seed that shares nothing
// with the real one, roughly half the bits should differ.
//
std::vector<int> extractBits(
    const std::string& text,
    std::uint64_t seed,
    std::size_t count
)
{
    std::vector<std::size_t> positions =
        findEligiblePositions(text);

    if (count > positions.size())
    {
        throw std::runtime_error(
            "extractBits: the text has fewer eligible "
            "positions than requested bits."
        );
    }

    // Same dyslexic jitter as encodeMessage / decodeMessage.
    std::mt19937_64 randomGenerator(seed);

    fisherYatesShuffle(
        positions,
        randomGenerator
    );

    std::vector<int> bits;
    bits.reserve(count);

    for (std::size_t i = 0; i < count; ++i)
    {
        bits.push_back(
            readBit(text[positions[i]])
        );
    }

    return bits;
}


} // namespace cdp
