#pragma once

#include "effect/effectwindow.h"
#include "effect/offscreeneffect.h"
#include "effect/timeline.h"

#include <QRectF>

#include <chrono>
#include <unordered_map>

namespace KWin
{

class JumpListEffect : public OffscreenEffect
{
    Q_OBJECT

public:
    JumpListEffect();

    void prePaintWindow(RenderView *view, EffectWindow *w,
                        WindowPrePaintData &data) override;
    bool paintWindow(const RenderTarget &renderTarget, const RenderViewport &viewport,
                     EffectWindow *w, int mask, const Region &deviceGeometry,
                     WindowPaintData &data) override;
    void postPaintScreen() override;
    bool isActive() const override;
    int requestedEffectChainPosition() const override;

    static bool supported();

private Q_SLOTS:
    void windowAdded(EffectWindow *w);
    void windowClosed(EffectWindow *w);
    void windowDeleted(EffectWindow *w);
    void windowHiddenChanged(EffectWindow *w);

private:
    static constexpr qreal SLIDE_OFFSET = 12.0;
    static constexpr std::chrono::milliseconds DURATION{150};
    struct Animation
    {
        TimeLine timeLine;
        qreal fromOffset = 0.0;
        qreal toOffset = 0.0;
    };

    bool isJumpList(EffectWindow *w) const;
    bool trackWindow(EffectWindow *w);

    void startAnimation(EffectWindow *w, bool open);
    QRectF damagedAreaOf(EffectWindow *w, const Animation &anim) const;

    std::unordered_map<EffectWindow *, Animation> m_animations;
};

inline int JumpListEffect::requestedEffectChainPosition() const
{
    return 19;
}

} // namespace KWin