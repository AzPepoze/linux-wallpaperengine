#ifndef WEB_QUICK_VIEW_H
#define WEB_QUICK_VIEW_H

#include <QQmlComponent>
#include <QQmlEngine>
#include <memory>
#include <string>

#include "wallpaper/web/web_ipc.h"

class QQuickItem;
class QQuickRenderControl;
class QQuickWindow;

namespace web_renderer {

// An invisible window's QML WebEngineView plus the objects that own it.
struct QuickWebView {
    std::unique_ptr<QQmlEngine> engine;
    std::unique_ptr<QQmlComponent> component;
    QQuickItem* item = nullptr;
    bool audio_muted_before_pause = false;
};

// Creates the QML WebEngineView with the Wallpaper Engine shim installed; empty on failure.
// entry_url is the document URL (loopback http, or file:// when the loopback server is unavailable).
QuickWebView createQuickWebView(QQuickWindow& window, const std::string& entry_url,
                                const std::string& user_properties_json, int fps);

// Runs one offscreen render pass (polish/beginFrame/sync/render/endFrame).
void renderQuickFrame(QQuickRenderControl& control);

// Forwards a control message to the window.
void sendQuickInput(QQuickWindow& window, const WebInputMessage& msg, uint32_t width, uint32_t height);

// Pausing mutes the page, hides it and sets the Frozen lifecycle; resuming restores the active state
// and the mute state.
void setQuickViewPaused(QuickWebView& view, bool paused);

// True when the page reports the Frozen lifecycle state.
bool quickViewFrozen(const QuickWebView& view);

}  // namespace web_renderer

#endif  // WEB_QUICK_VIEW_H
