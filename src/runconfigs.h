#pragma once

#include <QObject>
#include <QSettings>
#include <QVariantList>
#include <QVariantMap>

// Named run configurations, persisted in QSettings as JSON. A configuration
// is a map with name/target/arguments/workingDirectory/environment/mainTypes
// string keys; empty target/workingDirectory mean "the usual defaults".
class RunConfigs : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList configs READ configs NOTIFY configsChanged)
    Q_PROPERTY(int activeIndex READ activeIndex NOTIFY activeChanged)

public:
    explicit RunConfigs(QSettings *settings, QObject *parent = nullptr);

    QVariantList configs() const { return m_configs; }
    int activeIndex() const { return m_active; }

    Q_INVOKABLE QVariantMap configAt(int index) const;
    Q_INVOKABLE int saveConfig(int index, const QString &name, const QString &target,
                               const QString &arguments, const QString &workingDirectory,
                               const QString &environment, const QString &mainTypes);
    Q_INVOKABLE void removeConfig(int index);
    Q_INVOKABLE void setActive(int index);

signals:
    void configsChanged();
    void activeChanged();

private:
    void persist();

    QSettings *m_settings = nullptr;
    QVariantList m_configs;
    int m_active = -1;
};
