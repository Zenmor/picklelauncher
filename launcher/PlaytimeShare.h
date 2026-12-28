// SPDX-License-Identifier: GPL-3.0-only
/*
 *  picklelauncher - playtime for friends: the text for the clipboard and the snapshot behind a link (pickle-playtime)
 *
 *  Pure, no GUI and no network. Only names and times leave the launcher. A click on Copy Link sends them.
 */

#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <functional>

#include "PlaySessions.h"
#include "PlaytimeBreakdown.h"

namespace PlaytimeShare {

/** A link the user made. The token deletes it. */
struct Link {
    QString url;
    QString token;
    qint64 createdMs = 0;
    QString content;  // hash of the request, so the same playtime gives the same link again
};

/** The total and the first rows, one per line. */
QString toText(const PlaytimeBreakdown::Result& breakdown, const std::function<QString(qint64)>& duration);

/**
 * The request that creates a link. Modpacks go with their project id, so the page can show their icon and link to them.
 * The names of the launcher's own icons go along for the same reason.
 * The names of servers stay out: the address of a friends' server is not for everyone.
 * @param builtInIcon the name of the launcher's own icon for a row key, or nothing
 */
QByteArray toRequest(const QList<PlaytimeBreakdown::Row>& rows,
                     const std::function<QString(const QString&)>& builtInIcon,
                     const PlaySessions::Recap* recap = nullptr);

/** The link in the server's answer; an empty url if the answer is not one from `server`. */
Link fromResponse(const QByteArray& body, const QString& server);

QString linksToJson(const QList<Link>& links);
QList<Link> linksFromJson(const QString& json);

}  // namespace PlaytimeShare
