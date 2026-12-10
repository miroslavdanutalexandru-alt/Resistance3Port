"""Resistance 3 -> out/r3/compendium.json + out/r3/img/*.png

Sources (player's own files):
  packed/game/global_cached.psarc
    resistance/assets/configs/journal.csv   the in-game Journal: one block per entry
                                            {Name tag, Description tag, Type, Chapter, Level, Sequence Number, Text|AudioSpec}
    resistance/assets/configs/weapon.csv    weapon config (Player/Ally Bot/Enemy Bot/Competitive columns)
    built/game/core_text_tags.<lang>.pkg    IGHW text table (tag-ID -> key array + strings)
  built/movies/wpn_<name>_fmv/*.bik         Bink 1 weapon tutorial videos (+ <lang>.pkg caption tables)
  game/EBOOT.elf (decrypted)                tag-name hash table (same djb2-xor scheme as R2)
"""
import argparse
import csv
import io
import re
import shutil
import struct
import subprocess
import sys
import time
from pathlib import Path

from common import djb2x, tag_table, Psarc, text_table, write_json

ROOT = str(Path(__file__).resolve().parents[2])
USRDIR = ROOT + r"\gamefiles\PS3_GAME\USRDIR"
EBOOT = ROOT + r"\game\EBOOT.elf"

GLYPHS = {0xE001: "Circle", 0xE002: "Square", 0xE003: "Cross", 0xE004: "Triangle", 0xE005: "Select", 0xE006: "Start",
          0xE007: "L1", 0xE008: "L2", 0xE009: "L3", 0xE00A: "Left Stick", 0xE00B: "R1", 0xE00C: "R2", 0xE00D: "R3",
          0xE00E: "Right Stick", 0xE00F: "Up", 0xE010: "Down", 0xE011: "Left", 0xE012: "Right",
          0xE101: "Interact", 0xE102: "R1", 0xE103: "R2", 0xE104: "Triangle", 0xE105: "L2", 0xE106: "Cross",
          0xE107: "L1", 0xE108: "Circle", 0xE109: "Square", 0xE10B: "Left", 0xE10C: "Right", 0xE10E: "Cross",
          0xE10F: "Circle", 0xE114: "L3", 0xE115: "R3"}
# journal WPN_TYPE_* -> weapon.csv block and built/movies/wpn_<x>_fmv
WEAPONS = {"WPN_TYPE_CARBINE": ("Carbine", "carbine"), "WPN_TYPE_ROSSMORE": ("Rossmore", "rossmore"),
           "WPN_TYPE_MAGNUM": ("Magnum", "magnum"), "WPN_TYPE_MARKSMAN": ("Marksman", "marksman"),
           "WPN_TYPE_PLAGUE_THROWER": ("PlagueThrower", "mutator"), "WPN_TYPE_CRYOGUN": ("Cryogun", "cryogun"),
           "WPN_TYPE_BULLSEYE": ("Bullseye", "bullseye"), "WPN_TYPE_AUGER": ("Auger", "auger"),
           "WPN_TYPE_FLASHPOINT": ("Flashpoint", "deadeye"), "WPN_TYPE_FIRESTORM": ("Firestorm", "wildfire"),
           "WPN_TYPE_EMD": ("EMD", "atomizer"), "WPN_TYPE_CLUB": ("Club", "sledgehammer"),
           "WPN_TYPE_GRENADE_FRAG": ("FragGrenade", "shrapnel"), "WPN_TYPE_GRENADE_EMP": ("EMPGrenade", "emp"),
           "WPN_TYPE_GRENADE_HEDGEHOG": ("HedgehogGrenade", "hedgehog"),
           "WPN_TYPE_GRENADE_MOLOTOV": ("MolotovGrenade", "molotov")}
STAT_KEYS = ["PowerRating", "RangeRating", "RateOfFireRating", "SpeedRating", "Damage", "AltDamage", "DamageRadius",
             "HeadshotDamageMultiplier", "FireRate", "AltFireRate", "ClipSize", "AltClipSize", "MaxClips",
             "ReloadTime", "Range", "Zoom", "UpgradesEnabled", "Upgrades[0].DamageRequirement",
             "Upgrades[1].DamageRequirement"]
# chapter enum used by journal.csv; display names are not in the text table (title cards are movies)
CHAPTERS = {"HAVEN": (1, "Haven, Oklahoma"), "ST_LOUIS": (2, "St. Louis"), "MINETOWN": (3, "Mt. Pleasant"),
            "PRISON": (4, "Graterford Prison"), "NEWYORK": (5, "New York")}
