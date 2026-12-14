#include "habb.h"

#include <QDir>
#include <QFile>
#include <QTimer>
#include <QDateTime>
#include <QBuffer>
#include <QMetaObject>
#include <QDebug>
#include <QNetworkRequest>

#include <bb/cascades/Container>
#include <bb/cascades/Label>
#include <bb/cascades/Page>
#include <bb/cascades/Sheet>
#include <bb/cascades/TitleBar>
#include <bb/cascades/ActionItem>
#include <bb/cascades/SystemDefaults>
#include <bb/cascades/Tab>
#include <bb/cascades/TabbedPane>
#include <bb/cascades/NavigationPane>
#include <bb/cascades/QmlDocument>
#include <bb/cascades/DropDown>
#include <bb/cascades/Option>
#include <bb/data/JsonDataAccess>

#include <QSignalMapper>

#include "version.h"
#include "settings.h"

using namespace bb::cascades;
using bb::data::JsonDataAccess;

static const int TodoRefreshDelayMs = 600;
// reload the layout from the server at most this often (ms)
static const qint64 LayoutCacheTtlMs = 6 * 3600 * 1000;

// The status bar is hidden unless the user turned it on previously.
static bool loadStatusBarVisible()
{
    return Settings::value(QLatin1String("statusbar")) == QLatin1String("on");
}

// C2: certificate verification is off by default — the phone's OpenSSL 1.0
// may not have the modern chain; the user can turn it on in Settings.
static bool loadVerifyTls()
{
    return Settings::value(QLatin1String("verifyTls")) == QLatin1String("on");
}
HaClient::HaClient(QObject *parent)
    : QObject(parent)
    , m_todoModel(new ArrayDataModel(this))
    , m_dashboardIndex(0)
    , m_pendingTodoLists(0)
    , m_todoRegroupTimer(0)
    , m_todoRegroupPending(false)
    , m_adminWs(0)
    , m_adminWsNextId(1)
    , m_todoGeneration(0)
    , m_todoLoadedOnce(false)
    , m_ws(0)
    , m_layoutFetching(false)
    , m_layoutStale(true)
    , m_wsNextId(1)
    , m_wsPending(0)
    , m_loggedIn(false)
    , m_root(0)
    , m_detailPage(0)
    , m_statusBarVisible(loadStatusBarVisible())
    , m_verifyTls(loadVerifyTls())
    , m_api(this)
    , m_pane(0)
    , m_dashTabMapper(0)
    , m_todoTabMapper(0)
    , m_lightBrightness(-1)
    , m_pendingLightPct(-1)
    , m_lightDebounce(0)
    , m_assistModel(new ArrayDataModel(this))
    , m_assistBusy(false)
    , m_pipelineWs(0)
    , m_pipelineFetching(false)
    , m_assistTabIndex(-1)
    , m_detailEntityId(QString())
    , m_liveWs(0)
    , m_pingTimer(0)
    , m_pongTimer(0)
    , m_liveRetrySec(0)
    , m_liveWsNextId(1)
    , m_liveAuthSent(false)
{
    qsrand(static_cast<uint>(QDateTime::currentMSecsSinceEpoch() & 0x7fffffff));
    m_api.setVerifyTls(m_verifyTls);
    // step 8: debounce the Completed regroup after done-toggles
    m_todoRegroupTimer = new QTimer(this);
    m_todoRegroupTimer->setSingleShot(true);
    connect(m_todoRegroupTimer, SIGNAL(timeout()), this, SLOT(regroupTodosSoon()));
    connect(this, SIGNAL(dashboardsChanged()), this, SLOT(rebuildTabs()));
    connect(this, SIGNAL(todoListsChanged()), this, SLOT(rebuildTabs()));
    // 5.2: slider drags spam setLightBrightness; one command per pause
    m_lightDebounce = new QTimer(this);
    m_lightDebounce->setSingleShot(true);
    m_lightDebounce->setInterval(400);
    connect(m_lightDebounce, SIGNAL(timeout()), this, SLOT(sendLightCommand()));
    // step 6: keep the live socket healthy — client ping, server pong
    // watchdog, reconnect with backoff when either side goes quiet
    m_pingTimer = new QTimer(this);
    m_pingTimer->setInterval(30 * 1000);
    connect(m_pingTimer, SIGNAL(timeout()), this, SLOT(sendLivePing()));
    m_pongTimer = new QTimer(this);
    m_pongTimer->setSingleShot(true);
    m_pongTimer->setInterval(15 * 1000);
    connect(m_pongTimer, SIGNAL(timeout()), this, SLOT(onLiveWsClosed()));
}

ArrayDataModel *HaClient::todoModel() { return m_todoModel; }
QString HaClient::status() const { return m_status; }
QString HaClient::todoStatus() const { return m_todoStatus; }

QVariantList HaClient::dashboards() const
{
    QVariantList list;
    const QVariantList dash = m_dashboards.toMap().value(QLatin1String("dashboards")).toList();
    for (int i = 0; i < dash.size(); ++i) {
        const QVariantMap d = dash.at(i).toMap();
        QVariantMap row;
        row[QLatin1String("index")] = i;
        row[QLatin1String("title")] = d.value(QLatin1String("title")).toString();
        row[QLatin1String("path")] = d.value(QLatin1String("path")).toString();
        row[QLatin1String("icon")] = d.value(QLatin1String("icon")).toString();
        list.append(row);
    }
    return list;
}

int HaClient::dashboardIndex() const { return m_dashboardIndex; }

QString HaClient::dashboardTitle() const
{
    // NB: dashboards() returns menu rows without views; the page heading
    // needs the raw dashboard map with its views
    const QVariantList dash = m_dashboards.toMap()
            .value(QLatin1String("dashboards")).toList();
    if (m_dashboardIndex >= 0 && m_dashboardIndex < dash.size())
        return Dash::firstViewTitle(dash.at(m_dashboardIndex).toMap());
    return QLatin1String("HABB");
}

QString HaClient::appVersion() const
{
    return QString::fromLatin1(HABB_VERSION);
}

void HaClient::toggleStatusBar()
{
    m_statusBarVisible = !m_statusBarVisible;
    Settings::setValue(QLatin1String("statusbar"),
                     m_statusBarVisible ? QLatin1String("on")
                                        : QLatin1String("off"));
    emit statusBarVisibleChanged();
    if (QObject *action = sender())
        action->setProperty("title", m_statusBarVisible
                            ? QVariant(QString::fromLatin1("Hide status bar"))
                            : QVariant(QString::fromLatin1("Show status bar")));
}

void HaClient::setVerifyTls(bool on)
{
    if (m_verifyTls == on)
        return;
    m_verifyTls = on;
    m_api.setVerifyTls(on);
    Settings::setValue(QLatin1String("verifyTls"),
                     on ? QLatin1String("on") : QLatin1String("off"));
    emit verifyTlsChanged();
}

// C2: Settings opens from the swipe-down menu; pushed on the active tab's
// NavigationPane like the detail pages, so it gets the native "<" back.
void HaClient::openSettings()
{
    Tab *tab = m_pane ? m_pane->activeTab() : 0;
    NavigationPane *nav = tab ? qobject_cast<NavigationPane *>(tab->content()) : 0;
    if (!nav) {
        qDebug() << "habb: openSettings: no NavigationPane on the active tab";
        return;
    }
    if (!m_settingsPage) {
        m_settingsPage = makePage("asset:///settings.qml");
        if (!m_settingsPage)
            return;
    }
    bool onStack = false;
    for (int i = 0; i < nav->count(); ++i) {
        if (nav->at(i) == m_settingsPage.data()) {
            onStack = true;
            break;
        }
    }
    if (!onStack)
        nav->push(m_settingsPage);
}

// About: pushed on the active tab's NavigationPane like the entity detail
// pages, so it gets the same native "<" back button (a Sheet has none).
void HaClient::showAbout()
{
    Tab *tab = m_pane ? m_pane->activeTab() : 0;
    NavigationPane *nav = tab ? qobject_cast<NavigationPane *>(tab->content()) : 0;
    if (!nav) {
        qDebug() << "habb: showAbout: no NavigationPane on the active tab";
        return;
    }
    if (!m_aboutPage) {
        m_aboutPage = makePage("asset:///about.qml");
        if (!m_aboutPage)
            return;
    }
    bool onStack = false;
    for (int i = 0; i < nav->count(); ++i) {
        if (nav->at(i) == m_aboutPage.data()) {
            onStack = true;
            break;
        }
    }
    if (!onStack)
        nav->push(m_aboutPage);
}

QString HaClient::todoListTitle() const
{
    for (int i = 0; i < m_todoEntities.size(); ++i) {
        const QVariantMap e = m_todoEntities.at(i).toMap();
        if (e.value(QLatin1String("entity_id")).toString() == m_selectedTodoList)
            return e.value(QLatin1String("name")).toString();
    }
    return QLatin1String("To-do");
}

QVariantList HaClient::todoLists() const
{
    return m_todoEntities;
}

void HaClient::setStatus(const QString &status)
{
    if (m_status != status) {
        m_status = status;
        emit statusChanged();
    }
}

void HaClient::setTodoStatus(const QString &status)
{
    if (m_todoStatus != status) {
        m_todoStatus = status;
        emit todoStatusChanged();
    }
}

void HaClient::saveCreds()
{
    Settings::saveCreds(m_url, m_token);
}

void HaClient::dropCreds()
{
    Settings::dropCreds();
}

// Credentials come from, in order: the already loaded values and the login
// flow's saved store. Nothing is bundled into the bar (C14): a .bar is a
// shareable zip, a token inside it would leak on every transfer.
bool HaClient::loadCreds(QString *url, QString *token, QString *error)
{
    if (!m_url.isEmpty()) { // already loaded
        *url = m_url;
        *token = m_token;
        return true;
    }
    qDebug() << "habb: loadCreds store=" << Settings::credsPath()
             << "cwd=" << QDir::currentPath()
             << "home=" << QDir::homePath();
    if (Settings::loadCreds(url, token)) {
        m_url = *url;
        m_token = *token;
        m_lastUrl = m_url;
        m_api.configure(m_url, m_token);
        return true;
    }
    *error = QLatin1String("not logged in");
    return false;
}

