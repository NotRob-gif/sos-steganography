#include <iostream>
#include <iomanip>
#include <fstream>
#include <filesystem>
#include <string>
#include <vector>
#include <random>
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cmath>
#include <stdexcept>
#include <chrono>
#include <sstream>
#include <unordered_set>
#include <numeric>
#include <limits>
#include <ctime>
#include "../cdp_cli.h"
#include "../cdp_core.h"

// All CSPICE calls go through cdp_celestial, which turns SPICE
// errors into C++ exceptions.
#include "../cdp_celestial.h"

namespace fs = std::filesystem;

// ============================================================
// CDP TESTING & DETECTION TOOLKIT
// VERSION 0.3 - 100 COVER BATCH RESEARCH RUNNER
// ============================================================
//
// WHAT THIS VERSION DOES
//
// 1. Recursively discovers every .txt file inside:
//
//      <CDP project folder>/dataset/synthetic-covers/
//
//    For backward compatibility, it also accepts:
//
//      <CDP project folder>/covers/
//
// 2. Requires at least 100 cover files.
//
// 3. Tests EVERY discovered cover the same number of times.
//
// 4. Every experiment uses:
//      - a newly generated test message
//      - a balanced random message length from 250-500 chars
//      - a unique message number
//      - a randomized UTC date/time
//      - a rotating celestial planet pair
//      - a freshly derived celestial seed
//
// 5. Every experiment:
//      - encodes the message
//      - decodes it with the correct seed
//      - repeats the encoding to verify determinism
//      - attempts decoding with a deliberately wrong seed
//      - measures character changes
//      - measures word changes
//      - records b/d/p/q distributions
//      - records capacity use
//      - records runtime
//
// 6. Every program run creates a NEW timestamped dataset:
//
//      toolkit_results/
//          session_YYYYMMDD_HHMMSS_<seed>/
//              experiments.csv
//              covers.csv
//              session_summary.txt
//              messages/
//              encoded/
//
// IMPORTANT:
//
// This is an EXPERIMENTAL RESEARCH TOOLKIT.
// The celestial seed method is not cryptographic encryption.
// ============================================================


// ============================================================
// DATA STRUCTURES
// ============================================================

struct TextStatistics
{
    std::size_t totalCharacters = 0;
    std::size_t wordCount = 0;
    std::size_t eligibleCharacters = 0;

    std::size_t bCount = 0;
    std::size_t dCount = 0;
    std::size_t pCount = 0;
    std::size_t qCount = 0;

    double bdBalance = 0.0;       // b / (b+d)
    double pqBalance = 0.0;       // p / (p+q)
    double eligibleEntropy = 0.0; // Shannon entropy across b,d,p,q
};

struct MutationStatistics
{
    std::size_t changedCharacters = 0;
    std::size_t changedWords = 0;

    std::size_t bToD = 0;
    std::size_t dToB = 0;
    std::size_t pToQ = 0;
    std::size_t qToP = 0;
};

struct PlanetPair
{
    std::string first;
    std::string second;
};

// ------------------------------------------------------------
// One "near-miss" wrong seed.
//
// A near miss is what a receiver (or attacker) would get by
// being almost right: one message number off, one second off,
// or the two planets in the wrong order.
// ------------------------------------------------------------
struct NearMissResult
{
    std::string kind;              // e.g. "msgnum_plus1"
    std::uint64_t seed = 0;

    // The near-miss inputs produced exactly the real seed.
    // Then decoding works by construction (bit-error rate 0),
    // so these are counted separately, not as failures.
    bool seedCollision = false;

    // Percentage of message bits (after the 32-bit header) that
    // differ when read with this seed. Expected to be near 50%.
    double bitErrorRatePercent = 0.0;

    // What decodeMessage() did with this seed:
    //   "header_rejected" - threw because the header was invalid
    //   "wrong_message"   - returned something else
    //   "recovered"       - returned the original message
    std::string decodeOutcome;
};

// The five near-miss kinds tested for every experiment, in CSV order.
const char* const NEAR_MISS_KINDS[] =
{
    "msgnum_plus1",
    "msgnum_minus1",
    "time_plus1s",
    "time_minus1s",
    "planets_swapped"
};

const std::size_t NEAR_MISS_COUNT = 5;

struct ExperimentResult
{
    std::size_t runNumber = 0;

    std::string coverFile;
    std::string category;

    std::size_t messageLength = 0;
    std::size_t payloadBits = 0;
    std::uint64_t messageNumber = 0;

    std::string utcTime;
    std::string planet1;
    std::string planet2;

    double distance1Km = 0.0;
    double distance2Km = 0.0;

    std::uint64_t celestialSeed = 0;

    // One entry per NEAR_MISS_KINDS, in the same order.
    std::vector<NearMissResult> nearMisses;

    TextStatistics originalStats;
    TextStatistics encodedStats;
    MutationStatistics mutationStats;

    double capacityUsePercent = 0.0;
    double coverModificationPercent = 0.0;
    double eligibleModificationPercent = 0.0;

    bool decodePass = false;
    bool deterministicRepeatPass = false;

    // True when no non-colliding near-miss seed recovered the
    // original message.
    bool wrongSeedRejected = false;

    double runtimeMilliseconds = 0.0;

    std::string messageFile;
    std::string encodedFile;

    // "OK", or "ERROR" when the experiment threw an exception.
    // An ERROR row still appears in the CSV, with the message.
    std::string status = "OK";
    std::string errorMessage;
};


// ============================================================
// BASIC FILE HELPERS
// ============================================================

std::string removeQuotes(std::string text)
{
    if (
        text.size() >= 2 &&
        text.front() == '"' &&
        text.back() == '"'
    )
    {
        text =
            text.substr(
                1,
                text.size() - 2
            );
    }

    return text;
}

std::string toLowerCopy(std::string text)
{
    std::transform(
        text.begin(),
        text.end(),
        text.begin(),
        [](unsigned char c)
        {
            return static_cast<char>(std::tolower(c));
        }
    );

    return text;
}

std::string csvEscape(const std::string& value)
{
    bool needsQuotes =
        value.find(',') != std::string::npos ||
        value.find('"') != std::string::npos ||
        value.find('\n') != std::string::npos ||
        value.find('\r') != std::string::npos;

    if (!needsQuotes)
    {
        return value;
    }

    std::string result = "\"";

    for (char c : value)
    {
        if (c == '"')
        {
            result += "\"\"";
        }
        else
        {
            result += c;
        }
    }

    result += "\"";

    return result;
}


// ============================================================
// SESSION / TIME HELPERS
// ============================================================

std::tm localTimeSafe(std::time_t value)
{
    std::tm result{};

#ifdef _WIN32
    localtime_s(&result, &value);
#else
    localtime_r(&value, &result);
#endif

    return result;
}

std::string makeSessionTimestamp()
{
    std::time_t now =
        std::chrono::system_clock::to_time_t(
            std::chrono::system_clock::now()
        );

    std::tm local =
        localTimeSafe(now);

    std::ostringstream output;

    output
        << std::put_time(
            &local,
            "%Y%m%d_%H%M%S"
        );

    return output.str();
}


// ============================================================
// TEXT STATISTICS
// ============================================================

double shannonEntropy4(
    std::size_t a,
    std::size_t b,
    std::size_t c,
    std::size_t d
)
{
    const double total =
        static_cast<double>(a + b + c + d);

    if (total <= 0.0)
    {
        return 0.0;
    }

    double entropy = 0.0;

    const std::size_t values[4] =
    {
        a, b, c, d
    };

    for (std::size_t value : values)
    {
        if (value == 0)
        {
            continue;
        }

        const double probability =
            static_cast<double>(value) / total;

        entropy -=
            probability *
            std::log2(probability);
    }

    return entropy;
}

