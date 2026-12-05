#!/usr/bin/env python3
"""Fetch all Lovelace dashboards of the Home Assistant instance (WebSocket API)
and flatten them into app/assets/dashboards.json for the BB10 app.

Layout model produced (the sections of every view, entities per section):
  {"dashboards": [{"title", "path", "views": [{"title", "sections":
     [{"title", "entities": [{"entity_id", "name"}]}]}]}]}

Storage-mode dashboards only; YAML-mode ones are skipped with a warning.

Usage: python3 scripts/fetch-dashboards.py [creds.yaml] [out.json]
creds.yaml: "url:" and "token:" lines (default ~/.config/habb/creds.yaml).
"""
import asyncio
import json
import ssl
import sys
from pathlib import Path

import websockets


def read_creds(path):
    url = token = None
    for line in Path(path).read_text().splitlines():
        s = line.strip()
        if s.startswith("url:"):
            url = s[4:].strip().rstrip("/")
        elif s.startswith("token:"):
            token = s[6:].strip()
    if not url or not token:
        sys.exit(f"{path}: url/token missing")
    return url, token


def card_entities(card):
    """entities of one card: [(entity_id, custom_name)]; stacks unwrap recursively"""
    if card.get("type") in ("horizontal-stack", "vertical-stack", "grid"):
        out = []
        for child in card.get("cards") or []:
            if isinstance(child, dict):
                out.extend(card_entities(child))
        return out
    entities = []
    raw = card.get("entities")
    if isinstance(raw, list):
        for ent in raw:
            if isinstance(ent, str):
                entities.append((ent, None))
            elif isinstance(ent, dict) and ent.get("entity_id"):
                entities.append((ent["entity_id"], ent.get("name")))
    elif card.get("entity"):
        entities.append((card["entity"], card.get("name")))
    return entities


def view_sections(view):
    """one view -> [{"title", "entities": [{"entity_id", "name"}]}]"""
    sections = []

    def push(sec):
        if sec["entities"] or sec["title"]:
            sections.append(sec)

    if view.get("sections") is not None:
        # the modern sections view: each block is a section; a "heading" card
        # inside gives the block its title
        for block in view.get("sections") or []:
            sec = {"title": None, "entities": []}
            for card in block.get("cards") or []:
                if not isinstance(card, dict):
                    continue
                ctype = card.get("type", "")
                if ctype == "heading":
                    if sec["title"] is None:
                        sec["title"] = card.get("heading")
                    continue
                if ctype.endswith("chips-card"):
                    for chip in card.get("chips") or []:
                        if isinstance(chip, dict) and chip.get("entity"):
                            sec["entities"].append({"entity_id": chip["entity"], "name": None})
                    continue
                for e, n in card_entities(card):
                    sec["entities"].append({"entity_id": e, "name": n})
            push(sec)
    else:
        # legacy view: each card becomes its own section
        for card in view.get("cards") or []:
            if not isinstance(card, dict):
                continue
            entities = [{"entity_id": e, "name": n} for e, n in card_entities(card)]
            sections.append({"title": card.get("title") or card.get("type", ""), "entities": entities})

    badges = [b for b in view.get("badges") or [] if isinstance(b, str)]
    if badges:
        sections.insert(0, {"title": "Badges",
                            "entities": [{"entity_id": b, "name": None} for b in badges]})
    return sections


async def fetch(ws, mid, payload):
    await ws.send(json.dumps(dict(payload, id=mid)))
    while True:
        msg = json.loads(await ws.recv())
        if msg.get("id") == mid:
            return msg


async def main():
    creds = Path(sys.argv[1]) if len(sys.argv) > 1 else Path.home() / ".config/habb/creds.yaml"
    out = Path(sys.argv[2]) if len(sys.argv) > 2 else Path("app/assets/dashboards.json")
    base, token = read_creds(creds)
    ws_url = base.replace("https://", "wss://").replace("http://", "ws://") + "/api/websocket"

    ctx = ssl.create_default_context()
    ctx.check_hostname = False
    ctx.verify_mode = ssl.CERT_NONE  # the phone's client ignores TLS errors too

    async with websockets.connect(ws_url, ssl=ctx) as ws:
        await ws.recv()  # auth_required
        await ws.send(json.dumps({"type": "auth", "access_token": token}))
        ok = json.loads(await ws.recv())
        if ok.get("type") != "auth_ok":
            sys.exit(f"auth failed: {ok}")

        listing = await fetch(ws, 1, {"type": "lovelace/dashboards/list"})
        dashboards = []
        for i, meta in enumerate(listing.get("result", [])):
            path = meta.get("url_path") or "lovelace"
            cmd = {"type": "lovelace/config"}
            if path != "lovelace":
                cmd["url_path"] = path
            resp = await fetch(ws, 10 + i, cmd)
            if not resp.get("success"):
                print(f"  skip '{meta.get('title')}': {resp.get('error')}")
                continue
            views = []
            for view in resp["result"].get("views", []):
                sections = view_sections(view)
                n = sum(len(s["entities"]) for s in sections)
                views.append({"title": view.get("title") or "View", "sections": sections})
                print(f"  {meta.get('title')} / {view.get('title')}: "
                      f"{len(sections)} sections, {n} entities")
            dashboards.append({"title": meta.get("title") or path, "path": path, "views": views})

    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps({"dashboards": dashboards}, ensure_ascii=False, indent=1))
    total = sum(len(v["sections"]) for d in dashboards for v in d["views"])
    print(f"{out}: {len(dashboards)} dashboards, {total} sections")


if __name__ == "__main__":
    asyncio.run(main())