void HaClient::setLoggedIn(bool on)
{
    if (m_loggedIn != on) {
        m_loggedIn = on;
        emit loggedInChanged();
    }
    if (on)
        setLoginError(QString());
    updateLoginSheet();
}

void HaClient::attachRoot(QObject *root)
{
    m_root = root;
    m_pane = qobject_cast<TabbedPane *>(root);
    if (m_pane) {
        m_dashTabMapper = new QSignalMapper(this);
        m_todoTabMapper = new QSignalMapper(this);
        connect(m_dashTabMapper, SIGNAL(mapped(int)), this, SLOT(selectDashboard(int)));
        connect(m_todoTabMapper, SIGNAL(mapped(QString)), this, SLOT(selectTodoList(QString)));
        rebuildTabs();
    }
    updateLoginSheet();
}

// One page instance per tab; every page binds to the same HaClient models.
bb::cascades::Page *HaClient::makePage(const char *asset)
{
    QmlDocument *qml = QmlDocument::create(asset).parent(this);
    if (!qml || qml->hasErrors()) {
        qDebug() << "habb: makePage FAILED for" << asset;
        return 0;
    }
    Page *page = qml->createRootObject<Page>();
    if (!page)
        qDebug() << "habb: makePage: createRootObject failed for" << asset;
    return page;
}

// The left menu (tab drawer): one tab per dashboard, one per to-do list.
// Rebuilt only when the menu structure actually changes.
void HaClient::rebuildTabs()
{
    if (!m_pane)
        return;

    QString sig;
    const QVariantList dashes = dashboards();
    for (int i = 0; i < dashes.size(); ++i)
        sig += dashes.at(i).toMap().value(QLatin1String("title")).toString() + QLatin1Char('|');
    sig += QLatin1Char('#');
    for (int i = 0; i < m_todoEntities.size(); ++i)
        sig += m_todoEntities.at(i).toMap().value(QLatin1String("entity_id")).toString()
                + QLatin1Char(',');
    if (sig == m_tabsSignature)
        return;
    m_tabsSignature = sig;
    qDebug() << "habb: rebuildTabs:" << dashes.size() << "dashboards,"
             << m_todoEntities.size() << "todo lists";

    while (m_pane->count() > 0) {
        Tab *tab = m_pane->at(0);
        m_pane->remove(tab);
        tab->deleteLater();
    }
    m_todoSheets.clear();

    for (int i = 0; i < dashes.size(); ++i) {
        const QVariantMap d = dashes.at(i).toMap();
        Page *page = makePage("asset:///DashboardPage.qml");
        if (!page)
            continue;
        // C10: the page binds its own dashboard's model by index
        page->setProperty("dashIndex", i);
        // 5.2: the tab content is a NavigationPane so a light card can push
        // its brightness page (probed in step 0)
        NavigationPane *nav = NavigationPane::create();
        nav->push(page);
        Tab *tab = Tab::create();
        tab->setTitle(d.value(QLatin1String("title")).toString());
        tab->setImageSource(QUrl(Dash::iconAssetForMdi(
                d.value(QLatin1String("icon")).toString())));
        tab->setContent(nav);
        if (!nav->parent())
            nav->setParent(tab);
        connect(tab, SIGNAL(triggered()), m_dashTabMapper, SLOT(map()));
        m_dashTabMapper->setMapping(tab, i);
        m_pane->add(tab);
    }

    for (int i = 0; i < m_todoEntities.size(); ++i) {
        const QVariantMap e = m_todoEntities.at(i).toMap();
        Page *page = makePage("asset:///TodoPage.qml");
        if (!page)
            continue;
        Tab *tab = Tab::create();
        tab->setTitle(e.value(QLatin1String("name")).toString());
        tab->setImageSource(QUrl(Dash::iconAssetForMdi(
                e.value(QLatin1String("icon")).toString())));
        tab->setContent(page);
        if (!page->parent())
            page->setParent(tab);
        connect(tab, SIGNAL(triggered()), m_todoTabMapper, SLOT(map()));
        m_todoTabMapper->setMapping(tab, e.value(QLatin1String("entity_id")).toString());
        m_pane->add(tab);
        // remember the tab's edit sheet for todoOpenEditor (the page owns it;
        // QPointer clears itself when the tab is rebuilt)
        m_todoSheets.insert(e.value(QLatin1String("entity_id")).toString(),
                            page->findChild<QObject *>(QLatin1String("itemSheet")));
    }

    // the Assist tab (step 3): chat with the HA conversation agents
    {
        Page *page = makePage("asset:///AssistPage.qml");
        if (page) {
            m_assistPage = page;
            Tab *tab = Tab::create();
            tab->setTitle(QLatin1String("Assist"));
            tab->setImageSource(QUrl(Dash::iconAssetForMdi(
                    QLatin1String("mdi:comment-processing-outline"))));
            tab->setContent(page);
            if (!page->parent())
                page->setParent(tab);
            m_assistTabIndex = m_pane->count();
            m_pane->add(tab);
            connect(tab, SIGNAL(triggered()), this, SLOT(focusAssistInput()));
            rebuildPipelineMenu();
        } else {
            m_assistTabIndex = -1;
        }
    }

    if (m_pane->count() > 0)
        m_pane->setActiveTab(m_pane->at(0));
}

void HaClient::updateLoginSheet()
{
    if (!m_root)
        return;
    QObject *sheet = m_root->findChild<QObject*>("loginSheet");
    if (!sheet)
        return;
    QMetaObject::invokeMethod(sheet, m_loggedIn ? "close" : "open");
}

void HaClient::setLoginError(const QString &error)
{
    if (m_loginError != error) {
        m_loginError = error;
        emit loginErrorChanged();
    }
}

void HaClient::init()
{
    QString url, token, error;
    m_pipelineId = Settings::value(QLatin1String("pipeline"));
    if (loadCreds(&url, &token, &error)) {
        qDebug() << "habb: creds loaded, url=" << url;
        setLoggedIn(true);
        refresh();
        fetchPipelines();
        startLiveWs();
    } else {
        qDebug() << "habb: init -> login sheet (" << error << ")";
        setLoggedIn(false); // C++ opens the login sheet
    }
}

// GET /api/ with the given credentials; 200 means they work. C13: the client
// fields stay empty until the server confirmed the pair — a failed login must
// not leave a half-set m_url/m_token behind.
void HaClient::login(const QString &urlIn, const QString &token)
{
    const QString url = Dash::normalizeBaseUrl(urlIn);
    if (url.isEmpty() || token.trimmed().isEmpty()) {
        setLoginError(QLatin1String("URL and token are required"));
        return;
    }
    m_loginUrlPending = url;
    m_loginTokenPending = token.trimmed();
    m_lastUrl = url; // prefill for the next attempt, not a credential
    setLoginError(QLatin1String("checking..."));
    m_api.probe(m_loginUrlPending, m_loginTokenPending, this,
                SLOT(onLoginReply()), RequestTimeoutMs);
}

void HaClient::onLoginReply()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    if (!reply)
        return;
    reply->deleteLater();
    const QVariant status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
    if (reply->error() == QNetworkReply::NoError) {
        m_url = m_loginUrlPending;
        m_token = m_loginTokenPending;
        m_api.configure(m_url, m_token);
        saveCreds();
        setLoginError(QString());
        setLoggedIn(true);
        setStatus(QLatin1String("logged in"));
        refresh();
        fetchPipelines();
        startLiveWs();
    } else if (status.toInt() == 401) {
        setLoginError(QLatin1String("Invalid token (401)"));
    } else {
        setLoginError(QString::fromLatin1("HTTP %1: %2")
                      .arg(status.toString()).arg(reply->errorString()));
    }
    m_loginTokenPending.clear();
}

void HaClient::logout()
{
    m_pingTimer->stop();
    m_pongTimer->stop();
    if (m_liveWs) {
        disconnect(m_liveWs, SIGNAL(closed()), this, SLOT(onLiveWsClosed()));
        m_liveWs->stop();
        m_liveWs->deleteLater();
        m_liveWs = 0;
    }
    dropCreds();
    m_url.clear();
    m_token.clear();
    m_states.clear();
    m_todoEntities.clear();
    m_todoItems.clear();
    m_todoLoadedOnce = false;
    m_todoReloadPending = false;
    m_pendingTodoLists = 0;
    for (int i = 0; i < m_dashModels.size(); ++i)
        m_dashModels.at(i)->deleteLater();
    m_dashModels.clear();
    m_dashRows.clear();
    m_todoModel->clear();
    // C1: a different server has different dashboards — drop the layout and
    // its on-disk cache, not only the credentials.
    m_dashboards = QVariant();
    m_dashboardIndex = 0;
    m_selectedTodoList.clear();
    m_wsMeta.clear();
    m_wsConfigsById.clear();
    m_wsPending = 0;
    m_layoutFetching = false;
    m_layoutStale = true;
    m_wanted.clear();
    m_tabsSignature.clear();
    QFile::remove(QDir::homePath() + QLatin1String("/dashboards-cache.json"));
    emit dashboardsChanged(); // rebuildTabs() drops the stale tabs
    setLoggedIn(false);
    setStatus(QLatin1String("logged out"));
}

