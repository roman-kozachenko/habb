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
#include <bb/data/JsonDataAccess>

#include <QSignalMapper>

#include "version.h"

using namespace bb::cascades;
using bb::data::JsonDataAccess;

static const int TodoRefreshDelayMs = 600;
// reload the layout from the server at most this often (ms)
static const qint64 LayoutCacheTtlMs = 6 * 3600 * 1000;

// Where the login flow persists the credentials (the app's data directory,
// survives updates).
static QString credsStorePath()
{
    return QDir::homePath() + QLatin1String("/.habb-creds");
}

// Tiny key:value settings file next to the creds store (status bar
// visibility and other UI preferences; survives restarts).
static QString settingsStorePath()
{
    return QDir::homePath() + QLatin1String("/.habb-settings");
}

static QString settingsValue(const QString &key)
{
    QFile file(settingsStorePath());
    if (!file.open(QIODevice::ReadOnly))
        return QString();
    while (!file.atEnd()) {
        const QString line = QString::fromUtf8(file.readLine()).trimmed();
        if (line.startsWith(key + QLatin1Char(':')))
            return line.mid(key.length() + 1).trimmed();
    }
    return QString();
}

static void settingsSetValue(const QString &key, const QString &value)
{
    // rewrite the file, replacing (or appending) the key line
    QStringList lines;
    QFile in(settingsStorePath());
    if (in.open(QIODevice::ReadOnly)) {
        while (!in.atEnd())
            lines.append(QString::fromUtf8(in.readLine()).trimmed());
    }
    bool replaced = false;
    for (int i = 0; i < lines.size(); ++i) {
        if (lines.at(i).startsWith(key + QLatin1Char(':'))) {
            lines[i] = key + QLatin1Char(':') + value;
            replaced = true;
        }
    }
    if (!replaced)
        lines.append(key + QLatin1Char(':') + value);
    QFile out(settingsStorePath());
    if (out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        for (int i = 0; i < lines.size(); ++i)
            out.write((lines.at(i) + QLatin1Char('\n')).toUtf8());
    }
}

// The status bar is hidden unless the user turned it on previously.
static bool loadStatusBarVisible()
{
    return settingsValue(QLatin1String("statusbar")) == QLatin1String("on");
}
HaClient::HaClient(QObject *parent)
    : QObject(parent)
    , m_model(new ArrayDataModel(this))
    , m_todoModel(new ArrayDataModel(this))
    , m_probeModel(new ArrayDataModel(this))
    , m_dashboardIndex(0)
    , m_pendingTodoLists(0)
    , m_todoLoadedOnce(false)
    , m_ws(0)
    , m_layoutFetching(false)
    , m_layoutStale(true)
    , m_wsNextId(1)
    , m_wsPending(0)
    , m_loggedIn(false)
    , m_root(0)
    , m_aboutSheet(0)
    , m_statusBarVisible(loadStatusBarVisible())
    , m_pane(0)
    , m_dashTabMapper(0)
    , m_todoTabMapper(0)
{
    qsrand(static_cast<uint>(QDateTime::currentMSecsSinceEpoch() & 0x7fffffff));
    connect(this, SIGNAL(dashboardsChanged()), this, SLOT(rebuildTabs()));
    connect(this, SIGNAL(todoListsChanged()), this, SLOT(rebuildTabs()));
}

ArrayDataModel *HaClient::model() { return m_model; }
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
    settingsSetValue(QLatin1String("statusbar"),
                     m_statusBarVisible ? QLatin1String("on")
                                        : QLatin1String("off"));
    emit statusBarVisibleChanged();
    if (QObject *action = sender())
        action->setProperty("title", m_statusBarVisible
                            ? QVariant(QString::fromLatin1("Hide status bar"))
                            : QVariant(QString::fromLatin1("Show status bar")));
}