TextStatistics analyzeText(
    const std::string& text
)
{
    TextStatistics stats;

    stats.totalCharacters =
        text.size();

    bool insideWord = false;

    for (char character : text)
    {
        const unsigned char raw =
            static_cast<unsigned char>(
                character
            );

        const bool wordCharacter =
            std::isalnum(raw) != 0 ||
            character == '\'';

        if (wordCharacter && !insideWord)
        {
            ++stats.wordCount;
            insideWord = true;
        }
        else if (!wordCharacter)
        {
            insideWord = false;
        }

        const char lower =
            static_cast<char>(
                std::tolower(raw)
            );

        switch (lower)
        {
        case 'b':
            ++stats.bCount;
            ++stats.eligibleCharacters;
            break;

        case 'd':
            ++stats.dCount;
            ++stats.eligibleCharacters;
            break;

        case 'p':
            ++stats.pCount;
            ++stats.eligibleCharacters;
            break;

        case 'q':
            ++stats.qCount;
            ++stats.eligibleCharacters;
            break;

        default:
            break;
        }
    }

    const double bdTotal =
        static_cast<double>(
            stats.bCount + stats.dCount
        );

    if (bdTotal > 0.0)
    {
        stats.bdBalance =
            static_cast<double>(
                stats.bCount
            ) / bdTotal;
    }

    const double pqTotal =
        static_cast<double>(
            stats.pCount + stats.qCount
        );

    if (pqTotal > 0.0)
    {
        stats.pqBalance =
            static_cast<double>(
                stats.pCount
            ) / pqTotal;
    }

    stats.eligibleEntropy =
        shannonEntropy4(
            stats.bCount,
            stats.dCount,
            stats.pCount,
            stats.qCount
        );

    return stats;
}

double calculatePercent(
    std::size_t amount,
    std::size_t total
)
{
    if (total == 0)
    {
        return 0.0;
    }

    return
        (
            static_cast<double>(amount)
            /
            static_cast<double>(total)
        )
        * 100.0;
}


// ============================================================
// MUTATION ANALYSIS
// ============================================================

MutationStatistics analyzeMutations(
    const std::string& original,
    const std::string& encoded
)
{
    if (original.size() != encoded.size())
    {
        throw std::runtime_error(
            "Original and encoded cover lengths differ."
        );
    }

    MutationStatistics stats;

    bool insideWord = false;
    bool currentWordChanged = false;

    for (
        std::size_t i = 0;
        i < original.size();
        ++i
    )
    {
        const char before =
            original[i];

        const char after =
            encoded[i];

        const unsigned char raw =
            static_cast<unsigned char>(
                before
            );

        const bool wordCharacter =
            std::isalnum(raw) != 0 ||
            before == '\'';

        if (wordCharacter)
        {
            if (!insideWord)
            {
                insideWord = true;
                currentWordChanged = false;
            }

            if (before != after)
            {
                currentWordChanged = true;
            }
        }
        else
        {
            if (
                insideWord &&
                currentWordChanged
            )
            {
                ++stats.changedWords;
            }

            insideWord = false;
            currentWordChanged = false;
        }

        if (before == after)
        {
            continue;
        }

        ++stats.changedCharacters;

        const char lowerBefore =
            static_cast<char>(
                std::tolower(
                    static_cast<unsigned char>(
                        before
                    )
                )
            );

        const char lowerAfter =
            static_cast<char>(
                std::tolower(
                    static_cast<unsigned char>(
                        after
                    )
                )
            );

        if (
            lowerBefore == 'b' &&
            lowerAfter == 'd'
        )
        {
            ++stats.bToD;
        }
        else if (
            lowerBefore == 'd' &&
            lowerAfter == 'b'
        )
        {
            ++stats.dToB;
        }
        else if (
            lowerBefore == 'p' &&
            lowerAfter == 'q'
        )
        {
            ++stats.pToQ;
        }
        else if (
            lowerBefore == 'q' &&
            lowerAfter == 'p'
        )
        {
            ++stats.qToP;
        }
    }

    if (
        insideWord &&
        currentWordChanged
    )
    {
        ++stats.changedWords;
    }

    return stats;
}


// ============================================================
// RANDOM MESSAGE GENERATOR
// ============================================================
//
// Messages are intentionally ordinary English-style text.
// They are not used as cover text.
// Their purpose is to provide different payload bit patterns.
// ============================================================

// ------------------------------------------------------------
// randomInRange: a whole number from low to high (inclusive).
//
// Built on cdp::uniformBelow instead of
// std::uniform_int_distribution, because the standard does not
// define exactly how that distribution uses the generator, so
// MSVC, GCC and Clang would produce different test sessions
// from the same master seed.
// ------------------------------------------------------------
std::uint64_t randomInRange(
    std::mt19937_64& rng,
    std::uint64_t low,
    std::uint64_t high
)
{
    return
        low +
        cdp::uniformBelow(
            rng,
            high - low + 1
        );
}

std::string randomChoice(
    const std::vector<std::string>& values,
    std::mt19937_64& rng
)
{
    return
        values[
            static_cast<std::size_t>(
                cdp::uniformBelow(
                    rng,
                    values.size()
                )
            )
        ];
}

std::string generateSentence(
    std::mt19937_64& rng
)
{
    static const std::vector<std::string> subjects =
    {
        "The project team",
        "A small research group",
        "The operations manager",
        "Several students",
        "The technical staff",
        "A regional office",
        "The review committee",
        "The development team",
        "A customer support group",
        "The planning department"
    };

    static const std::vector<std::string> verbs =
    {
        "reviewed",
        "compared",
        "documented",
        "tested",
        "measured",
        "discussed",
        "evaluated",
        "organized",
        "verified",
        "prepared"
    };

    static const std::vector<std::string> objects =
    {
        "the latest results",
        "several possible approaches",
        "a set of recorded observations",
        "the current project data",
        "a revised process",
        "the available evidence",
        "a new technical procedure",
        "the previous test results",
        "a collection of sample records",
        "the planned changes"
    };

    static const std::vector<std::string> endings =
    {
        "before making a final decision",
        "and recorded the outcome for later review",
        "so the result could be reproduced",
        "while keeping the main goal in mind",
        "and identified several questions for follow-up",
        "before beginning the next stage",
        "to determine whether the pattern was consistent",
        "and compared the result with the original baseline",
        "without assuming that one example proved the larger claim",
        "so future tests could use the same procedure"
    };

    std::ostringstream sentence;

    sentence
        << randomChoice(
            subjects,
            rng
        )
        << " "
        << randomChoice(
            verbs,
            rng
        )
        << " "
        << randomChoice(
            objects,
            rng
        )
        << " "
        << randomChoice(
            endings,
            rng
        )
        << ".";

    return sentence.str();
}