TYPE_ORDER = {"Text": 0, "Audio": 1, "Malikov": 2}


def clean(s):
    if s is None:
        return None
    s = "".join(("[%s]" % GLYPHS[ord(c)]) if ord(c) in GLYPHS else c for c in s)
    s = re.sub(r"<br\s*/?>", "\n", s, flags=re.I)
    s = re.sub(r"</?h\d>", "\n", s, flags=re.I)
    s = re.sub(r"<[^>]+>", "", s)
    s = s.replace("\r\n", "\n")
    s = re.sub(r"[ \t]*\n[ \t]*", "\n", s)
    return re.sub(r"\n{3,}", "\n\n", s).strip()


def journal(raw):
    out, cur = [], None
    for r in csv.reader(io.StringIO(raw.decode("latin1"))):
        if r and r[0].startswith("Journal"):
            cur = {"journal": r[0]}
            out.append(cur)
        if cur is not None and len(r) > 2 and r[1]:
            cur[r[1]] = r[2]
    return out


def weapon_stats(raw):
    W, cur, cols = {}, None, None
    for r in csv.reader(io.StringIO(raw.decode("latin1"))):
        if r and r[0] and r[0] != "Weapon:" and len(r) > 3 and r[3] == "Player":
            cur, cols = r[0], [c.strip().lower().replace(" ", "_") for c in r[3:] if c.strip()]
            W[cur] = {}
        elif cur and len(r) > 3 and r[1]:
            W[cur][r[1]] = {c: v for c, v in zip(cols, r[3:3 + len(cols)]) if v != ""}
    return W


def captions(b):
    """Movie subtitle pkg (IGHW, header at 0x50: {type, hash off, entry off, blob off, 0, count});
    12-byte entries {key, ~0, stroff}; at stroff {u32 start_ms, u32 end_ms, UTF-8 text}."""
    _, _, eoff, _, _, n = struct.unpack_from(">6I", b, 0x50)
    out = []
    for i in range(n):
        so = struct.unpack_from(">I", b, eoff + i * 12 + 8)[0]
        t0, t1 = struct.unpack_from(">II", b, so)
        e = b.index(b"\0", so + 8)
        out.append({"start_ms": t0, "end_ms": t1, "text": clean(b[so + 8:e].decode("utf-8", "replace"))})
    return sorted(out, key=lambda c: c["start_ms"])


