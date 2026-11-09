// Drives the real popup off-screen with simulated input, and saves screenshots.
// Run with QT_QPA_PLATFORM=offscreen. Data and config go to a temporary
// directory with fake history, and no injector is passed to the popup, so the
// real history, clipboard and recent emoji are untouched.
//
//   clipwin-interact [screenshot-directory]
#include "colorscheme.h"
#include "klipperstore.h"
#include "pinstore.h"
#include "popupwindow.h"

#include <QApplication>
#include <QBuffer>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQuickItem>
#include <QSignalSpy>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <cstdlib>

#ifndef CLIP_SOURCE_DIR
#define CLIP_SOURCE_DIR "."
#endif

namespace
{
int failures = 0;
QString shotDir;

void check(bool ok, const char *what)
{
    qInfo("%s  %s", ok ? "PASS" : "FAIL", what);
    failures += ok ? 0 : 1;
}

QByteArray png(int width, int height, const QColor &color)
{
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    QImage image(width, height, QImage::Format_RGB32);
    image.fill(color);
    image.save(&buffer, "PNG");
    return bytes;
}

QString klipperBase()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/klipper");
}

QString uuidFor(int n)
{
    return QStringLiteral("%1").arg(n, 40, 16, QLatin1Char('0'));
}

const QString LateUuid = uuidFor(0xfff);
const QString LateData = QString(40, QLatin1Char('b'));

void writeBlob(const QString &uuid, const QString &dataId, const QByteArray &bytes)
{
    QDir().mkpath(klipperBase() + QStringLiteral("/data/") + uuid);
    QFile blob(klipperBase() + QStringLiteral("/data/") + uuid + QLatin1Char('/') + dataId);
    if (blob.open(QIODevice::WriteOnly)) {
        blob.write(bytes);
    }
}

/// A history whose newest entry has no image yet, as Klipper can leave it.
void writeFixture()
{
    QDir().mkpath(klipperBase());
    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), QStringLiteral("fixture"));
    db.setDatabaseName(klipperBase() + QStringLiteral("/history3.sqlite"));
    db.open();
    QSqlQuery query(db);
    query.exec(
        QStringLiteral("CREATE TABLE main(uuid CHAR(40) PRIMARY KEY, added_time REAL, last_used_time REAL, mimetypes TEXT, text NTEXT, starred BOOLEAN)"));
    query.exec(QStringLiteral("CREATE TABLE aux(uuid CHAR(40), mimetype TEXT, data_uuid CHAR(40), PRIMARY KEY(uuid, mimetype))"));
    query.exec(QStringLiteral("CREATE TABLE version(db_version INT)"));
    query.exec(QStringLiteral("INSERT INTO version VALUES(3)"));
    query.prepare(QStringLiteral("INSERT INTO main VALUES(?, ?, ?, ?, ?, 0)"));
    const auto add = [&](const QString &uuid, double time, const QString &mime, const QString &text) {
        query.addBindValue(uuid);
        query.addBindValue(time);
        query.addBindValue(time);
        query.addBindValue(mime);
        query.addBindValue(text);
        query.exec();
    };
    add(LateUuid, 2000, QStringLiteral("image/png"), QString());
    add(uuidFor(1), 1999, QStringLiteral("text/plain"), QStringLiteral("alpha entry"));
    add(uuidFor(2), 1998, QStringLiteral("text/plain"), QStringLiteral("first line\nsecond line\nthird line\nfourth line"));
    add(uuidFor(3), 1997, QStringLiteral("text/plain"), QString(600, QLatin1Char('x')));

    QSqlQuery aux(db);
    const QString wide(40, QLatin1Char('c')), small(40, QLatin1Char('d'));
    add(uuidFor(4), 1996, QStringLiteral("image/png"), QString());
    writeBlob(uuidFor(4), wide, png(900, 300, QColor(200, 60, 60)));
    aux.exec(QStringLiteral("INSERT INTO aux VALUES('%1', 'image/png', '%2')").arg(uuidFor(4), wide));
    add(uuidFor(5), 1995, QStringLiteral("image/png"), QString());
    writeBlob(uuidFor(5), small, png(40, 30, QColor(60, 120, 200)));
    aux.exec(QStringLiteral("INSERT INTO aux VALUES('%1', 'image/png', '%2')").arg(uuidFor(5), small));
    for (int i = 6; i < 26; ++i) {
        add(uuidFor(i), 1990 - i, QStringLiteral("text/plain"), QStringLiteral("filler %1").arg(i));
    }
    query.finish();
    aux.finish();
    db.close();
}

