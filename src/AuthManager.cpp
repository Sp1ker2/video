#include "AuthManager.h"
#include "ConfigManager.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QCryptographicHash>
#include <QDebug>

AuthManager::AuthManager(QObject *parent)
    : QObject(parent)
    , m_nam(new QNetworkAccessManager(this))
{
    connect(m_nam, &QNetworkAccessManager::finished, this, &AuthManager::onLoginReply);
}

void AuthManager::login(const QString &username, const QString &password, const QString &room)
{
    QJsonObject body;
    body["username"] = username;
    body["password"] = password;
    body["room"] = room;

    QUrl url(m_serverUrl + "/api/auth");
    QNetworkRequest request{url};
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");

    QJsonDocument doc(body);
    m_nam->post(request, doc.toJson(QJsonDocument::Compact));

    // Save credentials
    ConfigManager &cfg = ConfigManager::instance();
    cfg.setUsername(username);
    cfg.setRoom(room);
    QString hash = QString(QCryptographicHash::hash(password.toUtf8(), QCryptographicHash::Sha256).toHex());
    cfg.setPasswordHash(hash);
    cfg.save();

    qDebug() << "[Recorder] Login request sent for user:" << username << "room:" << room;
}

bool AuthManager::isLoggedIn() const
{
    return m_loggedIn;
}

void AuthManager::onLoginReply(QNetworkReply *reply)
{
    if (reply->error() != QNetworkReply::NoError) {
        QString errMsg = reply->errorString();
        qDebug() << "[Recorder] Login failed:" << errMsg;
        m_loggedIn = false;
        emit loginFailed(errMsg);
        reply->deleteLater();
        return;
    }

    QByteArray data = reply->readAll();
    QJsonDocument doc = QJsonDocument::fromJson(data);
    QJsonObject obj = doc.object();

    // Check for error response: {"success":false,"error":"..."}
    if (obj.contains("success") && !obj.value("success").toBool()) {
        QString errMsg = obj.value("error").toString("Unknown error");
        qDebug() << "[Recorder] Login rejected:" << errMsg;
        m_loggedIn = false;
        emit loginFailed(errMsg);
        reply->deleteLater();
        return;
    }

    QString token = obj.value("session_token").toString();
    if (token.isEmpty()) {
        token = obj.value("token").toString();
    }

    // Check for wasabi credentials in response
    if (obj.contains("wasabi_access_key")) {
        ConfigManager::instance().setWasabiAccessKey(obj.value("wasabi_access_key").toString());
    }
    if (obj.contains("wasabi_secret_key")) {
        ConfigManager::instance().setWasabiSecretKey(obj.value("wasabi_secret_key").toString());
    }

    ConfigManager::instance().setSessionToken(token);
    ConfigManager::instance().save();

    m_loggedIn = true;
    qDebug() << "[Recorder] Login successful";
    emit loginSuccess(token);

    reply->deleteLater();
}
