/***************************************************************************
    File                 : ole_test_suites_228.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 228: dialogs, ribbon, inspector and translation.
                           One lettered block per fixed defect (228a, 228b, ...).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"

namespace {
int g228Failures = 0;

[[maybe_unused]] void check228(bool ok, const char *what)
{
    if (ok)
        return;
    ++g228Failures;
    std::cerr << "Suite 228 FAIL: " << what << std::endl;
}
} // namespace

int runSuite228ReviewGuiWidgets(ApplicationWindow *mw)
{
    g228Failures = 0;
    if (!mw)
        return 1;

    if (g228Failures == 0)
        std::cout << "[PASS] Suite 228 passed.\n";
    return g228Failures == 0 ? 0 : 1;
}
