#ifndef HABB_H
#define HABB_H

#include <QObject>
#include <QString>
#include <QList>
#include <QSet>
#include <QVariantMap>
#include <QHash>
#include <QPointer>
#include <QNetworkAccessManager>
#include <QNetworkReply>

#include <bb/cascades/ArrayDataModel>

namespace bb {
namespace cascades {
class TabbedPane;
class Tab;
class Page;
class NavigationPane;
}
}

#include "dashboard.h"
#include "haws.h"
#include "haapi.h"

// C6: no REST request hangs forever — abort() turns the reply into an error
// the existing handlers already understand (Assist overrides it with a
// longer timeout: LLM answers can take a while).
static const int RequestTimeoutMs = 20 * 1000;

/*
 * HaClient: Home Assistant REST client for habb.
 * - Dashboard tab: the layout is fetched at runtime over the HA websocket
 *   (lovelace/dashboards/list + lovelace/config), flattened to sections and
 *   cached in the app data dir; live states from /api/states go on top of it.
 * - To-do tab: lists and items via the todo/* services (REST), list creation
 *   via the local_todo config flow.
 */
namespace bb { namespace cascades { class Sheet; } }

class HaClient : public QObject
{
    Q_OBJECT

public:
    // C10: one model per dashboard tab; the page binds its own by index.
    // public: matters — QML 1.2 does not see Q_INVOKABLEs declared private.
    Q_INVOKABLE bb::cascades::ArrayDataModel *dashboardModel(int index) const;
    Q_INVOKABLE QString dashboardTitleAt(int index) const;
    // picked JS Date -> RFC3339 with the local offset, for todo due datetimes
    Q_INVOKABLE QString todoFormatDue(const QVariant &picked) const
    { return Dash::formatDueIso(picked); }
    Q_PROPERTY(bb::cascades::ArrayDataModel *todoModel READ todoModel CONSTANT)
    // U12: the open todo list has no items ("No items yet" overlay)
    Q_PROPERTY(bool todoEmpty READ todoEmpty NOTIFY todoListsChanged)
    // Assist chat bubbles: [{role: "user"|"assistant", text}]
    Q_PROPERTY(bb::cascades::ArrayDataModel *assistModel READ assistModel CONSTANT)
    Q_PROPERTY(bool assistBusy READ assistBusy NOTIFY assistBusyChanged)
    // assist pipelines: [{id, name, agent_id}], plus the selected id
    // ("" = the server's preferred pipeline)
    Q_PROPERTY(QVariantList pipelines READ pipelines NOTIFY pipelinesChanged)
    Q_PROPERTY(QString pipelineId READ pipelineId NOTIFY pipelinesChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    // the one-line "log" under the title bar; hidden by the swipe-down menu
    Q_PROPERTY(bool statusBarVisible READ statusBarVisible NOTIFY statusBarVisibleChanged)
    // C2: verify the server TLS certificate (off = trust any certificate;
    // the BB10 OpenSSL 1.0 chain may reject modern certs). Persisted.
    Q_PROPERTY(bool verifyTls READ verifyTls WRITE setVerifyTls NOTIFY verifyTlsChanged)
    Q_PROPERTY(QString todoStatus READ todoStatus NOTIFY todoStatusChanged)
    // [{index, title, path}] for the picker sheet; filled from the cache at
    // startup and refreshed from the server by reloadLayout()
    Q_PROPERTY(QVariantList dashboards READ dashboards NOTIFY dashboardsChanged)
    Q_PROPERTY(int dashboardIndex READ dashboardIndex NOTIFY dashboardChanged)
    Q_PROPERTY(QString dashboardTitle READ dashboardTitle NOTIFY dashboardChanged)
    // app version from bar-descriptor + build id (build.sh -> version.h)
    Q_PROPERTY(QString appVersion READ appVersion CONSTANT)
    // selected to-do list (the left menu opens one list per tab)
    Q_PROPERTY(QString currentTodoListId READ currentTodoListId NOTIFY todoSelectionChanged)
    Q_PROPERTY(QString todoListTitle READ todoListTitle NOTIFY todoSelectionChanged)
    // [{entity_id, title}] for the add-item sheet
    Q_PROPERTY(QVariantList todoLists READ todoLists NOTIFY todoListsChanged)
    // 5.2: the light being edited on the detail page and its brightness
    // 0..100 (-1 unknown); the page is pushed per open, so the slider never
    // keeps a stale binding
    Q_PROPERTY(QVariantMap lightCard READ lightCard NOTIFY lightCardChanged)
    Q_PROPERTY(int lightBrightness READ lightBrightness NOTIFY lightBrightnessChanged)
    // step 5: the entity shown on the shared detail page (climate,
    // media_player, vacuum); rebuilt from m_states, so it follows refreshes
    Q_PROPERTY(QVariantMap detailCard READ detailCard NOTIFY detailCardChanged)
    // login flow
    Q_PROPERTY(bool loggedIn READ loggedIn NOTIFY loggedInChanged)
    Q_PROPERTY(QString loginError READ loginError NOTIFY loginErrorChanged)
    Q_PROPERTY(QString loginUrl READ loginUrl CONSTANT) // prefill for the login form

public:
    explicit HaClient(QObject *parent = 0);

    bb::cascades::ArrayDataModel *todoModel();
    bool todoEmpty() const { return m_todoRows.isEmpty(); }
    bb::cascades::ArrayDataModel *assistModel() { return m_assistModel; }
    bool assistBusy() const { return m_assistBusy; }
    QVariantList pipelines() const { return m_pipelines; }
    QString pipelineId() const { return m_pipelineId; }
    QString status() const;
    bool statusBarVisible() const { return m_statusBarVisible; }
    bool verifyTls() const { return m_verifyTls; }
    Q_SLOT void setVerifyTls(bool on);
    QString todoStatus() const;
    QVariantList dashboards() const;
    int dashboardIndex() const;
    QString dashboardTitle() const;
    QString appVersion() const;
    QVariantList todoLists() const;
    QString currentTodoListId() const { return m_selectedTodoList; }
    QString todoListTitle() const;
    QVariantMap lightCard() const { return m_lightCard; }
    int lightBrightness() const { return m_lightBrightness; }
    QVariantMap detailCard() const;
    bool loggedIn() const { return m_loggedIn; }
    QString loginError() const { return m_loginError; }
    QString loginUrl() const { return m_lastUrl; } // prefill for the login form

    // called from main() after the scene is up: loads saved credentials and
    // starts refreshing, or leaves loggedIn=false so QML shows the login sheet
    void init();

    Q_SLOT void refresh(); // also the swipe-down menu (C++ connect)
    // flip statusBarVisible; also re-titles the menu action via sender()
    Q_SLOT void toggleStatusBar();
    // open the settings sheet from the swipe-down menu
    Q_SLOT void openSettings();
    // login flow: validates url+token against GET /api/ and saves them
    Q_INVOKABLE void login(const QString &url, const QString &token);
    Q_SLOT void logout();
    Q_INVOKABLE void selectDashboard(int index);
    // switch the To-do tab to a single list (left menu)
    Q_INVOKABLE void selectTodoList(const QString &entityId);
    // fetch the lovelace layout over the websocket and cache it
    Q_SLOT void reloadLayout();

    Q_INVOKABLE void toggleCard(const QString &entityId, const QString &domain, bool on);
    // 5.2: push the brightness page for a light card (tap on the row);
    // setLightBrightness debounces the slider and sends turn_on{brightness_pct}
    // / turn_off at 0 %
    Q_INVOKABLE void openLightDetail(const QVariantMap &card);
    // step 5: push the shared detail page for climate/media_player/vacuum
    Q_INVOKABLE void openDetail(const QVariantMap &card);
    // generic service call from the detail page QML (+ scene/script tap)
    Q_INVOKABLE void service(const QString &domain, const QString &service,
                             const QVariantMap &payload);
    // pop the light page (its title bar back button)
    Q_INVOKABLE void closeLightDetail();
    Q_INVOKABLE void setLightBrightness(int pct);

    // --- Assist (step 3) ----------------------------------------------------
    // send a user message; the answer lands in assistModel as a bubble
    Q_INVOKABLE void assistSend(const QString &text);
    Q_INVOKABLE void assistNewChat(); // clear bubbles + conversation id
    Q_INVOKABLE void selectPipeline(const QString &id); // "" = preferred
    // switch the active tab to Assist (signature button on the dashboard)
    Q_INVOKABLE void openAssist();

    Q_INVOKABLE void loadTodos();
    Q_INVOKABLE void todoAddItem(const QString &entityId, const QString &summary,
                                 const QString &description = QString(),
                                 const QString &due = QString());
    Q_INVOKABLE void todoToggle(const QString &entityId, const QString &uid, bool done);
    // delete the whole to-do list (its config entry) over a one-shot
    // websocket: config_entries/list, then config_entries/remove
    Q_INVOKABLE void todoDeleteList(const QString &entityId);
    Q_INVOKABLE void todoRename(const QString &entityId, const QString &uid,
                                const QString &summary,
                                const QString &description = QString(),
                                const QString &due = QString());
    // Open the to-do item edit sheet (pre-filled). Called from the ListView
    // delegate: delegates cannot resolve the sheet's document id in QML.
    Q_INVOKABLE void todoOpenEditor(const QString &entityId, const QString &uid,
                                    const QString &summary,
                                    const QString &description,
                                    const QString &due);
    Q_INVOKABLE void todoDeleteItem(const QString &entityId, const QString &uid);
    // remove every completed item of the selected list
    Q_SLOT void todoDeleteCompleted();
    Q_INVOKABLE void todoNewList(const QString &title);

    // called from main() with the root QML object so C++ can open/close the
    // login sheet when the logged-in state changes
    Q_INVOKABLE void attachRoot(QObject *root);
    Q_SLOT void showAbout();

signals:
    void statusChanged();
    void statusBarVisibleChanged();
    void verifyTlsChanged();
    void todoStatusChanged();
    void dashboardChanged();
    void dashboardsChanged();
    void todoListsChanged();
    void todoSelectionChanged();
    void loggedInChanged();
    void loginErrorChanged();
    void lightCardChanged();
    void lightBrightnessChanged();
    void detailCardChanged();
    void assistBusyChanged();
    void pipelinesChanged();

private slots:
    void onStatesReply();
    void onServiceReply();     // toggle_card: refresh states after HA applied it
    void onTodoListReply();    // one get_items response
    void onTodoMutationReply();
    void onAdminWsOpened();    // one-shot socket for todo list deletion
    void onAdminWsMessage(const QString &json);
    void onAdminWsFailed(const QString &error);
    void onAdminWsClosed();
    void regroupTodosSoon();   // debounce for the Completed regroup
    void onFlowCreateReply();
    void onFlowFinishReply();
    void onLoginReply();       // GET /api/ result of login()
    void sendLightCommand();   // 5.2: debounced brightness command
    // step 5: refill the detail page's DropDowns from the current card
    void rebuildDetailMenus();
    // one handler for all detail DropDowns: sender() tells which one
    void onDetailOptionSelected();
    void fetchPipelines();     // one-shot ws: assist_pipeline/pipeline/list
    void onPipelineWsOpened();
    void onPipelineWsMessage(const QString &json);
    void onPipelineWsFailed(const QString &error);
    void onAssistReply();      // POST /api/conversation/process result
    void onPipelineSelected(int index); // DropDown in the Assist page
    void rebuildPipelineMenu(); // refill the Assist DropDown from m_pipelines
    void focusAssistInput();    // cursor into the Assist request field
    void onWsOpened();
    void onWsMessage(const QString &json);
    void onWsFailed(const QString &error);
    // step 6: the persistent live socket (subscribe_events state_changed)
    void startLiveWs();
    void onLiveWsOpened();
    void onLiveWsMessage(const QString &json);
    void onLiveWsFailed(const QString &error);
    void onLiveWsClosed();
    void sendLivePing();
    void rebuildTabs();        // left menu: dashboard + to-do list tabs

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
    // C10: per-dashboard tab models
    void rebuildDashModels(bool allowInPlace);
    void applyStatesToDashboards(const QHash<QString, QVariantMap> &delta);
    void syncModel(bb::cascades::ArrayDataModel *model, const QList<QVariantMap> &rows, bool inPlace);
    // returns the reply so a caller can tag it (C5: todo load generation)
    QNetworkReply *post(const QString &path, const QByteArray &body,
                        const char *member, int timeoutMs = RequestTimeoutMs);
    // POST /api/services/<domain>/<service> with Dash::jsonBody(payload) (C3)
    void callService(const QString &domain, const QString &service,
                     const QVariantMap &payload, const char *member);
    void fetchAllTodoItems();
    void afterTodoMutation();
    void applyCardState(const QString &entityId, const QString &state);
    void applyTodoDone(const QString &entityId, const QString &uid, bool done);
    void rebuildTodoRows(); // rows of the selected list only
    void updateLoginSheet(); // open when logged out, close when logged in
    bb::cascades::Page *makePage(const char *asset); // page from a QML asset
    // C9: entity ids of visible dashboards (m_wanted), from the layout
    void applyWanted();
    // Assist helpers
    void setAssistBusy(bool busy);
    QVariantMap effectivePipeline() const; // selected row, else preferred
    void scrollToAssistEnd(); // keep the newest chat bubble visible

    HaApi m_api; // REST: manager, TLS policy (C2), timeout (C6), headers
    bb::cascades::ArrayDataModel *m_todoModel;
    QList<bb::cascades::ArrayDataModel *> m_dashModels; // C10: one per tab
    QList<QList<QVariantMap> > m_dashRows;              // rows per tab

    QString m_url;
    QString m_token;
    QString m_status;
    QString m_todoStatus;

    QVariant m_dashboards;   // cached/fetched layout: {dashboards: [...]}
 // sections of the selected dashboard
    int m_dashboardIndex;

    // layout fetch over the websocket
    HaWs *m_ws;
    QPointer<HaWs> m_liveWs; // step 6: kept open for state_changed events
    QTimer *m_pingTimer;     // client ping every LivePingSec
    QTimer *m_pongTimer;     // watchdog: server pong within LivePongSec
    int m_liveRetrySec;      // reconnect backoff
    int m_liveWsNextId;
    bool m_liveAuthSent; // one auth per connection: opened() + auth_required both fire
    bool m_layoutFetching;
    bool m_layoutStale;
    int m_wsNextId;          // id of the next websocket command
    QVariantList m_wsMeta;   // [{path, title}] in list order
    QHash<int, QVariantMap> m_wsConfigsById; // fetched lovelace configs, by request id (C4)
    int m_wsPending;

    QList<QVariantMap> m_todoRows;  // todo rows (Dash::)

    QHash<QString, QVariantMap> m_states;
    QVariantList m_todoEntities;    // [{entity_id, name}]

    QHash<QString, QList<QVariantMap> > m_todoItems;
    int m_pendingTodoLists;
    QTimer *m_todoRegroupTimer; // step 8: debounce the Completed regroup
    bool m_todoRegroupPending;
    HaWs *m_adminWs;            // one-shot socket for todoDeleteList
    QString m_adminDeleteTitle; // list title being deleted
    int m_adminWsNextId;
    int m_todoGeneration; // C5: bumped on every loadTodos; stale replies are dropped
    bool m_todoReloadPending;
    bool m_todoLoadedOnce; // todo items fetched at least once this session
    QString m_newListFlowId;
    QString m_newListTitle;

    // root QML object, set by attachRoot(); used to open/close the login sheet
    QObject *m_root;
    // About sheet, built in C++ on first showAbout()
    QPointer<bb::cascades::Page> m_aboutPage; // reused, like the detail pages
    QPointer<bb::cascades::Page> m_settingsPage;
    bool m_statusBarVisible;
    bool m_verifyTls;
    // the root pane; C++ builds the left menu tabs (dashboards + to-do lists)
    bb::cascades::TabbedPane *m_pane;
    QString m_selectedTodoList;
    QString m_tabsSignature; // rebuild the tabs only when the menu changes
    class QSignalMapper *m_dashTabMapper;
    class QSignalMapper *m_todoTabMapper;
    // per-list edit sheets of the to-do tabs (found by objectName when the
    // tab page is built; used by todoOpenEditor)
    QHash<QString, QPointer<QObject> > m_todoSheets;

    // C9: entities whose full attributes are kept in m_states
    QSet<QString> m_wanted;
    // 5.2: light detail page state
    QVariantMap m_lightCard;
    int m_lightBrightness;
    int m_pendingLightPct;      // last slider value, sent after the debounce
    class QTimer *m_lightDebounce;
    QPointer<bb::cascades::Page> m_lightPage; // rebuilt per open
    QPointer<bb::cascades::Page> m_detailPage; // step 5: reused like the light page
    QString m_detailEntityId;

    bool m_loggedIn;
    QString m_loginError;
    QString m_lastUrl; // last known url, prefill for the login form
    // C13: the pair being validated by login(); m_url/m_token are set only
    // after the server confirms it
    QString m_loginUrlPending;
    QString m_loginTokenPending;

    // --- Assist (step 3) -----------------------------------------------------
    bb::cascades::ArrayDataModel *m_assistModel;
    QString m_assistConversationId; // continue the chat when non-empty
    bool m_assistBusy;              // waiting for /api/conversation/process
    QVariantList m_pipelines;       // [{id, name, agent_id}]
    QString m_preferredPipelineId;  // the server's preferred pipeline
    QString m_pipelineId;           // selected ("" = preferred), persisted
    HaWs *m_pipelineWs;             // one-shot ws for the pipeline list
    bool m_pipelineFetching;
    int m_assistTabIndex;           // for openAssist(); -1 while absent
    QPointer<bb::cascades::Page> m_assistPage; // for the pipeline DropDown
};

#endif
