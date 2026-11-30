// ============================================================
// CDP CELESTIAL - PLANET DISTANCES FROM NASA/JPL CSPICE
// ============================================================
//
// The only part of the CDP core that needs CSPICE and the
// SPICE kernel files. Keeping it separate lets the CDP-Tests
// project build and run cdp_core.cpp without any kernels.
//
// Used by Main.cpp and testing-toolkit/Main.cpp.
//

#pragma once

namespace cdp
{
    // Straight-line distance in km from Earth to a planet or
    // barycenter (for example "MARS BARYCENTER") at time et.
    //
    // et is "ephemeris time", the seconds-past-J2000 value that
    // CSPICE's str2et_c() produces from a UTC date string.
    //
    // The SPICE kernels must be loaded with furnsh_c() first.
    // CSPICE's SpiceDouble is just another name for double.
    double getPlanetDistance(const char* target, double et);
}
