#include "dashboard.h"

namespace Dash {

bool toggleableDomain(const QString &domain)
{
    return domain == QLatin1String("switch") || domain == QLatin1String("light")
        || domain == QLatin1String("fan") || domain == QLatin1String("input_boolean");
}

// A short glyph per domain. MDI icons would need a bundled font; these are
// plain-text-safe symbols every BB10 font has.
// Bundled Material Design icons for the left menu. The set covers the
// dashboards/todo lists seen in practice; unknown mdi names fall back to the
// Home Assistant logo. Keep in sync with app/assets/images/mdi/.
QString iconAssetForMdi(const QString &mdi)
{
    const QString prefix = QLatin1String("asset:///images/mdi/");
    if (mdi == QLatin1String("mdi:view-dashboard"))
        return prefix + QLatin1String("view-dashboard.png");
    if (mdi == QLatin1String("mdi:car-electric"))
        return prefix + QLatin1String("car-electric.png");
    if (mdi == QLatin1String("mdi:docker"))
        return prefix + QLatin1String("docker.png");
    if (mdi == QLatin1String("mdi:map"))
        return prefix + QLatin1String("map.png");
    if (mdi.startsWith(QLatin1String("mdi:format-list-checks")))
        return prefix + QLatin1String("format-list-checks.png");
    return prefix + QLatin1String("home-assistant.png");
}

QString iconFor(const QString &domain)
{
    if (domain == QLatin1String("light")) return QString::fromUtf8("\xE2\x97\x89");   // ◉
    if (domain == QLatin1String("switch")) return QString::fromUtf8("\xE2\x9A\xA1");  // ⚡
    if (domain == QLatin1String("fan")) return QString::fromUtf8("\xE2\x9D\x8B");     // ❋
    if (domain == QLatin1String("climate")) return QString::fromUtf8("\xE2\x97\x8B"); // ○
    if (domain == QLatin1String("sensor")) return QString::fromUtf8("\xE2\x97\x8D");  // ◍
    if (domain == QLatin1String("binary_sensor")) return QString::fromUtf8("\xE2\x97\x90"); // ◐
    if (domain == QLatin1String("weather")) return QString::fromUtf8("\xE2\x98\x80"); // ☀
    if (domain == QLatin1String("person")) return QString::fromUtf8("\xE2\x97\x8F");  // ●
    if (domain == QLatin1String("todo")) return QString::fromUtf8("\xE2\x9C\x93");    // ✓
    if (domain == QLatin1String("camera")) return QString::fromUtf8("\xE2\x97\x86");  // ◆
    return QString::fromUtf8("\xC2\xB7");                                             // ·
}

QVariantMap entityCard(const QString &entityId, const QString &customName,
                       const QHash<QString, QVariantMap> &states)
{
    const QVariantMap st = states.value(entityId);
    const QString domain = entityId.section(QLatin1Char('.'), 0, 0);

    QString name = customName;
    if (name.isEmpty())
        name = st.value(QLatin1String("name")).toString();
    if (name.isEmpty())
        name = entityId;

    QString state = st.value(QLatin1String("state")).toString();
    if (state.isEmpty())
        state = QLatin1String("unavailable");

    QVariantMap card;
    card[QLatin1String("entity_id")] = entityId;
    card[QLatin1String("domain")] = domain;
    card[QLatin1String("custom_name")] = customName;
    card[QLatin1String("name")] = name;
    card[QLatin1String("state")] = state;
    card[QLatin1String("unit")] = st.value(QLatin1String("unit")).toString();
    card[QLatin1String("toggleable")] = toggleableDomain(domain);
    card[QLatin1String("icon")] = iconFor(domain);
    return card;
}

QList<QVariantMap> buildRows(const QVariantList &sections,
                             const QHash<QString, QVariantMap> &states)
{
    QList<QVariantMap> rows;
    for (int s = 0; s < sections.size(); ++s) {
        const QVariantMap section = sections.at(s).toMap();

        // an untitled section shows its cards without a header strip
        const QString title = section.value(QLatin1String("title")).toString();
        if (!title.isEmpty()) {
            QVariantMap header;
            header[QLatin1String("ItemType")] = QLatin1String("header");
            header[QLatin1String("title")] = title;
            rows.append(header);
        }

        const QList<QVariant> entities = section.value(QLatin1String("entities")).toList();
        // one flat full-width row per entity (Clock-style list)
        for (int i = 0; i < entities.size(); ++i) {
            const QVariantMap e = entities.at(i).toMap();
            QVariantMap row;
            row[QLatin1String("ItemType")] = QLatin1String("entity");
            row[QLatin1String("e")] = entityCard(e.value(QLatin1String("entity_id")).toString(),
                                                 e.value(QLatin1String("name")).toString(), states);
            rows.append(row);
        }
    }
    return rows;
}

// Recompute one card; keeps everything but state/unit/name from the old row
// (those three are what states can change).
QVariantMap refreshCard(const QVariantMap &old, const QHash<QString, QVariantMap> &states)
{
    QVariantMap fresh = entityCard(old.value(QLatin1String("entity_id")).toString(),
                                   old.value(QLatin1String("custom_name")).toString(), states);
    // identity fields must survive (entityCard recomputes them from states only)
    fresh[QLatin1String("entity_id")] = old.value(QLatin1String("entity_id"));
    fresh[QLatin1String("custom_name")] = old.value(QLatin1String("custom_name"));
    fresh[QLatin1String("domain")] = old.value(QLatin1String("domain"));
    fresh[QLatin1String("toggleable")] = old.value(QLatin1String("toggleable"));
    fresh[QLatin1String("icon")] = old.value(QLatin1String("icon"));
    return fresh;
}

int applyStates(QList<QVariantMap> *rows, const QHash<QString, QVariantMap> &states)
{
    int changed = 0;
    for (int i = 0; i < rows->size(); ++i) {
        QVariantMap row = rows->at(i);
        if (row.value(QLatin1String("ItemType")).toString() != QLatin1String("entity"))
            continue;
        QVariantMap updated = row;
        const QVariantMap card = row.value(QLatin1String("e")).toMap();
        if (!card.isEmpty()) {
            const QVariantMap fresh = refreshCard(card, states);
            if (fresh != card) {
                updated[QLatin1String("e")] = fresh;
                rows->replace(i, updated);
                ++changed;
            }
        }
    }
    return changed;
}

QList<QVariantMap> buildTodoRows(const QVariantList &entities,
                                 const QHash<QString, QList<QVariantMap> > &items)
{
    QList<QVariantMap> rows;
    for (int e = 0; e < entities.size(); ++e) {
        const QVariantMap entity = entities.at(e).toMap();
        const QString entityId = entity.value(QLatin1String("entity_id")).toString();

        const QList<QVariantMap> list = items.value(entityId);
        // NB: no per-list header row — the page title bar already shows the
        // list name (titleBar: ha.todoListTitle)
        for (int i = 0; i < list.size(); ++i) {
            const QVariantMap item = list.at(i);
            QVariantMap row;
            row[QLatin1String("ItemType")] = QLatin1String("todoitem");
            row[QLatin1String("entity_id")] = entityId;
            row[QLatin1String("uid")] = item.value(QLatin1String("uid")).toString();
            row[QLatin1String("summary")] = item.value(QLatin1String("summary")).toString();
            row[QLatin1String("description")] =
                    item.value(QLatin1String("description")).toString();
            // due is a date ("2026-12-06") or a datetime; show the date part
            QString due = item.value(QLatin1String("due")).toString();
            const int t = due.indexOf(QLatin1Char('T'));
            if (t > 0)
                due = due.left(t);
            row[QLatin1String("due")] = due;
            row[QLatin1String("done")] =
                    item.value(QLatin1String("status")).toString() == QLatin1String("completed");
            rows.append(row);
        }
    }
    return rows;
}

// In-place update when the item structure didn't change (rename, done toggle,
// count badge). Structural changes (items added/removed) return -1 and leave
// the rows untouched: the caller rebuilds the model from scratch then.
int applyTodoItems(QList<QVariantMap> *rows,
                   const QVariantList &entities,
                   const QHash<QString, QList<QVariantMap> > &items)
{
    const QList<QVariantMap> fresh = buildTodoRows(entities, items);
    if (fresh.size() != rows->size())
        return -1;
    int changed = 0;
    for (int i = 0; i < fresh.size(); ++i) {
        if (fresh.at(i) != rows->at(i)) {
            rows->replace(i, fresh.at(i));
            ++changed;
        }
    }
    return changed;
}

// Trim, drop the trailing slash, require scheme://host. Returns an empty
// string when the url is unusable.
QString normalizeBaseUrl(const QString &url)
{
    QString u = url.trimmed();
    while (u.endsWith(QLatin1Char('/')))
        u.chop(1);
    const int sep = u.indexOf(QLatin1String("://"));
    if (sep <= 0 || sep + 3 >= u.size())
        return QString();
    if (u.mid(sep + 3).contains(QLatin1String("://")))
        return QString();
    return u;
}

// --- lovelace config flattening (mirrors scripts/fetch-dashboards.py) ------

QList<QPair<QString, QString> > cardEntities(const QVariantMap &card)
{
    QList<QPair<QString, QString> > out;
    const QString type = card.value(QLatin1String("type")).toString();
    if (type == QLatin1String("horizontal-stack")
            || type == QLatin1String("vertical-stack")
            || type == QLatin1String("grid")) {
        const QList<QVariant> cards = card.value(QLatin1String("cards")).toList();
        for (int i = 0; i < cards.size(); ++i) {
            if (cards.at(i).canConvert<QVariantMap>())
                out += cardEntities(cards.at(i).toMap());
        }
        return out;
    }
    const QList<QVariant> ents = card.value(QLatin1String("entities")).toList();
    for (int i = 0; i < ents.size(); ++i) {
        if (ents.at(i).type() == QVariant::String) {
            out.append(qMakePair(ents.at(i).toString(), QString()));
        } else {
            const QVariantMap e = ents.at(i).toMap();
            const QString id = e.value(QLatin1String("entity_id")).toString();
            if (!id.isEmpty())
                out.append(qMakePair(id,
                        e.value(QLatin1String("name")).toString()));
        }
    }
    if (out.isEmpty() && card.contains(QLatin1String("entity"))) {
        out.append(qMakePair(card.value(QLatin1String("entity")).toString(),
                card.value(QLatin1String("name")).toString()));
    }
    return out;
}

static void pushSection(QVariantList *sections, const QString &title,
                        const QList<QPair<QString, QString> > &entities)
{
    if (entities.isEmpty() && title.isEmpty())
        return;
    QVariantList ents;
    for (int i = 0; i < entities.size(); ++i) {
        QVariantMap e;
        e[QLatin1String("entity_id")] = entities.at(i).first;
        e[QLatin1String("name")] = entities.at(i).second;
        ents.append(QVariant(e));
    }
    QVariantMap sec;
    sec[QLatin1String("title")] = title;
    sec[QLatin1String("entities")] = ents;
    sections->append(QVariant(sec));
}

QList<QVariantMap> dashboardMetas(const QList<QVariant> &list)
{
    QList<QVariantMap> out;
    for (int i = 0; i < list.size(); ++i) {
        const QVariantMap d = list.at(i).toMap();
        QVariantMap meta;
        meta[QLatin1String("path")] = d.value(QLatin1String("url_path")).toString();
        meta[QLatin1String("title")] = d.value(QLatin1String("title")).toString();
        meta[QLatin1String("icon")] = d.value(QLatin1String("icon")).toString();
        out.append(meta);
    }
    return out;
}

QString firstViewTitle(const QVariantMap &dash)
{
    const QList<QVariant> views = dash.value(QLatin1String("views")).toList();
    if (!views.isEmpty()) {
        const QString t = views.at(0).toMap()
                .value(QLatin1String("title")).toString();
        if (!t.isEmpty())
            return t;
    }
    return dash.value(QLatin1String("title")).toString();
}

QVariantList dashboardSections(const QVariantMap &dash)
{
    QVariantList out;
    const QList<QVariant> views = dash.value(QLatin1String("views")).toList();
    for (int v = 0; v < views.size(); ++v) {
        const QVariantMap view = views.at(v).toMap();
        if (v > 0) { // the first view title is the page heading
            QVariantMap header;
            header[QLatin1String("ItemType")] = QLatin1String("header");
            header[QLatin1String("title")] = view.value(QLatin1String("title")).toString();
            header[QLatin1String("is_view")] = true;
            out.append(QVariant(header));
        }
        const QList<QVariant> sections = view.value(QLatin1String("sections")).toList();
        for (int s = 0; s < sections.size(); ++s)
            out.append(sections.at(s));
    }
    return out;
}

QVariantMap dashboardEntry(const QVariantMap &meta, const QVariantList &outViews)
{
    QVariantMap outDash;
    outDash[QLatin1String("title")] = meta.value(QLatin1String("title"));
    outDash[QLatin1String("path")] = meta.value(QLatin1String("path"));
    outDash[QLatin1String("icon")] = meta.value(QLatin1String("icon"));
    outDash[QLatin1String("views")] = QVariant(outViews);
    return outDash;
}

QVariantList flattenView(const QVariantMap &view)
{
    QVariantList sections;

    const QList<QVariant> badges = view.value(QLatin1String("badges")).toList();
    QList<QPair<QString, QString> > badgeEnts;
    for (int i = 0; i < badges.size(); ++i) {
        if (badges.at(i).type() == QVariant::String)
            badgeEnts.append(qMakePair(badges.at(i).toString(), QString()));
    }
    pushSection(&sections, badgeEnts.isEmpty() ? QString()
                : QString::fromLatin1("Badges"), badgeEnts);

    const QList<QVariant> blocks = view.value(QLatin1String("sections")).toList();
    if (blocks.isEmpty()) {
        // legacy view: each card is its own section
        const QList<QVariant> cards = view.value(QLatin1String("cards")).toList();
        for (int i = 0; i < cards.size(); ++i) {
            if (!cards.at(i).canConvert<QVariantMap>())
                continue;
            const QVariantMap card = cards.at(i).toMap();
            QString title = card.value(QLatin1String("title")).toString();
            if (title.isEmpty())
                title = card.value(QLatin1String("type")).toString();
            pushSection(&sections, title, cardEntities(card));
        }
        return sections;
    }

    // modern sections view
    for (int b = 0; b < blocks.size(); ++b) {
        if (!blocks.at(b).canConvert<QVariantMap>())
            continue;
        QString title;
        QList<QPair<QString, QString> > ents;
        const QList<QVariant> cards = blocks.at(b).toMap().value(QLatin1String("cards")).toList();
        for (int i = 0; i < cards.size(); ++i) {
            if (!cards.at(i).canConvert<QVariantMap>())
                continue;
            const QVariantMap card = cards.at(i).toMap();
            const QString type = card.value(QLatin1String("type")).toString();
            if (type == QLatin1String("heading")) {
                if (title.isEmpty())
                    title = card.value(QLatin1String("heading")).toString();
                continue;
            }
            if (type.endsWith(QLatin1String("chips-card"))) {
                const QList<QVariant> chips = card.value(QLatin1String("chips")).toList();
                for (int c = 0; c < chips.size(); ++c) {
                    const QVariantMap chip = chips.at(c).toMap();
                    const QString e = chip.value(QLatin1String("entity")).toString();
                    if (!e.isEmpty())
                        ents.append(qMakePair(e, QString()));
                }
                continue;
            }
            ents += cardEntities(card);
        }
        pushSection(&sections, title, ents);
    }
    return sections;
}

} // namespace Dash
