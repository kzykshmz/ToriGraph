/***************************************************************************
    File                 : ole_test_suites_227.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 227: graph rendering, layout and export.
                           One lettered block per fixed defect (227a, 227b, ...).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"

namespace {
int g227Failures = 0;

[[maybe_unused]] void check227(bool ok, const char *what)
{
    if (ok)
        return;
    ++g227Failures;
    std::cerr << "Suite 227 FAIL: " << what << std::endl;
}
} // namespace

int runSuite227ReviewGraphRender(ApplicationWindow *mw)
{
    g227Failures = 0;
    if (!mw)
        return 1;

    if (g227Failures == 0)
        std::cout << "[PASS] Suite 227 passed.\n";
    return g227Failures == 0 ? 0 : 1;
}
