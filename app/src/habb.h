#ifndef HABB_H
#define HABB_H

#include <QObject>
#include <QString>
#include <QList>
#include <QVariantMap>
#include <QNetworkAccessManager>
#include <QNetworkReply>

#include <bb/cascades/ArrayDataModel>

#include "dashboard.h"
#include "haws.h"

/*
 * HaClient: Home Assistant REST client for habb.
 * - Dashboard tab: the layout is fetched at runtime over the HA websocket
 *   (lovelace/dashboards/list + lovelace/config), flattened to sections and
 *   cached in the app data dir; live states from /api/states go on top of it.
 * - To-do tab: lists and items via the todo/* services (REST), list creation
 *   via the local_todo config flow.
 */
class HaClient : public QObject
{
    Q_OBJECT

    Q_PROPERTY(bb::cascades::ArrayDataModel *model READ model CONSTANT)
    Q_PROPERTY(bb::cascades::ArrayDataModel *todoModel READ todoModel CONSTANT)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString todoStatus READ todoStatus NOTIFY todoStatusChanged)
    // [{index, title, path}] for the picker sheet; filled from the cache at
    // startup and refreshed from the server by reloadLayout()
    Q_PROPERTY(QVariantList dashboards READ dashboards NOTIFY dashboardsChanged)
    Q_PROPERTY(int dashboardIndex READ dashboardIndex NOTIFY dashboardChanged)
    // [{entity_id, title}] for the add-item sheet
    Q_PROPERTY(QVariantList todoLists READ todoLists NOTIFY todoListsChanged)
    // prefill for the edit sheet (set before editRequested() is emitted)
    Q_PROPERTY(QString editText READ editText CONSTANT)
    Q_PROPERTY(QString editEntity READ editEntity CONSTANT)
    Q_PROPERTY(QString editUid READ editUid CONSTANT)
    // login flow
    Q_PROPERTY(bool loggedIn READ loggedIn NOTIFY loggedInChanged)
    Q_PROPERTY(QString loginError READ loginError NOTIFY loginErrorChanged)
    Q_PROPERTY(QString loginUrl READ loginUrl CONSTANT) // prefill for the login form

public:
    explicit HaClient(QObject *parent = 0);

    bb::cascades::ArrayDataModel *model();
    bb::cascades::ArrayDataModel *todoModel();
    QString status() const;
    QString todoStatus() const;
    QVariantList dashboards() const;
    int dashboardIndex() const;
    QVariantList todoLists() const;
    QString editText() const;
    QString editEntity() const { return m_editEntity; }
    QString editUid() const { return m_editUid; }
    bool loggedIn() const { return m_loggedIn; }
    QString loginError() const { return m_loginError; }
    QString loginUrl() const { return m_lastUrl; } // prefill for the login form

    // called from main() after the scene is up: loads saved credentials and
    // starts refreshing, or leaves loggedIn=false so QML shows the login sheet
    void init();

    Q_INVOKABLE void refresh();
    // login flow: validates url+token against GET /api/ and saves them
    Q_INVOKABLE void login(const QString &url, const QString &token);
    Q_INVOKABLE void logout();
    Q_INVOKABLE void selectDashboard(int index);
    // fetch the lovelace layout over the websocket and cache it
    Q_INVOKABLE void reloadLayout();

    Q_INVOKABLE void toggleCard(const QString &entityId, const QString &domain, bool on);

    Q_INVOKABLE void loadTodos();
    Q_INVOKABLE void todoAddItem(const QString &entityId, const QString &summary);
    Q_INVOKABLE void todoToggle(const QString &entityId, const QString &uid, bool done);
    Q_INVOKABLE void todoRename(const QString &entityId, const QString &uid, const QString &summary);
    Q_INVOKABLE void todoDeleteItem(const QString &entityId, const QString &uid);
    Q_INVOKABLE void todoNewList(const QString &title);

    // the QML edit sheet asks for these
    Q_INVOKABLE void editRequest(const QString &entityId, const QString &uid, const QString &text);

signals:
    void statusChanged();
    void todoStatusChanged();
    void dashboardChanged();
    void dashboardsChanged();
    void todoListsChanged();
    void editRequested();
    void loggedInChanged();
    void loginErrorChanged();

private slots:
    void onStatesReply();
    void onServiceReply();     // toggle_card: refresh states after HA applied it
    void onTodoListReply();    // one get_items response
    void onTodoMutationReply();
    void onFlowCreateReply();
    void onFlowFinishReply();
    void onLoginReply();       // GET /api/ result of login()
    void onWsOpened();
    void onWsMessage(const QString &json);
    void onWsFailed(const QString &error);
    void sslIgnore(QNetworkReply *reply);

private:
    bool loadCreds(QString *url, QString *token, QString *error);
    void saveCreds();
    void dropCreds();
    void setLoggedIn(bool on);
    void setLoginError(const QString &error);
    void setStatus(const QString &status);
    void setTodoStatus(const QString &status);
    void getStates();
    // from the cache; *stale reports whether a reload is due
    bool loadDashboardLayout(bool *stale);
    void saveLayoutCache();
    void applyDashboards(const QVariantList &dashboards);
    void finishLayoutFetch();
    void rebuildDashboardRows();
    void syncModel(bb::cascades::ArrayDataModel *model, const QList<QVariantMap> &rows, bool inPlace);
    void post(const QString &path, const QByteArray &body, const char *member);
    void fetchAllTodoItems();
    void afterTodoMutation();

    QNetworkAccessManager m_nam;
    bb::cascades::ArrayDataModel *m_model;
    bb::cascades::ArrayDataModel *m_todoModel;

    QString m_url;
    QString m_token;
    QString m_status;
    QString m_todoStatus;

    QVariant m_dashboards;   // cached/fetched layout: {dashboards: [...]}
    QVariantList m_sections; // sections of the selected dashboard
    int m_dashboardIndex;

    // layout fetch over the websocket
    HaWs *m_ws;
    bool m_layoutFetching;
    bool m_layoutStale;
    int m_wsNextId;          // id of the next websocket command
    QVariantList m_wsMeta;   // [{path, title}] in list order
    QList<QVariantMap> m_wsConfigs; // fetched lovelace configs
    int m_wsPending;

    QList<QVariantMap> m_rows;      // dashboard rows (Dash::)
    QList<QVariantMap> m_todoRows;  // todo rows (Dash::)

    QHash<QString, QVariantMap> m_states;
    QVariantList m_todoEntities;    // [{entity_id, name}]

    QHash<QString, QList<QVariantMap> > m_todoItems;
    int m_pendingTodoLists;
    bool m_todoReloadPending;
    QString m_newListFlowId;
    QString m_newListTitle;
    QString m_editEntity;
    QString m_editUid;
    QString m_editText;

    bool m_loggedIn;
    QString m_loginError;
    QString m_lastUrl; // last known url, prefill for the login form
};

#endif
