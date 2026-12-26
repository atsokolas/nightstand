#pragma once

class QQuickWindow;

// `omarchy agent look app` sees a window without a display: it names a file in
// OMARCHY_LOOK_SCREENSHOT, and perhaps a size and the keys to press first.
namespace Look {
bool asked();
// Draws the window there once it has settled, and quits.
void at(QQuickWindow *window);
}