void attachLateImage()
{
    QSqlDatabase db = QSqlDatabase::database(QStringLiteral("fixture"));
    db.open();
    writeBlob(LateUuid, LateData, png(40, 30, Qt::green));
    QSqlQuery query(db);
    query.exec(QStringLiteral("INSERT INTO aux VALUES('%1', 'image/png', '%2')").arg(LateUuid, LateData));
    query.finish();
    db.close();
}

void testColors()
{
    QFile file(QStringLiteral(CLIP_SOURCE_DIR "/tests/schemes-reference.json"));
    check(file.open(QIODevice::ReadOnly), "reference schemes from tools/scheme-gen are readable");
    const QJsonObject seeds = QJsonDocument::fromJson(file.readAll()).object();
    int compared = 0, off = 0, worst = 0;
    QString worstRole;
    for (auto seed = seeds.begin(); seed != seeds.end(); ++seed) {
        for (const char *mode : {"light", "dark"}) {
            const QJsonObject expected = seed.value().toObject().value(QLatin1String(mode)).toObject();
            const QJsonObject actual = ColorScheme::generate(QColor(seed.key()), QLatin1String(mode) == QLatin1String("dark"));
            for (auto role = expected.begin(); role != expected.end(); ++role) {
                const QColor a(role.value().toString()), b(actual.value(role.key()).toString());
                const int distance = std::max({std::abs(a.red() - b.red()), std::abs(a.green() - b.green()), std::abs(a.blue() - b.blue())});
                ++compared;
                off += distance > 3 ? 1 : 0;
                if (distance > worst) {
                    worst = distance;
                    worstRole = seed.key() + QLatin1Char(' ') + QLatin1String(mode) + QLatin1Char(' ') + role.key();
                }
            }
        }
    }
    qInfo("scheme comparison: %d roles, %d off by more than 3, worst %d (%s)", compared, off, worst, qPrintable(worstRole));
    check(compared == 232 && off == 0, "generated schemes match tools/scheme-gen's");

    const QJsonObject mono = ColorScheme::generate(QColor(232, 232, 232), true);
    const QColor primary(mono.value(QStringLiteral("primary")).toString());
    check(primary.hslSaturation() == 0 && primary.red() > 215, "a grey accent gives a grey, near-white primary");
}

/// Clears the fake history, so Clear all can be clicked without reaching Klipper.
class FakeKlipperStore : public KlipperStore
{
public:
    void clearHistory() override
    {
        QSqlDatabase db = QSqlDatabase::database(QStringLiteral("fixture"));
        db.open();
        QSqlQuery query(db);
        query.exec(QStringLiteral("DELETE FROM main"));
        query.exec(QStringLiteral("DELETE FROM aux"));
        query.finish();
        db.close();
        reload();
    }
};

class Driver
{
public:
    Driver()
        : pins()
        , window(&store, &pins, nullptr)
        , spy(&window, &PopupWindow::committed)
        , handBackSpy(&window, &PopupWindow::handedBack)
    {
    }

    FakeKlipperStore store;
    PinStore pins;
    PopupWindow window;
    QSignalSpy spy;
    QSignalSpy handBackSpy;
    QSignalSpy pasteSpy{&window, &PopupWindow::pasteDecided};

    QQuickItem *root() const
    {
        return window.rootObject();
    }

    QQuickItem *find(const char *name, QQuickItem *from = nullptr) const
    {
        QQuickItem *start = from ? from : window.contentItem();
        const auto children = start->childItems();
        for (QQuickItem *child : children) {
            if (child->objectName() == QLatin1String(name)) {
                return child;
            }
            if (QQuickItem *found = find(name, child)) {
                return found;
            }
        }
        return nullptr;
    }

    void open(const QString &windowClass = QStringLiteral("org.kde.kate"), const QString &windowId = QStringLiteral("window-1"))
    {
        if (window.isVisible()) {
            window.hide();
        }
        window.Show(100, 100, windowClass, windowId);
        if (!QTest::qWaitForWindowActive(&window)) {
            qWarning("the popup did not become active");
        }
        QTest::qWait(500);
    }

    void clickAt(QPointF scenePosition)
    {
        QTest::mouseClick(&window, Qt::LeftButton, {}, scenePosition.toPoint(), 20);
        QTest::qWait(350); // Keeps two clicks from reading as a double-tap.
    }

    void clickItem(QQuickItem *item)
    {
        clickAt(item->mapToScene(QPointF(item->width() / 2, item->height() / 2)));
    }

    void key(Qt::Key k, Qt::KeyboardModifiers modifiers = {})
    {
        QTest::keyClick(&window, k, modifiers);
        QTest::qWait(40);
    }

    void gotoTab(int index)
    {
        QQuickItem *tabs = find("tabs");
        const qreal segment = tabs->width() / 3;
        clickAt(tabs->mapToScene(QPointF(segment * (index + 0.5), tabs->height() / 2)));
        QTest::qWait(500);
    }

