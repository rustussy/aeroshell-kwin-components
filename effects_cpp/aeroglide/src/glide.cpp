/*
    KWin - the KDE window manager
    This file is part of the KDE project.

    SPDX-FileCopyrightText: 2007 Philip Falkner <philip.falkner@gmail.com>
    SPDX-FileCopyrightText: 2009 Martin Gräßlin <mgraesslin@kde.org>
    SPDX-FileCopyrightText: 2010 Alexandre Pereira <pereira.alex@gmail.com>
    SPDX-FileCopyrightText: 2018 Vlad Zahorodnii <vlad.zahorodnii@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// own
#include "glide.h"

// KConfigSkeleton
#include "glideconfig.h"

#include "effect/effecthandler.h"
#include "scene/windowitem.h"

// Qt
#include <QMatrix4x4>
#include <QSet>
#include <qmath.h>

#include <cmath>
#define TRANSFORMATION_DATA 128
#define OPACITY_DATA 129

using namespace std::chrono_literals;

namespace KWin
{

static const QSet<QString> s_blacklist{
    QStringLiteral("ksmserver ksmserver"),
    QStringLiteral("ksmserver-logout-greeter ksmserver-logout-greeter"),
    QStringLiteral("ksplashqml ksplashqml"),
    QStringLiteral("aeroshell-splash aeroshell-splash"),
    QStringLiteral("polkit-kde-authentication-agent-1 polkit-kde-authentication-agent-1"),
    // Spectacle needs to be blacklisted in order to stay out of its own screenshots.
    QStringLiteral("spectacle spectacle"), // x11
    QStringLiteral("spectacle org.kde.spectacle"), // wayland

    // authentication windows
    QStringLiteral("kdesu kdesu"),
    QStringLiteral("kdesudo kdesudo"),
    QStringLiteral("pinentry pinentry"),
    QStringLiteral("polkit-kde-authentication-agent-1 polkit-kde-authentication-agent-1"),
    QStringLiteral("uac-polkit-agent polkit-kde-authentication-agent-1"),
    QStringLiteral("polkit-kde-manager polkit-kde-manager"),

    // On Wayland, the resource name is filename of executable. It's empty for
    // authentication agents because KWayland can't get their executable paths.
    QStringLiteral(" org.kde.kdesu"),
    QStringLiteral(" org.kde.polkit-kde-authentication-agent-1"),

};

GlideEffect::GlideEffect()
{
    GlideConfig::instance(effects->config());
    reconfigure(ReconfigureAll);

    connect(effects, &EffectsHandler::windowAdded, this, &GlideEffect::windowAdded);
    connect(effects, &EffectsHandler::windowClosed, this, &GlideEffect::windowClosed);
    connect(effects, &EffectsHandler::windowDataChanged, this,
            &GlideEffect::windowDataChanged);
}

GlideEffect::~GlideEffect() = default;

void GlideEffect::reconfigure(ReconfigureFlags flags)
{
    Q_UNUSED(flags);
    GlideConfig::self()->read();
    // On Windows 7 and 8/8.1, window animations are approximately 220-250ms in duration.
    m_duration = std::chrono::milliseconds(animationTime<GlideConfig>(220ms));

    m_params.scaleShrink = GlideConfig::scaleShrink();
    m_params.perspectiveDepth = GlideConfig::perspectiveDepth();
}

void GlideEffect::prePaintWindow(RenderView *view, EffectWindow *w,
                                 WindowPrePaintData &data)
{
    auto animationIt = m_animations.find(w);
    if (animationIt != m_animations.end()) {
        // Calculate the transform and opacity data before any painting actually
        // happens, before the next frame
        const auto t = std::max<float>(animationIt->second.timeLine.value(), 1.0 / 60.0);

        float opacity = 1.f;

        const QMatrix4x4 matrix =
            calculateTransform(w, animationIt->second.open, t, &opacity);
        w->setData(TRANSFORMATION_DATA, matrix);
        w->setData(OPACITY_DATA, opacity);
        // Advance timing after calculating the transform data, this way the
        // blur effect can actually catch up with the transformed window
        animationIt->second.timeLine.advance(view);
        data.setTransformed(); // Mark the window as transformed
    }
    effects->prePaintWindow(view, w, data);
}

QMatrix4x4 GlideEffect::makePerspective()
{
    const float depth = m_params.perspectiveDepth;
    QMatrix4x4 projection;
    projection(3, 2) = -1.0f / depth;
    if (m_params.scaleShrink) {
        projection.scale(1.f / depth, 1.f / depth, 1.f);
    }
    return projection;
}

// The following function is based on tetawaves' DWM 3D Transforms mod:
// https://gist.github.com/tetawaves/6eafaff6ce9c39ebc05d6e6787aec5ad#file-dwm-3d-experiment-wh-cpp-L796-L892.
QMatrix4x4 GlideEffect::calculateTransform(EffectWindow *window, bool open, float t,
                                           float *opacity)
{
    const QSizeF &rcSize = window->size();
    const float width = rcSize.width();
    const float height = rcSize.height();

    const float ease = open ? std::sqrt(t) : 1.f - std::sqrt(1.f - t);
    const float invEase = 1.f - ease;

    const float pitch = open ? invEase * 5.f : ease * -5.f;
    const float yaw = open ? 0.f : ease * -2.f;

    const float pivotY = open ? 0.5f : 1.f;
    const float zTrans = open ? invEase * 0.1f : 0.f;
    const float yTrans = open ? invEase * -0.017f : 0.f;

    *opacity = open ? ease : 1.f - t;

    QMatrix4x4 matrix;
    // Camera, producing warp via perspective.
    matrix.translate(width / 2.f, height / 2.f, 0.f);
    matrix *= makePerspective();
    matrix.scale(1.f, 1.f, -1.f);
    matrix.translate(-width / 2.f, -height / 2.f, 0.f);
    // Model, creating depth via pitch and yaw.
    matrix.scale(width, height, 1.f);
    matrix.translate(0.f, pivotY + yTrans, zTrans);
    matrix.rotate(yaw, 0.f, 1.f, 0.f);
    matrix.rotate(pitch, 1.f, 0.f, 0.f);
    matrix.translate(0.f, -pivotY, 0.f);
    matrix.scale(1.f / width, 1.f / height, 1.f);
    return matrix;
}

void GlideEffect::apply(EffectWindow *window, int mask, WindowPaintData &data,
                        WindowQuadList &quads)
{
    Q_UNUSED(mask);
    auto animationIt = m_animations.find(window);
    if (animationIt == m_animations.end()) {
        return;
    }
    // Since we already calculated the data before painting the window, we don't
    // have to calculate it again
    QMatrix4x4 matrix = window->data(TRANSFORMATION_DATA).value<QMatrix4x4>();
    auto newOpacity = window->data(OPACITY_DATA).value<float>();

    quads = quads.makeRegularGrid(20, 20);
    for (WindowQuad &quad : quads) {
        for (int i = 0; i < 4; ++i) {
            const QPointF transformed = matrix.map(QPointF(quad[i].x(), quad[i].y()));
            quad[i].setX(transformed.x());
            quad[i].setY(transformed.y());
        }
    }

    data.multiplyOpacity(newOpacity);
}

RectF GlideEffect::damagedAreaOf(EffectWindow *w) const
{
    const RectF expanded = w->expandedGeometry();
    const QRectF expandedLocal(expanded.topLeft() - w->pos(), expanded.size());

    // Finds the bounding box of the transformed window.
    const RectF transformed = w->data(TRANSFORMATION_DATA)
                                  .value<QMatrix4x4>()
                                  .mapRect(expandedLocal)
                                  .translated(w->pos());

    return expanded.united(transformed).adjusted(-1.0, -1.0, 1.0, 1.0);
}

void GlideEffect::postPaintScreen()
{
    for (auto animationIt = m_animations.begin(); animationIt != m_animations.end();) {
        EffectWindow *w = animationIt->first;

        const RectF damaged = damagedAreaOf(w);

        if (animationIt->second.timeLine.done()) {
            // Clear the data in case the last frame gets stuck in a transformed
            // state, completing the animation
            w->setData(TRANSFORMATION_DATA, QVariant());
            w->setData(OPACITY_DATA, QVariant());
            unredirect(w);
            animationIt = m_animations.erase(animationIt);
        } else {
            ++animationIt;
        }

        effects->addRepaint(damaged);
    }

    effects->postPaintScreen();
}

bool GlideEffect::isActive() const
{
    return !m_animations.empty();
}

bool GlideEffect::supported()
{
    return effects->isOpenGLCompositing() && effects->animationsSupported();
}

void GlideEffect::windowAdded(EffectWindow *w)
{
    if (effects->activeFullScreenEffect()) {
        return;
    }

    if (!isGlideWindow(w)) {
        return;
    }

    if (!w->isVisible()) {
        return;
    }

    const void *addGrab = w->data(WindowAddedGrabRole).value<void *>();
    if (addGrab && addGrab != this) {
        return;
    }

    w->setData(WindowAddedGrabRole, QVariant::fromValue(static_cast<void *>(this)));

    GlideAnimation &animation = m_animations[w];
    animation.open = true;
    animation.timeLine.reset();
    animation.timeLine.setDirection(TimeLine::Forward);
    animation.timeLine.setDuration(m_duration);
    // The easing is baked into calculateTransform().
    animation.timeLine.setEasingCurve(QEasingCurve::Linear);

    redirect(w);
    effects->addRepaintFull();
}

void GlideEffect::windowClosed(EffectWindow *w)
{
    const void *closeGrab = w->data(WindowClosedGrabRole).value<void *>();
    if (closeGrab && closeGrab != this) {
        return;
    }
    if (effects->activeFullScreenEffect() || !isGlideWindow(w) || !w->isVisible()
        || w->skipsCloseAnimation()) {
        const auto it = m_animations.find(w);
        if (it != m_animations.end()) {
            unredirect(w);
            w->setData(TRANSFORMATION_DATA, QVariant());
            w->setData(OPACITY_DATA, QVariant());
            m_animations.erase(it);
        }
        return;
    }

    w->setData(WindowClosedGrabRole, QVariant::fromValue(static_cast<void *>(this)));

    GlideAnimation &animation = m_animations[w];
    animation.open = false;
    animation.deletedRef = EffectWindowDeletedRef(w);
    animation.timeLine.reset();
    animation.timeLine.setDirection(TimeLine::Forward);
    animation.timeLine.setDuration(m_duration);
    // The easing is baked into calculateTransform().
    animation.timeLine.setEasingCurve(QEasingCurve::Linear);

    redirect(w);
    effects->addRepaintFull();
}

void GlideEffect::windowDataChanged(EffectWindow *w, int role)
{
    if (role != WindowAddedGrabRole && role != WindowClosedGrabRole) {
        return;
    }

    if (w->data(role).value<void *>() == this) {
        return;
    }

    auto animationIt = m_animations.find(w);
    if (animationIt != m_animations.end()) {
        unredirect(animationIt->first);
        m_animations.erase(animationIt);
    }
}

bool GlideEffect::isGlideWindow(EffectWindow *w) const
{
    // We don't want to animate most of plasmashell's windows, yet, some
    // of them we want to, for example, Task Manager Settings window.
    // The problem is that all those window share single window class.
    // So, the only way to decide whether a window should be animated is
    // to use a heuristic: if a window has decoration, then it's most
    // likely a dialog or a settings window so we have to animate it.
    if (w->windowClass() == QLatin1String("plasmashell plasmashell")
        || w->windowClass() == QLatin1String("plasmashell org.kde.plasmashell")) {
        return w->hasDecoration();
    }

    if (s_blacklist.contains(w->windowClass())) {
        return false;
    }

    if (w->hasDecoration()) {
        return true;
    }

    // Don't animate combobox popups, tooltips, popup menus, etc.
    if (w->isPopupWindow()) {
        return false;
    }

    // Don't animate the outline and the screenlocker as it looks bad.
    if (w->isLockScreen() || w->isOutline()) {
        return false;
    }

    // Override-redirect windows are usually used for user interface
    // concepts that are not expected to be animated by this effect.
    if (w->isX11Client() && !w->isManaged()) {
        return false;
    }

    return w->isNormalWindow() || w->isDialog();
}

} // namespace KWin

#include "moc_glide.cpp"