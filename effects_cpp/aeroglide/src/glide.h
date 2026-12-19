/*
    KWin - the KDE window manager
    This file is part of the KDE project.

    SPDX-FileCopyrightText: 2007 Philip Falkner <philip.falkner@gmail.com>
    SPDX-FileCopyrightText: 2009 Martin Gräßlin <mgraesslin@kde.org>
    SPDX-FileCopyrightText: 2010 Alexandre Pereira <pereira.alex@gmail.com>
    SPDX-FileCopyrightText: 2018 Vlad Zahorodnii <vlad.zahorodnii@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

// kwineffects
#include "effect/effectwindow.h"
#include "effect/offscreeneffect.h"
#include "effect/timeline.h"
#include "scene/item.h"

#include <unordered_map>

namespace KWin
{

struct GlideAnimation
{
    EffectWindowDeletedRef deletedRef;
    TimeLine timeLine;
    bool open = true;
};

class GlideEffect : public OffscreenEffect
{
    Q_OBJECT

public:
    GlideEffect();
    ~GlideEffect() override;

    void reconfigure(ReconfigureFlags flags) override;
    void prePaintWindow(RenderView *view, EffectWindow *w,
                        WindowPrePaintData &data) override;
    void postPaintScreen() override;
    bool isActive() const override;
    int requestedEffectChainPosition() const override;

    static bool supported();

protected:
    void apply(EffectWindow *window, int mask, WindowPaintData &data,
               WindowQuadList &quads) override;

private Q_SLOTS:
    void windowAdded(EffectWindow *w);
    void windowClosed(EffectWindow *w);
    void windowDataChanged(EffectWindow *w, int role);

private:
    bool isGlideWindow(EffectWindow *w) const;

    std::chrono::milliseconds m_duration;
    std::unordered_map<EffectWindow *, GlideAnimation> m_animations;

    struct GlideParams
    {
        bool scaleShrink = true;
        float perspectiveDepth = 1.01f;
    };

    QMatrix4x4 makePerspective();
    QMatrix4x4 calculateTransform(EffectWindow *window, bool open, float t,
                                  float *opacity);
    RectF damagedAreaOf(EffectWindow *w) const;

    GlideParams m_params;
};

inline int GlideEffect::requestedEffectChainPosition() const
{
    return 21;
}

} // namespace KWin