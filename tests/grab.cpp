// Renders each tab offscreen to PNG. Run with QT_QPA_PLATFORM=offscreen and
// XDG_DATA_HOME pointing at a fixture, so no real clipboard data is displayed.
#include "klipperstore.h"
#include "pasteinjector.h"
#include "pinstore.h"
#include "popupwindow.h"

#include <QApplication>
#include <QDebug>
#include <QImageReader>
#include <QPixmap>
#include <QTimer>
#include <QWindow>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    const QString outDir = app.arguments().value(1, QStringLiteral("."));

    KlipperStore store;
    PinStore pins;
    PasteInjector injector;
    if (app.arguments().contains(QStringLiteral("--check-images"))) {
        // Prints only success and dimensions, so it's safe on real history.
        const auto items = store.items();
        for (const ClipItem &item : items) {
            if (!item.imagePath.isEmpty()) {
                QImageReader reader(item.imagePath);
                reader.setDecideFormatFromContent(true);
                const QImage image = reader.read();
                qInfo() << "image readable:" << !image.isNull() << image.size() << reader.errorString();
            }
        }
        return 0;
    }

    PopupWindow window(&store, &pins, &injector);
    window.winId();
    // Must be OpenGLSurface from the start; see the comment in EmojiPage's constructor.
    qInfo() << "initial surface type:" << window.windowHandle()->surfaceType();
    if (app.arguments().contains(QStringLiteral("--surface-only"))) {
        return 0; // Run on the real platform: creates the window but never maps it.
    }
    window.Show(100, 100, QStringLiteral("org.kde.kate"));

    int page = 0;
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, &app, [&] {
        window.setCurrentPage(page);
        QTimer::singleShot(900, &app, [&, current = page] {
            window.grab().save(QStringLiteral("%1/tab%2.png").arg(outDir).arg(current));
            if (current == 2) {
                app.quit();
            }
        });
        ++page;
    });
    timer.start(1200);
    return app.exec();
}
