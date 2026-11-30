// ============================================================
// CDP CELESTIAL - PLANET DISTANCES FROM NASA/JPL CSPICE
// ============================================================
//
// The only part of CDP that talks to CSPICE. Keeping it
// separate lets the CDP-Tests project build and run cdp_core.cpp
// without CSPICE or any kernel files.
//
// Every function here turns a CSPICE error into a C++
// std::runtime_error, so callers can use normal try/catch.
// (By default, CSPICE prints an error and ends the whole
// program, which a try/catch block cannot stop.)
//
// Used by Main.cpp and testing-toolkit/Main.cpp.
//

#pragma once

#include <string>

namespace cdp
{
    // Must be called once, before any other function here.
    // Tells CSPICE to report errors back to us instead of
    // printing them and stopping the program.
    void initSpiceErrors();

    // Loads one SPICE kernel file (for example naif0012.tls
    // or de440.bsp). Throws if the file cannot be loaded.
    void loadKernel(const std::string& path);

    // Unloads all kernels. Safe to call more than once.
    void unloadAllKernels();

    // Converts a UTC date string such as
    // "2026 SEP 12 12:00:00 UTC" into "ephemeris time" (et):
    // seconds past the J2000 epoch, which CSPICE uses for
    // positions. Needs the leap-second kernel. Throws if the
    // string is not a valid date.
    double utcToEt(const std::string& utc);

    // Straight-line distance in km from Earth to a planet or
    // barycenter (for example "MARS BARYCENTER") at time et.
    // Needs the ephemeris kernel. Throws if CSPICE reports an
    // error, for example an unknown body name.
    double getPlanetDistance(const char* target, double et);
}
