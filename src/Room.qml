import QtQuick
import QtWebEngine

// noeis.io in this window, without its own bar, since the window's stands in
// for it, and in the theme's colours. You sign in to it once; that is kept in
// this app's own profile, apart from the desktop's connection. Any other site
// opens in the browser.
WebEngineView {
    id: view
    readonly property bool arrived: here(url)
    // The page leaves its plain wall clear, for the window to paint your background behind it.
    property bool clear: false
    // Behind a book, a room rests as you left it, unless it is still at something,
    // such as playing sound. Left long enough it gives its memory back, and
    // loads the same page again when you return.
    lifecycleState: recommendedState === WebEngineView.LifecycleState.Active ? recommendedState
        : rested ? WebEngineView.LifecycleState.Discarded : WebEngineView.LifecycleState.Frozen
    property bool rested: false
    onVisibleChanged: rested = false
    Timer {
        interval: 10 * 60 * 1000
        running: view.lifecycleState === WebEngineView.LifecycleState.Frozen
        onTriggered: view.rested = true
    }
    backgroundColor: clear ? "transparent" : theme.background

    function here(address) { return (address + "/").startsWith(site + "/") }
    function outside(address) { if (/^(https?|mailto):/.test(address)) Qt.openUrlExternally(address) }

    // noeis.io could not be reached, for a piece if it was one that was asked for.
    signal failed(string article, string passage)
    property bool lost: false
    function lose() {
        lost = true
        const named = name => (new RegExp("/library\\?(?:[^#]*&)?" + name + "=([0-9a-f]{24})").exec(String(url)) || ["", ""])[1]
        failed(named("articleId"), named("highlightId"))
    }
    onLoadingChanged: info => {
        if (info.status === WebEngineView.LoadSucceededStatus) {
            lost = false
            light()
        }
        else if (info.status === WebEngineView.LoadFailedStatus && info.errorDomain === WebEngineView.ConnectionErrorDomain) lose()
    }
    // The site, once here, turns its own pages, so it is asked whether it still can.
    onUrlChanged: if (visible && !loading && !lost) runJavaScript("navigator.onLine", online => { if (online === false) lose() })

    // What changed outside while it rested, it wears when it wakes.
    onLifecycleStateChanged: if (lifecycleState === WebEngineView.LifecycleState.Active) {
        colour()
        light()
    }

    // Where it is, as the site names it.
    readonly property string path: arrived ? String(url).slice(site.length).replace(/#.*/, "") : ""

    // Another room without loading the site again, once it is here.
    function go(path) {
        if (arrived && !loading && !lost)
            runJavaScript("history.pushState({}, '', " + JSON.stringify(path) + "); dispatchEvent(new PopStateEvent('popstate', {state: history.state}))")
        else {
            lost = false
            url = site + path + (path.includes("#") ? "" : "#" + theme.fragment)
        }
    }
    function search() { runJavaScript("document.querySelector('.topbar__search-trigger, .topbar [aria-label=\"Open command palette\"]')?.click()") }

    // The page's sky, if one hangs there, is the sky outside too, and stays so:
    // the page cannot learn the weather in here, and clears it.
    function light() {
        runJavaScript("(sky => { const page = document.documentElement, hang = () => Object.entries(window.noeisSky).forEach(([name, value]) => page.dataset[name] === value || (page.dataset[name] = value)); "
            + "if (!window.noeisSky) new MutationObserver(hang).observe(page, { attributeFilter: ['data-sky-light', 'data-sky-weather'] }); window.noeisSky = sky; hang() })("
            + JSON.stringify({ skyLight: sky.light, skyWeather: sky.weather }) + ")")
    }
    Connections {
        target: sky
        function onChanged() { view.light() }
    }

    Connections {
        target: theme
        function onChanged() { view.colour() }
    }
    function colour() {
        runJavaScript("new URLSearchParams(" + JSON.stringify(theme.fragment) + ").forEach((hex, name) => /^[0-9a-f]{6}$/i.test(hex) && document.documentElement.style.setProperty('--omarchy-' + name, '#' + hex))")
    }

    // The sign-in, another room's when there is one.
    property WebEngineProfile shared
    WebEngineProfilePrototype { id: kept; storageName: "noeis" }
    Component.onCompleted: profile = shared || kept.instance()  // not there to be had any sooner
    settings.javascriptCanAccessClipboard: true
    settings.scrollAnimatorEnabled: true

    // What noeis.io's bar says in passing, its work under way and Think's focus,
    // still shows, over the page's corner.
    userScripts.collection: [{
        name: "bar",
        injectionPoint: WebEngineScript.DocumentReady,
        sourceCode: "document.head.appendChild(document.createElement('style')).textContent = " + JSON.stringify(`
            :root, body.noeis-editorial, body.noeis-editorial:has(.work-notes) { --noeis-topbar-height: 0px !important; --topbar-height: 0px !important }
            body.noeis-editorial .app-shell-new__body.app-shell-new__body.app-shell-new__body:not(:has(.work-notes)) { padding-top: var(--noeis-topbar-air) !important }
            body.noeis-editorial .topbar { position: fixed !important; inset: 4px 12px auto auto !important; width: auto !important; min-height: 0 !important }
            .topbar, .topbar__content { padding: 0 !important }
            body.noeis-editorial .topbar.topbar, .topbar__content { background: none !important; border: 0 !important; box-shadow: none !important; backdrop-filter: none !important; pointer-events: none }
            .topbar::before, .topbar::after { display: none !important }
            .topbar .system-status, .topbar .think-focus-mode { pointer-events: auto }
            .topbar .system-status__trigger { width: auto !important; max-width: none !important; padding-inline: 8px !important }
            html { scrollbar-width: thin; scrollbar-color: #8886 transparent }
            .topbar__brand, .topbar__rooms, .topbar__primary-nav, .topbar__search-slot, .topbar__icon-button, .topbar__utility-button, .topbar__menu { display: none !important }`)
    }, {
        // The page says what is on its wall whenever it changes, even while you choose.
        name: "wall",
        injectionPoint: WebEngineScript.DocumentReady,
        sourceCode: "(() => { const tell = () => console.info('noeis-wall=' + document.documentElement.getAttribute('data-ui-wall')); new MutationObserver(tell).observe(document.documentElement, { attributeFilter: ['data-ui-wall'] }); tell() })()"
    }]
    onJavaScriptConsoleMessage: (level, message) => { if (message.startsWith("noeis-wall=")) clear = message === "noeis-wall=desktop" }

    onNavigationRequested: request => {
        if (!request.isMainFrame || here(request.url)) return
        request.reject()
        outside(request.url)
    }
    onNewWindowRequested: request => {
        if (here(request.requestedUrl)) url = request.requestedUrl
        else outside(request.requestedUrl)
    }
    Connections {
        target: view.profile
        function onDownloadRequested(download) { download.accept() }
    }
}
