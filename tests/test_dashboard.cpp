/*
 * Build-time tests of the habb view-model (pure QtCore, run on the host
 * inside the build container). They exercise exactly what the phone renders:
 * the row lists built from the dashboard layout + live states, the in-place
 * state updates, and the to-do rows.
 *
 * Compiled and executed by scripts/build.sh. A non-zero exit fails the build.
 */
#include <QHash>
#include <QList>
#include <QString>
#include <QVariantMap>
#include <cstdio>
#include <fstream>
#include <vector>

#include "dashboard.h"
#include "ws-framing.h"

using namespace Dash;

static int g_failed = 0;

static void check(const char *name, bool cond, const QString &detail = QString())
{
    if (cond) {
        std::printf("  ok  %s\n", name);
    } else {
        ++g_failed;
        std::printf("  FAIL %s %s\n", name, detail.toUtf8().constData());
    }
}

static QHash<QString, QVariantMap> state(const QString &id, const QString &value,
                                         const QString &name = QString(),
                                         const QString &unit = QString())
{
    QHash<QString, QVariantMap> states;
    QVariantMap m;
    m["state"] = value;
    m["name"] = name;
    m["unit"] = unit;
    states.insert(id, m);
    return states;
}

static void test_buildRows()
{
    std::printf("== buildRows ==\n");

    QVariantList sections;
    QVariantMap sec1;
    sec1["title"] = "Климат";
    QVariantList ents1;
    QVariantMap e1;
    e1["entity_id"] = "climate.thermostat";
    e1["name"] = "Термостат";
    ents1.append(e1);
    sec1["entities"] = ents1;
    sections.append(sec1);

    QVariantMap sec2;
    sec2["title"] = "Освещение";
    QVariantList ents2;
    const char *lights[] = { "light.one", "light.two", "light.three" };
    for (int i = 0; i < 3; ++i) {
        QVariantMap e;
        e["entity_id"] = lights[i];
        ents2.append(e);
    }
    sec2["entities"] = ents2;
    sections.append(sec2);

    QHash<QString, QVariantMap> states;
    states.unite(state("climate.thermostat", "heat", "Термостат E1", "°C"));
    states.unite(state("light.one", "on", "Свет 1"));
    states.unite(state("light.two", "off", "Свет 2"));
    states.unite(state("light.three", "unavailable", "Свет 3"));

    const QList<QVariantMap> rows = buildRows(sections, states);

    // 2 headers + 4 entity rows (one flat row per entity)
    check("rows: count 6", rows.size() == 6, QString::number(rows.size()));
    check("rows[0]: view header", rows[0]["ItemType"] == "header"
          && rows[0]["title"] == "Климат");
    check("rows[1]: thermostat row", rows[1]["ItemType"] == "entity"
          && rows[1]["e"].toMap()["entity_id"] == "climate.thermostat");

    const QVariantMap thermostat = rows[1]["e"].toMap();
    // a card's own display name overrides the entity's friendly_name
    check("card: custom name wins", thermostat["name"] == "Термостат",
          thermostat["name"].toString());
    check("card: unit passed through", thermostat["unit"] == "°C");
    check("card: climate not toggleable", !thermostat["toggleable"].toBool());

    check("rows[3]/[4]: lights in order", rows[3]["e"].toMap()["entity_id"] == "light.one"
          && rows[4]["e"].toMap()["entity_id"] == "light.two");
    check("rows[5]: third light", rows[5]["e"].toMap()["entity_id"] == "light.three");
    check("card: light toggleable", rows[3]["e"].toMap()["toggleable"].toBool());
    check("card: on state kept", rows[3]["e"].toMap()["state"] == "on");
    check("card: unavailable when missing", rows[5]["e"].toMap()["state"] == "unavailable");
    check("card: name from states", rows[5]["e"].toMap()["name"] == "Свет 3");
}

