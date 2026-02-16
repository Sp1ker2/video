#include "ConfigManager.h"

#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QDebug>
#include <QMap>

ConfigManager& ConfigManager::instance()
{
    static ConfigManager inst;
    return inst;
}

ConfigManager::ConfigManager(QObject *parent)
    : QObject(parent)
{
    m_configDir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + "/zvuk";
    QDir().mkpath(m_configDir);
    QDir().mkpath(recordingsDir());
    load();
}

QString ConfigManager::configDir() const
{
    return m_configDir;
}

QString ConfigManager::recordingsDir() const
{
    return QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + "/zvuk";
}

QString ConfigManager::configFilePath() const
{
    return m_configDir + "/config.json";
}

void ConfigManager::load()
{
    QFile file(configFilePath());
    if (file.open(QIODevice::ReadOnly)) {
        QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
        file.close();
        if (doc.isObject()) {
            m_data = doc.object();
        }
    }
    qDebug() << "[Recorder] Config loaded from" << configFilePath();
}

void ConfigManager::save()
{
    QFile file(configFilePath());
    if (file.open(QIODevice::WriteOnly)) {
        QJsonDocument doc(m_data);
        file.write(doc.toJson(QJsonDocument::Indented));
        file.close();
    }
    qDebug() << "[Recorder] Config saved to" << configFilePath();
}

// Auth getters/setters
QString ConfigManager::username() const { return m_data.value("username").toString(); }
void ConfigManager::setUsername(const QString &val) { m_data["username"] = val; }

QString ConfigManager::room() const { return m_data.value("room").toString(); }
void ConfigManager::setRoom(const QString &val) { m_data["room"] = val; }

QString ConfigManager::passwordHash() const { return m_data.value("password_hash").toString(); }
void ConfigManager::setPasswordHash(const QString &val) { m_data["password_hash"] = val; }

QString ConfigManager::sessionToken() const { return m_data.value("session_token").toString(); }
void ConfigManager::setSessionToken(const QString &val) { m_data["session_token"] = val; }

// Wasabi S3 — read from nested "wasabi" object, fall back to flat keys
QString ConfigManager::wasabiBucket() const
{
    QJsonObject w = m_data.value("wasabi").toObject();
    if (w.contains("bucket")) return w.value("bucket").toString();
    return m_data.value("wasabi_bucket").toString("berd22");
}

QString ConfigManager::wasabiEndpoint() const
{
    QJsonObject w = m_data.value("wasabi").toObject();
    if (w.contains("endpoint")) {
        QString ep = w.value("endpoint").toString();
        ep.remove("https://").remove("http://");
        return ep;
    }
    return m_data.value("wasabi_endpoint").toString("s3.ca-central-1.wasabisys.com");
}

QString ConfigManager::wasabiRegion() const
{
    QJsonObject w = m_data.value("wasabi").toObject();
    if (w.contains("region")) return w.value("region").toString();
    return m_data.value("wasabi_region").toString("ca-central-1");
}

QString ConfigManager::wasabiAccessKey() const
{
    QJsonObject w = m_data.value("wasabi").toObject();
    if (w.contains("access_key")) return w.value("access_key").toString();
    return m_data.value("wasabi_access_key").toString();
}

void ConfigManager::setWasabiAccessKey(const QString &val)
{
    QJsonObject w = m_data.value("wasabi").toObject();
    w["access_key"] = val;
    m_data["wasabi"] = w;
}

QString ConfigManager::wasabiSecretKey() const
{
    QJsonObject w = m_data.value("wasabi").toObject();
    if (w.contains("secret_key")) return w.value("secret_key").toString();
    return m_data.value("wasabi_secret_key").toString();
}

void ConfigManager::setWasabiSecretKey(const QString &val)
{
    QJsonObject w = m_data.value("wasabi").toObject();
    w["secret_key"] = val;
    m_data["wasabi"] = w;
}

QString ConfigManager::roomShort() const
{
    QString r = room();

    // Map known Cyrillic room names to English
    static const QMap<QString, QString> roomMap = {
        {"ВИНН 1", "vinn1"}, {"ВИНН 2", "vinn2"}, {"БОРЦЫ", "borcy"},
        {"КИЕВ РЕКТОРАТ", "kiev"}, {"ЗП 1", "zp1"}, {"ЗП 2", "zp2"},
        {"АЗОВ 1", "azov1"}, {"АЗОВ 2", "azov2"}, {"ТОКИО", "tokio"},
        {"БЕРДЯНСК 1", "berd1"}, {"БЕРДЯНСК 2", "berd2"}, {"ЯРЫЙ", "yaryj"},
        {"ТК РЕКТОРАТ", "tk_rekt"}, {"ГАЗОН", "gazon"}
    };

    if (roomMap.contains(r)) return roomMap[r];

    // Already English or unknown - sanitize
    r = r.left(20).trimmed().replace(' ', '_');
    return r.isEmpty() ? "default" : r;
}
