#include "ole_test_common.h"

#include <QElapsedTimer>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QThread>

#include <memory>

// =============================================================================
// Suite 116: OLE server (embedded object) persistence and lifetime regressions
//   116a Stale "SciDAVisDib" stream of storages written by older versions: the stream is
//        removed when the object is saved again, and never served instead of the current
//        picture when a storage that still holds one is loaded.
//   116b Corrupted "SciDAVisEmf" stream with a readable project: the picture is rendered again
//        from the project instead of failing Draw / GetData(CF_ENHMETAFILE) for ever.
//   116c Missing / unreadable "SciDAVisMeta" stream: the extent falls back to the size of the
//        stored EMF instead of a fixed 150 x 112.5 mm box.
//   116d Round trip of a two-layer graph with Japanese names through GetData(Embed Source).
//   116e IPersistStorage state machine (InitNew / Save / SaveCompleted / HandsOffStorage).
//   116f Empty and partially written storages, zero-size extents, absurd meta pixel sizes
//        (on-demand CF_DIB size computed without int overflow), placeholder keeps the extent.
//   116g IOleObject::GetClientSite with a null out-pointer (crashed) and without a site.
//   116h DoVerb failure paths do not leak the editor reference (object is destroyed).
// =============================================================================

#ifdef Q_OS_WIN

namespace {

int g116Failures = 0;

#define CHECK116(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] " << msg << " (line " << __LINE__ << ")" << std::endl;            \
            ++g116Failures;                                                                        \
        }                                                                                          \
    } while (0)

struct NonInteractiveGuard116
{
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    NonInteractiveGuard116()
        : prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
    }
    ~NonInteractiveGuard116()
    {
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

void pumpEvents116(int ms)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        if (t.elapsed() < ms)
            QThread::msleep(5);
    } while (t.elapsed() < ms);
}

ComPtr<IStorage> newMemStorage116()
{
    ComPtr<ILockBytes> lb;
    if (FAILED(CreateILockBytesOnHGlobal(nullptr, TRUE, &lb)) || !lb)
        return {};
    ComPtr<IStorage> stg;
    if (FAILED(StgCreateDocfileOnILockBytes(
                lb.Get(), STGM_CREATE | STGM_READWRITE | STGM_SHARE_EXCLUSIVE, 0, &stg)))
        return {};
    return stg;
}

bool writeStream116(IStorage *stg, const wchar_t *name, const QByteArray &bytes)
{
    ComPtr<IStream> s;
    if (FAILED(stg->CreateStream(name, STGM_CREATE | STGM_WRITE | STGM_SHARE_EXCLUSIVE, 0, 0, &s)))
        return false;
    ULONG written = 0;
    if (!bytes.isEmpty()
        && FAILED(s->Write(bytes.constData(), static_cast<ULONG>(bytes.size()), &written)))
        return false;
    return true;
}

bool hasStream116(IStorage *stg, const wchar_t *name)
{
    ComPtr<IStream> s;
    return SUCCEEDED(stg->OpenStream(name, nullptr, STGM_READ | STGM_SHARE_EXCLUSIVE, 0, &s));
}

bool emfValid116(const QByteArray &emf)
{
    HENHMETAFILE h = SciDAVisEmf::createHemfFromBytes(emf);
    if (!h)
        return false;
    DeleteEnhMetaFile(h);
    return true;
}

SIZEL emfFrame116(const QByteArray &emf)
{
    ENHMETAHEADER hdr{};
    if (emf.size() < int(sizeof(hdr)))
        return SIZEL{ 0, 0 };
    std::memcpy(&hdr, emf.constData(), sizeof(hdr));
    return SIZEL{ hdr.rclFrame.right - hdr.rclFrame.left, hdr.rclFrame.bottom - hdr.rclFrame.top };
}

struct Source116
{
    std::unique_ptr<ApplicationWindow> app;
    MultiLayer *ml = nullptr;
    SciDAVisOle::OleGraphPayload payload;
};

