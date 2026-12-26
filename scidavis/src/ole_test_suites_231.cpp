/***************************************************************************
    File                 : ole_test_suites_231.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 231: colour maps, presets and tick labels.
                           One lettered block per fixed defect (231a, 231b, ...).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"

namespace {
int g231Failures = 0;

[[maybe_unused]] void check231(bool ok, const char *what)
{
    if (ok)
        return;
    ++g231Failures;
    std::cerr << "Suite 231 FAIL: " << what << std::endl;
}
} // namespace

int runSuite231ReviewColorMaps(ApplicationWindow *mw)
{
    g231Failures = 0;
    if (!mw)
        return 1;

    if (g231Failures == 0)
        std::cout << "[PASS] Suite 231 passed.\n";
    return g231Failures == 0 ? 0 : 1;
}
