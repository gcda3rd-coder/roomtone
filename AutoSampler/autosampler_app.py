#!/usr/bin/env python3
"""Roomtone AutoSampler - the app. Samples a hardware or software instrument note by note and preset by preset on its
own, and makes Roomtone instruments (plus Decent Sampler presets) of them. The work is done by autosampler.py."""
import json
import os
import queue
import threading
import time
import tkinter as tk
from tkinter import filedialog, messagebox, ttk

import autosampler as core

APP = "Roomtone AutoSampler"
HERE = os.path.dirname(os.path.abspath(__file__))
LAST = os.path.join(os.path.expanduser("~"), ".roomtone-autosampler.json")
BG, PANEL, TEXT, DIM, ACCENT = "#121318", "#1c1e26", "#e8e8ee", "#8a8d99", "#8a7cf0"


class App:
    def __init__(self, root):
        self.root = root
        root.title(APP)
        root.configure(bg=BG)
        root.geometry("1120x900")
        self.log_q = queue.Queue()
        self.worker = None
        st = ttk.Style()
        st.theme_use("clam")
        st.configure(".", background=BG, foreground=TEXT, fieldbackground=PANEL, bordercolor="#2a2d38")
        st.configure("TLabel", background=BG, foreground=TEXT)
        st.configure("Dim.TLabel", foreground=DIM)
        st.configure("Head.TLabel", font=("Segoe UI", 15, "bold"))
        st.configure("TButton", background=PANEL, foreground=TEXT, padding=6)
        st.configure("Go.TButton", background=ACCENT, foreground="black", padding=8, font=("Segoe UI", 11, "bold"))
        st.configure("TLabelframe", background=BG, foreground=ACCENT)
        st.configure("TLabelframe.Label", background=BG, foreground=ACCENT, font=("Segoe UI", 10, "bold"))
        st.configure("TCheckbutton", background=BG, foreground=TEXT)
        st.configure("TCombobox", fieldbackground=PANEL, foreground=TEXT)
        st.map("TCombobox", fieldbackground=[("readonly", PANEL)], foreground=[("readonly", TEXT)], selectbackground=[("readonly", PANEL)])

        self.v = {k: tk.StringVar() for k in (
            "midi_out", "audio_in", "channel", "low", "high", "step", "vels", "hold", "release", "gap", "output",
            "how", "key", "click_x", "click_y", "focus_x", "focus_y", "first_program", "bank_msb", "wait",
            "pix_x", "pix_y", "pix_color", "pix_mode", "pix_timeout", "name", "count")}
        self.loop = tk.BooleanVar(value=True)
        self.decent = tk.BooleanVar(value=True)
        self.use_pixel = tk.BooleanVar(value=False)

        top = ttk.Frame(root, padding=(14, 10))
        top.pack(fill="x")
        ttk.Label(top, text=APP, style="Head.TLabel").pack(side="left")
        ttk.Label(top, text="   samples your instruments on its own, then they're in Roomtone (My Instruments)", style="Dim.TLabel").pack(side="left")

        body = ttk.Frame(root, padding=(14, 0))
        body.pack(fill="both", expand=True)
        left = ttk.Frame(body)
        left.pack(side="left", fill="y")
        right = ttk.Frame(body)
        right.pack(side="left", fill="both", expand=True, padx=(14, 0))

        def row(parent, label, widget_fn, hint=""):
            f = ttk.Frame(parent)
            f.pack(fill="x", pady=2)
            ttk.Label(f, text=label, width=17).pack(side="left")
            w = widget_fn(f)
            w.pack(side="left", fill="x", expand=True)
            if hint:
                ttk.Label(f, text=hint, style="Dim.TLabel").pack(side="left", padx=6)
            return w

        io = ttk.LabelFrame(left, text="Instrument connection", padding=8)
        io.pack(fill="x", pady=4)
        self.midi_box = row(io, "MIDI out", lambda f: ttk.Combobox(f, textvariable=self.v["midi_out"], width=30))
        self.audio_box = row(io, "Audio in", lambda f: ttk.Combobox(f, textvariable=self.v["audio_in"], width=30))
        row(io, "MIDI channel", lambda f: ttk.Entry(f, textvariable=self.v["channel"], width=6))
        ttk.Button(io, text="Refresh devices", command=self.refresh_devices).pack(anchor="w", pady=(4, 0))

        nt = ttk.LabelFrame(left, text="Notes", padding=8)
        nt.pack(fill="x", pady=4)
        row(nt, "Lowest / highest", lambda f: self._pair(f, "low", "high"))
        row(nt, "Every", lambda f: ttk.Combobox(f, textvariable=self.v["step"], values=["1", "2", "3", "4", "6", "12"], width=6), "semitones")
        row(nt, "Loudness layers", lambda f: ttk.Entry(f, textvariable=self.v["vels"], width=18), "velocities, e.g. 64,120")
        row(nt, "Hold / ring", lambda f: self._pair(f, "hold", "release"), "seconds")
        ttk.Checkbutton(nt, text="Auto-loop sustained notes", variable=self.loop).pack(anchor="w")

        ps = ttk.LabelFrame(left, text="Presets", padding=8)
        ps.pack(fill="x", pady=4)
        row(ps, "Change presets by", lambda f: ttk.Combobox(f, textvariable=self.v["how"], state="readonly", width=28,
            values=["MIDI program change", "a key press", "a mouse click", "don't change (one preset)"]))
        row(ps, "Key", lambda f: ttk.Entry(f, textvariable=self.v["key"], width=14), "e.g. right, pagedown, ctrl+right")
        row(ps, "Click at x / y", lambda f: self._pair(f, "click_x", "click_y", pick=True))
        row(ps, "Focus window x / y", lambda f: self._pair(f, "focus_x", "focus_y", pick=True))
        row(ps, "First program / bank", lambda f: self._pair(f, "first_program", "bank_msb"))
        row(ps, "Wait after change", lambda f: ttk.Entry(f, textvariable=self.v["wait"], width=6), "seconds")

        rd = ttk.LabelFrame(left, text="Ready check (pixel colour)", padding=8)
        rd.pack(fill="x", pady=4)
        ttk.Checkbutton(rd, text="Wait for a pixel before sampling each preset", variable=self.use_pixel).pack(anchor="w")
        row(rd, "Pixel x / y", lambda f: self._pair(f, "pix_x", "pix_y", pick=True, colour=True))
        row(rd, "Colour (r,g,b)", lambda f: ttk.Entry(f, textvariable=self.v["pix_color"], width=14))
        row(rd, "Wait until", lambda f: ttk.Combobox(f, textvariable=self.v["pix_mode"], state="readonly", width=24,
            values=["it changes", "it is this colour"]))
        row(rd, "Give up after", lambda f: ttk.Entry(f, textvariable=self.v["pix_timeout"], width=6), "seconds")

        # right: what to name them, where they go, the list, and the log
        nm = ttk.LabelFrame(right, text="Names and output", padding=8)
        nm.pack(fill="x", pady=4)
        row(nm, "Instrument name", lambda f: ttk.Entry(f, textvariable=self.v["name"], width=28))
        row(nm, "How many presets", lambda f: ttk.Entry(f, textvariable=self.v["count"], width=6), "(or list names below)")
        ttk.Label(nm, text="Preset names, one per line (optional; else numbered):", style="Dim.TLabel").pack(anchor="w")
        self.names = tk.Text(nm, height=6, bg=PANEL, fg=TEXT, insertbackground=TEXT, relief="flat")
        self.names.pack(fill="x")
        out = row(nm, "Save to", lambda f: ttk.Entry(f, textvariable=self.v["output"], width=36))
        ttk.Button(nm, text="Choose folder...", command=self.choose_out).pack(anchor="w", pady=(4, 0))
        ttk.Checkbutton(nm, text="Also write Decent Sampler presets (.dspreset)", variable=self.decent).pack(anchor="w")

        btns = ttk.Frame(right)
        btns.pack(fill="x", pady=8)
        self.go = ttk.Button(btns, text="Start sampling", style="Go.TButton", command=self.start)
        self.go.pack(side="left")
        ttk.Button(btns, text="Stop", command=self.stop).pack(side="left", padx=6)
        ttk.Button(btns, text="Test (no instrument)", command=lambda: self.start(dry=True)).pack(side="left")
        ttk.Button(btns, text="Save settings...", command=self.save_as).pack(side="right")
        ttk.Button(btns, text="Load settings...", command=self.load_from).pack(side="right", padx=6)

        self.log = tk.Text(right, bg="#0d0e12", fg="#b9f6ca", insertbackground=TEXT, relief="flat", font=("Consolas", 10))
        self.log.pack(fill="both", expand=True)
        self.say("Ready. 1) Pick the MIDI out that reaches your instrument and the audio in its sound comes back on. "
                 "2) Choose how presets change. 3) Start sampling. Use 'Pick' buttons to set screen spots: you get 3 seconds to point.\n")

        self.load(LAST if os.path.exists(LAST) else None)
        self.refresh_devices()
        root.after(100, self.pump)

    # ---------------------------------------------------------------- helpers
    def _pair(self, f, a, b, pick=False, colour=False):
        fr = ttk.Frame(f)
        ttk.Entry(fr, textvariable=self.v[a], width=7).pack(side="left")
        ttk.Entry(fr, textvariable=self.v[b], width=7).pack(side="left", padx=4)
        if pick:
            ttk.Button(fr, text="Pick", width=5, command=lambda: self.pick(a, b, colour)).pack(side="left")
        return fr

    def say(self, text):
        self.log.insert("end", text if text.endswith("\n") else text + "\n")
        self.log.see("end")

    def pump(self):
        try:
            while True:
                self.say(self.log_q.get_nowait())
        except queue.Empty:
            pass
        if self.worker and not self.worker.is_alive():
            self.worker = None
            self.go.state(["!disabled"])
        self.root.after(150, self.pump)

    def pick(self, a, b, colour):
        self.say("Point the mouse at the spot... 3")
        def done():
            import pyautogui
            x, y = pyautogui.position()
            self.v[a].set(str(x))
            self.v[b].set(str(y))
            if colour:
                self.v["pix_color"].set(",".join(str(c) for c in pyautogui.pixel(x, y)))
            self.say(f"  picked x={x} y={y}" + (f", colour {self.v['pix_color'].get()}" if colour else ""))
        self.root.after(1000, lambda: self.say("2"))
        self.root.after(2000, lambda: self.say("1"))
        self.root.after(3000, done)

    def refresh_devices(self):
        try:
            import mido
            self.midi_box["values"] = mido.get_output_names()
        except Exception as e:
            self.say(f"(MIDI not available: {e})")
        try:
            import sounddevice as sd
            self.audio_box["values"] = [f"{i}: {d['name']}" for i, d in enumerate(sd.query_devices()) if d["max_input_channels"] > 0]
        except Exception as e:
            self.say(f"(audio not available: {e})")

    def choose_out(self):
        d = filedialog.askdirectory(title="Where should the instruments go?")
        if d:
            self.v["output"].set(d)

    # ---------------------------------------------------------------- settings <-> config
    def config(self):
        g = lambda k, d="": self.v[k].get().strip() or d
        how_label = g("how", "don't change (one preset)")
        how = None
        if how_label.startswith("MIDI"):
            how = {"type": "program", "first": int(g("first_program", "0"))}
            if g("bank_msb"):
                how["bank_msb"] = int(g("bank_msb"))
        elif how_label.startswith("a key"):
            how = {"type": "key", "key": g("key", "right")}
        elif how_label.startswith("a mouse"):
            how = {"type": "click", "x": int(g("click_x", "0")), "y": int(g("click_y", "0"))}
        if how:
            how["wait"] = float(g("wait", "1.0"))
            if how["type"] != "program" and g("focus_x"):
                how["focus"] = {"x": int(g("focus_x")), "y": int(g("focus_y", "0"))}
        names = [n.strip() for n in self.names.get("1.0", "end").splitlines() if n.strip()]
        cfg = {
            "name": g("name", "Sampled"), "midi_out": g("midi_out"), "midi_channel": int(g("channel", "1")),
            "audio_in": int(g("audio_in").split(":")[0]) if g("audio_in") and g("audio_in").split(":")[0].isdigit() else None,
            "notes": {"low": g("low", "C2"), "high": g("high", "C7"), "step": int(g("step", "3"))},
            "velocities": [int(x) for x in g("vels", "100").replace(" ", "").split(",") if x],
            "hold": float(g("hold", "2")), "release": float(g("release", "1.5")), "gap": float(g("gap", "0.15")),
            "auto_loop": self.loop.get(), "decent_sampler": self.decent.get(),
            "output": g("output", "~/Documents/Roomtone/My Instruments"), "next_preset": how,
        }
        if names:
            cfg["presets"] = [{"name": n} for n in names]
        else:
            cfg["preset_count"] = int(g("count", "1")) if how else 1
        if self.use_pixel.get() and g("pix_x"):
            chk = {"x": int(g("pix_x")), "y": int(g("pix_y", "0")), "tolerance": 30, "timeout": float(g("pix_timeout", "15"))}
            if g("pix_mode", "it changes").startswith("it changes"):
                chk["changes"] = True
            else:
                chk["color"] = [int(c) for c in g("pix_color", "0,0,0").split(",")]
            cfg["ready_pixel"] = chk
        return cfg

    def load(self, path):
        d = {"midi_out": "", "audio_in": "", "channel": "1", "low": "C2", "high": "C7", "step": "3", "vels": "64,120", "hold": "2.0",
             "release": "1.5", "gap": "0.15", "output": "~/Documents/Roomtone/My Instruments", "how": "MIDI program change", "key": "right",
             "wait": "1.5", "first_program": "0", "pix_mode": "it changes", "pix_timeout": "15", "name": "My Synth", "count": "8"}
        if path:
            try:
                d.update(json.load(open(path)))
            except Exception:
                pass
        for k, var in self.v.items():
            var.set(str(d.get(k, "")))
        self.names.delete("1.0", "end")
        self.names.insert("1.0", d.get("names", ""))
        self.loop.set(bool(d.get("loop", True)))
        self.decent.set(bool(d.get("decent", True)))
        self.use_pixel.set(bool(d.get("use_pixel", False)))

    def snapshot(self):
        d = {k: var.get() for k, var in self.v.items()}
        d.update(names=self.names.get("1.0", "end").strip(), loop=self.loop.get(), decent=self.decent.get(), use_pixel=self.use_pixel.get())
        return d

    def save_as(self):
        p = filedialog.asksaveasfilename(defaultextension=".json", filetypes=[("AutoSampler settings", "*.json")])
        if p:
            json.dump(self.snapshot(), open(p, "w"), indent=1)

    def load_from(self):
        p = filedialog.askopenfilename(filetypes=[("AutoSampler settings", "*.json")])
        if p:
            self.load(p)

    # ---------------------------------------------------------------- run
    def start(self, dry=False):
        if self.worker:
            return
        try:
            cfg = self.config()
        except Exception as e:
            messagebox.showerror(APP, f"Check the settings: {e}")
            return
        json.dump(self.snapshot(), open(LAST, "w"), indent=1)
        if dry:
            cfg.update(midi_out="", next_preset=None, ready_pixel=None, hold=0.6, release=0.4,
                       notes={"low": "C3", "high": "C5", "step": 12}, presets=[{"name": cfg["name"] + " (test)"}])
        self.go.state(["disabled"])
        self.say(f"\n=== {'Test' if dry else 'Sampling'} started {time.strftime('%H:%M:%S')} ===")

        def work():
            try:
                core.run(cfg, dry=dry, log=lambda *a, **k: self.log_q.put(" ".join(str(x) for x in a)))
            except SystemExit as e:
                self.log_q.put(f"!! {e}")
            except Exception as e:
                self.log_q.put(f"!! {type(e).__name__}: {e}")
        self.worker = threading.Thread(target=work, daemon=True)
        self.worker.start()

    def stop(self):
        core.STOP["now"] = True
        self.say("Stopping after this note...")


if __name__ == "__main__":
    root = tk.Tk()
    App(root)
    root.mainloop()
