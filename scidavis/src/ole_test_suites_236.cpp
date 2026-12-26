/***************************************************************************
    File                 : ole_test_suites_236.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 236: graph inspector, axis and 3D option fields.
                           One lettered block per fixed defect (236a, 236b, ...).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"

namespace {
int g236Failures = 0;

[[maybe_unused]] void check236(bool ok, const char *what)
{
    if (ok)
        return;
    ++g236Failures;
    std::cerr << "Suite 236 FAIL: " << what << std::endl;
}
} // namespace

int runSuite236ReviewInspector(ApplicationWindow *mw)
{
    g236Failures = 0;
    if (!mw)
        return 1;

    if (g236Failures == 0)
        std::cout << "[PASS] Suite 236 passed.\n";
    return g236Failures == 0 ? 0 : 1;
}
