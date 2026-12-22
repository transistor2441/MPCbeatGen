#!/usr/bin/env python3
"""make_skin.py - draws MPCbeatGen's screens into skins/.

PLAY and SETUP come from ui.json through the SDK's generator; GEN (the Keep / Change matrix), PATTERN and MIDI are
added here, with their pictures and their Q-Links. Needs Pillow.

From the SDK folder, whenever ui.json, this file or the parameter list changes:
    python3 tools/build.py plugins/MPCbeatGen          # writes build/params.json
    python3 plugins/MPCbeatGen/make_skin.py            # writes skins/
    python3 tools/build.py plugins/MPCbeatGen          # puts skins/ in the plugin
"""
import json, os, shutil, subprocess, sys, tempfile
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
SDK = os.path.dirname(os.path.dirname(HERE))
OUT = os.path.join(HERE, "skins")
RED, AMBER, GREEN = (0xd3, 0x11, 0x45, 255), (0xf0, 0xa5, 0x20, 255), (0x4c, 0xe0, 0x6a, 255)
KEY, EDGE, PANEL, WHITE, MUTED, DARK = (0x3a, 0x3a, 0x40, 255), (0x8a, 0x8a, 0x92, 255), (0x2a, 0x2a, 0x2d, 255), (255, 255, 255, 255), (0xa8, 0xa8, 0xae, 255), (0x14, 0x14, 0x16, 255)
SECTIONS = ["MAIN", "VAR1", "VAR2", "BREAK1", "BREAK2", "FILL1", "FILL2"]


class Pairs(list):              # a JSON object that keeps its duplicate keys (the MPC's overlays have some)
    def __getitem__(self, k):
        return next(v for a, v in self if a == k) if isinstance(k, str) else list.__getitem__(self, k)
    def put(self, k, v):
        for i, (a, _) in enumerate(self):
            if a == k:
                self[i] = (k, v); return
        self.append((k, v))


def P(o):
    if isinstance(o, dict): return Pairs((k, P(v)) for k, v in o.items())
    if isinstance(o, list) and not isinstance(o, Pairs): return [P(v) for v in o]
    return o


def dump(o):
    if isinstance(o, Pairs): return "{" + ",".join("\n%s:%s" % (json.dumps(k), dump(v)) for k, v in list.__iter__(o)) + "}"
    if isinstance(o, list): return "[" + ",".join(dump(v) for v in o) + "]"
    return json.dumps(o)


# ---- pictures --------------------------------------------------------------------------------------------------------
def font(size, bold=True):
    d = os.path.join(SDK, "tools", "fonts")
    names = [f for f in os.listdir(d) if f.startswith("Titillium") and f.endswith(".ttf")]
    want = "SemiBold.ttf" if bold else "Regular.ttf"
    return ImageFont.truetype(os.path.join(d, next(f for f in names if f.endswith(want))), size)


def centred(d, box, text, size, colour, bold=True):
    f = font(size, bold); x0, y0, x1, y1 = box
    while d.textlength(text, font=f) > x1 - x0 - 8 and size > 12: size -= 1; f = font(size, bold)
    d.text(((x0 + x1) / 2, (y0 + y1) / 2), text, font=f, fill=colour, anchor="mm")


def key(name, text, w, h, size=26, fill=KEY, edge=EDGE, colour=WHITE):
    im = Image.new("RGBA", (w * 2, h * 2)); d = ImageDraw.Draw(im)
    d.rounded_rectangle([2, 2, w * 2 - 3, h * 2 - 3], radius=18, fill=fill, outline=edge, width=4)
    centred(d, (0, 0, w * 2, h * 2), text, size * 2, colour)
    im.resize((w, h), Image.LANCZOS).save(os.path.join(OUT, name + ".png"))


def push(name, text, w, h, size=26, fill=KEY):
    key(name, text, w, h, size, fill); key(name + "_on", text, w, h, size, WHITE, WHITE, DARK)


def panel(name, w, h, number=None):
    im = Image.new("RGBA", (w * 2, h * 2)); d = ImageDraw.Draw(im)
    d.rounded_rectangle([1, 1, w * 2 - 2, h * 2 - 2], radius=18, fill=PANEL, outline=(0x43, 0x43, 0x47, 255), width=2)
    if number: d.text((20, 6), number, font=font(48), fill=MUTED)
    im.resize((w, h), Image.LANCZOS).save(os.path.join(OUT, name + ".png"))


