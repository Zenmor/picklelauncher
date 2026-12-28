// SPDX-License-Identifier: GPL-3.0-only
/*
 *  picklelauncher - puts the shared Minecraft settings into the instance before the game starts and takes over what the player
 *  changed after it ends (pickle-gameoptions). Nothing in here can stop a launch.
 */

#pragma once

#include "launch/LaunchStep.h"

class MinecraftInstance;

namespace SharedGameOptions {

QString optionsFile(const MinecraftInstance& instance);

/** Sharing is on, for the launcher and for this instance. */
bool isActive(MinecraftInstance& instance);

/** Takes what the player changed in this instance since the last time into the shared settings. */
void collect(MinecraftInstance& instance);

/** Writes the shared settings into the instance's options.txt. False: the file could not be written. */
bool apply(MinecraftInstance& instance);

/** Turns sharing on, starting with the settings of an instance (null: with nothing). */
void start(const MinecraftInstance* source);

}  // namespace SharedGameOptions

class SharedGameOptionsStep : public LaunchStep {
    Q_OBJECT
   public:
    explicit SharedGameOptionsStep(LaunchTask* parent) : LaunchStep(parent) {}

    void executeTask() override;
    void finalize() override;
    bool canAbort() const override { return false; }
};
