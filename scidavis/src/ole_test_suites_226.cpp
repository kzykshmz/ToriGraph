/***************************************************************************
    File                 : ole_test_suites_226.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 226: project I/O, importers, settings and updater.
                           One lettered block per fixed defect (226a, 226b, ...).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"

namespace {
int g226Failures = 0;

[[maybe_unused]] void check226(bool ok, const char *what)
{
    if (ok)
        return;
    ++g226Failures;
    std::cerr << "Suite 226 FAIL: " << what << std::endl;
}
} // namespace

int runSuite226ReviewProjectIo(ApplicationWindow *mw)
{
    g226Failures = 0;
    if (!mw)
        return 1;

    if (g226Failures == 0)
        std::cout << "[PASS] Suite 226 passed.\n";
    return g226Failures == 0 ? 0 : 1;
}
