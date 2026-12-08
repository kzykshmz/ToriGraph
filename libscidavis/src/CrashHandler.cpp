#include "CrashHandler.h"
#include "globals.h"

#include <QByteArray>
#include <QDir>
#include <QFileInfo>
#include <QFileInfoList>
#include <QStandardPaths>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <dbghelp.h>
#include <csignal>
#include <cwchar>
#endif
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

namespace ToriGraphCrash {

namespace {
bool g_installed = false;
QString g_dumpDirString;

#ifdef _WIN32
wchar_t g_dumpDirWide[MAX_PATH] = { 0 };
wchar_t g_versionWide[64] = L"unknown";
LPTOP_LEVEL_EXCEPTION_FILTER g_previousFilter = nullptr;

using MiniDumpWriteDumpFn = BOOL(WINAPI *)(HANDLE, DWORD, HANDLE, MINIDUMP_TYPE,
                                           PMINIDUMP_EXCEPTION_INFORMATION,
                                           PMINIDUMP_USER_STREAM_INFORMATION,
                                           PMINIDUMP_CALLBACK_INFORMATION);
//! Resolved when the handler is installed, so a crash does not have to load a DLL.
MiniDumpWriteDumpFn g_writeDump = nullptr;
//! One dump per process. An uncaught C++ exception reaches the unhandled exception filter and
//! then, through the CRT's own filter, terminate() -> abort() -> SIGABRT: the second dump had the
//! same file name (second resolution) and overwrote the first one, which has the real exception.
volatile LONG g_dumpWritten = 0;
//! Thread writing that dump and whether it has finished: a second thread crashing at the same
//! time waits for it instead of ending the process (through WER) while the file is half written.
volatile DWORD g_dumpWriterThread = 0;
volatile LONG g_dumpFinished = 0;

static bool isAddressSanitizerLoaded()
{
#if defined(__SANITIZE_ADDRESS__)
    return true;
#else
    return GetModuleHandleW(L"clang_rt.asan_dynamic-x86_64.dll") != nullptr
            || GetModuleHandleW(L"clang_rt.asan_dbg_dynamic-x86_64.dll") != nullptr;
#endif
}

static void writeDumpFile(EXCEPTION_POINTERS *exceptionPointers);

// Allocation-free dump writer so corrupted heaps never deadlock inside the handler.
static void writeMiniDump(EXCEPTION_POINTERS *exceptionPointers)
{
    if (g_dumpDirWide[0] == L'\0')
        return;
    if (InterlockedExchange(&g_dumpWritten, 1) != 0) {
        // The first (most precise) dump of this crash is written already, or being written by
        // another thread: give that one time to finish (never wait on our own thread).
        if (g_dumpWriterThread != GetCurrentThreadId()) {
            for (int i = 0; i < 200 && g_dumpFinished == 0; ++i)
                Sleep(50);
        }
        return;
    }
    g_dumpWriterThread = GetCurrentThreadId();
    writeDumpFile(exceptionPointers);
    InterlockedExchange(&g_dumpFinished, 1);
}

static void writeDumpFile(EXCEPTION_POINTERS *exceptionPointers)
{
    MiniDumpWriteDumpFn writeDump = g_writeDump;
    if (!writeDump) {
        HMODULE dbgHelp = LoadLibraryW(L"dbghelp.dll");
        if (!dbgHelp)
            return;
        writeDump = reinterpret_cast<MiniDumpWriteDumpFn>(
                GetProcAddress(dbgHelp, "MiniDumpWriteDump"));
        if (!writeDump)
            return;
    }
    SYSTEMTIME st {};
    GetSystemTime(&st);
    const DWORD pid = GetCurrentProcessId();

    wchar_t dumpPath[MAX_PATH * 2] = { 0 };
    std::swprintf(dumpPath, sizeof(dumpPath) / sizeof(wchar_t),
                  L"%ls\\ToriGraph-%ls-%04u%02u%02uT%02u%02u%02uZ-pid%lu.dmp", g_dumpDirWide,
                  g_versionWide, unsigned(st.wYear), unsigned(st.wMonth), unsigned(st.wDay),
                  unsigned(st.wHour), unsigned(st.wMinute), unsigned(st.wSecond),
                  static_cast<unsigned long>(pid));

    HANDLE hFile = CreateFileW(dumpPath, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS,
                               FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE)
        return;
    MINIDUMP_EXCEPTION_INFORMATION exInfo {};
    exInfo.ThreadId = GetCurrentThreadId();
    exInfo.ExceptionPointers = exceptionPointers;
    exInfo.ClientPointers = FALSE;

    const auto dumpType = static_cast<MINIDUMP_TYPE>(MiniDumpWithIndirectlyReferencedMemory
                                                     | MiniDumpWithThreadInfo);
    writeDump(GetCurrentProcess(), pid, hFile, dumpType, exceptionPointers ? &exInfo : nullptr,
              nullptr, nullptr);
    CloseHandle(hFile);
}

static LONG WINAPI unhandledSehFilter(EXCEPTION_POINTERS *exceptionPointers)
{
    writeMiniDump(exceptionPointers);
    if (g_previousFilter)
        return g_previousFilter(exceptionPointers);
    return EXCEPTION_CONTINUE_SEARCH;
}

// abort() (qFatal, std::terminate), CRT invalid parameters and pure virtual calls end the process
// through __fastfail / raise(SIGABRT) and never reach the unhandled exception filter. Record the
// current thread's context as a synthetic exception so the dump still shows where it happened.
static void writeMiniDumpForCurrentContext(DWORD code)
{
    // No early return here: writeMiniDump() decides. On the thread that already wrote the dump
    // (abort() after the unhandled exception filter) it returns at once; on another thread it
    // waits for that dump to be complete before abort() / TerminateProcess end the process.
    CONTEXT ctx {};
    RtlCaptureContext(&ctx);
    EXCEPTION_RECORD rec {};
    rec.ExceptionCode = code;
#if defined(_M_X64)
    rec.ExceptionAddress = reinterpret_cast<PVOID>(ctx.Rip);
#endif
    EXCEPTION_POINTERS ep { &rec, &ctx };
    writeMiniDump(&ep);
}

constexpr DWORD kAbortCode = 0xE0544701; // 'TG' abort / std::terminate
constexpr DWORD kInvalidParameterCode = 0xE0544702;
constexpr DWORD kPureCallCode = 0xE0544703;

static void __cdecl onSigAbrt(int)
{
    writeMiniDumpForCurrentContext(kAbortCode);
    // Returning from a SIGABRT handler lets abort() finish terminating the process.
}

static void __cdecl onInvalidParameter(const wchar_t *, const wchar_t *, const wchar_t *,
                                       unsigned int, uintptr_t)
{
    writeMiniDumpForCurrentContext(kInvalidParameterCode);
    // Keep the CRT's release behaviour: the process does not continue after a bad argument.
    TerminateProcess(GetCurrentProcess(), static_cast<UINT>(STATUS_INVALID_CRUNTIME_PARAMETER));
}

static void __cdecl onPureCall()
{
    writeMiniDumpForCurrentContext(kPureCallCode);
    TerminateProcess(GetCurrentProcess(), static_cast<UINT>(kPureCallCode));
}

static void pruneOldDumps(const QDir &dir, int keepCount)
{
    QFileInfoList dumps = dir.entryInfoList(QStringList() << QStringLiteral("ToriGraph-*.dmp"),
                                            QDir::Files, QDir::Time);
    for (int i = keepCount; i < dumps.size(); ++i) {
        QFile::remove(dumps[i].absoluteFilePath());
    }
}
#endif // _WIN32

} // namespace

void installCrashHandler()
{
    if (g_installed)
        return;

    if (qEnvironmentVariableIntValue("TORIGRAPH_DISABLE_CRASH_DUMP") != 0)
        return;

#ifdef _WIN32
    if (isAddressSanitizerLoaded())
        return;

    QString dirPath = qEnvironmentVariable("TORIGRAPH_CRASH_DUMP_DIR").trimmed();
    if (dirPath.isEmpty()) {
        const QString base = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
        if (base.isEmpty())
            return;
        dirPath = QDir(base).filePath(QStringLiteral("CrashDumps"));
    }

    QDir dir(dirPath);
    if (!dir.exists() && !dir.mkpath(QStringLiteral(".")))
        return;

    const QString nativeDir = QDir::toNativeSeparators(dir.absolutePath());
    const std::wstring wDir = nativeDir.toStdWString();
    if (wDir.empty() || wDir.size() >= MAX_PATH - 64)
        return;

    pruneOldDumps(dir, 10);

    wcsncpy_s(g_dumpDirWide, wDir.c_str(), _TRUNCATE);
    const std::wstring wVer = SciDAVis::versionString().trimmed().toStdWString();
    if (!wVer.empty())
        wcsncpy_s(g_versionWide, wVer.c_str(), _TRUNCATE);

    g_dumpDirString = dir.absolutePath();
    if (HMODULE dbgHelp = LoadLibraryW(L"dbghelp.dll"))
        g_writeDump = reinterpret_cast<MiniDumpWriteDumpFn>(
                GetProcAddress(dbgHelp, "MiniDumpWriteDump"));
    g_previousFilter = SetUnhandledExceptionFilter(&unhandledSehFilter);
    signal(SIGABRT, &onSigAbrt);
    _set_invalid_parameter_handler(&onInvalidParameter);
    _set_purecall_handler(&onPureCall);
    // Leave room on the main thread's stack so a stack overflow can still write its dump.
    ULONG stackGuarantee = 64 * 1024;
    SetThreadStackGuarantee(&stackGuarantee);
    g_installed = true;
#endif
}

bool isCrashHandlerInstalled()
{
    return g_installed;
}

QString crashDumpDirectory()
{
    return g_dumpDirString;
}

#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4717) // recursive on all control paths: that is the point here
#endif
static int overflowStackForSelfTest(int depth)
{
    volatile char frame[4096];
    frame[0] = static_cast<char>(depth);
    return overflowStackForSelfTest(depth + 1) + frame[0];
}
#ifdef _MSC_VER
#pragma warning(pop)
#endif

void runCrashSelfTestIfRequested()
{
    const QByteArray mode = qgetenv("TORIGRAPH_CRASH_SELFTEST").trimmed().toLower();
    if (mode.isEmpty())
        return;
    if (mode == "seh") {
        volatile int *nullPointer = nullptr;
        *nullPointer = 1;
    } else if (mode == "cxx") {
        throw std::runtime_error("TORIGRAPH_CRASH_SELFTEST=cxx");
    } else if (mode == "abort") {
        std::abort();
    } else if (mode == "stack") {
        std::fprintf(stderr, "%d\n", overflowStackForSelfTest(0));
    }
}

} // namespace ToriGraphCrash
