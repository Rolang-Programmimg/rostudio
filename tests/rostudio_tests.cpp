#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlExpression>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickTextDocument>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextLayout>
#include <QtTest>

#include "backend.h"
#include "cli.h"
#include "recovery.h"
#include "projectsearch.h"
#include "runconfigs.h"
#include "refactor.h"
#include "filepicker.h"
#include "gitclient.h"
#include "lspclient.h"
#include "debugclient.h"
#include "testrunner.h"
#include "runner.h"
#include "syntaxhighlighter.h"
#include "taskrunner.h"
#include "theme.h"
#include "translator.h"
#include "workspace.h"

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

class FakeFilePicker : public FilePicker {
public:
    int openCalls = 0;
    int saveCalls = 0;
    int folderCalls = 0;
    QUrl suggested;

    void openFile() override { ++openCalls; }
    void saveFile(const QUrl &url) override {
        ++saveCalls;
        suggested = url;
    }
    void openFolder() override { ++folderCalls; }

    void chooseOpen(const QUrl &url) { emit openSelected(url); }
    void chooseSave(const QUrl &url) { emit saveSelected(url); }
    void chooseFolder(const QUrl &url) { emit folderSelected(url); }
    void cancel() { emit canceled(); }
    void fail(const QString &message) { emit failed(message); }
};

int runGit(const QString &directory, const QStringList &arguments) {
    QProcess process;
    process.setWorkingDirectory(directory);
    process.start(QStringLiteral("git"), arguments);
    return process.waitForFinished(30000) ? process.exitCode() : -1;
}

QString fakeCliRolang(const QString &directory) {
    const QString path = directory + "/fake-cli-rolang";
    write(path,
          "#!/bin/sh\n"
          "case \"$1\" in\n"
          "  check) case \"$2\" in *bad*) printf '{\"file\":\"%s\",\"line\":2,\"column\":3,\"message\":\"bad thing\"}\\n' \"$2\"; exit 1;; *) printf '{\"file\":\"%s\",\"ok\":true}\\n' \"$2\"; exit 0;; esac;;\n"
          "  fmt) if [ \"$2\" = \"--check\" ]; then grep -q messy \"$3\" && { echo differs; exit 1; }; exit 0; else printf 'let x := 1;\\n' > \"$2\"; exit 0; fi;;\n"
          "  run) shift; echo \"cli out $*\"; echo 'cli err' >&2; exit 7;;\n"
          "  preview) out=${2%.ro}.html; [ \"$3\" = \"-o\" ] && out=$4; printf '<html>fake preview</html>\\n' > \"$out\"; exit 0;;\n"
          "  *) exit 2;;\n"
          "esac\n");
    QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return path;
}

QString fakeTestRolang(const QString &directory) {
    const QString path = directory + "/fake-test-rolang";
    write(path,
          "#!/bin/sh\n"
          "case \"$1\" in\n"
          "  run) case \"$2\" in *fail*) echo \"$2:3:5: error: failing test\"; exit 1;; *) echo 'test passed'; exit 0;; esac;;\n"
          "  *) exit 2;;\n"
          "esac\n");
    QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return path;
}

QString fakeDebugger(const QString &directory) {
    const QString path = directory + "/fake-debugger";
    write(path,
          "#!/bin/sh\n"
          "echo 'program output'\n"
          "printf 'BPS:%s\n' \"$ROSTUDIO_DEBUG_BREAKPOINTS\"\n"
          "printf '@@RODEBUG {\\\"event\\\":\\\"stopped\\\",\\\"reason\\\":\\\"breakpoint\\\",\\\"file\\\":\\\"%s\\\",\\\"line\\\":3,\\\"stack\\\":[{\\\"name\\\":\\\"main\\\",\\\"file\\\":\\\"%s\\\",\\\"line\\\":3}],\\\"variables\\\":[{\\\"name\\\":\\\"x\\\",\\\"type\\\":\\\"i64\\\",\\\"value\\\":\\\"1\\\"}]}\\n' \"$2\" \"$2\" >&2\n"
          "while IFS= read -r cmd; do\n"
          "  case \"$cmd\" in\n"
          "    next|stepIn|stepOut)\n"
          "      printf '@@RODEBUG {\\\"event\\\":\\\"stopped\\\",\\\"reason\\\":\\\"step\\\",\\\"file\\\":\\\"%s\\\",\\\"line\\\":4,\\\"stack\\\":[{\\\"name\\\":\\\"main\\\",\\\"file\\\":\\\"%s\\\",\\\"line\\\":4}],\\\"variables\\\":[{\\\"name\\\":\\\"x\\\",\\\"type\\\":\\\"i64\\\",\\\"value\\\":\\\"2\\\"}]}\\n' \"$2\" \"$2\" >&2;;\n"
          "    continue) echo 'finished'; exit 0;;\n"
          "    eval\\ *) printf '@@RODEBUG {\"event\":\"eval\",\"ok\":true,\"type\":\"i64\",\"value\":\"42\"}\\n' >&2;;\n"
          "    set\\ *) printf '@@RODEBUG {\"event\":\"setResult\",\"ok\":true,\"name\":\"x\",\"value\":\"99\"}\\n' >&2; printf '@@RODEBUG {\"event\":\"variables\",\"variables\":[{\"name\":\"x\",\"type\":\"i64\",\"value\":\"99\"}]}\\n' >&2;;\n"
          "    pause) printf '@@RODEBUG {\"event\":\"stopped\",\"reason\":\"pause\",\"file\":\"%s\",\"line\":5,\"stack\":[{\"name\":\"main\",\"file\":\"%s\",\"line\":5}],\"variables\":[{\"name\":\"x\",\"type\":\"i64\",\"value\":\"5\"}]}\\n' \"$2\" \"$2\" >&2;;\n"
          "    runTo\\ *) printf '@@RODEBUG {\"event\":\"stopped\",\"reason\":\"breakpoint\",\"file\":\"%s\",\"line\":9,\"stack\":[{\"name\":\"main\",\"file\":\"%s\",\"line\":9}],\"variables\":[{\"name\":\"x\",\"type\":\"i64\",\"value\":\"9\"}]}\\n' \"$2\" \"$2\" >&2;;\n"
          "    quit) exit 0;;\n"
          "  esac\n"
          "done\n");
    QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return path;
}

QString fakeRolang(const QString &directory) {
    const QString path = directory + "/fake-rolang";
    write(path,
          "#!/bin/sh\n"
          "case \"$1\" in\n"
          "  run) echo \"fake run output args:$* pwd:$(pwd) TESTVAR:${TESTVAR:-}\"; exit 0;;\n"
          "  check) printf '{\"file\":\"%s\",\"line\":1,\"column\":1,\"code\":4,\"message\":\"fake check\"}\\n' \"$2\"; exit 4;;\n"
          "  fmt) echo '// formatted'; cat \"$3\"; exit 0;;\n"
          "  compile) echo \"fake compile output $@\"; exit 0;;\n"
          "  build) echo 'fake build output'; exit 0;;\n"
          "  *) echo 'unknown command'; exit 2;;\n"
          "esac\n");
    QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return path;
}

// A fake `rolang preview <src> -o <out>`: the "page" is the source text
// itself, so tests can watch live edits flow through to previewHtml.
QString fakePreviewRolang(const QString &directory) {
    const QString path = directory + "/fake-preview-rolang";
    write(path,
          "#!/bin/sh\n"
          "case \"$1\" in\n"
          "  preview) cat \"$2\" > \"$4\"; exit 0;;\n"
          "  *) exit 2;;\n"
          "esac\n");
    QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return path;
}

QQuickItem *buttonWithText(QObject *root, const QString &text) {
    for (QObject *object : root->findChildren<QObject *>()) {
        auto *item = qobject_cast<QQuickItem *>(object);
        if (item && item->property("text").toString() == text
            && item->property("enabled").toBool())
            return item;
    }
    return nullptr;
}

QColor colorAt(const QTextBlock &block, int position) {
    QColor result;
    if (!block.layout())
        return result;
    for (const QTextLayout::FormatRange &range : block.layout()->formats()) {
        if (position >= range.start && position < range.start + range.length)
            result = range.format.foreground().color();
    }
    return result;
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

} // namespace

class RoStudioTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    void backendOpensFilesAndTracksTheDirtyState() {
        QTemporaryDir dir;
        const QString path = dir.filePath("hello.ro");
        const QByteArray source = "stack->main() {\n    prt_(\"hi\");\n}}\n";
        QVERIFY(write(path, source));

        Backend backend;
        QSignalSpy loaded(&backend, &Backend::loaded);
        QVERIFY(backend.openPath(path));
        QCOMPARE(backend.text(), QString::fromUtf8(source));
        QCOMPARE(backend.fileName(), QString("hello.ro"));
        QVERIFY(backend.hasFile());
        QVERIFY(!backend.modified());
        QCOMPARE(loaded.count(), 1);

