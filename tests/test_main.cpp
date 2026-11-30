// ============================================================
// CDP-TESTS
// ============================================================
//
// Automated tests for the CDP core (cdp_core.cpp).
//
// - Needs no CSPICE and no kernel files.
// - Compares the C++ code against "golden vectors": expected
//   values computed by an independent Python implementation
//   (tests/golden/make_golden.py). If the C++ results match on
//   every compiler, CDP v2 is portable.
// - Exit code 0 = all checks passed, 1 = at least one failed.
//
// The tiny CHECK macros below are the whole "test framework".
//

#include "../cdp_cli.h"
#include "../cdp_core.h"
#include "golden_vectors.inc"

#include <cctype>
#include <cmath>
#include <cstdint>
#include <functional>
#include <iostream>
#include <limits>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>


// ============================================================
// MINI TEST FRAMEWORK
// ============================================================

static int g_checks = 0;
static int g_failures = 0;

// Count one check and print it if it failed. Also used by the
// CSPICE tests in test_spice.cpp.
void recordCheck(bool passed, int line, const char* text)
{
    ++g_checks;

    if (!passed)
    {
        ++g_failures;
        std::cout << "  FAIL line " << line << ": " << text << "\n";
    }
}

// CHECK(condition): count a check, print the line if it fails.
#define CHECK(condition) recordCheck((condition), __LINE__, #condition)

// CHECK_THROWS(statement): the statement must throw an exception.
#define CHECK_THROWS(statement)                                  \
    do                                                           \
    {                                                            \
        bool threw = false;                                      \
        try                                                      \
        {                                                        \
            statement;                                           \
        }                                                        \
        catch (const std::exception&)                            \
        {                                                        \
            threw = true;                                        \
        }                                                        \
        CHECK(threw);                                            \
    } while (false)


// Run one named test function and report its result.
void runTest(const char* name, const std::function<void()>& test)
{
    const int failuresBefore = g_failures;

    try
    {
        test();
    }
    catch (const std::exception& error)
    {
        ++g_failures;
        std::cout << "  FAIL unexpected exception: " << error.what() << "\n";
    }

    std::cout
        << (g_failures == failuresBefore ? "PASS  " : "FAIL  ")
        << name
        << "\n";
}


// Helper: convert LF line endings to CRLF.
static std::string toCrlf(const std::string& text)
{
    std::string result;

    for (char c : text)
    {
        if (c == '\n')
        {
            result += '\r';
        }

        result += c;
    }

    return result;
}


// ============================================================
// TESTS: PORTABLE RANDOMNESS
// ============================================================

// The generator itself is defined by the C++ standard. If this
// fails, the standard library is broken, not CDP.
static void testMt19937_64()
{
    std::mt19937_64 rng(5489);

    for (int i = 0; i < 20; ++i)
    {
        CHECK(rng() == golden::MT64_DEFAULT_FIRST20[i]);
    }
}

static void testUniformBelow()
{
    for (int c = 0; c < golden::UNIFORM_CASES; ++c)
    {
        std::mt19937_64 rng(golden::UNIFORM_SEED);

        for (int d = 0; d < golden::UNIFORM_DRAWS; ++d)
        {
            const std::uint64_t value =
                cdp::uniformBelow(rng, golden::UNIFORM_N[c]);

            CHECK(value == golden::UNIFORM_EXPECTED[c][d]);
            CHECK(value < golden::UNIFORM_N[c]);
        }
    }

    // n = 0 has no valid answer.
    std::mt19937_64 rng(1);
    CHECK_THROWS(cdp::uniformBelow(rng, 0));
}