std::string generateUniqueTestMessage(
    std::size_t targetLength,
    std::mt19937_64& rng,
    std::uint64_t runNumber
)
{
    std::ostringstream builder;

    builder
        << "Experiment "
        << runNumber
        << " begins with a newly generated test message. ";

    while (
        builder.str().size() <
        targetLength + 120
    )
    {
        builder
            << generateSentence(rng)
            << " ";
    }

    std::string message =
        builder.str();

    // Keep the message inside the requested size without cutting
    // immediately after the minimum boundary.
    if (message.size() > targetLength)
    {
        std::size_t cut =
            message.rfind(
                ' ',
                targetLength - 1
            );

        if (
            cut == std::string::npos ||
            cut < 240
        )
        {
            cut =
                targetLength - 1;
        }

        message.resize(cut);

        while (
            !message.empty() &&
            std::isspace(
                static_cast<unsigned char>(
                    message.back()
                )
            )
        )
        {
            message.pop_back();
        }

        message += ".";
    }

    // Ensure the experiment stays inside the original 250-500 target.
    while (message.size() < 250)
    {
        message +=
            " The test records another observation.";
    }

    if (message.size() > 500)
    {
        message.resize(499);
        message += ".";
    }

    return message;
}


// ============================================================
// RANDOM DATE GENERATION
// ============================================================

std::string generateRandomUtcTime(
    std::mt19937_64& rng,
    std::unordered_set<std::string>& usedTimes
)
{
    static const char* months[12] =
    {
        "JAN", "FEB", "MAR", "APR",
        "MAY", "JUN", "JUL", "AUG",
        "SEP", "OCT", "NOV", "DEC"
    };

    for (;;)
    {
        // Draw each part in a fixed order, so the same master
        // seed always produces the same dates.
        const std::uint64_t year   = randomInRange(rng, 2020, 2035);
        const std::uint64_t month  = randomInRange(rng, 0, 11);

        // Day 1-28 guarantees a valid date in every month.
        const std::uint64_t day    = randomInRange(rng, 1, 28);
        const std::uint64_t hour   = randomInRange(rng, 0, 23);
        const std::uint64_t minute = randomInRange(rng, 0, 59);
        const std::uint64_t second = randomInRange(rng, 0, 59);

        std::ostringstream value;

        value
            << year
            << " "
            << months[month]
            << " "
            << std::setw(2)
            << std::setfill('0')
            << day
            << " "
            << std::setw(2)
            << hour
            << ":"
            << std::setw(2)
            << minute
            << ":"
            << std::setw(2)
            << second
            << " UTC";

        const std::string result =
            value.str();

        if (
            usedTimes.insert(
                result
            ).second
        )
        {
            return result;
        }
    }
}


// ============================================================
// COVER DISCOVERY
// ============================================================

std::vector<fs::path> discoverCoverFiles(
    const fs::path& coversFolder
)
{
    if (!fs::exists(coversFolder))
    {
        throw std::runtime_error(
            "The covers folder does not exist: " +
            coversFolder.string()
        );
    }

    std::vector<fs::path> files;

    for (
        const auto& entry :
        fs::recursive_directory_iterator(
            coversFolder
        )
    )
    {
        if (
            !entry.is_regular_file()
        )
        {
            continue;
        }

        const fs::path path =
            entry.path();

        if (
            toLowerCopy(
                path.extension().string()
            )
            == ".txt"
        )
        {
            files.push_back(path);
        }
    }

    std::sort(
        files.begin(),
        files.end()
    );

    return files;
}

std::string inferCategory(
    const fs::path& path
)
{
    const std::string name =
        toLowerCopy(
            path.filename().string()
        );

    if (
        name.find("business") !=
        std::string::npos
    )
    {
        return "business";
    }

    if (
        name.find("technical") !=
        std::string::npos
    )
    {
        return "technical";
    }

    if (
        name.find("narrative") !=
            std::string::npos ||
        name.find("story") !=
            std::string::npos
    )
    {
        return "narrative";
    }

    if (
        name.find("news") !=
        std::string::npos
    )
    {
        return "news";
    }

    if (
        name.find("casual") !=
        std::string::npos
    )
    {
        return "casual";
    }

    if (
        name.find("academic") !=
        std::string::npos
    )
    {
        return "academic";
    }

    if (
        name.find("instruction") !=
        std::string::npos
    )
    {
        return "instructions";
    }

    if (
        name.find("report") !=
        std::string::npos
    )
    {
        return "reports";
    }

    if (
        name.find("review") !=
        std::string::npos
    )
    {
        return "reviews";
    }

    if (
        name.find("general") !=
        std::string::npos
    )
    {
        return "general";
    }

    return "uncategorized";
}


// ============================================================
// PLANET PAIR ROTATION
// ============================================================

std::vector<PlanetPair> createAllPlanetPairs()
{
    const std::vector<std::string> planets =
    {
        "MERCURY BARYCENTER",
        "VENUS BARYCENTER",
        "MARS BARYCENTER",
        "JUPITER BARYCENTER",
        "SATURN BARYCENTER",
        "URANUS BARYCENTER",
        "NEPTUNE BARYCENTER"
    };

    std::vector<PlanetPair> pairs;

    for (
        const std::string& first :
        planets
    )
    {
        for (
            const std::string& second :
            planets
        )
        {
            if (first == second)
            {
                continue;
            }

            pairs.push_back(
                {
                    first,
                    second
                }
            );
        }
    }

    return pairs;
}

class PlanetPairRotator
{
public:

    explicit PlanetPairRotator(
        std::mt19937_64& generator
    )
        :
        rng(generator),
        pairs(
            createAllPlanetPairs()
        )
    {
        reshuffle();
    }

    PlanetPair next()
    {
        if (index >= pairs.size())
        {
            reshuffle();
        }

        PlanetPair result =
            pairs[index++];

        last =
            result;

        haveLast =
            true;

        return result;
    }

private:

    std::mt19937_64& rng;
    std::vector<PlanetPair> pairs;
    std::size_t index = 0;

    PlanetPair last;
    bool haveLast = false;

    void reshuffle()
    {
        cdp::fisherYatesShuffle(
            pairs,
            rng
        );

        // Avoid repeating the same pair at the boundary
        // between two complete 42-pair cycles.
        if (
            haveLast &&
            !pairs.empty() &&
            pairs.front().first ==
                last.first &&
            pairs.front().second ==
                last.second
        )
        {
            if (pairs.size() > 1)
            {
                std::swap(
                    pairs[0],
                    pairs[1]
                );
            }
        }

        index = 0;
    }
};


// ============================================================
// NEAR-MISS WRONG-SEED TEST
// ============================================================
//
// Measures one near-miss seed against the real encoding:
//
// 1. Seed collision?  If the near-miss inputs give exactly the
//    real seed, record that and stop (BER 0 by construction).
//
// 2. Bit-error rate.  Read as many raw bits as the real payload
//    with cdp::extractBits and count how many of the MESSAGE
//    bits (after the 32-bit header) differ.
//
// 3. Decode outcome.  Try cdp::decodeMessage and record whether
//    it rejected the header, returned a wrong message, or
//    recovered the original.
//
// Only std::runtime_error (CDP's "this does not decode" error)
// is caught. Anything else is a real bug and is not hidden.
//
NearMissResult evaluateNearMiss(
    const std::string& kind,
    std::uint64_t nearMissSeed,
    std::uint64_t realSeed,
    const std::string& encodedText,
    const std::string& originalMessage
)
{
    NearMissResult result;

    result.kind = kind;
    result.seed = nearMissSeed;

    if (nearMissSeed == realSeed)
    {
        result.seedCollision = true;
        result.bitErrorRatePercent = 0.0;
        result.decodeOutcome = "recovered";
        return result;
    }

    const std::vector<int> expectedBits =
        cdp::messageToBits(originalMessage);

    const std::vector<int> readBits =
        cdp::extractBits(
            encodedText,
            nearMissSeed,
            expectedBits.size()
        );

    // Message bits only: the header is mostly zeros and would
    // distort the rate.
    std::size_t differing = 0;
    std::size_t compared = 0;

    for (std::size_t i = 32; i < expectedBits.size(); ++i)
    {
        ++compared;

        if (readBits[i] != expectedBits[i])
        {
            ++differing;
        }
    }

    result.bitErrorRatePercent =
        calculatePercent(differing, compared);

    try
    {
        const std::string decoded =
            cdp::decodeMessage(
                encodedText,
                nearMissSeed
            );

        result.decodeOutcome =
            decoded == originalMessage
            ? "recovered"
            : "wrong_message";
    }
    catch (const std::runtime_error&)
    {
        result.decodeOutcome = "header_rejected";
    }

    return result;
}


