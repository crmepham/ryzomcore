// Classic+ macOS client: runs the program the patcher unpacked into the profile, from a bundle copy kept there.
//
// The .app that was downloaded is never written to (it may be signed, or read-only through App Translocation).
// The patcher (category main_exedll_osx, unpacked to <profile>/osx/) puts ryzom_client, ryzom_client.version and
// client_default.cfg there. At its start the client of the .app compares the version of that program to its own and,
// when the patched one is not older, starts it from <profile>/osx/<bundle name>.app so that it has a Dock icon
// and the focus. That copy knows the .app it came from through the environment variable RYZOM_CLASSICPLUS_APP.

#ifndef CL_MACOS_LAUNCHER_H
#define CL_MACOS_LAUNCHER_H

#include "nel/misc/types_nl.h"

#ifdef NL_OS_MAC

/// First thing in main(), before anything is opened or locked: starts the patched program instead of this one when
/// there is a newer one. Returns when this program is to go on. With the environment variable
/// RYZOM_CLASSICPLUS_LAUNCH_TEST=1 it prints its decision to stdout and exits with 0 instead.
void macLaunchPatchedProgram(int argc, char **argv);

/// True in the copy of the bundle that runs the patched program (it was started by macLaunchPatchedProgram()).
bool macIsPatchedCopy();

/// Once the working directory is the profile: keeps client_default.cfg there, the one of the patched program when
/// that is running and has one, else the one of the .app. The patcher takes the directory of this file as its root, so it
/// never writes into the .app. The player's client.cfg is never touched.
void macSyncProfileConfig();

#endif // NL_OS_MAC

#endif