static void testFisherYatesShuffle()
{
    for (int c = 0; c < golden::SHUFFLE_CASES; ++c)
    {
        std::vector<int> deck;

        for (int i = 0; i < 52; ++i)
        {
            deck.push_back(i);
        }

        std::mt19937_64 rng(golden::SHUFFLE_SEED[c]);
        cdp::fisherYatesShuffle(deck, rng);

        for (int i = 0; i < 52; ++i)
        {
            CHECK(deck[i] == golden::SHUFFLE_EXPECTED[c][i]);
        }
    }

    // Empty and one-element vectors are left alone.
    std::mt19937_64 rng(7);
    std::vector<int> empty;
    std::vector<int> one = { 42 };
    cdp::fisherYatesShuffle(empty, rng);
    cdp::fisherYatesShuffle(one, rng);
    CHECK(empty.empty());
    CHECK(one.size() == 1 && one[0] == 42);
}


// ============================================================
// TESTS: CELESTIAL SEED
// ============================================================

static void testSplitmix64()
{
    for (int c = 0; c < golden::SPLITMIX_CASES; ++c)
    {
        CHECK(cdp::splitmix64(golden::SPLITMIX[c][0]) == golden::SPLITMIX[c][1]);
    }
}

static void testRoundDistanceKm()
{
    for (int c = 0; c < golden::ROUND_CASES; ++c)
    {
        CHECK(cdp::roundDistanceKm(golden::ROUND[c].distance) == golden::ROUND[c].km);
    }

    CHECK_THROWS(cdp::roundDistanceKm(-1.0));
    CHECK_THROWS(cdp::roundDistanceKm(std::numeric_limits<double>::quiet_NaN()));
    CHECK_THROWS(cdp::roundDistanceKm(std::numeric_limits<double>::infinity()));
    CHECK_THROWS(cdp::roundDistanceKm(2.0e15));
}

static void testDeriveCelestialSeed()
{
    for (int c = 0; c < golden::SEED_CASES; ++c)
    {
        const golden::SeedCase& s = golden::SEEDS[c];

        CHECK(cdp::deriveCelestialSeed(s.distance1, s.distance2, s.messageNum) == s.seed);
    }

    // Swapping the planets must change the seed.
    CHECK(golden::SEEDS[1].seed != golden::SEEDS[2].seed);

    // Changing messageNum must change the seed.
    CHECK(golden::SEEDS[0].seed != golden::SEEDS[1].seed);
}


// ============================================================
// TESTS: PAYLOAD FORMAT AND LETTER MAPPING
// ============================================================

static void testMessageToBits()
{
    const std::vector<int> bits = cdp::messageToBits("A");

    // 32-bit length (1) then 'A' = 0x41 = 01000001.
    CHECK(bits.size() == 40);

    for (int i = 0; i < 31; ++i)
    {
        CHECK(bits[i] == 0);
    }

    CHECK(bits[31] == 1);

    const int expectedA[8] = { 0, 1, 0, 0, 0, 0, 0, 1 };

    for (int i = 0; i < 8; ++i)
    {
        CHECK(bits[32 + i] == expectedA[i]);
    }
}

static void testLetterMapping()
{
    CHECK(cdp::writeBit('b', 1) == 'd');
    CHECK(cdp::writeBit('d', 0) == 'b');
    CHECK(cdp::writeBit('p', 1) == 'q');
    CHECK(cdp::writeBit('q', 0) == 'p');
    CHECK(cdp::writeBit('B', 1) == 'D');
    CHECK(cdp::writeBit('Q', 0) == 'P');

    CHECK(cdp::readBit('b') == 0);
    CHECK(cdp::readBit('P') == 0);
    CHECK(cdp::readBit('d') == 1);
    CHECK(cdp::readBit('Q') == 1);
    CHECK(cdp::readBit('x') == -1);
}


// ============================================================
// TESTS: FULL ENCODE / DECODE
// ============================================================

static void testGoldenEncode()
{
    const std::string cover = golden::COVER_SMALL;
    const std::string message = golden::ENCODE_MESSAGE;

    const std::string encoded =
        cdp::encodeMessage(cover, message, golden::ENCODE_SEED);

    CHECK(encoded == golden::COVER_SMALL_ENCODED);
    CHECK(cdp::decodeMessage(encoded, golden::ENCODE_SEED) == message);
}