void HaClient::showAbout()
{
    if (!m_aboutSheet) {
        m_aboutSheet = Sheet::create().parent(this);
        Page *page = Page::create();
        TitleBar *bar = TitleBar::create()
                .title(QString::fromLatin1("About"));
        ActionItem *close = ActionItem::create().title("Close");
        QObject::connect(close, SIGNAL(triggered()), m_aboutSheet, SLOT(close()));
        bar->setDismissAction(close);
        page->setTitleBar(bar);

        Container *box = Container::create()
                .top(24).left(24).right(24)
                .horizontal(HorizontalAlignment::Fill);
        Label *name = Label::create().text("HABB");
        name->textStyle()->setBase(SystemDefaults::TextStyles::bigText());
        name->textStyle()->setFontWeight(FontWeight::Bold);
        Label *ver = Label::create()
                .text(QString::fromLatin1("version ") + appVersion());
        Label *desc = Label::create()
                .text("Home Assistant client for BlackBerry 10");
        desc->textStyle()->setColor(Color::Gray);
        Label *url = Label::create().text("server: " + m_url);
        url->textStyle()->setColor(Color::Gray);
        box->add(name);
        box->add(ver);
        box->add(desc);
        box->add(url);
        page->setContent(box);
        m_aboutSheet->setContent(page);
    }
    m_aboutSheet->open();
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

// The minimal creds file: "url: <value>" and "token: <value>" lines.
static bool parseCredsFile(const QString &path, QString *url, QString *token)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    while (!file.atEnd()) {
        const QString line = QString::fromUtf8(file.readLine()).trimmed();
        if (line.startsWith(QLatin1String("url:")))
            *url = line.mid(4).trimmed();
        else if (line.startsWith(QLatin1String("token:")))
            *token = line.mid(6).trimmed();
    }
    return !url->isEmpty() && !token->isEmpty();
}



void HaClient::saveCreds()
{
    QFile file(credsStorePath());
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        file.write(QString::fromLatin1("url: %1\ntoken: %2\n")
                   .arg(m_url, m_token).toUtf8());
    }
}

void HaClient::dropCreds()
{
    QFile::remove(credsStorePath());
}