# ---- entries ---------------------------------------------------------------------------------------------------------
def entry(name, kind, data, r, remap=None, focus="No", when="Always"):
    return P({"version": 2, "componentData": {"version": 1, "name": name, "type": kind, "data": data},
              "handle remapping": {"version": 1, "map": [{"key": "Data", "value": remap}] if remap else []},
              "bounds": {"version": 1, "acceptsHWFocus": focus, "showWhenDataModelInvalid": "Show", "whenVisible": when, "boundsType": "Absolute", "bounds": "%d %d %d %d" % tuple(r)}})
def image(name, png, r): return entry(name, "Image", {"version": 2, "imageType": "Regular", "colour": "0", "image": png + ".png"}, r)
def strip(name, png, frames, h, r): return entry(name, "Image", {"version": 2, "imageType": "FilmStrip", "colour": "0", "image": png + ".png", "numFrames": frames, "handleName": h}, r)
def style(size, colour="ffffffff", just="horizontallyCentred verticallyCentred"):
    return {"version": 1, "font": {"version": 1, "name": "Titillium Web", "style": "Regular", "height": float(size)}, "colour": colour, "justification": just, "case": "Original"}
def label(name, h, r, size, colour="ffffffff", just="left verticallyCentred"):
    return entry(name, "Label", {"version": 1, "textStyle": style(size, colour, just), "type": "Value", "handleName": h}, r)
def button(name, on, off, h, r, bid=1, group=1): return entry(name, "Button", {"version": 2, "onImage": on + ".png", "offImage": off + ".png", "buttonId": bid, "numButtonsInGroup": group, "handleName": h, "gestureBehaviour": "Instant"}, r, focus="Yes")
def momentary(name, png, h, r):    # red / white while the finger is down, back when it lifts (as in MPCtakt)
    return entry(name, "Button", {"version": 2, "onImage": png + "_on.png", "offImage": png + ".png", "buttonId": 1, "numButtonsInGroup": 1, "handleName": "ResetOnGestureEnd/" + h, "gestureBehaviour": "Hold"}, r, focus="Yes")


def value_def(w, h, size, overlay):    # a value: drag it, turn the Q-Link or the wheel, double tap for the big knob
    act = lambda on, what, extra="": {"version": 1, "onAction": on, "handler": what, "handleName": "Data", "additionalData": extra}
    none = {"version": 1, "colour": "0", "image": "Invalid"}
    return P({"version": 2, "actions": [act("Mouse Down", "Q-Link"), act("Double Click", "Show Overlay", overlay), act("Enter Pressed", "Show Overlay", overlay)],
              "backgroundData": {"version": 1, "focussed": none, "unfocussed": none}, "ignoreMousePresses": False, "disableCoarseDataWheel": False,
              "componentsData": [
                  entry("focus", "Focus", {"version": 1, "backgroundColour": "19ffffff", "outlineColour": "ffd31145", "backgroundInset": 2.0, "outlineThickness": 2.0}, (0, 0, w, h), when="WhenFocussed"),
                  entry("value", "Knob", {"version": 4, "knobType": "ValueSlider", "textStyle": style(size), "dragOrientation": "Vertical", "handleName": "Data"}, (2, 0, w - 4, h))]})