static void test_applyStates()
{
    std::printf("== applyStates ==\n");

    QVariantList sections;
    QVariantMap sec;
    QVariantList ents;
    QVariantMap e1;
    e1["entity_id"] = "light.one";
    ents.append(e1);
    QVariantMap e2;
    e2["entity_id"] = "light.two";
    ents.append(e2);
    sec["title"] = "L";
    sec["entities"] = ents;
    sections.append(sec);

    QHash<QString, QVariantMap> states;
    states.unite(state("light.one", "off", "Свет 1"));
    states.unite(state("light.two", "off", "Свет 2"));
    QList<QVariantMap> rows = buildRows(sections, states);

    // nothing changed -> nothing replaced
    int changed = applyStates(&rows, states);
    check("apply: no change, 0 rows", changed == 0, QString::number(changed));

    // one card toggles on
    QHash<QString, QVariantMap> states2;
    states2.unite(state("light.one", "on", "Свет 1"));
    states2.unite(state("light.two", "off", "Свет 2"));
    changed = applyStates(&rows, states2);
    check("apply: one row changed", changed == 1, QString::number(changed));
    check("apply: state updated", rows[1]["e"].toMap()["state"] == "on");

    // a sensor gains a unit
    QVariantMap secSensor;
    secSensor["title"] = "S";
    QVariantList entsSensor;
    QVariantMap se;
    se["entity_id"] = "sensor.temp";
    entsSensor.append(se);
    secSensor["entities"] = entsSensor;
    sections.append(secSensor);
    QHash<QString, QVariantMap> states3;
    states3.unite(state("light.one", "on", "Свет 1"));
    states3.unite(state("light.two", "off", "Свет 2"));
    states3.unite(state("sensor.temp", "21.5", "Температура", "°C"));
    rows = buildRows(sections, states3);
    QHash<QString, QVariantMap> states4;
    states4.unite(state("light.one", "on", "Свет 1"));
    states4.unite(state("light.two", "off", "Свет 2"));
    states4.unite(state("sensor.temp", "22.0", "Температура", "°C"));
    changed = applyStates(&rows, states4);
    check("apply: sensor unit+state updated", changed == 1
          && rows[4]["e"].toMap()["state"] == "22.0"
          && rows[4]["e"].toMap()["unit"] == "°C");

    // missing entity -> unavailable
    QHash<QString, QVariantMap> states5;
    states5.unite(state("light.one", "on", "Свет 1"));
    states5.unite(state("light.two", "off", "Свет 2"));
    applyStates(&rows, states5);
    check("apply: gone entity -> unavailable", rows[4]["e"].toMap()["state"] == "unavailable");
}