// Credentials come from, in order: the already loaded values, the login
// flow's saved store, and finally the creds.yaml bundled into the bar
// (which then migrates into the store).
bool HaClient::loadCreds(QString *url, QString *token, QString *error)
{
    if (!m_url.isEmpty()) { // already loaded
        *url = m_url;
        *token = m_token;
        return true;
    }
    qDebug() << "habb: loadCreds store=" << credsStorePath()
             << "cwd=" << QDir::currentPath()
             << "home=" << QDir::homePath();
    if (parseCredsFile(credsStorePath(), url, token)) {
        m_url = *url;
        m_token = *token;
        m_lastUrl = m_url;
        return true;
    }
    const QString bundled = QDir::currentPath() + QLatin1String("/app/native/assets/creds.yaml");
    if (parseCredsFile(bundled, url, token)) {
        m_url = *url;
        m_token = *token;
        m_lastUrl = m_url;
        saveCreds(); // migrate into the persistent store
        return true;
    }
    *error = QLatin1String("not logged in");
    qDebug() << "habb: no creds, bundled exists="
             << QFile::exists(QDir::currentPath() + QLatin1String("/app/native/assets/creds.yaml"));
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

// --- step 0 probe (temporary): controls check page ---------------------------

// Load one probe section asset; on failure append a visible FAILED label.
static void probeAddSection(Container *sections, const char *name)
{
    const QString asset = QString::fromLatin1("asset:///probe_%1.qml").arg(name);
    QmlDocument *qml = QmlDocument::create(asset.toUtf8().constData()).parent(sections);
    if (!qml || qml->hasErrors()) {
        qDebug() << "habb: probe section" << name << "FAILED (qml errors)";
        Label *fail = Label::create().text(QString::fromLatin1("%1: FAILED (see log)")
                                           .arg(name));
        sections->add(fail);
        return;
    }
    Container *section = qml->createRootObject<Container>();
    if (!section) {
        qDebug() << "habb: probe section" << name << "FAILED (root type)";
        Label *fail = Label::create().text(QString::fromLatin1("%1: FAILED (root)")
                                           .arg(name));
        sections->add(fail);
        return;
    }
    sections->add(section);
    qDebug() << "habb: probe section" << name << "ok";
}

// The probe tab: a NavigationPane (built in C++) whose first page carries one
// section per probed control.
NavigationPane *HaClient::makeProbePane()
{
    QmlDocument *qml = QmlDocument::create("asset:///probe.qml").parent(this);
    if (!qml || qml->hasErrors()) {
        qDebug() << "habb: probe.qml FAILED";
        return 0;
    }
    NavigationPane *pane = qml->createRootObject<NavigationPane>();
    if (!pane) {
        qDebug() << "habb: probe: createRootObject<NavigationPane> FAILED";
        return 0;
    }
    Container *sections = pane->findChild<Container *>("probeSections");
    if (!sections) {
        qDebug() << "habb: probe: probeSections container not found";
        return pane;
    }
    static const char *names[] = { "toggle", "slider", "dropdown",
                                   "datetime", "toast", "activity" };
    for (int i = 0; i < (int)(sizeof(names) / sizeof(names[0])); ++i)
        probeAddSection(sections, names[i]);
    return pane;
}

void HaClient::probePush()
{
    NavigationPane *pane = qobject_cast<NavigationPane *>(m_probePane.data());
    if (!pane) {
        qDebug() << "habb: probePush: no pane";
        return;
    }
    QmlDocument *qml = QmlDocument::create("asset:///probe_pushed.qml").parent(this);
    if (!qml || qml->hasErrors()) {
        qDebug() << "habb: probe_pushed.qml FAILED";
        return;
    }
    Page *page = qml->createRootObject<Page>();
    if (!page) {
        qDebug() << "habb: probePush: createRootObject failed";
        return;
    }
    pane->push(page);
    qDebug() << "habb: probePush: page pushed";
}

void HaClient::probeLog(const QString &msg)
{
    qDebug() << "habb: probe:" << msg;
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
        Tab *tab = Tab::create();
        tab->setTitle(d.value(QLatin1String("title")).toString());
        tab->setImageSource(QUrl(Dash::iconAssetForMdi(
                d.value(QLatin1String("icon")).toString())));
        tab->setContent(page);
        if (!page->parent())
            page->setParent(tab);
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

    if (m_pane->count() > 0)
        m_pane->setActiveTab(m_pane->at(0));
    appendProbeTab(); // step 0 probe (temporary)
}

// The step 0 probe tab (temporary) is appended on every rebuild so it is
// always reachable from the drawer.
void HaClient::appendProbeTab()
{
    if (m_probeModel->isEmpty()) {
        QVariantMap r1;
        r1[QLatin1String("title")] = QLatin1String("row one");
        QVariantMap r2;
        r2[QLatin1String("title")] = QLatin1String("row two");
        m_probeModel->append(QVariantList() << r1 << r2);
    }
    NavigationPane *probe = makeProbePane();
    if (!probe)
        return;
    m_probePane = probe;
    Tab *tab = Tab::create();
    tab->setTitle(QLatin1String("Probe"));
    tab->setImageSource(QUrl("asset:///images/plus.png"));
    tab->setContent(probe);
    if (!probe->parent())
        probe->setParent(tab);
    m_pane->add(tab);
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
    if (loadCreds(&url, &token, &error)) {
        qDebug() << "habb: creds loaded, url=" << url;
        setLoggedIn(true);
        refresh();
    } else {
        qDebug() << "habb: init -> login sheet (" << error << ")";
        setLoggedIn(false); // C++ opens the login sheet
    }
}

// GET /api/ with the given credentials; 200 means they work.
void HaClient::login(const QString &urlIn, const QString &token)
{
    const QString url = Dash::normalizeBaseUrl(urlIn);
    if (url.isEmpty() || token.trimmed().isEmpty()) {
        setLoginError(QLatin1String("URL and token are required"));
        return;
    }
    m_url = url;
    m_lastUrl = url;
    m_token = token.trimmed();
    setLoginError(QLatin1String("checking..."));
    QNetworkRequest request(QUrl(m_url + QLatin1String("/api/")));
    request.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());
    QNetworkReply *reply = m_nam.get(request);
    connect(reply, SIGNAL(sslErrors(QList<QSslError>)), reply, SLOT(ignoreSslErrors()));
    connect(reply, SIGNAL(finished()), this, SLOT(onLoginReply()));
}

void HaClient::onLoginReply()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    if (!reply)
        return;
    reply->deleteLater();
    const QVariant status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
    if (reply->error() == QNetworkReply::NoError) {
        saveCreds();
        setLoginError(QString());
        setLoggedIn(true);
        setStatus(QLatin1String("logged in"));
        refresh();
    } else if (status.toInt() == 401) {
        setLoginError(QLatin1String("Invalid token (401)"));
        m_token.clear();
    } else {
        setLoginError(QString::fromLatin1("HTTP %1: %2")
                      .arg(status.toString()).arg(reply->errorString()));
    }
}