// Layout cache: {fetched_at: epoch-ms, dashboards: [...]} in the app data dir.
// The cached layout is always used (so the app works offline and starts fast);
// *stale says whether it is old enough to refetch.
bool HaClient::loadDashboardLayout(bool *stale)
{
    *stale = true;
    if (!m_dashboards.isNull()) { // already loaded this run
        *stale = m_layoutStale;
        return true;
    }
    const QString cache = QDir::homePath() + QLatin1String("/dashboards-cache.json");
    QFile file(cache);
    if (file.open(QIODevice::ReadOnly)) {
        JsonDataAccess jda;
        const QVariantMap root = jda.load(&file).toMap();
        if (!jda.hasError() && root.contains(QLatin1String("dashboards"))) {
            const qint64 at = root.value(QLatin1String("fetched_at")).toLongLong();
            m_dashboards = root;
            applyWanted();
            m_layoutStale = (at <= 0)
                    || (QDateTime::currentMSecsSinceEpoch() - at) > LayoutCacheTtlMs;
            *stale = m_layoutStale;
            return true;
        }
    }
    // fallback: a dashboards.json bundled into the bar (stale by definition)
    QFile bundled(QDir::currentPath() + QLatin1String("/app/native/assets/dashboards.json"));
    if (bundled.open(QIODevice::ReadOnly)) {
        JsonDataAccess jda;
        const QVariantMap root = jda.load(&bundled).toMap();
        if (!jda.hasError() && root.contains(QLatin1String("dashboards"))) {
            m_dashboards = root;
            applyWanted();
            return true;
        }
    }
    return false;
}

void HaClient::saveLayoutCache()
{
    QVariantMap root = m_dashboards.toMap();
    root[QLatin1String("fetched_at")] =
            QString::number(QDateTime::currentMSecsSinceEpoch());
    m_dashboards = root;
    QFile file(QDir::homePath() + QLatin1String("/dashboards-cache.json"));
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        JsonDataAccess jda;
        jda.save(QVariant(root), &file);
    }
}

// C9: entity ids of visible dashboards — the only ones whose full attributes
// are kept in m_states (970 entities of attributes would bloat the cache).
void HaClient::applyWanted()
{
    m_wanted = Dash::wantedEntities(
            m_dashboards.toMap().value(QLatin1String("dashboards")).toList());
}

// Replace the layout, rebuild the visible rows, remember to the cache.
void HaClient::applyDashboards(const QVariantList &dashboards)
{
    QVariantMap root;
    root[QLatin1String("dashboards")] = dashboards;
    m_dashboards = root;
    applyWanted();
    emit dashboardsChanged();
    rebuildDashModels(false); // new layout: full reset of every tab
    saveLayoutCache();
}

void HaClient::reloadLayout()
{
    if (m_url.isEmpty() || m_layoutFetching)
        return;
    m_layoutFetching = true;
    m_wsMeta.clear();
    m_wsConfigsById.clear();
    m_wsPending = 0;
    m_wsNextId = 1;
    if (!m_ws) {
        m_ws = new HaWs(this);
        connect(m_ws, SIGNAL(opened()), this, SLOT(onWsOpened()));
        connect(m_ws, SIGNAL(message(QString)), this, SLOT(onWsMessage(QString)));
        connect(m_ws, SIGNAL(failed(QString)), this, SLOT(onWsFailed(QString)));
    }
    setStatus(QLatin1String("fetching dashboards..."));
    m_ws->start(m_url, m_token);
}

void HaClient::onWsOpened()
{
    QVariantMap auth;
    auth[QLatin1String("type")] = QLatin1String("auth");
    auth[QLatin1String("access_token")] = m_token;
    m_ws->sendText(QString::fromUtf8(Dash::jsonBody(auth)));
}

void HaClient::onWsMessage(const QString &jsonIn)
{
    JsonDataAccess jda;
    QByteArray raw = jsonIn.toUtf8();
    QBuffer buffer(&raw);
    buffer.open(QIODevice::ReadOnly);
    const QVariantMap msg = jda.load(&buffer).toMap();
    const QString type = msg.value(QLatin1String("type")).toString();
    const int id = msg.value(QLatin1String("id")).toInt();

    if (type == QLatin1String("auth_required")) {
        onWsOpened();
        return;
    }
    if (type == QLatin1String("auth_ok")) {
        QVariantMap cmd;
        cmd[QLatin1String("id")] = 1;
        cmd[QLatin1String("type")] = QLatin1String("lovelace/dashboards/list");
        m_ws->sendText(QString::fromUtf8(Dash::jsonBody(cmd)));
        return;
    }
    if (type == QLatin1String("auth_invalid")) {
        onWsFailed(QLatin1String("token rejected by HA"));
        setLoginError(QLatin1String("Token rejected (401)"));
        setLoggedIn(false);
        return;
    }
    if (type != QLatin1String("result"))
        return;

    const bool success = msg.value(QLatin1String("success")).toBool();
    if (id == 1) { // dashboards list
        if (!success) { onWsFailed(QLatin1String("dashboards list failed")); return; }
        const QList<QVariant> list = msg.value(QLatin1String("result")).toList();
        const QList<QVariantMap> metas = Dash::dashboardMetas(list);
        m_wsMeta.clear();
        for (int i = 0; i < metas.size(); ++i)
            m_wsMeta.append(QVariant(metas.at(i)));
        m_wsPending = m_wsMeta.size();
        // the config responses carry ids 2..2+N-1, index = id - 2
        m_wsNextId = 2;
        for (int i = 0; i < m_wsMeta.size(); ++i) {
            QVariantMap cmd;
            cmd[QLatin1String("id")] = m_wsNextId++;
            cmd[QLatin1String("type")] = QLatin1String("lovelace/config");
            const QString path = m_wsMeta.at(i).toMap()
                    .value(QLatin1String("path")).toString();
            if (path != QLatin1String("lovelace"))
                cmd[QLatin1String("url_path")] = path;
            m_ws->sendText(QString::fromUtf8(Dash::jsonBody(cmd)));
        }
        return;
    }

    // a config response: the id (firstId + index) tells which dashboard it
    // belongs to — responses may arrive in any order (C4)
    const int index = id - 2;
    if (index < 0 || index >= m_wsMeta.size())
        return;
    m_wsConfigsById.insert(id, success
            ? msg.value(QLatin1String("result")).toMap()
            : QVariantMap()); // failed config: empty, keeps the index free
    if (--m_wsPending > 0)
        return;
    finishLayoutFetch();
}

void HaClient::finishLayoutFetch()
{
    m_layoutFetching = false;
    m_layoutStale = false;
    // put the responses back into the request order
    const QList<QVariantMap> configs = Dash::orderedConfigs(m_wsConfigsById, 2, m_wsMeta.size());
    QVariantList out;
    for (int i = 0; i < m_wsMeta.size(); ++i) {
        if (i >= configs.size())
            break;
        const QVariantMap config = configs.at(i);
        const QVariantMap meta = m_wsMeta.at(i).toMap();
        const QList<QVariant> views = config.value(QLatin1String("views")).toList();
        QVariantList outViews;
        for (int v = 0; v < views.size(); ++v) {
            QVariantMap outView;
            outView[QLatin1String("title")] = views.at(v).toMap()
                    .value(QLatin1String("title")).toString();
            outView[QLatin1String("sections")] =
                    Dash::flattenView(views.at(v).toMap());
            outViews.append(QVariant(outView));
        }
        if (outViews.isEmpty())
            continue; // panel-type dashboard (e.g. map): nothing to render
        out.append(QVariant(Dash::dashboardEntry(meta, outViews)));
    }
    if (out.isEmpty()) {
        setStatus(QLatin1String("no renderable dashboards found"));
        return;
    }
    m_ws->stop();
    applyDashboards(out);
    setStatus(QLatin1String("layout updated"));
}

void HaClient::onWsFailed(const QString &error)
{
    if (!m_layoutFetching)
        return;
    m_layoutFetching = false;
    m_ws->stop();
    if (m_dashboards.isNull())
        setStatus(QLatin1String("layout fetch failed: ") + error);
    else
        setStatus(QLatin1String("layout refresh failed, using cache"));
}

void HaClient::refresh()
{
    QString error;
    if (!loadCreds(&m_url, &m_token, &error)) {
        setStatus(error);
        return;
    }
    bool stale = false;
    if (!loadDashboardLayout(&stale)) {
        // nothing cached yet: the websocket fetch will build the rows
        setStatus(QLatin1String("fetching dashboards..."));
        getStates();
        reloadLayout();
        return;
    }
    setStatus(QLatin1String("loading..."));
    getStates();
    if (!m_todoEntities.isEmpty())
        loadTodos(); // step 8: Reload refreshes the todo lists too
    if (stale)
        reloadLayout();
}

void HaClient::callService(const QString &domain, const QString &service,
                           const QVariantMap &payload, const char *member)
{
    m_api.callService(domain, service, payload, this, member,
                      RequestTimeoutMs);
}

QNetworkReply *HaClient::post(const QString &path, const QByteArray &body,
                              const char *member, int timeoutMs)
{
    return m_api.post(path, body, this, member, timeoutMs);
}

// Replace the model content: per-index when the structure is the same
// (keeps the scroll position), clear+append otherwise.
void HaClient::syncModel(ArrayDataModel *model, const QList<QVariantMap> &rows, bool inPlace)
{
    if (inPlace && model->size() == rows.size()) {
        for (int i = 0; i < rows.size(); ++i) {
            if (model->value(i) != QVariant(rows.at(i)))
                model->replace(i, QVariant(rows.at(i)));
        }
    } else {
        model->clear();
        for (int i = 0; i < rows.size(); ++i)
            model->append(QVariant(rows.at(i)));
    }
}

// --- C10: one rows list + one ArrayDataModel per dashboard tab --------------

ArrayDataModel *HaClient::dashboardModel(int index) const
{
    return (index >= 0 && index < m_dashModels.size()) ? m_dashModels.at(index) : 0;
}

QString HaClient::dashboardTitleAt(int index) const
{
    const QVariantList dash = m_dashboards.toMap()
            .value(QLatin1String("dashboards")).toList();
    if (index >= 0 && index < dash.size())
        return Dash::firstViewTitle(dash.at(index).toMap());
    return QLatin1String("HABB");
}

