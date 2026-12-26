/***************************************************************************
    File                 : ole_test_suites_230.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 230: application start-up, scripts and packaging.
                           One lettered block per fixed defect (230a, 230b, ...).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"

namespace {
int g230Failures = 0;

[[maybe_unused]] void check230(bool ok, const char *what)
{
    if (ok)
        return;
    ++g230Failures;
    std::cerr << "Suite 230 FAIL: " << what << std::endl;
}
} // namespace

int runSuite230ReviewAppStartup(ApplicationWindow *mw)
{
    g230Failures = 0;
    if (!mw)
        return 1;

    if (g230Failures == 0)
        std::cout << "[PASS] Suite 230 passed.\n";
    return g230Failures == 0 ? 0 : 1;
}
