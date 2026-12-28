// SPDX-License-Identifier: GPL-3.0-only
// pickle: built-in dark theme, Fusion with its own palette and stylesheet
#pragma once

#include "FusionTheme.h"

class PickleTheme : public FusionTheme {
   public:
    ~PickleTheme() override = default;

    void apply(bool initial) override;
    QString id() override;
    QString name() override;
    QString tooltip() override;
    bool hasStyleSheet() override;
    QString appStyleSheet() override;
    QPalette colorScheme() override;
    double fadeAmount() override;
    QColor fadeColor() override;
};