// ============================================================
// COVERS CSV
// ============================================================

void writeCoversCsv(
    const fs::path& path,
    const std::vector<fs::path>& covers
)
{
    std::ofstream file(path);

    if (!file)
    {
        throw std::runtime_error(
            "Could not create covers.csv"
        );
    }

    file
        << "cover_file,"
        << "category,"
        << "total_characters,"
        << "word_count,"
        << "eligible_characters,"
        << "b_count,"
        << "d_count,"
        << "p_count,"
        << "q_count,"
        << "bd_balance,"
        << "pq_balance,"
        << "eligible_entropy,"
        << "max_message_chars_theoretical\n";

    file
        << std::fixed
        << std::setprecision(8);

    for (
        const fs::path& coverPath :
        covers
    )
    {
        const std::string text =
            cdp::readTextFile(
                coverPath
            );

        const TextStatistics stats =
            analyzeText(
                text
            );

        std::size_t maximumMessageCharacters = 0;

        if (stats.eligibleCharacters >= 32)
        {
            maximumMessageCharacters =
                (
                    stats.eligibleCharacters -
                    32
                ) / 8;
        }

        file
            << csvEscape(
                coverPath.filename().string()
            )
            << ","
            << csvEscape(
                inferCategory(
                    coverPath
                )
            )
            << ","
            << stats.totalCharacters
            << ","
            << stats.wordCount
            << ","
            << stats.eligibleCharacters
            << ","
            << stats.bCount
            << ","
            << stats.dCount
            << ","
            << stats.pCount
            << ","
            << stats.qCount
            << ","
            << stats.bdBalance
            << ","
            << stats.pqBalance
            << ","
            << stats.eligibleEntropy
            << ","
            << maximumMessageCharacters
            << "\n";
    }
}


// ============================================================
// EXPERIMENT CSV
// ============================================================

void writeExperimentCsvHeader(
    std::ofstream& file
)
{
    file
        << "run_number,"
        << "cover_file,"
        << "category,"
        << "message_length,"
        << "payload_bits,"
        << "message_number,"
        << "utc_time,"
        << "planet_1,"
        << "planet_2,"
        << "distance_1_km,"
        << "distance_2_km,"
        << "distance_1_km_rounded,"
        << "distance_2_km_rounded,"
        << "celestial_seed,"
        << "cover_characters,"
        << "cover_words,"
        << "eligible_positions,"
        << "capacity_use_percent,"
        << "changed_characters,"
        << "cover_modification_percent,"
        << "eligible_modification_percent,"
        << "changed_words,"
        << "b_to_d,"
        << "d_to_b,"
        << "p_to_q,"
        << "q_to_p,"
        << "original_b,"
        << "original_d,"
        << "original_p,"
        << "original_q,"
        << "encoded_b,"
        << "encoded_d,"
        << "encoded_p,"
        << "encoded_q,"
        << "original_bd_balance,"
        << "encoded_bd_balance,"
        << "original_pq_balance,"
        << "encoded_pq_balance,"
        << "original_eligible_entropy,"
        << "encoded_eligible_entropy,"
        << "decode_pass,"
        << "deterministic_repeat_pass,"
        << "wrong_seed_rejected,";

    // Four columns per near-miss kind, e.g.
    // nm_msgnum_plus1_seed, nm_msgnum_plus1_collision,
    // nm_msgnum_plus1_ber_percent, nm_msgnum_plus1_outcome
    for (const char* kind : NEAR_MISS_KINDS)
    {
        const std::string prefix = std::string("nm_") + kind;

        file
            << prefix << "_seed,"
            << prefix << "_collision,"
            << prefix << "_ber_percent,"
            << prefix << "_outcome,";
    }

    file
        << "runtime_ms,"
        << "message_file,"
        << "encoded_file,"
        << "status,"
        << "error_message\n";
}

// ------------------------------------------------------------
// formatExactDouble: write a double with 17 significant digits.
//
// 17 significant digits are always enough to get back the exact
// same double when the text is read again, so every distance in
// the CSV can be fed back into the seed calculation.
// ------------------------------------------------------------
std::string formatExactDouble(double value)
{
    std::ostringstream text;

    text
        << std::setprecision(17)
        << value;

    return text.str();
}

void writeExperimentCsvRow(
    std::ofstream& file,
    const ExperimentResult& r
)
{
    file
        << r.runNumber
        << ","
        << csvEscape(r.coverFile)
        << ","
        << csvEscape(r.category)
        << ","
        << r.messageLength
        << ","
        << r.payloadBits
        << ","
        << r.messageNumber
        << ","
        << csvEscape(r.utcTime)
        << ","
        << csvEscape(r.planet1)
        << ","
        << csvEscape(r.planet2)
        << ","
        << formatExactDouble(r.distance1Km)
        << ","
        << formatExactDouble(r.distance2Km)
        << ","
        << cdp::roundDistanceKm(r.distance1Km)
        << ","
        << cdp::roundDistanceKm(r.distance2Km)
        << ","
        << r.celestialSeed
        << ","
        << r.originalStats.totalCharacters
        << ","
        << r.originalStats.wordCount
        << ","
        << r.originalStats.eligibleCharacters
        << ","
        << r.capacityUsePercent
        << ","
        << r.mutationStats.changedCharacters
        << ","
        << r.coverModificationPercent
        << ","
        << r.eligibleModificationPercent
        << ","
        << r.mutationStats.changedWords
        << ","
        << r.mutationStats.bToD
        << ","
        << r.mutationStats.dToB
        << ","
        << r.mutationStats.pToQ
        << ","
        << r.mutationStats.qToP
        << ","
        << r.originalStats.bCount
        << ","
        << r.originalStats.dCount
        << ","
        << r.originalStats.pCount
        << ","
        << r.originalStats.qCount
        << ","
        << r.encodedStats.bCount
        << ","
        << r.encodedStats.dCount
        << ","
        << r.encodedStats.pCount
        << ","
        << r.encodedStats.qCount
        << ","
        << r.originalStats.bdBalance
        << ","
        << r.encodedStats.bdBalance
        << ","
        << r.originalStats.pqBalance
        << ","
        << r.encodedStats.pqBalance
        << ","
        << r.originalStats.eligibleEntropy
        << ","
        << r.encodedStats.eligibleEntropy
        << ","
        << (r.decodePass ? "PASS" : "FAIL")
        << ","
        << (
            r.deterministicRepeatPass
            ? "PASS"
            : "FAIL"
        )
        << ","
        << (
            r.wrongSeedRejected
            ? "PASS"
            : "FAIL"
        )
        << ",";

    // Near-miss columns. Rows without near-miss results (for
    // example an experiment that failed early) get empty cells.
    for (std::size_t k = 0; k < NEAR_MISS_COUNT; ++k)
    {
        if (k < r.nearMisses.size())
        {
            const NearMissResult& nm = r.nearMisses[k];

            file
                << nm.seed << ","
                << (nm.seedCollision ? "true" : "false") << ","
                << nm.bitErrorRatePercent << ","
                << nm.decodeOutcome << ",";
        }
        else
        {
            file << ",,,,";
        }
    }

    file
        << r.runtimeMilliseconds
        << ","
        << csvEscape(r.messageFile)
        << ","
        << csvEscape(r.encodedFile)
        << ","
        << r.status
        << ","
        << csvEscape(r.errorMessage)
        << "\n";
}


