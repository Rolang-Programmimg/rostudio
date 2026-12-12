#pragma once

#include <QColor>
#include <QFileSystemWatcher>
#include <QHash>
#include <QLocalSocket>
#include <QObject>
#include <QProcess>
#include <QTimer>
#include <QVariantMap>

// Follows the Omarchy theme live: its whole palette, whether it is light or
// dark, and Hyprland's window rounding as radius.
class Theme : public QObject {
    Q_OBJECT
    Q_PROPERTY(QColor accent READ accent NOTIFY changed)
    Q_PROPERTY(QColor accentForeground READ accentForeground NOTIFY changed)
    Q_PROPERTY(QColor background READ background NOTIFY changed)
    Q_PROPERTY(QColor foreground READ foreground NOTIFY changed)
    Q_PROPERTY(QVariantMap colors READ colors NOTIFY changed)
    Q_PROPERTY(bool light READ light NOTIFY changed)
    Q_PROPERTY(int radius READ radius NOTIFY changed)
    Q_PROPERTY(QString syntaxTheme READ syntaxTheme NOTIFY syntaxThemeChanged)
    Q_PROPERTY(bool minimapVisible READ minimapVisible NOTIFY minimapVisibleChanged)
    Q_PROPERTY(bool breadcrumbsVisible READ breadcrumbsVisible NOTIFY breadcrumbsVisibleChanged)
    Q_PROPERTY(bool indentGuides READ indentGuides NOTIFY indentGuidesChanged)
    Q_PROPERTY(bool formatOnSave READ formatOnSave NOTIFY formatOnSaveChanged)

public:
    // Tests pass a temp directory, a fake hyprctl, and their own event socket.
    explicit Theme(const QString &currentDirectory = {}, QObject *parent = nullptr, const QString &hyprctl = {},
                   const QString &hyprlandEvents = {});
    ~Theme() override;

    QColor accent() const { return color("accent"); }
    QColor accentForeground() const;
    QColor background() const { return color("background"); }
    QColor foreground() const { return color("foreground"); }
    QVariantMap colors() const;
    bool light() const { return m_light; }
    int radius() const { return m_radius; }
    QString syntaxTheme() const { return m_syntaxTheme; }
    Q_INVOKABLE void setSyntaxTheme(const QString &name);
    Q_INVOKABLE QStringList syntaxThemes() const;
    bool minimapVisible() const { return m_minimapVisible; }
    Q_INVOKABLE void setMinimapVisible(bool visible);
    bool breadcrumbsVisible() const { return m_breadcrumbsVisible; }
    Q_INVOKABLE void setBreadcrumbsVisible(bool visible);
    bool indentGuides() const { return m_indentGuides; }
    bool formatOnSave() const { return m_formatOnSave; }
    Q_INVOKABLE void setFormatOnSave(bool format);
    Q_INVOKABLE void setIndentGuides(bool guides);

    struct Palette {
        QHash<QString, QColor> colors;
        bool light = false;
    };
    static Palette readThemeColors(const QString &path);

signals:
    void changed();
    void syntaxThemeChanged();
    void minimapVisibleChanged();
    void breadcrumbsVisibleChanged();
    void indentGuidesChanged();
    void formatOnSaveChanged();

private:
    QColor color(const QString &key) const;
    void reload();
    void refreshRounding();

    QString m_directory;
    QString m_syntaxTheme = QStringLiteral("omarchy");
    bool m_minimapVisible = true;
    bool m_breadcrumbsVisible = true;
    bool m_indentGuides = true;
    bool m_formatOnSave = false;
    QHash<QString, QColor> m_colors;
    bool m_light = false;
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
    QString m_hyprctl;
    int m_radius = 0;
    bool m_roundingAgain = false;
    QProcess m_roundingProcess;
    QTimer m_roundingTimeout;
    QLocalSocket m_events;
    QTimer m_reconnect;
};
