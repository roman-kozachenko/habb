#!/usr/bin/env python3
"""Static checks for Cascades QML that a host build can actually run.

There is no Cascades engine on the host, so property/type errors inside
Cascades types cannot be fully verified here (the device engine is the only
complete checker).  But every startup crash so far came from one class:
QtQuick-only constructs that do not exist in bb.cascades QML
(TapGestureHandler, Connections, echoMode/TextInput, ...).  This test
blacklists them so they never reach the device again.

Run as part of scripts/build.sh.
"""
import os
import re
import sys

ASSETS = os.path.join(os.path.dirname(__file__), "..", "app", "assets")

# QtQuick 1.x-only constructs that are not part of bb.cascades 1.2.
# Each entry: (regex, human explanation for the fix).
QTQUICK_ONLY = [
    (r"\bConnections\s*\{",
     'Connections is a QtQuick type; in Cascades QML drive the UI from C++ '
     '(objectName + QMetaObject::invokeMethod) or refill models on open'),
    (r"\bTapGestureHandler\b",
     'the Cascades gesture handler is called TapHandler'),
    (r"\bechoMode\s*:",
     'echoMode is QtQuick TextInput; use inputMode: TextFieldInputMode.Password'),
    (r"\bTextInput\b",
     'TextInput is a QtQuick type'),
    (r"\bimport\s+QtQuick\b",
     'importing QtQuick into Cascades QML is not supported; '
     'Cascades types may be shadowed'),
    (r"\bXmlListModel\b|\bTimer\s*\{|\bMouseArea\b|\bRectangle\b|\bImage\s*\{|\bText\s*\{",
     'visual QtQuick types cannot be mixed with Cascades; use Label/ImageView/Container'),
    (r"\bon(?!CheckedChanged\b|ValueChanged\b|ImmediateValueChanged\b)[A-Z][A-Za-z0-9]*Changed\s*:\s*\{?\s*$",
     'signal handlers of a context property do not fire on an arbitrary QML '
     'object (only via Connections, which Cascades does not provide); '
     'handle the change in C++ instead. onCheckedChanged (ToggleButton/'
     'CheckBox) and onValueChanged / onImmediateValueChanged (Slider) are '
     'allowed: those are real properties of the declared control.'),
    (r"^(?!.*layoutProperties\s*:).*\bStackLayoutProperties\b",
     'StackLayoutProperties is the value of the child property '
     'layoutProperties, not a child object: write '
     '"layoutProperties: StackLayoutProperties { spaceQuota: 1 }" '
     '(a bare child object fails the QML load and the page is dropped)'),
    (r"\bemptyText\s*:",
     'ListView has no emptyText in this runtime (device log: "Cannot assign '
     'to non-existent property"); overlay a Label driven by a C++ property'),
    (r"\bQt\.binding\s*\(",
     'Qt.binding does not exist in Cascades QML 1.2 (device log: '
     '"Qt.binding [undefined] is not a function"): re-sync the property '
     'from C++ on open or use a plain assignment'),
    (r"\bonLongPress(Started|Ended|Canceled)\b",
     'the runtime LongPressHandler (bb/cascades/core/longpresshandler.h, '
     'confirmed in slog2: "Cannot assign to non-existent property '
     'onLongPressStarted") has only the longPressed signal: onLongPressed'),
]

ALLOWED_QTQUICK_VISUALS = re.compile(
    r"^(\s*(?:\/\/.*)?$)")  # a line with a banned visual type must be a comment



# Document-scope identifiers a ListItemComponent delegate cannot resolve in
# event handlers (Cascades delegates run in an isolated context; found via
# 'ReferenceError: Can't find variable: ha' in slog2). Alias them through a
# delegate-local 'property variant x: <id>' binding instead.
DOCUMENT_IDS = r"\b(ha|haClient|loginSheet|addItemSheet|editSheet|newListSheet"
DOCUMENT_IDS += r"|editField|addItemField|newListField|dashboardPickerModel|addListPickerModel)\b"
ALIAS_DEF = re.compile(r"^\s*property variant \w+\s*:")


def delegate_blocks(lines):
    """yield (start_line_index, end_line_index) of ListItemComponent blocks"""
    out = []
    i = 0
    while i < len(lines):
        if "ListItemComponent" in lines[i]:
            j = i
            depth = 0
            started = False
            while j < len(lines):
                for ch in lines[j]:
                    if ch == "{":
                        depth += 1
                        started = True
                    elif ch == "}":
                        depth -= 1
                if started and depth <= 0:
                    break
                j += 1
            out.append((i, j))
            i = j
        i += 1
    return out


