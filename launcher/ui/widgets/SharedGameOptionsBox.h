// SPDX-License-Identifier: GPL-3.0-only
/*
 *  picklelauncher - the Shared Minecraft Settings section of the Minecraft page and of an instance's settings (pickle-gameoptions)
 */

#pragma once

#include <QGroupBox>

class MinecraftInstance;
class QCheckBox;
class QComboBox;

class SharedGameOptionsBox : public QGroupBox {
    Q_OBJECT

   public:
    /** @param instance null: the setting for the whole launcher */
    SharedGameOptionsBox(MinecraftInstance* instance, QWidget* parent);

    void load();
    void save();

   private:
    MinecraftInstance* m_instance;
    QCheckBox* m_use = nullptr;
    QWidget* m_sourceRow = nullptr;  // launcher only: which instance the shared settings start with
    QComboBox* m_source = nullptr;
};