// ============================================================
// SUMMARY STATISTICS
// ============================================================

double mean(
    const std::vector<double>& values
)
{
    if (values.empty())
    {
        return 0.0;
    }

    return
        std::accumulate(
            values.begin(),
            values.end(),
            0.0
        )
        /
        static_cast<double>(
            values.size()
        );
}

double median(
    std::vector<double> values
)
{
    if (values.empty())
    {
        return 0.0;
    }

    std::sort(
        values.begin(),
        values.end()
    );

    const std::size_t middle =
        values.size() / 2;

    if (values.size() % 2 == 1)
    {
        return
            values[middle];
    }

    return
        (
            values[middle - 1] +
            values[middle]
        )
        / 2.0;
}

void writeSummary(
    const fs::path& path,
    std::uint64_t masterSeed,
    std::size_t coverCount,
    std::size_t runsPerCover,
    const std::vector<ExperimentResult>& results
)
{
    std::ofstream file(path);

    if (!file)
    {
        throw std::runtime_error(
            "Could not create session_summary.txt"
        );
    }

    std::size_t decodePasses = 0;
    std::size_t deterministicPasses = 0;
    std::size_t wrongSeedPasses = 0;

    std::vector<double>
        modificationRates;

    std::vector<double>
        eligibleModificationRates;

    std::vector<double>
        capacityRates;

    std::vector<double>
        runtimes;

    std::vector<double>
        changedWords;

    for (
        const ExperimentResult& r :
        results
    )
    {
        if (r.decodePass)
        {
            ++decodePasses;
        }

        if (r.deterministicRepeatPass)
        {
            ++deterministicPasses;
        }

        if (r.wrongSeedRejected)
        {
            ++wrongSeedPasses;
        }

        modificationRates.push_back(
            r.coverModificationPercent
        );

        eligibleModificationRates.push_back(
            r.eligibleModificationPercent
        );

        capacityRates.push_back(
            r.capacityUsePercent
        );

        runtimes.push_back(
            r.runtimeMilliseconds
        );

        changedWords.push_back(
            static_cast<double>(
                r.mutationStats.changedWords
            )
        );
    }

    file
        << "CDP TESTING & DETECTION TOOLKIT\n"
        << "SESSION SUMMARY\n"
        << "==========================================\n\n";

    file
        << "Master random seed: "
        << masterSeed
        << "\n";

    file
        << "Cover files tested: "
        << coverCount
        << "\n";

    file
        << "Runs per cover: "
        << runsPerCover
        << "\n";

    file
        << "Total experiments: "
        << results.size()
        << "\n\n";

    file
        << "Correct-seed decode passes: "
        << decodePasses
        << " / "
        << results.size()
        << "\n";

    file
        << "Deterministic repeat passes: "
        << deterministicPasses
        << " / "
        << results.size()
        << "\n";

    file
        << "Wrong-seed rejection passes: "
        << wrongSeedPasses
        << " / "
        << results.size()
        << "\n";

    std::size_t errorCount = 0;

    for (const ExperimentResult& r : results)
    {
        if (r.status != "OK")
        {
            ++errorCount;
        }
    }

    file
        << "Experiments with errors: "
        << errorCount
        << "\n\n";

    file
        << std::fixed
        << std::setprecision(6);

    file
        << "Mean cover modification %: "
        << mean(
            modificationRates
        )
        << "\n";

    file
        << "Median cover modification %: "
        << median(
            modificationRates
        )
        << "\n";

    file
        << "Mean eligible-position modification %: "
        << mean(
            eligibleModificationRates
        )
        << "\n";

    file
        << "Mean capacity use %: "
        << mean(
            capacityRates
        )
        << "\n";

    file
        << "Mean changed words: "
        << mean(
            changedWords
        )
        << "\n";

    file
        << "Mean runtime per experiment (ms): "
        << mean(
            runtimes
        )
        << "\n";

    // --------------------------------------------------------
    // NEAR-MISS WRONG SEEDS
    // --------------------------------------------------------
    //
    // For each kind: how often the near miss produced the real
    // seed (a collision), and the bit-error rate (BER) of the
    // others. A placement that hides the message well should
    // give about 50%; the check range is 40-60%.
    //
    file
        << "\nNEAR-MISS WRONG SEEDS\n"
        << "------------------------------------------\n"
        << "BER = percentage of message bits that differ when read with the near-miss seed.\n"
        << "Collisions (near miss gives the real seed) are reported separately and excluded from BER.\n\n";

    std::size_t totalOutsideRange = 0;
    std::size_t totalRecovered = 0;

    for (std::size_t k = 0; k < NEAR_MISS_COUNT; ++k)
    {
        std::size_t tested = 0;
        std::size_t collisions = 0;
        std::size_t outsideRange = 0;
        std::size_t recoveredMessages = 0;
        std::vector<double> rates;

        for (const ExperimentResult& r : results)
        {
            if (k >= r.nearMisses.size())
            {
                continue;
            }

            const NearMissResult& nm = r.nearMisses[k];
            ++tested;

            if (nm.seedCollision)
            {
                ++collisions;
                continue;
            }

            rates.push_back(nm.bitErrorRatePercent);

            if (nm.bitErrorRatePercent < 40.0 || nm.bitErrorRatePercent > 60.0)
            {
                ++outsideRange;
            }

            if (nm.decodeOutcome == "recovered")
            {
                ++recoveredMessages;
            }
        }

        totalOutsideRange += outsideRange;
        totalRecovered += recoveredMessages;

        const double minRate =
            rates.empty() ? 0.0 : *std::min_element(rates.begin(), rates.end());
        const double maxRate =
            rates.empty() ? 0.0 : *std::max_element(rates.begin(), rates.end());

        file
            << NEAR_MISS_KINDS[k] << ":\n"
            << "  tested: " << tested << "\n"
            << "  seed collisions: " << collisions
            << " (" << calculatePercent(collisions, tested) << "%)\n"
            << "  BER mean / min / max (%): "
            << mean(rates) << " / " << minRate << " / " << maxRate << "\n"
            << "  BER outside 40-60%: " << outsideRange << "\n"
            << "  original message recovered (non-collision): " << recoveredMessages << "\n";
    }

    file
        << "\nAll near misses: BER outside 40-60%: " << totalOutsideRange
        << ", messages recovered without a collision: " << totalRecovered << "\n";

    file
        << "\nNOTES\n"
        << "------------------------------------------\n"
        << "The celestial seed method tested here is experimental.\n"
        << "Public planetary data should not be treated as cryptographic secrecy.\n"
        << "A PASS means the implementation behaved as expected in this test.\n"
        << "It does not establish security or undetectability.\n";
}


// ============================================================
// COMMAND-LINE HELP
// ============================================================