static void test_todoRows()
{
    std::printf("== todoRows ==\n");

    QVariantList entities;
    QVariantMap t1;
    t1["entity_id"] = "todo.shopping";
    t1["name"] = "Список покупок";
    entities.append(t1);

    QList<QVariantMap> shopping;
    QVariantMap i1;
    i1["uid"] = "u1";
    i1["summary"] = "хлеб";
    i1["status"] = "needs_action";
    shopping.append(i1);
    QVariantMap i2;
    i2["uid"] = "u2";
    i2["summary"] = "молоко";
    i2["status"] = "completed";
    shopping.append(i2);

    QHash<QString, QList<QVariantMap> > items;
    items.insert("todo.shopping", shopping);

    QList<QVariantMap> rows = buildTodoRows(entities, items);
    // no header row: the page title bar carries the list name
    check("todo: 2 item rows, no header", rows.size() == 2, QString::number(rows.size()));
    check("todo: rows are items", rows[0]["ItemType"] == "todoitem"
          && rows[1]["ItemType"] == "todoitem");
    check("todo: entity id on rows", rows[0]["entity_id"] == "todo.shopping");
    check("todo: item done flag", rows[0]["done"] == QVariant(false)
          && rows[1]["done"] == QVariant(true));
    // items without description/due: rows carry empty strings
    check("todo: no description by default", rows[0]["description"] == "");
    check("todo: no due by default", rows[0]["due"] == "");

    // optional HA properties: description passthrough, due datetime -> date
    QList<QVariantMap> shoppingDesc;
    QVariantMap i4;
    i4["uid"] = "u4";
    i4["summary"] = "молоко";
    i4["status"] = "needs_action";
    i4["description"] = "2%, \"простоквашино\"\nline2";
    i4["due"] = "2026-12-06T13:00:00+00:00";
    shoppingDesc.append(i4);
    QHash<QString, QList<QVariantMap> > itemsDesc;
    itemsDesc.insert("todo.shopping", shoppingDesc);
    QList<QVariantMap> rowsDesc = buildTodoRows(entities, itemsDesc);
    check("todo: description passthrough",
          rowsDesc[0]["description"] == "2%, \"простоквашино\"\nline2");
    check("todo: due datetime trimmed to date",
          rowsDesc[0]["due"] == "2026-12-06", rowsDesc[0]["due"].toString());
    check("todo: plain due date kept",
          (i4["due"] = "2027-01-02",
           itemsDesc.insert("todo.shopping", QList<QVariantMap>() << i4),
           buildTodoRows(entities, itemsDesc)[0]["due"]) == QVariant("2027-01-02"));

    // toggle u1 -> one row replaced, structure unchanged
    QList<QVariantMap> shopping2;
    QVariantMap j1 = i1;
    j1["status"] = "completed";
    shopping2.append(j1);
    QVariantMap j2 = i2;
    shopping2.append(j2);
    QHash<QString, QList<QVariantMap> > items2;
    items2.insert("todo.shopping", shopping2);
    const int changed = applyTodoItems(&rows, entities, items2);
    check("todo apply: item changed", changed == 1, QString::number(changed));
    check("todo apply: now done", rows[0]["done"] == QVariant(true));

    // item added -> structural change
    QList<QVariantMap> shopping3 = shopping2;
    QVariantMap i3;
    i3["uid"] = "u3";
    i3["summary"] = "чай";
    i3["status"] = "needs_action";
    shopping3.append(i3);
    QHash<QString, QList<QVariantMap> > items3;
    items3.insert("todo.shopping", shopping3);
    const int structural = applyTodoItems(&rows, entities, items3);
    check("todo apply: structural -> -1", structural == -1, QString::number(structural));
}

static void test_domains()
{
    std::printf("== domains ==\n");
    check("toggleable: light/switch/fan/input_boolean",
          toggleableDomain("light") && toggleableDomain("switch")
          && toggleableDomain("fan") && toggleableDomain("input_boolean"));
    check("not toggleable: sensor/climate/todo",
          !toggleableDomain("sensor") && !toggleableDomain("climate")
          && !toggleableDomain("todo"));
    check("icons: non-empty for known domains",
          !iconFor("light").isEmpty() && !iconFor("weather").isEmpty()
          && !iconFor("unknown").isEmpty());
}

static void test_normalizeBaseUrl()
{
    std::printf("normalizeBaseUrl:\n");
    check("plain url", Dash::normalizeBaseUrl("https://ha.example.com")
          == "https://ha.example.com");
    check("trailing slash removed", Dash::normalizeBaseUrl("https://ha.example.com/")
          == "https://ha.example.com");
    check("many slashes removed", Dash::normalizeBaseUrl("https://ha.example.com///")
          == "https://ha.example.com");
    check("whitespace trimmed", Dash::normalizeBaseUrl("  https://ha.example.com  ")
          == "https://ha.example.com");
    check("port kept", Dash::normalizeBaseUrl("http://192.168.1.2:8123")
          == "http://192.168.1.2:8123");
    check("path kept", Dash::normalizeBaseUrl("https://ha.example.com/ha")
          == "https://ha.example.com/ha");
    check("no scheme rejected", Dash::normalizeBaseUrl("ha.example.com").isEmpty());
    check("empty rejected", Dash::normalizeBaseUrl("   ").isEmpty());
    check("scheme only rejected", Dash::normalizeBaseUrl("https://").isEmpty());
}