// (Re)create the per-tab rows and models. inPlace per tab: when the row
// count did not change the model is updated by index, so the ListView keeps
// its scroll position.
void HaClient::rebuildDashModels(bool allowInPlace)
{
    const QVariantList dash = m_dashboards.toMap()
            .value(QLatin1String("dashboards")).toList();
    while (m_dashModels.size() < dash.size()) {
        m_dashModels.append(new ArrayDataModel(this));
        m_dashRows.append(QList<QVariantMap>());
    }
    while (m_dashModels.size() > dash.size()) {
        m_dashModels.last()->deleteLater();
        m_dashModels.removeLast();
        m_dashRows.removeLast();
    }
    for (int i = 0; i < dash.size(); ++i) {
        const QVariantList sections =
                Dash::dashboardSections(dash.at(i).toMap());
        const QList<QVariantMap> rows = Dash::buildRows(sections, m_states);
        syncModel(m_dashModels.at(i), rows, allowInPlace
                  && rows.size() == m_dashRows.at(i).size());
        m_dashRows[i] = rows;
    }
}

// Push a states delta (one live event or an optimistic card flip) into every
// tab's rows; only the tabs that actually changed are re-synced, in place.
void HaClient::applyStatesToDashboards(const QHash<QString, QVariantMap> &delta)
{
    for (int i = 0; i < m_dashModels.size(); ++i) {
        if (Dash::applyStates(&m_dashRows[i], delta) > 0)
            syncModel(m_dashModels.at(i), m_dashRows.at(i), true);
    }
}

void HaClient::rebuildDashboardRows()
{
    // C10: rows and models are maintained per dashboard tab
    rebuildDashModels(true);
}

void HaClient::selectDashboard(int index)
{
    // the tabs are native now; only track which one is open
    m_dashboardIndex = index;
    emit dashboardChanged();
}

// --- step 5: shared detail page (climate / media_player / vacuum) -----------

void HaClient::selectTodoList(const QString &entityId)
{
    if (m_selectedTodoList == entityId)
        return;
    m_selectedTodoList = entityId;
    emit todoSelectionChanged();
    rebuildTodoRows();
    if (!m_todoItems.contains(entityId))
        loadTodos(); // items of this list are not fetched yet
}

// To-do rows show only the selected list; with no selection the first one.
void HaClient::rebuildTodoRows()
{
    if (m_selectedTodoList.isEmpty() && !m_todoEntities.isEmpty()) {
        m_selectedTodoList = m_todoEntities.at(0).toMap()
                .value(QLatin1String("entity_id")).toString();
        emit todoSelectionChanged();
    }
    QVariantList entities;
    for (int i = 0; i < m_todoEntities.size(); ++i) {
        const QVariantMap e = m_todoEntities.at(i).toMap();
        if (m_selectedTodoList.isEmpty()
                || e.value(QLatin1String("entity_id")).toString() == m_selectedTodoList)
            entities.append(e);
    }
    const int before = m_todoRows.size();
    m_todoRows = Dash::buildTodoRows(entities, m_todoItems);
    syncModel(m_todoModel, m_todoRows, m_todoRows.size() == before);
    if ((m_todoRows.isEmpty()) != (before == 0))
        emit todoListsChanged(); // drives the todoEmpty property
}

void HaClient::getStates()
{
    m_api.get(QLatin1String("/api/states"), this, SLOT(onStatesReply()),
              RequestTimeoutMs);
}

void HaClient::onStatesReply()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    if (!reply)
        return;
    reply->deleteLater();

    if (reply->error() != QNetworkReply::NoError) {
        setStatus(QString::fromLatin1("HTTP error: %1").arg(reply->errorString()));
        const QVariant status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
        if (status.toInt() == 401) { // saved token stopped working
            setLoginError(QLatin1String("Token rejected (401), log in again"));
            setLoggedIn(false);
        }
        return;
    }

    JsonDataAccess jda;
    const QVariant list = jda.load(reply);
    if (jda.hasError()) {
        setStatus(QLatin1String("JSON: ") + jda.error().errorMessage());
        return;
    }

    m_states.clear();
    m_todoEntities.clear();
    const QList<QVariant> all = list.toList();
    for (int i = 0; i < all.size(); ++i) {
        const QVariantMap entity = all.at(i).toMap();
        const QString entityId = entity.value(QLatin1String("entity_id")).toString();
        if (entityId.isEmpty())
            continue;
        const QVariantMap attributes = entity.value(QLatin1String("attributes")).toMap();
        QVariantMap row;
        row[QLatin1String("state")] = entity.value(QLatin1String("state")).toString();
        row[QLatin1String("name")] = attributes.value(QLatin1String("friendly_name")).toString();
        row[QLatin1String("unit")] = attributes.value(QLatin1String("unit_of_measurement")).toString();
        // C9: full attributes only for entities on visible dashboards
        row[QLatin1String("attributes")] = m_wanted.contains(entityId)
                ? QVariant(attributes) : QVariant(QVariantMap());
        m_states.insert(entityId, row);

        if (entityId.startsWith(QLatin1String("todo."))) {
            QVariantMap todo;
            todo[QLatin1String("entity_id")] = entityId;
            todo[QLatin1String("name")] = row.value(QLatin1String("name"));
            const QString icon = attributes.value(QLatin1String("icon")).toString();
            todo[QLatin1String("icon")] = icon.isEmpty()
                    ? QVariant(QLatin1String("mdi:format-list-checks"))
                    : QVariant(icon);
            m_todoEntities.append(todo);
        }
    }

    rebuildDashModels(true); // same dashboard structure: in place per tab
    // the detail page shows the live card, not the snapshot from openDetail
    if (!m_detailEntityId.isEmpty())
        emit detailCardChanged();
    setStatus(QString::fromLatin1("%1 entities").arg(all.size()));
    qDebug() << "habb: states reply:" << all.size() << "entities,"
             << m_todoEntities.size() << "todo lists, pending"
             << m_pendingTodoLists << "reloadPending" << m_todoReloadPending
             << "loadedOnce" << m_todoLoadedOnce;

    if (m_pendingTodoLists == 0 && m_todoReloadPending) {
        m_todoReloadPending = false;
        loadTodos();
    } else if (m_pendingTodoLists == 0 && !m_todoLoadedOnce
               && !m_todoEntities.isEmpty()) {
        // First states fetch of the session: pull the to-do items so the
        // left menu gets its to-do tabs (they are built on todoListsChanged,
        // which only fires after the items arrive).
        loadTodos();
    }
}

// --- dashboard card toggle -------------------------------------------------

void HaClient::toggleCard(const QString &entityId, const QString &domain, bool on)
{
    const QString service = on ? QLatin1String("turn_on") : QLatin1String("turn_off");
    QVariantMap payload;
    payload[QLatin1String("entity_id")] = entityId;
    callService(domain, service, payload, SLOT(onServiceReply()));
    setStatus(QLatin1String("... ") + service + QLatin1Char(' ') + entityId);
    applyCardState(entityId, on ? "on" : "off"); // optimistic, refresh confirms
}

// Flip one entity's state in the local rows/model so the UI reacts instantly.
void HaClient::applyCardState(const QString &entityId, const QString &state)
{
    m_states[entityId][QLatin1String("state")] = state;
    // optimistic flip in every tab showing the entity; the display line is
    // kept in sync ("Off" -> "On")
    for (int t = 0; t < m_dashRows.size(); ++t) {
        bool changed = false;
        for (int i = 0; i < m_dashRows[t].size(); ++i) {
            QVariantMap row = m_dashRows[t].at(i);
            if (row.value(QLatin1String("ItemType")).toString() != QLatin1String("entity"))
                continue;
            QVariantMap card = row.value(QLatin1String("e")).toMap();
            if (card.value(QLatin1String("entity_id")).toString() != entityId)
                continue;
            card[QLatin1String("state")] = state;
            card[QLatin1String("display")] = Dash::formatState(card);
            row[QLatin1String("e")] = card;
            m_dashRows[t][i] = row;
            changed = true;
        }
        if (changed)
            syncModel(m_dashModels.at(t), m_dashRows.at(t), true);
    }
}

void HaClient::onServiceReply()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    if (!reply)
        return;
    reply->deleteLater();
    if (reply->error() != QNetworkReply::NoError) {
        setStatus(QString::fromLatin1("service error: %1").arg(reply->errorString()));
    }
    // HA applies the command asynchronously: refetch all states shortly after
    // (also reverts the optimistic state flip when the service failed).
    QTimer::singleShot(TodoRefreshDelayMs, this, SLOT(refresh()));
}

// 5.2: push the brightness page for a light. The page is created once and
// reused: the NavigationPane pops it natively with its back button, so the
// client never pops or deletes it — the stack is checked before pushing.
// (Earlier version popped+deleted and re-pushed: the stale m_lightPage then
// made the second open pop the dashboard itself, leaving a back-less page on
// an empty stack.)
void HaClient::openLightDetail(const QVariantMap &card)
{
    if (!card.value(QLatin1String("entity_id")).toString().startsWith(
                QLatin1String("light.")))
        return;
    m_lightCard = card;
    emit lightCardChanged();
    const int pct = Dash::brightnessPercent(card);
    m_lightBrightness = pct >= 0 ? pct
            : (card.value(QLatin1String("state")).toString() == QLatin1String("on")
               ? 100 : 0);
    emit lightBrightnessChanged();

    Tab *tab = m_pane ? m_pane->activeTab() : 0;
    NavigationPane *nav = tab ? qobject_cast<NavigationPane *>(tab->content()) : 0;
    if (!nav) {
        qDebug() << "habb: openLightDetail: no NavigationPane on the active tab";
        return;
    }
    if (!m_lightPage) {
        m_lightPage = makePage("asset:///light_detail.qml");
        if (!m_lightPage)
            return;
    }
    // push only when the page is not on this pane's stack already
    bool onStack = false;
    for (int i = 0; i < nav->count(); ++i) {
        if (nav->at(i) == m_lightPage.data()) {
            onStack = true;
            break;
        }
    }
    if (!onStack)
        nav->push(m_lightPage);
    // the slider's declarative binding dies on the first user drag (and
    // Qt.binding does not exist in Cascades QML), so re-sync on every open
    if (QObject *s = m_lightPage->findChild<QObject *>("brightnessSlider"))
        s->setProperty("value", m_lightBrightness);
}

