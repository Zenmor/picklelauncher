// SPDX-License-Identifier: GPL-3.0-only

#include "SharedGameOptionsBox.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QHBoxLayout>
#include <QLabel>
#include <QVBoxLayout>
#include <algorithm>

#include "Application.h"
#include "InstanceList.h"
#include "gameoptions/SharedGameOptionsStep.h"
#include "minecraft/MinecraftInstance.h"
#include "settings/SettingsObject.h"

SharedGameOptionsBox::SharedGameOptionsBox(MinecraftInstance* instance, QWidget* parent)
    : QGroupBox(tr("Shared Minecraft Settings"), parent), m_instance(instance)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(11, 21, 11, 9);  // like the sections from the .ui file
    m_use = new QCheckBox(
        instance ? tr("Use the shared Minecraft settings in this instance") : tr("Use the same Minecraft settings in every instance"),
        this);
    layout->addWidget(m_use);

    if (!instance) {
        auto* hint =
            new QLabel(tr("FOV, mouse, volumes, GUI scale, language and key binds. A change in one instance is there in the next one you "
                          "launch. Graphics and key binds of mods stay separate."),
                       this);
        hint->setWordWrap(true);
        layout->addWidget(hint);

        m_sourceRow = new QWidget(this);
        auto* row = new QHBoxLayout(m_sourceRow);
        row->setContentsMargins(0, 0, 0, 0);
        row->addWidget(new QLabel(tr("Start with the settings of:"), m_sourceRow));
        m_source = new QComboBox(m_sourceRow);
        row->addWidget(m_source, 1);
        layout->addWidget(m_sourceRow);
        // the choice is only for the moment it is turned on
        connect(m_use, &QCheckBox::toggled, this, [this](bool on) {
            m_sourceRow->setVisible(on && m_source->count() > 0 && !APPLICATION->settings()->get("ShareGameOptions").toBool());
        });
    }
    load();
}

void SharedGameOptionsBox::load()
{
    const bool shared = APPLICATION->settings()->get("ShareGameOptions").toBool();
    if (m_instance) {
        setVisible(shared);
        m_use->setChecked(m_instance->settings()->get("UseSharedGameOptions").toBool());
        return;
    }

    QList<MinecraftInstance*> sources;
    auto* instances = APPLICATION->instances();
    for (int i = 0; i < instances->count(); ++i) {
        auto* source = dynamic_cast<MinecraftInstance*>(instances->at(i));
        if (source && QFile::exists(SharedGameOptions::optionsFile(*source)))
            sources.append(source);
    }
    std::sort(sources.begin(), sources.end(), [](const auto* a, const auto* b) { return a->lastLaunch() > b->lastLaunch(); });
    m_source->clear();
    for (const auto* source : sources)
        m_source->addItem(source->name(), source->id());
    m_use->setChecked(shared);
    m_sourceRow->hide();
}

void SharedGameOptionsBox::save()
{
    const bool on = m_use->isChecked();
    if (m_instance) {
        if (APPLICATION->settings()->get("ShareGameOptions").toBool() &&
            on != m_instance->settings()->get("UseSharedGameOptions").toBool()) {
            m_instance->settings()->set("UseSharedGameOptions", on);
            m_instance->settings()->reset("SharedGameOptionsLastSeen");  // what changes while it is off is this instance's own
        }
        return;
    }
    if (on == APPLICATION->settings()->get("ShareGameOptions").toBool())
        return;
    if (on)
        SharedGameOptions::start(
            dynamic_cast<MinecraftInstance*>(APPLICATION->instances()->getInstanceById(m_source->currentData().toString())));
    else
        APPLICATION->settings()->set("ShareGameOptions", false);
}