// small helper: two-entry QVariantMap
static QVariantMap vm(const QString &k1, const QVariant &v1,
                      const QString &k2 = QString(),
                      const QVariant &v2 = QVariant())
{
    QVariantMap m;
    m[k1] = v1;
    if (!k2.isEmpty())
        m[k2] = v2;
    return m;
}

static void test_flattenView()
{
    std::printf("flattenView:\n");
    // modern sections view
    QVariantMap block1;
    block1["cards"] = QVariantList()
        << QVariant(vm("type", "heading", "heading", "Kitchen"))
        << QVariant(vm("type", "entities",
                       "entities", QVariantList() << QVariant("light.a")));
    QVariantMap block2;
    block2["cards"] = QVariantList()
        << QVariant(vm("type", "heading", "heading", "Chips"))
        << QVariant(vm("type", "glance-chips-card",
                       "chips", QVariantList()
                       << QVariant(vm("entity", "switch.b"))
                       << QVariant("junk")));
    QVariantMap view;
    view["sections"] = QVariantList() << QVariant(block1) << QVariant(block2);

    const QVariantList secs = Dash::flattenView(view);
    check("sections count (empty dropped)", secs.size() == 2, QString::number(secs.size()));
    check("heading title", secs[0].toMap()["title"].toString() == "Kitchen");
    check("section entities", secs[0].toMap()["entities"].toList().size() == 1);
    check("chips entities", secs[1].toMap()["entities"].toList().size() == 1);

    // legacy view: stack unwraps, title from card or type
    QVariantMap stack = vm("type", "vertical-stack",
                           "cards", QVariantList()
                           << QVariant(vm("type", "entity", "entity", "switch.one")));
    QVariantMap legacy;
    QVariantList legacyCards;
    legacyCards << QVariant(vm("type", "entities", "title", "Rooms"))
                << QVariant(stack);
    legacy["cards"] = legacyCards;
    const QVariantList lsecs = Dash::flattenView(legacy);
    check("legacy: 2 sections", lsecs.size() == 2, QString::number(lsecs.size()));
    check("legacy title", lsecs[0].toMap()["title"].toString() == "Rooms");
    check("legacy stack unwrapped",
          lsecs[1].toMap()["entities"].toList().size() == 1
          && lsecs[1].toMap()["entities"].toList()[0].toMap()["entity_id"].toString()
             == "switch.one");

    // badges
    QVariantMap badges;
    badges["badges"] = QVariantList() << QVariant("sensor.one") << QVariant(42);
    badges["cards"] = QVariantList()
            << QVariant(vm("type", "entities",
                           "entities", QVariantList() << QVariant("light.d")));
    const QVariantList bsecs = Dash::flattenView(badges);
    check("badges first", bsecs.size() == 2
          && bsecs[0].toMap()["title"].toString() == "Badges");
    check("badges strings only",
          bsecs[0].toMap()["entities"].toList().size() == 1);
}

