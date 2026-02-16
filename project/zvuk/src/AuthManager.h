#ifndef AUTHMANAGER_H
#define AUTHMANAGER_H

#include <QObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>

class AuthManager : public QObject
{
    Q_OBJECT

public:
    explicit AuthManager(QObject *parent = nullptr);

    void login(const QString &username, const QString &password, const QString &room);
    bool isLoggedIn() const;

signals:
    void loginSuccess(const QString &sessionToken);
    void loginFailed(const QString &errorMessage);

private slots:
    void onLoginReply(QNetworkReply *reply);

private:
    QNetworkAccessManager *m_nam;
    bool m_loggedIn = false;
    QString m_serverUrl = "http://185.234.247.210:1111";
};

#endif // AUTHMANAGER_H
