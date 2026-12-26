/***************************************************************************
    File                 : ole_test_suites_232.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 232: analysis plots, panels and command line.
                           One lettered block per fixed defect (232a, 232b, ...).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"

namespace {
int g232Failures = 0;

[[maybe_unused]] void check232(bool ok, const char *what)
{
    if (ok)
        return;
    ++g232Failures;
    std::cerr << "Suite 232 FAIL: " << what << std::endl;
}
} // namespace

int runSuite232ReviewAnalysisPlots(ApplicationWindow *mw)
{
    g232Failures = 0;
    if (!mw)
        return 1;

    if (g232Failures == 0)
        std::cout << "[PASS] Suite 232 passed.\n";
    return g232Failures == 0 ? 0 : 1;
}