void printHelp()
{
    std::cout
        << "CDP-Toolkit: Phase 2 batch experiments\n"
        << "\n"
        << "Run with no options to be asked for each setting, or give:\n"
        << "  --project FOLDER   CDP folder with dataset/synthetic-covers and kernels/ (default .)\n"
        << "  --runs N           Runs per cover, 1-20 (default 5)\n"
        << "  --seed N           Master random seed; 0 = new random session (default 0)\n"
        << "  --out FOLDER       Where session folders go (default <project>/toolkit_results)\n"
        << "  --help             Show this help\n"
        << "\n"
        << "Example (reproduces the published Phase 2 session):\n"
        << "  CDP-Toolkit.exe --project . --runs 5 --seed 2672600482584227309\n"
        << "\n"
        << "Exit code 0 = every experiment ran and passed every check.\n";
}

// Prints a prompt and reads one line from the keyboard.
std::string askLine(const std::string& prompt)
{
    std::cout << prompt;

    std::string line;
    std::getline(std::cin, line);

    return line;
}

// Removes spaces and tabs at both ends of a typed answer.
std::string trimSpaces(const std::string& text)
{
    const std::size_t first = text.find_first_not_of(" \t\r\n");

    if (first == std::string::npos)
    {
        return "";
    }

    const std::size_t last = text.find_last_not_of(" \t\r\n");

    return text.substr(first, last - first + 1);
}


// ============================================================
// MAIN PROGRAM
// ============================================================

