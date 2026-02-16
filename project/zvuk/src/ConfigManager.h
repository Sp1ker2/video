#ifndef CONFIGMANAGER_H
#define CONFIGMANAGER_H

#include <QObject>
#include <QString>
#include <QJsonObject>

class ConfigManager : public QObject
{
    Q_OBJECT

public:
    static ConfigManager& instance();

    QString configDir() const;
    QString recordingsDir() const;
    QString configFilePath() const;

    // Auth
    QString username() const;
    void setUsername(const QString &val);

    QString room() const;
    void setRoom(const QString &val);

    QString passwordHash() const;
    void setPasswordHash(const QString &val);

    QString sessionToken() const;
    void setSessionToken(const QString &val);

    // Wasabi S3
    QString wasabiBucket() const;
    QString wasabiEndpoint() const;
    QString wasabiRegion() const;
    QString wasabiAccessKey() const;
    void setWasabiAccessKey(const QString &val);
    QString wasabiSecretKey() const;
    void setWasabiSecretKey(const QString &val);

    // Room short name for S3 path
    QString roomShort() const;

    void load();
    void save();

private:
    explicit ConfigManager(QObject *parent = nullptr);
    QJsonObject m_data;
    QString m_configDir;
};

#endif // CONFIGMANAGER_H