// Pop the light detail page (its title bar back button, from QML). The page
// object itself stays alive for the next open.
void HaClient::closeLightDetail()
{
    m_lightDebounce->stop();
    m_pendingLightPct = -1;
    if (!m_lightPage)
        return;
    Tab *tab = m_pane ? m_pane->activeTab() : 0;
    NavigationPane *nav = tab ? qobject_cast<NavigationPane *>(tab->content()) : 0;
    if (!nav)
        return;
    for (int i = 0; i < nav->count(); ++i) {
        if (nav->at(i) == m_lightPage.data()) {
            nav->pop();
            return;
        }
    }
}

// Slider drags call this continuously; the debounce sends one command per
// pause. Optimistic: local state/attributes update immediately, refresh
// confirms.
void HaClient::setLightBrightness(int pct)
{
    if (m_lightCard.isEmpty() || pct == m_lightBrightness)
        return;
    m_lightBrightness = pct;
    emit lightBrightnessChanged();
    m_pendingLightPct = pct;
    m_lightDebounce->start();
}

void HaClient::sendLightCommand()
{
    if (m_lightCard.isEmpty() || m_pendingLightPct < 0)
        return;
    const QString entityId = m_lightCard.value(QLatin1String("entity_id")).toString();
    const int pct = m_pendingLightPct;
    m_pendingLightPct = -1;
    qDebug() << "habb: light brightness" << entityId << pct << "%";
    QVariantMap payload;
    payload[QLatin1String("entity_id")] = entityId;
    if (pct <= 0) {
        callService(QLatin1String("light"), QLatin1String("turn_off"), payload,
                    SLOT(onServiceReply()));
    } else {
        payload[QLatin1String("brightness_pct")] = pct;
        callService(QLatin1String("light"), QLatin1String("turn_on"), payload,
                    SLOT(onServiceReply()));
    }
    // optimistic local update: state + the brightness attribute the display
    // line is built from
    QVariantMap attrs = m_states.value(entityId)
            .value(QLatin1String("attributes")).toMap();
    if (pct <= 0) {
        applyCardState(entityId, "off");
        attrs.remove(QLatin1String("brightness"));
    } else {
        applyCardState(entityId, "on");
        attrs[QLatin1String("brightness")] =
                static_cast<int>(pct * 255 / 100.0 + 0.5);
    }
    m_states[entityId][QLatin1String("attributes")] = attrs;
    QHash<QString, QVariantMap> one;
    one.insert(entityId, m_states.value(entityId));
    applyStatesToDashboards(one);
}

QVariantMap HaClient::detailCard() const
{
    if (m_detailEntityId.isEmpty())
        return QVariantMap();
    return Dash::entityCard(m_detailEntityId, QString(), m_states);
}

// Push the detail page for climate / media_player / vacuum (Dash::
// detailPageDomain). The page object is created once and reused — the same
// contract as the light page: the NavigationPane pops it natively, the client
// never pops or deletes it, the stack is checked before pushing.
void HaClient::openDetail(const QVariantMap &card)
{
    const QString entityId = card.value(QLatin1String("entity_id")).toString();
    if (Dash::detailPageDomain(card.value(QLatin1String("domain")).toString())
            .isEmpty())
        return;
    m_detailEntityId = entityId;
    emit detailCardChanged();

    Tab *tab = m_pane ? m_pane->activeTab() : 0;
    NavigationPane *nav = tab ? qobject_cast<NavigationPane *>(tab->content()) : 0;
    if (!nav) {
        qDebug() << "habb: openDetail: no NavigationPane on the active tab";
        return;
    }
    if (!m_detailPage) {
        m_detailPage = makePage("asset:///entity_detail.qml");
        if (!m_detailPage)
            return;
    }
    bool onStack = false;
    for (int i = 0; i < nav->count(); ++i) {
        if (nav->at(i) == m_detailPage.data()) {
            onStack = true;
            break;
        }
    }
    if (!onStack)
        nav->push(m_detailPage);
    // media volume slider: same binding-loss story as the light page —
    // re-sync from the card's attributes on every open
    if (QObject *s = m_detailPage->findChild<QObject *>("volumeSlider")) {
        const QVariantMap attrs = card.value(QLatin1String("attributes")).toMap();
        const int vol = attrs.contains(QLatin1String("volume_level"))
                ? qRound(attrs.value(QLatin1String("volume_level")).toDouble() * 100.0)
                : 0;
        s->setProperty("value", vol);
    }
    rebuildDetailMenus();
}

// Generic service call from the detail page (and tap-to-run for scene /
// script / button rows). The reply handler refreshes the states.
void HaClient::service(const QString &domain, const QString &service,
                       const QVariantMap &payload)
{
    if (domain.isEmpty() || service.isEmpty())
        return;
    callService(domain, service, payload, SLOT(onServiceReply()));
    setStatus(QLatin1String("... ") + service);
}

// DropDowns on the detail page: hvac mode (climate), source (media_player),
// fan speed (vacuum). Filled from the current card's attributes; the current
// state/attribute is preselected. C++-built because DropDown has no
// addOption() in this QML runtime (the pipeline menu uses the same pattern).
void HaClient::rebuildDetailMenus()
{
    Page *page = m_detailPage.data();
    if (!page)
        return;
    const QVariantMap card = detailCard();
    if (card.isEmpty())
        return;
    const QString domain = card.value(QLatin1String("domain")).toString();
    QString key;
    QString ddName;
    if (domain == QLatin1String("climate")) {
        key = QLatin1String("hvac_modes");
        ddName = QLatin1String("hvacModeDropDown");
    } else if (domain == QLatin1String("media_player")) {
        key = QLatin1String("source_list");
        ddName = QLatin1String("sourceDropDown");
    } else if (domain == QLatin1String("vacuum")) {
        key = QLatin1String("fan_speed_list");
        ddName = QLatin1String("fanSpeedDropDown");
    }
    if (key.isEmpty())
        return;
    DropDown *dd = page->findChild<DropDown *>(ddName);
    if (!dd)
        return;
    const QVariantList options = Dash::attrStringList(card, key);
    const QVariantMap attrs = card.value(QLatin1String("attributes")).toMap();
    const QString current = domain == QLatin1String("vacuum")
            ? attrs.value(QLatin1String("fan_speed")).toString()
            : (domain == QLatin1String("media_player")
               ? attrs.value(QLatin1String("source")).toString()
               : card.value(QLatin1String("state")).toString());
    // rebuild: disconnect first so setSelectedIndex does not fire commands
    QObject::disconnect(dd, SIGNAL(selectedIndexChanged(int)),
                        this, SLOT(onDetailOptionSelected()));
    dd->removeAll();
    int selected = -1;
    for (int i = 0; i < options.size(); ++i) {
        const QString text = options.at(i).toString();
        Option *option = Option::create().text(text).parent(dd);
        dd->add(option);
        if (text == current)
            selected = i;
    }
    if (selected >= 0)
        dd->setSelectedIndex(selected);
    connect(dd, SIGNAL(selectedIndexChanged(int)),
            this, SLOT(onDetailOptionSelected()));
}

// A detail DropDown selection changed: map the DropDown back to its
// domain/service through the objectName.
void HaClient::onDetailOptionSelected()
{
    DropDown *dd = qobject_cast<DropDown *>(sender());
    if (!dd || m_detailEntityId.isEmpty())
        return;
    const QString name = dd->objectName();
    const QString value = dd->selectedOption()
            ? dd->selectedOption()->text() : QString();
    const QString entityId = m_detailEntityId;
    if (name == QLatin1String("hvacModeDropDown")) {
        QVariantMap payload;
        payload[QLatin1String("entity_id")] = entityId;
        payload[QLatin1String("hvac_mode")] = value;
        service(QLatin1String("climate"), QLatin1String("set_hvac_mode"), payload);
    } else if (name == QLatin1String("sourceDropDown")) {
        QVariantMap payload;
        payload[QLatin1String("entity_id")] = entityId;
        payload[QLatin1String("source")] = value;
        service(QLatin1String("media_player"), QLatin1String("select_source"), payload);
    } else if (name == QLatin1String("fanSpeedDropDown")) {
        QVariantMap payload;
        payload[QLatin1String("entity_id")] = entityId;
        payload[QLatin1String("fan_speed")] = value;
        service(QLatin1String("vacuum"), QLatin1String("set_fan_speed"), payload);
    }
}

// --- step 6: live updates ---------------------------------------------------

// Open the persistent live socket (after login/init). The layout socket is
// separate: its lifetime is one fetch.
void HaClient::startLiveWs()
{
    if (m_url.isEmpty())
        return;
    // drop any dead instance silently: its closed()/failed() must not
    // schedule another reconnect behind our back
    if (m_liveWs) {
        disconnect(m_liveWs, 0, this, 0);
        m_liveWs->stop();
        m_liveWs->deleteLater();
        m_liveWs = 0;
    }
    m_liveWsNextId = 1;
    m_liveRetrySec = 0;
    m_liveAuthSent = false;
    m_liveWs = new HaWs(this);
    connect(m_liveWs, SIGNAL(opened()), this, SLOT(onLiveWsOpened()));
    connect(m_liveWs, SIGNAL(message(QString)), this, SLOT(onLiveWsMessage(QString)));
    connect(m_liveWs, SIGNAL(failed(QString)), this, SLOT(onLiveWsFailed(QString)));
    connect(m_liveWs, SIGNAL(closed()), this, SLOT(onLiveWsClosed()));
    m_liveWs->start(m_url, m_token);
}

void HaClient::onLiveWsOpened()
{
    if (m_liveAuthSent)
        return; // auth_required also routes here; one auth per connection
    m_liveAuthSent = true;
    QVariantMap auth;
    auth[QLatin1String("type")] = QLatin1String("auth");
    auth[QLatin1String("access_token")] = m_token;
    m_liveWs->sendText(QString::fromUtf8(Dash::jsonBody(auth)));
}

