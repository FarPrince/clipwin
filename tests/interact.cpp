// Drives the click and keyboard behaviour of the Symbols and Emoji pages with
// simulated input. Tests the pages alone, so nothing touches the real clipboard.
// Run with QT_QPA_PLATFORM=offscreen and QT_QUICK_BACKEND=software. Data and
// config go to a temporary directory, so real history and recents are untouched.
#include "clipboardpage.h"
#include "emojipage.h"
#include "klipperstore.h"
#include "pinstore.h"
#include "symbolpage.h"

#include <KCharSelect>

#include <QApplication>
#include <QBuffer>
#include <QComboBox>
#include <QDir>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMimeData>
#include <QQuickItem>
#include <QQuickWidget>
#include <QSignalSpy>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QTableView>
#include <QTemporaryDir>
#include <QTest>

#include <algorithm>

namespace
{
int failures = 0;

void check(bool ok, const char *what)
{
    qInfo("%s  %s", ok ? "PASS" : "FAIL", what);
    failures += ok ? 0 : 1;
}

QString lastPick(const QSignalSpy &spy)
{
    return spy.isEmpty() ? QString() : spy.last().at(0).value<QMimeData *>()->text();
}

void testSymbols()
{
    SymbolPage page;
    page.resize(348, 420);
    page.show();
    page.activateWindow();
    QTest::qWaitForWindowActive(&page);
    page.focusSearch();

    auto *table = page.findChild<QTableView *>();
    auto *search = page.findChild<QLineEdit *>();
    auto *select = page.findChild<KCharSelect *>();
    QSignalSpy spy(&page, &SymbolPage::picked);

    QComboBox *section = nullptr;
    const auto combos = page.findChildren<QComboBox *>();
    for (QComboBox *combo : combos) {
        if (!combo->isHidden() && !section) {
            section = combo;
        }
    }
    qInfo("section filter: \"%s\" (index %d, first item \"%s\")", qPrintable(section->currentText()), section->currentIndex(), qPrintable(section->itemText(0)));
    check(section->currentIndex() == 0, "Symbols opens on the first section, All");
    check(section->parentWidget() == &page, "filters are laid out by the page itself");
    QTest::qWait(50);
    check(select->currentCodePoint() == U'!', "starts on the exclamation mark");

    const QModelIndex first = table->currentIndex();
    const QModelIndex next = table->model()->index(first.row(), first.column() + 1);
    const auto click = [&](const QModelIndex &index) {
        QTest::mouseClick(table->viewport(), Qt::LeftButton, {}, table->visualRect(index).center());
        QTest::qWait(30);
    };

    check(search->hasFocus(), "search box has focus at start");
    click(next);
    check(spy.isEmpty(), "first click does not paste");
    check(table->hasFocus(), "first click moves focus to the grid");
    check(table->currentIndex() == next, "first click highlights the cell");

    QTest::keyClick(table, Qt::Key_Left);
    check(table->currentIndex() == first, "Left arrow moves the highlight");
    check(spy.isEmpty(), "arrow keys do not paste");

    click(table->model()->index(first.row(), first.column()));
    check(spy.size() == 1 && lastPick(spy) == QStringLiteral("!"), "clicking the highlighted cell pastes it");

    click(next);
    check(spy.size() == 1, "clicking a different cell only moves the highlight");
    QTest::keyClick(table, Qt::Key_Return);
    check(spy.size() == 2, "Enter pastes from the grid");

    QTest::keyClick(table, Qt::Key_L);
    check(search->hasFocus() && search->text() == QStringLiteral("l"), "typing returns to the search box");

    page.reset();
    page.focusSearch();
    QTest::qWait(30);
    click(table->currentIndex());
    check(spy.size() == 2, "after search regains focus, the first click only focuses again");

    section->setCurrentIndex(1);
    QTest::qWait(50);
    check(section->currentIndex() == 1, "the filter can be changed");
    page.reset();
    QTest::qWait(50);
    check(section->currentIndex() == 0, "reset returns the filter to All");
    check(select->currentCodePoint() == U'!', "reset returns to the starting symbol");

    search->setText(QStringLiteral("latin"));
    QTest::keyClick(search, Qt::Key_Return);
    QTest::qWait(100);
    page.reset();
    QTest::qWait(100);
    check(section->currentIndex() == 0 && search->text().isEmpty(), "reset leaves search mode and returns to All");
    check(select->currentCodePoint() == U'!', "reset after a search returns to the starting symbol");
}

// Reproduces Klipper adding an entry first and attaching its image afterwards.
void testLateImage()
{
    const QString base = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/klipper");
    const QString uuid(40, QLatin1Char('a'));
    const QString dataId(40, QLatin1Char('b'));
    QDir().mkpath(base + QStringLiteral("/data/") + uuid);

    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    QImage image(40, 30, QImage::Format_RGB32);
    image.fill(Qt::red);
    image.save(&buffer, "PNG");

    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), QStringLiteral("fixture"));
        db.setDatabaseName(base + QStringLiteral("/history3.sqlite"));
        db.open();
        QSqlQuery query(db);
        query.exec(QStringLiteral("CREATE TABLE main(uuid CHAR(40) PRIMARY KEY, added_time REAL, last_used_time REAL, mimetypes TEXT, text NTEXT, starred BOOLEAN)"));
        query.exec(QStringLiteral("CREATE TABLE aux(uuid CHAR(40), mimetype TEXT, data_uuid CHAR(40), PRIMARY KEY(uuid, mimetype))"));
        query.exec(QStringLiteral("CREATE TABLE version(db_version INT)"));
        query.exec(QStringLiteral("INSERT INTO version VALUES(3)"));
        query.exec(QStringLiteral("INSERT INTO main VALUES('%1', 1000, 1000, 'image/png', '', 0)").arg(uuid));

        KlipperStore store;
        PinStore pins;
        ClipboardPage page(&store, &pins);
        page.resize(348, 420);
        page.show();
        QTest::qWait(50);

        const auto hasThumbnail = [&] {
            const auto labels = page.findChildren<QLabel *>();
            return std::any_of(labels.begin(), labels.end(), [](QLabel *label) {
                return !label->pixmap().isNull();
            });
        };
        check(!hasThumbnail(), "an entry with no image yet has no thumbnail");

        QFile blob(base + QStringLiteral("/data/") + uuid + QLatin1Char('/') + dataId);
        blob.open(QIODevice::WriteOnly);
        blob.write(png);
        blob.close();
        query.exec(QStringLiteral("INSERT INTO aux VALUES('%1', 'image/png', '%2')").arg(uuid, dataId));

        check(QTest::qWaitFor(hasThumbnail, 3000), "the thumbnail appears once Klipper attaches the image");
        query.finish();
        db.close();
    }
    QSqlDatabase::removeDatabase(QStringLiteral("fixture"));
}

