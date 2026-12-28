// SPDX-License-Identifier: GPL-3.0-only

#include "RecapDialog.h"

#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QShortcut>
#include <QVBoxLayout>
#include <QtConcurrent>
#include <algorithm>

#include "Application.h"
#include "BaseInstance.h"
#include "CopyLinkButton.h"
#include "FileSystem.h"
#include "GameHistory.h"
#include "InstanceList.h"
#include "PlaytimeIcons.h"
#include "PlaytimeLedger.h"
#include "PlaytimeShare.h"
#include "RecapView.h"
#include "minecraft/auth/AccountList.h"

namespace {

// everything the other thread needs; it must not touch instances, accounts or settings
struct Request {
    int year = 0;
    QString sessionsFile;
    QList<GameHistory::Source> sources;
    QStringList playerIds;
    QString player;
    PlaytimeBreakdown::Result everything;
};

PlaySessions::Recap::Count most(const QHash<QString, qint64>& counts)
{
    const auto it = std::max_element(counts.begin(), counts.end());
    return it == counts.end() ? PlaySessions::Recap::Count{} : PlaySessions::Recap::Count{ it.key(), it.value() };
}

PlaySessions::Recap build(const Request& request)
{
    auto log = PlaySessions::read(request.sessionsFile);
    const auto history = GameHistory::collect(request.sources, request.year, request.playerIds, request.player);
    const bool complete = PlaySessions::isComplete(log, request.year);
    if (!complete) {
        // the logs of the game for the time before the launcher kept its own
        for (const auto& session : history.sessions) {
            if (log.sinceMs <= 0 || session.startMs < log.sinceMs)
                log.sessions.append(session);
        }
    }
    auto recap = PlaySessions::recap(log, request.year);
    recap.fromLogs = !complete;
    if (recap.breakdown.rows.isEmpty()) {
        recap = {};
        recap.breakdown = request.everything;
    }
    for (auto it = history.servers.begin(); it != history.servers.end(); ++it) {
        recap.servers.append({ it.key(), static_cast<int>(it->days.size()), it->seconds });
        recap.serverSeconds += it->seconds;
    }
    std::stable_sort(recap.servers.begin(), recap.servers.end(), [](const auto& a, const auto& b) { return a.seconds > b.seconds; });
    recap.messages = history.chat.messages;
    recap.serverDeaths = history.chat.deaths;
    recap.advancements = history.chat.advancements;
    recap.playerKills = history.chat.kills;
    recap.worlds = history.worlds.worlds;
    recap.deaths = history.worlds.deaths;
    recap.mobKills = history.worlds.mobKills;
    recap.blocksMined = history.worlds.blocksMined;
    recap.centimeters = history.worlds.centimeters;
    recap.block = most(history.worlds.mined);
    recap.mob = most(history.worlds.killed);
    recap.killer = most(history.worlds.killedBy);
    return recap;
}

}  // namespace

RecapDialog::RecapDialog(QWidget* parent) : QDialog(parent)
{
    setWindowTitle(title());
    resize(960, 640);
    m_loading = new QLabel(tr("Looking through your game logs..."), this);
    m_loading->setAlignment(Qt::AlignCenter);
    m_loading->setMinimumSize(560, 400);
    m_back = new QPushButton(tr("Back"), this);
    m_next = new QPushButton(tr("Next"), this);
    m_share =
        new CopyLinkButton([this] { return PlaytimeShare::toRequest(m_recap.breakdown.rows, PlaytimeIcons::builtInName, &m_recap); }, this);
    for (QPushButton* button : { m_back, m_next, m_share }) {
        button->setAutoDefault(false);
        button->hide();
    }
    auto* buttons = new QHBoxLayout;
    buttons->addWidget(m_back);
    buttons->addStretch(1);
    buttons->addWidget(m_share);
    buttons->addWidget(m_next);
    m_layout = new QVBoxLayout(this);
    m_layout->addWidget(m_loading, 1);
    m_layout->addLayout(buttons);
    const auto back = [this] { show(m_view ? m_view->current() - 1 : -1); };
    const auto next = [this] { show(m_view ? m_view->current() + 1 : -1); };
    connect(m_back, &QPushButton::clicked, this, back);
    connect(m_next, &QPushButton::clicked, this, next);
    // shortcuts, because a button with the focus takes the arrow keys for itself
    connect(new QShortcut(Qt::Key_Left, this), &QShortcut::activated, this, back);
    connect(new QShortcut(Qt::Key_Right, this), &QShortcut::activated, this, next);

    Request request;
    request.year = year();
    request.sessionsFile = FS::PathCombine(APPLICATION->dataRoot(), PlaySessions::FileName);
    request.everything = PlaytimeBreakdown::build(APPLICATION->instances()->playtimeEntries());
    auto* instances = APPLICATION->instances();
    for (int i = 0; i < instances->count(); ++i) {
        const auto* instance = instances->at(i);
        const auto pack = PlaytimeLedger::packKey(instance->getManagedPackType(), instance->getManagedPackID());
        const auto packName = instance->getManagedPackName();
        request.sources.append({ instance->gameRoot(), pack.isEmpty() ? QStringLiteral("instance:") + instance->id() : pack,
                                 pack.isEmpty() || packName.isEmpty() ? instance->name() : packName });
    }
    for (int i = 0; i < APPLICATION->accounts()->count(); ++i)
        request.playerIds.append(APPLICATION->accounts()->at(i)->profileId());

    if (const auto account = APPLICATION->accounts()->defaultAccount())
        request.player = account->profileName();

    auto* watcher = new QFutureWatcher<PlaySessions::Recap>(this);
    connect(watcher, &QFutureWatcher<PlaySessions::Recap>::finished, this, [this, watcher] { loaded(watcher->result()); });
    watcher->setFuture(QtConcurrent::run([request] { return build(request); }));
}

void RecapDialog::loaded(PlaySessions::Recap recap)
{
    for (auto& row : recap.breakdown.rows) {
        if (row.key == PlaytimeBreakdown::DeletedCustomKey)
            row.name = tr("Deleted custom instances");
    }
    m_recap = std::move(recap);
    if (m_recap.breakdown.rows.isEmpty()) {
        m_loading->setText(tr("Nothing played yet."));
        return;
    }
    m_loading->hide();
    m_view = new RecapView(m_recap, this);
    m_layout->insertWidget(0, m_view, 1);
    if (m_recap.year == 0)
        setWindowTitle(tr("Your Minecraft So Far"));
    show(0);
}

void RecapDialog::show(int slide)
{
    if (!m_view || slide < 0 || slide >= m_view->count())
        return;
    const bool last = slide == m_view->count() - 1;
    m_view->show(slide);
    m_back->setVisible(slide > 0);
    m_next->setVisible(!last);
    m_share->setVisible(last);
    m_next->setDefault(!last);
    m_share->setDefault(last);
    (last ? m_share : m_next)->setFocus();
}

int RecapDialog::year()
{
    const auto today = QDate::currentDate();
    const int season = PlaySessions::seasonYear(today);
    return season ? season : today.year();
}

QString RecapDialog::title()
{
    return tr("Your %1 in Minecraft").arg(year());
}
