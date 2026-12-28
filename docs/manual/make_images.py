"""Crops the raw screenshots and draws the numbered callouts used in the manuals (run by hand; the results are kept)."""
import os, sys
from PIL import Image, ImageDraw, ImageFont
RAW = sys.argv[1] if len(sys.argv) > 1 else "/home/claude/manual/raw"
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "img")
F = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", 17)
RED = (255, 72, 88)
W = (100, 56, 1500, 944)          # Roomtone's window
LY = (210, 120, 1390, 880)        # Lyricore's window
MS = (220, 120, 1380, 880)        # Master Session's window
BL = (200, 100, 1400, 900)        # Blenda's window
AS = (0, 0, 1240, 960)            # AutoSampler

def make(src, out, crop, marks=(), width=None, scale=1):
    im = Image.open(os.path.join(RAW, src + ".png")).convert("RGB")
    d = ImageDraw.Draw(im)
    for n, m in enumerate(marks, 1):
        x0, y0, x1, y1 = m[:4]
        where = m[4] if len(m) > 4 else "tl"
        d.rounded_rectangle((x0 - 3, y0 - 3, x1 + 3, y1 + 3), radius=6, outline=RED, width=3)
        cx, cy = {"tl": (x0 - 3, y0 - 3), "tr": (x1 + 3, y0 - 3), "b": ((x0 + x1) / 2, y1 + 15), "l": (x0 - 16, (y0 + y1) / 2),
                  "r": (x1 + 16, (y0 + y1) / 2)}[where]
        r = 13
        d.ellipse((cx - r, cy - r, cx + r, cy + r), fill=RED, outline="white", width=2)
        t = str(n); w = d.textlength(t, font=F)
        d.text((cx - w / 2, cy - 11), t, fill="white", font=F)
    im = im.crop(crop)
    if scale != 1:
        im = im.resize((round(im.width * scale), round(im.height * scale)), Image.LANCZOS)
    if width and im.width > width:
        im = im.resize((width, round(im.height * width / im.width)), Image.LANCZOS)
    im.save(os.path.join(OUT, out + ".jpg"), quality=86)

# ---- Roomtone
make("main1", "rt_studio", W, [
    (110, 68, 140, 98, "b"), (232, 66, 306, 100, "b"), (318, 66, 538, 100, "b"), (545, 66, 582, 100, "b"), (594, 66, 724, 100, "b"),
    (735, 66, 848, 100, "b"), (857, 66, 951, 100, "b"), (961, 66, 1018, 100, "b"), (1028, 66, 1088, 100, "b"),
    (1094, 66, 1154, 100, "b"), (1160, 66, 1220, 100, "b"), (1227, 66, 1286, 100, "b"), (1292, 66, 1352, 100, "b"),
    (1358, 66, 1418, 100, "b"), (1428, 66, 1492, 100, "b"),
    (106, 145, 322, 222, "tr"), (330, 114, 1495, 140, "b"), (576, 584, 1316, 664, "b"), (112, 682, 316, 710, "b")])
make("main1", "rt_header", (100, 140, 330, 230), [(118, 150, 160, 168, "tl"), (236, 148, 320, 170, "tr"), (122, 174, 262, 190, "b"),
     (282, 174, 312, 204, "r"), (114, 203, 226, 221, "b"), (236, 203, 274, 221, "b")], scale=2.2)
make("menu", "rt_menu", (100, 56, 900, 560))
make("addtrack", "rt_addtrack", (1150, 90, 1600, 330))
make("browse", "rt_browse", (1190, 110, 1500, 900))
make("browse_tr", "rt_browse_tr", (1190, 110, 1500, 900))
make("browse_fx", "rt_browse_fx", (1190, 110, 1500, 900))
make("keys", "rt_keys", (100, 860, 1500, 944) if False else (100, 640, 1500, 944))
make("sampler", "rt_pads", (100, 500, 1500, 944))
make("mixer", "rt_mixer", (100, 600, 1500, 944))
make("community", "rt_community", W)
make("fx_eq", "rt_eq", (100, 520, 1500, 944), [(110, 565, 358, 597, "tl"), (380, 605, 1140, 905, "b"), (1150, 604, 1480, 668, "tr"),
     (1160, 676, 1470, 780, "b"), (1320, 572, 1402, 600, "tr")])