    void shot(const char *name)
    {
        if (!shotDir.isEmpty()) {
            window.grabWindow().save(shotDir + QLatin1Char('/') + QLatin1String(name) + QStringLiteral(".png"));
        }
    }

    QString lastCommit() const
    {
        return spy.isEmpty() ? QString() : spy.last().at(0).toString();
    }
};

int intOf(QQuickItem *item, const char *property)
{
    return item->property(property).toInt();
}

void testClipboard(Driver &d)
{
    QQuickItem *list = d.find("clipboardList");
    QQuickItem *search = d.find("clipboardSearch");
    check(list && search, "clipboard page loaded");
    check(search->hasActiveFocus(), "search has focus on open");
    check(intOf(list, "count") == 26, "all history entries are listed");
    check(intOf(list, "currentIndex") == 0, "the first entry is selected");
    d.shot("clipboard");

    d.key(Qt::Key_Down);
    check(intOf(list, "currentIndex") == 1, "Down moves the selection from search");
    d.key(Qt::Key_Return);
    check(d.lastCommit() == QLatin1String("alpha entry"), "Enter pastes the selected entry");
    check(!d.window.isVisible(), "picking hides the popup");

    d.open();
    list = d.find("clipboardList");
    QMetaObject::invokeMethod(list, "positionViewAtBeginning");
    QTest::qWait(50);
    const auto firstEntry = [&](int index) {
        QQuickItem *item = nullptr;
        QMetaObject::invokeMethod(list, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, item), Q_ARG(int, index));
        return item;
    };
    d.clickItem(firstEntry(2));
    check(d.lastCommit().startsWith(QLatin1String("first line\nsecond")), "clicking an entry pastes all its lines");

    d.open();
    QQuickItem *multi = firstEntry(2);
    check(multi && multi->height() > 60 && multi->height() < 100, "a long entry shows three lines of text");
    QQuickItem *single = firstEntry(1);
    check(single && single->height() == 48, "a one-line entry is compact");
    QQuickItem *wide = firstEntry(4);
    QQuickItem *thumb = wide ? d.find("thumbnail", wide) : nullptr;
    check(thumb && thumb->width() <= 228 && thumb->height() <= 100 && qAbs(thumb->width() / thumb->height() - 3.0) < 0.05,
          "a large image is fitted and keeps its shape");
    QQuickItem *decoded = thumb ? d.find("decodedImage", thumb) : nullptr;
    check(decoded
              && QTest::qWaitFor(
                  [&] {
                      return decoded->property("status").toInt() == 1;
                  },
                  2000),
          "the thumbnail decodes");

    // Late image: the newest row has no aux entry until now.
    QQuickItem *late = firstEntry(0);
    check(late && late->property("imageUrl").toString().isEmpty(), "an entry with no image yet has no thumbnail");
    d.key(Qt::Key_Down);
    d.key(Qt::Key_Down);
    attachLateImage();
    check(QTest::qWaitFor(
              [&] {
                  return !firstEntry(0)->property("imageUrl").toString().isEmpty();
              },
              3000),
          "the thumbnail appears once Klipper attaches the image");
    check(intOf(list, "currentIndex") == 2, "the selection survives the late image");
    check(intOf(list, "count") == 26, "the late image updates in place");

    QQuickItem *hide = d.find("hideButton", firstEntry(1));
    d.clickItem(hide);
    QTest::qWait(60);
    check(intOf(list, "count") == 25, "hide removes an entry from the list");

    d.clickItem(d.find("pinButton", firstEntry(1)));
    QTest::qWait(60);
    check(d.pins.pins().size() == 1, "pin stores a copy");
    check(firstEntry(0)->property("pinned").toBool(), "pinned entries come first");
    d.clickItem(d.find("pinButton", firstEntry(0)));
    QTest::qWait(60);
    check(d.pins.pins().isEmpty(), "unpin removes it");
    check(intOf(list, "count") == 25 && d.pins.kept().isEmpty(), "unpinning something still in Klipper leaves one copy");

    list->setProperty("contentY", 120);
    QTest::qWait(60);
    d.clickItem(d.find("pinButton", firstEntry(5)));
    QTest::qWait(500);
    check(d.pins.pins().size() == 1 && qAbs(list->property("contentY").toReal() - 120) < 2, "pinning keeps the scroll position");
    QMetaObject::invokeMethod(list->property("model").value<QObject *>(), "togglePin", Q_ARG(int, 0));
    QTest::qWait(500);
    check(d.pins.pins().isEmpty() && intOf(list, "count") == 25, "unpinning puts the entry back");
    list->setProperty("contentY", 0);
    QTest::qWait(60);

    const int unfiltered = intOf(list, "count");
    list->setProperty("contentY", 120);
    QTest::qWait(60);
    d.key(Qt::Key_F);
    d.key(Qt::Key_I);
    d.key(Qt::Key_R);
    QTest::qWait(60);
    check(intOf(list, "count") == 1, "typing filters the history");
    check(firstEntry(0)->opacity() == 1 && firstEntry(0)->scale() == 1, "filter results appear without row animations");
    check(qAbs(list->property("contentY").toReal()) < 1, "filter results start at the top");
    d.key(Qt::Key_Backspace);
    d.key(Qt::Key_Backspace);
    d.key(Qt::Key_Backspace);
    check(intOf(list, "count") == unfiltered, "clearing the search lists everything again");

    d.spy.clear();
    d.key(Qt::Key_F);
    d.key(Qt::Key_I);
    d.key(Qt::Key_R);
    d.key(Qt::Key_Return);
    QTest::qWait(60);
    check(d.spy.size() == 1 && d.spy.at(0).at(0).toString().contains(QLatin1String("fir"), Qt::CaseInsensitive),
          "Enter after typing picks from the new results");
    d.open();

    QTest::qWait(60);
    QMetaObject::invokeMethod(list, "positionViewAtBeginning");
    QTest::qWait(50);
    const qreal before = list->property("contentY").toReal();
    const QPointF centre = list->mapToScene(QPointF(list->width() / 2, list->height() / 2));
    QWheelEvent wheel(centre, QPointF(centre), QPoint(), QPoint(0, -120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(&d.window, &wheel);
    QTest::qWait(250);
    const qreal moved = list->property("contentY").toReal() - before;
    qInfo("one wheel notch moved %.1f px", moved);
    check(qAbs(moved - 60) < 1, "one wheel notch scrolls Plasma's fixed step");

    QMetaObject::invokeMethod(list, "positionViewAtBeginning");
    QTest::qWait(50);
    const qreal beforeMouse = list->property("contentY").toReal();
    QWheelEvent waylandWheel(centre, QPointF(centre), QPoint(0, -15), QPoint(0, -120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(&d.window, &waylandWheel);
    QTest::qWait(300);
    check(qAbs(list->property("contentY").toReal() - beforeMouse - 60) < 1, "a mouse wheel's pixel deltas don't bypass the step");

    QMetaObject::invokeMethod(list, "positionViewAtBeginning");
    QTest::qWait(50);
    for (int i = 0; i < 10; ++i) {
        QWheelEvent notch(centre, QPointF(centre), QPoint(), QPoint(0, -120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(&d.window, &notch);
    }
    bool sawFade = false;
    QQuickItem *rows = list->property("contentItem").value<QQuickItem *>();
    for (int i = 0; i < 40 && !sawFade; ++i) {
        QTest::qWait(8);
        const auto children = rows->childItems();
        sawFade = std::any_of(children.begin(), children.end(), [](QQuickItem *row) {
            return row->objectName() == QLatin1String("entry") && row->opacity() < 1;
        });
    }
    check(sawFade, "entries fade in when scrolling quickly");
    QTest::qWait(400);
    const auto settled = rows->childItems();
    check(std::all_of(settled.begin(),
                      settled.end(),
                      [](QQuickItem *row) {
                          return row->objectName() != QLatin1String("entry") || row->opacity() == 1;
                      }),
          "every entry finishes fading in");
    QMetaObject::invokeMethod(list, "positionViewAtBeginning");
    QTest::qWait(50);

    const auto touchpad = [&](Qt::ScrollPhase phase, int pixels) {
        QWheelEvent event(centre, QPointF(centre), QPoint(0, pixels), QPoint(0, pixels * 2), Qt::NoButton, Qt::NoModifier, phase, false);
        QCoreApplication::sendEvent(&d.window, &event);
        QTest::qWait(20);
    };
    touchpad(Qt::ScrollBegin, 0);
    touchpad(Qt::ScrollUpdate, -30);
    touchpad(Qt::ScrollUpdate, -30);
    check(list->property("scrolling").toBool(), "a touchpad gesture counts as scrolling");
    QObject *model = list->property("model").value<QObject *>();
    model->setProperty("filter", QStringLiteral("alpha"));
    QTest::qWait(60);
    touchpad(Qt::ScrollEnd, 0);
    check(!list->property("scrolling").toBool(), "a gesture ends even if the list stopped overflowing");
    model->setProperty("filter", QString());
    QTest::qWait(60);
}

void testPasteFocus(Driver &d)
{
    const auto pick = [&] {
        d.pasteSpy.clear();
        d.key(Qt::Key_Return);
    };
    const auto decided = [&](int timeoutMs) {
        return QTest::qWaitFor(
            [&] {
                return !d.pasteSpy.isEmpty();
            },
            timeoutMs);
    };

    d.open();
    pick();
    check(decided(400) && d.pasteSpy.last().at(0).toBool(), "paste goes ahead when focus never left the window");
    check(!d.pasteSpy.last().at(1).toBool(), "an ordinary window gets Ctrl+V");

    d.open(QStringLiteral("org.kde.konsole"), QStringLiteral("window-2"));
    pick();
    check(decided(400) && d.pasteSpy.last().at(1).toBool(), "a terminal gets Ctrl+Shift+V");

    d.open();
    d.window.WindowActivated(QStringLiteral("the-popup"));
    pick();
    QTest::qWait(250);
    check(d.pasteSpy.isEmpty(), "paste waits while focus hasn't returned");
    d.window.WindowActivated(QStringLiteral("window-1"));
    check(d.pasteSpy.size() == 1 && d.pasteSpy.last().at(0).toBool(), "paste follows as soon as focus returns");

    d.open();
    d.window.WindowActivated(QStringLiteral("another-window"));
    pick();
    check(decided(1000) && !d.pasteSpy.last().at(0).toBool(), "paste is abandoned if focus went elsewhere");

    d.open(QStringLiteral("org.kde.kate"), QString());
    pick();
    check(decided(1000) && !d.pasteSpy.last().at(0).toBool(), "paste is abandoned with no window to return to");
}

void addHistoryRow(const QString &uuid, double time, const QString &text, const QByteArray &image);

void testHardening(Driver &d)
{
    const auto encoded = [](const char *format) {
        QByteArray bytes;
        QBuffer buffer(&bytes);
        buffer.open(QIODevice::WriteOnly);
        QImage image(16, 16, QImage::Format_RGB32);
        image.fill(Qt::cyan);
        return image.save(&buffer, format) ? bytes : QByteArray();
    };
    QList<QPair<QByteArray, QByteArray>> samples;
    samples.emplaceBack("svg", "<?xml version=\"1.0\"?>\n<!-- A comment -->\n<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"16\" height=\"16\"/>");
    for (const char *format : {"tiff", "ico", "avif", "jxl", "heif"}) {
        const QByteArray bytes = encoded(format);
        if (bytes.isEmpty()) {
            qInfo("(%s can't be encoded here, so it isn't tested)", format);
        } else {
            samples.emplaceBack(format, bytes);
        }
    }
    for (int i = 0; i < samples.size(); ++i) {
        addHistoryRow(uuidFor(0x300 + i), 4000 + i, QString(), samples.at(i).second);
    }
    const QByteArray unlisted = encoded("pcx");
    addHistoryRow(uuidFor(0x3ff), 5000, QString(), unlisted);
    d.open();
    QQuickItem *list = d.find("clipboardList");
    const auto entryAt = [&](int index) {
        QQuickItem *item = nullptr;
        QMetaObject::invokeMethod(list, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, item), Q_ARG(int, index));
        return item;
    };
    QQuickItem *row = entryAt(0);
    check(!unlisted.isEmpty() && row && row->property("imageUrl").toString().isEmpty(), "an image type outside the allowed list isn't decoded");
    for (int i = 0; i < samples.size(); ++i) {
        QQuickItem *entry = entryAt(int(samples.size()) - i);
        QQuickItem *decoded = entry ? d.find("decodedImage", entry) : nullptr;
        const bool shown = decoded && !entry->property("imageUrl").toString().isEmpty()
            && QTest::qWaitFor(
                               [&] {
                                   return decoded->property("status").toInt() == 1;
                               },
                               3000);
        check(shown, QByteArray("a clipboard image in format " + samples.at(i).first + " gets a thumbnail").constData());
    }

    d.window.hide();
    QTest::qWait(50);
    QSignalSpy changed(&d.store, &KlipperStore::changed);
    QMetaObject::invokeMethod(&d.store, "scheduleReload");
    QTest::qWait(300);
    check(changed.isEmpty(), "Klipper's changes aren't read while the popup is hidden");

    const auto ids = [&] {
        QStringList result;
        const auto items = d.store.items();
        for (const ClipItem &item : items) {
            result.append(item.id);
        }
        return result;
    };
    const QStringList before = ids();
    {
        QSqlDatabase db = QSqlDatabase::database(QStringLiteral("fixture"));
        db.open();
        QSqlQuery lock(db);
        lock.exec(QStringLiteral("BEGIN EXCLUSIVE"));
        d.store.reload();
        lock.exec(QStringLiteral("COMMIT"));
        lock.finish();
        db.close();
    }
    check(!before.isEmpty() && ids() == before, "a busy database keeps the current list");

    const QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/clipwin/pins");
    const auto others = QFile::ReadGroup | QFile::WriteGroup | QFile::ExeGroup | QFile::ReadOther | QFile::WriteOther | QFile::ExeOther;
    d.pins.pin(QStringLiteral("private"), QStringLiteral("x"), {});
    check(QFile::exists(dir + QStringLiteral("/private.pin")) && !(QFile::permissions(dir + QStringLiteral("/private.pin")) & others),
          "a pin file is readable by its owner only");
    d.pins.unpin(QStringLiteral("private"), false);

    const auto mode = QFile::permissions(dir);
    QFile::setPermissions(dir, mode | QFile::ReadOther | QFile::ExeOther);
    d.pins.pin(QStringLiteral("exposed"), QStringLiteral("x"), {});
    check(!QFile::exists(dir + QStringLiteral("/exposed.pin")), "nothing is written to a folder others can read");
    d.pins.unpin(QStringLiteral("exposed"), false);
    QFile::setPermissions(dir, mode);
}

void testGrid(Driver &d, QQuickItem *grid, QQuickItem *search, const char *what)
{
    const qreal cell = grid->property("cellWidth").toReal();
    const auto cellAt = [&](int column) {
        return grid->mapToScene(QPointF(cell * (column + 0.5), cell * 0.5));
    };
    grid->setProperty("contentY", 0);
    QTest::qWait(30);
    const int before = d.spy.size();
    d.clickAt(cellAt(2));
    const int base = intOf(grid, "currentIndex");
    check(d.spy.size() == before, "first click does not paste");
    check(grid->hasActiveFocus(), "first click moves focus to the grid");
    d.key(Qt::Key_Right);
    check(intOf(grid, "currentIndex") == base + 1, "Right moves the highlight");
    check(d.spy.size() == before, "arrow keys do not paste");
    d.clickAt(cellAt(3));
    check(d.spy.size() == before + 1, "clicking the highlighted cell pastes it");
    qInfo("(%s picked \"%s\")", what, qPrintable(d.lastCommit()));
    Q_UNUSED(search);
}

void testSymbols(Driver &d)
{
    d.open();
    d.gotoTab(2);
    QQuickItem *page = d.find("symbolsPage");
    QQuickItem *grid = d.find("grid", page);
    QQuickItem *search = d.find("symbolSearch");
    QQuickItem *name = d.find("symbolName");
    check(search->hasActiveFocus(), "search has focus on the Symbols tab");
    check(page->property("model").value<QObject *>()->property("sectionIndex").toInt() == 0, "Symbols opens on All");
    check(page->property("currentGlyph").toString() == QLatin1String("!"), "starts on the exclamation mark");
    check(name->property("text").toString() == QLatin1String("EXCLAMATION MARK"), "the panel names the character");
    check(d.find("symbolCategory")->property("text").toString() == QLatin1String("Punctuation, Other"), "the panel gives the category");
    check(qRound(grid->width() / grid->property("cellWidth").toReal()) == 8, "the grid has eight columns");
    d.shot("symbols");

    testGrid(d, grid, search, "symbol");

    d.open();
    d.gotoTab(2);
    QObject *model = page->property("model").value<QObject *>();
    d.key(Qt::Key_A);
    d.key(Qt::Key_R);
    d.key(Qt::Key_R);
    d.key(Qt::Key_O);
    d.key(Qt::Key_W);
    QTest::qWait(150);
    const int results = intOf(grid, "count");
    qInfo("search \"arrow\" found %d characters", results);
    check(results > 50 && results < 5000, "search finds characters by name");
    check(page->property("currentName").toString().contains(QLatin1String("ARROW")), "search results have names");
    d.shot("symbols-search");
    for (int i = 0; i < 5; ++i) {
        d.key(Qt::Key_Backspace);
    }
    QTest::qWait(100);
    check(model->property("sectionIndex").toInt() == 0, "clearing search returns to All");

    d.spy.clear();
    d.key(Qt::Key_P);
    d.key(Qt::Key_I);
    d.key(Qt::Key_Return);
    QTest::qWait(150);
    check(d.spy.isEmpty() && d.window.isVisible(), "Enter runs a short search");
    d.key(Qt::Key_Return);
    QTest::qWait(60);
    check(d.spy.size() == 1, "the next Enter chooses a result");
    d.open();
    d.gotoTab(2);

    d.key(Qt::Key_P);
    d.key(Qt::Key_I);
    d.key(Qt::Key_Return);
    QTest::qWait(150);
    d.key(Qt::Key_N);
    QTest::qWait(150);
    d.key(Qt::Key_Backspace);
    QTest::qWait(150);
    d.spy.clear();
    d.key(Qt::Key_Return);
    QTest::qWait(150);
    check(d.spy.isEmpty() && d.window.isVisible(), "Enter searches again after the short text was edited");
    d.open();
    d.gotoTab(2);

    QQuickItem *menu = d.find("sectionMenu");
    d.clickItem(menu);
    QTest::qWait(450);
    check(menu->property("opened").toBool(), "the filter menu opens");
    d.shot("symbols-menu");
    d.key(Qt::Key_Escape);
    QTest::qWait(250);
    check(!menu->property("opened").toBool() && d.window.isVisible(), "Esc closes the menu, not the popup");

    model->setProperty("sectionIndex", 2);
    QTest::qWait(60);
    check(model->property("sectionIndex").toInt() == 2, "a section can be chosen");
    d.window.hide();
    d.open();
    check(model->property("sectionIndex").toInt() == 0, "reopening resets Symbols to All");
}

void testEmoji(Driver &d)
{
    d.open();
    d.gotoTab(1);
    QQuickItem *loader = d.find("emojiLoader");
    check(loader->property("status").toInt() == 1, "emoji page loaded");
    QQuickItem *page = loader->property("item").value<QQuickItem *>();
    QQuickItem *grid = d.find("grid", page);
    QQuickItem *search = d.find("emojiSearch");
    check(search->hasActiveFocus(), "search has focus on the Emoji tab");
    page->setProperty("category", QStringLiteral("__all"));
    QTest::qWait(100);
    d.shot("emoji");
    testGrid(d, grid, search, "emoji");
    d.open();
    d.gotoTab(1);
    page->setProperty("category", QStringLiteral("__all"));
    QTest::qWait(100);
    d.key(Qt::Key_S);
    QTest::qWait(60);
    check(search->property("text").toString() == QLatin1String("s"), "typing on the tab searches");
}

void testPinThenClearAll(Driver &d)
{
    d.open();
    QQuickItem *list = d.find("clipboardList");
    const auto entryAt = [&](int index) {
        QQuickItem *item = nullptr;
        QMetaObject::invokeMethod(list, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, item), Q_ARG(int, index));
        return item;
    };
    QQuickItem *row = entryAt(1);
    const QString text = row->property("preview").toString();
    d.clickItem(d.find("pinButton", row));
    QTest::qWait(60);
    check(d.pins.pins().size() == 1, "the entry is pinned");

    d.clickItem(d.find("clearAll"));
    QTest::qWait(100);
    check(intOf(list, "count") == 1, "Clear all leaves only the pinned entry");
    check(d.store.items().isEmpty(), "Clear all emptied the history");

    d.clickItem(d.find("pinButton", entryAt(0)));
    QTest::qWait(100);
    check(d.pins.pins().isEmpty(), "the entry is unpinned");
    check(intOf(list, "count") == 1 && entryAt(0)->property("preview").toString() == text, "the unpinned entry stays in the list");
    check(!entryAt(0)->property("pinned").toBool(), "it shows as an ordinary entry");
    d.shot("kept-entry");

    PinStore reloaded;
    check(reloaded.kept().size() == 1, "it is still there after a restart");

    d.clickItem(entryAt(0));
    check(d.lastCommit().startsWith(text.left(10)), "it can still be pasted");

    d.open();
    list = d.find("clipboardList");
    check(intOf(list, "count") == 1, "it survives reopening the popup");
    d.clickItem(d.find("clearAll"));
    QTest::qWait(100);
    check(intOf(list, "count") == 0 && d.pins.kept().isEmpty(), "the next Clear all removes it");
}

/// A row as Klipper would add it, with the image stored under its own SHA-1.
void addHistoryRow(const QString &uuid, double time, const QString &text, const QByteArray &image = {})
{
    QSqlDatabase db = QSqlDatabase::database(QStringLiteral("fixture"));
    db.open();
    QSqlQuery query(db);
    query.prepare(QStringLiteral("INSERT INTO main VALUES(?, ?, ?, ?, ?, 0)"));
    query.addBindValue(uuid);
    query.addBindValue(time);
    query.addBindValue(time);
    query.addBindValue(image.isEmpty() ? QStringLiteral("text/plain") : QStringLiteral("image/png"));
    query.addBindValue(text);
    query.exec();
    if (!image.isEmpty()) {
        const QString dataId = QString::fromLatin1(QCryptographicHash::hash(image, QCryptographicHash::Sha1).toHex());
        writeBlob(uuid, dataId, image);
        query.exec(QStringLiteral("INSERT INTO aux VALUES('%1', 'image/png', '%2')").arg(uuid, dataId));
    }
    query.finish();
    db.close();
}

void testHandBackToKlipper(Driver &d)
{
    const QByteArray image = png(60, 40, Qt::magenta);
    addHistoryRow(uuidFor(0x100), 3000, QStringLiteral("hand me back"));
    addHistoryRow(uuidFor(0x101), 3001, QString(), image);
    d.open();
    QQuickItem *list = d.find("clipboardList");
    const auto entryAt = [&](int index) {
        QQuickItem *item = nullptr;
        QMetaObject::invokeMethod(list, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, item), Q_ARG(int, index));
        return item;
    };
    check(intOf(list, "count") == 2, "a text and an image entry are listed");
    d.clickItem(d.find("pinButton", entryAt(1))); // The pinned one moves to the top,
    QTest::qWait(60);
    d.clickItem(d.find("pinButton", entryAt(1))); // so the other is at row 1 again.
    QTest::qWait(60);
    d.clickItem(d.find("clearAll"));
    QTest::qWait(100);
    check(intOf(list, "count") == 2 && d.pins.pins().size() == 2, "both survive Clear all while pinned");

    const qsizetype before = d.handBackSpy.size();
    d.clickItem(d.find("pinButton", entryAt(0)));
    QTest::qWait(60);
    d.clickItem(d.find("pinButton", entryAt(0)));
    QTest::qWait(60);
    check(d.handBackSpy.size() == before + 2, "unpinning hands each entry back");
    bool handedBackText = false;
    for (const QList<QVariant> &call : std::as_const(d.handBackSpy)) {
        handedBackText = handedBackText || call.at(0).toString() == QLatin1String("hand me back");
    }
    check(handedBackText, "the handed-back entry has its text");
    check(d.pins.kept().size() == 2, "copies are kept until Klipper has them");

    // Klipper records them under ids of its own.
    addHistoryRow(uuidFor(0x200), 3002, QStringLiteral("hand me back"));
    addHistoryRow(uuidFor(0x201), 3003, QString(), image);
    d.open();
    list = d.find("clipboardList");
    check(intOf(list, "count") == 2, "entries back in Klipper aren't listed twice");
    check(d.pins.kept().isEmpty(), "the kept copies are dropped once Klipper has them");

    const qsizetype afterKlipper = d.handBackSpy.size();
    d.clickItem(d.find("pinButton", entryAt(0)));
    QTest::qWait(60);
    d.clickItem(d.find("pinButton", entryAt(0)));
    QTest::qWait(60);
    check(d.handBackSpy.size() == afterKlipper, "an entry still in Klipper isn't handed back");
}

void testShell(Driver &d)
{
    d.open();
    QQuickItem *clipboard = d.find("clipboardPage");
    check(clipboard->isVisible(), "opens on Clipboard");
    QQuickItem *card = d.find("card");
    check(qFuzzyCompare(card->scale(), 1.0) && qFuzzyCompare(card->opacity(), 1.0), "the open animation settles at full size");
    const QPoint position = d.window.position();
    d.key(Qt::Key_Tab);
    QTest::qWait(500);
    check(d.find("emojiLoader")->isVisible(), "Tab goes to the next page");
    check(d.window.position() == position, "changing tabs keeps the popup in place");
    d.key(Qt::Key_Backtab);
    QTest::qWait(500);
    check(clipboard->isVisible(), "Shift+Tab goes back");

    QQuickItem *tabs = d.find("tabs");
    check(qFuzzyCompare(tabs->width(), card->width() - 24), "the tabs fill the width");

    d.key(Qt::Key_Escape);
    QTest::qWait(300);
    check(!d.window.isVisible(), "Esc closes after the exit animation");
}
}

int main(int argc, char **argv)
{
    QTemporaryDir scratch;
    qputenv("XDG_DATA_HOME", scratch.filePath(QStringLiteral("data")).toUtf8());
    qputenv("XDG_CONFIG_HOME", scratch.filePath(QStringLiteral("config")).toUtf8());
    qputenv("XDG_STATE_HOME", scratch.filePath(QStringLiteral("state")).toUtf8());

    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    if (app.arguments().contains(QStringLiteral("--surface-only"))) {
        // Creates the real layer surface without ever mapping it, so nothing
        // appears on screen. Run with QT_QPA_PLATFORM=wayland.
        writeFixture();
        KlipperStore store;
        PinStore pins;
        PopupWindow window(&store, &pins, nullptr);
        QTest::qWait(200);
        qInfo("surface created on %s, visible: %d, status: %d", qPrintable(QGuiApplication::platformName()), window.isVisible(), int(window.status()));
        return window.handle() && !window.isVisible() ? 0 : 1;
    }
    if (argc > 1) {
        shotDir = QString::fromLocal8Bit(argv[1]);
        QDir().mkpath(shotDir);
    }

    testColors();
    writeFixture();
    {
        Driver driver;
        driver.open();
        testClipboard(driver);
        testPasteFocus(driver);
        testSymbols(driver);
        testEmoji(driver);
        testShell(driver);
        testPinThenClearAll(driver);
        testHandBackToKlipper(driver);
        testHardening(driver);
    }
    qInfo("%d failure(s)", failures);
    return failures ? 1 : 0;
}