void HaClient::onLiveWsMessage(const QString &jsonIn)
{
    JsonDataAccess jda;
    QByteArray raw = jsonIn.toUtf8();
    QBuffer buffer(&raw);
    buffer.open(QIODevice::ReadOnly);
    const QVariantMap msg = jda.load(&buffer).toMap();
    if (msg.isEmpty())
        return;
    const QString type = msg.value(QLatin1String("type")).toString();

    if (type == QLatin1String("auth_required")) { // server restart: auth again
        onLiveWsOpened();
        return;
    }
    if (type == QLatin1String("auth_ok")) {
        QVariantMap cmd;
        cmd[QLatin1String("id")] = m_liveWsNextId++;
        cmd[QLatin1String("type")] = QLatin1String("subscribe_events");
        cmd[QLatin1String("event_type")] = QLatin1String("state_changed");
        m_liveWs->sendText(QString::fromUtf8(Dash::jsonBody(cmd)));
        m_pingTimer->start();
        m_pongTimer->start(); // the auth_ok itself proves liveness
        qDebug() << "habb: live ws subscribed to state_changed";
        return;
    }
    if (type == QLatin1String("auth_invalid")) {
        m_pingTimer->stop();
        m_pongTimer->stop();
        setLoginError(QLatin1String("Token rejected (401)"));
        setLoggedIn(false);
        return;
    }
    if (type == QLatin1String("pong")) {
        m_pongTimer->start(); // restart the watchdog
        return;
    }
    if (type == QLatin1String("result")) {
        // subscription confirm / command errors are logged and ignored
        if (!msg.value(QLatin1String("success")).toBool())
            qDebug() << "habb: live ws command failed:" << jsonIn.left(200);
        return;
    }
    if (type != QLatin1String("event"))
        return;

    const QVariantMap row = Dash::stateChangedRow(msg);
    if (row.isEmpty())
        return;
    const QString entityId = row.value(QLatin1String("entity_id")).toString();
    // C9: attributes are only kept for the visible-dashboards set
    if (!m_wanted.contains(entityId))
        return;
    m_states.insert(entityId, row);
    // in-place row update: the tab lists keep their scroll positions
    QHash<QString, QVariantMap> one;
    one.insert(entityId, m_states.value(entityId));
    applyStatesToDashboards(one);
    if (entityId == m_detailEntityId)
        emit detailCardChanged();
    if (entityId == m_lightCard.value(QLatin1String("entity_id")).toString()) {
        m_lightCard = Dash::entityCard(entityId, m_lightCard
                .value(QLatin1String("custom_name")).toString(), m_states);
        emit lightCardChanged();
    }
}

// connection lost or pong watchdog fired: reconnect with backoff
void HaClient::onLiveWsClosed()
{
    // the watchdog timer has no sender; a stale socket does not reconnect
    if (sender() && sender() != m_liveWs)
        return;
    m_pingTimer->stop();
    m_pongTimer->stop();
    if (m_url.isEmpty())
        return;
    if (m_liveRetrySec == 0)
        m_liveRetrySec = 5;
    else if (m_liveRetrySec < 60)
        m_liveRetrySec *= 2;
    qDebug() << "habb: live ws closed, reconnect in" << m_liveRetrySec << "s";
    QTimer::singleShot(m_liveRetrySec * 1000, this, SLOT(startLiveWs()));
}

void HaClient::onLiveWsFailed(const QString &error)
{
    qDebug() << "habb: live ws failed:" << error;
    onLiveWsClosed();
}

// client heartbeat: without a pong the watchdog closes the socket
void HaClient::sendLivePing()
{
    if (!m_liveWs)
        return;
    QVariantMap ping;
    ping[QLatin1String("id")] = m_liveWsNextId++;
    ping[QLatin1String("type")] = QLatin1String("ping");
    m_liveWs->sendText(QString::fromUtf8(Dash::jsonBody(ping)));
}

// --- to-do ------------------------------------------------------------------

void HaClient::loadTodos()
{
    QString error;
    if (!loadCreds(&m_url, &m_token, &error)) {
        setTodoStatus(error);
        return;
    }
    if (m_todoEntities.isEmpty()) {
        // states not fetched yet (or no todo entities): get them first,
        // loadTodos() is called again from onStatesReply
        m_todoReloadPending = true;
        if (m_states.isEmpty())
            refresh();
        return;
    }
    setTodoStatus(QLatin1String("loading..."));
    m_todoItems.clear();
    m_todoLoadedOnce = true;
    ++m_todoGeneration; // C5: replies of an older load are dropped on arrival
    m_pendingTodoLists = m_todoEntities.size();
    qDebug() << "habb: loadTodos: fetching items of" << m_pendingTodoLists << "lists";
    for (int i = 0; i < m_todoEntities.size(); ++i) {
        const QString entityId = m_todoEntities.at(i).toMap()
                .value(QLatin1String("entity_id")).toString();
        QVariantMap payload;
        payload[QLatin1String("entity_id")] = entityId;
        QNetworkReply *reply = post("/api/services/todo/get_items?return_response",
                                    Dash::jsonBody(payload),
                                    SLOT(onTodoListReply()));
        reply->setProperty("todoGen", m_todoGeneration);
    }
}

void HaClient::onTodoListReply()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    if (!reply)
        return;
    reply->deleteLater();

    // C5: a reply from an older loadTodos generation — the item set was
    // cleared and refetched since; do not mix stale items back in and do
    // not touch the new load's pending counter
    if (reply->property("todoGen").toInt() != m_todoGeneration) {
        qDebug() << "habb: todo reply of a stale load dropped";
        return;
    }

    if (m_pendingTodoLists > 0)
        --m_pendingTodoLists;

    if (reply->error() != QNetworkReply::NoError)
        qDebug() << "habb: todo get_items error" << reply->error();

    if (reply->error() == QNetworkReply::NoError) {
        JsonDataAccess jda;
        const QVariantMap root = jda.load(reply).toMap();
        if (!jda.hasError()) {
            const QVariantMap perEntity = root.value(QLatin1String("service_response")).toMap();
            for (QVariantMap::const_iterator it = perEntity.begin(); it != perEntity.end(); ++it) {
                QList<QVariantMap> items;
                const QList<QVariant> raw = it.value().toMap()
                        .value(QLatin1String("items")).toList();
                for (int i = 0; i < raw.size(); ++i)
                    items.append(raw.at(i).toMap());
                m_todoItems.insert(it.key(), items);
            }
        }
    }

    if (m_pendingTodoLists > 0)
        return; // more lists are still coming

    // step 8: after done-toggles the regroup is debounced (regroupTodosSoon);
    // other reloads (add/rename/delete, explicit reload) rebuild at once
    if (m_todoRegroupPending)
        m_todoRegroupTimer->start(1000);
    else
        rebuildTodoRows();
    setTodoStatus(QLatin1String("ok"));
    emit todoListsChanged();
}

void HaClient::onTodoMutationReply()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    if (!reply)
        return;
    reply->deleteLater();
    if (reply->error() != QNetworkReply::NoError) {
        qDebug() << "habb: todo mutation failed" << reply->error()
                 << reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
        setTodoStatus(QString::fromLatin1("todo error: %1").arg(reply->errorString()));
        loadTodos(); // revert the optimistic flip
        return;
    }
    afterTodoMutation();
}

void HaClient::afterTodoMutation()
{
    // HA applies the mutation asynchronously; refetch states (the list's
    // counter) and then the items.
    QTimer::singleShot(TodoRefreshDelayMs, this, SLOT(refresh()));
    m_todoReloadPending = true;
    setTodoStatus(QLatin1String("ok, refreshing..."));
}

// Serialize a service payload without hand-built JSON: the escaper lives in
// dashboard.cpp (Dash::jsonBody) so the host tests cover it.

void HaClient::todoAddItem(const QString &entityId, const QString &summary,
                           const QString &description, const QString &due)
{
    QVariantMap payload;
    payload[QLatin1String("entity_id")] = entityId;
    payload[QLatin1String("item")] = summary;
    if (!description.isEmpty())
        payload[QLatin1String("description")] = description;
    // HA has two due fields: due_date ("2026-12-06") and due_datetime
    // ("2026-12-06T13:00:00+03:00"); a bare "due" is rejected with 400
    if (!due.isEmpty()) {
        if (due.contains(QLatin1Char('T')))
            payload[QLatin1String("due_datetime")] = due;
        else
            payload[QLatin1String("due_date")] = due;
    }
    callService(QLatin1String("todo"), QLatin1String("add_item"), payload,
                SLOT(onTodoMutationReply()));
}

void HaClient::todoToggle(const QString &entityId, const QString &uid, bool done)
{
    qDebug() << "habb: todoToggle" << entityId << uid << done;
    QVariantMap payload;
    payload[QLatin1String("entity_id")] = entityId;
    payload[QLatin1String("item")] = uid;
    payload[QLatin1String("status")] = done ? QLatin1String("completed")
                                            : QLatin1String("needs_action");
    callService(QLatin1String("todo"), QLatin1String("update_item"), payload,
                SLOT(onTodoMutationReply()));
    applyTodoDone(entityId, uid, done); // optimistic, loadTodos() confirms
}

// Flip one item's done flag in the local rows/model so the checkmark reacts
// instantly; the server reload keeps or reverts it.
void HaClient::applyTodoDone(const QString &entityId, const QString &uid, bool done)
{
    bool changed = false;
    for (int i = 0; i < m_todoRows.size(); ++i) {
        const QVariantMap row = m_todoRows.at(i);
        if (row.value(QLatin1String("entity_id")).toString() == entityId
                && row.value(QLatin1String("uid")).toString() == uid
                && row.value(QLatin1String("done")).toBool() != done) {
            QVariantMap out = row;
            out[QLatin1String("done")] = done;
            m_todoRows[i] = out;
            changed = true;
        }
    }
    if (changed) {
        syncModel(m_todoModel, m_todoRows, true);
        // step 8: the check flips now, the row moves to Completed only after
        // the debounce (regroupTodosSoon) — no list jumping on every tap
        m_todoRegroupPending = true;
        m_todoRegroupTimer->start(1000);
    }
}

