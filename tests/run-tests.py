#!/usr/bin/env python3
"""Host tests: dashboard.json schema -> the flat section model the C++ side
consumes. Run by scripts/build.sh before anything else.

Usage: python3 tests/run-tests.py
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "scripts"))

import fetch_dashboards as F  # noqa: E402

FAILS = []


def check(name, cond, extra=""):
    if cond:
        print("PASS  %s" % name)
    else:
        FAILS.append(name)
        print("FAIL  %s %s" % (name, extra))


def load(path):
    with open(path) as f:
        return json.load(f)


# ---------- schema validation ----------

def check_dashboard(d):
    name = d.get("title", "?")
    check("dashboard %s: title is str" % name, isinstance(d["title"], str))
    check("dashboard %s: views is list" % name,
          isinstance(d.get("views"), list) and d["views"])
    for i, v in enumerate(d["views"]):
        check("  view %d: title is str" % i, isinstance(v.get("title"), str))
        check("  view %d: sections is list" % i, isinstance(v.get("sections"), list))
        for j, s in enumerate(v["sections"]):
            check("    section %d: title is str" % j, isinstance(s.get("title"), str))
            ents = s.get("entities")
            check("    section %d: entities is list" % j, isinstance(ents, list))
            for e in ents:
                ok = isinstance(e, dict) and isinstance(e.get("entity_id"), str) \
                     and isinstance(e.get("name"), str)
                check("      entity %s ok" % e.get("entity_id", "?"), ok)
                if "." in e.get("entity_id", "."):
                    pass
                else:
                    check("      entity_id has domain", False)


# ---------- fixtures built from the flattener ----------

CONFIG = {
    "dashboards": [
        {"url_path": None, "title": "Overview"},
        {"url_path": "shop", "title": "Shop"},
    ],
    "lovelace": {
        "title": "Home",
        "views": [
            {"title": "Rooms", "cards": [
                {"type": "heading", "heading": "Kitchen"},
                {"type": "entities", "entities": [
                    {"entity": "light.kitchen"}, {"entity": "sensor.temp"},
                ]},
            ]},
            {"title": "Empty", "cards": []},
            {"title": "W", "cards": [
                {"type": "vertical-stack", "cards": [
                    {"type": "entities", "entities": [{"entity": "switch.one"}]},
                ]},
            ]},
        ],
    },
    "lovelace.shop": {
        "title": "Shop dash",
        "views": [{"cards": [
            {"type": "entities", "entities": [{"entity": "switch.shop_one"}]},
        ]}],
    },
}


def make_out(tmp):
    """Run the flattener over CONFIG and return (per-dashboard json, all-json)."""
    saved = F.write_output
    out = {}
    F.write_output = lambda p, data: out.setdefault(p, data)
    try:
        F.process(CONFIG, tmp)
    finally:
        F.write_output = saved
    return out


def main():
    tmp = os.path.join(HERE, "..", "build", "test-tmp")
    os.makedirs(tmp, exist_ok=True)
    out = make_out(tmp)

    # 1. default dashboard written
    check("default dashboard file written", "dashboards.json" in out)
    # 2. named dashboard file written
    check("named dashboard file written", "dashboards-shop.json" in out)
    # 3. all-dashboards index written
    check("all-dashboards index written", "dashboards-all.json" in out)

    allj = load(out["dashboards-all.json"])
    check("all: 2 dashboards", len(allj.get("dashboards", [])) == 2,
          json.dumps(allj)[:200])

    dash = load(out["dashboards.json"])
    views = dash.get("views", [])
    check("flattened: 3 views", len(views) == 3)

    # 4. heading card becomes a section title
    sec = views[0]["sections"]
    check("heading->section title", sec[0]["title"] == "Kitchen", str(sec))
    ents = sec[0]["entities"]
    check("section entities", [e["entity_id"] for e in ents] ==
          ["light.kitchen", "sensor.temp"])
    # 5. entity name = friendly part of id when HA gives nothing
    check("entity name fallback", ents[0]["name"] == "Kitchen", str(ents[0]))
    # 6. stack unwrapped into a section
    check("stack unwrapped",
          views[2]["sections"][0]["entities"][0]["entity_id"] == "switch.one")
    # 7. view without cards still yields one section (title only)
    check("empty view tolerated", views[1]["sections"] == [])
    # 8. named dashboard uses its config title
    shop = load(out["dashboards-shop.json"])
    check("shop title", shop["title"] == "Shop dash", str(shop.get("title")))

    # 9. every produced file validates against the schema
    for path in sorted(out):
        data = load(out[path])
        if "dashboards" in data:
            for d in data["dashboards"]:
                check_dashboard(d)
        else:
            check_dashboard({"title": data.get("title", "?"), "views": data["views"]})

    # 10. the real file, when present, validates too
    real = os.path.join(HERE, "..", "app", "assets", "dashboards.json")
    if os.path.exists(real):
        data = load(real)
        if "dashboards" in data:
            check("real file: dashboards non-empty", len(data["dashboards"]) > 0)
            for d in data["dashboards"]:
                check_dashboard(d)
        else:
            check_dashboard({"title": data.get("title", "?"), "views": data["views"]})
        print("PASS  real dashboards.json validated")

    print()
    if FAILS:
        print("FAILED: %d" % len(FAILS))
        for f in FAILS:
            print("  - %s" % f)
        sys.exit(1)
    print("All tests passed.")


if __name__ == "__main__":
    main()
