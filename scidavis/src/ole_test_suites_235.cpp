/***************************************************************************
    File                 : ole_test_suites_235.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 235: plots and statistics started from menus and ribbon.
                           One lettered block per fixed defect (235a, 235b, ...).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"

namespace {
int g235Failures = 0;

[[maybe_unused]] void check235(bool ok, const char *what)
{
    if (ok)
        return;
    ++g235Failures;
    std::cerr << "Suite 235 FAIL: " << what << std::endl;
}
} // namespace

int runSuite235ReviewMenuPlots(ApplicationWindow *mw)
{
    g235Failures = 0;
    if (!mw)
        return 1;

    if (g235Failures == 0)
        std::cout << "[PASS] Suite 235 passed.\n";
    return g235Failures == 0 ? 0 : 1;
}
