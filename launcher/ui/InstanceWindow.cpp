// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (C) 2022 Sefa Eyeoglu <contact@scrumplex.net>
 *  Copyright (C) 2023 TheKodeToad <TheKodeToad@proton.me>
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, version 3.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 *
 * This file incorporates work covered by the following copyright and
 * permission notice:
 *
 *      Copyright 2013-2021 MultiMC Contributors
 *
 *      Licensed under the Apache License, Version 2.0 (the "License");
 *      you may not use this file except in compliance with the License.
 *      You may obtain a copy of the License at
 *
 *          http://www.apache.org/licenses/LICENSE-2.0
 *
 *      Unless required by applicable law or agreed to in writing, software
 *      distributed under the License is distributed on an "AS IS" BASIS,
 *      WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *      See the License for the specific language governing permissions and
 *      limitations under the License.
 */

#include "InstanceWindow.h"
#include "Application.h"

#include <QCloseEvent>
#include <QHBoxLayout>
#include <QVBoxLayout>  // pickle-library
#include <QMessageBox>
#include <QPushButton>
#include <QScrollBar>

#include "ui/widgets/PageContainer.h"

#include "InstancePageProvider.h"

#include "icons/IconList.h"
#include "ui/library/InstanceChrome.h"  // pickle-library

InstanceWindow::InstanceWindow(BaseInstance* instance, QWidget* parent) : QMainWindow(parent), m_instance(instance)
{
    setAttribute(Qt::WA_DeleteOnClose);
    // pickle-library: made with a parent it is a page of the main window (MainWindow::showInstancePage), not a window
    m_embedded = parent != nullptr;
    if (m_embedded)
        setWindowFlags(Qt::Widget);

    auto icon = APPLICATION->icons()->getIcon(m_instance->iconKey());
    QString windowTitle = tr("Console window for ") + m_instance->name();

    // Set window properties
    {
        setWindowIcon(icon);
        setWindowTitle(windowTitle);
    }

    // Add page container
    {
        auto provider = std::make_shared<InstancePageProvider>(m_instance);
        // pickle-library: opens on Content (on the log while the game runs); InstanceChrome's header and tabs replace the page list,
        // the page title and the button row (Help, Launch, Kill, Close)
        m_container = new PageContainer(provider.get(), m_instance->isRunning() ? "console" : "mods", this);
        m_container->setParentContainer(this);
        m_container->hidePageList();
        m_container->hideHeader();
        m_container->setContentsMargins(27, 8, 27, 12);  // the page lines up with the header and the switch
        auto* page = new QWidget(this);
        page->setObjectName(QStringLiteral("instancePage"));  // before its children are polished: pickle.qss styles the pages under it
        auto* column = new QVBoxLayout(page);
        column->setContentsMargins(0, 0, 0, 0);
        column->setSpacing(0);
        m_chrome = new InstanceChrome(m_instance, m_container, page);
        m_chrome->setEmbedded(m_embedded);
        connect(m_chrome, &InstanceChrome::backRequested, this, &QWidget::close);
        connect(m_chrome, &InstanceChrome::popOutRequested, this, &InstanceWindow::popOut);
        column->addWidget(m_chrome);
        column->addWidget(m_container, 1);
        setCentralWidget(page);
        setContentsMargins(0, 0, 0, 0);

        connect(m_instance, &BaseInstance::profilerChanged, this, &InstanceWindow::updateButtons);
        connect(APPLICATION, &Application::globalSettingsApplied, this, &InstanceWindow::updateButtons);
    }

    // restore window state
    if (!m_embedded) {  // pickle-library: a page has the main window's size
        auto base64State = APPLICATION->settings()->get("ConsoleWindowState").toString().toUtf8();
        restoreState(QByteArray::fromBase64(base64State));
        auto base64Geometry = APPLICATION->settings()->get("ConsoleWindowGeometry").toString().toUtf8();
        restoreGeometry(QByteArray::fromBase64(base64Geometry));
    }

    // set up instance and launch process recognition
    {
        auto launchTask = m_instance->getLaunchTask();
        instanceLaunchTaskChanged(launchTask);
        connect(m_instance, &BaseInstance::launchTaskChanged, this, &InstanceWindow::instanceLaunchTaskChanged);
        connect(m_instance, &BaseInstance::runningStatusChanged, this, &InstanceWindow::runningStateChanged);
    }

    // set up instance destruction detection
    {
        connect(m_instance, &BaseInstance::statusChanged, this, &InstanceWindow::on_instanceStatusChanged);
    }

    // add ourself as the modpack page's instance window
    {
        static_cast<ManagedPackPage*>(m_container->getPage("managed_pack"))->setInstanceWindow(this);
    }

    if (!m_embedded)  // pickle-library: the main window shows its page
        show();
}

void InstanceWindow::popOut()  // pickle-library
{
    if (!m_embedded)
        return;
    m_embedded = false;
    setParent(nullptr, Qt::Window);  // leaves the main window's page stack
    m_chrome->setEmbedded(false);
    restoreState(QByteArray::fromBase64(APPLICATION->settings()->get("ConsoleWindowState").toString().toUtf8()));
    restoreGeometry(QByteArray::fromBase64(APPLICATION->settings()->get("ConsoleWindowGeometry").toString().toUtf8()));
    show();
    emit poppedOut();
}

void InstanceWindow::on_instanceStatusChanged(BaseInstance::Status, BaseInstance::Status newStatus)
{
    if (newStatus == BaseInstance::Status::Gone) {
        m_doNotSave = true;
        close();
    }
}

void InstanceWindow::updateButtons()
{
    m_chrome->refresh();  // pickle-library: Launch or Kill, the launch menu, the tabs
}

void InstanceWindow::instanceLaunchTaskChanged(LaunchTask* proc)
{
    m_proc = proc;
}

void InstanceWindow::runningStateChanged(bool running)
{
    m_container->refreshContainer();
    updateButtons();  // pickle-library: after the container, so the tabs see the pages it shows now
    if (running) {
        selectPage("console");  // pickle-library: the log page's id ("log" matched no page)
    }
}

void InstanceWindow::closeEvent(QCloseEvent* event)
{
    bool proceed = true;
    if (!m_doNotSave) {
        proceed &= m_container->prepareToClose();
    }

    if (!proceed) {
        return;
    }

    if (!m_embedded) {  // pickle-library: a page's geometry is the main window's
        APPLICATION->settings()->set("ConsoleWindowState", QString::fromUtf8(saveState().toBase64()));
        APPLICATION->settings()->set("ConsoleWindowGeometry", QString::fromUtf8(saveGeometry().toBase64()));
    }
    emit isClosing();
    event->accept();
}

bool InstanceWindow::saveAll()
{
    return m_container->saveAll();
}

QString InstanceWindow::instanceId()
{
    return m_instance->id();
}

bool InstanceWindow::selectPage(QString pageId)
{
    const bool selected = m_container->selectPage(pageId);
    m_chrome->syncSelection();  // pickle-library
    return selected;
}

void InstanceWindow::refreshContainer()
{
    m_container->refreshContainer();
}

BasePage* InstanceWindow::selectedPage() const
{
    return m_container->selectedPage();
}

bool InstanceWindow::requestClose()
{
    if (m_container->prepareToClose()) {
        close();
        return true;
    }
    return false;
}
