// ============================================================
// CDP CELESTIAL - PLANET DISTANCES FROM NASA/JPL CSPICE
// ============================================================

#include "cdp_celestial.h"

#include <stdexcept>
#include <string>

// CSPICE is written in C.
// extern "C" allows our C++ code to call CSPICE functions.
extern "C"
{
#include "SpiceUsr.h"
}

namespace cdp
{

namespace
{

// ------------------------------------------------------------
// throwIfSpiceFailed
// ------------------------------------------------------------
//
// After initSpiceErrors(), CSPICE does not stop the program on
// an error. Instead it sets an internal "failed" flag and the
// function returns early. This helper checks that flag after a
// CSPICE call.
//
// If it is set, we:
//   1. read CSPICE's long error message,
//   2. reset the flag (otherwise every later CSPICE call would
//      also return immediately),
//   3. throw a C++ exception with the context and message.
//
void throwIfSpiceFailed(const std::string& context)
{
    if (!failed_c())
    {
        return;
    }

    SpiceChar message[1841];   // CSPICE's maximum long-message length + 1

    getmsg_c("LONG", sizeof(message), message);
    reset_c();

    throw std::runtime_error(
        "SPICE error in " + context + ": " + message
    );
}

} // unnamed namespace


// ============================================================
// SPICE ERROR HANDLING
// ============================================================
//
// erract_c("SET", ..., "RETURN"):
//   on an error, return to the caller instead of aborting.
//
// errprt_c("SET", ..., "NONE"):
//   do not print the error ourselves; we put the message into
//   the C++ exception instead.
//
void initSpiceErrors()
{
    SpiceChar action[] = "RETURN";
    SpiceChar printList[] = "NONE";

    erract_c("SET", 0, action);
    errprt_c("SET", 0, printList);
}


// ============================================================
// KERNELS
// ============================================================

void loadKernel(const std::string& path)
{
    furnsh_c(path.c_str());
    throwIfSpiceFailed("loading kernel " + path);
}

void unloadAllKernels()
{
    kclear_c();

    // kclear_c itself should not fail, but never leave the
    // error flag set for a later call.
    if (failed_c())
    {
        reset_c();
    }
}


// ============================================================
// UTC DATE -> EPHEMERIS TIME
// ============================================================

double utcToEt(const std::string& utc)
{
    SpiceDouble et = 0.0;

    str2et_c(utc.c_str(), &et);
    throwIfSpiceFailed("converting date \"" + utc + "\"");

    return et;
}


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
    SpiceDouble position[3] = { 0.0, 0.0, 0.0 };
    SpiceDouble lightTime = 0.0;

    spkpos_c(
        target,
        et,
        "J2000",
        "NONE",
        "EARTH",
        position,
        &lightTime
    );

    throwIfSpiceFailed(std::string("getting the position of ") + target);

    return vnorm_c(position);
}

} // namespace cdp