void HaClient::regroupTodosSoon()
{
    // a loadTodos may be in flight (it clears m_todoItems at the start);
    // rebuilding then would flash "No items yet" — wait for it to land
    if (m_pendingTodoLists > 0) {
        m_todoRegroupPending = true;
        m_todoRegroupTimer->start(500);
        return;
    }
    m_todoRegroupPending = false;
    rebuildTodoRows();
}

void HaClient::todoOpenEditor(const QString &entityId, const QString &uid,
                              const QString &summary, const QString &description,
                              const QString &due)
{
    qDebug() << "habb: todoOpenEditor" << entityId << uid;
    QObject *sheet = m_todoSheets.value(entityId).data();
    if (!sheet) {
        qDebug() << "habb: todoOpenEditor: no sheet for" << entityId;
        return;
    }
    QVariantMap target;
    target[QLatin1String("entity_id")] = entityId;
    target[QLatin1String("uid")] = uid;
    sheet->setProperty("targetItem", target);
    // keep the DateTimePicker in sync: it keeps the previously picked value
    // across opens, which showed a stale date for every item. Done BEFORE
    // the text fields: resetValue()/setValue() fire the QML onValueChanged,
    // which rewrites itemDueField.text — the loop below has the final word.
    if (QObject *picker = sheet->findChild<QObject *>(QLatin1String("duePicker"))) {
        const QDateTime dt = QDateTime::fromString(due, Qt::ISODate);
        if (due.isEmpty() || !dt.isValid())
            QMetaObject::invokeMethod(picker, "resetValue");
        else
            picker->setProperty("value", dt);
    }
    struct Field { const char *name; const QString &value; };
    const Field fields[] = {
        { "itemField", summary },
        { "itemDescField", description },
        { "itemDueField", due },
    };
    for (int i = 0; i < 3; ++i) {
        QObject *field = sheet->findChild<QObject *>(QLatin1String(fields[i].name));
        if (field)
            field->setProperty("text", fields[i].value);
    }
    // show the picker only when the item has a due date; without one the
    // QML side shows the "Add due date" button instead
    if (QObject *dueField = sheet->findChild<QObject *>(QLatin1String("itemDueField")))
        dueField->setProperty("picking", !due.isEmpty());
    QMetaObject::invokeMethod(sheet, "open");
}

void HaClient::todoRename(const QString &entityId, const QString &uid,
                          const QString &summary, const QString &description,
                          const QString &due)
{
    QVariantMap payload;
    payload[QLatin1String("entity_id")] = entityId;
    payload[QLatin1String("item")] = uid;
    payload[QLatin1String("rename")] = summary;
    // always sent: an empty string clears a previously stored description
    payload[QLatin1String("description")] = description;
    // HA has two due fields (verified by probing the server): due_date for a
    // plain date, due_datetime for date+time; "due" is rejected with 400.
    // An empty due clears the stored value (due_date: null → 200).
    if (!due.isEmpty()) {
        if (due.contains(QLatin1Char('T')))
            payload[QLatin1String("due_datetime")] = due;
        else
            payload[QLatin1String("due_date")] = due;
    } else {
        payload[QLatin1String("due_date")] = QVariant(); // null: clear
    }
    callService(QLatin1String("todo"), QLatin1String("update_item"), payload,
                SLOT(onTodoMutationReply()));
}

void HaClient::todoDeleteItem(const QString &entityId, const QString &uid)
{
    QVariantMap payload;
    payload[QLatin1String("entity_id")] = entityId;
    payload[QLatin1String("item")] = uid;
    callService(QLatin1String("todo"), QLatin1String("remove_item"), payload,
                SLOT(onTodoMutationReply()));
}

// Remove every completed item of the selected list ("delete completed").
void HaClient::todoDeleteCompleted()
{
    const QList<QVariantMap> list = m_todoItems.value(m_selectedTodoList);
    int queued = 0;
    for (int i = 0; i < list.size(); ++i) {
        if (list.at(i).value(QLatin1String("status")).toString() == QLatin1String("completed")) {
            todoDeleteItem(m_selectedTodoList,
                           list.at(i).value(QLatin1String("uid")).toString());
            ++queued;
        }
    }
    if (queued == 0)
        setTodoStatus(QLatin1String("nothing completed"));
}

// A new list is a local_todo config entry, created through the config flow:
// create the flow, then answer its single form field (todo_list_name).
// --- step 8: delete a whole to-do list -------------------------------------
// HA has no REST service for this: the list is a config entry (local_todo /
// shopping_list) and the UI deletes it via config_entries/remove over the
// websocket. One-shot socket: list the entries, match by title, remove.

void HaClient::todoDeleteList(const QString &entityId)
{
    QString title;
    for (int i = 0; i < m_todoEntities.size(); ++i) {
        const QVariantMap e = m_todoEntities.at(i).toMap();
        if (e.value(QLatin1String("entity_id")).toString() == entityId) {
            title = e.value(QLatin1String("name")).toString();
            break;
        }
    }
    if (title.isEmpty()) {
        setTodoStatus(QLatin1String("unknown list"));
        return;
    }
    if (m_adminWs) {
        disconnect(m_adminWs, 0, this, 0);
        m_adminWs->stop();
        m_adminWs->deleteLater();
        m_adminWs = 0;
    }
    m_adminDeleteTitle = title;
    m_adminWsNextId = 1;
    m_adminWs = new HaWs(this);
    connect(m_adminWs, SIGNAL(opened()), this, SLOT(onAdminWsOpened()));
    connect(m_adminWs, SIGNAL(message(QString)), this, SLOT(onAdminWsMessage(QString)));
    connect(m_adminWs, SIGNAL(failed(QString)), this, SLOT(onAdminWsFailed(QString)));
    connect(m_adminWs, SIGNAL(closed()), this, SLOT(onAdminWsClosed()));
    setTodoStatus(QLatin1String("deleting list..."));
    m_adminWs->start(m_url, m_token);
}

void HaClient::onAdminWsOpened()
{
    QVariantMap auth;
    auth[QLatin1String("type")] = QLatin1String("auth");
    auth[QLatin1String("access_token")] = m_token;
    m_adminWs->sendText(QString::fromUtf8(Dash::jsonBody(auth)));
}

void HaClient::onAdminWsMessage(const QString &jsonIn)
{
    JsonDataAccess jda;
    QByteArray raw = jsonIn.toUtf8();
    QBuffer buffer(&raw);
    buffer.open(QIODevice::ReadOnly);
    const QVariantMap msg = jda.load(&buffer).toMap();
    if (msg.isEmpty())
        return;
    const QString type = msg.value(QLatin1String("type")).toString();

    if (type == QLatin1String("auth_ok")) {
        QVariantMap cmd;
        cmd[QLatin1String("id")] = m_adminWsNextId++;
        cmd[QLatin1String("type")] = QLatin1String("config_entries/list");
        m_adminWs->sendText(QString::fromUtf8(Dash::jsonBody(cmd)));
        return;
    }
    if (type != QLatin1String("result"))
        return;
    const int id = msg.value(QLatin1String("id")).toInt();
    if (id == 1) {
        if (!msg.value(QLatin1String("success")).toBool()) {
            setTodoStatus(QLatin1String("delete failed: list not readable"));
            m_adminWs->stop();
            return;
        }
        const QString entryId = Dash::findTodoListEntryId(
                    msg.value(QLatin1String("result")).toList(), m_adminDeleteTitle);
        if (entryId.isEmpty()) {
            setTodoStatus(QLatin1String("delete failed: no config entry for ")
                          + m_adminDeleteTitle);
            m_adminWs->stop();
            return;
        }
        QVariantMap cmd;
        cmd[QLatin1String("id")] = m_adminWsNextId++;
        cmd[QLatin1String("type")] = QLatin1String("config_entries/remove");
        cmd[QLatin1String("entry_id")] = entryId;
        m_adminWs->sendText(QString::fromUtf8(Dash::jsonBody(cmd)));
        return;
    }
    if (id == 2) {
        if (msg.value(QLatin1String("success")).toBool()) {
            setTodoStatus(QLatin1String("list deleted"));
            refresh(); // states + todo lists drop the removed entity
        } else {
            setTodoStatus(QLatin1String("delete failed"));
        }
        m_adminWs->stop();
        return;
    }
}

void HaClient::onAdminWsFailed(const QString &error)
{
    qDebug() << "habb: admin ws failed:" << error;
    setTodoStatus(QLatin1String("delete failed: ") + error);
}

void HaClient::onAdminWsClosed()
{
    if (sender() == m_adminWs) {
        m_adminWs->deleteLater();
        m_adminWs = 0;
    }
}

void HaClient::todoNewList(const QString &title)
{
    m_newListTitle = title;
    QVariantMap flow;
    flow[QLatin1String("handler")] = QLatin1String("local_todo");
    post("/api/config/config_entries/flow", Dash::jsonBody(flow),
         SLOT(onFlowCreateReply()));
}

void HaClient::onFlowCreateReply()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    if (!reply)
        return;
    reply->deleteLater();
    JsonDataAccess jda;
    const QVariantMap root = jda.load(reply).toMap();
    m_newListFlowId = root.value(QLatin1String("flow_id")).toString();
    if (reply->error() != QNetworkReply::NoError || m_newListFlowId.isEmpty()) {
        setTodoStatus(QLatin1String("new list: flow failed"));
        return;
    }
    QVariantMap form;
    form[QLatin1String("todo_list_name")] = m_newListTitle;
    post("/api/config/config_entries/flow/" + m_newListFlowId, Dash::jsonBody(form),
         SLOT(onFlowFinishReply()));
}