// A two-layer graph with Japanese titles, rendered and serialized as a copy for PowerPoint would.
bool makeSource116(Source116 &src, int targetLayer)
{
    src.app.reset(new ApplicationWindow());
    src.app->setHeadlessMode(true);
    src.app->applyUserSettings();
    Table *t = src.app->newTable(QStringLiteral("Ole116Tbl"), 5, 2);
    if (!t)
        return false;
    for (int r = 0; r < 5; ++r) {
        t->setCell(r, 0, double(r));
        t->setCell(r, 1, double(r * r) + 0.5);
    }
    src.ml = src.app->multilayerPlot(t, QStringList() << t->colName(1), Graph::LineSymbols);
    if (!src.ml)
        return false;
    src.ml->setWindowLabel(QStringLiteral("応力ひずみ曲線"));
    if (Graph *g1 = src.ml->layer(1))
        g1->setTitle(QStringLiteral("引張試験 日本語タイトル"));
    Graph *g2 = src.ml->addLayer(0, 0, 200, 200);
    if (!g2)
        return false;
    g2->setTitle(QStringLiteral("第二層"));
    Graph *single = (targetLayer >= 1) ? src.ml->layer(targetLayer) : nullptr;
    const OleRenderedGraph rg = SciDAVisEmf::renderMultiLayer(src.ml, single, false);
    src.payload.projectBytes = SciDAVisOle::buildEmbeddedProjectBytes(
            src.app.get(), src.ml, SciDAVisOle::EmbedScope::GraphOnly);
    src.payload.targetWindow = src.ml->name();
    src.payload.targetLayer = targetLayer;
    src.payload.emfBytes = rg.emfBytes;
    src.payload.extentHm = rg.extentHm;
    src.payload.pixelSize = rg.pixelSize;
    return !src.payload.projectBytes.isEmpty() && !src.payload.emfBytes.isEmpty();
}

void closeSource116(Source116 &src)
{
    if (src.app) {
        src.app->savedProject();
        src.app->setOleEmbeddedMode(true);
        src.app.reset();
    }
}

QByteArray metaJson116(const SciDAVisOle::OleGraphPayload &p)
{
    QJsonObject meta;
    meta[QStringLiteral("targetWindow")] = p.targetWindow;
    meta[QStringLiteral("targetLayer")] = p.targetLayer;
    meta[QStringLiteral("widthHm")] = static_cast<qint64>(p.extentHm.cx);
    meta[QStringLiteral("heightHm")] = static_cast<qint64>(p.extentHm.cy);
    meta[QStringLiteral("widthPx")] = p.pixelSize.width();
    meta[QStringLiteral("heightPx")] = p.pixelSize.height();
    return QJsonDocument(meta).toJson(QJsonDocument::Compact);
}

HRESULT drawToBitmap116(IViewObject2 *view)
{
    HDC screen = GetDC(nullptr);
    HDC mem = CreateCompatibleDC(screen);
    HBITMAP bmp = CreateCompatibleBitmap(screen, 200, 150);
    ReleaseDC(nullptr, screen);
    HGDIOBJ old = SelectObject(mem, bmp);
    RECTL rc{ 0, 0, 200, 150 };
    const HRESULT hr = view->Draw(DVASPECT_CONTENT, -1, nullptr, nullptr, nullptr, mem, &rc,
                                  nullptr, nullptr, 0);
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
    return hr;
}

