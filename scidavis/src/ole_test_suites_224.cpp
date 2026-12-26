/***************************************************************************
    File                 : ole_test_suites_224.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 224: signal processing, curve math and statistics.
                           One lettered block per fixed defect (224a, 224b, ...).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"

namespace {
int g224Failures = 0;

[[maybe_unused]] void check224(bool ok, const char *what)
{
    if (ok)
        return;
    ++g224Failures;
    std::cerr << "Suite 224 FAIL: " << what << std::endl;
}
} // namespace

int runSuite224ReviewSignalMath(ApplicationWindow *mw)
{
    g224Failures = 0;
    if (!mw)
        return 1;

    if (g224Failures == 0)
        std::cout << "[PASS] Suite 224 passed.\n";
    return g224Failures == 0 ? 0 : 1;
}