static void test_ws_framing()
{
    std::printf("ws framing:\n");
    int opcode = 0;
    QByteArray payload;

    // client frame round-trip through takeServerFrame (it unmasks)
    QByteArray frame = WsFraming::clientFrame("\"hello\"", 0x11223344u);
    check("client frame parses", WsFraming::takeServerFrame(&frame, &opcode, &payload));
    check("client frame opcode text", opcode == WsFraming::OpText);
    check("client frame payload", payload == "\"hello\"");
    check("client frame drained", frame.isEmpty());

    // 16-bit length path
    QByteArray longPayload(300, 'x');
    frame = WsFraming::clientFrame(longPayload, 0x01020304u);
    check("16-bit frame parses", WsFraming::takeServerFrame(&frame, &opcode, &payload));
    check("16-bit payload", payload == longPayload);

    // a partial frame is not consumed
    QByteArray partial;
    partial.append(static_cast<char>(0x81));
    partial.append(static_cast<char>(5));
    partial.append("hel");
    check("partial frame rejected", !WsFraming::takeServerFrame(&partial, &opcode, &payload));

    // server frame, unmasked
    QByteArray server;
    server.append(static_cast<char>(0x81));
    server.append(static_cast<char>(5));
    server.append("hello");
    check("server frame parses", WsFraming::takeServerFrame(&server, &opcode, &payload));
    check("server frame payload", payload == "hello");

    // ping opcode
    QByteArray ping;
    ping.append(static_cast<char>(0x89));
    ping.append(static_cast<char>(0));
    check("ping frame", WsFraming::takeServerFrame(&ping, &opcode, &payload)
          && opcode == WsFraming::OpPing);

    // Sec-WebSocket-Key: base64 of exactly 16 bytes (RFC 6455; Cloudflare
    // answers 400 to anything else)
    const QByteArray key = WsFraming::clientKey(0x11223344u, 0x55667788u,
                                                0x99aabbccu, 0xddeeff00u);
    check("ws key is 16 bytes", key.size() == 16);
    check("ws key bytes", key == QByteArray("\x11\x22\x33\x44\x55\x66\x77\x88"
                                            "\x99\xaa\xbb\xcc\xdd\xee\xff\x00", 16));
}

void test_icon_assets()
{
    // bundled mdi icons map to their asset, everything else to the HA logo
    check("dashboard icon", Dash::iconAssetForMdi("mdi:view-dashboard")
          == "asset:///images/mdi/view-dashboard.png");
    check("car icon", Dash::iconAssetForMdi("mdi:car-electric")
          == "asset:///images/mdi/car-electric.png");
    check("docker icon", Dash::iconAssetForMdi("mdi:docker")
          == "asset:///images/mdi/docker.png");
    check("map icon", Dash::iconAssetForMdi("mdi:map")
          == "asset:///images/mdi/map.png");
    check("todo default icon", Dash::iconAssetForMdi("mdi:format-list-checks")
          == "asset:///images/mdi/format-list-checks.png");
    check("empty icon falls back", Dash::iconAssetForMdi("")
          == "asset:///images/mdi/home-assistant.png");
    check("unknown icon falls back", Dash::iconAssetForMdi("mdi:some-new-icon")
          == "asset:///images/mdi/home-assistant.png");

    // every mapped asset must exist in the bundle and be a real, non-empty
    // PNG (regression: a mapped name without the file renders nothing)
    const char *names[] = { "view-dashboard.png", "car-electric.png",
        "docker.png", "map.png", "format-list-checks.png", "home-assistant.png" };
    for (int i = 0; i < (int)(sizeof(names) / sizeof(names[0])); ++i) {
        const std::string path = std::string("app/assets/images/mdi/") + names[i];
        std::ifstream f(path.c_str(), std::ios::binary);
        char magic[8] = {0};
        f.read(magic, 8);
        const bool isPng = f.gcount() >= 8 && magic[0] == '\x89'
                           && magic[1] == 'P' && magic[2] == 'N' && magic[3] == 'G';
        check("icon asset exists + PNG magic", isPng, QString::fromStdString(path));
    }
}