void HaClient::logout()
{
    dropCreds();
    m_url.clear();
    m_token.clear();
    m_states.clear();
    m_todoEntities.clear();
    m_todoItems.clear();
    m_todoLoadedOnce = false;
    m_todoReloadPending = false;
    m_pendingTodoLists = 0;
    m_model->clear();
    m_todoModel->clear();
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

// Replace the layout, rebuild the visible rows, remember to the cache.
void HaClient::applyDashboards(const QVariantList &dashboards)
{
    QVariantMap root;
    root[QLatin1String("dashboards")] = dashboards;
    m_dashboards = root;
    emit dashboardsChanged();
    rebuildDashboardRows();
    m_rows = Dash::buildRows(m_sections, m_states);
    syncModel(m_model, m_rows, false);
    saveLayoutCache();
}

void HaClient::reloadLayout()
{
    if (m_url.isEmpty() || m_layoutFetching)
        return;
    m_layoutFetching = true;
    m_wsMeta.clear();
    m_wsConfigs.clear();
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
    m_ws->sendText(QString::fromLatin1("{\"type\":\"auth\",\"access_token\":\"%1\"}")
                   .arg(m_token));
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
        m_ws->sendText(QString::fromLatin1("{\"type\":\"auth\",\"access_token\":\"%1\"}")
                       .arg(m_token));
        return;
    }
    if (type == QLatin1String("auth_ok")) {
        m_ws->sendText(QString::fromLatin1("{\"id\":1,\"type\":\"lovelace/dashboards/list\"}"));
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
            const QString path = m_wsMeta.at(i).toMap()
                    .value(QLatin1String("path")).toString();
            if (path == QLatin1String("lovelace")) {
                m_ws->sendText(QString::fromLatin1("{\"id\":%1,\"type\":\"lovelace/config\"}")
                               .arg(m_wsNextId++));
            } else {
                m_ws->sendText(QString::fromLatin1(
                        "{\"id\":%1,\"type\":\"lovelace/config\",\"url_path\":\"%2\"}")
                        .arg(m_wsNextId++).arg(path));
            }
        }
        return;
    }

    // a config response: id - 2 is the index in m_wsMeta
    const int index = id - 2;
    if (index < 0 || index >= m_wsMeta.size())
        return;
    if (success)
        m_wsConfigs.append(msg.value(QLatin1String("result")).toMap());
    else
        m_wsConfigs.append(QVariantMap()); // keep index alignment
    if (--m_wsPending > 0)
        return;
    finishLayoutFetch();
}

void HaClient::finishLayoutFetch()
{
    m_layoutFetching = false;
    m_layoutStale = false;
    QVariantList out;
    for (int i = 0; i < m_wsMeta.size(); ++i) {
        if (i >= m_wsConfigs.size())
            break;
        const QVariantMap config = m_wsConfigs.at(i);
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
    if (stale)
        reloadLayout();
}

void HaClient::sslIgnore(QNetworkReply *reply)
{
    // The user's own server; the phone's OpenSSL 1.0 may not have the modern
    // chain. Don't do this for third-party hosts.
    reply->ignoreSslErrors();
}

void HaClient::post(const QString &path, const QByteArray &body, const char *member)
{
    qDebug() << "habb: post" << (m_url + path);
    QNetworkRequest request(QUrl(m_url + path));
    request.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());
    request.setRawHeader("Content-Type", "application/json");
    QNetworkReply *reply = m_nam.post(request, body);
    connect(reply, SIGNAL(sslErrors(QList<QSslError>)), reply, SLOT(ignoreSslErrors()));
    connect(reply, SIGNAL(finished()), this, member);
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

void HaClient::rebuildDashboardRows()
{
    const QVariantList dash = m_dashboards.toMap().value(QLatin1String("dashboards")).toList();
    if (m_dashboardIndex >= dash.size())
        m_dashboardIndex = 0;
    if (dash.isEmpty()) {
        m_sections.clear();
        return;
    }
    const QVariantMap d = dash.at(m_dashboardIndex).toMap();
    m_sections = Dash::dashboardSections(d);
}

void HaClient::selectDashboard(int index)
{
    if (index == m_dashboardIndex)
        return;
    m_dashboardIndex = index;
    emit dashboardChanged();
    rebuildDashboardRows();
    m_rows = Dash::buildRows(m_sections, m_states);
    syncModel(m_model, m_rows, false);
    // states are cached; rows are already fresh
    setStatus(QLatin1String("dashboard switched"));
}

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
}

void HaClient::getStates()
{
    qDebug() << "habb: getStates" << (m_url + "/api/states");
    QNetworkRequest request(QUrl(m_url + "/api/states"));
    request.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());
    QNetworkReply *reply = m_nam.get(request);
    connect(reply, SIGNAL(sslErrors(QList<QSslError>)), reply, SLOT(ignoreSslErrors()));
    connect(reply, SIGNAL(finished()), this, SLOT(onStatesReply()));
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

    rebuildDashboardRows();
    const int before = m_rows.size();
    m_rows = Dash::buildRows(m_sections, m_states);
    syncModel(m_model, m_rows, m_rows.size() == before);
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
    const QString body = QString::fromLatin1("{\"entity_id\":\"%1\"}").arg(entityId);
    post("/api/services/" + domain + "/" + service, body.toUtf8(), SLOT(onServiceReply()));
    setStatus(QLatin1String("... ") + service + QLatin1Char(' ') + entityId);
    applyCardState(entityId, on ? "on" : "off"); // optimistic, refresh confirms
}

