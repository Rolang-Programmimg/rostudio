// rostudio — a focused, native IDE for RoLang.

#include <QCoreApplication>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeySequence>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSettings>
#include <QTextStream>
#include <QTimer>
#include <QUrl>
#include <QVariant>

#include "backend.h"
#include "cli.h"
#include "debugclient.h"
#include "gitclient.h"
#include "lspclient.h"
#if defined(Q_OS_LINUX)
#include "portalfilepicker.h"
#else
#include "nativefilepicker.h"
#endif
#include "projectsearch.h"
#include "runconfigs.h"
#include "recovery.h"
#include "refactor.h"
#include "runner.h"
#include "testrunner.h"
#include "syntaxhighlighter.h"
#include "taskrunner.h"
#include "theme.h"
#include "translator.h"
#include "workspace.h"

int main(int argc, char *argv[]) {
    if (argc > 1 && Cli::isCommand(QString::fromLocal8Bit(argv[1]))) {
        QCoreApplication app(argc, argv);
        return Cli::run(app.arguments());
    }

    QGuiApplication app(argc, argv);
    app.setApplicationName("rostudio");
    app.setOrganizationName("RoStudio");
    app.setApplicationVersion(QStringLiteral(ROSTUDIO_VERSION));

    // Matches the window to rostudio.desktop, so the compositor (Wayland app_id)
    // and the launcher pick up the installed icon. The compiled-in copy covers
    // a run from build/, and needs qt6-svg's icon engine.
    app.setDesktopFileName("rostudio");
    app.setWindowIcon(QIcon::fromTheme("rostudio", QIcon(":/rostudio.svg")));

    QQuickStyle::setStyle("Material");

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
#if defined(Q_OS_LINUX)
    PortalFilePicker picker;
#else
    NativeFilePicker picker;
#endif
    QSettings settings;
    Workspace workspace(&picker, nullptr, &settings);
    Backend backend(&picker);
    Highlighter highlighter(&theme);
    LspClient lsp(&backend, &workspace);
    Runner runner(&backend, &workspace);
    TestRunner tests(&backend, &workspace);
    DebugClient debug(&backend, &workspace);
    Refactor refactor(&backend, &workspace);
    GitClient git(&backend, &workspace);
    Recovery recovery(&backend);
    TaskRunner tasks(&backend, &workspace);
    ProjectSearch projectSearch(&backend, &workspace);
    QObject::connect(&workspace, &Workspace::fileRequested, &backend, &Backend::openPath);
    QObject::connect(&runner, &Runner::checkDiagnosticsReady, &lsp,
                     [&lsp](const QVector<LspDiagnostic> &diagnostics) {
                         lsp.setCheckerDiagnostics(diagnostics);
                     });
    QObject::connect(&refactor, &Refactor::inspectionsReady, &lsp,
                     [&lsp](const QVector<LspDiagnostic> &diagnostics) {
                         lsp.setInspectionDiagnostics(diagnostics);
                     });

    auto refreshDiagnostics = [&lsp, &backend, &highlighter] {
        highlighter.setDiagnostics(lsp.diagnosticsForPath(backend.filePath()));
    };
    QObject::connect(&lsp, &LspClient::diagnosticsChanged, &highlighter, refreshDiagnostics);
    QObject::connect(&backend, &Backend::documentChanged, &highlighter, refreshDiagnostics);
    QObject::connect(&backend, &Backend::currentIndexChanged, &highlighter, refreshDiagnostics);

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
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
    engine.rootContext()->setContextProperty("recovery", &recovery);
    engine.rootContext()->setContextProperty("tasks", &tasks);
    engine.rootContext()->setContextProperty("projectSearch", &projectSearch);
    engine.rootContext()->setContextProperty("highlighter", &highlighter);

    RunConfigs runConfigs(&settings);
    engine.rootContext()->setContextProperty("runConfigs", &runConfigs);

    theme.setSyntaxTheme(settings.value(QStringLiteral("editor/syntaxTheme"), QStringLiteral("omarchy"))
                             .toString());
    theme.setMinimapVisible(settings.value(QStringLiteral("editor/minimap"), true).toBool());
    theme.setBreadcrumbsVisible(settings.value(QStringLiteral("editor/breadcrumbs"), true).toBool());
    theme.setIndentGuides(settings.value(QStringLiteral("editor/indentGuides"), true).toBool());
    theme.setFormatOnSave(settings.value(QStringLiteral("editor/formatOnSave"), false).toBool());
    QObject::connect(&theme, &Theme::formatOnSaveChanged, &settings, [&settings, &theme] {
        settings.setValue(QStringLiteral("editor/formatOnSave"), theme.formatOnSave());
        settings.sync();
    });
    QObject::connect(&backend, &Backend::saved, &runner, [&theme, &runner] {
        if (theme.formatOnSave() && !runner.running())
            runner.formatDocument();
    });
    QObject::connect(&theme, &Theme::minimapVisibleChanged, &settings, [&settings, &theme] {
        settings.setValue(QStringLiteral("editor/minimap"), theme.minimapVisible());
        settings.sync();
    });
    QObject::connect(&theme, &Theme::breadcrumbsVisibleChanged, &settings, [&settings, &theme] {
        settings.setValue(QStringLiteral("editor/breadcrumbs"), theme.breadcrumbsVisible());
        settings.sync();
    });
    QObject::connect(&theme, &Theme::indentGuidesChanged, &settings, [&settings, &theme] {
        settings.setValue(QStringLiteral("editor/indentGuides"), theme.indentGuides());
        settings.sync();
    });
    QObject::connect(&theme, &Theme::syntaxThemeChanged, &settings, [&settings, &theme] {
        settings.setValue(QStringLiteral("editor/syntaxTheme"), theme.syntaxTheme());
        settings.sync();
    });

    // Persist on change, not only on a clean exit: a snapshot manager or a
    // crash should still leave the last workspace recoverable.
    auto saveSession = [&backend, &workspace, &settings] {
        settings.setValue(QStringLiteral("session/project"), workspace.rootPath());
        settings.setValue(QStringLiteral("session/files"), backend.openPaths());
        settings.setValue(QStringLiteral("session/current"), backend.filePath());
        settings.sync();
    };
    QObject::connect(&workspace, &Workspace::projectChanged, &app, saveSession);
    QObject::connect(&backend, &Backend::documentChanged, &app, saveSession);
    QObject::connect(&backend, &Backend::currentIndexChanged, &app, saveSession);
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &app, saveSession);
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &recovery, &Recovery::capture);

    // `rostudio file.ro` opens the file before the window appears, so it is
    // there on the first frame instead of popping in after the welcome state.
    // Without arguments, the last project and its named files come back.
    const QStringList arguments = app.arguments();
    const bool openCommand = arguments.size() > 1 && arguments.at(1) == "open";
    const bool jsonOutput = openCommand && arguments.contains("--json");
    int initialLine = 0;
    bool projectSet = false;
    bool hadArgument = false;
    for (int i = 1; i < arguments.size(); ++i) {
        const QString argument = arguments.at(i);
        if (argument == QLatin1String("open") || argument == QLatin1String("--json"))
            continue;
        if (argument == QLatin1String("--line")) {
            if (i + 1 < arguments.size())
                initialLine = arguments.at(++i).toInt();
            continue;
        }
        if (argument.startsWith('-'))
            continue;
        const QFileInfo target(argument);
        if (target.isDir()) {
            if (!projectSet) {
                workspace.openFolder(target.absoluteFilePath());
                projectSet = true;
                hadArgument = true;
            }
        } else if (target.isFile()) {
            if (!projectSet) {
                workspace.openForFile(target.absoluteFilePath());
                projectSet = true;
                hadArgument = true;
            }
            backend.openPath(target.absoluteFilePath());
        }
    }

    if (!hadArgument) {
        const QString root = settings.value(QStringLiteral("session/project")).toString();
        if (!root.isEmpty() && QFileInfo(root).isDir())
            workspace.openFolder(root);
        const QStringList files = settings.value(QStringLiteral("session/files")).toStringList();
        for (const QString &file : files)
            if (QFileInfo(file).isFile())
                backend.openPath(file);
        const QString current = settings.value(QStringLiteral("session/current")).toString();
        if (!current.isEmpty()) {
            const int index = backend.indexOfPath(current);
            if (index >= 0)
                backend.activate(index);
        }
    }


    if (openCommand && jsonOutput) {
        QJsonObject opened;
        opened.insert(QStringLiteral("opened"), true);
        if (!backend.filePath().isEmpty())
            opened.insert(QStringLiteral("file"), backend.filePath());
        if (!workspace.rootPath().isEmpty())
            opened.insert(QStringLiteral("project"), workspace.rootPath());
        if (initialLine > 0)
            opened.insert(QStringLiteral("line"), initialLine);
        QTextStream out(stdout);
        out << QJsonDocument(opened).toJson(QJsonDocument::Compact) << '\n';
        out.flush();
    }

    auto ensureLsp = [&lsp] {
        if (!lsp.isRunning() && lsp.status() != QLatin1String("error"))
            lsp.start();
    };
    QObject::connect(&workspace, &Workspace::projectChanged, &lsp, ensureLsp);
    QObject::connect(&backend, &Backend::documentOpened, &lsp, ensureLsp);
    if (workspace.hasFolder() || backend.hasFile())
        ensureLsp();

    refreshDiagnostics();
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    if (initialLine > 0) {
        if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst())) {
            if (auto *editor = window->findChild<QObject *>(QStringLiteral("codeEditor"))) {
                QTimer::singleShot(0, editor, [editor, initialLine] {
                    QMetaObject::invokeMethod(editor, "goToLine", Q_ARG(QVariant, initialLine));
                });
            }
        }
    }

    // `omarchy agent look app` runs the app offscreen with these set, to see
    // the window without a display: size it to OMARCHY_LOOK_SIZE when given,
    // press the keys in OMARCHY_LOOK_KEYS through the window's Shortcuts,
    // save it once it has settled, and quit.
    if (const QString shot = qEnvironmentVariable("OMARCHY_LOOK_SCREENSHOT"); !shot.isEmpty()) {
        const QStringList size = qEnvironmentVariable("OMARCHY_LOOK_SIZE").split('x');
        if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()); window && size.size() == 2)
            window->resize(size[0].toInt(), size[1].toInt());
        const QStringList keys = qEnvironmentVariable("OMARCHY_LOOK_KEYS").split(' ', Qt::SkipEmptyParts);
        for (int i = 0; i < keys.size(); ++i) {
            QTimer::singleShot(800 + i * 300, &app, [&engine, key = QKeySequence(keys[i])] {
                for (QObject *shortcut : engine.rootObjects().constFirst()->findChildren<QObject *>()) {
                    if (qstrcmp(shortcut->metaObject()->className(), "QQuickShortcut") == 0
                        && shortcut->property("enabled").toBool()
                        && QKeySequence(shortcut->property("sequence").toString()) == key) {
                        QMetaObject::invokeMethod(shortcut, "activated");
                        break;
                    }
                }
            });
        }
        const int delay = qEnvironmentVariableIsSet("OMARCHY_LOOK_DELAY_MS") ? qEnvironmentVariableIntValue("OMARCHY_LOOK_DELAY_MS") : 1500;
        QTimer::singleShot(800 + keys.size() * 300 + delay, &app, [&engine, shot] {
            if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()))
                window->grabWindow().save(shot);
            QCoreApplication::quit();
        });
    }

    return app.exec();
}
