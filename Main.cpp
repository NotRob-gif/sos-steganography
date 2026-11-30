#include <iostream>
#include <iomanip>
#include <fstream>
#include <filesystem>
#include <cstdint>
#include <string>
#include <vector>
#include <stdexcept>
#include "cdp_core.h"
#include "cdp_celestial.h"

// ============================================================
// CSPICE SETUP
// ============================================================
//
// CSPICE is written in C.
// extern "C" allows our C++ program to call CSPICE functions.
//
extern "C"
{
#include "SpiceUsr.h"
}


// ============================================================
// 13. COMPARE TWO ENCODED COVER FILES
// ============================================================
//
// PURPOSE:
//
// Compare:
//
// encoded_cover_msg1.txt
//
// with:
//
// encoded_cover_msg2.txt
//
// character-by-character.
//
// If changing messageNum changes the jitter positions,
// these files should NOT be identical.
//
void compareEncodedCovers(
    const std::string& file1Path,
    const std::string& file2Path
)
{
    std::string file1 =
        cdp::readTextFile(file1Path);

    std::string file2 =
        cdp::readTextFile(file2Path);


    // Both should come from the same original cover.txt,
    // so they should have exactly the same file length.
    if (file1.size() != file2.size())
    {
        std::cout
            << "\nJITTER COMPARISON ERROR\n"
            << "The encoded files have different lengths.\n";

        return;
    }


    std::size_t differences = 0;


    // Compare every character.
    for (std::size_t i = 0;
        i < file1.size();
        ++i)
    {
        if (file1[i] != file2[i])
        {
            ++differences;
        }
    }


    double differencePercent = 0.0;

    if (!file1.empty())
    {
        differencePercent =
            (
                static_cast<double>(differences)
                /
                static_cast<double>(file1.size())
                )
            * 100.0;
    }


    std::cout
        << "\nJITTER COMPARISON\n"
        << "====================================\n";

    std::cout
        << "Characters compared: "
        << file1.size()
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
    }

    else
    {
        std::cout
            << "\nRESULT: FAIL\n"
            << "The two encoded covers are identical.\n";
    }
}


// ============================================================
// MAIN PROGRAM
// ============================================================
//
// THERE SHOULD ONLY BE ONE int main() IN THIS FILE.
//
int main()
{
    try
    {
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
            !std::filesystem::exists("kernels/naif0012.tls") ||
            !std::filesystem::exists("kernels/de440.bsp")
        )
        {
            throw std::runtime_error(
                "Required SPICE kernels are missing. "
                "Run setup_dependencies.bat, then build again."
            );
        }


        // ====================================================
        // LOAD NASA/JPL SPICE KERNELS
        // ====================================================

        furnsh_c(
            "kernels/naif0012.tls"
        );

        furnsh_c(
            "kernels/de440.bsp"
        );


        // ====================================================
        // SET DATE/TIME
        // ====================================================

        SpiceDouble et;

        str2et_c(
            "2026 SEP 12 12:00:00 UTC",
            &et
        );


        // ====================================================
        // CELESTIAL PLANET PAIR
        // ====================================================

        const char* planet1 =
            "MARS BARYCENTER";

        const char* planet2 =
            "JUPITER BARYCENTER";


        SpiceDouble distance1 =
            cdp::getPlanetDistance(
                planet1,
                et
            );


        SpiceDouble distance2 =
            cdp::getPlanetDistance(
                planet2,
                et
            );


        // ====================================================
        // MESSAGE NUMBER
        // ====================================================
        //
        // Change this to 1 or 2 when creating new tests.
        //
        // Your saved encoded_cover_msg1.txt and
        // encoded_cover_msg2.txt are NOT overwritten by this.
        //
        std::uint64_t messageNum = 2;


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
                "secret.txt"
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
                "secret.txt must contain between "
                "250 and 500 characters."
            );
        }


        // ====================================================
        // LOAD COVER TEXT
        // ====================================================

        std::string coverText =
            cdp::readTextFile(
                "cover.txt"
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
        //
        // This does NOT overwrite your saved msg1/msg2 files.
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


        if (secretMessage == recoveredMessage)
        {
            std::cout
                << "SUCCESS\n"
                << "Recovered message matches "
                << "secret.txt exactly.\n";
        }

        else
        {
            std::cout
                << "FAILED\n"
                << "Recovered message does not match "
                << "secret.txt.\n";
        }


        // ====================================================
        // COMPARE SAVED MESSAGE #1 AND MESSAGE #2 COVERS
        // ====================================================
        //
        // We only run this comparison if BOTH files exist.
        //
        // This prevents an error if one of them is missing.
        //

        if (
            std::filesystem::exists(
                "encoded_cover_msg1.txt"
            )
            &&
            std::filesystem::exists(
                "encoded_cover_msg2.txt"
            )
            )
        {
            compareEncodedCovers(
                "encoded_cover_msg1.txt",
                "encoded_cover_msg2.txt"
            );
        }

        else
        {
            std::cout
                << "\nJITTER COMPARISON NOT RUN\n"
                << "encoded_cover_msg1.txt and/or "
                << "encoded_cover_msg2.txt is missing.\n";
        }


        // ====================================================
        // CLEAN UP CSPICE
        // ====================================================

        kclear_c();
    }

    catch (const std::exception& error)
    {
        std::cerr
            << "\nERROR:\n"
            << error.what()
            << "\n";

        kclear_c();

        return 1;
    }


    return 0;
}