def main():
    params = json.load(open(os.path.join(HERE, "build", "params.json"), encoding="utf-8"))["params"]
    index = {p["name"]: p["index"] for p in params}
    prm = lambda n: "Parameter %d" % index[n]
    tmp = tempfile.mkdtemp()
    subprocess.check_call([sys.executable, os.path.join(SDK, "tools", "gen_ui.py"), "--params", os.path.join(HERE, "build", "params.json"), "--ui", os.path.join(HERE, "ui.json"),
                           "--out", tmp, "--kit-cache", os.path.join(HERE, "build")])
    shutil.rmtree(OUT, ignore_errors=True); shutil.copytree(tmp, OUT); shutil.rmtree(tmp)
    load = lambda f: json.load(open(os.path.join(OUT, f), encoding="utf-8"), object_pairs_hook=Pairs)
    tui, ql = load("TUI.json"), load("Q-Links.json")
    page = tui["pageData"]; defs = page["componentDefinitions"]["localComponentDefinitions"]; tabs = page["tabs"]
    overlay = next(d["key"] for d in defs if "knob" in d["key"].lower() and "overlay" in d["key"].lower())

    # every choice and on / off parameter shown here turns step by step, with its names
    reps = page["replacementStrings"]; have = {r["key"] for r in reps}
    for p in params:
        if p.get("choices") and "Parameter %d" % p["index"] not in have: reps.append(P({"key": "Parameter %d" % p["index"], "value": list(p["choices"])}))

    def tab(name, comps, frames, fn, sub=0):
        root = {"version": 2, "actions": [], "backgroundData": {"version": 1, "focussed": {"version": 1, "colour": "ff1e1d1e", "image": "Invalid"}, "unfocussed": {"version": 1, "colour": "ff1e1d1e", "image": "Invalid"}},
                "ignoreMousePresses": False, "disableCoarseDataWheel": False, "componentsData": comps}
        return P({"version": 1, "tabName": name, "fnKeyIndex": fn, "fnKeySubIndex": sub, "componentDefinition": root, "qlinkBoundsData": ["%d %d %d %d" % f for f in frames]})
    def qmap(fn, sub, names):          # names[i] = the parameter of Q-Link i + 1 (1 = bottom left, like the pads)
        return P({"Tab": fn + 1, "SubTab": sub + 1, "Bank Direction": "RowTopDown", "Q-Links": {"Q-Link %d" % (i + 1): index[n] if n else -1 for i, n in enumerate(names)}})
    def define(name, *a): defs.append(P({"key": name, "value": value_def(*a, overlay)}))
    pads = [(k, k % 4, 3 - k // 4) for k in range(16)]       # pad 1 bottom left, 13 top left

    # ---- GEN
    L, LW = 16, 460
    push("bg_prev", "<", 60, 52, 30); push("bg_next", ">", 60, 52, 30)
    panel("bg_value", LW - 136, 52)
    push("bg_gen", "GENERATE", 220, 62, 32, RED); push("bg_undo", "UNDO", 112, 62, 24); push("bg_export", "EXPORT", 112, 62, 24)
    key("bg_change", "CHANGE", 173, 52, 24); key("bg_keep", "KEEP", 173, 52, 24, AMBER, (255, 0xd0, 0x70, 255), DARK)
    for s in SECTIONS: key("bg_s_" + s, s, 200, 50, 26); key("bg_s_%s_on" % s, s, 200, 50, 26, RED, WHITE)
    key("bg_change2", "CHANGE", 190, 50, 24); key("bg_keep2", "KEEP", 190, 50, 24, AMBER, (255, 0xd0, 0x70, 255), DARK)
    lamp = Image.new("RGBA", (54, 398 * 8)); d = ImageDraw.Draw(lamp)
    for f in range(7):
        y = f * 398 + f * 58; d.polygon([(14, y + 11), (14, y + 39), (42, y + 25)], fill=GREEN)
    lamp.save(os.path.join(OUT, "bg_playing.png"))
    CW, CH = 189, 147
    for k in range(16): panel("bg_pad%02d" % (k + 1), CW, CH, "%02d" % (k + 1))
    define("bgStyle", LW - 136, 52, 34); define("bgInst", 173, 48, 32)
    c = []
    for y, name, a, b in ((6, "Category", "Cat Prev", "Cat Next"), (62, "Style", "Style Prev", "Style Next")):
        c += [image(name + " panel", "bg_value", (L + 68, y, LW - 136, 52)), momentary(a, "bg_prev", prm(a), (L, y, 60, 52)), momentary(b, "bg_next", prm(b), (L + LW - 60, y, 60, 52)),
              entry(name, "bgStyle", {"version": 1, "handleName": "Data"}, (L + 68, y, LW - 136, 52), prm(name), "Yes")]
    c += [momentary("Generate", "bg_gen", prm("Generate"), (L, 120, 220, 62)), momentary("Undo", "bg_undo", prm("Undo"), (L + 228, 120, 112, 62)), momentary("Export MIDI", "bg_export", prm("Export MIDI"), (L + 348, 120, 112, 62)),
          label("message", prm("Message"), (L + 4, 183, LW - 8, 32), 24, "ff4ce06a")]
    c.append(strip("playing", "bg_playing", 8, prm("Playing"), (L + LW - 54, 216, 54, 398)))
    for i, s in enumerate(SECTIONS):
        c.append(button(s, "bg_s_%s_on" % s, "bg_s_" + s, prm("Section"), (L, 216 + 58 * i, 200, 50), i, 7))
        c.append(button("Keep " + s, "bg_keep2", "bg_change2", prm("Keep " + s), (L + 208, 216 + 58 * i, 190, 50)))
    for k, col, row in pads:
        x, y = 492 + col * (CW + 8), 8 + row * (CH + 8); n = "%02d" % (k + 1)
        c += [image("pad " + n, "bg_pad" + n, (x, y, CW, CH)), entry("Inst " + n, "bgInst", {"version": 1, "handleName": "Data"}, (x + 8, y + 36, 173, 48), prm("Inst " + n), "Yes"),
              button("Keep " + n, "bg_keep", "bg_change", prm("Keep " + n), (x + 8, y + 88, 173, 52))]
    gen = tab("GEN", c, [(489, 5 + r * (CH + 8), 4 * (CW + 8) - 2, CH + 6) for r in range(4)], 0)

    # ---- PATTERN
    X0, Y0, RH, GW = 200, 86, 33, 264
    for s in SECTIONS: key("bg_t_" + s, s, 112, 52, 24); key("bg_t_%s_on" % s, s, 112, 52, 24, RED, WHITE)
    for b in "1234": key("bg_b" + b, b, 58, 52, 26); key("bg_b%s_on" % b, b, 58, 52, 26, WHITE, WHITE, DARK)
    push("bg_gen2", "GENERATE", 126, 52, 24, RED)
    grid = Image.new("RGBA", (GW, 32 * 81)); d = ImageDraw.Draw(grid)
    for f in range(81):
        v = f
        for i in range(4):
            level, v = v % 3, v // 3
            x = i * 66 + (2 if i else 4); y = f * 32
            if level == 0: d.rounded_rectangle([x, y + 2, i * 66 + 63, y + 29], radius=4, fill=(0x33, 0x33, 0x38, 255) if i == 0 else (0x29, 0x29, 0x2d, 255))
            elif level == 1: d.rounded_rectangle([x, y + 8, i * 66 + 63, y + 23], radius=4, fill=(0xb0, 0x2a, 0x4e, 255))
            else: d.rounded_rectangle([x, y + 2, i * 66 + 63, y + 29], radius=4, fill=(0xff, 0x3d, 0x6e, 255))
    grid.save(os.path.join(OUT, "bg_grid.png"))
    head = Image.new("RGBA", (GW * 4, 16 * 17)); d = ImageDraw.Draw(head)
    for f in range(17):
        for i in range(16):
            here = i == f
            d.rounded_rectangle([i * 66 + 3, f * 16 + 3, i * 66 + 62, f * 16 + 12], radius=4, fill=GREEN if here else (0x5a, 0x5a, 0x60, 255) if i % 4 == 0 else (0x36, 0x36, 0x3a, 255))
    head.save(os.path.join(OUT, "bg_head.png"))
    num = Image.new("RGBA", (40, RH * 16)); d = ImageDraw.Draw(num)
    for k in range(16): d.text((36, k * RH + 16), str(k + 1), font=font(22), fill=MUTED, anchor="rm")
    num.save(os.path.join(OUT, "bg_nums.png"))
    c = [button(s, "bg_t_%s_on" % s, "bg_t_" + s, prm("Section"), (16 + 118 * i, 6, 112, 52), i, 7) for i, s in enumerate(SECTIONS)]
    c += [button("bar " + b, "bg_b%s_on" % b, "bg_b" + b, prm("View Bar"), (858 + 66 * i, 6, 58, 52), i, 4) for i, b in enumerate("1234")]
    c += [momentary("Generate", "bg_gen2", prm("Generate"), (1138, 6, 126, 52)), strip("head", "bg_head", 17, prm("Step"), (X0, 66, GW * 4, 16)), image("numbers", "bg_nums", (4, Y0, 40, RH * 16))]
    for k in range(16):
        c.append(label("name %02d" % (k + 1), prm("Inst %02d" % (k + 1)), (54, Y0 + k * RH, 144, 32), 26))
        c += [strip("g%02d %d" % (k + 1, q), "bg_grid", 81, prm("Grid %02d" % (k * 4 + q)), (X0 + q * GW, Y0 + k * RH, GW, 32)) for q in range(4)]
    pattern = tab("PATTERN", c, [], 1)

    # ---- MIDI: notes and channels, laid out like the pads; two sub-tabs that differ by what the Q-Links turn
    MW = 306
    for k in range(16): panel("bg_mid%02d" % (k + 1), MW, 144, "%02d" % (k + 1))
    define("bgNote", 168, 60, 36); define("bgChan", 112, 60, 34)
    def midi(name, what, sub):
        c = []
        for k, col, row in pads:
            x, y = 16 + col * (MW + 8), 8 + row * 154; n = "%02d" % (k + 1)
            c += [image("pad " + n, "bg_mid" + n, (x, y, MW, 144)), label("inst " + n, prm("Inst " + n), (x + 56, y + 6, MW - 66, 40), 30, "ffa8a8ae"),
                  entry("Note " + n, "bgNote", {"version": 1, "handleName": "Data"}, (x + 8, y + 66, 168, 60), prm("Note " + n), "Yes"), entry("Channel " + n, "bgChan", {"version": 1, "handleName": "Data"}, (x + 184, y + 66, 112, 60), prm("Channel " + n), "Yes")]
        return tab(name, c, [(12, 5 + r * 154, 4 * MW + 32, 150) for r in range(4)], 3, sub)

    # ---- PLAY and SETUP: the push buttons go in the free places of ui.json
    sx, sy = [23, 343, 663, 983], [45, 196, 346, 497]
    play, setup = tabs[0], tabs[1]
    for png, text in (("bg_kit", "STYLE KIT"), ("bg_allc", "ALL CHANGE"), ("bg_allk", "ALL KEEP"), ("bg_map", "APPLY MAP"), ("bg_exp", "EXPORT .MID")): push(png, text, 240, 72, 28)
    def add(t, items): t["componentDefinition"]["componentsData"].extend(items)
    add(play, [momentary(n, g, prm(n), (sx[i] + 19, sy[3] + 18, 240, 72)) for i, (n, g) in enumerate((("Style Kit", "bg_kit"), ("All Change", "bg_allc"), ("All Keep", "bg_allk")))])
    add(setup, [momentary("Apply Map", "bg_map", prm("Apply Map"), (sx[1] + 19, sy[0] + 18, 240, 72)), momentary("Export MIDI", "bg_exp", prm("Export MIDI"), (sx[3] + 19, sy[0] + 18, 240, 72)),
                label("port", prm("Port"), (sx[1] + 19, sy[1] + 20, 560, 60), 30, "ff4ce06a"), label("message", prm("Message"), (sx[0] + 10, sy[2] + 20, 900, 60), 30, "ffffffff")])
    play.put("fnKeyIndex", 2); setup.put("fnKeyIndex", 4)
    tabs[:] = [gen, pattern, play, midi("NOTES", "Note", 0), midi("CHANNELS", "Channel", 1), setup]

    m = ql["Screen Mode Q-Links"]["map"]
    old_play, old_setup = m[0], m[1]
    old_play.put("Tab", 3); old_setup.put("Tab", 5)
    insts = ["Inst %02d" % (k + 1) for k in range(16)]
    shape = [None] * 4 + ["Swing", "Hum Vel", "Hum Time", "Vel Level"] + ["Section", "Change At", "Auto Fill", "Fill Type"] + ["Style", "Density", "Random", "Variation"]
    m[:] = [qmap(0, 0, insts), qmap(1, 0, shape), old_play, qmap(3, 0, ["Note %02d" % (k + 1) for k in range(16)]), qmap(3, 1, ["Channel %02d" % (k + 1) for k in range(16)]), old_setup]
    ql["Program Mode Q-Links"][:] = [("Q-Link %d" % (i + 1), index[n] if n else -1) for i, n in enumerate(shape)]
    for f, o in (("TUI.json", tui), ("Q-Links.json", ql)): open(os.path.join(OUT, f), "w", encoding="utf-8").write(dump(o) + "\n")
    print("skins/: %d tabs, %d pictures" % (len(tabs), sum(f.endswith(".png") for f in os.listdir(OUT))))


main()
