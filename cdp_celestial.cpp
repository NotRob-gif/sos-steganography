// ============================================================
// CDP CELESTIAL - PLANET DISTANCES FROM NASA/JPL CSPICE
// ============================================================

#include "cdp_celestial.h"

// CSPICE is written in C.
// extern "C" allows our C++ code to call CSPICE functions.
extern "C"
{
#include "SpiceUsr.h"
}

namespace cdp
{


// ============================================================
// GET PLANET DISTANCE
// ============================================================
//
// CSPICE gives us the X/Y/Z position of a planet relative
// to Earth.
//
// vnorm_c() converts that X/Y/Z vector into one straight-line
// distance in kilometers.
//
double getPlanetDistance(
    const char* target,
    double et
)
{
    SpiceDouble position[3];
    SpiceDouble lightTime;

    spkpos_c(
        target,
        et,
        "J2000",
        "NONE",
        "EARTH",
        position,
        &lightTime
    );

    return vnorm_c(position);
}

} // namespace cdp