static void test_dashboard_headings()
{
    QVariantMap dash;
    dash["title"] = QString::fromUtf8("Overview");
    QVariantMap home, status;
    home["title"] = QString::fromUtf8("Home");
    status["title"] = QString::fromUtf8("\xD0\xA1\xD1\x82\xD0\xB0\xD1\x82\xD1\x83\xD1\x81");
    QVariantMap homeSec; homeSec["title"] = QString::fromUtf8("Home");
    home["sections"] = QVariantList() << QVariant(homeSec);
    status["sections"] = QVariantList();
    dash["views"] = QVariantList() << QVariant(home) << QVariant(status);

    // HA shows the view title, not the dashboard name
    check("heading is first view title", Dash::firstViewTitle(dash) == "Home");
    // C17: the second view («Статус») has no sections — it must not leave a
    // lone header strip, so only the first view's data comes back
    QVariantList sections = Dash::dashboardSections(dash);
    check("view without sections renders nothing",
          sections.size() == 1
          && sections.at(0).toMap().value("ItemType").toString() != "header"
          && sections.at(0).toMap().value("title").toString() == "Home");

    // a second view WITH sections keeps its header row
    QVariantMap status2;
    status2["title"] = QString::fromUtf8("\xD0\xA1\xD1\x82\xD0\xB0\xD1\x82\xD1\x83\xD1\x81");
    QVariantList s2;
    QVariantMap sec2;
    sec2["title"] = QString::fromUtf8("\xD0\xA1\xD1\x82\xD0\xB0\xD1\x82\xD1\x83\xD1\x81");
    sec2["entities"] = QVariantList() << QVariant(QVariantMap());
    s2.append(sec2);
    status2["sections"] = s2;
    dash["views"] = QVariantList() << QVariant(home) << QVariant(status2);
    sections = Dash::dashboardSections(dash);
    check("filled second view keeps header + section",
          sections.size() == 3
          && sections.at(0).toMap().value("ItemType").toString() != "header"
          && sections.at(1).toMap().value("ItemType").toString() == "header"
          && sections.at(1).toMap().value("title").toString()
             == QString::fromUtf8("\xD0\xA1\xD1\x82\xD0\xB0\xD1\x82\xD1\x83\xD1\x81")
          && sections.at(2).toMap().value("ItemType").toString() != "header");

    // untitled view: fall back to the dashboard name
    QVariantMap plain;
    plain["title"] = QString::fromUtf8("Docker");
    QVariantMap untitled; untitled["sections"] = QVariantList();
    plain["views"] = QVariantList() << QVariant(untitled);
    check("untitled view falls back", Dash::firstViewTitle(plain) == "Docker");
    check("untitled first view: no header, no dup",
          Dash::dashboardSections(plain).isEmpty());
}

static void test_dashboard_metas()
{
    QVariantList list;
    QVariantMap d1;
    d1["url_path"] = QString::fromUtf8("nissan");
    d1["title"] = QString::fromUtf8("Nissan");
    d1["icon"] = QString::fromUtf8("mdi:car-electric");
    list.append(QVariant(d1));
    QVariantMap d2; // no icon in the response
    d2["url_path"] = QString::fromUtf8("lovelace");
    d2["title"] = QString::fromUtf8("Overview");
    list.append(QVariant(d2));
    QList<QVariantMap> metas = Dash::dashboardMetas(list);
    check("metas count", metas.size() == 2);
    check("meta path from url_path", metas[0].value("path").toString() == "nissan");
    check("meta title", metas[0].value("title").toString() == "Nissan");
    check("meta icon kept", metas[0].value("icon").toString() == "mdi:car-electric");
    check("meta missing icon empty", metas[1].value("icon").toString().isEmpty());
}

static void test_dashboard_entry()
{
    QVariantMap meta;
    meta["title"] = QString::fromUtf8("Nissan");
    meta["path"] = QString::fromUtf8("nissan");
    meta["icon"] = QString::fromUtf8("mdi:car-electric");
    QVariantList views;
    QVariantMap view;
    view["title"] = QString::fromUtf8("Home");
    views.append(QVariant(view));
    QVariantMap entry = Dash::dashboardEntry(meta, views);
    check("entry keeps title", entry.value("title").toString() == "Nissan");
    check("entry keeps path", entry.value("path").toString() == "nissan");
    check("entry keeps icon", entry.value("icon").toString() == "mdi:car-electric");
    check("entry keeps views", entry.value("views").toList().size() == 1);

    // dashboards/list may omit the icon entirely: must not invent one
    QVariantMap noIcon;
    noIcon["title"] = QString::fromUtf8("Docker");
    entry = Dash::dashboardEntry(noIcon, views);
    check("missing icon stays empty", entry.value("icon").toString().isEmpty());
}

