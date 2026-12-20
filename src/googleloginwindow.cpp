#include <googleloginwindow.h>
#include <QDebug>
#include <QFile>
#include <QStackedLayout>
#include <QVBoxLayout>
#include <QLineEdit>
#ifndef WITHOUT_WEBENGINE
#include <QWebEngineView>
#include <QWebEngineScript>
#include <QWebEngineScriptCollection>
#include <QWebEngineCookieStore>
#include <QWebEngineProfile>
#include <QWebChannel>
#include <QWebEngineCertificateError>
#endif
#include <QLabel>
#include <QMessageBox>
#include <QDesktopServices>
#include <QPushButton>
#include <QFocusEvent>
#include <QStyle>

#include "materialbusyindicator.h"
#ifdef WITHOUT_WEBENGINE
#include "browserlogin.h"
#endif

const char* const GoogleLoginWindow::DEFAULT_URL = "https://accounts.google.com/embedded/setup/v2/android?source=com.android.settings&xoauth_display_name=Android%20Phone&canFrp=1&canSk=1&lang=en&langCountry=en_us&hl=en-US&cc=us";

static bool ReadEnvFlag(const char* name, bool def = false) {
    auto val = getenv(name);
    if(!val) {
        return def;
    }
    std::string sval = val;
    return sval == "true" || sval == "1" || sval == "on";
}

class MLineEdit : public QLineEdit {
    virtual void focusInEvent(QFocusEvent* ev) override {
        QLineEdit::focusInEvent(ev);
        auto reason = ev->reason();
        switch(reason) {
        case Qt::FocusReason::TabFocusReason:
        case Qt::FocusReason::BacktabFocusReason:
            this->setProperty("class", "visibleFocus");
            this->style()->unpolish(this);
            this->style()->polish(this);
            this->update();
            break;
        default:
            this->setProperty("class", "");
            this->style()->unpolish(this);
            this->style()->polish(this);
            this->update();
            break;
        }
    }

    virtual void focusOutEvent(QFocusEvent* ev) override {
        QLineEdit::focusOutEvent(ev);
        this->setProperty("class", "");
        this->style()->unpolish(this);
        this->style()->polish(this);
        this->update();
    }
public:
    using QLineEdit::QLineEdit;
};

class MPushButton : public QPushButton {
    virtual void focusInEvent(QFocusEvent* ev) override {
        QPushButton::focusInEvent(ev);
        auto reason = ev->reason();
        switch(reason) {
        case Qt::FocusReason::TabFocusReason:
        case Qt::FocusReason::BacktabFocusReason:
            this->setProperty("class", "visibleFocus");
            this->style()->unpolish(this);
            this->style()->polish(this);
            this->update();
            break;
        default:
            this->setProperty("class", "");
            this->style()->unpolish(this);
            this->style()->polish(this);
            this->update();
            break;
        }
    }

    virtual void focusOutEvent(QFocusEvent* ev) override {
        QPushButton::focusOutEvent(ev);
        this->setProperty("class", "");
        this->style()->unpolish(this);
        this->style()->polish(this);
        this->update();
    }
public:
    using QPushButton::QPushButton;
};



