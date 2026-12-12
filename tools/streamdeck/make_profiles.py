#!/usr/bin/env python3
"""Builds the preset profile for the 15-key Stream Deck bundled with the plugin.

    python3 make_profiles.py <plugin>.sdPlugin

Writes <plugin>.sdPlugin/profiles/battle.streamDeckProfile, named in manifest.json "Profiles": one profile with two
pages, 個人配信 (first) and 大会, each with a key to the other page (Stream Deck's own Next Page / Previous Page).
Every other key is one of this plugin's own actions, so the profile works the same on macOS and Windows and the keys
show their state. The file is a zip of a <UUID>.sdProfile folder in profile format 3.0, laid out like the profiles
the Stream Deck app keeps (the pages, plus an empty default page). UUIDs are derived from fixed names, so building
again gives the same file.
"""
import json
import os
import sys
import uuid
import zipfile

PLUGIN = "com.champions-battle-broadcast-kit.deck"
NS = uuid.UUID("6f1c2a52-7d0e-4c55-9d43-0b6f4e1a2c10")
MODEL = "20GAA9902"  # Stream Deck (15 keys), as in the app's own default profile; DeviceType 0 takes any 15-key model
NAME = "対戦配信 / Battle Broadcast"
STAMP = (2026, 1, 1, 0, 0, 0)

PAGE_PLUGIN = {"Name": "Pages", "UUID": "com.elgato.streamdeck.page", "Version": "1.0"}
PAGE_KEYS = {"next": "Next Page", "previous": "Previous Page"}

# Pages in order: (key, {(col, row): (action, settings or page title)}). "page.next" / "page.previous" are the app's
# own page keys; their settings are the title shown on the key.
PAGES = [
    ("personal", {
        (0, 0): ("slot", {"slot": 1}), (1, 0): ("slot", {"slot": 2}), (2, 0): ("slot", {"slot": 3}),
        (3, 0): ("record", {"result": "win"}), (4, 0): ("record", {"result": "loss"}),
        (0, 1): ("slot", {"slot": 4}), (1, 1): ("slot", {"slot": 5}), (2, 1): ("slot", {"slot": 6}),
        (3, 1): ("record", {"result": "undo"}), (4, 1): ("counter", {}),
        (0, 2): ("namemask", {}), (1, 2): ("cover", {}), (2, 2): ("marker", {}), (3, 2): ("clear", {}),
        (4, 2): ("page.next", "大会\nTournament"),
    }),
    ("tournament", {
        (0, 0): ("score", {"side": "left"}), (1, 0): ("feed", {"feed": "player"}),
        (2, 0): ("feed", {"feed": "player2"}), (3, 0): ("feed", {"feed": "spectator"}),
        (4, 0): ("score", {"side": "right"}),
        (0, 1): ("page.previous", "個人配信\nPersonal"), (2, 1): ("undo", {}), (4, 1): ("next", {}),
        (0, 2): ("namemask", {}), (1, 2): ("cover", {}), (2, 2): ("marker", {}), (4, 2): ("clearlists", {}),
    }),
]


def uid(*parts):
    return str(uuid.uuid5(NS, "/".join(parts)))


def action(page, pos, kind, arg, manifest, names):
    common = {"ActionID": uid(page, "%d,%d" % pos), "LinkedTitle": True, "Resources": None, "State": 0}
    if kind.startswith("page."):
        which = kind.split(".", 1)[1]
        return {**common, "Name": PAGE_KEYS[which], "Plugin": PAGE_PLUGIN, "Settings": {},
                "States": [{"FontFamily": "", "FontSize": 10, "FontStyle": "", "FontUnderline": False,
                            "OutlineThickness": 2, "ShowTitle": True, "Title": arg, "TitleAlignment": "bottom",
                            "TitleColor": "#ffffff"}],
                "UUID": "com.elgato.streamdeck.page." + which}
    action_uuid = f"{PLUGIN}.{kind}"
    assert action_uuid in names, action_uuid
    return {**common, "Name": names[action_uuid],
            "Plugin": {"Name": manifest["Name"], "UUID": PLUGIN, "Version": manifest["Version"]},
            "Settings": arg, "States": [{"ShowTitle": False}], "UUID": action_uuid}


def build(sd_plugin, manifest):
    names = {a["UUID"]: a["Name"] for a in manifest["Actions"]}
    root = uid("battle", "profile").upper() + ".sdProfile"
    pages = [uid(key, "page") for key, _ in PAGES]
    default = uid("battle", "default page")
    files = {f"{root}/manifest.json": {
        "Device": {"Model": MODEL, "UUID": ""},
        "Name": NAME,
        "Pages": {"Current": pages[0], "Default": default, "Pages": pages},
        "Version": "3.0",
    }}
    for (key, keys), page in zip(PAGES, pages):
        actions = {"%d,%d" % pos: action(key, pos, kind, arg, manifest, names)
                   for pos, (kind, arg) in sorted(keys.items())}
        files[f"{root}/Profiles/{page.upper()}/manifest.json"] = {
            "Controllers": [{"Actions": actions, "Type": "Keypad"}], "Icon": "", "Name": ""}
    files[f"{root}/Profiles/{default.upper()}/manifest.json"] = {
        "Controllers": [{"Actions": None, "Type": "Keypad"}], "Icon": "", "Name": ""}

    out_dir = os.path.join(sd_plugin, "profiles")
    os.makedirs(out_dir, exist_ok=True)
    out = os.path.join(out_dir, "battle.streamDeckProfile")
    dirs = sorted({path.rsplit("/", i)[0] + "/" for path in files for i in range(1, path.count("/") + 1)})
    with zipfile.ZipFile(out, "w") as z:
        # Unix modes and the directory flag, or unzip makes folders nobody can open (0600).
        for path in dirs:
            info = zipfile.ZipInfo(path, STAMP)
            info.create_system = 3
            info.external_attr = (0o40755 << 16) | 0x10
            z.writestr(info, b"")
        for path, data in files.items():
            info = zipfile.ZipInfo(path, STAMP)
            info.create_system = 3
            info.external_attr = 0o100644 << 16
            info.compress_type = zipfile.ZIP_DEFLATED
            z.writestr(info, json.dumps(data, ensure_ascii=False, separators=(",", ":")))
    return out


def main(sd_plugin):
    with open(os.path.join(sd_plugin, "manifest.json"), encoding="utf-8") as f:
        manifest = json.load(f)
    assert [p["Name"] for p in manifest.get("Profiles", [])] == ["profiles/battle"], "manifest.json Profiles"
    print(build(sd_plugin, manifest))


if __name__ == "__main__":
    main(sys.argv[1])
