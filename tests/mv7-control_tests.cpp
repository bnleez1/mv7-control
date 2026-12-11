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
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "protocol.h"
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


class FakeTransport final : public Transport {
public:
    Status state = Status::Connected;
    bool rejectWrite = false;
    bool respond = true;
    QList<QByteArray> commands;
    QMap<QByteArray, QByteArray> readings{
        {"inputGain", "inputGain=18dB"}, {"micMute", "micMute=off"},
        {"volume", "volume=-8dB"}, {"audioMute", "audioMute=off"},
        {"pkgVersion", "pkgVersion=1.2.19"}, {"getBlock 22", "block 22 002026F3004026E7"},
        {"getBlock 31", "block 31 00000001"}, {"getBlock 19", "block 19 00000002"},
        {"getBlock 1F", "block 1F 00000001"}, {"getBlock 21", "block 21 009E250E"},
        {"getBlock 34", "block 34 00000000"}, {"meterMode", "meterMode=on"},
        {"dimMode", "dimMode=off"}, {"lock", "lock=off"}, {"identify", "OK"}
    };

    Status connectDevice() override { return state; }

    bool send(const QByteArray &report) override {
        const auto command = report.mid(1).split('\0').front();
        commands.append(command);
        if (!respond)
            return true;
        const auto parts = command.split(' ');
        if (readings.contains(command)) {
            QTimer::singleShot(0, this, [this, reply = readings.value(command)] { event(reply); });
        } else if (!rejectWrite && parts.size() == 2) {
            const bool db = parts[0] == "inputGain" || parts[0] == "volume";
            readings[parts[0]] = parts[0] + '=' + parts[1] + (db ? "dB" : "");
        } else if (!rejectWrite && parts.size() == 3 && parts[0] == "setBlock") {
            readings["getBlock " + parts[1]] = "block " + parts[1] + ' ' + parts[2];
        }
        return true;
    }

    void event(const QByteArray &line) {
        QByteArray report = line + "\r\n";
        report.resize(64, '\0');
        emit reportReceived(report);
    }
};

} // namespace

class Mv7ControlTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    void protocolEncodesOnlyKnownSettings() {
        using namespace Mv7;
        const auto *gain = setting("gain");
        QVERIFY(gain);
        QCOMPARE(gain->write(36), QByteArray("inputGain 36"));
        QVERIFY(gain->write(37).isEmpty());
        QVERIFY(!setting("raw"));
        QVERIFY(setting("firmware")->write(0).isEmpty());