GoogleLoginWindow::GoogleLoginWindow(QWidget *parent) : QDialog(parent) {
    setWindowFlag(Qt::Dialog);
    setWindowTitle("Google Sign-In");
    resize(480, 640);

    setStyleSheet(R"(
* {
    color: white;
    background-color: #333333;
    border: none
}

QLabel {
    text-align: bottom
}

QPushButton {
    font-size: 12pt;
    color: white;
    background-color: #1e1e1e;
    border-radius: 4px;
    border: 2px solid #555;
    min-height: 40px;
}

QPushButton::hover {
    border: 2px solid #666;
    border-radius: 4px;
}

QPushButton::pressed {
    border: 2px solid #888;
    border-radius: 4px;
    background-color: #333;
}

QLineEdit {
    background-color: #1e1e1e;
    border-radius: 4px;
    border: 2px solid #555;
    min-height: 35px;
}

QLineEdit::hover {
    border: 2px solid #666;
    border-radius: 4px;
}

.visibleFocus {
    border: 2px solid green;
    border-radius: 4px;
    background-color: #1e1e1e;
}


)");
    stacked = new QStackedLayout(this);

    loadingIndicatorCtr = new QWidget(this);
    QVBoxLayout* layout = new QVBoxLayout(loadingIndicatorCtr);
    MaterialBusyIndicator* loadingIndicator = new MaterialBusyIndicator(loadingIndicatorCtr);
    loadingIndicator->setFixedSize(48, 48);
    auto manualLogin = new MPushButton("Manual login", this);
    connect(manualLogin, &MPushButton::clicked, this, [this]() {
        this->stacked->setCurrentWidget(this->manualLoginPage);
    });
    layout->addWidget(manualLogin);
    layout->addWidget(loadingIndicator, 0, Qt::AlignCenter);
    stacked->addWidget(loadingIndicatorCtr);
    
    {
        manualLoginPage = new QWidget(this);
        QVBoxLayout *layout = new QVBoxLayout(manualLoginPage);
        auto label = new QLabel(tr("You can use the debugging tools of your Firefox or Chromium to login manually.\nOpen %1 in your Webbrowser").arg(DEFAULT_URL), this);
        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        label->setWordWrap(true);
        layout->addWidget(label);
        layout->setStretchFactor(label, 0);
        auto openBrowser = new MPushButton(tr("Open login page in browser"), this);
        connect(openBrowser, &MPushButton::clicked, this, []() {
            QDesktopServices::openUrl(QUrl(GoogleLoginWindow::DEFAULT_URL));
        });
        layout->addWidget(openBrowser);
#ifdef WITHOUT_WEBENGINE
        auto autoStatus = new QLabel(this);
        autoStatus->setWordWrap(true);
        auto autoLogin = new MPushButton(tr("Login automatically with browser"), this);
        auto browserLogin = new BrowserLogin(this);
        connect(autoLogin, &MPushButton::clicked, this, [=]() {
            autoStatus->setText(tr("Waiting for the Google login in the browser..."));
            browserLogin->start(QUrl(DEFAULT_URL));
        });
        connect(browserLogin, &BrowserLogin::succeeded, this, [=](const QString& token, const QString& userId) {
            pAccountToken = token;
            pAccountUserId = userId;
            autoStatus->clear();
            stacked->setCurrentWidget(encryptPage);
            raise();
            activateWindow();
        });
        connect(browserLogin, &BrowserLogin::failed, this, [=](const QString& reason) {
            autoStatus->setText(reason);
        });
        layout->addWidget(autoLogin);
        layout->addWidget(autoStatus);
#endif
        label = new QLabel(tr("email used during login (optional)"), this);
        layout->addWidget(label);
        layout->setStretchFactor(label, 0);
        auto emailField = new MLineEdit(this);
        layout->addWidget(emailField);
        layout->addWidget(new QLabel(tr("Value of \"oauth_token\" Cookie after login"), this));
        auto oauthTokenField = new MLineEdit(this);
        layout->addWidget(oauthTokenField);
        label = new QLabel(tr("Value of \"user_id\" Cookie after login"), this);
        layout->addWidget(label);
        layout->setStretchFactor(label, 0);
        auto userIdField = new MLineEdit(this);
        layout->addWidget(userIdField);
        layout->addStretch(1);
        layout->addWidget(new QWidget(this));
        layout->addStretch(0);
        auto login = new MPushButton("Login");
        connect(login, &MPushButton::clicked, this, [=]() {
            auto token = oauthTokenField->text().trimmed();
            if (token.isEmpty()) {
                QMessageBox::warning(this, tr("Login"), tr("The oauth_token cookie value is required."));
                return;
            }
            pAccountToken = token;
            pAccountUserId = userIdField->text().trimmed();
            setAccountIdentifier(emailField->text().trimmed());
            stacked->setCurrentWidget(encryptPage);
        });
        layout->addWidget(login);
        stacked->addWidget(manualLoginPage);
    }

    {
        encryptPage = new QWidget(this);
        QVBoxLayout *layout = new QVBoxLayout(encryptPage);
        auto label = new QLabel(tr("Please provide a password to encrypt your Google Credentials, leave blank if you don't want to provide this password every time you open the Launcher then this launcher generates a password and saves it in the config"), this);
        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        label->setWordWrap(true);
        layout->addWidget(label);
        layout->setStretchFactor(label, 0);
        layout->addWidget(new QLabel("Password", this));
        auto pwdField = new MLineEdit(this);
        pwdField->setEchoMode(MLineEdit::Password);
        layout->addWidget(pwdField);
        layout->addStretch(1);
        layout->addWidget(new QWidget(this));
        layout->addStretch(0);
        auto login = new MPushButton(tr("Save and complete Login"));
        connect(login, &MPushButton::clicked, this, [=]() {
            pEncryptToken = pwdField->text();
            accept();
        });
        layout->addWidget(login);
        stacked->addWidget(encryptPage);
    }

#ifndef WITHOUT_WEBENGINE
    if(ReadEnvFlag("USE_WEBENGINE", true)) {
        {
            auto label = new QLabel(tr("Failed to load the <a href=\"%1\">Google login Page</a>, please check your Internet connection.").arg(GoogleLoginWindow::DEFAULT_URL), this);
            label->setWordWrap(true);
            connect(label, &QLabel::linkActivated, this, [](QString link) {
                QDesktopServices::openUrl(QUrl(link));
            });
            failedLoadingPage = new QWidget(this);
            QVBoxLayout *layout = new QVBoxLayout(failedLoadingPage);
            layout->addWidget(label);
            auto tryagain = new MPushButton("Try again", this);
            connect(tryagain, &MPushButton::clicked, this, [this]() {
                this->stacked->setCurrentWidget(this->loadingIndicatorCtr);
                this->webView->setUrl(QUrl(GoogleLoginWindow::DEFAULT_URL));
            });
            layout->addWidget(tryagain);
            auto manualLogin = new MPushButton("Manual login", this);
            connect(manualLogin, &MPushButton::clicked, this, [this]() {
                this->stacked->setCurrentWidget(this->manualLoginPage);
            });
            layout->addWidget(manualLogin);
            stacked->addWidget(failedLoadingPage);
        }
        {
            auto label = new QLabel(tr("Warning this Launcher ( qtwebengine ) cannot verify the certificate of the <a href=\"%1\">Google login Page</a>.<br/>It is insecure to connect and providing credentials to a possible hijacked login page.<br/>Otherwise your certificate store may be outdated or incompatible with this Launcher release.").arg(GoogleLoginWindow::DEFAULT_URL), this);
            label->setWordWrap(true);
            label->setStyleSheet("color: blue; background-color: yellow");
            connect(label, &QLabel::linkActivated, this, [](QString link) {
                QDesktopServices::openUrl(QUrl(link));
            });
            certErrorPage = new QWidget(this);
            QVBoxLayout *layout = new QVBoxLayout(certErrorPage);
            layout->addWidget(label);
            auto ignoreCert = new MPushButton(tr("Go ahead and ignore this error at your own risk"));
            connect(ignoreCert, &MPushButton::clicked, this, [this]() {
                this->certificateError = false;
                this->ignoreCertificateError = true;
                this->stacked->setCurrentWidget(this->loadingIndicatorCtr);
                this->webView->setUrl(QUrl(GoogleLoginWindow::DEFAULT_URL));
            });
            layout->addWidget(ignoreCert);
            auto manualLogin = new MPushButton("Manual login", this);
            connect(manualLogin, &MPushButton::clicked, this, [this]() {
                this->stacked->setCurrentWidget(this->manualLoginPage);
            });
            layout->addWidget(manualLogin);
            stacked->addWidget(certErrorPage);
        }
        {
            webviewPage = new QWidget(this);
            QVBoxLayout *layout = new QVBoxLayout(webviewPage);
            webView = new QWebEngineView(this);
            auto label = new QLabel(tr("Information about Security: This Launcher is not Google Play Certified and never will be supported by Google. This Launcher stores your Google Play access token accessible to any Program on your disk if you don't provide your own password on every start of the app"), this);
            label->setWordWrap(true);
            layout->addWidget(label);
            layout->setStretchFactor(label, 0);
            auto manualLogin = new MPushButton("Manual login", this);
            connect(manualLogin, &MPushButton::clicked, this, [this]() {
                this->stacked->setCurrentWidget(this->manualLoginPage);
            });
            layout->addWidget(manualLogin);
            layout->addWidget(webView);
            layout->setStretchFactor(webView, 1);
        }
        auto webPage = new WebPage(webView);
        connect(webPage, &WebPage::verifyCertificateError, this, [this](QString url, QString errormsg) {
            this->certificateError = true;
            return this->ignoreCertificateError;
        });
        webView->setPage(webPage);
        stacked->addWidget(webviewPage);
        setupWebBrowser();
        webView->setUrl(QUrl(DEFAULT_URL));
    } else {
        stacked->setCurrentWidget(this->manualLoginPage);
    }
#else
    stacked->setCurrentWidget(this->manualLoginPage);
#endif

    setLayout(stacked);
}

