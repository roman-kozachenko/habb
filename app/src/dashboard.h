#ifndef DASHBOARD_H
#define DASHBOARD_H

/*
 * Pure QtCore view-model logic of habb: turns the fetched dashboard layout
 * (dashboards.json) plus the live /api/states into flat row lists, and keeps
 * those rows updated in place. No Cascades here, so it compiles and runs on
 * the host: tests/test_dashboard.cpp exercises it during the build.
 */
#include <QHash>
#include <QPair>
#include <QList>
#include <QSet>
#include <QVariant>
#include <QVariantMap>
#include <QString>

namespace Dash {

// --- dashboard rows -------------------------------------------------------

// sections: [{"title": str, "entities": [{"entity_id", "name"}]}]
// rows: {"ItemType": "header", "title"} |
//       {"ItemType": "pair", "a": card, "b": card}   (b is {} when odd)
QList<QVariantMap> buildRows(const QVariantList &sections,
                             const QHash<QString, QVariantMap> &states);

// Update state/unit/name of the entity cards in rows in place.
// Returns the number of changed rows. Structure never changes here.
int applyStates(QList<QVariantMap> *rows, const QHash<QString, QVariantMap> &states);

// --- todo rows ------------------------------------------------------------

// entities: [{"entity_id", "name"}]
// items: entity_id -> [{"uid", "summary", "status"}]
// rows: {"ItemType": "todolist", "entity_id", "title", "count"} |
//       {"ItemType": "todoitem", "entity_id", "uid", "summary", "done"}
QList<QVariantMap> buildTodoRows(const QVariantList &entities,
                                 const QHash<QString, QList<QVariantMap> > &items);

// Update summary/done in place; returns the number of changed rows, or -1
// when the structure changed (then the caller must rebuild the model).
int applyTodoItems(QList<QVariantMap> *rows, const QVariantList &entities,
                   const QHash<QString, QList<QVariantMap> > &items);

// --- card helpers ---------------------------------------------------------

bool toggleableDomain(const QString &domain);
QString iconFor(const QString &domain);

// asset path of a bundled Material Design icon for a "mdi:*" name;
// unknown names fall back to the Home Assistant logo
QString iconAssetForMdi(const QString &mdi);

// U1: bundled PNG icon for an entity, chosen by domain and (when present)
// the device_class attribute (door, motion, temperature…). Empty when no
// PNG matches — the caller falls back to the text glyph of iconFor().
QString iconAssetForDomain(const QString &domain, const QString &deviceClass);

// U4: one human-readable state line for the row's second line:
// "On · 49 %", "2.4 °C", "63 121 km", "Cloudy · 2.4 °C", "Unplugged".
QString formatState(const QVariantMap &card);

// 5.2: light brightness. supportsBrightness reads the card's attributes
// (brightness present or the supported_features BRIGHTNESS bit);
// brightnessPercent returns 0..100, or -1 when unknown.
bool supportsBrightness(const QVariantMap &card);
int brightnessPercent(const QVariantMap &card);

// C9: entity ids present on any dashboard's views — the only entities whose
// full attributes are kept in the states cache.
QSet<QString> wantedEntities(const QVariantList &dashboards);

// --- step 5: detail pages --------------------------------------------------

// domains whose row tap opens the shared detail page (entity_detail.qml);
// empty for everything else (lights use their own brightness page)
QString detailPageDomain(const QString &domain);

// climate: temperature step (attributes target_temp_step, default 0.5,
// never below 0.1)
double climateStep(const QVariantMap &card);

// step-5 dropdowns (hvac_modes, source_list, fan_speed_list): the attribute
// as a clean QVariantList of strings
QVariantList attrStringList(const QVariantMap &card, const QString &key);

// --- todo due date (step 7) -------------------------------------------------

// A picked QDateTime -> RFC3339 string with the local UTC offset
// ("2026-12-06T13:00:00+03:00"), the form HA's todo.update_item accepts.
// Empty input -> empty string.
QString formatDueIso(const QVariant &picked);

// --- todo list deletion (step 8) ------------------------------------------

// HA has no REST service to delete a to-do list; the UI deletes the list's
// config entry over the websocket (config_entries/remove). This finds the
// entry id by the list's title in a config_entries/list result. Empty when
// not found.
QString findTodoListEntryId(const QVariantList &configEntries,
                            const QString &listTitle);

// --- step 6: live updates --------------------------------------------------

// Parse one websocket "event" message of event_type state_changed (HA
// subscribe_events) into a single-entity state row: {"entity_id", "state",
// "name", "unit", "attributes"}. Empty map when the message is not a usable
// state_changed (removed entity, other event types).
QVariantMap stateChangedRow(const QVariantMap &eventMessage);

QVariantMap entityCard(const QString &entityId, const QString &customName,
                       const QHash<QString, QVariantMap> &states);

// --- login -----------------------------------------------------------------

// Trim, drop the trailing slash, require scheme://host. Empty when unusable.
QString normalizeBaseUrl(const QString &url);

// C15: write data to path atomically (temp file in the same directory +
// rename over the target) with owner-only permissions (0600). Returns false
// when the file could not be written; the previous contents survive.
bool writeFileAtomic(const QString &path, const QByteArray &data);

// --- lovelace config -> sections (runtime fetch, replaces the build-time
//     dashboards.json; mirrors scripts/fetch-dashboards.py) ------------------

// One view -> [{"title", "entities": [{"entity_id", "name"}]}]:
// - modern sections views: every block is a section, a "heading" card in it
//   gives the title, chips contribute their entities;
// - legacy views: each card becomes its own section;
// - string badges become a leading "Badges" section;
// - empty sections (no title and no entities) are dropped.
QVariantList flattenView(const QVariantMap &view);

// dashboards/list result -> [{path (url_path), title, icon}]; the icon is
// what the tab drawer maps to a bundled asset.
QList<QVariantMap> dashboardMetas(const QList<QVariant> &list);

// page heading: the first view's title (HA shows the view title, not the
// dashboard name); falls back to the dashboard title when untitled
QString firstViewTitle(const QVariantMap &dash);

// all views of one dashboard flattened into tab rows: the first view's title
// becomes the page heading (in the title bar), later views keep a header row
QVariantList dashboardSections(const QVariantMap &dash);

// one dashboard entry for the layout cache: title + path + icon from the
// dashboards/list meta, plus the flattened views. Regression: the icon used
// to be dropped here, so the tab drawer lost the per-dashboard icons.
QVariantMap dashboardEntry(const QVariantMap &meta, const QVariantList &outViews);

// entities of one card -> [(entity_id, name)]; stacks/grid unwrap recursively
QList<QPair<QString, QString> > cardEntities(const QVariantMap &card);

// --- JSON ------------------------------------------------------------------

// Serialize a service payload: hand-built .arg() JSON breaks on quotes,
// backslashes and newlines in values (list titles, item summaries), so the
// whole body goes through this escaper. Header-only logic lives in
// dashboard.cpp so the host tests can exercise it.
QByteArray jsonBody(const QVariantMap &payload);

// --- assist (step 3) ---------------------------------------------------------

// Parse a /api/conversation/process response: returns the speech text
// ("" when the answer carries none) and the conversation id to continue
// with (may stay unchanged/empty).
QString assistSpeech(const QVariantMap &root, QString *conversationId);

// assist_pipeline/pipeline/list result -> rows [{id, name, agent_id}]
// (agent_id = the pipeline's conversation_engine, passed as agent_id to
// /api/conversation/process; empty when the pipeline has no engine).
QList<QVariantMap> pipelineRows(const QVariantMap &result);

// --- websocket config responses (C4) ----------------------------------------

// lovelace/config responses arrive in any order; the request id (firstId +
// index in the dashboard list) tells where each one belongs. Place them back
// into the request order; a missing (failed) response becomes an empty map so
// the indices stay aligned with the dashboard metas.
QList<QVariantMap> orderedConfigs(const QHash<int, QVariantMap> &byId,
                                  int firstId, int count);

} // namespace Dash

#endif