struct MockSite116 final : public IOleClientSite
{
    ULONG refs = 1;
    int saveObjectCount = 0;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void **out) override
    {
        if (!out)
            return E_POINTER;
        *out = nullptr;
        if (id == IID_IUnknown || id == IID_IOleClientSite) {
            *out = static_cast<IOleClientSite *>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override { return --refs; }
    HRESULT STDMETHODCALLTYPE SaveObject() override
    {
        ++saveObjectCount;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetMoniker(DWORD, DWORD, IMoniker **m) override
    {
        if (m)
            *m = nullptr;
        return E_NOTIMPL;
    }
    HRESULT STDMETHODCALLTYPE GetContainer(IOleContainer **c) override
    {
        if (c)
            *c = nullptr;
        return E_NOINTERFACE;
    }
    HRESULT STDMETHODCALLTYPE ShowObject() override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnShowWindow(BOOL) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE RequestNewObjectLayout() override { return S_OK; }
};

} // namespace

int runSuite116OleServerPersistenceRegressions(ApplicationWindow * /*mw*/)
{
    g116Failures = 0;
    NonInteractiveGuard116 guard;
    const int liveBaseline = SciDAVisOle::liveGraphObjectCountForTesting();

    Source116 src;
    CHECK_COND(makeSource116(src, 0), "116: failed to build the source graph payload");
    const SciDAVisOle::OleGraphPayload &pay = src.payload;

    // =========================================================================
    // 116a: stale SciDAVisDib stream (written by versions before 80b52e8c)
    // =========================================================================
    std::cout << "[INFO] Suite 116a" << std::endl;
    {
        const QByteArray staleDib = SciDAVisEmf::imageToDibBytes([] {
            QImage img(40, 30, QImage::Format_RGB32);
            img.fill(Qt::red);
            return img;
        }());
        CHECK116(!staleDib.isEmpty(), "116a: could not build a test DIB");

        // (1) Old-format storage still holding a SciDAVisDib next to a newer SciDAVisEmf (a slide
        //     edited by an intermediate version): the stale DIB must not be served.
        ComPtr<IStorage> stg = newMemStorage116();
        CHECK116(stg, "116a: no memory storage");
        if (stg) {
            CHECK116(SUCCEEDED(SciDAVisOle::savePayloadToStorage(stg.Get(), pay)),
                     "116a: savePayloadToStorage failed");
            CHECK116(writeStream116(stg.Get(), L"SciDAVisDib", staleDib),
                     "116a: could not plant a stale SciDAVisDib stream");
            SciDAVisOle::OleGraphPayload loaded;
            CHECK116(SUCCEEDED(SciDAVisOle::loadPayloadFromStorage(stg.Get(), &loaded)),
                     "116a: loadPayloadFromStorage failed");
            CHECK116(loaded.dibBytes != staleDib,
                     "116a: stale SciDAVisDib stream was loaded next to a current EMF");

            // (2) Saving into that storage again removes the stale stream.
            CHECK116(SUCCEEDED(SciDAVisOle::savePayloadToStorage(stg.Get(), pay)),
                     "116a: second savePayloadToStorage failed");
            CHECK116(!hasStream116(stg.Get(), L"SciDAVisDib"),
                     "116a: savePayloadToStorage left a stale SciDAVisDib stream in the storage");

            // (3) Through the COM object: Load the stale storage, GetData(CF_DIB) must be the
            //     picture of the current EMF, not the planted red DIB.
            CHECK116(writeStream116(stg.Get(), L"SciDAVisDib", staleDib),
                     "116a: could not plant the stale stream again");
            SciDAVisOle::OleGraphPayload blank;
            ComPtr<IPersistStorage> ps;
            CHECK116(SUCCEEDED(SciDAVisOle::createGraphObject(blank, IID_PPV_ARGS(&ps))) && ps,
                     "116a: createGraphObject failed");
            if (ps) {
                CHECK116(SUCCEEDED(ps->Load(stg.Get())), "116a: IPersistStorage::Load failed");
                ComPtr<IDataObject> dobj;
                ps.As(&dobj);
                FORMATETC fe{ CF_DIB, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
                STGMEDIUM med{};
                CHECK116(dobj && SUCCEEDED(dobj->GetData(&fe, &med)) && med.hGlobal,
                         "116a: GetData(CF_DIB) failed");
                if (med.hGlobal) {
                    const SIZE_T sz = GlobalSize(med.hGlobal);
                    const void *ptr = GlobalLock(med.hGlobal);
                    const QByteArray served(static_cast<const char *>(ptr), int(sz));
                    GlobalUnlock(med.hGlobal);
                    CHECK116(!served.startsWith(staleDib.left(int(sizeof(BITMAPINFOHEADER)))),
                             "116a: GetData(CF_DIB) served the stale SciDAVisDib picture");
                    ReleaseStgMedium(&med);
                }
            }
        }
    }

    // =========================================================================
    // 116b: corrupted SciDAVisEmf stream, readable project
    // =========================================================================
    std::cout << "[INFO] Suite 116b" << std::endl;
    {
        ComPtr<IStorage> stg = newMemStorage116();
        if (stg) {
            SciDAVisOle::OleGraphPayload broken = pay;
            broken.emfBytes = QByteArray(4096, '\x5A'); // not an EMF at all
            CHECK116(SUCCEEDED(SciDAVisOle::savePayloadToStorage(stg.Get(), broken)),
                     "116b: savePayloadToStorage(broken) failed");
            SciDAVisOle::OleGraphPayload loaded;
            CHECK116(SUCCEEDED(SciDAVisOle::loadPayloadFromStorage(stg.Get(), &loaded)),
                     "116b: loadPayloadFromStorage failed");
            CHECK116(emfValid116(loaded.emfBytes),
                     "116b: corrupted EMF stream was kept although the project is readable");
            CHECK116(loaded.extentHm.cx == pay.extentHm.cx && loaded.extentHm.cy == pay.extentHm.cy,
                     "116b: extent changed while re-rendering a corrupted EMF ("
                             << loaded.extentHm.cx << "x" << loaded.extentHm.cy << ")");

            SciDAVisOle::OleGraphPayload blank;
            ComPtr<IPersistStorage> ps;
            CHECK116(SUCCEEDED(SciDAVisOle::createGraphObject(blank, IID_PPV_ARGS(&ps))) && ps,
                     "116b: createGraphObject failed");
            if (ps) {
                CHECK116(SUCCEEDED(ps->Load(stg.Get())), "116b: IPersistStorage::Load failed");
                ComPtr<IViewObject2> view;
                ps.As(&view);
                CHECK116(view && SUCCEEDED(drawToBitmap116(view.Get())),
                         "116b: IViewObject::Draw failed after loading a corrupted EMF stream");
                ComPtr<IDataObject> dobj;
                ps.As(&dobj);
                FORMATETC fe{ CF_ENHMETAFILE, nullptr, DVASPECT_CONTENT, -1, TYMED_ENHMF };
                STGMEDIUM med{};
                CHECK116(dobj && SUCCEEDED(dobj->GetData(&fe, &med)),
                         "116b: GetData(CF_ENHMETAFILE) failed after loading a corrupted EMF");
                ReleaseStgMedium(&med);
            }
        }

        // Truncated EMF (valid header, cut in the middle).
        ComPtr<IStorage> stg2 = newMemStorage116();
        if (stg2) {
            SciDAVisOle::OleGraphPayload cut = pay;
            cut.emfBytes = pay.emfBytes.left(pay.emfBytes.size() / 2);
            CHECK116(SUCCEEDED(SciDAVisOle::savePayloadToStorage(stg2.Get(), cut)),
                     "116b: savePayloadToStorage(cut) failed");
            SciDAVisOle::OleGraphPayload loaded;
            CHECK116(SUCCEEDED(SciDAVisOle::loadPayloadFromStorage(stg2.Get(), &loaded)),
                     "116b: loadPayloadFromStorage(cut) failed");
            CHECK116(emfValid116(loaded.emfBytes),
                     "116b: truncated EMF stream was kept although the project is readable");
        }

        // Corrupted EMF and an unreadable project: an explicit placeholder is drawn, and the
        // size of the object on the slide (meta stream) is kept.
        ComPtr<IStorage> stg3 = newMemStorage116();
        if (stg3) {
            SciDAVisOle::OleGraphPayload both = pay;
            both.projectBytes = QByteArray("not a project\n");
            both.emfBytes = QByteArray(2048, '\x01');
            both.extentHm = SIZEL{ 12000, 12000 };
            CHECK116(SUCCEEDED(SciDAVisOle::savePayloadToStorage(stg3.Get(), both)),
                     "116b: savePayloadToStorage(both broken) failed");
            SciDAVisOle::OleGraphPayload loaded;
            CHECK116(SUCCEEDED(SciDAVisOle::loadPayloadFromStorage(stg3.Get(), &loaded)),
                     "116b: loadPayloadFromStorage(both broken) failed");
            CHECK116(emfValid116(loaded.emfBytes), "116b: no placeholder picture for a broken object");
            CHECK116(loaded.projectBytes == both.projectBytes,
                     "116b: unreadable project bytes were replaced");
            CHECK116(loaded.extentHm.cx == 12000 && loaded.extentHm.cy == 12000,
                     "116b: placeholder changed the slide extent to " << loaded.extentHm.cx << "x"
                                                                     << loaded.extentHm.cy);
        }
    }

    // =========================================================================
    // 116c: missing / unreadable SciDAVisMeta stream
    // =========================================================================
    std::cout << "[INFO] Suite 116c" << std::endl;
    {
        const SIZEL frame = emfFrame116(pay.emfBytes);
        for (int variant = 0; variant < 2; ++variant) {
            ComPtr<IStorage> stg = newMemStorage116();
            if (!stg)
                continue;
            CHECK116(writeStream116(stg.Get(), L"SciDAVisProject", pay.projectBytes)
                             && writeStream116(stg.Get(), L"SciDAVisEmf", pay.emfBytes),
                     "116c: could not write streams");
            if (variant == 1)
                writeStream116(stg.Get(), L"SciDAVisMeta", QByteArray("{not json"));
            SciDAVisOle::OleGraphPayload loaded;
            CHECK116(SUCCEEDED(SciDAVisOle::loadPayloadFromStorage(stg.Get(), &loaded)),
                     "116c: loadPayloadFromStorage failed (variant " << variant << ")");
            CHECK116(frame.cx > 0 && loaded.extentHm.cx == frame.cx && loaded.extentHm.cy == frame.cy,
                     "116c: extent without meta is " << loaded.extentHm.cx << "x"
                                                    << loaded.extentHm.cy << ", EMF frame is "
                                                    << frame.cx << "x" << frame.cy
                                                    << " (variant " << variant << ")");
        }
    }

    // =========================================================================
    // 116d: round trip of a two-layer Japanese graph through GetData(Embed Source)
    // =========================================================================
    std::cout << "[INFO] Suite 116d" << std::endl;
    {
        Source116 src2;
        CHECK116(makeSource116(src2, 2), "116d: failed to build layer-2 payload");
        ComPtr<IDataObject> dobj;
        CHECK116(SUCCEEDED(SciDAVisOle::createGraphObject(src2.payload, IID_PPV_ARGS(&dobj))) && dobj,
                 "116d: createGraphObject failed");
        if (dobj) {
            ComPtr<IOleObject> ole;
            dobj.As(&ole);
            SIZEL ext{ 9000, 7000 };
            CHECK116(ole && SUCCEEDED(ole->SetExtent(DVASPECT_CONTENT, &ext)), "116d: SetExtent failed");
            FORMATETC fe{ static_cast<CLIPFORMAT>(RegisterClipboardFormatW(L"Embed Source")), nullptr,
                          DVASPECT_CONTENT, -1, TYMED_ISTORAGE };
            STGMEDIUM med{};
            CHECK116(SUCCEEDED(dobj->GetData(&fe, &med)) && med.pstg,
                     "116d: GetData(Embed Source) failed");
            if (med.pstg) {
                SciDAVisOle::OleGraphPayload back;
                CHECK116(SUCCEEDED(SciDAVisOle::loadPayloadFromStorage(med.pstg, &back)),
                         "116d: loadPayloadFromStorage failed");
                CHECK116(back.projectBytes == src2.payload.projectBytes,
                         "116d: project bytes changed in the round trip");
                CHECK116(back.targetWindow == src2.payload.targetWindow,
                         "116d: targetWindow changed in the round trip");
                CHECK116(back.targetLayer == 2, "116d: targetLayer changed in the round trip");
                CHECK116(back.extentHm.cx == 9000 && back.extentHm.cy == 7000,
                         "116d: extent changed in the round trip");
                CHECK116(back.emfBytes == src2.payload.emfBytes,
                         "116d: EMF changed in the round trip");
                CHECK116(QString::fromUtf8(back.projectBytes).contains(QStringLiteral("第二層")),
                         "116d: Japanese layer title lost");
                CLSID cls{};
                CHECK116(SUCCEEDED(ReadClassStg(med.pstg, &cls)) && cls == SciDAVisOle::graph_clsid,
                         "116d: class id not written to the storage");
                ReleaseStgMedium(&med);
            }
        }
        closeSource116(src2);
    }

    // =========================================================================
    // 116e: IPersistStorage state machine
    // =========================================================================
    std::cout << "[INFO] Suite 116e" << std::endl;
    {
        SciDAVisOle::OleGraphPayload copyPay = pay;
        ComPtr<IPersistStorage> ps;
        CHECK116(SUCCEEDED(SciDAVisOle::createGraphObject(copyPay, IID_PPV_ARGS(&ps))) && ps,
                 "116e: createGraphObject failed");
        ComPtr<IStorage> stg = newMemStorage116();
        if (ps && stg) {
            CHECK116(SUCCEEDED(ps->InitNew(stg.Get())), "116e: InitNew failed");
            CHECK116(ps->IsDirty() == S_OK, "116e: new object is not dirty");
            CHECK116(SUCCEEDED(ps->Save(stg.Get(), TRUE)), "116e: Save(same) failed");
            CHECK116(SUCCEEDED(ps->SaveCompleted(nullptr)), "116e: SaveCompleted(null) failed");
            CHECK116(ps->IsDirty() == S_FALSE, "116e: object still dirty after Save + SaveCompleted");
            // Save a copy (not same, SaveCompleted(NULL)) keeps the dirty state unchanged.
            ComPtr<IOleObject> ole;
            ps.As(&ole);
            SIZEL ext{ 8000, 6000 };
            if (ole)
                ole->SetExtent(DVASPECT_CONTENT, &ext);
            CHECK116(ps->IsDirty() == S_OK, "116e: SetExtent did not mark the object dirty");
            ComPtr<IStorage> copyStg = newMemStorage116();
            CHECK116(copyStg && SUCCEEDED(ps->Save(copyStg.Get(), FALSE)), "116e: Save(copy) failed");
            CHECK116(SUCCEEDED(ps->SaveCompleted(nullptr)), "116e: SaveCompleted after copy failed");
            CHECK116(ps->IsDirty() == S_OK, "116e: save-copy-as cleared the dirty flag");
            // Hands-off after Save: SaveCompleted(NULL) is invalid, SaveCompleted(stg) is fine.
            CHECK116(SUCCEEDED(ps->Save(stg.Get(), TRUE)), "116e: Save before HandsOff failed");
            CHECK116(SUCCEEDED(ps->HandsOffStorage()), "116e: HandsOffStorage failed");
            CHECK116(ps->SaveCompleted(nullptr) == E_INVALIDARG,
                     "116e: SaveCompleted(NULL) in hands-off state must be E_INVALIDARG");
            CHECK116(SUCCEEDED(ps->SaveCompleted(stg.Get())), "116e: SaveCompleted(stg) failed");
            CHECK116(ps->IsDirty() == S_FALSE, "116e: dirty after Save + HandsOff + SaveCompleted");
            SciDAVisOle::OleGraphPayload back;
            CHECK116(SUCCEEDED(SciDAVisOle::loadPayloadFromStorage(stg.Get(), &back))
                             && back.extentHm.cx == 8000 && back.extentHm.cy == 6000,
                     "116e: saved extent is not the one set with SetExtent");
        }
    }

    // =========================================================================
    // 116f: empty / partial storages and zero-size extents
    // =========================================================================
    std::cout << "[INFO] Suite 116f" << std::endl;
    {
        ComPtr<IStorage> empty = newMemStorage116();
        if (empty) {
            SciDAVisOle::OleGraphPayload out;
            CHECK116(SciDAVisOle::loadPayloadFromStorage(empty.Get(), &out) == STG_E_INVALIDHEADER,
                     "116f: empty storage must be rejected with STG_E_INVALIDHEADER");
            SciDAVisOle::OleGraphPayload blank;
            ComPtr<IPersistStorage> ps;
            CHECK116(SUCCEEDED(SciDAVisOle::createGraphObject(pay, IID_PPV_ARGS(&ps))) && ps,
                     "116f: createGraphObject failed");
            if (ps) {
                CHECK116(FAILED(ps->Load(empty.Get())), "116f: Load(empty storage) succeeded");
                ComPtr<IOleObject> ole;
                ps.As(&ole);
                SIZEL ext{};
                CHECK116(ole && SUCCEEDED(ole->GetExtent(DVASPECT_CONTENT, &ext))
                                 && ext.cx == pay.extentHm.cx && ext.cy == pay.extentHm.cy,
                         "116f: failed Load changed the object's extent");
            }
        }

        // Zero-size extent in the meta stream falls back to a valid size.
        ComPtr<IStorage> zero = newMemStorage116();
        if (zero) {
            SciDAVisOle::OleGraphPayload z = pay;
            z.extentHm = SIZEL{ 0, 0 };
            writeStream116(zero.Get(), L"SciDAVisProject", pay.projectBytes);
            writeStream116(zero.Get(), L"SciDAVisEmf", pay.emfBytes);
            writeStream116(zero.Get(), L"SciDAVisMeta", metaJson116(z));
            SciDAVisOle::OleGraphPayload loaded;
            CHECK116(SUCCEEDED(SciDAVisOle::loadPayloadFromStorage(zero.Get(), &loaded))
                             && loaded.extentHm.cx > 0 && loaded.extentHm.cy > 0,
                     "116f: zero extent in meta produced an empty extent");
        }

        // Absurd pixel size in the meta stream: the on-demand DIB keeps a sane size instead of
        // overflowing int (2 * INT_MAX) into a 100 px picture.
        ComPtr<IStorage> huge = newMemStorage116();
        if (huge) {
            SciDAVisOle::OleGraphPayload hp = pay;
            hp.pixelSize = QSize(2147483647, 2147483647);
            writeStream116(huge.Get(), L"SciDAVisProject", pay.projectBytes);
            writeStream116(huge.Get(), L"SciDAVisEmf", pay.emfBytes);
            writeStream116(huge.Get(), L"SciDAVisMeta", metaJson116(hp));
            SciDAVisOle::OleGraphPayload blank;
            ComPtr<IPersistStorage> ps;
            CHECK116(SUCCEEDED(SciDAVisOle::createGraphObject(blank, IID_PPV_ARGS(&ps))) && ps,
                     "116f: createGraphObject failed");
            if (ps && SUCCEEDED(ps->Load(huge.Get()))) {
                ComPtr<IDataObject> dobj;
                ps.As(&dobj);
                FORMATETC fe{ CF_DIB, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
                STGMEDIUM med{};
                CHECK116(dobj && SUCCEEDED(dobj->GetData(&fe, &med)) && med.hGlobal,
                         "116f: GetData(CF_DIB) failed for a huge meta pixel size");
                if (med.hGlobal) {
                    BITMAPINFOHEADER bih{};
                    std::memcpy(&bih, GlobalLock(med.hGlobal), sizeof(bih));
                    GlobalUnlock(med.hGlobal);
                    // The DIB follows the physical size of the EMF frame (Suite 117d), so a
                    // huge pixel size must neither shrink it to a sliver nor blow it up.
                    const int dibW = bih.biWidth;
                    const int dibH = std::abs(bih.biHeight);
                    CHECK116(dibW >= 200 && dibH >= 200 && std::max(dibW, dibH) <= 2400,
                             "116f: synthesized DIB is " << bih.biWidth << "x" << bih.biHeight
                                                         << " for a huge meta pixel size");
                    ReleaseStgMedium(&med);
                }
            } else {
                CHECK116(false, "116f: Load(huge pixel size) failed");
            }
        }

        // createGraphObject with a zero extent and a valid EMF.
        {
            SciDAVisOle::OleGraphPayload z = pay;
            z.extentHm = SIZEL{ 0, 0 };
            ComPtr<IOleObject> ole;
            CHECK116(SUCCEEDED(SciDAVisOle::createGraphObject(z, IID_PPV_ARGS(&ole))) && ole,
                     "116f: createGraphObject(zero extent) failed");
            SIZEL ext{};
            CHECK116(ole && SUCCEEDED(ole->GetExtent(DVASPECT_CONTENT, &ext)) && ext.cx > 0
                             && ext.cy > 0,
                     "116f: zero-extent payload reports an empty extent");
            SIZEL bad{ 0, 100 };
            CHECK116(ole && ole->SetExtent(DVASPECT_CONTENT, &bad) == E_INVALIDARG,
                     "116f: SetExtent(0 x 100) was accepted");
        }
    }

    // =========================================================================
    // 116h: DoVerb failure paths do not leak the object
    // =========================================================================
    std::cout << "[INFO] Suite 116h" << std::endl;
    {
        const int before = SciDAVisOle::liveGraphObjectCountForTesting();
        {
            SciDAVisOle::OleGraphPayload bad = pay;
            bad.projectBytes = QByteArray("this is not a ToriGraph project\n");
            ComPtr<IOleObject> ole;
            CHECK116(SUCCEEDED(SciDAVisOle::createGraphObject(bad, IID_PPV_ARGS(&ole))) && ole,
                     "116h: createGraphObject(bad) failed");
            MockSite116 site;
            if (ole) {
                CHECK116(FAILED(ole->DoVerb(OLEIVERB_PRIMARY, nullptr, &site, 0, nullptr, nullptr)),
                         "116h: DoVerb on an unreadable project succeeded");
                ole->SetClientSite(nullptr);
            }
        }
        {
            SciDAVisOle::OleGraphPayload missing = pay;
            missing.targetWindow = QStringLiteral("存在しないグラフ");
            ComPtr<IOleObject> ole;
            CHECK116(SUCCEEDED(SciDAVisOle::createGraphObject(missing, IID_PPV_ARGS(&ole))) && ole,
                     "116h: createGraphObject(missing) failed");
            MockSite116 site;
            if (ole) {
                CHECK116(FAILED(ole->DoVerb(OLEIVERB_PRIMARY, nullptr, &site, 0, nullptr, nullptr)),
                         "116h: DoVerb on a missing target window succeeded");
                ole->SetClientSite(nullptr);
            }
        }
        // A successful open followed by Close(OLECLOSE_NOSAVE) frees everything as well.
        {
            ComPtr<IOleObject> ole;
            CHECK116(SUCCEEDED(SciDAVisOle::createGraphObject(pay, IID_PPV_ARGS(&ole))) && ole,
                     "116h: createGraphObject failed");
            MockSite116 site;
            if (ole) {
                CHECK116(SUCCEEDED(ole->DoVerb(OLEIVERB_OPEN, nullptr, &site, 0, nullptr, nullptr)),
                         "116h: DoVerb(OPEN) failed");
                pumpEvents116(30);
                CHECK116(SUCCEEDED(ole->Close(OLECLOSE_NOSAVE)), "116h: Close(NOSAVE) failed");
                ole->SetClientSite(nullptr);
                pumpEvents116(30);
            }
        }
        pumpEvents116(30);
        CHECK116(SciDAVisOle::liveGraphObjectCountForTesting() == before,
                 "116h: graph objects leaked by DoVerb paths ("
                         << SciDAVisOle::liveGraphObjectCountForTesting() << " live, " << before
                         << " before)");
    }

    // =========================================================================
    // 116g: null out-pointers
    // =========================================================================
    std::cout << "[INFO] Suite 116g" << std::endl;
    {
        ComPtr<IOleObject> ole;
        CHECK116(SUCCEEDED(SciDAVisOle::createGraphObject(pay, IID_PPV_ARGS(&ole))) && ole,
                 "116g: createGraphObject failed");
        if (ole) {
            CHECK116(ole->GetClientSite(nullptr) == E_POINTER,
                     "116g: GetClientSite(nullptr) must return E_POINTER");
            IOleClientSite *site = reinterpret_cast<IOleClientSite *>(1);
            CHECK116(SUCCEEDED(ole->GetClientSite(&site)) && site == nullptr,
                     "116g: GetClientSite without a site must return nullptr");
        }
    }

    closeSource116(src);
    pumpEvents116(20);
    CHECK116(SciDAVisOle::liveGraphObjectCountForTesting() == liveBaseline,
             "116: live graph objects remain at the end of the suite");

    if (g116Failures == 0) {
        std::cout << "[PASS] Suite 116 OLE Server Persistence Regressions passed!" << std::endl;
        return 0;
    }
    std::cerr << "[FAIL] Suite 116 failed with " << g116Failures << " failure(s)." << std::endl;
    return 1;
}

#else

int runSuite116OleServerPersistenceRegressions(ApplicationWindow *)
{
    std::cout << "[SKIP] Suite 116 is Windows-only." << std::endl;
    return 0;
}

#endif