        const QByteArray report = outputReport(gain->write(36));
        QCOMPARE(report.size(), 65);
        QCOMPARE(report.at(0), '\0');
        QCOMPARE(report.mid(1, 12), QByteArray("inputGain 36"));
        QCOMPARE(report.mid(13), QByteArray(52, '\0'));
        QVERIFY(outputReport(QByteArray(64, 'z')).isEmpty());
        QVERIFY(!gain->decode("inputGain=+37dB").isValid());
        QCOMPARE(gain->decode("inputGain=+20dB"), QVariant(20));
        QCOMPARE(setting("mix")->decode("block 22 002026f3004026e7"), QVariant(13));
        QCOMPARE(setting("mix")->decode("block 22 0000000000000000"), QVariant(-1));
        QVERIFY(!setting("mix")->decode("block 19 00000001").isValid());
        QCOMPARE(setting("limiter")->write(1), QByteArray("setBlock 1F 00000001"));
    }

    void settingsReadBackAndFollowTouchEvents() {
        FakeTransport transport;
        Backend backend(transport);
        backend.refresh();
        QTRY_VERIFY(!backend.busy());
        QCOMPARE(backend.values().size(), Mv7::settings().size());
        QCOMPARE(backend.values().value("gain").toInt(), 18);
        QCOMPARE(backend.values().value("firmware").toString(), QString("1.2.19"));

        backend.setValue("gain", 22);
        QCOMPARE(backend.values().value("gain").toInt(), 18);
        QTRY_VERIFY(!backend.busy());
        QCOMPARE(transport.commands.last(), QByteArray("inputGain"));
        QCOMPARE(backend.values().value("gain").toInt(), 22);

        backend.setValue("limiter", 0);
        QTRY_VERIFY(!backend.busy());
        QCOMPARE(backend.values().value("limiter").toInt(), 0);
        QVERIFY(transport.commands.contains("setBlock 1F 00000000"));

        transport.event("micMute=on");
        QCOMPARE(backend.values().value("micMute").toInt(), 1);
        backend.identify();
        QTRY_VERIFY(!backend.busy());
        QCOMPARE(transport.commands.last(), QByteArray("identify"));
        QVERIFY(backend.error().isEmpty());
    }

    void refusedWriteKeepsTheConfirmedValue() {
        FakeTransport transport;
        Backend backend(transport);
        backend.refresh();
        QTRY_VERIFY(!backend.busy());
        transport.rejectWrite = true;
        backend.setValue("gain", 22);
        QTRY_VERIFY(!backend.busy());
        QVERIFY(!backend.error().isEmpty());
        QCOMPARE(backend.values().value("gain").toInt(), 18);
        transport.respond = false;
        backend.setValue("micMute", 1);
        QTRY_VERIFY(!backend.busy());
        QVERIFY(!backend.values().contains("micMute"));
    }

    void unplugClearsPendingWrites() {
        FakeTransport transport;
        Backend backend(transport);
        backend.refresh();
        QTRY_VERIFY(!backend.busy());
        backend.setValue("gain", 8);
        transport.state = Transport::Status::Missing;
        emit transport.disconnected();
        QVERIFY(!backend.connected());
        QVERIFY(backend.values().isEmpty());
        QVERIFY(!backend.busy());
        QTest::qWait(150);
        QCOMPARE(transport.commands.last(), QByteArray("inputGain 8"));

        transport.state = Transport::Status::Connected;
        emit transport.devicesChanged();
        QTRY_VERIFY(!backend.busy());
        QCOMPARE(backend.values().value("gain").toInt(), 8);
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

    void themeFollowsFontSize() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.filePath("theme/shell.toml"), "[font]\nbase-size = 14\n"));
        Theme theme(dir.path());
        QCOMPARE(theme.textSize(), 14);
        QVERIFY(write(dir.filePath("shell.toml"), "[font]\nbase-size = 18 # override\n"));
        QTRY_COMPARE(theme.textSize(), 18);
    }

    void themeAsksHyprlandAgainOnlyWhenItReloads() {
        // The fake Hyprland lives outside the theme directory, whose changes
        // the Theme also follows.
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        QLocalServer events;
        QVERIFY2(events.listen(hypr.filePath("events.sock")), qPrintable(events.errorString()));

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
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        Theme theme(dir.path(), nullptr, command, hypr.filePath("events.sock"));
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":8}"));
        QLocalServer events;
        QVERIFY2(events.listen(hypr.filePath("events.sock")), qPrintable(events.errorString()));
        QTRY_VERIFY_WITH_TIMEOUT(events.hasPendingConnections(), 5000);
        QTRY_COMPARE(theme.radius(), 8);
    }

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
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

    void windowLoadsAndAnswersTheKeyboard() {
        // A temp language and theme, so the test never depends on the desktop's.
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        FakeTransport transport;
        Backend backend(transport);
        backend.refresh();
        QTRY_VERIFY(!backend.busy());

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        auto *button = item(window->contentItem(), "muteButton");
        QVERIFY(button);
        QCOMPARE(button->property("text").toString(), QString("Mute microphone"));
        QTest::keyClick(window, Qt::Key_M);
        QTRY_COMPARE(button->property("text").toString(), QString("Unmute microphone"));
        QTRY_VERIFY(!backend.busy());

        const auto center = button->mapToScene(QPointF(button->width() / 2, button->height() / 2));
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, center.toPoint());
        QTRY_COMPARE(button->property("text").toString(), QString("Mute microphone"));
        QTRY_VERIFY(!backend.busy());

        auto *gain = item(window->contentItem(), "gain");
        QVERIFY(gain);
        gain->forceActiveFocus();
        for (int target : {19, 20}) {
            QTest::keyClick(window, Qt::Key_Right);
            QTRY_COMPARE(gain->property("value").toInt(), target);
            QTRY_VERIFY(!backend.busy());
            QCOMPARE(backend.values().value("gain").toInt(), target);
        }

        if (const QString shot = qEnvironmentVariable("MV7_CONNECTED_SCREENSHOT"); !shot.isEmpty()) {
            QTest::mouseMove(window, QPoint(window->width() - 5, window->height() - 5));
            QTest::qWait(250);
            QVERIFY(window->grabWindow().save(shot));
        }

        auto *help = window->findChild<QObject *>("help");
        QTest::keyClick(window, '?');
        QTRY_VERIFY(help->property("opened").toBool());
        // A Material popup animates out: `opened` drops at once, `visible` after.
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());

        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }
};

QTEST_MAIN(Mv7ControlTests)
#include "mv7-control_tests.moc"