static void testEncodeProperties()
{
    const std::string cover = golden::COVER_SMALL;
    const std::string encoded =
        cdp::encodeMessage(cover, golden::ENCODE_MESSAGE, golden::ENCODE_SEED);

    CHECK(encoded.size() == cover.size());

    // Eligible positions are the same before and after encoding.
    CHECK(cdp::findEligiblePositions(encoded) == cdp::findEligiblePositions(cover));

    for (std::size_t i = 0; i < cover.size(); ++i)
    {
        if (!cdp::isEligibleCharacter(cover[i]))
        {
            // Non-eligible bytes never change.
            CHECK(encoded[i] == cover[i]);
        }
        else
        {
            // Upper/lower case is kept.
            const bool wasUpper = std::isupper(static_cast<unsigned char>(cover[i])) != 0;
            const bool isUpper = std::isupper(static_cast<unsigned char>(encoded[i])) != 0;
            CHECK(wasUpper == isUpper);
        }
    }
}

// Line endings must not matter: "\r" is never an eligible
// character, so the order of b/d/p/q letters is the same.
static void testLineEndingsDoNotMatter()
{
    const std::string message = golden::ENCODE_MESSAGE;
    const std::string coverLf = golden::COVER_SMALL;
    const std::string coverCrlf = toCrlf(coverLf);

    const std::string encodedLf =
        cdp::encodeMessage(coverLf, message, golden::ENCODE_SEED);

    const std::string encodedCrlf =
        cdp::encodeMessage(coverCrlf, message, golden::ENCODE_SEED);

    CHECK(encodedCrlf == toCrlf(encodedLf));
    CHECK(cdp::decodeMessage(encodedCrlf, golden::ENCODE_SEED) == message);
    CHECK(cdp::decodeMessage(toCrlf(encodedLf), golden::ENCODE_SEED) == message);
}

static void testExtractBits()
{
    const std::string encoded = golden::COVER_SMALL_ENCODED;
    const std::vector<int> expected = cdp::messageToBits(golden::ENCODE_MESSAGE);

    // With the right seed, the raw bits are exactly the payload.
    CHECK(cdp::extractBits(encoded, golden::ENCODE_SEED, expected.size()) == expected);

    // With a different seed, a good share of the bits differ.
    const std::vector<int> wrong =
        cdp::extractBits(encoded, golden::ENCODE_SEED + 1, expected.size());

    std::size_t differing = 0;

    for (std::size_t i = 0; i < expected.size(); ++i)
    {
        if (wrong[i] != expected[i])
        {
            ++differing;
        }
    }

    CHECK(differing > expected.size() / 5);

    // Asking for more bits than there are positions throws.
    CHECK_THROWS(cdp::extractBits(encoded, 1, 100000));
}

// ============================================================
// TESTS: COMMAND-LINE PARSER (cdp_cli.h)
// ============================================================