#ifndef WITHOUT_WEBENGINE
void GoogleLoginWindow::setupWebBrowser() {
    connect(webView, &QWebEngineView::urlChanged, this, &GoogleLoginWindow::onUrlChanged);
    connect(webView, &QWebEngineView::loadFinished, this, &GoogleLoginWindow::onLoadFinished);

    injectWebScripts();

    QWebChannel* channel = new QWebChannel(webView);
    GoogleLoginWindowApi* api = new GoogleLoginWindowApi(this, webView);
    channel->registerObject(QStringLiteral("loginWindow"), api);
    webView->page()->setWebChannel(channel);

    QWebEngineCookieStore* cookies = webView->page()->profile()->cookieStore();

    cookies->connect(cookies, &QWebEngineCookieStore::cookieAdded, this, &GoogleLoginWindow::onCookieAdded);
    cookies->deleteAllCookies();
}

void GoogleLoginWindow::injectWebScripts() {
    QWebEngineScript script;
    script.setInjectionPoint(QWebEngineScript::DocumentCreation);
    script.setWorldId(QWebEngineScript::MainWorld);
    script.setName("SignInScript");
    QString source;
    {
        QFile file;
        file.setFileName(":/qtwebchannel/qwebchannel.js");
        file.open(QIODevice::ReadOnly);
        source += file.readAll();
    }
    {
        QFile file;
        file.setFileName(":/src/injectjs.js");
        file.open(QIODevice::ReadOnly);
        source += file.readAll();
    }
    script.setSourceCode(source);
    webView->page()->scripts().insert(script);
}

void GoogleLoginWindow::onUrlChanged(const QUrl &url) {
    if (url.fragment() == "close") {
        stacked->setCurrentWidget(encryptPage);
    }
}

void GoogleLoginWindow::onLoadFinished(bool ok) {
    if (!ok) {
        stacked->setCurrentWidget((this->certificateError && !this->ignoreCertificateError) ? certErrorPage : failedLoadingPage);
    }
}

void GoogleLoginWindow::onCookieAdded(const QNetworkCookie &cookie) {
    if (cookie.name() == "oauth_token")
        pAccountToken = cookie.value();
    else if (cookie.name() == "user_id")
        pAccountUserId = cookie.value();
}
#endif

void GoogleLoginWindow::showWebBrowser() {
    stacked->setCurrentWidget(webviewPage);
}

#ifndef WITHOUT_WEBENGINE
bool WebPage::certificateError(const QWebEngineCertificateError& err) {
    return emit verifyCertificateError(err.url().toString(), err.errorDescription());
}
#endif