void HaClient::onFlowFinishReply()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    if (!reply)
        return;
    reply->deleteLater();
    if (reply->error() != QNetworkReply::NoError) {
        setTodoStatus(QLatin1String("new list failed"));
        return;
    }
    setTodoStatus(QLatin1String("list created"));
    afterTodoMutation();
}

// --- Assist (step 3) ---------------------------------------------------------

void HaClient::setAssistBusy(bool busy)
{
    if (m_assistBusy != busy) {
        m_assistBusy = busy;
        emit assistBusyChanged();
    }
}

// The pipeline row in effect: the selected one, or the preferred one when
// nothing is selected. 0 when the list is not loaded yet.
QVariantMap HaClient::effectivePipeline() const
{
    const QString want = m_pipelineId.isEmpty() ? m_preferredPipelineId : m_pipelineId;
    for (int i = 0; i < m_pipelines.size(); ++i) {
        const QVariantMap p = m_pipelines.at(i).toMap();
        if (p.value(QLatin1String("id")).toString() == want)
            return p;
    }
    if (m_pipelineId.isEmpty() && !m_pipelines.isEmpty())
        return m_pipelines.at(0).toMap(); // no preferred id known: first one
    return QVariantMap();
}

void HaClient::assistSend(const QString &textIn)
{
    const QString text = textIn.trimmed();
    if (text.isEmpty() || m_assistBusy) {
        return;
    }
    QVariantMap row;
    row[QLatin1String("role")] = QLatin1String("user");
    row[QLatin1String("text")] = text;
    m_assistModel->append(QVariant(row));
    scrollToAssistEnd();
    setAssistBusy(true);

    QVariantMap payload;
    payload[QLatin1String("text")] = text;
    if (!m_assistConversationId.isEmpty())
        payload[QLatin1String("conversation_id")] = m_assistConversationId;
    // always name the pipeline explicitly and send its language: the local
    // intents pipeline matches by language (probed from the host: without
    // "language" the RU intents do not match and HA answers "Sorry, I
    // couldn't understand that")
    const QVariantMap pipeline = effectivePipeline();
    if (!pipeline.isEmpty()) {
        const QString agentId = pipeline.value(QLatin1String("agent_id")).toString();
        if (!agentId.isEmpty())
            payload[QLatin1String("agent_id")] = agentId;
        const QString lang = pipeline.value(QLatin1String("language")).toString();
        if (!lang.isEmpty() && lang != QLatin1String("*"))
            payload[QLatin1String("language")] = lang;
    }
    // LLM agents can think for a while: 90 s instead of the 20 s default
    post(QLatin1String("/api/conversation/process"), Dash::jsonBody(payload),
         SLOT(onAssistReply()), 90 * 1000);
}

void HaClient::onAssistReply()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    if (!reply)
        return;
    reply->deleteLater();
    setAssistBusy(false);

    QString text;
    if (reply->error() != QNetworkReply::NoError) {
        text = QString::fromLatin1("request failed: %1").arg(reply->errorString());
    } else {
        JsonDataAccess jda;
        const QVariantMap root = jda.load(reply).toMap();
        if (jda.hasError()) {
            text = QLatin1String("bad response: ") + jda.error().errorMessage();
        } else {
            text = Dash::assistSpeech(root, &m_assistConversationId);
            if (text.isEmpty())
                text = QLatin1String("(empty answer)");
        }
    }
    QVariantMap row;
    row[QLatin1String("role")] = QLatin1String("assistant");
    row[QLatin1String("text")] = text;
    m_assistModel->append(QVariant(row));
    scrollToAssistEnd();
}

// keep the newest bubble visible (the ListView lives in QML)
void HaClient::scrollToAssistEnd()
{
    Page *page = m_assistPage.data();
    if (!page)
        return;
    QObject *list = page->findChild<QObject *>(QLatin1String("assistBubbles"));
    if (!list || m_assistModel->size() <= 0)
        return;
    QVariantList path;
    path << (m_assistModel->size() - 1);
    QMetaObject::invokeMethod(list, "scrollToItem", Q_ARG(QVariantList, path));
}

void HaClient::assistNewChat()
{
    m_assistModel->clear();
    m_assistConversationId.clear();
}

void HaClient::selectPipeline(const QString &id)
{
    if (m_pipelineId == id)
        return;
    m_pipelineId = id;
    Settings::setValue(QLatin1String("pipeline"), id);
    // a conversation belongs to one agent: switching resets the chat
    m_assistConversationId.clear();
    emit pipelinesChanged();
}

void HaClient::openAssist()
{
    if (m_pane && m_assistTabIndex >= 0 && m_assistTabIndex < m_pane->count()) {
        m_pane->setActiveTab(m_pane->at(m_assistTabIndex));
        focusAssistInput();
    }
}

// put the cursor into the request field so typing starts right away
void HaClient::focusAssistInput()
{
    Page *page = m_assistPage.data();
    if (!page)
        return;
    QObject *input = page->findChild<QObject *>(QLatin1String("assistInput"));
    if (input)
        QMetaObject::invokeMethod(input, "requestFocus");
}

// One-shot websocket fetch of the pipeline list (the pipelines are only
// reachable over the websocket, not REST).
void HaClient::fetchPipelines()
{
    if (m_url.isEmpty() || m_pipelineFetching)
        return;
    m_pipelineFetching = true;
    if (!m_pipelineWs) {
        m_pipelineWs = new HaWs(this);
        connect(m_pipelineWs, SIGNAL(opened()), this, SLOT(onPipelineWsOpened()));
        connect(m_pipelineWs, SIGNAL(message(QString)),
                this, SLOT(onPipelineWsMessage(QString)));
        connect(m_pipelineWs, SIGNAL(failed(QString)),
                this, SLOT(onPipelineWsFailed(QString)));
    }
    m_pipelineWs->start(m_url, m_token);
}

void HaClient::onPipelineWsOpened()
{
    QVariantMap auth;
    auth[QLatin1String("type")] = QLatin1String("auth");
    auth[QLatin1String("access_token")] = m_token;
    m_pipelineWs->sendText(QString::fromUtf8(Dash::jsonBody(auth)));
}

void HaClient::onPipelineWsMessage(const QString &jsonIn)
{
    JsonDataAccess jda;
    QByteArray raw = jsonIn.toUtf8();
    QBuffer buffer(&raw);
    buffer.open(QIODevice::ReadOnly);
    const QVariantMap msg = jda.load(&buffer).toMap();
    const QString type = msg.value(QLatin1String("type")).toString();

    if (type == QLatin1String("auth_required")) {
        onPipelineWsOpened();
        return;
    }
    if (type == QLatin1String("auth_ok")) {
        QVariantMap cmd;
        cmd[QLatin1String("id")] = 1;
        cmd[QLatin1String("type")] = QLatin1String("assist_pipeline/pipeline/list");
        m_pipelineWs->sendText(QString::fromUtf8(Dash::jsonBody(cmd)));
        return;
    }
    if (type == QLatin1String("auth_invalid")) {
        onPipelineWsFailed(QLatin1String("token rejected by HA"));
        return;
    }
    if (type != QLatin1String("result") || !msg.value(QLatin1String("success")).toBool())
        return;

    const QVariantMap result = msg.value(QLatin1String("result")).toMap();
    QList<QVariantMap> rows = Dash::pipelineRows(result);
    m_preferredPipelineId = result.value(QLatin1String("preferred_pipeline")).toString();
    // drop a saved selection that no longer exists
    if (!m_pipelineId.isEmpty()) {
        bool exists = false;
        for (int i = 0; i < rows.size(); ++i) {
            if (rows.at(i).value(QLatin1String("id")).toString() == m_pipelineId) {
                exists = true;
                break;
            }
        }
        if (!exists) {
            m_pipelineId.clear();
            Settings::setValue(QLatin1String("pipeline"), QString());
        }
    }
    m_pipelines.clear();
    for (int i = 0; i < rows.size(); ++i)
        m_pipelines.append(QVariant(rows.at(i)));
    m_pipelineFetching = false;
    m_pipelineWs->stop();
    emit pipelinesChanged();
}

void HaClient::onPipelineWsFailed(const QString &error)
{
    m_pipelineFetching = false;
    if (m_pipelineWs)
        m_pipelineWs->stop();
    qDebug() << "habb: pipeline list failed:" << error;
    setStatus(QLatin1String("assistant list failed: ") + error);
}

// Refill the Assist page's DropDown from m_pipelines; keeps the saved
// selection (falls back to the preferred pipeline).
void HaClient::rebuildPipelineMenu()
{
    Page *page = m_assistPage.data();
    if (!page)
        return;
    DropDown *dd = page->findChild<DropDown *>(QLatin1String("pipelineDropDown"));
    if (!dd)
        return;
    QObject::disconnect(dd, SIGNAL(selectedIndexChanged(int)),
                        this, SLOT(onPipelineSelected(int)));
    dd->removeAll();
    int selected = 0;
    for (int i = 0; i < m_pipelines.size(); ++i) {
        const QVariantMap p = m_pipelines.at(i).toMap();
        const QString id = p.value(QLatin1String("id")).toString();
        // DropDown has no addOption(): the options list property is
        // QDeclarativeListProperty, so the option is parented to the DropDown
        // and added through the plain add() slot
        Option *option = Option::create()
                .text(p.value(QLatin1String("name")).toString())
                .value(id).parent(dd);
        dd->add(option);
        if (id == (m_pipelineId.isEmpty() ? m_preferredPipelineId : m_pipelineId))
            selected = i;
    }
    dd->setSelectedIndex(selected);
    connect(dd, SIGNAL(selectedIndexChanged(int)),
            this, SLOT(onPipelineSelected(int)));
}

void HaClient::onPipelineSelected(int index)
{
    if (index < 0 || index >= m_pipelines.size())
        return;
    selectPipeline(m_pipelines.at(index).toMap()
                   .value(QLatin1String("id")).toString());
}
