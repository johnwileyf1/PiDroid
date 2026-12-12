#pragma once
// ScreenFit.h -- keep windows and dialogs inside the screen they open on.
//
// PiDroid is used on everything from a 7" 1024x600 panel to a large desktop
// monitor. A window opens at the size it would like, but never larger than
// the usable area of the screen (taskbar excluded), less a small allowance
// for the window frame and title bar.

#include <QGuiApplication>
#include <QRect>
#include <QScreen>
#include <QSize>
#include <QWidget>
#include <algorithm>

namespace PiDroid {

inline QSize fittedSize(const QWidget* w, const QSize& wanted)
{
    const QScreen* s = (w && w->screen()) ? w->screen()
                                          : QGuiApplication::primaryScreen();
    if (!s) return wanted;                      // no screen information
    const QRect avail = s->availableGeometry();
    const int frameW = 8;                       // side borders
    const int frameH = 40;                      // title bar and bottom border
    return QSize(std::min(wanted.width(),  std::max(avail.width()  - frameW, 200)),
                 std::min(wanted.height(), std::max(avail.height() - frameH, 150)));
}

} // namespace PiDroid
