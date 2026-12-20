#include "jumplist.h"

#include "core/renderviewport.h"
#include "effect/effecthandler.h"

namespace KWin
{

JumpListEffect::JumpListEffect()
{
    connect(effects, &EffectsHandler::windowAdded, this, &JumpListEffect::windowAdded);
    connect(effects, &EffectsHandler::windowClosed, this, &JumpListEffect::windowClosed);
    connect(effects, &EffectsHandler::windowDeleted, this,
            &JumpListEffect::windowDeleted);

    for (EffectWindow *w : effects->stackingOrder()) {
        trackWindow(w);
    }
}

bool JumpListEffect::trackWindow(EffectWindow *w)
{
    if (!isJumpList(w)) {
        return false;
    }

    connect(w, &EffectWindow::windowHiddenChanged, this,
            &JumpListEffect::windowHiddenChanged);

    return true;
}

void JumpListEffect::startAnimation(EffectWindow *w, bool open)
{
    Animation &anim = m_animations[w];

    anim.timeLine.setDuration(DURATION);
    anim.timeLine.setEasingCurve(QEasingCurve::OutQuad);
    anim.timeLine.reset();

    anim.fromOffset = open ? SLIDE_OFFSET : 0.0;
    anim.toOffset = open ? 0.0 : SLIDE_OFFSET;

    w->addRepaintFull();
}

void JumpListEffect::windowAdded(EffectWindow *w)
{
    if (trackWindow(w) && !w->isHidden()) {
        startAnimation(w, true);
    }
}

void JumpListEffect::windowClosed(EffectWindow *w)
{
    if (isJumpList(w) && !w->isHidden()) {
        startAnimation(w, false);
    }
}

void JumpListEffect::windowDeleted(EffectWindow *w)
{
    m_animations.erase(w);
}

void JumpListEffect::windowHiddenChanged(EffectWindow *w)
{
    startAnimation(w, !w->isHidden());
}

void JumpListEffect::prePaintWindow(RenderView *view, EffectWindow *w,
                                    WindowPrePaintData &data)
{
    if (auto it = m_animations.find(w); it != m_animations.end()) {
        it->second.timeLine.advance(view);
        data.setTransformed();
    }

    effects->prePaintWindow(view, w, data);
}

bool JumpListEffect::paintWindow(const RenderTarget &renderTarget,
                                 const RenderViewport &viewport, EffectWindow *w,
                                 int mask, const Region &deviceGeometry,
                                 WindowPaintData &data)
{
    const auto it = m_animations.find(w);
    if (it == m_animations.end()) {
        return effects->paintWindow(renderTarget, viewport, w, mask, deviceGeometry,
                                    data);
    }

    const Animation &anim = it->second;
    const qreal t = anim.timeLine.value();

    data.translate(0.0, anim.fromOffset + (anim.toOffset - anim.fromOffset) * t);

    const Region region = deviceGeometry.intersected(
        viewport.mapToDeviceCoordinatesAligned(damagedAreaOf(w, anim)));

    return effects->paintWindow(renderTarget, viewport, w, mask, region, data);
}

void JumpListEffect::postPaintScreen()
{
    for (auto animationIt = m_animations.begin(); animationIt != m_animations.end();) {
        EffectWindow *w = animationIt->first;
        const Animation &anim = animationIt->second;

        effects->addRepaint(damagedAreaOf(w, anim));

        if (anim.timeLine.done()) {
            unredirect(w);
            animationIt = m_animations.erase(animationIt);
        } else {
            ++animationIt;
        }
    }

    effects->postPaintScreen();
}

QRectF JumpListEffect::damagedAreaOf(EffectWindow *w, const Animation &anim) const
{
    return w->expandedGeometry().adjusted(0.0, std::min(anim.fromOffset, anim.toOffset),
                                          0.0, std::max(anim.fromOffset, anim.toOffset));
}

bool JumpListEffect::isActive() const
{
    return !m_animations.empty();
}

bool JumpListEffect::supported()
{
    return effects->isOpenGLCompositing() && effects->animationsSupported();
}

bool JumpListEffect::isJumpList(EffectWindow *w) const
{
    return w && !w->isDeleted() && w->caption() == QLatin1String("aero-jumplist");
}

} // namespace KWin

#include "moc_jumplist.cpp"