int main(int argc, char* argv[])
{
    try
    {
        // ----------------------------------------------------
        // COMMAND-LINE OPTIONS
        // ----------------------------------------------------
        //
        // With no options at all, the toolkit asks for each
        // setting (the original interactive behaviour).
        //
        const cdp::cli::Options options =
            cdp::cli::parse(
                argc,
                argv,
                { "project", "runs", "seed", "out" }
            );

        if (options.help)
        {
            printHelp();
            return 0;
        }

        const bool interactive = (argc == 1);

        std::cout
            << "CDP TESTING & DETECTION TOOLKIT\n"
            << "VERSION 0.4 - 100 COVER BATCH RUNNER\n"
            << "==========================================\n\n";

        // ----------------------------------------------------
        // PROJECT FOLDER
        // ----------------------------------------------------

        std::string projectInput;

        if (interactive)
        {
            projectInput =
                askLine(
                    "Enter your ORIGINAL CDP project folder.\n"
                    "\n"
                    "It must contain:\n"
                    "  dataset/synthetic-covers/\n"
                    "  kernels/naif0012.tls\n"
                    "  kernels/de440.bsp\n"
                    "\n"
                    "Paste folder path here:\n> "
                );
        }
        else
        {
            projectInput =
                cdp::cli::getString(options, "project", ".");
        }

        projectInput =
            removeQuotes(
                trimSpaces(projectInput)
            );

        if (projectInput.empty())
        {
            throw std::runtime_error(
                "No project folder was entered."
            );
        }

        const fs::path projectFolder =
            fs::path(
                projectInput
            );

        // Preferred GitHub repository layout.
        fs::path coversFolder =
            projectFolder /
            "dataset" /
            "synthetic-covers";

        // Backward compatibility for the original local test layout.
        if (!fs::exists(coversFolder))
        {
            const fs::path legacyCoversFolder =
                projectFolder /
                "covers";

            if (fs::exists(legacyCoversFolder))
            {
                coversFolder =
                    legacyCoversFolder;
            }
        }

        const fs::path leapsecondsKernel =
            projectFolder /
            "kernels" /
            "naif0012.tls";

        const fs::path ephemerisKernel =
            projectFolder /
            "kernels" /
            "de440.bsp";

        if (!fs::exists(leapsecondsKernel))
        {
            throw std::runtime_error(
                "Missing kernel: " +
                leapsecondsKernel.string()
            );
        }

        if (!fs::exists(ephemerisKernel))
        {
            throw std::runtime_error(
                "Missing kernel: " +
                ephemerisKernel.string()
            );
        }

        // ----------------------------------------------------
        // DISCOVER ALL COVER FILES
        // ----------------------------------------------------

        std::vector<fs::path> covers =
            discoverCoverFiles(
                coversFolder
            );

        std::cout
            << "\nCover files discovered: "
            << covers.size()
            << "\n";

        if (covers.size() < 100)
        {
            throw std::runtime_error(
                "At least 100 .txt cover files are required "
                "inside the covers folder."
            );
        }

        if (covers.size() != 100)
        {
            std::cout
                << "NOTE: This toolkit tests every .txt file found.\n"
                << "You currently have "
                << covers.size()
                << " covers, so all "
                << covers.size()
                << " will be tested.\n";
        }

        // ----------------------------------------------------
        // RUNS PER COVER
        // ----------------------------------------------------

        std::size_t runsPerCover = 5;

        if (interactive)
        {
            const std::string runsInput =
                trimSpaces(
                    askLine("\nRuns per cover [default 5, range 1-20]:\n> ")
                );

            if (!runsInput.empty())
            {
                runsPerCover =
                    static_cast<std::size_t>(
                        cdp::cli::parseUint64(runsInput, "runs")
                    );
            }
        }
        else
        {
            runsPerCover =
                static_cast<std::size_t>(
                    cdp::cli::getUint64(options, "runs", 5)
                );
        }

        if (
            runsPerCover < 1 ||
            runsPerCover > 20
        )
        {
            throw std::runtime_error(
                "Runs per cover must be between 1 and 20."
            );
        }

        const std::size_t totalExperiments =
            covers.size() *
            runsPerCover;

        std::cout
            << "\nTotal experiments this session: "
            << totalExperiments
            << "\n";

        // ----------------------------------------------------
        // MASTER RANDOM SEED
        // ----------------------------------------------------

        std::uint64_t masterSeed = 0;

        if (interactive)
        {
            const std::string seedInput =
                trimSpaces(
                    askLine("\nMaster random seed [0 = create a new random session]:\n> ")
                );

            if (!seedInput.empty())
            {
                masterSeed =
                    cdp::cli::parseUint64(seedInput, "seed");
            }
        }
        else
        {
            masterSeed =
                cdp::cli::getUint64(options, "seed", 0);
        }

        // 0 means "make up a new random session".
        if (masterSeed == 0)
        {
            std::random_device device;

            const std::uint64_t timePart =
                static_cast<std::uint64_t>(
                    std::chrono::high_resolution_clock::
                    now().
                    time_since_epoch().
                    count()
                );

            const std::uint64_t randomPart =
                (
                    static_cast<std::uint64_t>(
                        device()
                    ) << 32
                )
                ^
                static_cast<std::uint64_t>(
                    device()
                );

            masterSeed =
                timePart ^
                randomPart;
        }

        std::mt19937_64 rng(
            masterSeed
        );

        cdp::fisherYatesShuffle(
            covers,
            rng
        );

        std::cout
            << "\nMaster random seed: "
            << masterSeed
            << "\n";

        // ----------------------------------------------------
        // CREATE UNIQUE SESSION OUTPUT FOLDER
        // ----------------------------------------------------

        const std::string outOption =
            cdp::cli::getString(options, "out", "");

        const fs::path resultsRoot =
            outOption.empty()
            ? projectFolder / "toolkit_results"
            : fs::path(outOption);

        fs::create_directories(
            resultsRoot
        );

        std::ostringstream folderName;

        folderName
            << "session_"
            << makeSessionTimestamp()
            << "_"
            << masterSeed;

        const fs::path sessionFolder =
            resultsRoot /
            folderName.str();

        const fs::path messagesFolder =
            sessionFolder /
            "messages";

        const fs::path encodedFolder =
            sessionFolder /
            "encoded";

        fs::create_directories(
            messagesFolder
        );

        fs::create_directories(
            encodedFolder
        );

        // ----------------------------------------------------
        // LOAD CSPICE KERNELS
        // ----------------------------------------------------

        // Report SPICE errors as C++ exceptions instead of
        // stopping the program.
        cdp::initSpiceErrors();

        cdp::loadKernel(
            leapsecondsKernel.string()
        );

        cdp::loadKernel(
            ephemerisKernel.string()
        );

        // ----------------------------------------------------
        // WRITE COVER MANIFEST DATABASE
        // ----------------------------------------------------

        const fs::path coversCsvPath =
            sessionFolder /
            "covers.csv";

        writeCoversCsv(
            coversCsvPath,
            covers
        );

        // ----------------------------------------------------
        // OPEN EXPERIMENT DATABASE
        // ----------------------------------------------------

        const fs::path experimentsCsvPath =
            sessionFolder /
            "experiments.csv";

        std::ofstream experimentFile(
            experimentsCsvPath
        );

        if (!experimentFile)
        {
            throw std::runtime_error(
                "Could not create experiments.csv"
            );
        }

        experimentFile
            << std::fixed
            << std::setprecision(8);

        writeExperimentCsvHeader(
            experimentFile
        );

        // ----------------------------------------------------
        // PREPARE RANDOMIZED / BALANCED INPUTS
        // ----------------------------------------------------

        PlanetPairRotator pairRotator(
            rng
        );

        std::unordered_set<std::string>
            usedTimes;

        std::unordered_set<std::uint64_t>
            usedMessageNumbers;

        // Five balanced payload-length bands.
        const std::vector<
            std::pair<std::size_t, std::size_t>
        > lengthBands =
        {
            {250, 299},
            {300, 349},
            {350, 399},
            {400, 449},
            {450, 500}
        };

        std::vector<ExperimentResult>
            results;

        results.reserve(
            totalExperiments
        );

        std::size_t runNumber = 0;

        // ----------------------------------------------------
        // TEST EVERY COVER
        // ----------------------------------------------------

        for (
            std::size_t coverIndex = 0;
            coverIndex < covers.size();
            ++coverIndex
        )
        {
            const fs::path coverPath =
                covers[coverIndex];

            // If the cover cannot be read, every run for it is
            // recorded as an ERROR row instead of stopping the
            // whole session.
            std::string coverText;
            std::string coverError;

            try
            {
                coverText =
                    cdp::readTextFile(
                        coverPath
                    );
            }
            catch (const std::exception& error)
            {
                coverError = error.what();
            }

            const TextStatistics originalStats =
                analyzeText(
                    coverText
                );

            const std::string category =
                inferCategory(
                    coverPath
                );

            for (
                std::size_t repeat = 0;
                repeat < runsPerCover;
                ++repeat
            )
            {
                ++runNumber;

                const auto started =
                    std::chrono::steady_clock::now();

                ExperimentResult result;

                result.runNumber =
                    runNumber;

                result.coverFile =
                    coverPath.filename().string();

                result.category =
                    category;

                result.originalStats =
                    originalStats;

                // --------------------------------------------
                // RUN THE EXPERIMENT
                // --------------------------------------------
                //
                // Any exception (for example a cover that is too
                // small, or a SPICE error) is recorded in this
                // experiment's row, and the session continues.
                //
                try
                {
                    if (!coverError.empty())
                    {
                        throw std::runtime_error(coverError);
                    }

                    // --------------------------------------------
                    // BALANCED MESSAGE LENGTH
                    // --------------------------------------------

                    const std::size_t bandIndex =
                        (runNumber - 1) %
                        lengthBands.size();

                    const std::size_t requestedLength =
                        static_cast<std::size_t>(
                            randomInRange(
                                rng,
                                lengthBands[bandIndex].first,
                                lengthBands[bandIndex].second
                            )
                        );

                    const std::string message =
                        generateUniqueTestMessage(
                            requestedLength,
                            rng,
                            static_cast<std::uint64_t>(
                                runNumber
                            )
                        );

                    result.messageLength =
                        message.size();

                    result.payloadBits =
                        32 +
                        message.size() * 8;

                    if (
                        result.payloadBits >
                        originalStats.eligibleCharacters
                    )
                    {
                        throw std::runtime_error(
                            "Cover capacity failure for " +
                            coverPath.filename().string() +
                            ". Eligible positions: " +
                            std::to_string(
                                originalStats.eligibleCharacters
                            ) +
                            ", bits required: " +
                            std::to_string(
                                result.payloadBits
                            )
                        );
                    }

                    result.capacityUsePercent =
                        calculatePercent(
                            result.payloadBits,
                            originalStats.eligibleCharacters
                        );

                    // --------------------------------------------
                    // UNIQUE MESSAGE NUMBER
                    // --------------------------------------------

                    for (;;)
                    {
                        const std::uint64_t candidate =
                            randomInRange(
                                rng,
                                1,
                                4000000000ULL
                            );

                        if (
                            usedMessageNumbers.insert(
                                candidate
                            ).second
                        )
                        {
                            result.messageNumber =
                                candidate;

                            break;
                        }
                    }

                    // --------------------------------------------
                    // UNIQUE RANDOM DATE/TIME
                    // --------------------------------------------

                    result.utcTime =
                        generateRandomUtcTime(
                            rng,
                            usedTimes
                        );

                    const double et =
                        cdp::utcToEt(
                            result.utcTime
                        );

                    // --------------------------------------------
                    // ROTATING PLANET PAIR
                    // --------------------------------------------

                    const PlanetPair pair =
                        pairRotator.next();

                    result.planet1 =
                        pair.first;

                    result.planet2 =
                        pair.second;

                    result.distance1Km =
                        cdp::getPlanetDistance(
                            result.planet1.c_str(),
                            et
                        );

                    result.distance2Km =
                        cdp::getPlanetDistance(
                            result.planet2.c_str(),
                            et
                        );

                    // --------------------------------------------
                    // DERIVE CELESTIAL SEED
                    // --------------------------------------------

                    result.celestialSeed =
                        cdp::deriveCelestialSeed(
                            result.distance1Km,
                            result.distance2Km,
                            result.messageNumber
                        );

                    // --------------------------------------------
                    // ENCODE
                    // --------------------------------------------

                    const std::string encoded =
                        cdp::encodeMessage(
                            coverText,
                            message,
                            result.celestialSeed
                        );

                    result.encodedStats =
                        analyzeText(
                            encoded
                        );

                    result.mutationStats =
                        analyzeMutations(
                            coverText,
                            encoded
                        );

                    result.coverModificationPercent =
                        calculatePercent(
                            result.mutationStats.changedCharacters,
                            originalStats.totalCharacters
                        );

                    result.eligibleModificationPercent =
                        calculatePercent(
                            result.mutationStats.changedCharacters,
                            originalStats.eligibleCharacters
                        );

                    // --------------------------------------------
                    // CORRECT-SEED DECODE TEST
                    // --------------------------------------------

                    const std::string recovered =
                        cdp::decodeMessage(
                            encoded,
                            result.celestialSeed
                        );

                    result.decodePass =
                        recovered ==
                        message;

                    // --------------------------------------------
                    // DETERMINISTIC REPEAT TEST
                    // --------------------------------------------

                    const std::string repeatedEncoding =
                        cdp::encodeMessage(
                            coverText,
                            message,
                            result.celestialSeed
                        );

                    result.deterministicRepeatPass =
                        repeatedEncoding ==
                        encoded;

                    // --------------------------------------------
                    // NEAR-MISS WRONG-SEED NEGATIVE CONTROLS
                    // --------------------------------------------
                    //
                    // Five seeds that are "almost right":
                    //
                    //   msgnum_plus1 / msgnum_minus1 : messageNum +/- 1
                    //   time_plus1s  / time_minus1s  : one second later/earlier
                    //   planets_swapped              : planet 1 and 2 swapped
                    //
                    // (One second of ephemeris time is used for +/- 1 s.)
                    //

                    const std::uint64_t nearMissSeeds[NEAR_MISS_COUNT] =
                    {
                        cdp::deriveCelestialSeed(
                            result.distance1Km,
                            result.distance2Km,
                            result.messageNumber + 1
                        ),
                        cdp::deriveCelestialSeed(
                            result.distance1Km,
                            result.distance2Km,
                            result.messageNumber - 1
                        ),
                        cdp::deriveCelestialSeed(
                            cdp::getPlanetDistance(result.planet1.c_str(), et + 1.0),
                            cdp::getPlanetDistance(result.planet2.c_str(), et + 1.0),
                            result.messageNumber
                        ),
                        cdp::deriveCelestialSeed(
                            cdp::getPlanetDistance(result.planet1.c_str(), et - 1.0),
                            cdp::getPlanetDistance(result.planet2.c_str(), et - 1.0),
                            result.messageNumber
                        ),
                        cdp::deriveCelestialSeed(
                            result.distance2Km,
                            result.distance1Km,
                            result.messageNumber
                        )
                    };

                    result.wrongSeedRejected = true;

                    for (std::size_t k = 0; k < NEAR_MISS_COUNT; ++k)
                    {
                        const NearMissResult nearMiss =
                            evaluateNearMiss(
                                NEAR_MISS_KINDS[k],
                                nearMissSeeds[k],
                                result.celestialSeed,
                                encoded,
                                message
                            );

                        // A collision recovers the message by
                        // construction; it is reported, not failed.
                        if (!nearMiss.seedCollision &&
                            nearMiss.decodeOutcome == "recovered")
                        {
                            result.wrongSeedRejected = false;
                        }

                        result.nearMisses.push_back(nearMiss);
                    }

                    // --------------------------------------------
                    // SAVE MESSAGE + ENCODED SAMPLE
                    // --------------------------------------------

                    std::ostringstream stem;

                    stem
                        << "run_"
                        << std::setw(4)
                        << std::setfill('0')
                        << runNumber;

                    const fs::path messagePath =
                        messagesFolder /
                        (
                            stem.str() +
                            "_message.txt"
                        );

                    const fs::path encodedPath =
                        encodedFolder /
                        (
                            stem.str() +
                            "_encoded.txt"
                        );

                    cdp::writeTextFile(
                        messagePath,
                        message
                    );

                    cdp::writeTextFile(
                        encodedPath,
                        encoded
                    );

                    result.messageFile =
                        fs::relative(
                            messagePath,
                            sessionFolder
                        ).generic_string();

                    result.encodedFile =
                        fs::relative(
                            encodedPath,
                            sessionFolder
                        ).generic_string();
                }
                catch (const std::exception& error)
                {
                    result.status = "ERROR";
                    result.errorMessage = error.what();
                    result.decodePass = false;
                    result.deterministicRepeatPass = false;
                    result.wrongSeedRejected = false;

                    std::cout
                        << "Run " << runNumber << " (" << result.coverFile
                        << ") ERROR: " << error.what() << "\n";
                }

                // --------------------------------------------
                // RUNTIME
                // --------------------------------------------

                const auto finished =
                    std::chrono::steady_clock::now();

                result.runtimeMilliseconds =
                    std::chrono::duration<
                        double,
                        std::milli
                    >(
                        finished -
                        started
                    ).count();

                // --------------------------------------------
                // WRITE DATABASE ROW IMMEDIATELY
                // --------------------------------------------
                //
                // Writing each row immediately protects most
                // completed results if a later run fails.
                //

                writeExperimentCsvRow(
                    experimentFile,
                    result
                );

                experimentFile.flush();

                results.push_back(
                    result
                );

                // --------------------------------------------
                // PROGRESS DISPLAY
                // --------------------------------------------

                if (
                    runNumber == 1 ||
                    runNumber %
                        std::max<std::size_t>(
                            1,
                            totalExperiments / 20
                        )
                        == 0 ||
                    runNumber ==
                        totalExperiments
                )
                {
                    const double progress =
                        calculatePercent(
                            runNumber,
                            totalExperiments
                        );

                    std::cout
                        << "Progress: "
                        << runNumber
                        << " / "
                        << totalExperiments
                        << "  ("
                        << std::fixed
                        << std::setprecision(1)
                        << progress
                        << "%)"
                        << "\n";
                }
            }
        }

        experimentFile.close();

        // ----------------------------------------------------
        // SESSION SUMMARY
        // ----------------------------------------------------

        const fs::path summaryPath =
            sessionFolder /
            "session_summary.txt";

        writeSummary(
            summaryPath,
            masterSeed,
            covers.size(),
            runsPerCover,
            results
        );

        // ----------------------------------------------------
        // FINAL CONSOLE SUMMARY
        // ----------------------------------------------------

        std::size_t decodePasses = 0;
        std::size_t repeatPasses = 0;
        std::size_t wrongSeedPasses = 0;
        std::size_t errorCount = 0;

        for (
            const ExperimentResult& result :
            results
        )
        {
            if (result.status != "OK")
            {
                ++errorCount;
            }

            if (result.decodePass)
            {
                ++decodePasses;
            }

            if (
                result.deterministicRepeatPass
            )
            {
                ++repeatPasses;
            }

            if (
                result.wrongSeedRejected
            )
            {
                ++wrongSeedPasses;
            }
        }

        std::cout
            << "\n\nSESSION COMPLETE\n"
            << "==========================================\n";

        std::cout
            << "Covers tested:               "
            << covers.size()
            << "\n";

        std::cout
            << "Experiments completed:       "
            << results.size()
            << "\n";

        std::cout
            << "Correct-seed decode passes:  "
            << decodePasses
            << " / "
            << results.size()
            << "\n";

        std::cout
            << "Repeatability passes:        "
            << repeatPasses
            << " / "
            << results.size()
            << "\n";

        std::cout
            << "Wrong-seed rejection passes: "
            << wrongSeedPasses
            << " / "
            << results.size()
            << "\n";

        std::cout
            << "Experiments with errors:     "
            << errorCount
            << "\n";

        std::cout
            << "\nResearch database created at:\n"
            << sessionFolder.string()
            << "\n";

        std::cout
            << "\nFiles created:\n"
            << "  experiments.csv\n"
            << "  covers.csv\n"
            << "  session_summary.txt\n"
            << "  messages/\n"
            << "  encoded/\n";

        std::cout
            << "\nIMPORTANT:\n"
            << "These results measure implementation behavior.\n"
            << "They do not prove cryptographic security or "
            << "undetectability.\n";

        // ----------------------------------------------------
        // CLEAN UP CSPICE
        // ----------------------------------------------------

        cdp::unloadAllKernels();

        // Exit code 1 if anything failed, so scripts can tell.
        if (
            errorCount != 0 ||
            decodePasses !=
                results.size() ||
            repeatPasses !=
                results.size() ||
            wrongSeedPasses !=
                results.size()
        )
        {
            return 1;
        }
    }
    catch (
        const std::exception& error
    )
    {
        std::cerr
            << "\nERROR:\n"
            << error.what()
            << "\n";

        cdp::unloadAllKernels();

        return 1;
    }

    return 0;
}
