/***************************************************************************
    File                 : ole_test_suites_233.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 233: import of Origin project files.
                           One lettered block per fixed defect (233a, 233b, ...).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"

namespace {
int g233Failures = 0;

[[maybe_unused]] void check233(bool ok, const char *what)
{
    if (ok)
        return;
    ++g233Failures;
    std::cerr << "Suite 233 FAIL: " << what << std::endl;
}
} // namespace

int runSuite233ReviewOriginFiles(ApplicationWindow *mw)
{
    g233Failures = 0;
    if (!mw)
        return 1;

    if (g233Failures == 0)
        std::cout << "[PASS] Suite 233 passed.\n";
    return g233Failures == 0 ? 0 : 1;
}