static void testCliParser()
{
    const std::vector<std::string> allowed = { "date", "message-num", "planets" };

    // Both forms, plus --help.
    {
        const char* argv[] = { "prog", "--message-num", "5", "--date=2026 SEP 12 12:00:00 UTC", "--help" };
        const cdp::cli::Options o = cdp::cli::parse(5, argv, allowed);

        CHECK(o.help);
        CHECK(cdp::cli::getUint64(o, "message-num", 2) == 5);
        CHECK(cdp::cli::getString(o, "date", "") == "2026 SEP 12 12:00:00 UTC");
        CHECK(!cdp::cli::has(o, "planets"));
        CHECK(cdp::cli::getString(o, "planets", "DEFAULT") == "DEFAULT");
    }

    // No arguments at all.
    {
        const char* argv[] = { "prog" };
        const cdp::cli::Options o = cdp::cli::parse(1, argv, allowed);
        CHECK(o.values.empty());
        CHECK(!o.help);
    }

    // Errors: unknown option, missing value, repeated option, bare word.
    {
        const char* unknown[] = { "prog", "--mesage-num", "5" };
        const char* missing[] = { "prog", "--date" };
        const char* twice[] = { "prog", "--date", "a", "--date", "b" };
        const char* bare[] = { "prog", "five" };
        CHECK_THROWS(cdp::cli::parse(3, unknown, allowed));
        CHECK_THROWS(cdp::cli::parse(2, missing, allowed));
        CHECK_THROWS(cdp::cli::parse(5, twice, allowed));
        CHECK_THROWS(cdp::cli::parse(2, bare, allowed));
    }

    // Numbers: full uint64 range, nothing else.
    CHECK(cdp::cli::parseUint64("0", "n") == 0);
    CHECK(cdp::cli::parseUint64("18446744073709551615", "n") == UINT64_MAX);
    CHECK_THROWS(cdp::cli::parseUint64("18446744073709551616", "n"));
    CHECK_THROWS(cdp::cli::parseUint64("-1", "n"));
    CHECK_THROWS(cdp::cli::parseUint64("1.5", "n"));
    CHECK_THROWS(cdp::cli::parseUint64(" 7", "n"));
    CHECK_THROWS(cdp::cli::parseUint64("", "n"));

    // Lists.
    const std::vector<std::string> pair =
        cdp::cli::splitList(" MARS BARYCENTER , JUPITER BARYCENTER ", ',');
    CHECK(pair.size() == 2);
    CHECK(pair[0] == "MARS BARYCENTER");
    CHECK(pair[1] == "JUPITER BARYCENTER");
    CHECK(cdp::cli::splitList("A,", ',').size() == 2);
    CHECK(cdp::cli::splitList("A,", ',')[1].empty());
}

static void testCapacityAndWrongSeed()
{
    const std::string cover = golden::COVER_SMALL;

    // 299 eligible positions hold at most (299 - 32) / 8 = 33 characters.
    CHECK_THROWS(cdp::encodeMessage(cover, std::string(40, 'x'), 1));

    // Decoding with a different seed must not give back the message.
    const std::string encoded = golden::COVER_SMALL_ENCODED;
    bool recoveredWithWrongSeed = false;

    try
    {
        recoveredWithWrongSeed =
            cdp::decodeMessage(encoded, golden::ENCODE_SEED + 1) == golden::ENCODE_MESSAGE;
    }
    catch (const std::runtime_error&)
    {
        recoveredWithWrongSeed = false;
    }

    CHECK(!recoveredWithWrongSeed);
}


// The CSPICE tests (test_spice.cpp) are only compiled into the
// Visual Studio project, which links CSPICE.
#ifdef CDP_WITH_SPICE
void runSpiceTests();
#endif


// ============================================================
// MAIN
// ============================================================

int main()
{
    std::cout << "CDP-TESTS (algorithm v2)\n";
    std::cout << "========================\n";

    runTest("mt19937_64 matches the C++ standard", testMt19937_64);
    runTest("uniformBelow golden vectors", testUniformBelow);
    runTest("Fisher-Yates shuffle golden vectors", testFisherYatesShuffle);
    runTest("SplitMix64 golden vectors", testSplitmix64);
    runTest("roundDistanceKm", testRoundDistanceKm);
    runTest("deriveCelestialSeed golden vectors", testDeriveCelestialSeed);
    runTest("messageToBits header and byte order", testMessageToBits);
    runTest("b/d and p/q letter mapping", testLetterMapping);
    runTest("full encode matches golden output", testGoldenEncode);
    runTest("encoding keeps positions, case and other bytes", testEncodeProperties);
    runTest("LF and CRLF covers decode identically", testLineEndingsDoNotMatter);
    runTest("extractBits reads the raw payload bits", testExtractBits);
    runTest("capacity limit and wrong seed", testCapacityAndWrongSeed);
    runTest("command-line parser", testCliParser);

#ifdef CDP_WITH_SPICE
    runSpiceTests();
#else
    std::cout << "SKIP  CSPICE tests (not built in; the Visual Studio project includes them)\n";
#endif

    std::cout
        << "\n"
        << g_checks - g_failures << " / " << g_checks << " checks passed\n";

    return g_failures == 0 ? 0 : 1;
}