def check_delegates(path, lines, errors):
    for start, end in delegate_blocks(lines):
        for idx in range(start, end + 1):
            line = lines[idx]
            stripped = line.strip()
            if stripped.startswith("//") or stripped.startswith("*"):
                continue
            if ALIAS_DEF.match(line):
                continue  # the alias definition itself is the workaround
            if re.search(DOCUMENT_IDS, line):
                errors.append(
                    "%s:%d: a ListItemComponent delegate cannot resolve "
                    "document ids or context properties in handlers "
                    "(isolated context); alias it: "
                    "'property variant x: <id>' and use x inside handlers"
                    % (os.path.relpath(path, ASSETS), idx + 1))


def check_page_layout(path, lines, errors):
    """A Page-rooted file assigning `layout:` at indent 4: Page has no layout
    property (device log: 'Cannot assign to non-existent property "layout"').
    Only its child Container takes a layout, which sits deeper."""
    rel = os.path.relpath(path, ASSETS)
    if not any(re.match(r"^Page\s*\{", l) for l in lines):
        return
    for lineno, line in enumerate(lines, 1):
        if re.match(r"^    layout\s*:", line):
            errors.append(
                "%s:%d: `layout:` at Page level: Page has no layout property; "
                "wrap the content in a Container and put the layout on it"
                % (rel, lineno))


def check_header_access(errors):
    """Every Q_INVOKABLE / Q_PROPERTY read from QML must be in a public
    section.  moc registers private ones too, the link succeeds, host tests
    pass — and the QML engine still cannot see the method
    (device log: "Result of expression 'ha.dashboardModel' [undefined] is
    not a function").  Found the hard way on device 0.2.0.71."""
    header = os.path.join(os.path.dirname(__file__), "..", "app", "src", "habb.h")
    with open(header, "r", encoding="utf-8") as f:
        lines = f.readlines()
    access = "private"  # class default until an access specifier appears
    for lineno, line in enumerate(lines, 1):
        stripped = line.strip()
        m = re.match(r"^(public|private|protected|signals)(?:\s+slots)?:", stripped)
        if m:
            access = "signals" if m.group(1) == "signals" else m.group(1)
            continue
        if stripped.startswith("//") or stripped.startswith("*"):
            continue
        if access != "public" and access != "signals":
            if re.search(r"\bQ_INVOKABLE\b", line):
                errors.append(
                    "app/src/habb.h:%d: Q_INVOKABLE in a %s section: the QML "
                    "engine cannot call it. Move it under a public: label"
                    % (lineno, access))
            if re.search(r"\bQ_PROPERTY\b", line):
                errors.append(
                    "app/src/habb.h:%d: Q_PROPERTY in a %s section: QML "
                    "cannot read it. Move it under a public: label"
                    % (lineno, access))


def find_assets():
    out = []
    for root, _dirs, files in os.walk(ASSETS):
        for name in files:
            if name.endswith(".qml"):
                out.append(os.path.join(root, name))
    return sorted(out)


def main():
    files = find_assets()
    if not files:
        print("FAIL: no .qml assets found under", ASSETS)
        return 1
    errors = []
    check_header_access(errors)
    for path in files:
        with open(path, "r", encoding="utf-8") as f:
            lines = f.readlines()
        check_delegates(path, lines, errors)
        check_page_layout(path, lines, errors)
        for lineno, line in enumerate(lines, 1):
            stripped = line.strip()
            if stripped.startswith("//") or stripped.startswith("*"):
                continue
            for pattern, hint in QTQUICK_ONLY:
                if re.search(pattern, line):
                    errors.append("%s:%d: %s\n    found: %s"
                                  % (os.path.relpath(path, ASSETS), lineno,
                                     hint, stripped))
            # Cascades on BB10 10.3.1 does not render SVG assets (confirmed
            # on device: SVG Tab icons and bulb ImageViews stay blank). All
            # image references must point to PNG.
            if ".svg" in line:
                errors.append("%s:%d: SVG image reference (does not render on BB10)\n    found: %s"
                              % (os.path.relpath(path, ASSETS), lineno, stripped))
            for png in re.findall(r"asset:///images/([\w\-]+\.png)", line):
                if not os.path.isfile(os.path.join(ASSETS, "images", png)):
                    errors.append("%s:%d: PNG asset missing: %s"
                                  % (os.path.relpath(path, ASSETS), lineno, png))
    if errors:
        print("FAIL: QtQuick-only constructs found in Cascades QML:")
        for e in errors:
            print("  " + e)
        return 1
    print("QML static check ok (%d file(s))" % len(files))
    return 0


if __name__ == "__main__":
    sys.exit(main())
