// SPDX-License-Identifier: GPL-3.0-only

#include "CopyLinkButton.h"

#include <QClipboard>
#include <QCryptographicHash>
#include <QDateTime>
#include <QGuiApplication>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTimer>

#include "Application.h"
#include "PlaytimeShare.h"
#include "settings/SettingsObject.h"

namespace {

constexpr int TimeoutMs = 20000;
constexpr int ResultMs = 2500;

}  // namespace

CopyLinkButton::CopyLinkButton(std::function<QByteArray()> request, QWidget* parent)
    : QPushButton(tr("Copy Link"), parent), m_request(std::move(request))
{
    setToolTip(tr("Makes a web page of this. Anyone with the link can see it, with the names of your modpacks and instances."));
    connect(this, &QPushButton::clicked, this, &CopyLinkButton::copyLink);
}

void CopyLinkButton::copyLink()
{
    auto* settings = APPLICATION->settings();
    const auto server = settings->get("PlaytimeShareServer").toString();
    const auto body = m_request();
    const auto content = QString::fromLatin1(QCryptographicHash::hash(body, QCryptographicHash::Sha256).toHex());
    for (const auto& link : PlaytimeShare::linksFromJson(settings->get("PlaytimeShareLinks").toString())) {
        if (link.content == content && link.url.startsWith(server)) {
            QGuiApplication::clipboard()->setText(link.url);
            showResult(tr("Link Copied"));
            return;
        }
    }

    setEnabled(false);
    setText(tr("Copying..."));
    QNetworkRequest request(QUrl(server + "/api/playtime"));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setTransferTimeout(TimeoutMs);
    auto* reply = APPLICATION->network()->post(request, body);
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, this, [this, reply, server, content] {
        setEnabled(true);
        auto link = PlaytimeShare::fromResponse(reply->readAll(), server);
        if (link.url.isEmpty()) {
            qWarning() << "Could not create a playtime link:" << reply->errorString();
            showResult(tr("Couldn't Copy Link"));
            return;
        }
        link.createdMs = QDateTime::currentMSecsSinceEpoch();
        link.content = content;
        auto links = PlaytimeShare::linksFromJson(APPLICATION->settings()->get("PlaytimeShareLinks").toString());
        links.prepend(link);
        APPLICATION->settings()->set("PlaytimeShareLinks", PlaytimeShare::linksToJson(links));
        QGuiApplication::clipboard()->setText(link.url);
        showResult(tr("Link Copied"));
    });
}

void CopyLinkButton::showResult(const QString& text)
{
    setText(text);
    QTimer::singleShot(ResultMs, this, [this] {
        if (isEnabled())
            setText(tr("Copy Link"));
    });
}
