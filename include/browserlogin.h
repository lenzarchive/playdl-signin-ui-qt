#ifndef BROWSERLOGIN_H
#define BROWSERLOGIN_H

#include <QObject>
#include <QString>
#include <QTimer>
#include <QUrl>

class QProcess;
class QWebSocket;
class QNetworkAccessManager;

class BrowserLogin : public QObject {
    Q_OBJECT
public:
    explicit BrowserLogin(QObject* parent = nullptr);
    ~BrowserLogin() override;
    void start(const QUrl& url);
    void cancel();

signals:
    void succeeded(const QString& token, const QString& userId);
    void failed(const QString& reason);

private:
    void poll();
    void connectSocket(const QUrl& url);
    void onMessage(const QString& message);

    QProcess* process = nullptr;
    QWebSocket* socket = nullptr;
    QNetworkAccessManager* nam = nullptr;
    QTimer timer;
    int port = 0;
    int ticks = 0;
    bool done = false;
    bool fetching = false;
    bool baselineSet = false;
    QString stale;
};

#endif