void testEmoji()
{
    EmojiPage page;
    page.resize(348, 420);
    page.show();
    page.activateWindow();
    QTest::qWaitForWindowActive(&page);
    page.activate();
    QTest::qWait(400);

    auto *view = page.findChild<QQuickWidget *>();
    QQuickItem *root = view->rootObject();
    auto *grid = root->findChild<QQuickItem *>(QStringLiteral("grid"));
    root->setProperty("category", QStringLiteral("__all")); // Fixed, so the cells clicked below exist.
    QTest::qWait(100);
    QSignalSpy spy(&page, &EmojiPage::picked);
    check(grid != nullptr, "emoji page loaded");

    const qreal cell = grid->property("cellWidth").toReal();
    const auto cellPosition = [&](int column) {
        return grid->mapToScene(QPointF(cell * (column + 0.5), cell * 0.5)).toPoint();
    };
    const auto click = [&](int column) {
        QTest::mouseClick(view, Qt::LeftButton, {}, cellPosition(column), 20);
        QTest::qWait(350); // Keeps the two clicks from reading as a double-tap.
    };
    const auto current = [&] {
        return grid->property("currentIndex").toInt();
    };

    click(2);
    check(spy.isEmpty(), "first emoji click does not paste");
    check(current() == 2, "first emoji click highlights the cell");
    check(grid->hasActiveFocus(), "first emoji click moves focus to the grid");

    QTest::keyClick(view, Qt::Key_Right);
    check(current() == 3, "Right arrow moves the emoji highlight");
    check(spy.isEmpty(), "arrow keys do not paste an emoji");

    click(3);
    check(spy.size() == 1, "clicking the highlighted emoji pastes it");

    click(5);
    check(spy.size() == 1 && current() == 5, "clicking a different emoji only moves the highlight");
    QTest::keyClick(view, Qt::Key_Return);
    check(spy.size() == 2, "Enter pastes the highlighted emoji");

    QTest::keyClick(view, Qt::Key_S);
    QTest::qWait(30);
    check(!grid->hasActiveFocus(), "typing leaves the emoji grid for search");
}
}

int main(int argc, char **argv)
{
    QTemporaryDir scratch;
    qputenv("XDG_DATA_HOME", scratch.filePath(QStringLiteral("data")).toUtf8());
    qputenv("XDG_CONFIG_HOME", scratch.filePath(QStringLiteral("config")).toUtf8());
    qputenv("XDG_STATE_HOME", scratch.filePath(QStringLiteral("state")).toUtf8());

    QApplication app(argc, argv);
    qRegisterMetaType<QMimeData *>(); // Lets QSignalSpy record the picked() signals.
    testLateImage();
    testSymbols();
    testEmoji();
    qInfo("%d failure(s)", failures);
    return failures ? 1 : 0;
}
