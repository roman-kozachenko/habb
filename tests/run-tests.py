#!/usr/bin/env python3
"""Host tests: the Lovelace -> sections flattening from
scripts/fetch-dashboards.py, plus schema validation of the fetched
app/assets/dashboards.json. Run by scripts/build.sh before anything else.

Usage: python3 tests/run-tests.py
"""
import importlib.util
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))

_spec = importlib.util.spec_from_file_location(
    "fetch_dashboards", os.path.join(HERE, "..", "scripts", "fetch-dashboards.py"))
F = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(F)

FAILS = []


def check(name, cond, extra=""):
    if cond:
        print("PASS  %s" % name)
    else:
        FAILS.append(name)
        print("FAIL  %s %s" % (name, extra))


def ent(e_id, name=None):
    return {"entity_id": e_id, "name": name}


# ---------- card_entities ----------

def test_card_entities():
    check("string entities", F.card_entities(
        {"type": "entities", "entities": ["light.a", "switch.b"]})
        == [("light.a", None), ("switch.b", None)])
    check("dict entities with name", F.card_entities(
        {"type": "entities", "entities": [{"entity_id": "light.a", "name": "Lamp"}]})
        == [("light.a", "Lamp")])
    check("single-entity card", F.card_entities(
        {"type": "sensor", "entity": "sensor.t", "name": "Temp"})
        == [("sensor.t", "Temp")])
    check("vertical-stack unwrapped", F.card_entities(
        {"type": "vertical-stack", "cards": [
            {"type": "entities", "entities": ["light.a"]},
            {"type": "horizontal-stack", "cards": [
                {"type": "entities", "entities": ["switch.b"]}]},
        ]}) == [("light.a", None), ("switch.b", None)])
    check("grid unwrapped", F.card_entities(
        {"type": "grid", "cards": [{"type": "entity", "entity": "light.c"}]})
        == [("light.c", None)])
    check("no entities -> empty", F.card_entities({"type": "markdown"}) == [])
    check("non-dict children skipped", F.card_entities(
        {"type": "vertical-stack", "cards": ["junk", {"type": "entity", "entity": "light.d"}]})
        == [("light.d", None)])


# ---------- view_sections: modern sections view ----------

def test_sections_view():
    view = {"sections": [
        {"cards": [
            {"type": "heading", "heading": "Kitchen"},
            {"type": "entities", "entities": ["light.k", "sensor.t"]},
        ]},
        {"cards": [
            {"type": "heading", "heading": "Chips"},
            {"type": "chips-card", "chips": [
                {"entity": "switch.a"}, "junk", {"type": "action"}]},
        ]},
        {"cards": [{"type": "markdown", "content": "x"}]},  # empty: dropped
    ]}
    secs = F.view_sections(view)
    check("sections: 2 kept (empty dropped)", len(secs) == 2, json.dumps(secs))
    check("heading -> title", secs[0]["title"] == "Kitchen")
    check("section entities", secs[0]["entities"] == [ent("light.k"), ent("sensor.t")])
    check("chips collected", secs[1]["entities"] == [ent("switch.a")])
    check("chip heading title", secs[1]["title"] == "Chips")


def test_legacy_view():
    view = {"cards": [
        {"type": "entities", "title": "Rooms", "entities": ["light.a"]},
        {"type": "vertical-stack", "cards": [{"type": "entity", "entity": "switch.b"}]},
    ]}
    secs = F.view_sections(view)
    check("legacy: 2 sections", len(secs) == 2)
    check("legacy title from card", secs[0]["title"] == "Rooms")
    check("legacy stack unwrapped", secs[1]["entities"] == [ent("switch.b")])
    check("legacy stack title = type", secs[1]["title"] == "vertical-stack")


def test_badges():
    view = {"badges": ["sensor.one", 42], "cards": [
        {"type": "entities", "entities": ["light.a"]}]}
    secs = F.view_sections(view)
    check("badges first", secs[0]["title"] == "Badges")
    check("badges only strings", secs[0]["entities"] == [ent("sensor.one")])


# ---------- schema of the produced json ----------

def check_dashboard(d, where):
    title = d.get("title", "?")
    check("%s %s: title str" % (where, title), isinstance(d["title"], str))
    # empty views is valid: panel-type dashboards (e.g. map) have none
    check("%s %s: views list" % (where, title), isinstance(d.get("views"), list))
    for i, v in enumerate(d["views"]):
        check("%s %s view %d: title str" % (where, title, i), isinstance(v.get("title"), str))
        check("%s %s view %d: sections list" % (where, title, i),
              isinstance(v.get("sections"), list))
        for j, s in enumerate(v["sections"]):
            check("%s %s view %d sec %d: title str" % (where, title, i, j),
                  isinstance(s.get("title"), str) or s.get("title") is None)
            for e in s.get("entities", []):
                ok = isinstance(e, dict) and isinstance(e.get("entity_id"), str) \
                     and "." in e["entity_id"]
                check("%s: entity %s ok" % (where, e.get("entity_id", "?")), ok)


def test_real_file():
    real = os.path.join(HERE, "..", "app", "assets", "dashboards.json")
    if not os.path.exists(real):
        print("PASS  real dashboards.json absent (skipped)")
        return
    data = json.loads(open(real).read())
    check("real file: dashboards non-empty", len(data.get("dashboards", [])) > 0)
    for d in data["dashboards"]:
        check_dashboard(d, "real")


def main():
    test_card_entities()
    test_sections_view()
    test_legacy_view()
    test_badges()
    test_real_file()
    print()
    if FAILS:
        print("FAILED: %d" % len(FAILS))
        for f in FAILS:
            print("  - %s" % f)
        sys.exit(1)
    print("All tests passed.")


if __name__ == "__main__":
    main()
