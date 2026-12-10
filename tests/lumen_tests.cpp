#include <cmath>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QtQuickTest/quicktest.h>
#include <QtTest>

#include "fakescreen.h"
#include "fakehttp.h"
#include "backend.h"
#include "fakeopenrgb.h"
#include "paintitems.h"
#include "theme.h"
#include "translator.h"

namespace {

bool write(const QString &path, const QByteArray &contents) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

int lines(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().count('\n') : 0;
}

// The window's item with this objectName. What a Repeater, ListView or Loader
// makes isn't a QObject child of the window, so findChild never finds it; walk
// the items instead. Popups aren't items: find those with findChild.
QQuickItem *item(QQuickItem *from, const QString &name) {
    for (auto *child : from->childItems()) {
        if (child->objectName() == name)
            return child;
        if (auto *found = item(child, name))
            return found;
    }
    return nullptr;
}

// A hyprctl that answers with response.json beside it and counts its calls.
QString fakeHyprctl(const QString &directory) {
    const QString command = directory + "/hyprctl";
    write(command, "#!/bin/bash\necho >> '" + directory.toUtf8() + "/calls'\ncat '" + directory.toUtf8()
                       + "/response.json'\n");
    QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return command;
}

QJsonObject readCatalog(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

// The placeholders in a text, sorted: %1 to %99, and the count (%n, %Ln).
QStringList placeholders(const QString &text) {
    static const QRegularExpression placeholder("%L?(?:[1-9][0-9]?|n)");
    QStringList found;
    for (auto it = placeholder.globalMatch(text); it.hasNext();)
        found << it.next().captured();
    found.sort();
    return found;
}

// Every text the sources hand to qsTr() or tr(), and whether a call passes it
// a count. It walks the code a token at a time, so a string never hides a
// comment or the other way round, C++'s adjacent literals join, and QML's
// single quotes count. A text that isn't a literal can't be in a catalog.
QMap<QString, bool> translatables(const QString &folder, QStringList *problems) {
    QMap<QString, bool> found;
    for (const QFileInfo &info : QDir(folder).entryInfoList({"*.qml", "*.js", "*.cpp", "*.h"}, QDir::Files)) {
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString code = QString::fromUtf8(file.readAll());
        qsizetype i = 0;
        auto literal = [&](QString *text) {
            const QChar quote = code[i++];
            for (; i < code.size() && code[i] != quote; ++i) {
                if (code[i] == '\\' && i + 1 < code.size()) {
                    const QChar escaped = code[++i];
                    const int digits = escaped == 'u' ? 4 : escaped == 'x' ? 2 : 0;
                    bool hex = false;
                    const ushort unit = code.mid(i + 1, digits).toUShort(&hex, 16);
                    if (digits && hex) {
                        *text += QChar(unit);
                        i += digits;
                    } else {
                        *text += escaped == 'n' ? QChar('\n') : escaped == 't' ? QChar('\t') : escaped;
                    }
                } else {
                    *text += code[i];
                }
            }
            ++i;
        };
        auto skipSpace = [&] {
            while (i < code.size() && code[i].isSpace())
                ++i;
        };
        while (i < code.size()) {
            const QChar c = code[i];
            if (code.mid(i, 2) == "//") {
                i = code.indexOf('\n', i);
                if (i < 0)
                    break;
            } else if (code.mid(i, 2) == "/*") {
                i = code.indexOf("*/", i + 2);
                if (i < 0)
                    break;
                i += 2;
            } else if (c == '"' || c == '\'') {
                QString skipped;
                literal(&skipped);
            } else if (c.isLetter() || c == '_') {
                const qsizetype start = i;
                while (i < code.size() && (code[i].isLetterOrNumber() || code[i] == '_'))
                    ++i;
                const QString word = code.mid(start, i - start);
                skipSpace();
                if ((word != "qsTr" && word != "tr") || i >= code.size() || code[i] != '(')
                    continue;
                ++i;
                skipSpace();
                if (i >= code.size() || (code[i] != '"' && code[i] != '\'')) {
                    *problems << info.fileName() + ": not a literal: " + code.mid(start, 40);
                    continue;
                }
                QString text;
                do {
                    literal(&text);
                    skipSpace();
                } while (i < code.size() && code[i] == '"');
                // The arguments after the text, to the call's closing parenthesis.
                int depth = 0, commas = 0;
                while (i < code.size()) {
                    const QChar d = code[i];
                    if (d == '"' || d == '\'') {
                        QString skipped;
                        literal(&skipped);
                        continue;
                    }
                    if (d == '(' || d == '[' || d == '{')
                        ++depth;
                    else if ((d == ')' || d == ']' || d == '}') && depth-- == 0)
                        break;
                    else if (d == ',' && depth == 0)
                        ++commas;
                    ++i;
                }
                found[text] = found.value(text) || commas >= 2;
            } else {
                ++i;
            }
        }
    }
    return found;
}

// Loads the real window against the demo devices of a fake OpenRGB, in a
// temp language and theme, so nothing depends on the desktop's.
struct Window {
    QTemporaryDir dir;
    Translator translator{dir.path() + "/language"};
    Theme theme{dir.path()};
    FakeOpenRgbServer fake;
    std::unique_ptr<Backend> backend;
    QQmlApplicationEngine engine;
    QStringList warnings;
    QQuickWindow *window = nullptr;

    explicit Window(bool withServer, std::shared_ptr<Updater> updater = {}) {
        // English unless a test picks a language, whatever this machine's is.
        translator.setSystemLanguages({"en-US"});
        QCoreApplication::installTranslator(&translator);
        Backend::Options options;
        options.updater = std::move(updater);
        // Tests never capture the real screen.
        options.screenSource = [] { return std::make_unique<FakeScreenSource>(); };
        if (withServer) {
            fake.setDevices(FakeOpenRgbServer::demoDevices());
            fake.listen();
            options.port = fake.port();
            options.demo = true;
        } else {
            QTcpServer probe;
            probe.listen(QHostAddress::LocalHost, 0);
            options.port = probe.serverPort();
        }
        backend = std::make_unique<Backend>(options);
        QObject::connect(&engine, &QQmlEngine::warnings, &engine, [this](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", backend.get());
        engine.load(QUrl("qrc:/Main.qml"));
        if (!engine.rootObjects().isEmpty())
            window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    }
    ~Window() { QCoreApplication::removeTranslator(&translator); }

    QQuickItem *find(const QString &name) const { return item(window->contentItem(), name); }
    QPoint at(QQuickItem *target, double fx = 0.5, double fy = 0.5) const {
        return target->mapToScene(QPointF(target->width() * fx, target->height() * fy)).toPoint();
    }
    void drag(const QPoint &from, const QPoint &to) const {
        QTest::mousePress(window, Qt::LeftButton, {}, from);
        for (int i = 1; i <= 10; ++i)
            QTest::mouseMove(window, from + (to - from) * i / 10);
        QTest::mouseRelease(window, Qt::LeftButton, {}, to);
    }
};

} // namespace

class LumenTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() {
        QQuickStyle::setStyle("Material");
        registerQmlTypes();
    }

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QColor("black"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.radius(), 0);
    }

    void themeReadsThePalette() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/colors.toml", "mode = \"light\"\n"
                                                         "theme_type = \"dark\"\n"
                                                         "accent = \"#112233\"\n"
                                                         "bg = #fafafa # paper\n"
                                                         "foreground = '#202020'\n"
                                                         "color1 = \"#aa0000\"\n"));

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#112233"));
        QCOMPARE(theme.accentForeground(), QColor("white"));
        QCOMPARE(theme.background(), QColor("#fafafa"));
        QCOMPARE(theme.foreground(), QColor("#202020"));
        QCOMPARE(theme.colors().value("red").value<QColor>(), QColor("#aa0000"));
        QVERIFY(theme.light());
    }

    void themeFollowsTheDesktopWithoutOmarchy() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QSignalSpy changed(&theme, &Theme::changed);
        theme.setSystemLook({true, QColor("#005fb8"), 4});
        QCOMPARE(changed.count(), 1);
        QVERIFY(theme.light());
        QCOMPARE(theme.accent(), QColor("#005fb8"));
        QCOMPARE(theme.accentForeground(), QColor("white"));
        QCOMPARE(theme.colors().value("accent").value<QColor>(), QColor("#005fb8"));
        QVERIFY(theme.background().lightness() > 200);
        QVERIFY(theme.foreground().lightness() < 60);
        QCOMPARE(theme.radius(), 4);

        // Dark, and a desktop with no accent of its own: Lumen's yellow.
        theme.setSystemLook({false, QColor(), 4});
        QCOMPARE(changed.count(), 2);
        QVERIFY(!theme.light());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QVERIFY(theme.background().lightness() < 40);
        // The same look again changes nothing.
        theme.setSystemLook({false, QColor(), 4});
        QCOMPARE(changed.count(), 2);
    }

    void anOmarchyThemeWinsOverTheDesktop() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/colors.toml", "accent = \"#112233\"\nbackground = \"#101010\"\n"));
        Theme theme(dir.path());
        QSignalSpy changed(&theme, &Theme::changed);
        theme.setSystemLook({true, QColor("#005fb8"), 4});
        QCOMPARE(changed.count(), 0);
        QCOMPARE(theme.accent(), QColor("#112233"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.radius(), 0);
    }

    void themeAsksHyprlandAgainOnlyWhenItReloads() {
#ifdef Q_OS_WIN
        QSKIP("Hyprland, and this test's bash hyprctl, are Unix-only");
#endif
        // The fake Hyprland lives outside the theme directory, whose changes
        // the Theme also follows.
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));

        // Once on start, and once more when the event socket connects.
        Theme theme(dir.path(), nullptr, command, events.fullServerName());
        QTRY_VERIFY(events.hasPendingConnections());
        QLocalSocket *hyprland = events.nextPendingConnection();
        QTRY_COMPARE(lines(hypr.filePath("calls")), 2);
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":10}"));
        QTest::qWait(300);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        // Events arrive in pieces; only a whole configreloaded line counts.
        hyprland->write("activewindow>>kitty,~\nconfigrel");
        hyprland->flush();
        QTest::qWait(100);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("oaded>>\n");
        QTRY_COMPARE(theme.radius(), 10);
        QCOMPARE(lines(hypr.filePath("calls")), 3);
    }

    void themeReachesHyprlandOnceItListens() {
#ifdef Q_OS_WIN
        QSKIP("Hyprland, and this test's bash hyprctl, are Unix-only");
#endif
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        Theme theme(dir.path(), nullptr, command, hypr.filePath("events.sock"));
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":8}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));
        QTRY_VERIFY_WITH_TIMEOUT(events.hasPendingConnections(), 5000);
        QTRY_COMPARE(theme.radius(), 8);
    }

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheSystemWithoutOmarchy() {
        const QStringList catalogs{"da", "de", "pt-BR", "zh-CN", "zh-TW", "no"};
        QCOMPARE(Translator::languageFor({"de-DE"}, catalogs), QString("de"));
        QCOMPARE(Translator::languageFor({"de_AT"}, catalogs), QString("de"));
        QCOMPARE(Translator::languageFor({"zh-Hans-CN"}, catalogs), QString("zh-CN"));
        QCOMPARE(Translator::languageFor({"zh-Hant-TW"}, catalogs), QString("zh-TW"));
        QCOMPARE(Translator::languageFor({"zh-HK"}, catalogs), QString("zh-TW"));
        QCOMPARE(Translator::languageFor({"zh-HK"}, {"zh-CN"}), QString("zh-CN"));
        QCOMPARE(Translator::languageFor({"pt-PT"}, catalogs), QString("pt-BR"));
        QCOMPARE(Translator::languageFor({"nb-NO"}, catalogs), QString("no"));
        // The first language with a catalog, and English is one.
        QCOMPARE(Translator::languageFor({"sv-SE", "da-DK"}, catalogs), QString("da"));
        QCOMPARE(Translator::languageFor({"en-CA", "da-DK"}, catalogs), QString("en"));
        QCOMPARE(Translator::languageFor({"sv-SE"}, catalogs), QString("en"));
        QCOMPARE(Translator::languageFor({}, catalogs), QString("en"));

        // No Omarchy language file: the system's language.
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/da.json", R"({"Save": "Gem"})"));
        Translator translator(dir.path() + "/omarchy/language", dir.path());
        translator.setSystemLanguages({"da-DK", "en-US"});
        QCOMPARE(translator.language(), QString("da"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Gem"));
        // A pick in Omarchy wins over the system.
        QVERIFY(QDir(dir.path()).mkpath("omarchy"));
        QVERIFY(write(dir.path() + "/omarchy/language", "en\n"));
        QTRY_COMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "pt-BR\n"));
        QVERIFY(write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})"));
        QVERIFY(write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorSeesAFirstPick() {
        // Before the first pick there is no ~/.config/omarchy to watch.
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/da.json", R"({"Save": "Gem"})"));
        Translator translator(dir.path() + "/omarchy/language", dir.path());
        QVERIFY(QDir(dir.path()).mkpath("omarchy"));
        QVERIFY(write(dir.path() + "/omarchy/language", "da\n"));
        QTRY_COMPARE(translator.translate("Main", "Save"), QString("Gem"));
    }

    void translatorPicksPluralForms() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "ru\n"));
        QVERIFY(write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"},
                                                   "%n files": {"one": "%n file", "other": "%n files"}})"));
        QVERIFY(write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        // An untranslated counted string falls back to English, with English rules.
        QCOMPARE(translator.translate("Main", "%n files", nullptr, 21), QString("%n files"));
    }

    void englishCatalogListsEveryString() {
        // en.json is what translators work from: every text the sources
        // translate is in it, as itself or, when counted, as its English
        // plural forms, and nothing else is.
        const QString sources = QFileInfo(QFINDTESTDATA("../src/Main.qml")).absolutePath();
        QStringList problems;
        const QMap<QString, bool> used = translatables(sources, &problems);
        const QJsonObject english = readCatalog(sources + "/i18n/en.json");
        for (auto it = used.begin(); it != used.end(); ++it) {
            const QJsonValue value = english.value(it.key());
            if (value.isUndefined())
                problems << "missing from en.json: " + it.key();
            else if (it.value() && (value.toObject().keys() != QStringList{"one", "other"}
                                    || value.toObject().value("other").toString() != it.key()))
                problems << "counted, so needs its one and other forms: " + it.key();
            else if (!it.value() && value.toString() != it.key())
                problems << "should be itself: " + it.key();
        }
        for (const QString &key : english.keys())
            if (!used.contains(key))
                problems << "in en.json but no source translates it: " + key;
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void catalogsMatchTheEnglishOne() {
        // A catalog may lack a string (it shows in English meanwhile), but what
        // it has translates something in en.json, with the same placeholders,
        // and a counted string has every form its language uses.
        const QString folder = QFileInfo(QFINDTESTDATA("../src/i18n/en.json")).absolutePath();
        const QJsonObject english = readCatalog(folder + "/en.json");
        QStringList problems;
        for (const QFileInfo &file : QDir(folder).entryInfoList({"*.json"}, QDir::Files)) {
            const QString code = file.completeBaseName();
            const QJsonObject catalog = readCatalog(file.filePath());
            if (catalog.isEmpty())
                problems << code + ": not a JSON object, or empty";
            // Some languages reach a form only at a million ("many" in French).
            QSet<QString> categories{"other", Translator::pluralCategory(code, 1000000)};
            for (long long n = 0; n <= 1000; ++n)
                categories << Translator::pluralCategory(code, n);
            for (auto it = catalog.begin(); it != catalog.end(); ++it) {
                const QString where = code + ": " + it.key() + ": ";
                const QJsonValue source = english.value(it.key());
                if (source.isUndefined()) {
                    problems << where + "not in en.json";
                } else if (source.isString()) {
                    if (!it.value().isString() || it.value().toString().isEmpty())
                        problems << where + "needs a translation";
                    else if (placeholders(it.value().toString()) != placeholders(it.key()))
                        problems << where + "has other placeholders than the English";
                } else {
                    const QJsonObject forms = it.value().toObject();
                    const QStringList wanted = placeholders(source.toObject().value("other").toString());
                    for (const QString &category : categories)
                        if (forms.value(category).toString().isEmpty())
                            problems << where + "needs its " + category + " form";
                    // A form other than "other" may say its number in words.
                    for (auto form = forms.begin(); form != forms.end(); ++form) {
                        const QStringList has = placeholders(form.value().toString());
                        QStringList needed = wanted;
                        if (form.key() != "other")
                            needed.removeIf([&](const QString &p) { return p.endsWith('n') && !has.contains(p); });
                        if (has != needed)
                            problems << where + form.key() + " has other placeholders than the English";
                    }
                }
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void windowAnswersTheKeyboard() {
        Window w(true);
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        w.window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(w.window));
        Backend &backend = *w.backend;
        QTRY_COMPARE(backend.status(), QString("connected"));
        QVERIFY(backend.previewing());

        QVERIFY(backend.lightsOn());
        QTest::keyClick(w.window, Qt::Key_Space);
        QVERIFY(!backend.lightsOn());
        QTest::keyClick(w.window, Qt::Key_Space);
        QVERIFY(backend.lightsOn());

        const QString first = backend.effect();
        QTest::keyClick(w.window, Qt::Key_BracketRight);
        QVERIFY(backend.effect() != first);
        QTest::keyClick(w.window, Qt::Key_BracketLeft);
        QCOMPARE(backend.effect(), first);

        backend.setBrightness(50);
        QTest::keyClick(w.window, Qt::Key_Minus);
        QCOMPARE(backend.brightness(), 40);
        QTest::keyClick(w.window, Qt::Key_Plus);
        QCOMPARE(backend.brightness(), 50);

        // Tab picks a device and the inspector shows it; the arrows move it,
        // and Ctrl+Z takes a move back.
        QTest::keyClick(w.window, Qt::Key_Tab);
        const QString id = backend.selected();
        QVERIFY(!id.isEmpty());
        QTRY_COMPARE(w.find("pieceName")->property("text").toString(), backend.selection().value("label").toString());
        const double x0 = backend.piece(id)->x;
        QTest::keyClick(w.window, Qt::Key_Right);
        QCOMPARE(backend.piece(id)->x, x0 + 1);
        QTest::keyClick(w.window, Qt::Key_Right, Qt::ShiftModifier);
        QCOMPARE(backend.piece(id)->x, x0 + 11);
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(backend.piece(id)->x, x0 + 1);

        // The current shape's caption reads on the accent.
        auto *shape = w.find("shape:" + backend.selection().value("shape").toString());
        QVERIFY(shape);
        QCOMPARE(shape->property("contentItem").value<QQuickItem *>()->property("color").value<QColor>(),
                 w.theme.accentForeground());

        QTest::keyClick(w.window, Qt::Key_Escape);
        QVERIFY(backend.selected().isEmpty());
        QTRY_VERIFY(w.find("effectSettings")->isVisible());

        auto *help = w.window->findChild<QObject *>("help");
        QTest::keyClick(w.window, '?');
        QTRY_VERIFY(help->property("opened").toBool());
        // A Material popup animates out: `opened` drops at once, `visible` after.
        QTest::keyClick(w.window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());

        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void devicesAreDraggedAroundAndOntoTheCanvas() {
        Window w(true);
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        Backend &backend = *w.backend;
        QTRY_COMPARE(backend.status(), QString("connected"));
        backend.selectNext(1);
        const QString id = backend.selected();
        backend.clearSelection();
        auto *canvas = w.find("canvasArea");
        QVERIFY(canvas);
        const double unit = canvas->width() / Layout::CanvasWidth;

        // Dragging a piece moves it, as one step to undo.
        auto *frame = w.find("piece:" + id);
        QTRY_VERIFY(frame && frame->isVisible());
        const QPointF start(backend.piece(id)->x, backend.piece(id)->y);
        const QPoint grab = w.at(frame);
        w.drag(grab, grab + QPoint(40, 20));
        QCOMPARE(backend.selected(), id);
        QVERIFY(std::abs(backend.piece(id)->x - (start.x() + 40 / unit)) < 1);
        QVERIFY(std::abs(backend.piece(id)->y - (start.y() + 20 / unit)) < 1);
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(backend.piece(id)->x, start.x());

        // Off the canvas with Delete, and back by dragging its row from the
        // Devices list to where it goes.
        QTest::keyClick(w.window, Qt::Key_Delete);
        QVERIFY(!backend.piece(id)->placed);
        QTest::keyClick(w.window, Qt::Key_D);
        auto *check = w.find("place:" + id);
        QTRY_VERIFY(check && check->isVisible());
        // The list lays its rows out on the next frame; find the row after.
        QVERIFY(QQuickTest::qWaitForPolish(w.window));
        QVERIFY(!check->property("checked").toBool());
        QQuickItem *row = check->parentItem()->parentItem();
        w.drag(w.at(row, 0.2), w.at(canvas, 0.25, 0.75));
        QTRY_VERIFY(backend.piece(id)->placed);
        QVERIFY(std::abs(backend.piece(id)->x - Layout::CanvasWidth * 0.25) < 1.5);
        QVERIFY(std::abs(backend.piece(id)->y - Layout::CanvasHeight * 0.75) < 1.5);
        QVERIFY(check->property("checked").toBool());

        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void quitChoiceStaysShownWhenTheListRefreshes() {
        Window w(true);
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        Backend &backend = *w.backend;
        QTRY_COMPARE(backend.status(), QString("connected"));
        QTest::keyClick(w.window, Qt::Key_D);
        QStringList keys;
        for (const QVariant &device : backend.devices())
            keys << device.toMap().value("key").toString();
        QVERIFY(keys.size() >= 2);
        auto *box = w.find("quit:" + keys[0]);
        QTRY_VERIFY(box && box->isVisible());
        QVERIFY(QQuickTest::qWaitForPolish(w.window));

        // Picking from the box, as a click or a key does, then any change that
        // refreshes the device list must leave the pick showing.
        box->forceActiveFocus();
        QTest::keyClick(w.window, Qt::Key_Down);
        // Saving refreshes the list, which can rebuild the cards and the box
        // with them, so every look at the box finds it again.
        const auto shown = [&] {
            auto *now = w.find("quit:" + keys[0]);
            return now ? now->property("currentValue").toString() : QString("(no box)");
        };
        const QString picked = backend.devices()[0].toMap().value("quitMode").toString();
        QVERIFY(!picked.isEmpty());
        QTRY_COMPARE(shown(), picked);
        backend.setQuitMode(keys[1], "off");
        QTRY_COMPARE(shown(), picked);

        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void deviceListKeepsItsPlaceWhenAHeaderChanges() {
        Window w(true);
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        Backend &backend = *w.backend;
        QTRY_COMPARE(backend.status(), QString("connected"));
        QTest::keyClick(w.window, Qt::Key_D);
        auto *list = w.find("deviceList");
        QTRY_VERIFY(list && list->isVisible());
        QVERIFY(QQuickTest::qWaitForPolish(w.window));

        QString key, zone;
        for (const QVariant &device : backend.devices())
            for (const QVariant &z : device.toMap().value("zones").toList())
                if (key.isEmpty() && z.toMap().value("resizable").toBool() && z.toMap().value("free").toInt() > 30) {
                    key = device.toMap().value("key").toString();
                    zone = z.toMap().value("name").toString();
                }
        QVERIFY2(!key.isEmpty(), "the demo devices have a header with room");

        // Partway down the list, as when reaching a header near the bottom.
        const double room = list->property("contentHeight").toDouble() - list->height();
        QVERIFY2(room > 100, "the list is taller than its view");
        // A whole pixel: Windows' text metrics snap a half one.
        list->setProperty("contentY", std::round(room / 2));
        QVERIFY(QQuickTest::qWaitForPolish(w.window));
        const double before = list->property("contentY").toDouble();
        QVERIFY(before > 50);

        // Adding a strip and changing its length leave the list where it was.
        const QString id = backend.addComponent(key, zone, "strip");
        QVERIFY(!id.isEmpty());
        // The card shows the new strip: updated in place, not left stale.
        QTRY_VERIFY(w.find("place:" + id));
        QVERIFY(QQuickTest::qWaitForPolish(w.window));
        QTest::qWait(50);
        QVERIFY2(qAbs(list->property("contentY").toDouble() - before) < 1, qPrintable(QString("moved from %1 to %2").arg(before).arg(list->property("contentY").toDouble())));
        backend.setComponentLeds(id, 12);
        QVERIFY(QQuickTest::qWaitForPolish(w.window));
        QTest::qWait(50);
        QVERIFY2(qAbs(list->property("contentY").toDouble() - before) < 1, qPrintable(QString("moved from %1 to %2").arg(before).arg(list->property("contentY").toDouble())));

        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    // Opens the ⋮ menu, sees whether "Update automatically" is in it, closes it.
    static bool autoUpdateItemShows(Window &w) {
        auto *menu = w.window->findChild<QObject *>("overflowMenu");
        QTest::mouseClick(w.window, Qt::LeftButton, {}, w.at(w.find("menuButton")));
        if (!QTest::qWaitFor([&] { return menu->property("opened").toBool(); }))
            return false;
        auto *item = qobject_cast<QQuickItem *>(w.window->findChild<QObject *>("autoUpdateItem"));
        const bool shows = item && item->isVisible() && item->height() > 0;
        QMetaObject::invokeMethod(menu, "close");
        (void)QTest::qWaitFor([&] { return !menu->property("visible").toBool(); });
        return shows;
    }

    void anInstalledUpdateAsksForARestart() {
        QTemporaryDir dir;
        const QString path = dir.filePath("Lumen.AppImage");
        {
            QFile file(path);
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write("old");
        }
        FakeHttpServer http;
        const QByteArray image = "new";
        http.answer("/r/latest/download/SHA256SUMS",
                    {200, QCryptographicHash::hash(image, QCryptographicHash::Sha256).toHex() + "  Lumen-9.0.0-x86_64.AppImage\n", {}});
        http.answer("/r/download/v9.0.0/Lumen-9.0.0-x86_64.AppImage", {200, image, {}});
        Updater::Options options;
        options.releases = QUrl(http.url() + "/r");
        options.target = path;
        options.version = "0.4.0";
        options.firstDelayMs = 60 * 60 * 1000;
        auto updater = std::make_shared<Updater>(options);

        Window w(true, updater);
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        auto *button = w.find("updateButton");
        QVERIFY(button);
        QVERIFY(!button->isVisible());
        QVERIFY(autoUpdateItemShows(w));

        QSignalSpy finished(updater.get(), &Updater::finished);
        updater->check();
        QVERIFY(finished.wait(10000));
        QTRY_VERIFY(button->isVisible());
        QCOMPARE(button->property("text").toString(), QString("Restart to update"));
        QSignalSpy restart(w.backend.get(), &Backend::restartRequested);
        QTest::mouseClick(w.window, Qt::LeftButton, {}, w.at(button));
        QCOMPARE(restart.size(), 1);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void onlyTheAppImageOffersUpdates() {
        Window w(true);
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QVERIFY(!w.find("updateButton")->isVisible());
        QVERIFY(!autoUpdateItemShows(w));
    }

    void menuFitsItsItems() {
        Window w(true);
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        auto *button = w.find("menuButton");
        auto *menu = w.window->findChild<QObject *>("overflowMenu");
        QVERIFY(button && menu);
        // Every language Lumen has (German's and Dutch's words run long).
        QStringList languages;
        for (const QString &name : QDir(":/i18n").entryList({"*.json"}))
            languages << QFileInfo(name).completeBaseName();
        QVERIFY(languages.size() >= 14);
        for (const QString &language : languages) {
            QVERIFY(write(w.dir.path() + "/language", language.toUtf8() + "\n"));
            QTRY_COMPARE(w.translator.language(), language);
            QTest::mouseClick(w.window, Qt::LeftButton, {}, w.at(button));
            QTRY_VERIFY(menu->property("opened").toBool());
            QVERIFY(QQuickTest::qWaitForPolish(w.window));
            const int count = menu->property("count").toInt();
            QVERIFY(count >= 5);
            for (int i = 0; i < count; ++i) {
                QQuickItem *entry = nullptr;
                QMetaObject::invokeMethod(menu, "itemAt", Q_RETURN_ARG(QQuickItem *, entry), Q_ARG(int, i));
                QVERIFY(entry);
                // An item narrower than it asks to be has its text cut short.
                QVERIFY2(entry->width() >= entry->implicitWidth(),
                         qPrintable(language + ": " + entry->property("text").toString()));
            }
            QMetaObject::invokeMethod(menu, "close");
            QTRY_VERIFY(!menu->property("visible").toBool());
        }
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void profilesAreMadeAndPickedFromTheTopBar() {
        Window w(true);
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        Backend &backend = *w.backend;
        auto *button = w.find("profileButton");
        QVERIFY(button);
        QVERIFY(button->property("text").toString().startsWith("Default"));
        backend.selectEffect("fire");

        auto openMenu = [&] {
            QTest::mouseClick(w.window, Qt::LeftButton, {}, w.at(button));
            QTRY_VERIFY(w.window->findChild<QObject *>("profileMenu")->property("opened").toBool());
            QVERIFY(QQuickTest::qWaitForPolish(w.window));
        };
        openMenu();
        QTRY_VERIFY(w.find("newProfile"));
        QTest::mouseClick(w.window, Qt::LeftButton, {}, w.at(w.find("newProfile")));
        auto *dialog = w.window->findChild<QObject *>("profileDialog");
        QTRY_VERIFY(dialog->property("opened").toBool());
        auto *field = w.find("profileName");
        QTRY_VERIFY(field->hasActiveFocus());
        // Typing a name must not reach the single-key shortcuts.
        const bool lights = backend.lightsOn();
        for (const char c : QByteArray("Movie night"))
            QTest::keyClick(w.window, c);
        QCOMPARE(backend.lightsOn(), lights);
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(backend.profile(), QString("Movie night"));
        QTRY_VERIFY(!dialog->property("visible").toBool());
        backend.selectEffect("aurora");

        openMenu();
        QTRY_VERIFY(w.find("profile:Default"));
        QTest::mouseClick(w.window, Qt::LeftButton, {}, w.at(w.find("profile:Default")));
        QTRY_COMPARE(backend.profile(), QString("Default"));
        QCOMPARE(backend.effect(), QString("fire"));
        QTRY_VERIFY(button->property("text").toString().startsWith("Default"));

        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void screenFrameIsDraggedOnTheCanvas() {
        Window w(true);
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        Backend &backend = *w.backend;
        auto *frame = w.find("monitorFrame");
        QVERIFY(frame);
        QVERIFY(!frame->isVisible());
        backend.selectEffect("screen");
        QTRY_VERIFY(frame->isVisible());
        auto *message = w.find("screenMessage");
        QVERIFY(message && message->isVisible());
        QVERIFY(message->property("text").toString().contains("Waiting"));
        QVERIFY(!w.find("chooseScreen")->isVisible());

        auto *canvas = w.find("canvasArea");
        const double unit = canvas->width() / Layout::CanvasWidth;
        const double startX = backend.screenFrame().value("x").toDouble();
        const QPoint grab = w.at(frame, 0.3, 0.3);
        w.drag(grab, grab + QPoint(-30, 10));
        QVERIFY(std::abs(backend.screenFrame().value("x").toDouble() - (startX - 30 / unit)) < 1);
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(backend.screenFrame().value("x").toDouble(), startX);

        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void colorsArePickedFromThePopup() {
        Window w(true);
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        Backend &backend = *w.backend;
        QTRY_COMPARE(backend.status(), QString("connected"));
        backend.selectEffect("solid");
        auto *swatch = w.find("swatch:color");
        QTRY_VERIFY(swatch && swatch->isVisible());
        QTest::mouseClick(w.window, Qt::LeftButton, {}, w.at(swatch));
        auto *square = w.find("colorSquare");
        QTRY_VERIFY(square && square->isVisible());
        const QString before = backend.effectValues().value("color").toString();
        // The top right of the square is the hue at full strength.
        QTest::mouseClick(w.window, Qt::LeftButton, {}, w.at(square, 0.98, 0.02));
        const QColor picked(backend.effectValues().value("color").toString());
        QVERIFY(picked.name() != before);
        QVERIFY(picked.hsvSaturation() > 230 && picked.value() > 230);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void windowSaysWhenOpenRgbIsAway() {
        Window w(false);
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.backend->status(), QString("offline"));
        QTRY_VERIFY(w.find("statusCard")->isVisible());
        QVERIFY(w.find("retryButton")->isVisible());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }
};

QTEST_MAIN(LumenTests)
#include "lumen_tests.moc"