static void test_json_body()
{
    std::printf("== jsonBody (C3) ==\n");

    // plain payload
    QVariantMap p;
    p["entity_id"] = QString::fromUtf8("light.kitchen");
    p["n"] = 5;
    p["on"] = true;
    check("plain payload", Dash::jsonBody(p)
          == "{\"entity_id\":\"light.kitchen\",\"n\":5,\"on\":true}");

    // quotes and backslashes in a value (the .arg() bug: a shopping-list
    // item like 2" board or a C:\ path broke the JSON)
    QVariantMap q;
    q["item"] = QString::fromUtf8("2\" board, 1\\2 m, a\"b");
    check("quotes and backslashes escaped", Dash::jsonBody(q)
          == "{\"item\":\"2\\\" board, 1\\\\2 m, a\\\"b\"}");

    // newlines, tabs and control characters
    QVariantMap w;
    w["d"] = QString::fromUtf8("line1\nline2\tend\rx\x01y");
    check("control characters escaped", Dash::jsonBody(w)
          == "{\"d\":\"line1\\nline2\\tend\\rx\\u0001y\"}");

    // non-ASCII passes through as UTF-8, byte for byte
    QVariantMap u;
    u["n"] = QString::fromUtf8("молоко");
    check("utf-8 round bytes", Dash::jsonBody(u)
          == QByteArray("{\"n\":"
                        "\"\xd0\xbc\xd0\xbe\xd0\xbb\xd0\xbe\xd0\xba\xd0\xbe\"}"));

    // empty and special values
    QVariantMap e;
    e["empty"] = QString();
    check("empty string", Dash::jsonBody(e) == "{\"empty\":\"\"}");

    // nested map + list (descriptions with markdown could carry these)
    QVariantMap nested;
    nested["a"] = QVariant(QVariantList() << QString::fromUtf8("x\"y") << 1);
    QVariantMap inner;
    inner["k"] = QString::fromUtf8("v\"v");
    nested["m"] = QVariant(inner);
    check("nested list and map", Dash::jsonBody(nested)
          == "{\"a\":[\"x\\\"y\",1],\"m\":{\"k\":\"v\\\"v\"}}");

    // the real regression: a new to-do LIST whose title carries a quote —
    // the old .arg() body produced invalid JSON and the flow died
    QVariantMap flow;
    flow["todo_list_name"] = QString::fromUtf8("Buy \"stuff\" \\ plans");
    const QByteArray body = Dash::jsonBody(flow);
    check("list title with quote/backslash escaped once",
          body == "{\"todo_list_name\":\"Buy \\\"stuff\\\" \\\\ plans\"}");
}