// Flip one entity's state in the local rows/model so the UI reacts instantly.
void HaClient::applyCardState(const QString &entityId, const QString &state)
{
    m_states[entityId][QLatin1String("state")] = state;
    bool changed = false;
    for (int i = 0; i < m_rows.size(); ++i) {
        const QVariantMap row = m_rows.at(i);
        if (row.value(QLatin1String("ItemType")).toString() != QLatin1String("entity"))
            continue;
        QVariantMap card = row.value(QLatin1String("e")).toMap();
        if (card.value(QLatin1String("entity_id")).toString() != entityId)
            continue;
        QVariantMap out = row;
        card[QLatin1String("state")] = state;
        out[QLatin1String("e")] = card;
        m_rows[i] = out;
        changed = true;
    }
    if (changed)
        syncModel(m_model, m_rows, true);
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
    m_pendingTodoLists = m_todoEntities.size();
    qDebug() << "habb: loadTodos: fetching items of" << m_pendingTodoLists << "lists";
    for (int i = 0; i < m_todoEntities.size(); ++i) {
        const QString entityId = m_todoEntities.at(i).toMap()
                .value(QLatin1String("entity_id")).toString();
        const QString body = QString::fromLatin1("{\"entity_id\":\"%1\"}").arg(entityId);
        post("/api/services/todo/get_items?return_response", body.toUtf8(), SLOT(onTodoListReply()));
    }
}

void HaClient::onTodoListReply()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    if (!reply)
        return;
    reply->deleteLater();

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

// Serialize a service payload without hand-built JSON (descriptions may
// contain quotes and newlines).
static QByteArray jsonBody(const QVariantMap &payload)
{
    QByteArray out;
    QBuffer buf(&out);
    buf.open(QIODevice::WriteOnly);
    JsonDataAccess jda;
    jda.save(QVariant(payload), &buf);
    return out;
}

void HaClient::todoAddItem(const QString &entityId, const QString &summary,
                           const QString &description, const QString &due)
{
    QVariantMap payload;
    payload[QLatin1String("entity_id")] = entityId;
    payload[QLatin1String("item")] = summary;
    if (!description.isEmpty())
        payload[QLatin1String("description")] = description;
    if (!due.isEmpty())
        payload[QLatin1String("due")] = due;
    post("/api/services/todo/add_item", jsonBody(payload), SLOT(onTodoMutationReply()));
}

void HaClient::todoToggle(const QString &entityId, const QString &uid, bool done)
{
    qDebug() << "habb: todoToggle" << entityId << uid << done;
    const QString body = QString::fromLatin1("{\"entity_id\":\"%1\",\"item\":\"%2\",\"status\":\"%3\"}")
            .arg(entityId, uid, done ? QLatin1String("completed") : QLatin1String("needs_action"));
    post("/api/services/todo/update_item", body.toUtf8(), SLOT(onTodoMutationReply()));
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
    if (changed)
        syncModel(m_todoModel, m_todoRows, true);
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
    if (!description.isEmpty())
        payload[QLatin1String("description")] = description;
    if (!due.isEmpty())
        payload[QLatin1String("due")] = due;
    post("/api/services/todo/update_item", jsonBody(payload), SLOT(onTodoMutationReply()));
}

void HaClient::todoDeleteItem(const QString &entityId, const QString &uid)
{
    const QString body = QString::fromLatin1("{\"entity_id\":\"%1\",\"item\":\"%2\"}")
            .arg(entityId, uid);
    post("/api/services/todo/remove_item", body.toUtf8(), SLOT(onTodoMutationReply()));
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
void HaClient::todoNewList(const QString &title)
{
    m_newListTitle = title;
    post("/api/config/config_entries/flow",
         QString::fromLatin1("{\"handler\":\"local_todo\"}").toUtf8(), SLOT(onFlowCreateReply()));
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
    const QString body = QString::fromLatin1("{\"todo_list_name\":\"%1\"}").arg(m_newListTitle);
    post("/api/config/config_entries/flow/" + m_newListFlowId, body.toUtf8(),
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
