#include "jumplist.h"

namespace KWin
{

KWIN_EFFECT_FACTORY_SUPPORTED(JumpListEffect,
                              "metadata.json",
                              return JumpListEffect::supported();)

} // namespace KWin

#include "main.moc"