static void test_ordered_configs()
{
    std::printf("== orderedConfigs (C4) ==\n");
    QHash<int, QVariantMap> byId;
    QVariantMap c0; c0["v"] = "first";
    QVariantMap c1; c1["v"] = "second";
    QVariantMap c2; c2["v"] = "third";
    // arrive in reverse order: id 4, 3, 2
    byId.insert(4, c2);
    byId.insert(3, c1);
    byId.insert(2, c0);
    const QList<QVariantMap> out = Dash::orderedConfigs(byId, 2, 3);
    check("reversed arrivals land in request order",
          out.at(0).value("v").toString() == "first"
          && out.at(1).value("v").toString() == "second"
          && out.at(2).value("v").toString() == "third");

    // a failed config never arrives: the slot must stay an empty map so the
    // indices keep pointing at the right dashboards
    QHash<int, QVariantMap> gap;
    gap.insert(2, c0);
    gap.insert(4, c2);
    const QList<QVariantMap> out2 = Dash::orderedConfigs(gap, 2, 3);
    check("missing id -> empty map in place",
          out2.at(0).value("v").toString() == "first"
          && out2.at(1).isEmpty()
          && out2.at(2).value("v").toString() == "third");

    // ids from other requests (e.g. a later batch) must not leak in
    QHash<int, QVariantMap> extra;
    extra.insert(2, c0);
    extra.insert(9, c1);
    const QList<QVariantMap> out3 = Dash::orderedConfigs(extra, 2, 1);
    check("foreign ids ignored", out3.size() == 1
          && out3.at(0).value("v").toString() == "first");
}

static void test_empty_sections()
{
    std::printf("== empty sections (C17) ==\n");

    // a titled section with no entities renders nothing at all
    QVariantList sections;
    QVariantMap empty;
    empty["title"] = QString::fromUtf8("Карта");
    empty["entities"] = QVariantList();
    sections.append(empty);
    check("titled empty section -> no rows",
          Dash::buildRows(sections, QHash<QString, QVariantMap>()).isEmpty());

    // an empty section between two filled ones changes nothing else
    QVariantMap a;
    a["title"] = "A";
    QVariantList ae;
    QVariantMap e1;
    e1["entity_id"] = "light.a";
    ae.append(e1);
    a["entities"] = ae;
    QVariantMap c;
    c["title"] = "C";
    QVariantList ce;
    QVariantMap e2;
    e2["entity_id"] = "light.c";
    ce.append(e2);
    c["entities"] = ce;
    QVariantList three;
    three.append(a);
    three.append(empty);
    three.append(c);
    const QList<QVariantMap> rows = Dash::buildRows(three, QHash<QString, QVariantMap>());
    check("empty middle section skipped",
          rows.size() == 4 // header A, card, header C, card
          && rows.at(0).value("ItemType").toString() == "header"
          && rows.at(1).value("ItemType").toString() == "entity"
          && rows.at(2).value("ItemType").toString() == "header"
          && rows.at(3).value("ItemType").toString() == "entity");

    // an untitled view without sections in the middle gets no header row
    QVariantMap dash;
    QVariantList views;
    QVariantMap v1;
    v1["title"] = "Home";
    QVariantList s1;
    QVariantMap sec;
    sec["title"] = "A";
    sec["entities"] = ae;
    s1.append(sec);
    v1["sections"] = s1;
    views.append(v1);
    QVariantMap vEmpty; // no sections at all (panel-type view)
    vEmpty["title"] = "Map";
    views.append(vEmpty);
    QVariantMap v3;
    v3["title"] = "Energy";
    v3["sections"] = s1;
    views.append(v3);
    dash["views"] = QVariant(views);
    const QVariantList out = Dash::dashboardSections(dash);
    int headers = 0;
    QString lastHeaderTitle;
    for (int i = 0; i < out.size(); ++i) {
        const QVariantMap row = out.at(i).toMap();
        if (row.value("is_view").toBool()) {
            ++headers;
            lastHeaderTitle = row.value("title").toString();
        }
    }
    check("empty view gets no header", headers == 1
          && lastHeaderTitle == "Energy");
}

int main()
{
    test_buildRows();
    test_applyStates();
    test_todoRows();
    test_domains();
    test_normalizeBaseUrl();
    test_flattenView();
    test_icon_assets();
    test_dashboard_headings();
    test_dashboard_metas();
    test_dashboard_entry();
    test_json_body();
    test_ordered_configs();
    test_empty_sections();
    test_ws_framing();
    std::printf("\n%s\n", g_failed ? "TESTS FAILED" : "all tests passed");
    return g_failed ? 1 : 0;
}