def video_still(ffmpeg, bik, png, t=3.0):
    if not ffmpeg or not bik.exists():
        return False
    png.parent.mkdir(parents=True, exist_ok=True)
    r = subprocess.run([ffmpeg, "-v", "error", "-y", "-ss", str(t), "-i", str(bik), "-frames:v", "1", "-vf",
                        "scale=640:-1", str(png)], capture_output=True)
    return r.returncode == 0 and png.exists()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--usrdir", default=USRDIR)
    ap.add_argument("--eboot", default=EBOOT)
    ap.add_argument("--lang", default="us")
    ap.add_argument("--ffmpeg", default=shutil.which("ffmpeg"))
    ap.add_argument("--out", default=str(Path(__file__).parent / "out" / "r3"))
    a = ap.parse_args()
    t0 = time.time()
    out = Path(a.out)
    usr = Path(a.usrdir)
    ps = Psarc(str(usr / "packed" / "game" / "global_cached.psarc"))

    pkg = ps.read("built/game/core_text_tags.%s.pkg" % a.lang)
    off0, size0 = struct.unpack_from(">II", pkg, 0x24)
    id2key = struct.unpack_from(">%dI" % (size0 // 4), pkg, off0)
    strings = {k: s for k, s, *_ in text_table(pkg)}
    hmap, table_off = tag_table(open(a.eboot, "rb").read(), len(id2key), "HUD_PROMPT_PRESS")

    def T(tag):
        i = hmap.get(djb2x(tag)) if tag else None
        if i is None or not id2key[i]:
            return None, None
        k = id2key[i]
        s = strings.get(k)
        if s is None or s == tag:  # untranslated placeholder
            return "%06x" % k, None
        return "%06x" % k, clean(s)

    assert T("KEY_WEAPON_BULLSEYE")[1] == "Bullseye", "tag table verification failed"

    J = [j for j in journal(ps.read("resistance/assets/configs/journal.csv")) if j.get("Disabled") != "1"]
    stats = weapon_stats(ps.read("resistance/assets/configs/weapon.csv"))
    img_dir = out / "img"
    n_img = 0

    def chap(j):
        c = j.get("Chapter")
        n, name = CHAPTERS.get(c, (None, c))
        return {"chapter_id": c, "chapter_number": n, "chapter": name}

    weapons = []
    for j in J:
        if j.get("Type") != "Weapon":
            continue
        nk, name = T(j["Name"])
        dk, desc = T(j["Description"])
        wpn = j.get("Sequence Number")
        w = {"id": wpn, "name": name, "name_tag": j["Name"], "name_key": nk, "description": desc,
             "description_tag": j["Description"], "description_key": dk, "journal": j["journal"]}
        w.update(chap(j))
        blk, mov = WEAPONS.get(wpn, (None, None))
        if blk in stats:
            w["stats_block"] = blk
            w["stats"] = {k: stats[blk][k] for k in STAT_KEYS if k in stats[blk]}
        if name:
            short = name.split()[-1] if wpn != "WPN_TYPE_MAGNUM" else "Magnum"
            w["upgrade_texts"] = [{"key": "%06x" % k, "text": clean(s)} for k, s in strings.items()
                                  if re.search(r"\b%s Upgrade [12]\b" % re.escape(short), s)]
        if mov:
            d = usr / "built" / "movies" / ("wpn_%s_fmv" % mov)
            bik = d / ("wpn_%s_fmv.bik" % mov)
            w["video"] = {"file": "built/movies/wpn_%s_fmv/wpn_%s_fmv.bik" % (mov, mov),
                          "mini": "built/movies/mini_wpn_%s_fmv/mini_wpn_%s_fmv.bik" % (mov, mov)}
            cap = d / ("wpn_%s_fmv.%s.pkg" % (mov, a.lang))
            if cap.exists():
                w["video"]["captions"] = captions(cap.read_bytes())
            png = img_dir / ("weapon_%s.png" % mov)
            if video_still(a.ffmpeg, bik, png):
                w["image"] = {"file": "img/" + png.name, "source": w["video"]["file"], "frame_time_s": 3.0,
                              "w": 640, "h": 360, "note": "still frame from the weapon tutorial video"}
                n_img += 1
        weapons.append(w)

    enemies = []
    for j in J:
        if j.get("Type") != "Enemy":
            continue
        nk, name = T(j["Name"])
        dk, desc = T(j["Text"] or j["Description"])
        e = {"id": j.get("Sequence Number"), "name": name, "name_tag": j["Name"], "name_key": nk,
             "description": desc, "description_tag": j.get("Text"), "description_key": dk, "journal": j["journal"],
             "image": None}
        e.update(chap(j))
        enemies.append(e)

    intel = []
    for j in J:
        if j.get("Type") not in TYPE_ORDER:
            continue
        tk, title = T(j["Name"])
        body_tag = j["Description"] if j.get("Type") != "Text" else (j.get("Text") or j["Description"])
        bk, body = T(body_tag)
        e = {"journal": j["journal"], "type": {"Text": "document", "Audio": "audio log",
                                                "Malikov": "Malikov journal (audio)"}[j["Type"]],
             "title": title, "title_tag": j["Name"], "title_key": tk, "text": body, "text_tag": body_tag,
             "text_key": bk, "level": j.get("Level"), "sequence": int(j["Sequence Number"])
             if (j.get("Sequence Number") or "").isdigit() else None}
        e.update(chap(j))
        if j.get("AudioSpec"):
            e["audio_spec"] = j["AudioSpec"]
        if body is None:
            e["note"] = "no text in the core table (likely an image-only document)"
        intel.append(e)
    order = {"document": 0, "audio log": 1, "Malikov journal (audio)": 2}
    intel.sort(key=lambda e: (e["chapter_number"] or 99, e["level"] or "", order[e["type"]], e["sequence"] or 0))

    comp = {"game": "Resistance 3", "lang": a.lang, "weapons": weapons, "enemies": enemies, "intel": intel,
            "enemies_note": "The pause-menu Journal shows enemies via a runtime image slot (img://journal0, "
                            "probably a 3D model render); no 2D enemy pictures were found in the global textures.",
            "tag_table_eboot_offset": table_off}
    write_json(out / "compendium.json", comp)
    print("weapons %d enemies %d intel %d images %d  %.1fs" % (len(weapons), len(enemies), len(intel), n_img,
                                                                time.time() - t0))


if __name__ == "__main__":
    sys.exit(main())
