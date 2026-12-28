// SPDX-License-Identifier: GPL-3.0-only

// pickle-perf: see the header.

#include "WorkingSetTrim.h"

#include <QGuiApplication>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {
constexpr int kIdleMs = 30'000;
}

void WorkingSetTrim::install([[maybe_unused]] QObject* parent)
{
#ifdef Q_OS_WIN
    new WorkingSetTrim(parent);
#endif
}

WorkingSetTrim::WorkingSetTrim(QObject* parent) : QObject(parent)
{
    m_idle.setSingleShot(true);
    m_idle.setInterval(kIdleMs);
    connect(&m_idle, &QTimer::timeout, this, [] {
        if (QGuiApplication::applicationState() == Qt::ApplicationActive)
            return;
#ifdef Q_OS_WIN
        // (SIZE_T)-1 for both limits empties the working set
        SetProcessWorkingSetSize(GetCurrentProcess(), static_cast<SIZE_T>(-1), static_cast<SIZE_T>(-1));
#endif
    });
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        if (state == Qt::ApplicationActive)
            m_idle.stop();
        else
            m_idle.start();
    });
    if (QGuiApplication::applicationState() != Qt::ApplicationActive)
        m_idle.start();
}
