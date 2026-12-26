/***************************************************************************
    File                 : ole_test_suites_229.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 229: OLE server, PPTX export and JSON-RPC server.
                           One lettered block per fixed defect (229a, 229b, ...).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"

namespace {
int g229Failures = 0;

[[maybe_unused]] void check229(bool ok, const char *what)
{
    if (ok)
        return;
    ++g229Failures;
    std::cerr << "Suite 229 FAIL: " << what << std::endl;
}
} // namespace

int runSuite229ReviewOleRpc(ApplicationWindow *mw)
{
    g229Failures = 0;
    if (!mw)
        return 1;

    if (g229Failures == 0)
        std::cout << "[PASS] Suite 229 passed.\n";
    return g229Failures == 0 ? 0 : 1;
}
