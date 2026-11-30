#include <iostream>
#include <iomanip>
#include <fstream>
#include <filesystem>
#include <cstdint>
#include <string>
#include <vector>
#include <stdexcept>
#include "cdp_cli.h"
#include "cdp_core.h"

// All CSPICE calls go through cdp_celestial, which turns SPICE
// errors into C++ exceptions.
#include "cdp_celestial.h"


// ============================================================
// COMPARE TWO ENCODINGS (DYSLEXIC JITTER CHECK)
// ============================================================
//
// PURPOSE:
//
// The same message is encoded into the same cover twice, with
// two different message numbers, in this run. If changing the
// message number changes the jitter positions, the two encoded
// covers must NOT be identical.
//
// Returns true (PASS) if they differ.
//
bool compareEncodings(
    const std::string& encodedA,
    const std::string& encodedB,
    std::uint64_t messageNumA,
    std::uint64_t messageNumB
)
{
    // Both come from the same cover, so they have the same length.
    if (encodedA.size() != encodedB.size())
    {
        std::cout
            << "\nJITTER COMPARISON ERROR\n"
            << "The two encodings have different lengths.\n";

        return false;
    }


    std::size_t differences = 0;

    // Compare every character.
    for (std::size_t i = 0; i < encodedA.size(); ++i)
    {
        if (encodedA[i] != encodedB[i])
        {
            ++differences;
        }
    }


    double differencePercent = 0.0;

    if (!encodedA.empty())
    {
        differencePercent =
            static_cast<double>(differences) /
            static_cast<double>(encodedA.size()) *
            100.0;
    }


    std::cout
        << "\nJITTER COMPARISON (messageNum "
        << messageNumA
        << " vs "
        << messageNumB
        << ")\n"
        << "====================================\n";

    std::cout
        << "Characters compared: "
        << encodedA.size()
        << "\n";

    std::cout
        << "Different positions:  "
        << differences
        << "\n";

    std::cout
        << std::fixed
        << std::setprecision(4);

    std::cout
        << "Difference percent:   "
        << differencePercent
        << "%\n";


    if (differences > 0)
    {
        std::cout
            << "\nRESULT: PASS\n"
            << "Changing messageNum produced a different "
            << "dyslexic jitter pattern.\n";

        return true;
    }

    std::cout
        << "\nRESULT: FAIL\n"
        << "The two encoded covers are identical.\n";

    return false;
}


// ============================================================
// COMMAND-LINE OPTIONS
// ============================================================
//
// Every option has a default, so running the program with no
// options reproduces the original Phase 1 experiment.
//
const char* const DEFAULT_DATE = "2026 SEP 12 12:00:00 UTC";
const char* const DEFAULT_PLANETS = "MARS BARYCENTER,JUPITER BARYCENTER";
const std::uint64_t DEFAULT_MESSAGE_NUM = 2;
const std::uint64_t DEFAULT_COMPARE_WITH = 1;
const char* const DEFAULT_MESSAGE_FILE = "sample_message.txt";
const char* const DEFAULT_COVER_FILE = "cover.txt";
const char* const DEFAULT_KERNELS = "kernels";

void printHelp()
{
    std::cout
        << "CDP-Experiment: Phase 1 celestial seed + dyslexic jitter demo\n"
        << "\n"
        << "Options (all optional):\n"
        << "  --date \"UTC\"           Date and time for the planet distances\n"
        << "                         (default \"" << DEFAULT_DATE << "\")\n"
        << "  --planets \"A,B\"        Two SPICE body names, comma separated\n"
        << "                         (default \"" << DEFAULT_PLANETS << "\")\n"
        << "  --message-num N        Message number for the main encoding (default "
        << DEFAULT_MESSAGE_NUM << ")\n"
        << "  --compare-with N       Second message number for the jitter check (default "
        << DEFAULT_COMPARE_WITH << ")\n"
        << "  --message-file PATH    Hidden message, 250-500 characters (default "
        << DEFAULT_MESSAGE_FILE << ")\n"
        << "  --cover PATH           Cover text (default " << DEFAULT_COVER_FILE << ")\n"
        << "  --kernels FOLDER       Folder with naif0012.tls and de440.bsp (default "
        << DEFAULT_KERNELS << ")\n"
        << "  --help                 Show this help\n"
        << "\n"
        << "Writes encoded_cover.txt and recovered.txt. Exit code 0 = all checks passed.\n";
}


