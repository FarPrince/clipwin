#include "klipperstore.h"
#include "pasteinjector.h"
#include "pinstore.h"
#include "popupwindow.h"

#include <QApplication>
#include <QDBusConnection>

#include <cstdio>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("clipwin"));
    app.setDesktopFileName(QStringLiteral("org.kde.clipwin"));
    // Must keep running while hidden: this process serves the clipboard data
    // after a paste, and stays warm so the popup opens instantly.
    app.setQuitOnLastWindowClosed(false);

    if (app.arguments().contains(QStringLiteral("--check-paste"))) {
        PasteInjector injector;
        const bool allowed = injector.start();
        puts(allowed ? "KWin allows automatic paste." : "KWin does not allow automatic paste.");
        puts(PasteInjector::activeLayoutIsLatin() ? "Paste sends the V keysym." : "Paste sends the physical V key.");
        return allowed ? 0 : 1;
    }

    auto bus = QDBusConnection::sessionBus();
    if (!bus.registerService(QStringLiteral("org.kde.clipwin"))) {
        return 0; // Already running.
    }

    KlipperStore store;
    PinStore pins;
    PasteInjector injector;
    PopupWindow window(&store, &pins, &injector);

    bus.registerObject(QStringLiteral("/ClipWin"), &window, QDBusConnection::ExportScriptableSlots);
    injector.start();

    return app.exec();
}