        backend.setText(QString::fromUtf8(source) + "// edit\n");
        QVERIFY(backend.modified());
        // Undoing back to the saved text is clean, rather than counting edits.
        backend.setText(QString::fromUtf8(source));
        QVERIFY(!backend.modified());
    }

    void backendSavesAtomicallyAndKeepsPermissions() {
        QTemporaryDir dir;
        const QString path = dir.filePath("keep.ro");
        QVERIFY(write(path, "let x := 1;\n"));
        QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadGroup);

        Backend backend;
        QVERIFY(backend.openPath(path));
        backend.setText("let x := 2;\n");
        QSignalSpy saved(&backend, &Backend::saved);
        QVERIFY(backend.saveAs(QUrl::fromLocalFile(path)));
        QCOMPARE(saved.count(), 1);
        QVERIFY(!backend.modified());

        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), QByteArray("let x := 2;\n"));
        const auto permissions = QFileInfo(path).permissions();
        QVERIFY(permissions.testFlag(QFileDevice::ReadOwner));
        QVERIFY(permissions.testFlag(QFileDevice::WriteOwner));
        QVERIFY(permissions.testFlag(QFileDevice::ReadGroup));
        QVERIFY(!permissions.testFlag(QFileDevice::WriteGroup));
    }

    void backendReportsFilesItCannotOpen() {
        QTemporaryDir dir;
        Backend backend;
        QVERIFY(!backend.openPath(dir.filePath("missing.ro")));
        QVERIFY(backend.messageIsError());
        QVERIFY(backend.text().isEmpty());

        const QString binary = dir.filePath("binary.ro");
        QVERIFY(write(binary, QByteArray("abc\0def", 7)));
        QVERIFY(!backend.openPath(binary));
        QVERIFY(backend.messageIsError());
        QVERIFY(backend.text().isEmpty());
    }

    void backendUsesTheFilePickerForOpenAndSave() {
        QTemporaryDir dir;
        const QString source = dir.filePath("picked.ro");
        QVERIFY(write(source, "let x := 1;\n"));

        FakeFilePicker picker;
        Backend backend(&picker);
        QSignalSpy canceled(&backend, &Backend::dialogCanceled);

        backend.openDialog();
        QCOMPARE(picker.openCalls, 1);
        picker.chooseOpen(QUrl::fromLocalFile(source));
        QCOMPARE(backend.filePath(), source);

        backend.setText("let x := 2;\n");
        backend.saveDialog();
        QCOMPARE(picker.saveCalls, 1);
        QVERIFY(picker.suggested.toLocalFile().endsWith("picked.ro"));
        const QString target = dir.filePath("saved.ro");
        picker.chooseSave(QUrl::fromLocalFile(target));
        QVERIFY(QFileInfo::exists(target));
        QVERIFY(!backend.modified());

        picker.cancel();
        QCOMPARE(canceled.count(), 1);
    }

    void workspaceFindsAProjectAndRequestsFiles() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("src"));
        QVERIFY(write(dir.filePath("rolang.toml"),
                      "name = \"demo\"\nversion = \"1.0.0\"\nentry = \"src/main.ro\"\n"
                      "\n[tasks]\ngreet = \"echo hello-task\"\n"
                      "broken = \"echo oops-task; exit 3\"\n"
                      "\n[targets]\nalt = \"src/alt.ro\"\n"));
        QVERIFY(write(dir.filePath("src/main.ro"), "stack->main() {\n}}\n"));
        QVERIFY(write(dir.filePath("src/lib.ro"), "build-> helper() {\n}}\n"));
        QVERIFY(write(dir.filePath("src/alt.ro"), "stack->main() {\n}}\n"));

        FakeFilePicker picker;
        Workspace workspace(&picker);
        QSignalSpy requested(&workspace, &Workspace::fileRequested);

        QVERIFY(workspace.openFolder(dir.path()));
        QCOMPARE(workspace.name(), QString("demo"));
        QCOMPARE(workspace.version(), QString("1.0.0"));
        QCOMPARE(workspace.rootPath(), QFileInfo(dir.path()).canonicalFilePath());
        QCOMPARE(workspace.manifestPath(), dir.filePath("rolang.toml"));
        QCOMPARE(workspace.entryPath(), dir.filePath("src/main.ro"));
        QVERIFY(workspace.hasManifest());
        QVERIFY(workspace.rootIndex().isValid());
        QTRY_VERIFY(workspace.model()->rowCount(workspace.rootIndex()) >= 2);

        const QModelIndex source = workspace.model()->index(dir.filePath("src"));
        QVERIFY(source.isValid());
        QVERIFY(workspace.isDirectory(source));
        workspace.prefetch(source);
        QTRY_COMPARE(workspace.model()->rowCount(source), 3);

        QStringList quickOpen;
        for (const QVariant &entry : workspace.projectFiles())
            quickOpen << entry.toMap().value("relative").toString();
        QVERIFY(quickOpen.contains("src/main.ro"));
        QVERIFY(quickOpen.contains("src/lib.ro"));
        QVERIFY(quickOpen.contains("rolang.toml"));
        QVERIFY(workspace.testFiles().isEmpty());
        const QVariantList manifestTasks = workspace.manifestTasks();
        QCOMPARE(manifestTasks.size(), 2);
        QCOMPARE(manifestTasks.at(0).toMap().value("name").toString(), QString("greet"));
        QCOMPARE(manifestTasks.at(0).toMap().value("command").toString(), QString("echo hello-task"));
        QCOMPARE(manifestTasks.at(1).toMap().value("name").toString(), QString("broken"));
        const QVariantList manifestTargets = workspace.manifestTargets();
        QCOMPARE(manifestTargets.size(), 1);
        QCOMPARE(manifestTargets.at(0).toMap().value("name").toString(), QString("alt"));
        QCOMPARE(manifestTargets.at(0).toMap().value("relative").toString(), QString("src/alt.ro"));
        QCOMPARE(manifestTargets.at(0).toMap().value("path").toString(), dir.filePath("src/alt.ro"));
        const QModelIndex file = workspace.model()->index(dir.filePath("src/main.ro"));
        QVERIFY(file.isValid());
        workspace.activateIndex(file);
        QCOMPARE(requested.count(), 1);
        QCOMPARE(requested.first().first().toString(), dir.filePath("src/main.ro"));

        // A file outside a manifest still gives the tree a useful root.
        Workspace loose(&picker);
        QVERIFY(loose.openForFile(dir.filePath("src/lib.ro")));
        QCOMPARE(loose.rootPath(), QFileInfo(dir.path()).canonicalFilePath());

        workspace.openFolderDialog();
        QCOMPARE(picker.folderCalls, 1);
        picker.chooseFolder(QUrl::fromLocalFile(dir.path()));
        QCOMPARE(workspace.name(), QString("demo"));
    }

    void workspaceCreatesRenamesDeletesAndKeepsRecents() {
        QTemporaryDir dir;
        QTemporaryDir other;
        QVERIFY(QDir(dir.path()).mkpath("src/pkg"));
        QVERIFY(write(dir.filePath("src/main.ro"), "let main := 1;\n"));
        QVERIFY(write(dir.filePath("src/pkg/code.ro"), "let code := 1;\n"));

        QSettings settings(dir.filePath("settings.ini"), QSettings::IniFormat);
        Workspace workspace(nullptr, nullptr, &settings);
        QVERIFY(workspace.openFolder(dir.path()));
        QCOMPARE(workspace.recentProjects().size(), 1);
        QCOMPARE(workspace.recentProjects().first().toMap().value("name").toString(),
                 QFileInfo(dir.path()).fileName());

        QVERIFY(workspace.openFolder(other.path()));
        // Indexes outside the root are never handed to the tree.
        QVERIFY(workspace.indexForPath(workspace.rootPath()).isValid());
        QVERIFY(!workspace.indexForPath(dir.filePath("src/main.ro")).isValid());
        QCOMPARE(workspace.recentProjects().size(), 2);
        QCOMPARE(workspace.recentProjects().first().toMap().value("path").toString(),
                 QFileInfo(other.path()).canonicalFilePath());
        settings.sync();

        // A fresh Workspace over the same settings sees the same recents.
        Workspace reopened(nullptr, nullptr, &settings);
        QCOMPARE(reopened.recentProjects().size(), 2);
        QCOMPARE(reopened.recentProjects().at(1).toMap().value("path").toString(),
                 QFileInfo(dir.path()).canonicalFilePath());

        const QString created = dir.filePath("src/new.ro");
        QVERIFY(workspace.createFileAt(created));
        QVERIFY(QFileInfo::exists(created));
        QVERIFY(!workspace.createFileAt(created));
        QVERIFY(workspace.message().contains("already exists"));
        QVERIFY(!workspace.createFileAt(dir.filePath("missing/nope.ro")));
        QVERIFY(!workspace.createFileAt(dir.filePath("src/")));

        QVERIFY(workspace.createFolderAt(dir.filePath("src/extra")));
        QVERIFY(QFileInfo(dir.filePath("src/extra")).isDir());
        QVERIFY(!workspace.createFolderAt(dir.filePath("src/extra")));

        const QString renamed = dir.filePath("src/renamed.ro");
        QVERIFY(workspace.renamePathAt(created, renamed));
        QVERIFY(!QFileInfo::exists(created));
        QVERIFY(QFileInfo::exists(renamed));
        QVERIFY(!workspace.renamePathAt(renamed, dir.filePath("src/main.ro")));
        QVERIFY(!workspace.renamePathAt(dir.filePath("src/gone.ro"), renamed));

        QVERIFY(workspace.deletePathAt(dir.filePath("src/pkg")));
        QVERIFY(!QFileInfo::exists(dir.filePath("src/pkg")));
        QVERIFY(!workspace.deletePathAt(dir.filePath("src/pkg")));
        QVERIFY(!workspace.deletePathAt(workspace.rootPath()));
        QVERIFY(QFileInfo::exists(dir.filePath("src/main.ro")));
    }

    void backendRenamesOpenPathsAndMovesTabs() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("sub"));
        const QString a = dir.filePath("a.ro");
        const QString b = dir.filePath("b.ro");
        const QString c = dir.filePath("sub/c.ro");
        QVERIFY(write(a, "let a := 1;\n"));
        QVERIFY(write(b, "let b := 2;\n"));
        QVERIFY(write(c, "let c := 3;\n"));

        Backend backend;
        QVERIFY(backend.openPath(a));
        QVERIFY(backend.openPath(b));
        QVERIFY(backend.openPath(c));
        QCOMPARE(backend.openPaths(), QStringList({a, b, c}));

        // Renaming an open file keeps its edits and dirty state.
        backend.activate(0);
        backend.setText("let a := 10;\n");
        const QString a2 = dir.filePath("a2.ro");
        QVERIFY(QFile::rename(a, a2));
        QVERIFY(backend.renameDocumentPath(a, a2));
        QCOMPARE(backend.filePath(), a2);
        QCOMPARE(backend.text(), QString("let a := 10;\n"));
        QVERIFY(backend.modified());
        QVERIFY(!backend.renameDocumentPath(a2, b));
        QVERIFY(!backend.renameDocumentPath(dir.filePath("missing.ro"), a2));

        // Renaming a folder rewrites every open path under it.
        QVERIFY(QDir(dir.path()).rename("sub", "moved"));
        const QString c2 = dir.filePath("moved/c.ro");
        QVERIFY(backend.renameDocumentPrefix(dir.filePath("sub"), dir.filePath("moved")));
        QCOMPARE(backend.openPaths(), QStringList({a2, b, c2}));
        QVERIFY(!backend.renameDocumentPrefix(dir.filePath("moved"), dir.filePath("moved")));

        // Moving a tab carries the current selection with it.
        backend.activate(0);
        QVERIFY(backend.moveTab(0, 2));
        QCOMPARE(backend.openPaths(), QStringList({b, c2, a2}));
        QCOMPARE(backend.currentIndex(), 2);
        QVERIFY(backend.moveTab(2, 0));
        QCOMPARE(backend.openPaths(), QStringList({a2, b, c2}));
        QCOMPARE(backend.currentIndex(), 0);
        QVERIFY(!backend.moveTab(0, 0));
        QVERIFY(!backend.moveTab(-1, 1));
        QVERIFY(!backend.moveTab(1, 3));
    }

    void backendKeepsOneStatePerTab() {
        QTemporaryDir dir;
        const QString a = dir.filePath("a.ro");
        const QString b = dir.filePath("b.ro");
        QVERIFY(write(a, "let a := 1;\n"));
        QVERIFY(write(b, "let b := 2;\n"));

        Backend backend;
        QVERIFY(backend.openPath(a));
        QVERIFY(backend.openPath(b));
        QCOMPARE(backend.tabCount(), 2);
        QCOMPARE(backend.currentIndex(), 1);
        QCOMPARE(backend.displayName(), QString("b.ro"));

        const auto roles = backend.tabs()->roleNames();
        const int fileNameRole = roles.key("fileName");
        const int modifiedRole = roles.key("modified");
        QCOMPARE(backend.tabs()->index(0, 0).data(fileNameRole).toString(), QString("a.ro"));
        QCOMPARE(backend.tabs()->index(1, 0).data(fileNameRole).toString(), QString("b.ro"));
        QVERIFY(!backend.tabs()->index(0, 0).data(modifiedRole).toBool());

        // Each tab keeps its own text, cursor, and dirty state.
        backend.activate(0);
        QCOMPARE(backend.text(), QString("let a := 1;\n"));
        backend.setCursorPosition(5);
        backend.setText("let a := 3;\n");
        QVERIFY(backend.modified());
        QVERIFY(backend.tabs()->index(0, 0).data(modifiedRole).toBool());
        QCOMPARE(backend.firstModifiedIndex(), 0);
        QCOMPARE(backend.openPaths(), QStringList({a, b}));
        QCOMPARE(backend.indexOfPath(b), 1);

        backend.activate(1);
        QCOMPARE(backend.cursorPosition(), 0);
        QVERIFY(!backend.modified());
        backend.activate(0);
        QCOMPARE(backend.cursorPosition(), 5);
        backend.setScrollPosition(12, 48);
        backend.activate(1);
        QCOMPARE(backend.scrollY(), 0.0);
        backend.activate(0);
        QCOMPARE(backend.scrollY(), 48.0);

        backend.discardAllChanges();
        QVERIFY(!backend.modified());
        QCOMPARE(backend.text(), QString("let a := 1;\n"));
        backend.setText("let a := 4;\n");
        QVERIFY(backend.modified());

        backend.closeAt(0);
        QCOMPARE(backend.tabCount(), 1);
        QCOMPARE(backend.displayName(), QString("b.ro"));
        QVERIFY(!backend.modified());

        backend.closeAt(0);
        QCOMPARE(backend.tabCount(), 0);
        QCOMPARE(backend.currentIndex(), -1);
        QVERIFY(backend.text().isEmpty());

        backend.newDocument();
        QCOMPARE(backend.tabCount(), 1);
        QCOMPARE(backend.currentIndex(), 0);
        QCOMPARE(backend.displayName(), QString("Untitled 2"));
    }

    void syntaxHighlightsRoLangSurface() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QTextDocument document;
        document.setPlainText(
            "rolang::import::<quickprt>\n"
            "build-> add(a: i64) -> i64 {\n"
            "    let mut n := 42;\n"
            "    // a comment\n"
            "    prt_(\"hello {name}\", n);\n"
            "    return n;\n"
            "}}\n");
        RoHighlighter highlighter(&document, &theme);
        highlighter.rehighlight();

        const auto colors = theme.colors();
        const auto magenta = colors.value("magenta").value<QColor>();
        const auto cyan = colors.value("cyan").value<QColor>();
        const auto blue = colors.value("blue").value<QColor>();
        const auto green = colors.value("green").value<QColor>();
        const auto orange = colors.value("orange").value<QColor>();
        const auto muted = colors.value("muted").value<QColor>();
        const auto yellow = colors.value("yellow").value<QColor>();

        const QTextBlock import = document.findBlockByNumber(0);
        QCOMPARE(colorAt(import, 0), magenta);
        QCOMPARE(colorAt(import, import.text().indexOf("quickprt")), green);

        const QTextBlock function = document.findBlockByNumber(1);
        QCOMPARE(colorAt(function, function.text().indexOf("build")), magenta);
        QCOMPARE(colorAt(function, function.text().indexOf("add")), blue);
        QCOMPARE(colorAt(function, function.text().indexOf("i64")), cyan);

        const QTextBlock number = document.findBlockByNumber(2);
        QCOMPARE(colorAt(number, number.text().indexOf("42")), orange);

        const QTextBlock comment = document.findBlockByNumber(3);
        QCOMPARE(colorAt(comment, comment.text().indexOf("//")), muted);

        const QTextBlock string = document.findBlockByNumber(4);
        QCOMPARE(colorAt(string, string.text().indexOf('"')), green);
        QCOMPARE(colorAt(string, string.text().indexOf("{name}")), yellow);
        QCOMPARE(colorAt(string, string.text().indexOf("prt_")), cyan);
    }

    void syntaxCarriesBlockCommentsAcrossLines() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QTextDocument document;
        document.setPlainText(
            "let a := 1; /* open\n"
            "still a comment\n"
            "*/ let b := 2;\n");
        RoHighlighter highlighter(&document, &theme);
        highlighter.rehighlight();

        const auto colors = theme.colors();
        const auto muted = colors.value("muted").value<QColor>();
        const auto magenta = colors.value("magenta").value<QColor>();

        QCOMPARE(colorAt(document.findBlockByNumber(0), 0), magenta);
        QCOMPARE(colorAt(document.findBlockByNumber(1), 0), muted);
        const QTextBlock third = document.findBlockByNumber(2);
        QCOMPARE(colorAt(third, 0), muted);
        QCOMPARE(colorAt(third, third.text().indexOf("let")), magenta);
    }

    void syntaxHighlightsAKeyword() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QTextDocument document;
        document.setPlainText("let x := 1;\n");
        RoHighlighter highlighter(&document, &theme);
        highlighter.rehighlight();
        QCOMPARE(colorAt(document.findBlockByNumber(0), 0),
                 theme.colors().value("magenta").value<QColor>());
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

    void themeAsksHyprlandAgainOnlyWhenItReloads() {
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

    void testRunnerDiscoversAndRunsTests() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("tests"));
        QVERIFY(write(dir.filePath("rolang.toml"), "name = \"tests-demo\"\nentry = \"tests/pass.ro\"\n"));
        QVERIFY(write(dir.filePath("tests/pass.ro"), "stack->main() {\n}}\n"));
        QVERIFY(write(dir.filePath("tests/fail.ro"), "stack->main() {\n}}\n"));

        Backend backend;
        Workspace workspace;
        QVERIFY(workspace.openFolder(dir.path()));
        QVERIFY(backend.openPath(dir.filePath("tests/pass.ro")));
        TestRunner tests(&backend, &workspace);
        Refactor refactor(&backend, &workspace);
        GitClient git(&backend, &workspace);

        const QByteArray oldCommand = qgetenv("ROSTUDIO_ROLANG");
        qputenv("ROSTUDIO_ROLANG", fakeTestRolang(dir.path()).toUtf8());

        tests.refresh();
        QCOMPARE(tests.total(), 2);
        QCOMPARE(tests.model()->rowCount(), 2);
        QCOMPARE(workspace.testFiles().size(), 2);

        tests.runAll();
        QTRY_VERIFY(!tests.running());
        QCOMPARE(tests.passed(), 1);
        QCOMPARE(tests.failed(), 1);
        QVERIFY(tests.output().contains("test passed"));
        QVERIFY(tests.output().contains("failing test"));

        int passRow = -1;
        for (int row = 0; row < tests.model()->rowCount(); ++row)
            if (tests.model()->index(row, 0).data(Qt::DisplayRole).toString() == QString("pass.ro"))
                passRow = row;
        QVERIFY(passRow >= 0);
        tests.openTest(passRow);
        QCOMPARE(backend.fileName(), QString("pass.ro"));

        int failRow = -1;
        for (int row = 0; row < tests.model()->rowCount(); ++row)
            if (tests.model()->index(row, 0).data(Qt::DisplayRole).toString() == QString("fail.ro"))
                failRow = row;
        QVERIFY(failRow >= 0);
        QSignalSpy jumps(&tests, &TestRunner::jumpRequested);
        tests.openTest(failRow);
        QCOMPARE(backend.fileName(), QString("fail.ro"));
        QCOMPARE(jumps.count(), 1);
        const QList<QVariant> jump = jumps.takeFirst();
        QCOMPARE(jump.at(1).toInt(), 3);
        QCOMPARE(jump.at(2).toInt(), 5);

        if (oldCommand.isNull())
            qunsetenv("ROSTUDIO_ROLANG");
        else
            qputenv("ROSTUDIO_ROLANG", oldCommand);
    }

    void refactorRenamesProjectSymbols() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("src"));
        QVERIFY(QDir(dir.path()).mkpath("tests"));
        QVERIFY(write(dir.filePath("rolang.toml"),
                      "name = \"refactor\"\nentry = \"src/main.ro\"\n"));
        const QString mainFile = dir.filePath("src/main.ro");
        const QString moduleFile = dir.filePath("src/module.ro");
        const QString utilFile = dir.filePath("tests/util.ro");
        QVERIFY(write(mainFile,
                      "let total := 1;\n"
                      "let sum := total + total; // total\n"
                      "let text := \"total\";\n"));
        QVERIFY(write(moduleFile, "let total := 3;\n"));
        QVERIFY(write(utilFile, "let total := 2;\nlet other := total;\n"));

        Backend backend;
        Workspace workspace;
        QVERIFY(workspace.openFolder(dir.path()));
        QVERIFY(backend.openPath(mainFile));
        QVERIFY(backend.openPath(moduleFile));
        QVERIFY(backend.openPath(utilFile));
        backend.activate(0);
        Refactor refactor(&backend, &workspace);
        GitClient git(&backend, &workspace);

        const int position = backend.text().indexOf("total");
        QVERIFY(position > 0);
        QCOMPARE(refactor.renameSymbol(mainFile, position, "1bad"), 0);
        QVERIFY(refactor.message().contains("valid"));
        QCOMPARE(refactor.renameSymbol(mainFile, position, "let"), 0);
        QCOMPARE(refactor.renameSymbol(mainFile, position, "total"), 0);

        QCOMPARE(refactor.renameSymbol(mainFile, position, "amount"), 6);
        QCOMPARE(backend.text(), QString("let amount := 1;\n"
                                         "let sum := amount + amount; // total\n"
                                         "let text := \"total\";\n"));
        QCOMPARE(backend.textAtPath(moduleFile), QString("let amount := 3;\n"));
        QCOMPARE(backend.textAtPath(utilFile), QString("let amount := 2;\nlet other := amount;\n"));
        QFile moduleOnDisk(moduleFile);
        QVERIFY(moduleOnDisk.open(QIODevice::ReadOnly));
        QCOMPARE(QString::fromUtf8(moduleOnDisk.readAll()), QString("let total := 3;\n"));
        QFile util(utilFile);
        QVERIFY(util.open(QIODevice::ReadOnly));
        QCOMPARE(QString::fromUtf8(util.readAll()),
                 QString("let total := 2;\nlet other := total;\n"));
        QVERIFY(refactor.message().contains("6"));
        QCOMPARE(backend.modifiedCount(), 3);
    }

    void gitClientTracksStagesAndCommits() {
        QTemporaryDir dir;
        QCOMPARE(runGit(dir.path(), {"init", "-q", "-b", "main"}), 0);
        QCOMPARE(runGit(dir.path(), {"config", "user.email", "test@example.com"}), 0);
        QCOMPARE(runGit(dir.path(), {"config", "user.name", "Test"}), 0);

        Backend backend;
        Workspace workspace;
        QVERIFY(workspace.openFolder(dir.path()));
        GitClient git(&backend, &workspace);

        QTRY_VERIFY(git.available());
        QTRY_COMPARE(git.branch(), QString("main"));
        QTRY_COMPARE(git.changedCount(), 0);
        QTRY_COMPARE(git.statusText(), QString("Working tree clean"));

        QVERIFY(write(dir.filePath("main.ro"), "let x := 1;\n"));
        git.refresh();
        QTRY_COMPARE(git.changedCount(), 1);
        QCOMPARE(git.model()->rowCount(), 1);
        QCOMPARE(git.model()->index(0, 0).data(GitFileModel::NameRole).toString(),
                 QString("main.ro"));
        QCOMPARE(git.model()->index(0, 0).data(GitFileModel::UntrackedRole).toBool(), true);
        QTRY_VERIFY(git.diff().contains("+let x := 1;"));
        QCOMPARE(git.selectedUnstaged(), true);
        QCOMPARE(git.selectedStaged(), false);

        git.stageAll();
        QTRY_COMPARE(git.stagedCount(), 1);
        QTRY_COMPARE(git.hasUnstaged(), false);
        QTRY_COMPARE(git.selectedStaged(), true);

        git.commit("Initial commit");
        QTRY_COMPARE(git.changedCount(), 0);
        QVERIFY(git.message().contains("Committed"));

        QVERIFY(write(dir.filePath("main.ro"), "let x := 2;\n"));
        git.refresh();
        QTRY_COMPARE(git.changedCount(), 1);
        QTRY_VERIFY(git.diff().contains("+let x := 2;"));
        QCOMPARE(git.selectedUnstaged(), true);

        git.stageSelected();
        QTRY_COMPARE(git.stagedCount(), 1);
        QTRY_COMPARE(git.selectedStaged(), true);
        git.unstageSelected();
        QTRY_COMPARE(git.stagedCount(), 0);
        QTRY_COMPARE(git.selectedUnstaged(), true);
    }

    void gitClientHandlesAnUnbornRepository() {
        QTemporaryDir dir;
        QCOMPARE(runGit(dir.path(), {"init", "-q", "-b", "main"}), 0);
        const QString file = dir.filePath("new.ro");
        QVERIFY(write(file, "let y := 1;\n"));

        Backend backend;
        Workspace workspace;
        QVERIFY(workspace.openFolder(dir.path()));
        QVERIFY(backend.openPath(file));
        GitClient git(&backend, &workspace);

        QTRY_VERIFY(git.available());
        QTRY_COMPARE(git.branch(), QString("main"));
        QTRY_COMPARE(git.changedCount(), 1);
        QTRY_VERIFY(git.diff().contains("+let y := 1;"));

        git.stageAll();
        QTRY_COMPARE(git.stagedCount(), 1);
        git.unstageAll();
        QTRY_COMPARE(git.stagedCount(), 0);
        QTRY_COMPARE(git.changedCount(), 1);
        QCOMPARE(git.model()->index(0, 0).data(GitFileModel::UntrackedRole).toBool(), true);
    }

    void cliCommandsUseRolangAndJson() {
        QTemporaryDir dir;
        const QString good = dir.filePath("good.ro");
        const QString bad = dir.filePath("bad.ro");
        const QString messy = dir.filePath("messy.ro");
        QVERIFY(write(good, "let good := 1;\n"));
        QVERIFY(write(bad, "let bad := nope;\n"));
        QVERIFY(write(messy, "let   messy:=1;\n"));

        const QByteArray oldCommand = qgetenv("ROSTUDIO_ROLANG");
        qputenv("ROSTUDIO_ROLANG", fakeCliRolang(dir.path()).toUtf8());

        QCOMPARE(Cli::run({"rostudio", "check", good, "--json"}), 0);
        QCOMPARE(Cli::run({"rostudio", "check", bad, "--json"}), 1);
        QCOMPARE(Cli::run({"rostudio", "check", dir.filePath("missing.ro")}), 2);
        QCOMPARE(Cli::run({"rostudio", "format", messy, "--check"}), 1);
        QCOMPARE(Cli::run({"rostudio", "format", messy}), 0);
        QFile formatted(messy);
        QVERIFY(formatted.open(QIODevice::ReadOnly));
        QCOMPARE(QString::fromUtf8(formatted.readAll()), QString("let x := 1;\n"));
        QCOMPARE(Cli::run({"rostudio", "run", good, "--json"}), 7);
        // Program arguments after -- reach the program untouched,
        // including ones that start with a dash.
        QCOMPARE(Cli::run({"rostudio", "run", good, "--json", "--", "go", "--fast"}), 7);
        QCOMPARE(Cli::run({"rostudio", "check", good, "--", "go"}), 2);
        QCOMPARE(Cli::run({"rostudio", "preview", good, "--json"}), 0);
        QVERIFY(QFileInfo(dir.filePath("good.html")).exists());
        QCOMPARE(Cli::run({"rostudio", "preview", good, "-o", dir.filePath("custom.html")}), 0);
        QVERIFY(QFileInfo(dir.filePath("custom.html")).exists());
        QCOMPARE(Cli::run({"rostudio", "preview", good, "--bogus"}), 2);

        if (oldCommand.isNull())
            qunsetenv("ROSTUDIO_ROLANG");
        else
            qputenv("ROSTUDIO_ROLANG", oldCommand);
    }

    void backendReloadsExternallyChangedFiles() {
        QTemporaryDir dir;
        const QString file = dir.filePath("external.ro");
        QVERIFY(write(file, "let x := 1;\n"));
        Backend backend;
        QVERIFY(backend.openPath(file));
        QSignalSpy loaded(&backend, &Backend::loaded);

        QVERIFY(write(file, "let longer := 2;\n"));
        backend.checkExternalChanges();
        QCOMPARE(backend.text(), QString("let longer := 2;\n"));
        QCOMPARE(loaded.count(), 1);
        QVERIFY(backend.message().contains("Reloaded"));
        QVERIFY(!backend.modified());

        backend.setText("let local := 3;\n");
        QVERIFY(backend.modified());
        QVERIFY(write(file, "let disk := 444444;\n"));
        backend.checkExternalChanges();
        QCOMPARE(backend.text(), QString("let local := 3;\n"));
        QVERIFY(backend.message().contains("changed on disk"));

        QVERIFY(backend.save());
        QFile saved(file);
        QVERIFY(saved.open(QIODevice::ReadOnly));
        QCOMPARE(QString::fromUtf8(saved.readAll()), QString("let local := 3;\n"));
        backend.checkExternalChanges();
        QCOMPARE(backend.text(), QString("let local := 3;\n"));
    }

    void backendRefusesOversizedFiles() {
        QTemporaryDir dir;
        const QString file = dir.filePath("big.ro");
        QVERIFY(write(file, "0123456789abcdefg\n"));

        const QByteArray oldLimit = qgetenv("ROSTUDIO_MAX_FILE_BYTES");
        qputenv("ROSTUDIO_MAX_FILE_BYTES", "16");
        Backend backend;
        QVERIFY(!backend.openPath(file));
        QVERIFY(backend.message().contains("too large"));
        if (oldLimit.isNull())
            qunsetenv("ROSTUDIO_MAX_FILE_BYTES");
        else
            qputenv("ROSTUDIO_MAX_FILE_BYTES", oldLimit);
    }

    void backendOpensAHundredThousandLines() {
        QTemporaryDir dir;
        QString text;
        text.reserve(2'000'000);
        for (int i = 0; i < 100000; ++i)
            text += QStringLiteral("let value%1 := %1;\n").arg(i);
        const QString file = dir.filePath("large.ro");
        QVERIFY(write(file, text.toUtf8()));

        QElapsedTimer timer;
        timer.start();
        Backend backend;
        QVERIFY(backend.openPath(file));
        QCOMPARE(backend.text().count('\n'), 100000);
        QVERIFY2(timer.elapsed() < 5000, qPrintable(QString::number(timer.elapsed())));
    }

    void recoveryRestoresUnsavedWorkAndForgetsSavedFiles() {
        QTemporaryDir dir;
        const QString file = dir.filePath("main.ro");
        const QString recoveryDir = dir.filePath("recovery");
        QVERIFY(write(file, "let saved := 1;\n"));

        {
            Backend backend;
            QVERIFY(backend.openPath(file));
            backend.setText(QString("let recovered := 2;\n"));
            backend.setCursorPosition(4);
            Recovery recovery(&backend, recoveryDir);
            recovery.capture();
            QCOMPARE(recovery.count(), 0);
        }
        QVERIFY(QFileInfo::exists(recoveryDir + "/manifest.json"));

        Backend backend;
        QVERIFY(backend.openPath(file));
        QCOMPARE(backend.text(), QString("let saved := 1;\n"));
        Recovery recovery(&backend, recoveryDir);
        QCOMPARE(recovery.count(), 1);
        QCOMPARE(recovery.names(), QStringList{QString("main.ro")});
        QCOMPARE(recovery.restoreAll(), 1);
        QCOMPARE(backend.text(), QString("let recovered := 2;\n"));
        QCOMPARE(backend.cursorPosition(), 4);
        QVERIFY(backend.modified());
        QCOMPARE(recovery.count(), 0);

        QVERIFY(backend.save());
        recovery.capture();
        Backend saved;
        QVERIFY(saved.openPath(file));
        Recovery afterSave(&saved, recoveryDir);
        QCOMPARE(afterSave.count(), 0);

        const QString gone = dir.filePath("gone.ro");
        QVERIFY(write(gone, "let disk := 1;\n"));
        Backend source;
        QVERIFY(source.openPath(gone));
        source.setText(QString("let gone := 3;\n"));
        Recovery goneRecovery(&source, recoveryDir);
        goneRecovery.capture();
        QVERIFY(QFile::remove(gone));

        Backend restored;
        Recovery again(&restored, recoveryDir);
        QCOMPARE(again.count(), 1);
        QCOMPARE(again.restoreAll(), 1);
        QCOMPARE(restored.text(), QString("let gone := 3;\n"));
        QVERIFY(!restored.hasFile());
        QVERIFY(restored.message().contains(QString("no longer on disk")));
    }

    void recoveryDiscardsAndRestoresUntitledDrafts() {
        QTemporaryDir dir;
        const QString recoveryDir = dir.filePath("recovery");
        {
            Backend backend;
            backend.setText(QString("let draft := 1;\n"));
            Recovery recovery(&backend, recoveryDir);
            recovery.capture();
        }

        Backend discarded;
        Recovery recovery(&discarded, recoveryDir);
        QCOMPARE(recovery.count(), 1);
        recovery.discardAll();
        QCOMPARE(recovery.count(), 0);
        QVERIFY(!QFileInfo::exists(recoveryDir + "/manifest.json"));

        Backend backend;
        backend.setText(QString("let draft := 9;\n"));
        Recovery again(&backend, recoveryDir);
        again.capture();
        Backend next;
        Recovery loaded(&next, recoveryDir);
        QCOMPARE(loaded.names().first(), QString("Untitled 1"));
        QCOMPARE(loaded.restoreAll(), 1);
        QCOMPARE(next.text(), QString("let draft := 9;\n"));
        QVERIFY(next.modified());
        QVERIFY(!next.hasFile());
    }

    void taskRunnerRunsManifestAndDefaultTasks() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("src"));
        QVERIFY(QDir(dir.path()).mkpath("tests"));
        QVERIFY(write(dir.filePath("rolang.toml"),
                      "name = \"tasks-demo\"\nentry = \"src/main.ro\"\n"
                      "\n[tasks]\ngreet = \"echo hello-task\"\n"
                      "broken = \"echo oops-task; exit 3\"\n"
                      "\n[targets]\nalt = \"src/alt.ro\"\n"));
        QVERIFY(write(dir.filePath("src/main.ro"), "stack->main() {\n}}\n"));
        QVERIFY(write(dir.filePath("src/alt.ro"), "stack->main() {\n}}\n"));
        QVERIFY(write(dir.filePath("tests/one.ro"), "stack->main() {\n}}\n"));

        Backend backend;
        Workspace workspace;
        QVERIFY(workspace.openFolder(dir.path()));
        QVERIFY(backend.openPath(dir.filePath("src/main.ro")));
        TaskRunner tasks(&backend, &workspace);
        tasks.refresh();

        QCOMPARE(tasks.count(), 6);
        QCOMPARE(tasks.model()->rowCount(), 6);
        QCOMPARE(tasks.targetsModel()->rowCount(), 1);
        QCOMPARE(tasks.targetsModel()->index(0, 0).data(TargetListModel::NameRole).toString(),
                 QString("alt"));
        QCOMPARE(tasks.targetsModel()->index(0, 0).data(TargetListModel::RelativeRole).toString(),
                 QString("src/alt.ro"));

        QStringList names;
        QString testCommand;
        for (const QVariant &entry : tasks.taskList()) {
            names.append(entry.toMap().value("name").toString());
            if (entry.toMap().value("name") == QString("test"))
                testCommand = entry.toMap().value("command").toString();
        }
        QVERIFY(names.contains("greet"));
        QVERIFY(names.contains("broken"));
        QVERIFY(names.contains("run"));
        QVERIFY(names.contains("check"));
        QVERIFY(names.contains("build"));
        QVERIFY(names.contains("test"));
        QVERIFY(testCommand.contains("tests/one.ro"));

        tasks.runTaskByName("greet");
        QTRY_VERIFY(!tasks.running());
        QVERIFY(tasks.output().contains("hello-task"));
        QVERIFY(tasks.output().contains("greet succeeded"));
        QVERIFY(tasks.statusText().contains("succeeded"));

        tasks.runTaskByName("broken");
        QTRY_VERIFY(!tasks.running());
        QVERIFY(tasks.output().contains("oops-task"));
        QVERIFY(tasks.statusText().contains("failed"));

        tasks.runTaskByName("nope");
        QVERIFY(tasks.statusText().contains("No task named"));
    }

    void refactorInlinesDeletesOrganizesAndInspects() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("src"));
        QVERIFY(write(dir.filePath("rolang.toml"),
                      "name = \"refactor2\"\nentry = \"src/main.ro\"\n"));
        const QString mainFile = dir.filePath("src/main.ro");
        QVERIFY(write(mainFile,
                      "rolang::import::<io>\n"
                      "rolang::import::<quickprt>\n"
                      "rolang::import::<io>\n"
                      "let unused := 1;\n"
                      "let dup := 2;\n"
                      "let total := 40 + 2;\n"
                      "stack->main() {\n"
                      "    let answer := total + dup;\n"
                      "}}\n"
                      "build-> helper() -> i64 {\n"
                      "    return 7;\n"
                      "}}\n"));

        Backend backend;
        Workspace workspace;
        QVERIFY(workspace.openFolder(dir.path()));
        QVERIFY(backend.openPath(mainFile));
        Refactor refactor(&backend, &workspace);

        QCOMPARE(refactor.declarationKind(mainFile, backend.text().indexOf(QString("total"))),
                 QString("local"));
        QCOMPARE(refactor.declarationKind(mainFile, backend.text().indexOf(QString("dup"))),
                 QString("local"));
        QCOMPARE(refactor.declarationKind(mainFile, backend.text().indexOf(QString("helper"))),
                 QString("top"));

        // Organize imports: sorted, deduplicated.
        QVERIFY(refactor.organizeImports(mainFile));
        QVERIFY(backend.text().startsWith(QString("rolang::import::<io>\nrolang::import::<quickprt>\n")));
        QVERIFY(refactor.message().contains(QString("2 directives")));
        QVERIFY(!refactor.organizeImports(mainFile));
        QVERIFY(refactor.message().contains(QString("already organized")));

        // Inspections: both imports (prt_ is never called), unused, and
        // answer are reported; total and dup are used.
        QSignalSpy ready(&refactor, &Refactor::inspectionsReady);
        QCOMPARE(refactor.runInspections(mainFile), 4);
        QCOMPARE(ready.count(), 1);
        const QVector<LspDiagnostic> found =
            ready.takeFirst().at(0).value<QVector<LspDiagnostic>>();
        QCOMPARE(found.size(), 4);
        QVERIFY(found.at(0).message.contains(QString("Unused import")));
        QCOMPARE(found.at(0).severity, 2);
        QVERIFY(found.at(2).message.contains(QString("Unused variable")));
        QVERIFY(found.at(3).message.contains(QString("answer")));

        // Inline total (cursor on a use): declaration gone, uses parenthesized.
        int useAt = backend.text().indexOf(QString("total + dup"));
        QVERIFY(useAt > 0);
        QCOMPARE(refactor.inlineVariable(mainFile, useAt), 1);
        QVERIFY(!backend.text().contains(QString("let total")));
        QVERIFY(backend.text().contains(QString("(40 + 2) + dup")));

        // Safe delete refuses a referenced name, deletes an unreferenced let,
        // and removes a whole unreferenced function.
        int dupAt = backend.text().indexOf(QString("dup;"));
        QVERIFY(dupAt > 0);
        QVERIFY(!refactor.safeDelete(mainFile, dupAt));
        QVERIFY(refactor.message().contains(QString("occurrences")));

        int unusedAt = backend.text().indexOf(QString("unused"));
        QVERIFY(unusedAt > 0);
        QVERIFY(refactor.safeDelete(mainFile, unusedAt));
        QVERIFY(!backend.text().contains(QString("let unused")));

        int helperAt = backend.text().indexOf(QString("helper"));
        QVERIFY(helperAt > 0);
        QVERIFY(refactor.safeDelete(mainFile, helperAt));
        QVERIFY(!backend.text().contains(QString("helper")));
        QVERIFY(backend.text().contains(QString("stack->main")));

        // Inline refuses when the cursor is not on a variable.
        QVERIFY(refactor.inlineVariable(mainFile, 0) < 0);

        // Quick fixes: remove an import, declare an undefined name, and
        // delete an unused declaration.
        QVERIFY(refactor.applyQuickFix(QStringLiteral("removeImport"), mainFile, 0, 0));
        QVERIFY(!backend.text().startsWith(QString("rolang::import::<io>")));
        QVERIFY(backend.text().startsWith(QString("rolang::import::<quickprt>")));

        backend.setText(backend.text() + QString("\nlet probe := ghost + 1;\n"));
        const int ghostLine = backend.text().count(QLatin1Char('\n')) - 1;
        const int ghostCol = backend.text().indexOf(QString("ghost"))
                             - (backend.text().lastIndexOf(QLatin1Char('\n'), backend.text().indexOf(QString("ghost"))) + 1);
        QVERIFY(refactor.applyQuickFix(QStringLiteral("declareVariable"), mainFile, ghostLine, ghostCol));
        QVERIFY(backend.text().contains(QString("let ghost := 0;")));

        const int answerAt = backend.text().indexOf(QString("answer"));
        QVERIFY(answerAt > 0);
        const int answerLine = backend.text().left(answerAt).count(QLatin1Char('\n'));
        const int answerCol = answerAt - (backend.text().lastIndexOf(QLatin1Char('\n'), answerAt) + 1);
        QVERIFY(refactor.applyQuickFix(QStringLiteral("deleteUnused"), mainFile, answerLine, answerCol));
        QVERIFY(!backend.text().contains(QString("let answer")));
    }

    void syntaxThemePalettesApply() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.syntaxTheme(), QString("omarchy"));
        QVERIFY(theme.minimapVisible());
        QVERIFY(theme.indentGuides());
        QVERIFY(!theme.formatOnSave());
        QSignalSpy formatChanged(&theme, &Theme::formatOnSaveChanged);
        theme.setFormatOnSave(true);
        QVERIFY(theme.formatOnSave());
        QCOMPARE(formatChanged.count(), 1);
        theme.setFormatOnSave(false);
        QSignalSpy minimapChanged(&theme, &Theme::minimapVisibleChanged);
        theme.setMinimapVisible(false);
        QVERIFY(!theme.minimapVisible());
        QCOMPARE(minimapChanged.count(), 1);
        theme.setMinimapVisible(true);
        QVERIFY(theme.breadcrumbsVisible());
        QSignalSpy breadcrumbsChanged(&theme, &Theme::breadcrumbsVisibleChanged);
        theme.setBreadcrumbsVisible(false);
        QVERIFY(!theme.breadcrumbsVisible());
        QCOMPARE(breadcrumbsChanged.count(), 1);
        theme.setBreadcrumbsVisible(true);
        QVERIFY(theme.syntaxThemes().contains(QString("monokai")));
        QVERIFY(theme.syntaxThemes().contains(QString("github-light")));
        theme.setSyntaxTheme(QStringLiteral("bogus"));
        QCOMPARE(theme.syntaxTheme(), QString("omarchy"));

        QTextDocument document;
        document.setPlainText(QStringLiteral("let x := 1;\n"));
        RoHighlighter highlighter(&document, &theme);
        highlighter.rehighlight();

        // The wifi/blues builtins highlight as builtins under Omarchy.
        QTextDocument wireless;
        wireless.setPlainText(QStringLiteral("name_and_start_wifi(\"Home Net\");\n"));
        RoHighlighter wirelessHighlighter(&wireless, &theme);
        wirelessHighlighter.rehighlight();
        const QColor builtinColor = theme.colors().value(QStringLiteral("cyan")).value<QColor>();
        QCOMPARE(colorAt(wireless.firstBlock(), 0), builtinColor.name());

        // The full wifi/blues surface, including the chained
        // create_password method on the bool result, highlights too.
        QTextDocument radio;
        const QString radioText = QStringLiteral(
            "start_wifi_hotspot(\"Net\", \"password123\");\n"
            "wifi_hotspot_active();\n"
            "stop_wifi_hotspot();\n"
            "name_and_start_blues(\"My Blues\").create_password(\"1234\");\n"
            "set_bluetooth_discoverable(true);\n"
            "bluetooth_name();\n"
            "regex_match(\"abc123\", \"[0-9]+\");\n"
            "compressed(\"hello hello hello\");\n"
            "http_get(\"https://example.com/\");\n"
            "make_uuid();\n"
            "make_map();\n"
            "map_get_or(m, \"k\", 0);\n"
            "sprint(\"x={}\", 1);\n"
            "sqrt(2.0);\n"
            "min(1, 2);\n"
            "catch_error(main);\n"
            "end_catch(main);\n"
            "color_red;\n"
            "color_bg_bright_magenta;\n"
            "style_bold;\n");
        radio.setPlainText(radioText);
        RoHighlighter radioHighlighter(&radio, &theme);
        radioHighlighter.rehighlight();
        for (int line = 0; line < 20; ++line)
            QCOMPARE(colorAt(radio.findBlockByNumber(line), 0), builtinColor.name());
        const int passwordAt = radioText.indexOf(QStringLiteral("create_password"));
        const int passwordLine = radioText.left(passwordAt).count(QLatin1Char('\n'));
        const int passwordCol = passwordAt - (radioText.lastIndexOf(QLatin1Char('\n'), passwordAt) + 1);
        QCOMPARE(colorAt(radio.findBlockByNumber(passwordLine), passwordCol), builtinColor.name());

        QTextDocument modDoc;
        modDoc.setPlainText(QStringLiteral("rolang::mod::<esp32>\ncreate_file \"x\";\n"));
        RoHighlighter modHighlighter(&modDoc, &theme);
        modHighlighter.rehighlight();
        const QColor importColor = theme.colors().value(QStringLiteral("magenta")).value<QColor>();
        QCOMPARE(colorAt(modDoc.firstBlock(), 0), importColor.name());
        QCOMPARE(colorAt(modDoc.findBlockByNumber(1), 0), builtinColor.name());

        QSignalSpy changed(&theme, &Theme::syntaxThemeChanged);
        theme.setSyntaxTheme(QStringLiteral("monokai"));
        QCOMPARE(theme.syntaxTheme(), QString("monokai"));
        QCOMPARE(changed.count(), 1);
        QCOMPARE(colorAt(document.firstBlock(), 0), QColor(QStringLiteral("#f92672")).name());
    }

    void projectSearchFindsAndReplacesAcrossFiles() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("src"));
        QVERIFY(write(dir.filePath("rolang.toml"),
                      "name = \"search-demo\"\nentry = \"src/main.ro\"\n"));
        const QString mainFile = dir.filePath("src/main.ro");
        const QString otherFile = dir.filePath("src/other.ro");
        QVERIFY(write(mainFile,
                      "let total := 40;\nlet Total := 1;\nlet totals := total + 1;\n"));
        QVERIFY(write(otherFile, "prt_(\"{}\", total);\n// total in a comment\n"));

        Backend backend;
        Workspace workspace;
        QVERIFY(workspace.openFolder(dir.path()));
        QVERIFY(backend.openPath(mainFile));
        ProjectSearch search(&backend, &workspace);

        // Case-sensitive whole word: Total and totals do not match.
        QCOMPARE(search.search(QStringLiteral("total"), true, true, false), 4);
        QCOMPARE(search.results().first().toMap().value("fileName").toString(), QString("main.ro"));
        QCOMPARE(search.results().first().toMap().value("column").toInt(), 4);
        QVERIFY(search.statusText().contains(QString("4 matches")));

        // Case-insensitive substring: Total, totals, and total all match.
        QCOMPARE(search.search(QStringLiteral("total"), false, false, false), 6);

        // Regex with a capture group.
        QCOMPARE(search.search(QStringLiteral("let (\\w+) :="), true, false, true), 3);

        // Invalid regex is reported, not fatal.
        QCOMPARE(search.search(QStringLiteral("("), true, false, true), -1);
        QVERIFY(search.statusText().contains(QString("Invalid regular expression")));

        // Plain replace: the open buffer updates in place, the closed file
        // is rewritten on disk.
        QCOMPARE(search.replaceAll(QStringLiteral("total"), QStringLiteral("sum"), true, true, false), 4);
        QVERIFY(backend.text().contains(QString("let sum := 40;")));
        QVERIFY(backend.text().contains(QString("let totals := sum + 1;")));
        QVERIFY(backend.modified());
        QFile other(otherFile);
        QVERIFY(other.open(QIODevice::ReadOnly));
        QCOMPARE(QString::fromUtf8(other.readAll()),
                 QString("prt_(\"{}\", sum);\n// sum in a comment\n"));
        QVERIFY(search.statusText().contains(QString("replacements")));

        // Regex replace with a backreference on the open buffer.
        QCOMPARE(search.replaceAll(QStringLiteral("let (\\w+) :="), QStringLiteral("let \\1 ="),
                                   true, false, true),
                 3);
        QVERIFY(backend.text().contains(QString("let sum = 40;")));
    }

    void refactorOrganizesModsAndImports() {
        QTemporaryDir dir;
        const QString file = dir.filePath("mods.ro");
        QVERIFY(write(file,
                      "rolang::mod::<flipper>\n"
                      "rolang::import::<quickprt>\n"
                      "rolang::mod::<arduino>\n"
                      "rolang::import::<io>\n"
                      "rolang::import::<io>\n"
                      "rolang::mod::<flipper>\n"
                      "let x := 1;\n"));

        Backend backend;
        Workspace workspace;
        QVERIFY(backend.openPath(file));
        Refactor refactor(&backend, &workspace);

        QVERIFY(refactor.organizeImports(file));
        QCOMPARE(backend.text(), QString("rolang::import::<io>\n"
                                         "rolang::import::<quickprt>\n"
                                         "rolang::mod::<arduino>\n"
                                         "rolang::mod::<flipper>\n"
                                         "let x := 1;\n"));
        QVERIFY(refactor.message().contains(QString("4 directives")));
    }

    void runConfigsPersistAcrossInstances() {
        QTemporaryDir dir;
        QSettings settings(dir.filePath("settings.ini"), QSettings::IniFormat);
        {
            RunConfigs configs(&settings);
            QCOMPARE(configs.saveConfig(-1, QStringLiteral("Mine"), QStringLiteral("src/main.ro"),
                                        QStringLiteral("--flag"), QStringLiteral(""),
                                        QStringLiteral("A=1\n"), QStringLiteral("i64")),
                     0);
            QCOMPARE(configs.activeIndex(), 0);
            QCOMPARE(configs.saveConfig(0, QStringLiteral("Mine v2"), QString(), QString(), QString(),
                                        QString(), QString()),
                     0);
            QCOMPARE(configs.configAt(0).value("name").toString(), QString("Mine v2"));
        }
        {
            RunConfigs loaded(&settings);
            QCOMPARE(loaded.configs().size(), 1);
            QCOMPARE(loaded.configAt(0).value("name").toString(), QString("Mine v2"));
            QCOMPARE(loaded.activeIndex(), 0);
            loaded.removeConfig(0);
            QCOMPARE(loaded.configs().size(), 0);
            QCOMPARE(loaded.activeIndex(), -1);
            QCOMPARE(loaded.saveConfig(-1, QString(), QString(), QString(), QString(), QString(),
                                       QString()),
                     -1);
        }
    }

    void lspStreamsDiagnosticsAndHover() {
        QTemporaryDir dir;
        const QString file = dir.filePath("lsp.ro");
        QVERIFY(write(file, "let bad := 1;\n"));

        Backend backend;
        Workspace workspace;
        LspClient lsp(&backend, &workspace);
        lsp.setServerCommand(QCoreApplication::applicationDirPath() + "/fake_lsp");
        QVERIFY(backend.openPath(file));
        QSignalSpy diagnostics(&lsp, &LspClient::diagnosticsChanged);
        lsp.start();

        QTRY_COMPARE(lsp.status(), QString("ready"));
        QTRY_COMPARE(lsp.diagnosticCount(), 1);
        QVERIFY(diagnostics.count() > 0);
        QCOMPARE(lsp.diagnosticsForPath(file).size(), 1);
        QCOMPARE(lsp.problems()->rowCount(), 1);
        QCOMPARE(lsp.problems()->index(0, 0).data(Qt::DisplayRole).toString(),
                 QString("fake: this document has a problem"));

        lsp.requestHover(file, 4);
        QTRY_VERIFY(!lsp.hoverText().isEmpty());
        QVERIFY(lsp.hoverText().contains("build-> greet"));
        QVERIFY(!lsp.hoverText().contains("```"));

        lsp.revealProblem(0);
        QCOMPARE(backend.cursorPosition(), 0);

        QSignalSpy definitionFound(&lsp, &LspClient::definitionFound);
        lsp.goToDefinition(file, 4);
        QTRY_COMPARE(definitionFound.count(), 1);
        QCOMPARE(definitionFound.first().at(0).toString(), QFileInfo(file).canonicalFilePath());
        QCOMPARE(definitionFound.first().at(1).toInt(), 0);
        QCOMPARE(definitionFound.first().at(2).toInt(), 0);

        lsp.findReferences(file, 4);
        QTRY_COMPARE(lsp.references().size(), 2);
        QCOMPARE(lsp.references().at(1).toMap().value("line").toInt(), 1);
        QCOMPARE(lsp.references().at(1).toMap().value("column").toInt(), 2);

        lsp.requestDocumentSymbols(file);
        QTRY_COMPARE(lsp.documentSymbols().size(), 1);
        QCOMPARE(lsp.documentSymbols().first().toMap().value("name").toString(), QString("greet"));
        QCOMPARE(lsp.documentSymbols().first().toMap().value("kind").toInt(), 12);
        QCOMPARE(lsp.documentSymbols().first().toMap().value("column").toInt(), 8);

        lsp.requestCompletion(file, 4);
        QTRY_COMPARE(lsp.completionItems().size(), 2);
        QCOMPARE(lsp.completionItems().first().toMap().value("label").toString(), QString("prt_"));
        QCOMPARE(lsp.completionItems().first().toMap().value("insertText").toString(), QString("prt_"));

        lsp.requestSignatureHelp(file, 4);
        QTRY_VERIFY(lsp.signatureLabel().contains(QString("greet")));
        QVERIFY(lsp.signatureText().contains(QString("<b>")));

        lsp.requestWorkspaceSymbols(QString());
        QTRY_COMPARE(lsp.workspaceSymbols().size(), 1);
        QCOMPARE(lsp.workspaceSymbols().first().toMap().value("name").toString(), QString("greet"));
        QCOMPARE(lsp.workspaceSymbols().first().toMap().value("column").toInt(), 8);

        QSignalSpy renameApplied(&lsp, &LspClient::renameApplied);
        QVERIFY(lsp.requestRename(file, 4, QStringLiteral("good")));
        QTRY_COMPARE(renameApplied.count(), 1);
        QCOMPARE(renameApplied.first().at(0).toInt(), 1);
        QCOMPARE(backend.text(), QString("good bad := 1;\n"));

        // A multi-file WorkspaceEdit updates open buffers and closed
        // files on disk alike.
        const QString sibling = dir.filePath("lsp2.ro");
        QVERIFY(write(sibling, "let bad := 2;\n"));
        QVERIFY(lsp.requestRename(file, 4, QStringLiteral("multi_good")));
        QTRY_COMPARE(renameApplied.count(), 2);
        QCOMPARE(renameApplied.last().at(0).toInt(), 2);
        QVERIFY(backend.text().startsWith(QStringLiteral("multi_good")));
        QFile siblingFile(sibling);
        QVERIFY(siblingFile.open(QIODevice::ReadOnly));
        QCOMPARE(siblingFile.readAll(), QByteArray("multi_good bad := 2;\n"));

        lsp.requestCodeActions(file, 4);
        QTRY_COMPARE(lsp.codeActions().size(), 1);
        QCOMPARE(lsp.codeActions().first().toMap().value("title").toString(),
                 QString("Delete unused variable"));
        QVERIFY(lsp.applyCodeAction(0));
        QCOMPARE(backend.text(), QString(""));
        QVERIFY(!lsp.applyCodeAction(5));

        // Inspection diagnostics merge with server diagnostics without
        // replacing them, and clear independently.
        LspDiagnostic inspection;
        inspection.path = QFileInfo(file).canonicalFilePath();
        inspection.message = QStringLiteral("Unused variable 'bad'.");
        inspection.source = QStringLiteral("RoStudio inspections");
        inspection.severity = 2;
        inspection.startLine = 5;
        inspection.endLine = 5;
        LspDiagnostic undefined;
        undefined.path = inspection.path;
        undefined.message = QStringLiteral("undefined variable 'ghost'");
        undefined.severity = 1;
        undefined.startLine = 9;
        undefined.endLine = 9;
        lsp.setInspectionDiagnostics({inspection, undefined});
        QTRY_COMPARE(lsp.diagnosticCount(), 3);
        QCOMPARE(lsp.diagnosticsForPath(file).size(), 3);
        const QVariantList unwantedFixes = lsp.quickFixesFor(0);
        QVERIFY(unwantedFixes.isEmpty() || unwantedFixes.first().toMap().value("id") != "deleteUnused");
        const QVariantList deleteFixes = lsp.quickFixesFor(1);
        QCOMPARE(deleteFixes.size(), 1);
        QCOMPARE(deleteFixes.first().toMap().value("id").toString(), QString("deleteUnused"));
        const QVariantList declareFixes = lsp.quickFixesFor(2);
        QCOMPARE(declareFixes.size(), 1);
        QCOMPARE(declareFixes.first().toMap().value("id").toString(), QString("declareVariable"));
        QVERIFY(declareFixes.first().toMap().value("title").toString().contains(QString("ghost")));
        lsp.setInspectionDiagnostics({});
        QTRY_COMPARE(lsp.diagnosticCount(), 1);

        lsp.stop();
        QTRY_COMPARE(lsp.status(), QString("off"));
        QCOMPARE(lsp.diagnosticCount(), 0);
    }

    void syntaxHighlighterUnderlinesDiagnostics() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QTextDocument document;
        document.setPlainText("let bad := 1;\n");
        RoHighlighter highlighter(&document, &theme);

        LspDiagnostic diagnostic;
        diagnostic.startLine = 0;
        diagnostic.startCharacter = 4;
        diagnostic.endLine = 0;
        diagnostic.endCharacter = 7;
        diagnostic.message = "bad name";
        highlighter.setDiagnostics({diagnostic});
        highlighter.rehighlight();

        bool underlined = false;
        if (auto *layout = document.findBlockByNumber(0).layout()) {
            for (const QTextLayout::FormatRange &range : layout->formats())
                if (range.start <= 4 && range.start + range.length > 4
                    && range.format.underlineStyle() == QTextCharFormat::WaveUnderline)
                    underlined = true;
        }
        QVERIFY(underlined);
    }

    void debuggerPausesStepsAndStops() {
        QTemporaryDir dir;
        const QString file = dir.filePath("debug.ro");
        QVERIFY(write(file, "let x := 1;\n"));
        Backend backend;
        Workspace workspace;
        DebugClient debug(&backend, &workspace);
        QVERIFY(backend.openPath(file));

        const QByteArray oldCommand = qgetenv("ROSTUDIO_ROLANG");
        qputenv("ROSTUDIO_ROLANG", fakeDebugger(dir.path()).toUtf8());

        debug.toggleBreakpoint(file, 3);
        QCOMPARE(debug.breakpointCount(), 1);
        QCOMPARE(debug.breakpointLines(file), QVariantList{3});
        debug.setBreakpointCondition(file, 3, QStringLiteral("x > 1"));
        QCOMPARE(debug.breakpointCondition(file, 3), QString("x > 1"));
        QVERIFY(debug.hasBreakpoint(file, 3));

        debug.start();
        QTRY_VERIFY(debug.active());
        QTRY_VERIFY(debug.paused());
        QCOMPARE(debug.currentLine(), 3);
        QCOMPARE(debug.stack()->rowCount(), 1);
        QCOMPARE(debug.variables()->rowCount(), 1);
        QVERIFY(debug.output().contains("program output"));
        QVERIFY(debug.output().contains("Debugging"));
        QVERIFY(debug.output().contains(QString("\tx > 1")));

        debug.addWatch(QStringLiteral("x + 1"));
        QCOMPARE(debug.watches().size(), 1);
        QTRY_COMPARE(debug.watches().first().toMap().value("value").toString(), QString("42"));
        QCOMPARE(debug.watches().first().toMap().value("type").toString(), QString("i64"));
        debug.addWatch(QStringLiteral("x + 1"));
        QCOMPARE(debug.watches().size(), 1);

        debug.evaluate(QStringLiteral("x * 2"));
        QTRY_COMPARE(debug.evalValue(), QString("42"));
        QCOMPARE(debug.evalError(), QString());

        debug.runToCursor(file, 9);
        QTRY_VERIFY(debug.paused());
        QTRY_COMPARE(debug.currentLine(), 9);

        debug.setVariable(QStringLiteral("x"), QStringLiteral("41 + 1"));
        QTRY_COMPARE(debug.variables()->index(0, 0).data(DebugVariablesModel::ValueRole).toString(),
                     QString("99"));

        debug.setBreakOnError(true);
        QVERIFY(debug.breakOnError());
        debug.sendConsoleCommand(QStringLiteral("vars"));
        QVERIFY(debug.output().contains(QString("> vars")));
        debug.pauseExecution(); // already paused: no-op, must not crash

        debug.stepOver();
        QTRY_VERIFY(debug.paused());
        QTRY_COMPARE(debug.currentLine(), 4);
        QCOMPARE(debug.variables()->index(0, 0).data(Qt::DisplayRole).toString(), QString("x"));

        debug.continueExecution();
        QTRY_COMPARE(debug.status(), QString("exited"));
        QVERIFY(debug.active());
        QVERIFY(debug.output().contains("Debug session ended"));
        debug.stop();
        QTRY_VERIFY(!debug.active());

        if (oldCommand.isNull())
            qunsetenv("ROSTUDIO_ROLANG");
        else
            qputenv("ROSTUDIO_ROLANG", oldCommand);
    }

    void runnerRunsChecksFormatsAndBuilds() {
        QTemporaryDir dir;
        const QString file = dir.filePath("tool.ro");
        QVERIFY(write(file, "let tool := 1;\n"));
        Backend backend;
        Workspace workspace;
        QVERIFY(backend.openPath(file));
        Runner runner(&backend, &workspace);
        LspClient lsp(&backend, &workspace);
        QObject::connect(&runner, &Runner::checkDiagnosticsReady, &lsp,
                         [&lsp](const QVector<LspDiagnostic> &diagnostics) {
                             lsp.setCheckerDiagnostics(diagnostics);
                         });

        const QByteArray oldCommand = qgetenv("ROSTUDIO_ROLANG");
        qputenv("ROSTUDIO_ROLANG", fakeRolang(dir.path()).toUtf8());

        runner.run();
        QTRY_VERIFY(!runner.running());
        QCOMPARE(runner.status(), QString("success"));
        QVERIFY(runner.output().contains("fake run output"));

        QVector<LspDiagnostic> checked;
        QObject::connect(&runner, &Runner::checkDiagnosticsReady, this,
                         [&checked](const QVector<LspDiagnostic> &diagnostics) {
                             checked = diagnostics;
                         });
        runner.check();
        QTRY_VERIFY(!runner.running());
        QTRY_COMPARE(checked.size(), 1);
        QCOMPARE(checked.first().message, QString("fake check"));
        QCOMPARE(checked.first().startLine, 0);
        QCOMPARE(checked.first().path, QFileInfo(file).canonicalFilePath());
        QTRY_COMPARE(lsp.diagnosticCount(), 1);
        QCOMPARE(lsp.diagnosticsForPath(file).size(), 1);

        runner.formatDocument();
        QTRY_VERIFY(!runner.running());
        QCOMPARE(runner.status(), QString("success"));
        QCOMPARE(backend.text(), QString("// formatted\nlet tool := 1;\n"));
        QVERIFY(runner.output().contains("Formatted tool.ro."));

        runner.build();
        QTRY_VERIFY(!runner.running());
        QCOMPARE(runner.status(), QString("success"));
        QVERIFY(runner.output().contains("fake build output"));

        runner.compile();
        QTRY_VERIFY(!runner.running());
        QCOMPARE(runner.status(), QString("success"));
        QVERIFY(runner.output().contains("fake compile output"));
        QVERIFY(runner.output().contains("compile"));
        QVERIFY(runner.output().contains("-o"));
        QVERIFY(runner.output().contains("tool"));

        runner.runTarget(file);
        QTRY_VERIFY(!runner.running());
        QCOMPARE(runner.status(), QString("success"));
        QVERIFY(runner.output().contains("fake run output"));
        QVERIFY(runner.output().contains("tool.ro"));

        runner.buildTarget(file);
        QTRY_VERIFY(!runner.running());
        QCOMPARE(runner.status(), QString("success"));
        QVERIFY(runner.output().contains("fake build output"));

        runner.runTarget(dir.filePath("missing.ro"));
        QCOMPARE(runner.status(), QString("failed"));
        QVERIFY(runner.output().contains("does not exist"));

        // Interactive input: a toolchain that reads a line from stdin.
        const QString inputFake = dir.filePath("fake-input-rolang");
        QVERIFY(write(inputFake,
                      "#!/bin/sh\n"
                      "case \"$1\" in\n"
                      "  run) echo ready; IFS= read -r line; echo \"got:$line\"; exit 0;;\n"
                      "  *) exit 2;;\n"
                      "esac\n"));
        QFile::setPermissions(inputFake, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        qputenv("ROSTUDIO_ROLANG", inputFake.toUtf8());
        runner.run();
        QTRY_VERIFY(runner.output().contains("ready"));
        runner.writeInput(QStringLiteral("hello input"));
        QTRY_VERIFY(runner.output().contains("> hello input"));
        QTRY_VERIFY(runner.output().contains("got:hello input"));
        QTRY_VERIFY(!runner.running());
        runner.writeInput(QStringLiteral("late")); // no-op after exit, must not crash
        qputenv("ROSTUDIO_ROLANG", fakeRolang(dir.path()).toUtf8());

        QVERIFY(QDir(dir.path()).mkpath("sub"));
        QVariantMap config;
        config.insert(QStringLiteral("name"), QStringLiteral("cfg"));
        config.insert(QStringLiteral("target"), file);
        config.insert(QStringLiteral("arguments"), QStringLiteral("--port 8080 \"hello world\""));
        config.insert(QStringLiteral("workingDirectory"), dir.filePath("sub"));
        config.insert(QStringLiteral("environment"), QStringLiteral("TESTVAR=fromconfig\n"));
        config.insert(QStringLiteral("mainTypes"), QStringLiteral("i64"));
        runner.runConfiguration(config);
        QTRY_VERIFY(!runner.running());
        QCOMPARE(runner.status(), QString("success"));
        QVERIFY(runner.output().contains(QString("--main-types i64")));
        QVERIFY(runner.output().contains(QString("--port 8080 hello world")));
        QVERIFY(runner.output().contains(QString("TESTVAR:fromconfig")));
        QVERIFY(runner.output().contains(dir.filePath("sub")));

        QVariantMap badWorkDir = config;
        badWorkDir.insert(QStringLiteral("workingDirectory"),
                          dir.filePath("no-such-folder-xyz"));
        runner.runConfiguration(badWorkDir);
        QCOMPARE(runner.status(), QString("failed"));
        QVERIFY(runner.output().contains(QString("working directory")));

        if (oldCommand.isNull())
            qunsetenv("ROSTUDIO_ROLANG");
        else
            qputenv("ROSTUDIO_ROLANG", oldCommand);
    }

    void webPreviewBuildsAndRefreshesPage() {
        QTemporaryDir dir;
        const QString file = dir.filePath("site.ro");
        const QString v1 = "rolang::mod::<code>\nrolang::mod::<web_dev>\n// version one\n";
        QVERIFY(write(file, v1.toUtf8()));
        Backend backend;
        Workspace workspace;
        QVERIFY(backend.openPath(file));
        Runner runner(&backend, &workspace);

        const QByteArray oldCommand = qgetenv("ROSTUDIO_ROLANG");
        qputenv("ROSTUDIO_ROLANG", fakePreviewRolang(dir.path()).toUtf8());

        QSignalSpy changed(&runner, &Runner::previewChanged);
        runner.preview();
        QTRY_VERIFY(!runner.running());
        QCOMPARE(runner.status(), QString("success"));
        QVERIFY(runner.previewHtml().contains("version one"));
        QVERIFY(changed.count() >= 1);

        // Live refresh: edit the buffer, preview again, page follows.
        backend.setText(v1 + "// version two\n");
        runner.preview();
        QTRY_VERIFY(!runner.running());
        QCOMPARE(runner.status(), QString("success"));
        QVERIFY(runner.previewHtml().contains("version two"));

        // A failed preview keeps the last good page on screen.
        const QString failFake = dir.filePath("fake-fail-rolang");
        QVERIFY(write(failFake, "#!/bin/sh\nexit 1\n"));
        QFile::setPermissions(failFake, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        qputenv("ROSTUDIO_ROLANG", failFake.toUtf8());
        runner.preview();
        QTRY_VERIFY(!runner.running());
        QCOMPARE(runner.status(), QString("failed"));
        QVERIFY(runner.previewHtml().contains("version two"));

        if (oldCommand.isNull())
            qunsetenv("ROSTUDIO_ROLANG");
        else
            qputenv("ROSTUDIO_ROLANG", oldCommand);
    }

    void webDevButtonGatesOnModsAndPreviewsLive() {
        // WebEngineView only instantiates once the pane opens; keep its
        // Chromium sandbox out of the way in the headless test runner.
        qputenv("QTWEBENGINE_DISABLE_SANDBOX", "1");
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        FakeFilePicker picker;
        Workspace workspace(&picker);
        Backend backend(&picker);
        Highlighter highlighter(&theme);
        LspClient lsp(&backend, &workspace);
        Runner runner(&backend, &workspace);
        DebugClient debug(&backend, &workspace);
        TestRunner tests(&backend, &workspace);
        Refactor refactor(&backend, &workspace);
        GitClient git(&backend, &workspace);
        ProjectSearch projectSearch(&backend, &workspace);
        QSettings runConfigSettings(dir.filePath("runconfigs.ini"), QSettings::IniFormat);
        RunConfigs runConfigs(&runConfigSettings);
        TaskRunner tasks(&backend, &workspace);
        Recovery recovery(&backend, dir.filePath("recovery"));

        const QByteArray oldCommand = qgetenv("ROSTUDIO_ROLANG");
        qputenv("ROSTUDIO_ROLANG", fakePreviewRolang(dir.path()).toUtf8());

        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("workspace", &workspace);
        engine.rootContext()->setContextProperty("lsp", &lsp);
        engine.rootContext()->setContextProperty("runner", &runner);
        engine.rootContext()->setContextProperty("tests", &tests);
        engine.rootContext()->setContextProperty("debug", &debug);
        engine.rootContext()->setContextProperty("refactor", &refactor);
        engine.rootContext()->setContextProperty("git", &git);
        engine.rootContext()->setContextProperty("tasks", &tasks);
        engine.rootContext()->setContextProperty("projectSearch", &projectSearch);
        engine.rootContext()->setContextProperty("runConfigs", &runConfigs);
        engine.rootContext()->setContextProperty("recovery", &recovery);
        engine.rootContext()->setContextProperty("highlighter", &highlighter);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));

        auto *webDevButton = item(window->contentItem(), "webDevButton");
        QVERIFY(webDevButton);
        auto *codeEditor = item(window->contentItem(), "codeEditor");
        QVERIFY(codeEditor);

        // Without both mods the button explains what is missing and the
        // pane stays closed.
        codeEditor->setProperty("text", QString("stack->main() {}\n"));
        QVERIFY(QMetaObject::invokeMethod(window, "toggleWebPreview"));
        QCOMPARE(window->property("webPreviewOpen").toBool(), false);
        QVERIFY(backend.message().contains("rolang::mod::<code>"));
        QVERIFY(backend.message().contains("rolang::mod::<web_dev>"));

        // With both mods the pane opens and builds the page...
        const QString site = "rolang::mod::<code>\nrolang::mod::<web_dev>\n// live version one\n";
        codeEditor->setProperty("text", site);
        QVERIFY(QMetaObject::invokeMethod(window, "toggleWebPreview"));
        QCOMPARE(window->property("webPreviewOpen").toBool(), true);
        auto *panel = item(window->contentItem(), "webPreviewPanel");
        QVERIFY(panel);
        QVERIFY(panel->property("visible").toBool());
        QTRY_VERIFY_WITH_TIMEOUT(runner.previewHtml().contains("live version one"), 10000);

        // ...and editing the code re-renders it live (600ms debounce),
        // with no button press.
        codeEditor->setProperty("text", site + "// live version two\n");
        QTRY_VERIFY_WITH_TIMEOUT(runner.previewHtml().contains("live version two"), 15000);

        // Pop out: the preview moves to its own window (movable and
        // resizable by the user) and stays live there.
        auto *popButton = item(window->contentItem(), "webPreviewPopOut");
        QVERIFY(popButton);
        QVERIFY(QMetaObject::invokeMethod(window, "toggleWebPopOut"));
        QCOMPARE(window->property("webPopOut").toBool(), true);
        auto *popWindow = window->findChild<QObject *>(QStringLiteral("webPopWindow"));
        QVERIFY(popWindow);
        QVERIFY(popWindow->property("visible").toBool());
        codeEditor->setProperty("text", site + "// live version three\n");
        QTRY_VERIFY_WITH_TIMEOUT(runner.previewHtml().contains("live version three"), 15000);

        // Dock back: inline pane shows the page again.
        QVERIFY(QMetaObject::invokeMethod(window, "toggleWebPopOut"));
        QCOMPARE(window->property("webPopOut").toBool(), false);
        QVERIFY(panel->property("visible").toBool());

        // Closing the pane entirely also resets the popped-out state.
        QVERIFY(QMetaObject::invokeMethod(window, "toggleWebPopOut"));
        QCOMPARE(window->property("webPopOut").toBool(), true);
        QVERIFY(QMetaObject::invokeMethod(window, "toggleWebPreview"));
        QCOMPARE(window->property("webPreviewOpen").toBool(), false);
        QCOMPARE(window->property("webPopOut").toBool(), false);

        if (oldCommand.isNull())
            qunsetenv("ROSTUDIO_ROLANG");
        else
            qputenv("ROSTUDIO_ROLANG", oldCommand);
        qunsetenv("QTWEBENGINE_DISABLE_SANDBOX");
    }

    void editorSupportsFindingEditingAndPairs() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        FakeFilePicker picker;
        Workspace workspace(&picker);
        Backend backend(&picker);
        Highlighter highlighter(&theme);
        LspClient lsp(&backend, &workspace);
        Runner runner(&backend, &workspace);
        DebugClient debug(&backend, &workspace);
        TestRunner tests(&backend, &workspace);
        Refactor refactor(&backend, &workspace);
        GitClient git(&backend, &workspace);
        ProjectSearch projectSearch(&backend, &workspace);
        QSettings runConfigSettings(dir.filePath("runconfigs.ini"), QSettings::IniFormat);
        RunConfigs runConfigs(&runConfigSettings);
        TaskRunner tasks(&backend, &workspace);
        Recovery recovery(&backend, dir.filePath("recovery"));

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("workspace", &workspace);
        engine.rootContext()->setContextProperty("lsp", &lsp);
        engine.rootContext()->setContextProperty("runner", &runner);
        engine.rootContext()->setContextProperty("tests", &tests);
        engine.rootContext()->setContextProperty("debug", &debug);
        engine.rootContext()->setContextProperty("refactor", &refactor);
        engine.rootContext()->setContextProperty("git", &git);
        engine.rootContext()->setContextProperty("tasks", &tasks);
        engine.rootContext()->setContextProperty("projectSearch", &projectSearch);
        engine.rootContext()->setContextProperty("runConfigs", &runConfigs);
        engine.rootContext()->setContextProperty("recovery", &recovery);
        engine.rootContext()->setContextProperty("highlighter", &highlighter);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));
        QTest::keyClick(window, Qt::Key_N, Qt::ControlModifier);

        auto *editor = item(window->contentItem(), "editor");
        auto *codeEditor = item(window->contentItem(), "codeEditor");
        QVERIFY(editor);
        QVERIFY(codeEditor);
        auto *breadcrumbBar = item(window->contentItem(), "breadcrumbBar");
        QVERIFY(breadcrumbBar);
        auto *breadcrumbSymbol = item(window->contentItem(), "breadcrumbSymbol");
        QVERIFY(breadcrumbSymbol);
        // No LSP symbols yet in this editor: the symbol segment stays empty.
        QCOMPARE(breadcrumbSymbol->property("text").toString(), QString());
        codeEditor->forceActiveFocus();
        codeEditor->setProperty("text", QString("one two one\n"));
        codeEditor->setProperty("cursorPosition", 0);
        QCOMPARE(backend.text(), QString("one two one\n"));

        QQmlExpression find(engine.rootContext(), codeEditor, "findNext('one', false, true, false)");
        QVERIFY(find.evaluate().toBool());
        QCOMPARE(codeEditor->property("selectionStart").toInt(), 0);
        QCOMPARE(codeEditor->property("selectionEnd").toInt(), 3);
        QVERIFY(find.evaluate().toBool());
        QCOMPARE(codeEditor->property("selectionStart").toInt(), 8);

        QQmlExpression replace(engine.rootContext(), codeEditor,
                               "replaceCurrent('one', '1', true, false)");
        QVERIFY(replace.evaluate().toBool());
        QCOMPARE(backend.text(), QString("one two 1\n"));

        QQmlExpression replaceAll(engine.rootContext(), codeEditor,
                                  "replaceAll('one', 'ONE', true, false)");
        QCOMPARE(replaceAll.evaluate().toInt(), 1);
        QCOMPARE(backend.text(), QString("ONE two 1\n"));

        codeEditor->setProperty("text", QString("let x := 1;\n"));
        codeEditor->setProperty("cursorPosition", 0);
        QQmlExpression comment(engine.rootContext(), codeEditor, "toggleComment()");
        comment.evaluate();
        QCOMPARE(backend.text(), QString("// let x := 1;\n"));
        comment.evaluate();
        QCOMPARE(backend.text(), QString("let x := 1;\n"));

        QQmlExpression duplicate(engine.rootContext(), codeEditor, "duplicateLine()");
        codeEditor->setProperty("cursorPosition", 0);
        duplicate.evaluate();
        QCOMPARE(backend.text(), QString("let x := 1;\nlet x := 1;\n"));

        codeEditor->setProperty("text", QString());
        codeEditor->setProperty("cursorPosition", 0);
        editor->forceActiveFocus();
        QTest::keyClick(window, '(');
        QCOMPARE(backend.text(), QString("()"));
        QCOMPARE(codeEditor->property("cursorPosition").toInt(), 1);
        QQmlExpression bracketCount(engine.rootContext(), codeEditor, "bracketPositions.length");
        QCOMPARE(bracketCount.evaluate().toInt(), 2);

        codeEditor->setProperty("text", QString("a\nb\nc\n"));
        QQmlExpression goTo(engine.rootContext(), codeEditor, "goToLine(2)");
        goTo.evaluate();
        QCOMPARE(codeEditor->property("cursorPosition").toInt(), 2);

        QQmlExpression moveUp(engine.rootContext(), codeEditor, "moveLine(-1)");
        moveUp.evaluate();
        QCOMPARE(backend.text(), QString("b\na\nc\n"));
        QQmlExpression moveDown(engine.rootContext(), codeEditor, "moveLine(1)");
        moveDown.evaluate();
        QCOMPARE(backend.text(), QString("a\nb\nc\n"));

        // Select line (Ctrl+L) and insert line below/above (Ctrl+Enter).
        codeEditor->setProperty("text", QString("abc\ndef\n"));
        codeEditor->setProperty("cursorPosition", 5);
        QQmlExpression selectLine(engine.rootContext(), codeEditor, "selectCurrentLine()");
        selectLine.evaluate();
        QCOMPARE(codeEditor->property("selectionStart").toInt(), 4);
        QCOMPARE(codeEditor->property("selectionEnd").toInt(), 7);
        codeEditor->setProperty("cursorPosition", 5);
        QQmlExpression insertBelow(engine.rootContext(), codeEditor, "insertLineBelow()");
        insertBelow.evaluate();
        QCOMPARE(backend.text(), QString("abc\ndef\n\n"));
        QCOMPARE(codeEditor->property("cursorPosition").toInt(), 8);
        codeEditor->setProperty("text", QString("abc\ndef\n"));
        codeEditor->setProperty("cursorPosition", 5);
        QQmlExpression insertAbove(engine.rootContext(), codeEditor, "insertLineAbove()");
        insertAbove.evaluate();
        QCOMPARE(backend.text(), QString("abc\n\ndef\n"));
        QCOMPARE(codeEditor->property("cursorPosition").toInt(), 4);

        codeEditor->setProperty("text", QString("abc\ndef\n"));
        QQmlExpression location(engine.rootContext(), codeEditor, "goToLocation(2, 2)");
        location.evaluate();
        QCOMPARE(codeEditor->property("cursorPosition").toInt(), 5);
        QQmlExpression word(engine.rootContext(), codeEditor, "currentWord()");
        QCOMPARE(word.evaluate().toString(), QString("def"));

        const QString renameFile = dir.filePath("rename.ro");
        QVERIFY(write(renameFile, "let total := 1;\nlet sum := total + total;\n"));
        QVERIFY(backend.openPath(renameFile));
        codeEditor->setProperty("cursorPosition", 4);
        QTest::keyClick(window, Qt::Key_F6, Qt::ShiftModifier);
        auto *renameDialog = window->findChild<QObject *>("renameDialog");
        QVERIFY(renameDialog);
        QTRY_VERIFY(renameDialog->property("opened").toBool());
        auto *renameField = window->findChild<QQuickItem *>("renameField");
        QVERIFY(renameField);
        renameField->setProperty("text", QString("amount"));
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_COMPARE(backend.text(), QString("let amount := 1;\nlet sum := amount + amount;\n"));

        // Extract variable: the selection becomes a let above the line.
        codeEditor->setProperty("text", QString("let x := 1 + 2;\n"));
        QVERIFY(QMetaObject::invokeMethod(editor, "select", Q_ARG(int, 9), Q_ARG(int, 14)));
        QCOMPARE(codeEditor->property("selectionStart").toInt(), 9);
        QCOMPARE(codeEditor->property("selectionEnd").toInt(), 14);
        QQmlExpression extract(engine.rootContext(), codeEditor, "extractVariable('sum')");
        QCOMPARE(extract.evaluate().toInt(), 1);
        QCOMPARE(backend.text(), QString("let sum := 1 + 2;\nlet x := sum;\n"));
        QQmlExpression extractAgain(engine.rootContext(), codeEditor, "extractVariable('sum')");
        QCOMPARE(extractAgain.evaluate().toInt(), 0);

        codeEditor->setProperty("text", QString("let to := 1;\n"));
        codeEditor->setProperty("cursorPosition", 6);
        QQmlExpression replaceWord(engine.rootContext(), codeEditor, "replaceCurrentWord('total')");
        QCOMPARE(replaceWord.evaluate().toInt(), 1);
        QCOMPARE(backend.text(), QString("let total := 1;\n"));

        // The extract dialog drives the same operation.
        codeEditor->setProperty("text", QString("let x := 1 + 2;\n"));
        QVERIFY(QMetaObject::invokeMethod(editor, "select", Q_ARG(int, 9), Q_ARG(int, 14)));
        bool extractShown = false;
        for (QObject *shortcut : window->findChildren<QObject *>()) {
            if (qstrcmp(shortcut->metaObject()->className(), "QQuickShortcut") == 0
                && shortcut->property("enabled").toBool()
                && shortcut->property("sequence").toString() == QString("Ctrl+Alt+V")) {
                QMetaObject::invokeMethod(shortcut, "activated");
                extractShown = true;
                break;
            }
        }
        QVERIFY(extractShown);
        auto *extractDialog = window->findChild<QObject *>("extractDialog");
        QVERIFY(extractDialog);
        QTRY_VERIFY(extractDialog->property("opened").toBool());
        auto *extractField = window->findChild<QQuickItem *>("extractField");
        QVERIFY(extractField);
        extractField->setProperty("text", QString("total"));
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_COMPARE(backend.text(), QString("let total := 1 + 2;\nlet x := total;\n"));

        // Extract function: free variables become typed parameters.
        codeEditor->setProperty("text", QString("stack->main() {\n"
                                                "    let total := 40;\n"
                                                "    let result := total + 2;\n"
                                                "}}\n"));
        {
            const QString current = backend.text();
            const int lineStart = current.indexOf(QString("    let result"));
            const int lineEnd = current.indexOf(QLatin1Char('\n'), lineStart);
            QVERIFY(QMetaObject::invokeMethod(editor, "select", Q_ARG(int, lineStart), Q_ARG(int, lineEnd)));
            QQmlExpression extractFn(engine.rootContext(), codeEditor, "extractFunction('extracted')");
            QCOMPARE(extractFn.evaluate().toInt(), 1);
            QVERIFY(backend.text().contains(QString("extracted(total);")));
            QVERIFY(backend.text().contains(QString("build-> extracted(total: i64) {")));
            QVERIFY(backend.text().contains(QString("let result := total + 2;")));
        }
        // Extract function with return: the call site returns its result.
        codeEditor->setProperty("text", QString("build-> compute() -> i64 {\n"
                                                "    let a := 40;\n"
                                                "    return a + 2;\n"
                                                "}}\n"));
        {
            const QString current = backend.text();
            const int lineStart = current.indexOf(QString("    let a"));
            const int lineEnd = current.indexOf(QString("}}\n"), lineStart);
            QVERIFY(QMetaObject::invokeMethod(editor, "select", Q_ARG(int, lineStart), Q_ARG(int, lineEnd - 1)));
            QQmlExpression extractFn(engine.rootContext(), codeEditor, "extractFunction('part')");
            QCOMPARE(extractFn.evaluate().toInt(), 1);
            QVERIFY(backend.text().contains(QString("return part();")));
            QVERIFY(backend.text().contains(QString("build-> part() -> i64 {")));
        }
        // Extract function refuses when an outer variable is modified.
        codeEditor->setProperty("text", QString("stack->main() {\n"
                                                "    let total := 1;\n"
                                                "    total += 2;\n"
                                                "}}\n"));
        {
            const QString current = backend.text();
            const int lineStart = current.indexOf(QString("    total"));
            const int lineEnd = current.indexOf(QLatin1Char('\n'), lineStart);
            QVERIFY(QMetaObject::invokeMethod(editor, "select", Q_ARG(int, lineStart), Q_ARG(int, lineEnd)));
            QQmlExpression extractFn(engine.rootContext(), codeEditor, "extractFunction('part')");
            QCOMPARE(extractFn.evaluate().toInt(), 0);
            QQmlExpression extractError(engine.rootContext(), codeEditor, "extractError");
            QVERIFY(!extractError.evaluate().toString().isEmpty());
        }

        // Inspections flow into the Problems panel (wired in main.cpp).
        QObject::connect(&refactor, &Refactor::inspectionsReady, &lsp,
                         [&lsp](const QVector<LspDiagnostic> &diagnostics) {
                             lsp.setInspectionDiagnostics(diagnostics);
                         });
        codeEditor->setProperty("text", QString("let unused := 1;\nlet used := 2;\nlet y := used;\n"));
        QQmlExpression inspect(engine.rootContext(), window, "runInspections()");
        inspect.evaluate();
        QVERIFY2(!inspect.hasError(), qPrintable(inspect.error().toString()));
        QTRY_COMPARE(lsp.diagnosticCount(), 2);
        auto *panel = item(window->contentItem(), "bottomPanel");
        QVERIFY(panel);
        QTRY_VERIFY(panel->property("expanded").toBool());
        QCOMPARE(panel->property("currentTab").toInt(), 0);

        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }

    void windowShowsHoverAndProblems() {
        QTemporaryDir dir;
        const QString file = dir.filePath("hover.ro");
        QVERIFY(write(file, "let bad := 1;\n"));
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        FakeFilePicker picker;
        Workspace workspace(&picker);
        Backend backend(&picker);
        Highlighter highlighter(&theme);
        LspClient lsp(&backend, &workspace);
        Runner runner(&backend, &workspace);
        DebugClient debug(&backend, &workspace);
        TestRunner tests(&backend, &workspace);
        Refactor refactor(&backend, &workspace);
        GitClient git(&backend, &workspace);
        ProjectSearch projectSearch(&backend, &workspace);
        QSettings runConfigSettings(dir.filePath("runconfigs.ini"), QSettings::IniFormat);
        RunConfigs runConfigs(&runConfigSettings);
        TaskRunner tasks(&backend, &workspace);
        Recovery recovery(&backend, dir.filePath("recovery"));
        lsp.setServerCommand(QCoreApplication::applicationDirPath() + "/fake_lsp");
        QVERIFY(backend.openPath(file));
        lsp.start();
        QTRY_COMPARE(lsp.status(), QString("ready"));
        QTRY_COMPARE(lsp.diagnosticCount(), 1);

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("workspace", &workspace);
        engine.rootContext()->setContextProperty("lsp", &lsp);
        engine.rootContext()->setContextProperty("runner", &runner);
        engine.rootContext()->setContextProperty("tests", &tests);
        engine.rootContext()->setContextProperty("debug", &debug);
        engine.rootContext()->setContextProperty("refactor", &refactor);
        engine.rootContext()->setContextProperty("git", &git);
        engine.rootContext()->setContextProperty("tasks", &tasks);
        engine.rootContext()->setContextProperty("projectSearch", &projectSearch);
        engine.rootContext()->setContextProperty("runConfigs", &runConfigs);
        engine.rootContext()->setContextProperty("recovery", &recovery);
        engine.rootContext()->setContextProperty("highlighter", &highlighter);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        lsp.requestHover(file, 4);
        QTRY_VERIFY(!lsp.hoverText().isEmpty());
        auto *hoverCard = item(window->contentItem(), "hoverCard");
        QVERIFY(hoverCard);
        QTRY_VERIFY(hoverCard->property("visible").toBool());

        auto *editor = item(window->contentItem(), "editor");
        QVERIFY(editor);
        editor->setProperty("cursorPosition", backend.text().length());
        lsp.revealProblem(0);
        QTRY_COMPARE(editor->property("cursorPosition").toInt(), 0);

        QTest::keyClick(window, Qt::Key_M, Qt::ControlModifier | Qt::ShiftModifier);
        auto *problems = item(window->contentItem(), "bottomPanel");
        QVERIFY(problems);
        QTRY_VERIFY(problems->property("expanded").toBool());
        QCOMPARE(problems->property("currentTab").toInt(), 0);

        // The tab strip can open a collapsed panel and choose Output.
        QMetaObject::invokeMethod(problems, "toggleRequested");
        QTRY_VERIFY(!problems->property("expanded").toBool());
        QMetaObject::invokeMethod(problems, "tabRequested", Q_ARG(int, 1));
        QTRY_VERIFY(problems->property("expanded").toBool());
        QCOMPARE(problems->property("currentTab").toInt(), 1);

        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        lsp.stop();
        QCoreApplication::removeTranslator(&translator);
    }

    void windowLoadsAFileOpenedBeforeTheEngine() {
        QTemporaryDir dir;
        const QString file = dir.filePath("initial.ro");
        write(file, "let initial := 1;\n");
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        FakeFilePicker picker;
        Workspace workspace(&picker);
        Backend backend(&picker);
        Highlighter highlighter(&theme);
        LspClient lsp(&backend, &workspace);
        Runner runner(&backend, &workspace);
        DebugClient debug(&backend, &workspace);
        TestRunner tests(&backend, &workspace);
        Refactor refactor(&backend, &workspace);
        GitClient git(&backend, &workspace);
        ProjectSearch projectSearch(&backend, &workspace);
        QSettings runConfigSettings(dir.filePath("runconfigs.ini"), QSettings::IniFormat);
        RunConfigs runConfigs(&runConfigSettings);
        TaskRunner tasks(&backend, &workspace);
        Recovery recovery(&backend, dir.filePath("recovery"));
        QVERIFY(backend.openPath(file));

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("workspace", &workspace);
        engine.rootContext()->setContextProperty("lsp", &lsp);
        engine.rootContext()->setContextProperty("runner", &runner);
        engine.rootContext()->setContextProperty("tests", &tests);
        engine.rootContext()->setContextProperty("debug", &debug);
        engine.rootContext()->setContextProperty("refactor", &refactor);
        engine.rootContext()->setContextProperty("git", &git);
        engine.rootContext()->setContextProperty("tasks", &tasks);
        engine.rootContext()->setContextProperty("projectSearch", &projectSearch);
        engine.rootContext()->setContextProperty("runConfigs", &runConfigs);
        engine.rootContext()->setContextProperty("recovery", &recovery);
        engine.rootContext()->setContextProperty("highlighter", &highlighter);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        auto *editor = item(window->contentItem(), "editor");
        QVERIFY(editor);
        QCOMPARE(backend.text(), QString("let initial := 1;\n"));
        QCOMPARE(editor->property("text").toString(), QString("let initial := 1;\n"));
        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }

    void windowReloadsExternallyChangedFiles() {
        QTemporaryDir dir;
        const QString file = dir.filePath("external.ro");
        QVERIFY(write(file, "let before := 1;\n"));
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        FakeFilePicker picker;
        Workspace workspace(&picker);
        Backend backend(&picker);
        Highlighter highlighter(&theme);
        LspClient lsp(&backend, &workspace);
        Runner runner(&backend, &workspace);
        DebugClient debug(&backend, &workspace);
        TestRunner tests(&backend, &workspace);
        Refactor refactor(&backend, &workspace);
        GitClient git(&backend, &workspace);
        ProjectSearch projectSearch(&backend, &workspace);
        QSettings runConfigSettings(dir.filePath("runconfigs.ini"), QSettings::IniFormat);
        RunConfigs runConfigs(&runConfigSettings);
        TaskRunner tasks(&backend, &workspace);
        Recovery recovery(&backend, dir.filePath("recovery"));
        QVERIFY(backend.openPath(file));

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("workspace", &workspace);
        engine.rootContext()->setContextProperty("lsp", &lsp);
        engine.rootContext()->setContextProperty("runner", &runner);
        engine.rootContext()->setContextProperty("tests", &tests);
        engine.rootContext()->setContextProperty("debug", &debug);
        engine.rootContext()->setContextProperty("refactor", &refactor);
        engine.rootContext()->setContextProperty("git", &git);
        engine.rootContext()->setContextProperty("tasks", &tasks);
        engine.rootContext()->setContextProperty("projectSearch", &projectSearch);
        engine.rootContext()->setContextProperty("runConfigs", &runConfigs);
        engine.rootContext()->setContextProperty("recovery", &recovery);
        engine.rootContext()->setContextProperty("highlighter", &highlighter);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        auto *editor = item(window->contentItem(), "codeEditor");
        QVERIFY(editor);
        QCOMPARE(editor->property("text").toString(), QString("let before := 1;\n"));

        QVERIFY(write(file, "let external := 2;\n"));
        backend.checkExternalChanges();
        QTRY_COMPARE(editor->property("text").toString(), QString("let external := 2;\n"));
        QVERIFY(!backend.modified());
        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }

    void windowOffersRecoveredWork() {
        QTemporaryDir dir;
        const QString file = dir.filePath("recovered.ro");
        const QString recoveryDir = dir.filePath("recovery");
        QVERIFY(write(file, "let saved := 1;\n"));
        {
            Backend crashed;
            QVERIFY(crashed.openPath(file));
            crashed.setText(QString("let recovered := 2;\n"));
            Recovery snapshot(&crashed, recoveryDir);
            snapshot.capture();
        }

        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        FakeFilePicker picker;
        Workspace workspace(&picker);
        Backend backend(&picker);
        Highlighter highlighter(&theme);
        LspClient lsp(&backend, &workspace);
        Runner runner(&backend, &workspace);
        DebugClient debug(&backend, &workspace);
        TestRunner tests(&backend, &workspace);
        Refactor refactor(&backend, &workspace);
        GitClient git(&backend, &workspace);
        ProjectSearch projectSearch(&backend, &workspace);
        QSettings runConfigSettings(dir.filePath("runconfigs.ini"), QSettings::IniFormat);
        RunConfigs runConfigs(&runConfigSettings);
        TaskRunner tasks(&backend, &workspace);
        Recovery recovery(&backend, recoveryDir);
        QVERIFY(backend.openPath(file));
        QCOMPARE(recovery.count(), 1);

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("workspace", &workspace);
        engine.rootContext()->setContextProperty("lsp", &lsp);
        engine.rootContext()->setContextProperty("runner", &runner);
        engine.rootContext()->setContextProperty("tests", &tests);
        engine.rootContext()->setContextProperty("debug", &debug);
        engine.rootContext()->setContextProperty("refactor", &refactor);
        engine.rootContext()->setContextProperty("git", &git);
        engine.rootContext()->setContextProperty("tasks", &tasks);
        engine.rootContext()->setContextProperty("projectSearch", &projectSearch);
        engine.rootContext()->setContextProperty("runConfigs", &runConfigs);
        engine.rootContext()->setContextProperty("recovery", &recovery);
        engine.rootContext()->setContextProperty("highlighter", &highlighter);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));

        auto *dialog = window->findChild<QObject *>("recoveryDialog");
        QVERIFY(dialog);
        QTRY_VERIFY(dialog->property("opened").toBool());
        QCOMPARE(backend.text(), QString("let saved := 1;\n"));

        auto *restore = buttonWithText(window, QStringLiteral("Restore"));
        QVERIFY(restore);
        QVERIFY(QMetaObject::invokeMethod(restore, "clicked"));
        QTRY_COMPARE(backend.text(), QString("let recovered := 2;\n"));
        QTRY_VERIFY(!dialog->property("opened").toBool());
        QVERIFY(backend.modified());
        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }

    void windowLoadsAndAnswersTheKeyboard() {
        // A temp language and theme, so the test never depends on the desktop's.
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        FakeFilePicker picker;
        Workspace workspace(&picker);
        Backend backend(&picker);
        QObject::connect(&workspace, &Workspace::fileRequested, &backend, &Backend::openPath);
        Highlighter highlighter(&theme);
        LspClient lsp(&backend, &workspace);
        Runner runner(&backend, &workspace);
        DebugClient debug(&backend, &workspace);
        TestRunner tests(&backend, &workspace);
        Refactor refactor(&backend, &workspace);
        GitClient git(&backend, &workspace);
        ProjectSearch projectSearch(&backend, &workspace);
        QSettings runConfigSettings(dir.filePath("runconfigs.ini"), QSettings::IniFormat);
        RunConfigs runConfigs(&runConfigSettings);
        TaskRunner tasks(&backend, &workspace);
        Recovery recovery(&backend, dir.filePath("recovery"));

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("workspace", &workspace);
        engine.rootContext()->setContextProperty("lsp", &lsp);
        engine.rootContext()->setContextProperty("runner", &runner);
        engine.rootContext()->setContextProperty("tests", &tests);
        engine.rootContext()->setContextProperty("debug", &debug);
        engine.rootContext()->setContextProperty("refactor", &refactor);
        engine.rootContext()->setContextProperty("git", &git);
        engine.rootContext()->setContextProperty("tasks", &tasks);
        engine.rootContext()->setContextProperty("projectSearch", &projectSearch);
        engine.rootContext()->setContextProperty("runConfigs", &runConfigs);
        engine.rootContext()->setContextProperty("recovery", &recovery);
        engine.rootContext()->setContextProperty("highlighter", &highlighter);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        auto *welcome = item(window->contentItem(), "welcome");
        QVERIFY(welcome);
        QVERIFY(welcome->property("visible").toBool());
        QVERIFY(highlighter.document());

        // Ctrl+N starts an untitled document, takes the welcome card away,
        // and puts the keyboard in the editor.
        QTest::keyClick(window, Qt::Key_N, Qt::ControlModifier);
        QTRY_VERIFY(!welcome->property("visible").toBool());
        auto *editor = item(window->contentItem(), "editor");
        QVERIFY(editor);
        QTRY_VERIFY(editor->hasActiveFocus());

        for (const QChar c : QString("abc"))
            QTest::keyClick(window, c.toLatin1());
        QCOMPARE(backend.text(), QString("abc"));
        QVERIFY(backend.modified());
        QTest::keyClick(window, Qt::Key_Tab);
        QCOMPARE(backend.text(), QString("abc    "));

        // Return keeps the current indentation and opens a block one level in.
        editor->setProperty("text", QString("stack->main() {"));
        editor->setProperty("cursorPosition", 15);
        QTest::keyClick(window, Qt::Key_Return);
        QCOMPARE(backend.text(), QString("stack->main() {\n    "));

        editor->setProperty("text", QString("stack->main() {\n}}\n"));
        QCOMPARE(backend.text(), QString("stack->main() {\n}}\n"));
        auto *numbers = item(window->contentItem(), "lineNumbers");
        QVERIFY(numbers);
        QCOMPARE(numbers->property("text").toString(), QString("1\n2\n3"));
        auto *position = item(window->contentItem(), "position");
        QVERIFY(position);
        editor->setProperty("cursorPosition", backend.text().length());
        QTRY_COMPARE(position->property("text").toString(), QString("Ln 3, Col 1"));

        // Folding collapses brace blocks to their first line, moves a
        // cursor inside the block out to the fold line, and unfolds.
        auto *codeEditor = item(window->contentItem(), "codeEditor");
        QVERIFY(codeEditor);
        editor->setProperty("text", QString("build-> f() -> i64 {\n    let x := 1;\n    if x > 0 {\n        x = x + 1;\n    }\n    return x;\n}}\n"));
        QCOMPARE(backend.text(), editor->property("text").toString());
        QCOMPARE(codeEditor->property("foldRegions").value<QVariantList>().size(), 2);
        editor->setProperty("cursorPosition",
                            editor->property("text").toString().indexOf("x = x + 1"));
        QQmlExpression foldExpr(engine.rootContext(), codeEditor, "foldAtCursor()");
        foldExpr.evaluate();
        QTRY_COMPARE(codeEditor->property("collapsedFoldCount").toInt(), 1);
        QCOMPARE(codeEditor->property("cursorLine").toInt(), 3);
        auto *foldCover = item(window->contentItem(), "foldCover");
        QVERIFY(foldCover);
        QVERIFY(foldCover->property("visible").toBool());
        QVERIFY(item(window->contentItem(), "foldToggle"));

        QQmlExpression unfoldExpr(engine.rootContext(), codeEditor, "unfoldAtCursor()");
        unfoldExpr.evaluate();
        QTRY_COMPARE(codeEditor->property("collapsedFoldCount").toInt(), 0);
        QVERIFY(!item(window->contentItem(), "foldCover"));

        QQmlExpression foldAllExpr(engine.rootContext(), codeEditor, "foldAll()");
        foldAllExpr.evaluate();
        QTRY_COMPARE(codeEditor->property("collapsedFoldCount").toInt(), 2);
        QQmlExpression unfoldAllExpr(engine.rootContext(), codeEditor, "unfoldAll()");
        unfoldAllExpr.evaluate();
        QTRY_COMPARE(codeEditor->property("collapsedFoldCount").toInt(), 0);

        editor->setProperty("text", QString("stack->main() {\n}}\n"));
        editor->setProperty("cursorPosition", backend.text().length());

        // Multi-cursor: next-occurrence selection, batched typing and
        // deletion at every cursor, above/below cursors, Escape clears.
        editor->forceActiveFocus();
        editor->setProperty("text", QString("let a := 1;\nlet a := 2;\nlet a := 3;\n"));
        editor->setProperty("cursorPosition",
                            editor->property("text").toString().indexOf("a :=") + 1);
        QQmlExpression nextOccurrence(engine.rootContext(), codeEditor, "addNextOccurrence()");
        nextOccurrence.evaluate();
        QTRY_COMPARE(codeEditor->property("multiCursorCount").toInt(), 1);
        QTest::keyClick(window, 'x');
        QCOMPARE(backend.text(), QString("let x := 1;\nlet x := 2;\nlet a := 3;\n"));
        QTest::keyClick(window, Qt::Key_Backspace);
        QCOMPARE(backend.text(), QString("let  := 1;\nlet  := 2;\nlet a := 3;\n"));
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_COMPARE(codeEditor->property("multiCursorCount").toInt(), 0);

        editor->setProperty("text", QString("let a := 1;\nlet a := 2;\nlet a := 3;\n"));
        editor->setProperty("cursorPosition",
                            editor->property("text").toString().indexOf("a :=") + 1);
        QQmlExpression addBelow(engine.rootContext(), codeEditor, "addCursorBelow()");
        addBelow.evaluate();
        addBelow.evaluate();
        QTRY_COMPARE(codeEditor->property("multiCursorCount").toInt(), 2);
        QTest::keyClick(window, 'x');
        QCOMPARE(backend.text(), QString("let ax := 1;\nlet ax := 2;\nlet ax := 3;\n"));
        QTest::keyClick(window, Qt::Key_Backspace);
        QCOMPARE(backend.text(), QString("let a := 1;\nlet a := 2;\nlet a := 3;\n"));
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_COMPARE(codeEditor->property("multiCursorCount").toInt(), 0);

        editor->setProperty("text", QString("stack->main() {\n}}\n"));
        editor->setProperty("cursorPosition", backend.text().length());

        // Saving an untitled file goes through the chooser, then writes once
        // the asynchronous answer arrives.
        QTest::keyClick(window, Qt::Key_S, Qt::ControlModifier);
        QCOMPARE(picker.saveCalls, 1);
        QVERIFY(picker.suggested.toLocalFile().endsWith("untitled.ro"));
        const QString target = dir.filePath("saved.ro");
        picker.chooseSave(QUrl::fromLocalFile(target));
        QTRY_VERIFY(backend.hasFile());
        QVERIFY(!backend.modified());
        QFile saved(target);
        QVERIFY(saved.open(QIODevice::ReadOnly));
        QCOMPARE(saved.readAll(), QByteArray("stack->main() {\n}}\n"));

        // A new tab keeps its own dirty state, and switching back restores the
        // saved file's cursor rather than resetting both to zero.
        QTest::keyClick(window, Qt::Key_N, Qt::ControlModifier);
        QTRY_COMPARE(backend.tabCount(), 2);
        backend.activate(0);
        QTRY_COMPARE(editor->property("cursorPosition").toInt(), backend.text().length());

        // Opening a folder feeds the live project tree.
        const QString project = dir.filePath("demo");
        QVERIFY(QDir(dir.path()).mkpath("demo/src"));
        QVERIFY(write(project + "/rolang.toml", "name = \"demo\"\nentry = \"src/main.ro\"\n"));
        QVERIFY(write(project + "/src/main.ro", "let demo := 1;\n"));
        QVERIFY(write(project + "/src/other.ro", "let other := 1;\n"));
        workspace.openFolder(project);
        auto *projectPanel = item(window->contentItem(), "projectPanel");
        QVERIFY(projectPanel);
        QTRY_VERIFY(projectPanel->property("visible").toBool());
        QTRY_VERIFY(projectPanel->property("width").toReal() > 200);
        // Sliding panels: the Project button slides the panel closed
        // (width animates to 0) and open again.
        auto *projectButton = item(window->contentItem(), "projectButton");
        QVERIFY(projectButton);
        QMetaObject::invokeMethod(projectButton, "clicked");
        QTRY_VERIFY(projectPanel->property("width").toReal() < 10);
        QMetaObject::invokeMethod(projectButton, "clicked");
        QTRY_VERIFY(projectPanel->property("width").toReal() > 200);
        // Font zoom (Ctrl+= / Ctrl+- / Ctrl+0) and zen mode toggles.
        QCOMPARE(window->property("editorFontSize").toInt(), 14);
        QVERIFY(QMetaObject::invokeMethod(window, "zoomIn"));
        QCOMPARE(window->property("editorFontSize").toInt(), 15);
        QVERIFY(QMetaObject::invokeMethod(window, "zoomOut"));
        QCOMPARE(window->property("editorFontSize").toInt(), 14);
        QVERIFY(QMetaObject::invokeMethod(window, "toggleZen"));
        QVERIFY(window->property("zenMode").toBool());
        QVERIFY(QMetaObject::invokeMethod(window, "toggleZen"));
        QVERIFY(!window->property("zenMode").toBool());
        QVERIFY(item(window->contentItem(), "projectTree"));
        // The project panel creates, renames, and deletes files in the tree,
        // and open tabs follow renames and close before deletes.
        QVERIFY(!item(window->contentItem(), "recentProjectName"));
        auto *newFile = item(window->contentItem(), "newFileButton");
        QVERIFY(newFile);
        QMetaObject::invokeMethod(newFile, "clicked");
        auto *actionBar = item(window->contentItem(), "projectActionBar");
        QVERIFY(actionBar);
        QTRY_VERIFY(actionBar->property("visible").toBool());
        auto *nameField = item(window->contentItem(), "projectNameField");
        QVERIFY(nameField);
        nameField->setProperty("text", QString("created.ro"));
        auto *nameApply = window->findChild<QObject *>("projectNameApply");
        QVERIFY(nameApply);
        QMetaObject::invokeMethod(nameApply, "clicked");
        QTRY_VERIFY(QFileInfo::exists(project + "/created.ro"));
        QTRY_COMPARE(backend.fileName(), QString("created.ro"));

        projectPanel->setProperty("targetPath", project + "/created.ro");
        projectPanel->setProperty("targetIsDir", false);
        auto *renameButton = item(window->contentItem(), "renameButton");
        QVERIFY(renameButton);
        QMetaObject::invokeMethod(renameButton, "clicked");
        QTRY_COMPARE(nameField->property("text").toString(), QString("created.ro"));
        nameField->setProperty("text", QString("made.ro"));
        QMetaObject::invokeMethod(nameApply, "clicked");
        QTRY_VERIFY(QFileInfo::exists(project + "/made.ro"));
        QTRY_COMPARE(backend.fileName(), QString("made.ro"));

        auto *deleteButton = item(window->contentItem(), "deleteButton");
        QVERIFY(deleteButton);
        QMetaObject::invokeMethod(deleteButton, "clicked");
        QTRY_VERIFY(actionBar->property("visible").toBool());
        auto *deleteApply = window->findChild<QObject *>("projectDeleteApply");
        QVERIFY(deleteApply);
        QMetaObject::invokeMethod(deleteApply, "clicked");
        QTRY_VERIFY(!QFileInfo::exists(project + "/made.ro"));
        QCOMPARE(backend.indexOfPath(project + "/made.ro"), -1);
        backend.activate(0);
        // Opening a second folder puts the first on the welcome recents list.
        const QString secondProject = dir.filePath("demo2");
        QVERIFY(QDir(dir.path()).mkpath("demo2"));
        workspace.openFolder(secondProject);
        QTRY_VERIFY(item(window->contentItem(), "recentProjectName"));
        QCoreApplication::processEvents();
        workspace.openFolder(project);
        editor->forceActiveFocus();
        QTRY_VERIFY(editor->hasActiveFocus());

        // Dirty work is never discarded without a question. Escape means
        // cancel, and the window stays open.
        QTest::keyClick(window, 'x');
        QVERIFY(backend.modified());
        auto *discard = window->findChild<QObject *>("discardDialog");
        QVERIFY(discard);
        QTest::keyClick(window, Qt::Key_Q, Qt::ControlModifier);
        QTRY_VERIFY(discard->property("opened").toBool());
        QVERIFY(window->isVisible());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!discard->property("visible").toBool());
        QVERIFY(window->isVisible());

        // F1 shows every shortcut, and the editor keeps typing keys for itself.
        auto *help = window->findChild<QObject *>("help");
        QVERIFY(help);
        QTest::keyClick(window, Qt::Key_F1);
        QTRY_VERIFY(help->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());

        // Save All writes every dirty tab. Keep two named files dirty, ask to
        // start a new file, and let the dialog save both before continuing.
        backend.closeAt(backend.tabCount() - 1);
        const QString second = dir.filePath("second.ro");
        QVERIFY(write(second, "let second := 1;\n"));
        QVERIFY(backend.openPath(second));
        backend.activate(0);
        backend.setText("stack->main() {\n}}\n// first edit\n");
        backend.activate(1);
        backend.setText("let second := 2;\n");
        QCOMPARE(backend.modifiedCount(), 2);

        QTest::keyClick(window, Qt::Key_N, Qt::ControlModifier);
        QTRY_VERIFY(discard->property("opened").toBool());
        QQuickItem *saveAll = buttonWithText(window, "Save all");
        QVERIFY(saveAll);
        QMetaObject::invokeMethod(saveAll, "clicked");
        QTRY_COMPARE(backend.tabCount(), 3);
        QTRY_VERIFY(!discard->property("visible").toBool());

        QFile firstFile(target);
        QVERIFY(firstFile.open(QIODevice::ReadOnly));
        QCOMPARE(firstFile.readAll(), QByteArray("stack->main() {\n}}\n// first edit\n"));
        QFile secondFile(second);
        QVERIFY(secondFile.open(QIODevice::ReadOnly));
        QCOMPARE(secondFile.readAll(), QByteArray("let second := 2;\n"));

        // A tree activation opens the file through the same path the window
        // uses in the real app.
        const QModelIndex projectEntry = workspace.model()->index(project + "/src/main.ro");
        QVERIFY(projectEntry.isValid());
        workspace.activateIndex(projectEntry);
        QTRY_COMPARE(backend.fileName(), QString("main.ro"));

        // Quick open filters the project files and opens the chosen one.
        QTest::keyClick(window, Qt::Key_P, Qt::ControlModifier);
        auto *palette = window->findChild<QObject *>("palette");
        QVERIFY(palette);
        QTRY_VERIFY(palette->property("opened").toBool());
        auto *paletteField = window->findChild<QQuickItem *>("paletteField");
        QVERIFY(paletteField);
        paletteField->forceActiveFocus();
        QTRY_VERIFY(paletteField->hasActiveFocus());
        for (const QChar character : QString("other.ro"))
            QTest::keyClick(window, character.toLatin1());
        QTRY_COMPARE(paletteField->property("text").toString(), QString("other.ro"));
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_COMPARE(backend.fileName(), QString("other.ro"));
        QTRY_VERIFY(!palette->property("visible").toBool());

        // The command palette runs the same actions as the toolbar.
        QTest::keyClick(window, Qt::Key_P, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_VERIFY(palette->property("opened").toBool());
        paletteField->forceActiveFocus();
        QTRY_VERIFY(paletteField->hasActiveFocus());
        for (const QChar character : QString("Toggle problems"))
            QTest::keyClick(window, character.toLatin1());
        QTest::keyClick(window, Qt::Key_Return);
        auto *bottom = item(window->contentItem(), "bottomPanel");
        QVERIFY(bottom);
        QTRY_VERIFY(bottom->property("expanded").toBool());

        // Ctrl+Alt+Shift+T shows the Tasks panel (tab 3); Git moved to tab 4.
        // Synthetic Ctrl+Alt key events are unreliable under QTest, so invoke
        // the shortcuts the same way the screenshot harness does.
        auto pressShortcut = [&window](const QString &sequence) {
            for (QObject *shortcut : window->findChildren<QObject *>()) {
                if (qstrcmp(shortcut->metaObject()->className(), "QQuickShortcut") == 0
                    && shortcut->property("enabled").toBool()
                    && shortcut->property("sequence").toString() == sequence) {
                    QMetaObject::invokeMethod(shortcut, "activated");
                    return true;
                }
            }
            return false;
        };
        QVERIFY(pressShortcut(QStringLiteral("Ctrl+Alt+Shift+T")));
        QTRY_COMPARE(bottom->property("currentTab").toInt(), 3);
        QVERIFY(pressShortcut(QStringLiteral("Ctrl+Shift+G")));
        QTRY_COMPARE(bottom->property("currentTab").toInt(), 4);
        QVERIFY(pressShortcut(QStringLiteral("Ctrl+Shift+G")));
        QTRY_VERIFY(!bottom->property("expanded").toBool());
        QVERIFY(pressShortcut(QStringLiteral("Ctrl+Shift+F")));
        QTRY_COMPARE(bottom->property("currentTab").toInt(), 6);

        // Ctrl+Alt+Left moves the current tab one place left.
        const int otherIndex = backend.indexOfPath(project + "/src/other.ro");
        QVERIFY(otherIndex > 0);
        QVERIFY(pressShortcut(QStringLiteral("Ctrl+Alt+Left")));
        QTRY_COMPARE(backend.indexOfPath(project + "/src/other.ro"), otherIndex - 1);

        auto *minimap = item(window->contentItem(), "minimap");
        QVERIFY(minimap);
        QTRY_VERIFY(minimap->property("visible").toBool());
        theme.setMinimapVisible(false);
        QTRY_VERIFY(!minimap->property("visible").toBool());
        theme.setMinimapVisible(true);
        QTRY_VERIFY(minimap->property("visible").toBool());

        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }

    void windowSlidesPanelsByDraggingSashes() {
        QTemporaryDir dir;
        const QString project = dir.filePath("demo");
        QVERIFY(QDir(dir.path()).mkpath("demo/src"));
        QVERIFY(write(project + "/rolang.toml", "name = \"demo\"\nentry = \"src/main.ro\"\n"));
        QVERIFY(write(project + "/src/main.ro", "let demo := 1;\n"));
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        FakeFilePicker picker;
        Workspace workspace(&picker);
        Backend backend(&picker);
        QObject::connect(&workspace, &Workspace::fileRequested, &backend, &Backend::openPath);
        Highlighter highlighter(&theme);
        LspClient lsp(&backend, &workspace);
        Runner runner(&backend, &workspace);
        DebugClient debug(&backend, &workspace);
        TestRunner tests(&backend, &workspace);
        Refactor refactor(&backend, &workspace);
        GitClient git(&backend, &workspace);
        ProjectSearch projectSearch(&backend, &workspace);
        QSettings runConfigSettings(dir.filePath("runconfigs.ini"), QSettings::IniFormat);
        RunConfigs runConfigs(&runConfigSettings);
        TaskRunner tasks(&backend, &workspace);
        Recovery recovery(&backend, dir.filePath("recovery"));

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("workspace", &workspace);
        engine.rootContext()->setContextProperty("lsp", &lsp);
        engine.rootContext()->setContextProperty("runner", &runner);
        engine.rootContext()->setContextProperty("tests", &tests);
        engine.rootContext()->setContextProperty("debug", &debug);
        engine.rootContext()->setContextProperty("refactor", &refactor);
        engine.rootContext()->setContextProperty("git", &git);
        engine.rootContext()->setContextProperty("tasks", &tasks);
        engine.rootContext()->setContextProperty("projectSearch", &projectSearch);
        engine.rootContext()->setContextProperty("runConfigs", &runConfigs);
        engine.rootContext()->setContextProperty("recovery", &recovery);
        engine.rootContext()->setContextProperty("highlighter", &highlighter);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        workspace.openFolder(project);
        auto *projectPanel = item(window->contentItem(), "projectPanel");
        QVERIFY(projectPanel);
        QTRY_VERIFY(projectPanel->property("visible").toBool());
        QTRY_VERIFY(projectPanel->property("width").toReal() > 200);

        // Dragging the sash slides the project panel wider; a
        // double-click on the sash resets it to the default width.
        auto *sash = item(window->contentItem(), "projectSash");
        QVERIFY(sash);
        QTRY_VERIFY(sash->property("width").toReal() > 0);
        const QPoint sashPos = sash->mapToItem(window->contentItem(), QPointF(3, 100)).toPoint();
        QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, sashPos);
        QTest::mouseMove(window, sashPos + QPoint(60, 0));
        QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, sashPos + QPoint(60, 0));
        QTRY_VERIFY(projectPanel->property("width").toReal() > 300);
        const QPoint sashPos2 = sash->mapToItem(window->contentItem(), QPointF(3, 100)).toPoint();
        QTest::mouseDClick(window, Qt::LeftButton, Qt::NoModifier, sashPos2);
        QTRY_VERIFY(projectPanel->property("width").toReal() > 240
                    && projectPanel->property("width").toReal() < 285);
        // Ctrl+B toggles the panel closed and open again.
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));
        QTest::keyClick(window, Qt::Key_B, Qt::ControlModifier);
        QTRY_VERIFY(projectPanel->property("width").toReal() < 10);
        QTest::keyClick(window, Qt::Key_B, Qt::ControlModifier);
        QTRY_VERIFY(projectPanel->property("width").toReal() > 200);

        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }
};

QTEST_MAIN(RoStudioTests)
#include "rostudio_tests.moc"