make("fx_space", "rt_space", (100, 520, 1500, 700), [(380, 568, 444, 668, "b"), (472, 568, 536, 668, "b"), (564, 568, 720, 668, "b"),
     (748, 568, 904, 668, "b"), (922, 570, 1140, 612, "tr"), (922, 618, 1140, 660, "tr")])
make("addeffect", "rt_addeffect", (100, 520, 600, 860))
make("fx_voiceclean", "rt_voiceclean", (100, 520, 1500, 944))
make("pianoroll", "rt_pianoroll", (100, 500, 1500, 944), [(1098, 508, 1160, 536, "b"), (1170, 508, 1316, 536, "b"), (1328, 508, 1412, 536, "b"),
     (110, 542, 166, 830, "r"), (166, 542, 1482, 830, "tr"), (110, 840, 1490, 902, "b")])
make("drumgrid", "rt_drums", (100, 520, 1500, 944), [(110, 560, 215, 870, "r"), (220, 560, 1490, 870, "tr"), (1184, 527, 1334, 553, "b"),
     (1344, 527, 1410, 553, "b")])
make("region_menu", "rt_region_menu", (330, 210, 820, 420))
make("record_menu", "rt_record_menu", (535, 100, 1060, 340))
make("master_fx", "rt_master_fx", (100, 520, 1500, 700))
# ---- Master Session
for p in ["auto", "analyze", "ref", "eq", "tone", "dynamics", "color", "finish", "release"]:
    make("ms_" + p, "ms_" + p, MS)
make("ms_auto", "ms_auto_marked", MS, [(420, 132, 520, 164, "b"), (230, 178, 520, 208, "b"), (526, 178, 622, 208, "b"), (630, 178, 832, 208, "b"),
     (842, 178, 1060, 208, "b"), (1070, 178, 1370, 208, "b"), (266, 306, 476, 516, "tl"), (520, 300, 770, 520, "tr"), (812, 282, 1218, 520, "tr"),
     (812, 592, 1210, 860, "tl"), (1238, 282, 1362, 480, "tl")])
# ---- Lyricore
for p in ["main", "pitch", "clean", "eq", "dyn", "colour", "space", "output"]:
    make("ly_" + p, "ly_" + p, LY)
make("ly_main", "ly_main_marked", LY, [(380, 130, 800, 162, "b"), (828, 125, 1040, 165, "b"), (1048, 136, 1240, 156, "b"), (220, 182, 780, 210, "tr"),
     (278, 266, 726, 716, "tl"), (340, 764, 706, 860, "b"), (772, 238, 1192, 300, "tr"), (776, 312, 1190, 545, "tr"), (786, 565, 1180, 765, "b"),
     (1214, 182, 1382, 836, "tl")])
# ---- Blenda
for p in ["plugins", "mix", "blend", "sequence", "effects"]:
    make("bl_" + p, "bl_" + p, BL)
make("bl_plugins", "bl_plugins_marked", BL, [(214, 112, 444, 156, "b"), (452, 110, 1140, 152, "b"), (1290, 110, 1386, 152, "b"), (210, 186, 454, 452, "tr"),
     (210, 470, 450, 690, "tr"), (472, 164, 1128, 194, "b"), (474, 206, 1126, 236, "b"), (474, 270, 1126, 460, "tr"), (1146, 186, 1392, 216, "b"),
     (210, 720, 940, 800, "tl"), (968, 726, 1390, 754, "b"), (200, 806, 1400, 900, "tl")])
# ---- AutoSampler
make("as_vst", "as_window", AS, [(14, 56, 564, 268, "tr"), (14, 278, 564, 442, "tr"), (14, 452, 564, 680, "tr"), (14, 690, 564, 906, "tr"),
     (592, 56, 1226, 212, "tr"), (602, 214, 1216, 330, "tr"), (602, 486, 1216, 646, "tr"), (594, 672, 1226, 708, "b"), (592, 718, 1226, 958, "tl")], width=1240)
make("as_hw", "as_hardware", AS, width=1240)
print("ok", len(os.listdir(OUT)))
make("as_hw", "as_hw_presets", (0, 428, 580, 960), [(182, 560, 556, 582, "r"), (182, 586, 310, 606, "r"), (182, 620, 492, 650, "r"),
     (182, 660, 492, 690, "r"), (182, 696, 322, 716, "r"), (182, 724, 486, 744, "r"), (16, 772, 562, 944, "tr")])
print("ok2")
