#include "runconfigs.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace {

const char *kListKey = "runConfigs/list";
const char *kActiveKey = "runConfigs/active";

QVariantMap configMap(const QJsonObject &object) {
    QVariantMap map;
    for (const QString &key : {QStringLiteral("name"), QStringLiteral("target"),
                               QStringLiteral("arguments"), QStringLiteral("workingDirectory"),
                               QStringLiteral("environment"), QStringLiteral("mainTypes")})
        map.insert(key, object.value(key).toString());
    return map;
}

} // namespace

RunConfigs::RunConfigs(QSettings *settings, QObject *parent)
    : QObject(parent), m_settings(settings) {
    if (!m_settings)
        return;
    const QByteArray raw = m_settings->value(QLatin1String(kListKey)).toByteArray();
    const QJsonArray array = QJsonDocument::fromJson(raw).array();
    for (const QJsonValue &value : array)
        m_configs.append(configMap(value.toObject()));
    const int active = m_settings->value(QLatin1String(kActiveKey), -1).toInt();
    m_active = active >= 0 && active < m_configs.size() ? active : -1;
}

QVariantMap RunConfigs::configAt(int index) const {
    return index >= 0 && index < m_configs.size() ? m_configs.at(index).toMap() : QVariantMap{};
}

int RunConfigs::saveConfig(int index, const QString &name, const QString &target,
                           const QString &arguments, const QString &workingDirectory,
                           const QString &environment, const QString &mainTypes) {
    if (name.trimmed().isEmpty())
        return -1;
    QVariantMap config;
    config.insert(QStringLiteral("name"), name.trimmed());
    config.insert(QStringLiteral("target"), target.trimmed());
    config.insert(QStringLiteral("arguments"), arguments);
    config.insert(QStringLiteral("workingDirectory"), workingDirectory.trimmed());
    config.insert(QStringLiteral("environment"), environment);
    config.insert(QStringLiteral("mainTypes"), mainTypes.trimmed());

    if (index >= 0 && index < m_configs.size()) {
        m_configs[index] = config;
    } else {
        index = m_configs.size();
        m_configs.append(config);
    }
    m_active = index;
    persist();
    emit configsChanged();
    emit activeChanged();
    return index;
}

void RunConfigs::removeConfig(int index) {
    if (index < 0 || index >= m_configs.size())
        return;
    m_configs.removeAt(index);
    if (m_active == index)
        m_active = -1;
    else if (m_active > index)
        --m_active;
    persist();
    emit configsChanged();
    emit activeChanged();
}

void RunConfigs::setActive(int index) {
    const int next = index >= 0 && index < m_configs.size() ? index : -1;
    if (next == m_active)
        return;
    m_active = next;
    persist();
    emit activeChanged();
}

void RunConfigs::persist() {
    if (!m_settings)
        return;
    QJsonArray array;
    for (const QVariant &entry : m_configs) {
        const QVariantMap map = entry.toMap();
        QJsonObject object;
        for (auto it = map.constBegin(); it != map.constEnd(); ++it)
            object.insert(it.key(), it.value().toString());
        array.append(object);
    }
    m_settings->setValue(QLatin1String(kListKey), QJsonDocument(array).toJson(QJsonDocument::Compact));
    m_settings->setValue(QLatin1String(kActiveKey), m_active);
    m_settings->sync();
}