// ============================================================
// MAIN PROGRAM
// ============================================================
//
// THERE SHOULD ONLY BE ONE int main() IN THIS FILE.
//
int main(int argc, char* argv[])
{
    try
    {
        // ====================================================
        // READ COMMAND-LINE OPTIONS
        // ====================================================

        const cdp::cli::Options options =
            cdp::cli::parse(
                argc,
                argv,
                {
                    "date", "planets", "message-num", "compare-with",
                    "message-file", "cover", "kernels"
                }
            );

        if (options.help)
        {
            printHelp();
            return 0;
        }

        const std::string utcDate =
            cdp::cli::getString(options, "date", DEFAULT_DATE);

        const std::vector<std::string> planets =
            cdp::cli::splitList(
                cdp::cli::getString(options, "planets", DEFAULT_PLANETS),
                ','
            );

        if (planets.size() != 2 || planets[0].empty() || planets[1].empty())
        {
            throw std::invalid_argument(
                "--planets needs exactly two body names separated by a comma."
            );
        }

        const std::string messageFile =
            cdp::cli::getString(options, "message-file", DEFAULT_MESSAGE_FILE);

        const std::string coverFile =
            cdp::cli::getString(options, "cover", DEFAULT_COVER_FILE);

        const std::string kernelsFolder =
            cdp::cli::getString(options, "kernels", DEFAULT_KERNELS);

        const std::string leapSecondsKernel = kernelsFolder + "/naif0012.tls";
        const std::string ephemerisKernel = kernelsFolder + "/de440.bsp";


        std::cout
            << "CDP CELESTIAL SEED + DYSLEXIC JITTER TEST\n"
            << "====================================\n\n";


        // ====================================================
        // CHECK LOCAL DEPENDENCIES
        // ====================================================
        //
        // CSPICE itself is a build-time dependency. The two kernel
        // files below are runtime dependencies and are intentionally
        // not committed to GitHub. Run setup_dependencies.bat once
        // after cloning/downloading the repository.
        //
        if (
            !std::filesystem::exists(leapSecondsKernel) ||
            !std::filesystem::exists(ephemerisKernel)
        )
        {
            throw std::runtime_error(
                "Required SPICE kernels are missing in " + kernelsFolder + ". "
                "Run setup_dependencies.bat, then build again."
            );
        }


        // ====================================================
        // LOAD NASA/JPL SPICE KERNELS
        // ====================================================

        // Report SPICE errors as C++ exceptions instead of
        // stopping the program.
        cdp::initSpiceErrors();

        cdp::loadKernel(
            leapSecondsKernel
        );

        cdp::loadKernel(
            ephemerisKernel
        );


        // ====================================================
        // SET DATE/TIME
        // ====================================================

        double et =
            cdp::utcToEt(
                utcDate
            );


        // ====================================================
        // CELESTIAL PLANET PAIR
        // ====================================================

        const std::string planet1 =
            planets[0];

        const std::string planet2 =
            planets[1];


        double distance1 =
            cdp::getPlanetDistance(
                planet1.c_str(),
                et
            );


        double distance2 =
            cdp::getPlanetDistance(
                planet2.c_str(),
                et
            );


        // ====================================================
        // MESSAGE NUMBER
        // ====================================================
        //
        std::uint64_t messageNum =
            cdp::cli::getUint64(options, "message-num", DEFAULT_MESSAGE_NUM);

        // The jitter check encodes the same message a second
        // time with this message number and compares the two.
        std::uint64_t compareMessageNum =
            cdp::cli::getUint64(options, "compare-with", DEFAULT_COMPARE_WITH);

        if (compareMessageNum == messageNum)
        {
            throw std::invalid_argument(
                "--compare-with must be different from --message-num."
            );
        }


        // ====================================================
        // GENERATE CELESTIAL SEED
        // ====================================================

        std::uint64_t seed =
            cdp::deriveCelestialSeed(
                distance1,
                distance2,
                messageNum
            );


        std::cout
            << std::fixed
            << std::setprecision(6);


        std::cout
            << "Planet 1: "
            << planet1
            << "\n";

        std::cout
            << "Distance: "
            << distance1
            << " km\n\n";


        std::cout
            << "Planet 2: "
            << planet2
            << "\n";

        std::cout
            << "Distance: "
            << distance2
            << " km\n\n";


        std::cout
            << "Message number: "
            << messageNum
            << "\n";

        std::cout
            << "Celestial seed: "
            << seed
            << "\n";


        // ====================================================
        // READ SECRET MESSAGE
        // ====================================================

        std::string secretMessage =
            cdp::readTextFile(
                messageFile
            );


        // Remove final newline if Notepad added one.
        while (
            !secretMessage.empty() &&
            (
                secretMessage.back() == '\n' ||
                secretMessage.back() == '\r'
                )
            )
        {
            secretMessage.pop_back();
        }


        // ====================================================
        // ENFORCE 250-500 CHARACTER TARGET
        // ====================================================

        if (
            secretMessage.size() < 250 ||
            secretMessage.size() > 500
            )
        {
            throw std::runtime_error(
                messageFile + " must contain between "
                "250 and 500 characters."
            );
        }


        // ====================================================
        // LOAD COVER TEXT
        // ====================================================

        std::string coverText =
            cdp::readTextFile(
                coverFile
            );


        // ====================================================
        // CAPACITY CHECK
        // ====================================================
        //
        // Each message needs a 32-bit length header plus
        // 8 bits per character, and each b/d/p/q position
        // in the cover can hold one bit.
        //
        // cdp::encodeMessage() does the same check and throws
        // if the cover is too small. This just shows the numbers.
        //

        std::size_t bitsRequired =
            32 + secretMessage.size() * 8;

        std::size_t eligiblePositions =
            cdp::findEligiblePositions(coverText).size();

        std::cout
            << "\nCAPACITY CHECK\n"
            << "====================================\n";

        std::cout
            << "Message characters: "
            << secretMessage.size()
            << "\n";

        std::cout
            << "Bits required:      "
            << bitsRequired
            << "\n";

        std::cout
            << "Eligible positions: "
            << eligiblePositions
            << "\n";

        std::cout
            << "Capacity result:    "
            << (bitsRequired <= eligiblePositions ? "PASS" : "FAIL")
            << "\n";


        // ====================================================
        // ENCODE SECRET MESSAGE
        // ====================================================

        std::string encodedCover =
            cdp::encodeMessage(
                coverText,
                secretMessage,
                seed
            );


        // Save current run.
        cdp::writeTextFile(
            "encoded_cover.txt",
            encodedCover
        );


        std::cout
            << "\nEncoded cover created:\n"
            << "encoded_cover.txt\n";


        // ====================================================
        // DECODE CURRENT RUN
        // ====================================================

        std::string recoveredMessage =
            cdp::decodeMessage(
                encodedCover,
                seed
            );


        std::cout
            << "\nDecoded message length: "
            << recoveredMessage.size()
            << " characters\n";


        cdp::writeTextFile(
            "recovered.txt",
            recoveredMessage
        );


        std::cout
            << "\nRecovered message created:\n"
            << "recovered.txt\n";


        // ====================================================
        // VERIFY CURRENT RUN
        // ====================================================

        std::cout
            << "\nVERIFICATION\n"
            << "====================================\n";


        bool allPassed = true;

        if (secretMessage == recoveredMessage)
        {
            std::cout
                << "SUCCESS\n"
                << "Recovered message matches "
                << messageFile << " exactly.\n";
        }

        else
        {
            std::cout
                << "FAILED\n"
                << "Recovered message does not match "
                << messageFile << ".\n";

            allPassed = false;
        }


        // ====================================================
        // DYSLEXIC JITTER CHECK (SAME RUN)
        // ====================================================
        //
        // Encode the same message again with a second message
        // number, check that it also decodes, and compare the
        // two encoded covers. Nothing here reads files from an
        // earlier run.
        //

        const std::uint64_t compareSeed =
            cdp::deriveCelestialSeed(
                distance1,
                distance2,
                compareMessageNum
            );

        const std::string compareEncoded =
            cdp::encodeMessage(
                coverText,
                secretMessage,
                compareSeed
            );

        if (cdp::decodeMessage(compareEncoded, compareSeed) != secretMessage)
        {
            std::cout
                << "\nFAILED: the messageNum "
                << compareMessageNum
                << " encoding did not decode correctly.\n";

            allPassed = false;
        }

        if (!compareEncodings(
                encodedCover,
                compareEncoded,
                messageNum,
                compareMessageNum))
        {
            allPassed = false;
        }


        // ====================================================
        // CLEAN UP CSPICE
        // ====================================================

        cdp::unloadAllKernels();

        // Exit code 1 if any check failed, so scripts can tell.
        if (!allPassed)
        {
            return 1;
        }
    }

    catch (const std::exception& error)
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