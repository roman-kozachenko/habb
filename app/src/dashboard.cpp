#include "dashboard.h"

namespace Dash {

bool toggleableDomain(const QString &domain)
{
    return domain == QLatin1String("switch") || domain == QLatin1String("light")
        || domain == QLatin1String("fan") || domain == QLatin1String("input_boolean");
}

// A short glyph per domain. MDI icons would need a bundled font; these are
// plain-text-safe symbols every BB10 font has.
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
        // pair the cards two per row
        for (int i = 0; i < entities.size(); i += 2) {
            const QVariantMap e1 = entities.at(i).toMap();
            QVariantMap pair;
            pair[QLatin1String("ItemType")] = QLatin1String("pair");
            pair[QLatin1String("a")] = entityCard(e1.value(QLatin1String("entity_id")).toString(),
                                                  e1.value(QLatin1String("name")).toString(), states);
            if (i + 1 < entities.size()) {
                const QVariantMap e2 = entities.at(i + 1).toMap();
                pair[QLatin1String("b")] = entityCard(e2.value(QLatin1String("entity_id")).toString(),
                                                      e2.value(QLatin1String("name")).toString(), states);
            } else {
                pair[QLatin1String("b")] = QVariantMap();
            }
            rows.append(pair);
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
        if (row.value(QLatin1String("ItemType")).toString() != QLatin1String("pair"))
            continue;
        QVariantMap updated = row;
        const QString slotNames[2] = { QLatin1String("a"), QLatin1String("b") };
        bool rowChanged = false;
        for (int k = 0; k < 2; ++k) {
            const QVariantMap card = row.value(slotNames[k]).toMap();
            if (card.isEmpty())
                continue;
            const QVariantMap fresh = refreshCard(card, states);
            if (fresh != card) {
                updated[slotNames[k]] = fresh;
                rowChanged = true;
            }
        }
        if (rowChanged) {
            rows->replace(i, updated);
            ++changed;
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
        int open = 0;
        for (int i = 0; i < list.size(); ++i)
            if (list.at(i).value(QLatin1String("status")).toString() != QLatin1String("completed"))
                ++open;

        QVariantMap header;
        header[QLatin1String("ItemType")] = QLatin1String("todolist");
        header[QLatin1String("entity_id")] = entityId;
        header[QLatin1String("title")] = entity.value(QLatin1String("name")).toString();
        header[QLatin1String("count")] = open;
        rows.append(header);

        for (int i = 0; i < list.size(); ++i) {
            const QVariantMap item = list.at(i);
            QVariantMap row;
            row[QLatin1String("ItemType")] = QLatin1String("todoitem");
            row[QLatin1String("entity_id")] = entityId;
            row[QLatin1String("uid")] = item.value(QLatin1String("uid")).toString();
            row[QLatin1String("summary")] = item.value(QLatin1String("summary")).toString();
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

} // namespace Dash
