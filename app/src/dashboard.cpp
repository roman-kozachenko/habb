#include "dashboard.h"

#include <QFile>
#include <QDateTime>


namespace Dash {

// --- JSON serialization (C3) -----------------------------------------------

// One JSON string with full escaping: quotes, backslashes, control
// characters, non-ASCII passes through as UTF-8.
static void jsonWriteString(const QString &s, QByteArray *out)
{
    const QByteArray utf8 = s.toUtf8();
    out->append('"');
    for (int i = 0; i < utf8.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(utf8.at(i));
        switch (c) {
        case '"': out->append("\\\""); break;
        case '\\': out->append("\\\\"); break;
        case '\n': out->append("\\n"); break;
        case '\r': out->append("\\r"); break;
        case '\t': out->append("\\t"); break;
        case '\b': out->append("\\b"); break;
        case '\f': out->append("\\f"); break;
        default:
            if (c < 0x20) {
                // \u00XX (qcc 4.6 has no std::snprintf)
                static const char hex[] = "0123456789abcdef";
                out->append("\\u00");
                out->append(hex[(c >> 4) & 0xf]);
                out->append(hex[c & 0xf]);
            } else {
                out->append(static_cast<char>(c));
            }
        }
    }
    out->append('"');
}

static void jsonWriteValue(const QVariant &v, QByteArray *out)
{
    switch (v.type()) {
    case QVariant::Bool:
        out->append(v.toBool() ? "true" : "false");
        break;
    case QVariant::Int:
    case QVariant::UInt:
    case QVariant::LongLong:
    case QVariant::ULongLong:
        out->append(QByteArray::number(v.toLongLong()));
        break;
    case QVariant::Double:
        out->append(QByteArray::number(v.toDouble(), 'g', 15));
        break;
    case QVariant::List: {
        out->append('[');
        const QList<QVariant> list = v.toList();
        for (int i = 0; i < list.size(); ++i) {
            if (i)
                out->append(',');
            jsonWriteValue(list.at(i), out);
        }
        out->append(']');
        break;
    }
    case QVariant::Map: {
        out->append('{');
        const QVariantMap map = v.toMap();
        bool first = true;
        for (QVariantMap::const_iterator it = map.begin(); it != map.end(); ++it) {
            if (!first)
                out->append(',');
            first = false;
            jsonWriteString(it.key(), out);
            out->append(':');
            jsonWriteValue(it.value(), out);
        }
        out->append('}');
        break;
    }
    default:
        jsonWriteString(v.toString(), out);
    }
}

QByteArray jsonBody(const QVariantMap &payload)
{
    QByteArray out;
    jsonWriteValue(QVariant(payload), &out);
    return out;
}

// --- assist (step 3) -----------------------------------------------------------

QString assistSpeech(const QVariantMap &root, QString *conversationId)
{
    const QString cid = root.value(QLatin1String("conversation_id")).toString();
    if (!cid.isEmpty())
        *conversationId = cid;
    const QVariantMap response = root.value(QLatin1String("response")).toMap();
    return response
            .value(QLatin1String("speech")).toMap()
            .value(QLatin1String("plain")).toMap()
            .value(QLatin1String("speech")).toString();
}

QList<QVariantMap> pipelineRows(const QVariantMap &result)
{
    QList<QVariantMap> rows;
    const QList<QVariant> pipelines = result.value(QLatin1String("pipelines")).toList();
    for (int i = 0; i < pipelines.size(); ++i) {
        const QVariantMap p = pipelines.at(i).toMap();
        QVariantMap row;
        row[QLatin1String("id")] = p.value(QLatin1String("id"));
        row[QLatin1String("name")] = p.value(QLatin1String("name"));
        row[QLatin1String("agent_id")] = p.value(QLatin1String("conversation_engine"));
        // sent as "language" to /api/conversation/process: the local intents
        // pipeline matches by language (probed: without it — "Sorry, I
        // couldn't understand that" for Russian)
        row[QLatin1String("language")] = p.value(QLatin1String("language"));
        rows.append(row);
    }
    return rows;
}

// --- websocket config responses (C4) -----------------------------------------

QList<QVariantMap> orderedConfigs(const QHash<int, QVariantMap> &byId,
                                  int firstId, int count)
{
    QList<QVariantMap> out;
    for (int i = 0; i < count; ++i)
        out.append(byId.value(firstId + i)); // missing id -> empty map
    return out;
}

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
    if (mdi == QLatin1String("mdi:comment-processing-outline"))
        return prefix + QLatin1String("comment-processing-outline.png");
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

// U1: bundled PNG per domain + device_class (files made by
// scripts/make-icons.sh). Empty result = fall back to iconFor()'s glyph.
QString iconAssetForDomain(const QString &domain, const QString &deviceClass)
{
    const QString prefix = QLatin1String("asset:///images/mdi/");
    if (domain == QLatin1String("light"))
        return prefix + QLatin1String("lightbulb.png");
    if (domain == QLatin1String("switch"))
        return prefix + QLatin1String("power-socket-eu.png");
    if (domain == QLatin1String("fan"))
        return prefix + QLatin1String("fan.png");
    if (domain == QLatin1String("climate"))
        return prefix + QLatin1String("thermostat.png");
    if (domain == QLatin1String("weather"))
        return prefix + QLatin1String("weather-partly-cloudy.png");
    if (domain == QLatin1String("person"))
        return prefix + QLatin1String("account.png");
    if (domain == QLatin1String("camera"))
        return prefix + QLatin1String("cctv.png");
    if (domain == QLatin1String("media_player"))
        return prefix + QLatin1String("cast.png");
    if (domain == QLatin1String("input_boolean"))
        return prefix + QLatin1String("toggle-switch-outline.png");
    if (domain == QLatin1String("todo"))
        return prefix + QLatin1String("format-list-checks.png");
    if (domain == QLatin1String("sensor")) {
        if (deviceClass == QLatin1String("temperature"))
            return prefix + QLatin1String("thermometer.png");
        if (deviceClass == QLatin1String("humidity"))
            return prefix + QLatin1String("water-percent.png");
        if (deviceClass == QLatin1String("battery"))
            return prefix + QLatin1String("battery.png");
        if (deviceClass == QLatin1String("power"))
            return prefix + QLatin1String("flash.png");
        if (deviceClass == QLatin1String("energy"))
            return prefix + QLatin1String("lightning-bolt.png");
        if (deviceClass == QLatin1String("illuminance"))
            return prefix + QLatin1String("brightness-5.png");
        return prefix + QLatin1String("gauge.png");
    }
    if (domain == QLatin1String("binary_sensor")) {
        if (deviceClass == QLatin1String("door")
                || deviceClass == QLatin1String("window")
                || deviceClass == QLatin1String("opening")
                || deviceClass == QLatin1String("garage_door"))
            return prefix + QLatin1String("door-open.png");
        if (deviceClass == QLatin1String("motion")
                || deviceClass == QLatin1String("occupancy")
                || deviceClass == QLatin1String("presence"))
            return prefix + QLatin1String("motion-sensor.png");
        if (deviceClass == QLatin1String("moisture"))
            return prefix + QLatin1String("water.png");
        if (deviceClass == QLatin1String("plug"))
            return prefix + QLatin1String("power-plug.png");
        if (deviceClass == QLatin1String("connectivity"))
            return prefix + QLatin1String("ethernet.png");
        if (deviceClass == QLatin1String("smoke"))
            return prefix + QLatin1String("smoke-detector.png");
        if (deviceClass == QLatin1String("battery"))
            return prefix + QLatin1String("battery-alert.png");
        return prefix + QLatin1String("eye.png");
    }
    return QString(); // no PNG for this domain: the row shows the glyph
}

// U4: number with up to two decimals (integral values without the dot) and
// space-grouped thousands: 63121 -> "63 121", 4.60433 -> "4.6", 2.25 -> "2.25".
static QString formatNumber(double v)
{
    QString s;
    const double rounded = qRound64(v);
    if (qAbs(v - rounded) < 1e-9) {
        s = QString::number(static_cast<qlonglong>(rounded));
    } else {
        s = QString::number(v, 'f', 2);
        while (s.endsWith(QLatin1Char('0')))
            s.chop(1);
        if (s.endsWith(QLatin1Char('.')))
            s.chop(1);
    }
    QString out;
    const int intEnd = s.indexOf(QLatin1Char('.')) < 0
            ? s.length() : s.indexOf(QLatin1Char('.'));
    for (int i = 0; i < s.length(); ++i) {
        if (i > 0 && i < intEnd && s.at(i) != QLatin1Char('-')
                && ((intEnd - i) % 3 == 0))
            out += QLatin1Char(' ');
        out += s.at(i);
    }
    return out;
}

static QString capitalize(const QString &s)
{
    if (s.isEmpty())
        return s;
    return s.at(0).toUpper() + s.mid(1);
}

// U4: human-readable one-line state. English words on purpose: the rest of
// the UI is English too (HA's own translations for binary_sensor states).
QString formatState(const QVariantMap &card)
{
    const QString domain = card.value(QLatin1String("domain")).toString();
    const QString state = card.value(QLatin1String("state")).toString();
    const QString unit = card.value(QLatin1String("unit")).toString();
    const QVariantMap attrs = card.value(QLatin1String("attributes")).toMap();
    const QString deviceClass = attrs.value(QLatin1String("device_class")).toString();

    if (state.isEmpty() || state == QLatin1String("unavailable")
            || state == QLatin1String("unknown"))
        return capitalize(state);

    if (domain == QLatin1String("weather")) {
        QString out = capitalize(state);
        const QVariant temp = attrs.value(QLatin1String("temperature"));
        if (temp.canConvert<double>()) {
            out += QString::fromUtf8(" · ") + formatNumber(temp.toDouble());
            const QString tu = attrs.value(QLatin1String("temperature_unit")).toString();
            if (!tu.isEmpty())
                out += QLatin1Char(' ') + tu;
        }
        return out;
    }

    if (domain == QLatin1String("binary_sensor")) {
        const bool on = (state == QLatin1String("on"));
        if (deviceClass == QLatin1String("plug"))
            return on ? QLatin1String("Plugged in") : QLatin1String("Unplugged");
        if (deviceClass == QLatin1String("door") || deviceClass == QLatin1String("window")
                || deviceClass == QLatin1String("opening")
                || deviceClass == QLatin1String("garage_door"))
            return on ? QLatin1String("Open") : QLatin1String("Closed");
        if (deviceClass == QLatin1String("battery"))
            return on ? QLatin1String("Low") : QLatin1String("OK");
        if (deviceClass == QLatin1String("connectivity"))
            return on ? QLatin1String("Connected") : QLatin1String("Disconnected");
        if (deviceClass == QLatin1String("moisture"))
            return on ? QLatin1String("Wet") : QLatin1String("Dry");
        if (deviceClass == QLatin1String("motion") || deviceClass == QLatin1String("occupancy")
                || deviceClass == QLatin1String("presence")
                || deviceClass == QLatin1String("smoke") || deviceClass == QLatin1String("gas"))
            return on ? QLatin1String("Detected") : QLatin1String("Clear");
        return on ? QLatin1String("On") : QLatin1String("Off");
    }

    if (domain == QLatin1String("person")) {
        if (state == QLatin1String("home"))
            return QLatin1String("Home");
        if (state == QLatin1String("not_home"))
            return QLatin1String("Away");
        return capitalize(state);
    }

    bool ok = false;
    const double v = state.toDouble(&ok);
    if (ok)
        return formatNumber(v) + (unit.isEmpty() ? QString()
                                                 : QLatin1Char(' ') + unit);

    if (state == QLatin1String("on") || state == QLatin1String("off")) {
        QString out = (state == QLatin1String("on")) ? QLatin1String("On")
                                                     : QLatin1String("Off");
        if (domain == QLatin1String("light") && state == QLatin1String("on")) {
            const int pct = brightnessPercent(card);
            if (attrs.contains(QLatin1String("brightness")) && pct >= 0)
                // NB: fromUtf8 — fromLatin1 would decode the UTF-8 "·" bytes
                // as two Latin-1 characters ("Â·", seen on the device)
                out += QString::fromUtf8(" · %1 %").arg(pct);
        }
        return out;
    }
    return capitalize(state);
}

// 5.2: brightness support for lights — the attribute is present on lit
// lights, supported_features bit 1 (BRIGHTINESS... BRIGHTNESS) covers the
// ones that can do it while off.
bool supportsBrightness(const QVariantMap &card)
{
    if (card.value(QLatin1String("domain")).toString() != QLatin1String("light"))
        return false;
    const QVariantMap attrs = card.value(QLatin1String("attributes")).toMap();
    if (attrs.contains(QLatin1String("brightness")))
        return true;
    return (attrs.value(QLatin1String("supported_features")).toInt() & 1) != 0;
}

int brightnessPercent(const QVariantMap &card)
{
    const QVariantMap attrs = card.value(QLatin1String("attributes")).toMap();
    if (!attrs.contains(QLatin1String("brightness")))
        return -1;
    const double brightness = attrs.value(QLatin1String("brightness")).toDouble();
    if (brightness < 0)
        return -1;
    int pct = static_cast<int>(brightness * 100.0 / 255.0 + 0.5);
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    return pct;
}

QSet<QString> wantedEntities(const QVariantList &dashboards)
{
    QSet<QString> wanted;
    for (int d = 0; d < dashboards.size(); ++d) {
        const QList<QVariant> views = dashboards.at(d).toMap()
                .value(QLatin1String("views")).toList();
        for (int v = 0; v < views.size(); ++v) {
            const QList<QVariant> sections = views.at(v).toMap()
                    .value(QLatin1String("sections")).toList();
            for (int s = 0; s < sections.size(); ++s) {
                const QList<QVariant> entities = sections.at(s).toMap()
                        .value(QLatin1String("entities")).toList();
                for (int e = 0; e < entities.size(); ++e) {
                    const QString id = entities.at(e).toMap()
                            .value(QLatin1String("entity_id")).toString();
                    if (!id.isEmpty())
                        wanted.insert(id);
                }
            }
        }
    }
    return wanted;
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

    const QVariantMap attributes = st.value(QLatin1String("attributes")).toMap();

    QVariantMap card;
    card[QLatin1String("entity_id")] = entityId;
    card[QLatin1String("domain")] = domain;
    card[QLatin1String("custom_name")] = customName;
    card[QLatin1String("name")] = name;
    card[QLatin1String("state")] = state;
    card[QLatin1String("unit")] = st.value(QLatin1String("unit")).toString();
    card[QLatin1String("toggleable")] = toggleableDomain(domain);
    card[QLatin1String("icon")] = iconFor(domain);
    // attributes BEFORE formatState: the display line reads brightness,
    // device_class, temperature from it
    card[QLatin1String("attributes")] = QVariant(attributes);
    // U1/U4/C9: PNG icon and display line (On · 49 %, 2.4 °C, Unplugged…)
    card[QLatin1String("icon_asset")] = iconAssetForDomain(
            domain, attributes.value(QLatin1String("device_class")).toString());
    card[QLatin1String("display")] = formatState(card);
    return card;
}

QList<QVariantMap> buildRows(const QVariantList &sections,
                             const QHash<QString, QVariantMap> &states)
{
    QList<QVariantMap> rows;
    for (int s = 0; s < sections.size(); ++s) {
        const QVariantMap section = sections.at(s).toMap();
        const QList<QVariant> entities = section.value(QLatin1String("entities")).toList();
        // C17: a section without entities (e.g. an empty "Map" view) renders
        // nothing at all — not even its header strip
        if (entities.isEmpty())
            continue;

        // an untitled section shows its cards without a header strip
        const QString title = section.value(QLatin1String("title")).toString();
        if (!title.isEmpty()) {
            QVariantMap header;
            header[QLatin1String("ItemType")] = QLatin1String("header");
            header[QLatin1String("title")] = title;
            rows.append(header);
        }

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

// Update state/unit/name of the entity cards in rows in place. The states
// hash may be a delta (one live state_changed event) or the full picture
// (REST /api/states): rows whose entity is NOT in the hash are left alone —
// a missing key means "no news", not "unavailable".
int applyStates(QList<QVariantMap> *rows, const QHash<QString, QVariantMap> &states)
{
    int changed = 0;
    for (int i = 0; i < rows->size(); ++i) {
        QVariantMap row = rows->at(i);
        if (row.value(QLatin1String("ItemType")).toString() != QLatin1String("entity"))
            continue;
        const QVariantMap card = row.value(QLatin1String("e")).toMap();
        if (card.isEmpty()
                || !states.contains(card.value(QLatin1String("entity_id")).toString()))
            continue;
        QVariantMap updated = row;
        {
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
    QList<QVariantMap> doneRows;
    int doneCount = 0;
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
            // due is a date ("2026-12-06") or a datetime; show the time too
            // when HA has one. dueIso keeps the raw value for the editor.
            const QString dueIso = item.value(QLatin1String("due")).toString();
            QString due = dueIso;
            const int t = due.indexOf(QLatin1Char('T'));
            if (t > 0) {
                const QString time = due.mid(t + 1, 5);
                due = due.left(t) + QLatin1Char(' ') + time;
            }
            row[QLatin1String("due")] = due;
            row[QLatin1String("dueIso")] = dueIso;
            row[QLatin1String("done")] =
                    item.value(QLatin1String("status")).toString() == QLatin1String("completed");
            // U9: active items first, completed grouped under a header row
            if (row.value(QLatin1String("done")).toBool()) {
                ++doneCount;
                doneRows.append(row);
            } else {
                rows.append(row);
            }
        }
    }
    if (doneCount > 0) {
        QVariantMap header;
        header[QLatin1String("ItemType")] = QLatin1String("todoheader");
        header[QLatin1String("summary")] = QLatin1String("Completed");
        header[QLatin1String("count")] = doneCount;
        rows.append(header);
        for (int i = 0; i < doneRows.size(); ++i)
            rows.append(doneRows.at(i));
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

// C15: temp file in the same directory + rename, so a crash or a full disk
// mid-write cannot leave a truncated credential file behind; the rename is
// atomic on POSIX. Permissions are locked to the owner before the rename.
bool writeFileAtomic(const QString &path, const QByteArray &data)
{
    const QString tmp = path + QLatin1String(".tmp");
    {
        QFile out(tmp);
        if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate))
            return false;
        out.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
        if (out.write(data) != data.size())
            return false;
    }
    QFile::remove(path);
    return QFile::rename(tmp, path);
}

// --- step 5: detail pages --------------------------------------------------

QString detailPageDomain(const QString &domain)
{
    if (domain == QLatin1String("climate")
            || domain == QLatin1String("media_player")
            || domain == QLatin1String("vacuum"))
        return domain;
    return QString();
}

double climateStep(const QVariantMap &card)
{
    const QVariant step = card.value(QLatin1String("attributes")).toMap()
            .value(QLatin1String("target_temp_step"));
    bool ok = false;
    const double v = step.toDouble(&ok);
    if (ok && v >= 0.1)
        return v;
    return 0.5;
}

QVariantList attrStringList(const QVariantMap &card, const QString &key)
{
    QVariantList out;
    const QVariantList list = card.value(QLatin1String("attributes")).toMap()
            .value(key).toList();
    for (int i = 0; i < list.size(); ++i)
        out.append(list.at(i).toString());
    return out;
}

// --- todo due date (step 7) -------------------------------------------------

QString formatDueIso(const QVariant &picked)
{
    const QDateTime dt = picked.toDateTime();
    if (!dt.isValid())
        return QString();
    // Qt::ISODate adds the local offset, which HA's due datetime requires
    return dt.toString(Qt::ISODate);
}

// --- todo list deletion (step 8) ------------------------------------------

QString findTodoListEntryId(const QVariantList &configEntries,
                            const QString &listTitle)
{
    for (int i = 0; i < configEntries.size(); ++i) {
        const QVariantMap e = configEntries.at(i).toMap();
        const QString domain = e.value(QLatin1String("domain")).toString();
        // to-do lists created in the HA UI are local_todo (or shopping_list)
        // config entries; match by domain + title (the list's friendly name)
        if ((domain == QLatin1String("local_todo")
             || domain == QLatin1String("shopping_list"))
                && e.value(QLatin1String("title")).toString() == listTitle)
            return e.value(QLatin1String("entry_id")).toString();
    }
    return QString();
}

// --- step 6: live updates --------------------------------------------------

QVariantMap stateChangedRow(const QVariantMap &eventMessage)
{
    if (eventMessage.value(QLatin1String("type")).toString()
            != QLatin1String("event"))
        return QVariantMap();
    const QVariantMap event = eventMessage.value(QLatin1String("event")).toMap();
    if (event.value(QLatin1String("event_type")).toString()
            != QLatin1String("state_changed"))
        return QVariantMap();
    const QVariantMap data = event.value(QLatin1String("data")).toMap();
    const QString entityId = data.value(QLatin1String("entity_id")).toString();
    if (entityId.isEmpty())
        return QVariantMap();
    const QVariantMap newState = data.value(QLatin1String("new_state")).toMap();
    if (newState.isEmpty())
        return QVariantMap(); // entity removed: keep the last known row
    const QVariantMap attributes = newState.value(QLatin1String("attributes")).toMap();

    QVariantMap row;
    row[QLatin1String("entity_id")] = entityId;
    row[QLatin1String("state")] = newState.value(QLatin1String("state")).toString();
    row[QLatin1String("name")] = attributes.value(QLatin1String("friendly_name")).toString();
    row[QLatin1String("unit")] = attributes.value(QLatin1String("unit_of_measurement")).toString();
    row[QLatin1String("attributes")] = QVariant(attributes);
    return row;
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
        const QVariantList sections = view.value(QLatin1String("sections")).toList();
        // C17: a view without sections gets no header (an empty "Map" view
        // must not leave a lone title strip)
        if (sections.isEmpty())
            continue;
        if (v > 0) { // the first view title is the page heading
            QVariantMap header;
            header[QLatin1String("ItemType")] = QLatin1String("header");
            header[QLatin1String("title")] = view.value(QLatin1String("title")).toString();
            header[QLatin1String("is_view")] = true;
            out.append(QVariant(header));
        }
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
