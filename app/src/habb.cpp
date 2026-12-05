#include "habb.h"

#include <QDir>
#include <QFile>
#include <QTimer>
#include <QNetworkRequest>

#include <bb/data/JsonDataAccess>

using namespace bb::cascades;
using bb::data::JsonDataAccess;

static const int TodoRefreshDelayMs = 600;

HaClient::HaClient(QObject *parent)
    : QObject(parent)
    , m_model(new ArrayDataModel(this))
    , m_todoModel(new ArrayDataModel(this))
    , m_dashboardIndex(0)
    , m_pendingTodoLists(0)
    , m_loggedIn(false)
{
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
        list.append(row);
    }
    return list;
}

int HaClient::dashboardIndex() const { return m_dashboardIndex; }

QVariantList HaClient::todoLists() const
{
    return m_todoEntities;
}

QString HaClient::editText() const { return m_editText; }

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

// Where the login flow persists the credentials (the app's data directory,
// survives updates).
static QString credsStorePath()
{
    return QDir::homePath() + QLatin1String("/.habb-creds");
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
        setLoggedIn(true);
        refresh();
    } else {
        setLoggedIn(false); // QML opens the login sheet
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
    m_model->clear();
    m_todoModel->clear();
    setLoggedIn(false);
    setStatus(QLatin1String("logged out"));
}

bool HaClient::loadDashboardLayout()
{
    if (!m_dashboards.isNull())
        return true;
    QFile file(QDir::currentPath() + "/app/native/assets/dashboards.json");
    if (!file.open(QIODevice::ReadOnly))
        return false;
    JsonDataAccess jda;
    m_dashboards = jda.load(&file);
    return !jda.hasError() && m_dashboards.canConvert<QVariantMap>();
}

void HaClient::sslIgnore(QNetworkReply *reply)
{
    // The user's own server; the phone's OpenSSL 1.0 may not have the modern
    // chain. Don't do this for third-party hosts.
    reply->ignoreSslErrors();
}

void HaClient::post(const QString &path, const QByteArray &body, const char *member)
{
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
    m_sections.clear();
    const QList<QVariant> views = d.value(QLatin1String("views")).toList();
    for (int v = 0; v < views.size(); ++v) {
        const QVariantMap view = views.at(v).toMap();
        QVariantMap header;
        header[QLatin1String("ItemType")] = QLatin1String("header");
        header[QLatin1String("title")] = view.value(QLatin1String("title")).toString();
        header[QLatin1String("is_view")] = true;
        m_sections.append(QVariant(header)); // a pseudo-section carrying the view title
        QList<QVariant> sections = view.value(QLatin1String("sections")).toList();
        for (int s = 0; s < sections.size(); ++s)
            m_sections.append(sections.at(s));
    }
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

void HaClient::refresh()
{
    QString error;
    if (!loadCreds(&m_url, &m_token, &error)) {
        setStatus(error);
        return;
    }
    if (!loadDashboardLayout()) {
        setStatus(QLatin1String("dashboards.json not found: run scripts/fetch-dashboards.py"));
        return;
    }
    setStatus(QLatin1String("loading..."));
    getStates();
}

void HaClient::getStates()
{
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
            m_todoEntities.append(todo);
        }
    }

    rebuildDashboardRows();
    const int before = m_rows.size();
    m_rows = Dash::buildRows(m_sections, m_states);
    syncModel(m_model, m_rows, m_rows.size() == before);
    setStatus(QString::fromLatin1("%1 entities").arg(all.size()));

    if (m_pendingTodoLists == 0 && m_todoReloadPending) {
        m_todoReloadPending = false;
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
}

void HaClient::onServiceReply()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    if (!reply)
        return;
    reply->deleteLater();
    if (reply->error() != QNetworkReply::NoError) {
        setStatus(QString::fromLatin1("service error: %1").arg(reply->errorString()));
        return;
    }
    // HA applies the command asynchronously: refetch all states shortly after.
    setStatus(QLatin1String("ok, refreshing..."));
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
    m_pendingTodoLists = m_todoEntities.size();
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

    const int before = m_todoRows.size();
    m_todoRows = Dash::buildTodoRows(m_todoEntities, m_todoItems);
    syncModel(m_todoModel, m_todoRows, m_todoRows.size() == before);
    setTodoStatus(QLatin1String("ok"));
    emit todoListsChanged();
}

void HaClient::afterTodoMutation()
{
    // HA applies the mutation asynchronously; refetch states (the list's
    // counter) and then the items.
    QTimer::singleShot(TodoRefreshDelayMs, this, SLOT(refresh()));
    m_todoReloadPending = true;
    setTodoStatus(QLatin1String("ok, refreshing..."));
}

void HaClient::todoAddItem(const QString &entityId, const QString &summary)
{
    const QString body = QString::fromLatin1("{\"entity_id\":\"%1\",\"item\":\"%2\"}")
            .arg(entityId, summary);
    post("/api/services/todo/add_item", body.toUtf8(), SLOT(onTodoMutationReply()));
}

void HaClient::todoToggle(const QString &entityId, const QString &uid, bool done)
{
    const QString body = QString::fromLatin1("{\"entity_id\":\"%1\",\"item\":\"%2\",\"status\":\"%3\"}")
            .arg(entityId, uid, done ? QLatin1String("completed") : QLatin1String("needs_action"));
    post("/api/services/todo/update_item", body.toUtf8(), SLOT(onTodoMutationReply()));
}

void HaClient::todoRename(const QString &entityId, const QString &uid, const QString &summary)
{
    const QString body = QString::fromLatin1("{\"entity_id\":\"%1\",\"item\":\"%2\",\"rename\":\"%3\"}")
            .arg(entityId, uid, summary);
    post("/api/services/todo/update_item", body.toUtf8(), SLOT(onTodoMutationReply()));
}

void HaClient::todoDeleteItem(const QString &entityId, const QString &uid)
{
    const QString body = QString::fromLatin1("{\"entity_id\":\"%1\",\"item\":\"%2\"}")
            .arg(entityId, uid);
    post("/api/services/todo/remove_item", body.toUtf8(), SLOT(onTodoMutationReply()));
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

// --- edit sheet -------------------------------------------------------------

void HaClient::editRequest(const QString &entityId, const QString &uid, const QString &text)
{
    m_editEntity = entityId;
    m_editUid = uid;
    m_editText = text;
    emit editRequested();
}
