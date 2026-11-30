// ============================================================
// CDP-TESTS: CSPICE INTEGRATION TESTS
// ============================================================
//
// Checks cdp_celestial.cpp against the real CSPICE library and
// the pinned kernel files.
//
// - Compiled only by the Visual Studio project, which defines
//   CDP_WITH_SPICE and links CSPICE. The CMake build used by CI
//   leaves this file out, because CI has no kernels.
// - If the kernels are not found, the tests report SKIP.
//

#include "../cdp_celestial.h"
#include "../cdp_core.h"

#include <filesystem>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <string>

// The test helpers live in test_main.cpp.
void runTest(const char* name, const std::function<void()>& test);
void recordCheck(bool passed, int line, const char* text);

#define SPICE_CHECK(condition) recordCheck((condition), __LINE__, #condition)

namespace
{

// Find the kernels folder: the program may run from the
// repository root or from the tests folder.
std::string findKernelsFolder()
{
    for (const char* candidate : { "kernels", "../kernels" })
    {
        if (std::filesystem::exists(std::string(candidate) + "/de440.bsp") &&
            std::filesystem::exists(std::string(candidate) + "/naif0012.tls"))
        {
            return candidate;
        }
    }

    return "";
}

// Runs a statement and returns the exception message, or ""
// if nothing was thrown.
std::string errorMessageOf(const std::function<void()>& statement)
{
    try
    {
        statement();
    }
    catch (const std::runtime_error& error)
    {
        return error.what();
    }

    return "";
}

} // unnamed namespace


void runSpiceTests()
{
    const std::string kernels = findKernelsFolder();

    if (kernels.empty())
    {
        std::cout << "SKIP  CSPICE tests (kernels/ not found; run setup_dependencies.bat)\n";
        return;
    }

    cdp::initSpiceErrors();

    runTest("CSPICE: kernels load and Phase 1 distances are reproduced", [&]()
    {
        cdp::loadKernel(kernels + "/naif0012.tls");
        cdp::loadKernel(kernels + "/de440.bsp");

        const double et = cdp::utcToEt("2026 SEP 12 12:00:00 UTC");
        const double mars = cdp::getPlanetDistance("MARS BARYCENTER", et);
        const double jupiter = cdp::getPlanetDistance("JUPITER BARYCENTER", et);

        // Same whole-km values as the Phase 1 run and the golden vectors.
        SPICE_CHECK(cdp::roundDistanceKm(mars) == 266934431);
        SPICE_CHECK(cdp::roundDistanceKm(jupiter) == 913875675);
        SPICE_CHECK(cdp::deriveCelestialSeed(mars, jupiter, 2) == 2565363011890479196ULL);
    });

    runTest("CSPICE: unknown body name becomes a C++ exception", [&]()
    {
        const double et = cdp::utcToEt("2026 SEP 12 12:00:00 UTC");
        const std::string message =
            errorMessageOf([&]() { cdp::getPlanetDistance("NOT A PLANET", et); });

        SPICE_CHECK(message.find("SPICE error") != std::string::npos);
        SPICE_CHECK(message.find("NOT A PLANET") != std::string::npos);
    });

    runTest("CSPICE: invalid date becomes a C++ exception", [&]()
    {
        const std::string message =
            errorMessageOf([&]() { cdp::utcToEt("not a date at all"); });

        SPICE_CHECK(message.find("SPICE error") != std::string::npos);
    });

    runTest("CSPICE: calls work again after an error (error flag reset)", [&]()
    {
        errorMessageOf([&]() { cdp::utcToEt("not a date at all"); });

        const double et = cdp::utcToEt("2026 SEP 12 12:00:00 UTC");
        SPICE_CHECK(cdp::roundDistanceKm(cdp::getPlanetDistance("MARS BARYCENTER", et)) == 266934431);
    });

    runTest("CSPICE: missing kernel file becomes a C++ exception", [&]()
    {
        const std::string message =
            errorMessageOf([&]() { cdp::loadKernel(kernels + "/does_not_exist.bsp"); });

        SPICE_CHECK(message.find("SPICE error") != std::string::npos);
    });

    runTest("CSPICE: positions fail cleanly after unloading kernels", [&]()
    {
        const double et = cdp::utcToEt("2026 SEP 12 12:00:00 UTC");
        cdp::unloadAllKernels();

        const std::string message =
            errorMessageOf([&]() { cdp::getPlanetDistance("MARS BARYCENTER", et); });

        SPICE_CHECK(message.find("SPICE error") != std::string::npos);
    });
}
