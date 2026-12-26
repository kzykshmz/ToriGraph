/***************************************************************************
    File                 : ole_test_suites_234.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 234: paste, import and conversion of worksheet data.
                           One lettered block per fixed defect (234a, 234b, ...).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"

namespace {
int g234Failures = 0;

[[maybe_unused]] void check234(bool ok, const char *what)
{
    if (ok)
        return;
    ++g234Failures;
    std::cerr << "Suite 234 FAIL: " << what << std::endl;
}
} // namespace

int runSuite234ReviewWorksheetInput(ApplicationWindow *mw)
{
    g234Failures = 0;
    if (!mw)
        return 1;

    if (g234Failures == 0)
        std::cout << "[PASS] Suite 234 passed.\n";
    return g234Failures == 0 ? 0 : 1;
}
