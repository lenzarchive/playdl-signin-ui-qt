#include "browserlogin.h"

#include <QDir>
#include <QFileInfo>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QStandardPaths>
#include <QTcpServer>
#include <QWebSocket>

static QString findBrowser() {
    auto custom = qEnvironmentVariable("MCPELAUNCHER_BROWSER");
    if (!custom.isEmpty() && QFileInfo::exists(custom))
        return custom;
    const QStringList roots = {qEnvironmentVariable("ProgramFiles"), qEnvironmentVariable("ProgramFiles(x86)"), qEnvironmentVariable("LOCALAPPDATA")};
    const QStringList relative = {"Google/Chrome/Application/chrome.exe", "Microsoft/Edge/Application/msedge.exe", "BraveSoftware/Brave-Browser/Application/brave.exe"};
    for (const auto& relativePath : relative) {
        for (const auto& root : roots) {
            if (root.isEmpty())
                continue;
            auto file = QDir(root).filePath(relativePath);
            if (QFileInfo::exists(file))
                return file;
        }
    }
    return {};
}

BrowserLogin::BrowserLogin(QObject* parent) : QObject(parent) {
    nam = new QNetworkAccessManager(this);
    connect(&timer, &QTimer::timeout, this, &BrowserLogin::poll);
}

BrowserLogin::~BrowserLogin() {
    timer.stop();
    if (process && process->state() != QProcess::NotRunning) {
        process->kill();
        process->waitForFinished(1000);
    }
}

void BrowserLogin::cancel() {
    timer.stop();
    done = true;
    if (socket) {
        socket->disconnect(this);
        if (socket->state() == QAbstractSocket::ConnectedState)
            socket->sendTextMessage(R"({"id":2,"method":"Browser.close"})");
        socket->deleteLater();
        socket = nullptr;
    }
    if (process && process->state() != QProcess::NotRunning)
        process->terminate();
}

void BrowserLogin::start(const QUrl& url) {
    cancel();
    done = false;
    fetching = false;
    baselineSet = false;
    stale.clear();
    ticks = 0;
    auto exe = findBrowser();
    if (exe.isEmpty()) {
        emit failed(tr("No Chrome, Edge or Brave found. Use the manual login."));
        return;
    }
    QTcpServer probe;
    if (!probe.listen(QHostAddress::LocalHost, 0)) {
        emit failed(tr("Could not reserve a local port."));
        return;
    }
    port = probe.serverPort();
    probe.close();
    auto profile = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/signin-profile";
    QDir().mkpath(profile);
    delete process;
    process = new QProcess(this);
    process->start(exe, {"--remote-debugging-port=" + QString::number(port), "--user-data-dir=" + QDir::toNativeSeparators(profile), "--no-first-run", "--no-default-browser-check", url.toString()});
    timer.start(1000);
}

void BrowserLogin::poll() {
    if (done)
        return;
    if (++ticks > 900) {
        cancel();
        emit failed(tr("Timed out waiting for the login."));
        return;
    }
    if (socket) {
        if (socket->state() == QAbstractSocket::ConnectedState)
            socket->sendTextMessage(R"({"id":1,"method":"Storage.getCookies"})");
        return;
    }
    if (fetching)
        return;
    fetching = true;
    auto reply = nam->get(QNetworkRequest(QUrl(QString("http://127.0.0.1:%1/json/version").arg(port))));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        fetching = false;
        if (done || socket || reply->error() != QNetworkReply::NoError)
            return;
        auto url = QUrl(QJsonDocument::fromJson(reply->readAll()).object().value("webSocketDebuggerUrl").toString());
        if (url.isValid() && url.scheme() == "ws" && url.host() == "127.0.0.1" && url.port() == port)
            connectSocket(url);
    });
}

void BrowserLogin::connectSocket(const QUrl& url) {
    socket = new QWebSocket(QString(), QWebSocketProtocol::VersionLatest, this);
    connect(socket, &QWebSocket::textMessageReceived, this, &BrowserLogin::onMessage);
    connect(socket, &QWebSocket::disconnected, this, [this]() {
        if (done)
            return;
        timer.stop();
        done = true;
        emit failed(tr("The browser was closed before the login finished."));
    });
    socket->open(url);
}

void BrowserLogin::onMessage(const QString& message) {
    if (done)
        return;
    auto object = QJsonDocument::fromJson(message.toUtf8()).object();
    if (object.value("id").toInt() != 1)
        return;
    QString token, userId;
    for (const auto& value : object.value("result").toObject().value("cookies").toArray()) {
        auto cookie = value.toObject();
        if (!cookie.value("domain").toString().endsWith("google.com"))
            continue;
        auto name = cookie.value("name").toString();
        if (name == "oauth_token")
            token = cookie.value("value").toString();
        else if (name == "user_id")
            userId = cookie.value("value").toString();
    }
    if (!baselineSet) {
        baselineSet = true;
        stale = token;
        return;
    }
    if (token.isEmpty() || token == stale)
        return;
    timer.stop();
    done = true;
    socket->sendTextMessage(R"({"id":2,"method":"Browser.close"})");
    emit succeeded(token, userId);
}
