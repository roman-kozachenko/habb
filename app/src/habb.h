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

/*
 * HaClient: Home Assistant REST client for habb.
 * - Dashboard tab: the layout comes from app/assets/dashboards.json (fetched
 *   from the HA Lovelace storage by scripts/fetch-dashboards.py); the live
 *   states from /api/states go on top of it. Rows update in place.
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
    // [{index, title, path}] for the picker sheet
    Q_PROPERTY(QVariantList dashboards READ dashboards CONSTANT)
    Q_PROPERTY(int dashboardIndex READ dashboardIndex NOTIFY dashboardChanged)
    // [{entity_id, title}] for the add-item sheet
    Q_PROPERTY(QVariantList todoLists READ todoLists NOTIFY todoListsChanged)
    // prefill for the edit sheet (set before editRequested() is emitted)
    Q_PROPERTY(QString editText READ editText CONSTANT)
    Q_PROPERTY(QString editEntity READ editEntity CONSTANT)
    Q_PROPERTY(QString editUid READ editUid CONSTANT)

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

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void selectDashboard(int index);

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
    void todoListsChanged();
    void editRequested();

private slots:
    void onStatesReply();
    void onServiceReply();     // toggle_card: refresh states after HA applied it
    void onTodoListReply();    // one get_items response
    void onTodoMutationReply();
    void onFlowCreateReply();
    void onFlowFinishReply();
    void sslIgnore(QNetworkReply *reply);

private:
    bool loadCreds(QString *url, QString *token, QString *error);
    void setStatus(const QString &status);
    void setTodoStatus(const QString &status);
    void getStates();
    bool loadDashboardLayout();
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

    QVariant m_dashboards;   // parsed dashboards.json
    QVariantList m_sections; // sections of the selected dashboard
    int m_dashboardIndex;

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
};

#endif
