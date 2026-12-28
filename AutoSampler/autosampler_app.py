#!/usr/bin/env python3
"""AutoSampler - the app. Samples a VST3 instrument (loaded right here) or any MIDI instrument note by note and preset by
preset on its own, and saves each sound as a multisampled instrument (FLAC + SFZ + Decent Sampler) in a folder you
choose. The work is done by autosampler.py."""
import json
import sys
import os
import queue
import threading
import time
import tkinter as tk
from tkinter import filedialog, messagebox, ttk

import autosampler as core
import plughost

APP = "AutoSampler"
HERE = os.path.dirname(os.path.abspath(__file__))
LAST = os.path.join(os.path.expanduser("~"), ".autosampler.json")
SOUNDS = os.path.join(os.path.expanduser("~"), ".autosampler-sounds.json")   # the sounds added from a plug-in's window


def write_json(path, data):
    """never leaves a half-written file behind"""
    with open(path + ".tmp", "w") as f:
        json.dump(data, f, indent=1)
    os.replace(path + ".tmp", path)
BG, PANEL, TEXT, DIM, ACCENT = "#121318", "#1c1e26", "#e8e8ee", "#8a8d99", "#8a7cf0"


class App:
    def __init__(self, root):
        self.root = root
        root.title(APP)
        root.configure(bg=BG)
        # open at a size that fits the screen (the taskbar takes some of it)
        sw, sh = root.winfo_screenwidth(), root.winfo_screenheight()
        root.geometry("%dx%d+20+10" % (min(1240, sw - 40), min(900, sh - 110)))
        root.minsize(900, 500)
        self.log_q = queue.Queue()
        self.worker = None
        self.busy = False           # waiting for the plug-in
        self.results = queue.Queue()
        self.saved, self.next_save = None, 0
        root.report_callback_exception = self.oops
        root.protocol("WM_DELETE_WINDOW", self.quit)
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
            "pix_x", "pix_y", "pix_color", "pix_mode", "pix_timeout", "name", "count",
            "engine", "plugin", "plugin_name", "source", "preset_folder", "sound_name", "channels_mode", "listen_on", "inst_type")}
        self.plugin = None          # the loaded VST3
        self.captured = []          # sounds picked in its window: {"name", "state"}
        self.loop = tk.BooleanVar(value=True)
        self.decent = tk.BooleanVar(value=True)
        self.use_pixel = tk.BooleanVar(value=False)
        self.realtime = tk.BooleanVar(value=True)
        self.fill = tk.BooleanVar(value=True)
        self.mpc = tk.BooleanVar(value=True)
        self.maschine = tk.BooleanVar(value=False)
        self.to_roomtone = tk.BooleanVar(value="--roomtone" in sys.argv)

        top = ttk.Frame(root, padding=(14, 10))
        top.pack(fill="x")
        self.top = top
        ttk.Label(top, text=APP, style="Head.TLabel").pack(side="left")
        ttk.Label(top, text="   samples your VST3s and hardware synths, preset by preset, on its own", style="Dim.TLabel").pack(side="left")

        body = ttk.Frame(root, padding=(14, 0))
        body.pack(fill="both", expand=True)
        # the left column scrolls: on a smaller screen its lower boxes (presets, ready check) were cut off
        lw = ttk.Frame(body)
        lw.pack(side="left", fill="y")
        canvas = tk.Canvas(lw, bg=BG, highlightthickness=0, width=540)
        sb = ttk.Scrollbar(lw, orient="vertical", command=canvas.yview)
        canvas.configure(yscrollcommand=sb.set)
        sb.pack(side="right", fill="y")
        canvas.pack(side="left", fill="y", expand=True)
        left = ttk.Frame(canvas)
        canvas.create_window((0, 0), window=left, anchor="nw")
        left.bind("<Configure>", lambda e: canvas.configure(scrollregion=canvas.bbox("all"), width=left.winfo_reqwidth()))

        def wheel(e):
            canvas.yview_scroll(-1 if (getattr(e, "delta", 0) > 0 or getattr(e, "num", 0) == 4) else 1, "units")
        for w in (canvas, left):
            w.bind("<Enter>", lambda e: (canvas.bind_all("<MouseWheel>", wheel), canvas.bind_all("<Button-4>", wheel),
                                         canvas.bind_all("<Button-5>", wheel)))
            w.bind("<Leave>", lambda e: (canvas.unbind_all("<MouseWheel>"), canvas.unbind_all("<Button-4>"),
                                         canvas.unbind_all("<Button-5>")))
        self.left_canvas = canvas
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

        en = ttk.LabelFrame(left, text="Instrument", padding=8)
        en.pack(fill="x", pady=4)
        row(en, "Sample", lambda f: ttk.Combobox(f, textvariable=self.v["engine"], state="readonly", width=34,
            values=["a VST3 plug-in (loaded here)", "a hardware synth or MIDI instrument (MIDI out + audio in)"]))
        row(en, "VST3 file", lambda f: ttk.Entry(f, textvariable=self.v["plugin"], width=30))
        pb = ttk.Frame(en)
        pb.pack(fill="x", pady=(2, 0))
        ttk.Button(pb, text="Choose .vst3...", command=self.choose_plugin).pack(side="left")
        ttk.Button(pb, text="Load it", command=self.load_plugin).pack(side="left", padx=4)
        ttk.Button(pb, text="Open its window", command=self.open_editor).pack(side="left")
        self.plug_lbl = ttk.Label(en, text="No plug-in loaded", style="Dim.TLabel")
        self.plug_lbl.pack(anchor="w", pady=(4, 0))
        self.listen_box = row(en, "Listen on", lambda f: ttk.Combobox(f, textvariable=self.v["listen_on"], state="readonly", width=34,
            values=["don't listen", "default speakers"]))
        ttk.Checkbutton(en, text="Play in real time (Arturia, Kontakt and other streaming instruments need this)",
                        variable=self.realtime).pack(anchor="w")

        io = ttk.LabelFrame(left, text="MIDI instrument connection (not needed for a VST3)", padding=8)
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
        row(nt, "Channels", lambda f: ttk.Combobox(f, textvariable=self.v["channels_mode"], state="readonly", width=34,
            values=["auto (mono when the sound is mono, e.g. bass)", "mono", "stereo"]))
        ttk.Checkbutton(nt, text="Auto-loop sustained notes", variable=self.loop).pack(anchor="w")
        ttk.Checkbutton(nt, text="Fill in every key (same note length at every pitch)", variable=self.fill).pack(anchor="w")

        ps = ttk.LabelFrame(left, text="Presets", padding=8)
        ps.pack(fill="x", pady=4)
        row(ps, "Sounds to sample", lambda f: ttk.Combobox(f, textvariable=self.v["source"], state="readonly", width=34,
            values=["sounds I added from its window", ".vstpreset files in a folder", "MIDI program changes / screen (below)", "just the current sound"]))
        row(ps, "Preset folder", lambda f: ttk.Entry(f, textvariable=self.v["preset_folder"], width=26))
        ttk.Button(ps, text="Choose preset folder...", command=self.choose_presets).pack(anchor="w")
        self.how_box = row(ps, "Change presets by", lambda f: ttk.Combobox(f, textvariable=self.v["how"], state="readonly", width=28,
            values=["MIDI program change", "a key press", "a mouse click", "don't change (one preset)"]))
        # a key press or mouse click on the screen: only for hardware synths (a VST3's window is closed while it records)
        self.screen_rows = [
            row(ps, "Key", lambda f: ttk.Entry(f, textvariable=self.v["key"], width=14), "e.g. right, pagedown, ctrl+right").master,
            row(ps, "Click at x / y", lambda f: self._pair(f, "click_x", "click_y", pick=True)).master,
            row(ps, "Focus window x / y", lambda f: self._pair(f, "focus_x", "focus_y", pick=True)).master]
        self.first_row = row(ps, "First program / bank", lambda f: self._pair(f, "first_program", "bank_msb")).master
        row(ps, "Wait after change", lambda f: ttk.Entry(f, textvariable=self.v["wait"], width=6), "seconds")

        rd = ttk.LabelFrame(left, text="Ready check (pixel colour)", padding=8)
        rd.pack(fill="x", pady=4)
        self.ready_box, self.presets_box = rd, ps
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
        row(nm, "Type in Roomtone", lambda f: ttk.Combobox(f, textvariable=self.v["inst_type"], state="readonly", width=24,
            values=["auto (from the name)", "Pianos", "Electric Pianos", "Keys", "Organs", "Basses", "Guitars", "Strings", "Brass", "Woodwinds", "Choirs and Vocals", "Bells and Mallets", "Plucked", "Pads", "Leads", "Synths", "Drums and Percussion", "FX", "Other"]))
        row(nm, "How many presets", lambda f: ttk.Entry(f, textvariable=self.v["count"], width=6), "(or list names below)")
        cap = ttk.Frame(nm)
        cap.pack(fill="x", pady=(4, 2))
        ttk.Entry(cap, textvariable=self.v["sound_name"], width=24).pack(side="left")
        ttk.Button(cap, text="Add current sound", command=self.add_sound).pack(side="left", padx=4)
        ttk.Button(cap, text="Remove", command=self.remove_sound).pack(side="left")
        self.cap_list = tk.Listbox(nm, height=6, bg=PANEL, fg=TEXT, relief="flat", selectbackground=ACCENT)
        self.cap_list.pack(fill="x")
        ttk.Label(nm, text="Pick a sound in the plug-in's window, name it, Add; repeat. Or name presets below (MIDI mode):", style="Dim.TLabel").pack(anchor="w")
        ttk.Label(nm, text="Preset names, one per line (optional; else numbered):", style="Dim.TLabel").pack(anchor="w")
        self.names = tk.Text(nm, height=6, bg=PANEL, fg=TEXT, insertbackground=TEXT, relief="flat")
        self.names.pack(fill="x")
        out = row(nm, "Save to", lambda f: ttk.Entry(f, textvariable=self.v["output"], width=36))
        ttk.Button(nm, text="Choose folder...", command=self.choose_out).pack(anchor="w", pady=(4, 0))
        ttk.Checkbutton(nm, text="Also make MPC keygroup programs (.xpm + WAV, in an MPC folder)", variable=self.mpc).pack(anchor="w")
        ttk.Checkbutton(nm, text="Also make Maschine / Maschine+ sounds (.mxsnd, needs free ConvertWithMoss)", variable=self.maschine).pack(anchor="w")
        ttk.Checkbutton(nm, text="Also write Decent Sampler presets (.dspreset)", variable=self.decent).pack(anchor="w")
        ttk.Checkbutton(nm, text="Also add each sound to Roomtone (My Instruments)", variable=self.to_roomtone).pack(anchor="w")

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
        self.say("Ready. VST3: Choose .vst3 > Load it > Open its window, pick a sound, Add current sound (repeat), Start sampling.\n"
                 "Or point it at a folder of .vstpreset files. MIDI instruments: set the connection, how presets change, Start.\n"
                 "'Pick' buttons: point at the spot within 3 seconds.\n")

        self.v["engine"].trace_add("write", self.engine_changed)
        self.load(LAST if os.path.exists(LAST) else None)
        self.engine_changed()
        self.restore_sounds()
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
        try:
            while True:
                then, value, err = self.results.get_nowait()
                self.busy = False
                then(value, err)
        except queue.Empty:
            pass
        except Exception:
            self.oops(*sys.exc_info())
        if self.plugin is not None and not self.busy and not self.plugin.alive():
            self.plugin_gone()
        if time.time() > self.next_save:
            self.next_save = time.time() + 2
            self.autosave()
        self.root.after(150, self.pump)

    def oops(self, kind, value, tb):
        """an error in the app: shown in the log and written to a file, never fatal"""
        import traceback
        self.say(f"!! {kind.__name__}: {value}  (details in {plughost.CRASH_LOG})")
        try:
            with open(plughost.CRASH_LOG, "a") as f:
                f.write(time.strftime("\n%Y-%m-%d %H:%M:%S\n") + "".join(traceback.format_exception(kind, value, tb)))
        except OSError:
            pass

    def autosave(self):
        try:
            now = self.snapshot()
            if now != self.saved:
                write_json(LAST, now)
                self.saved = now
        except OSError:
            pass

    def quit(self):
        self.autosave()
        if self.plugin is not None:
            self.plugin.close()
        self.root.destroy()

    def ask_plugin(self, work, then):
        """does something slow with the plug-in in the background, then calls then(value, error) here"""
        if self.busy or self.worker:
            self.say("One moment: " + ("sampling is running." if self.worker else "the plug-in is still busy."))
            return
        self.busy = True

        def go():
            try:
                self.results.put((then, work(), None))
            except BaseException as e:
                self.results.put((then, None, e))
        threading.Thread(target=go, daemon=True).start()

    def plugin_gone(self):
        self.plugin.close()
        self.plugin = None
        self.plug_lbl.configure(text="The plug-in crashed. Press Load it to start it again")
        self.say("!! The plug-in crashed. Your settings and added sounds are kept. Press Load it to start it again.")

    def save_sounds(self):
        try:
            write_json(SOUNDS, {"plugin": self.v["plugin"].get().strip(), "sounds": self.captured})
        except OSError as e:
            self.say(f"(couldn't save the list of sounds: {e})")

    def restore_sounds(self):
        try:
            with open(SOUNDS) as f:
                d = json.load(f)
            if d["plugin"] and d["plugin"] == self.v["plugin"].get().strip():
                self.captured = [{"name": x["name"], "state": x["state"]} for x in d["sounds"]]
                for x in self.captured:
                    self.cap_list.insert("end", x["name"])
        except (OSError, ValueError, KeyError, TypeError):
            pass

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

    def vst(self):
        return self.v["engine"].get().startswith("a VST3")

    def engine_changed(self, *_):
        """a VST3 changes presets by MIDI or by the sounds you added; the screen options are for hardware synths"""
        if not hasattr(self, "screen_rows"):
            return
        if self.vst():
            self.how_box["values"] = ["MIDI program change", "don't change (one preset)"]
            if self.v["how"].get().startswith(("a key", "a mouse")):
                self.v["how"].set("MIDI program change")
            for r in self.screen_rows:
                r.pack_forget()
            self.ready_box.pack_forget()
        else:
            self.how_box["values"] = ["MIDI program change", "a key press", "a mouse click", "don't change (one preset)"]
            for r in self.screen_rows:
                if not r.winfo_manager():
                    r.pack(fill="x", pady=2, before=self.first_row)
            if not self.ready_box.winfo_manager():
                self.ready_box.pack(fill="x", pady=4, after=self.presets_box)

    def choose_plugin(self):
        p = filedialog.askopenfilename(title="Choose a VST3 instrument", initialdir=r"C:\Program Files\Common Files\VST3" if os.name == "nt" else "~",
                                       filetypes=[("VST3 plug-in", "*.vst3"), ("All files", "*.*")])
        if not p:   # a .vst3 can be a folder (bundle): let them pick that too
            p = filedialog.askdirectory(title="...or choose the .vst3 folder")
        if p:
            self.v["plugin"].set(p)
            self.load_plugin()

    def load_plugin(self, then=None):
        path = self.v["plugin"].get().strip()
        if not path:
            messagebox.showinfo(APP, "Choose a .vst3 file first.")
            return
        want = self.v["plugin_name"].get().strip() or None

        def work():
            if self.plugin is not None:
                self.plugin.close()
            return plughost.PluginProxy(path, want)

        def done(plugin, err):
            self.plugin = plugin
            if err:
                self.plug_lbl.configure(text="No plug-in loaded")
                self.say(f"!! Couldn't load the plug-in: {err}")
                messagebox.showerror(APP, f"Couldn't load the plug-in: {err}")
                return
            if len(plugin.names) > 1 and want not in plugin.names:
                self.say(f"This file has {len(plugin.names)} plug-ins: {', '.join(plugin.names)}. Using {plugin.name}.")
            self.v["plugin_name"].set(plugin.name if len(plugin.names) > 1 else "")
            self.plug_lbl.configure(text=f"Loaded: {plugin.name}  ({plugin.manufacturer_name})")
            if not self.v["name"].get().strip() or self.v["name"].get() == "My Synth":
                self.v["name"].set(plugin.name)
            self.say(f"  ok: {plugin.name}")
            if then:
                then()
        if not (self.busy or self.worker):
            self.say(f"Loading {os.path.basename(path)}... (big instruments can take a minute)")
        self.ask_plugin(work, done)

    def open_editor(self):
        if self.plugin is None:
            self.load_plugin(then=self.open_editor)
            return
        plugin = self.plugin

        def done(_, err):
            if err:
                self.say(f"(couldn't open its window: {err})")
            else:
                self.say("The plug-in's window is open: pick a sound, then Add current sound. You can leave the window open.")
        self.ask_plugin(plugin.show_editor, done)

    def add_sound(self):
        if self.plugin is None:
            messagebox.showinfo(APP, "Load the plug-in first (Choose .vst3...).")
            return
        import base64
        plugin = self.plugin
        name = self.v["sound_name"].get().strip() or f"Sound {len(self.captured) + 1:02d}"

        def done(state, err):
            if err:
                self.say(f"!! Couldn't add '{name}': {err}")
                return
            self.captured.append({"name": name, "state": base64.b64encode(state).decode()})
            self.cap_list.insert("end", name)
            self.v["sound_name"].set("")
            self.v["source"].set("sounds I added from its window")
            self.save_sounds()
            self.say(f"  added '{name}'")
        self.ask_plugin(lambda: plugin.raw_state, done)

    def remove_sound(self):
        for i in reversed(self.cap_list.curselection()):
            self.cap_list.delete(i)
            del self.captured[i]
        self.save_sounds()

    def choose_presets(self):
        d = filedialog.askdirectory(title="Folder with .vstpreset files")
        if d:
            self.v["preset_folder"].set(d)
            self.v["source"].set(".vstpreset files in a folder")
            self.say(f"  {len(core.vstpresets(d))} presets found in {d}")

    def refresh_devices(self):
        try:
            import mido
            self.midi_box["values"] = mido.get_output_names()
        except Exception as e:
            self.say(f"(MIDI not available: {e})")
        try:
            import sounddevice as sd
            self.audio_box["values"] = [f"{i}: {d['name']}" for i, d in enumerate(sd.query_devices()) if d["max_input_channels"] > 0]
            self.listen_box["values"] = ["don't listen", "default speakers"] + [
                f"{i}: {d['name']}" for i, d in enumerate(sd.query_devices()) if d["max_output_channels"] > 0]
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
            "channels_mode": g("channels_mode", "auto").split(" ")[0], "roomtone": self.to_roomtone.get(), "mpc": self.mpc.get(), "maschine": self.maschine.get(),
            "output": g("output", "~/Documents/AutoSampler"), "next_preset": how,
            "realtime": self.realtime.get(), "listen": self.listen_device(), "fill_notes": self.fill.get(),
            "type": "" if g("inst_type", "auto").startswith("auto") else g("inst_type"),
        }
        src = g("source", "")
        if self.vst():
            cfg["plugin"] = g("plugin")
            cfg["plugin_name"] = g("plugin_name") or None
            if src.startswith("sounds I added"):
                if not self.captured:
                    raise ValueError("add some sounds first (pick one in the plug-in's window, then Add current sound)")
                cfg["presets"] = list(self.captured)
                cfg["next_preset"] = {"type": "state", "wait": float(g("wait", "1.0"))}
                return cfg
            if src.startswith(".vstpreset"):
                cfg["preset_folder"] = g("preset_folder")
                cfg["next_preset"] = {"type": "state", "wait": float(g("wait", "1.0"))}
                return cfg
            if src.startswith("just the current"):
                cfg["presets"] = [{"name": g("name", "Sampled")}]
                cfg["next_preset"] = None
                return cfg
        if names:
            cfg["presets"] = [{"name": n} for n in names]
        else:
            cfg["preset_count"] = int(g("count", "1")) if how else 1
        if self.use_pixel.get() and g("pix_x") and not self.vst():
            chk = {"x": int(g("pix_x")), "y": int(g("pix_y", "0")), "tolerance": 30, "timeout": float(g("pix_timeout", "15"))}
            if g("pix_mode", "it changes").startswith("it changes"):
                chk["changes"] = True
            else:
                chk["color"] = [int(c) for c in g("pix_color", "0,0,0").split(",")]
            cfg["ready_pixel"] = chk
        return cfg

    def listen_device(self):
        """None = don't listen, -1 = the default speakers, else the output device's number"""
        v = self.v["listen_on"].get()
        if not v or v.startswith("don't"):
            return None
        head = v.split(":")[0]
        return int(head) if head.isdigit() else -1

    def load(self, path):
        d = {"midi_out": "", "audio_in": "", "channel": "1", "low": "C2", "high": "C7", "step": "3", "vels": "64,120", "hold": "2.0",
             "release": "1.5", "gap": "0.15", "output": "~/Documents/AutoSampler", "how": "MIDI program change", "key": "right",
             "engine": "a VST3 plug-in (loaded here)", "source": "sounds I added from its window",
             "channels_mode": "auto (mono when the sound is mono, e.g. bass)", "listen_on": "default speakers", "inst_type": "auto (from the name)",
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
        self.realtime.set(bool(d.get("realtime", True)))
        self.fill.set(bool(d.get("fill", True)))
        self.mpc.set(bool(d.get("mpc", True)))
        self.maschine.set(bool(d.get("maschine", False)))
        if "--roomtone" not in sys.argv:
            self.to_roomtone.set(bool(d.get("roomtone", False)))

    def snapshot(self):
        d = {k: var.get() for k, var in self.v.items()}
        d.update(names=self.names.get("1.0", "end").strip(), loop=self.loop.get(), decent=self.decent.get(), use_pixel=self.use_pixel.get(), realtime=self.realtime.get(), fill=self.fill.get(),
                 roomtone=self.to_roomtone.get(), mpc=self.mpc.get(), maschine=self.maschine.get())
        return d

    def save_as(self):
        p = filedialog.asksaveasfilename(defaultextension=".json", filetypes=[("AutoSampler settings", "*.json")])
        if p:
            write_json(p, self.snapshot())

    def load_from(self):
        p = filedialog.askopenfilename(filetypes=[("AutoSampler settings", "*.json")])
        if p:
            self.load(p)

    # ---------------------------------------------------------------- run
    def start(self, dry=False):
        if self.worker:
            return
        if self.busy:
            self.say("One moment: the plug-in is still busy.")
            return
        try:
            cfg = self.config()
        except Exception as e:
            messagebox.showerror(APP, f"Check the settings: {e}")
            return
        self.autosave()
        if not dry and self.vst() and self.plugin is None:
            self.load_plugin(then=self.start)
            return
        if dry:
            cfg.pop("plugin", None); cfg.pop("preset_folder", None)
            cfg.update(midi_out="", next_preset=None, ready_pixel=None, hold=0.6, release=0.4,
                       notes={"low": "C3", "high": "C5", "step": 12}, presets=[{"name": cfg["name"] + " (test)"}])
        self.go.state(["disabled"])
        self.say(f"\n=== {'Test' if dry else 'Sampling'} started {time.strftime('%H:%M:%S')} ===")

        plugin = None if dry or not self.vst() else self.plugin   # read here: only this thread may touch the window

        def work():
            try:
                core.run(cfg, dry=dry, log=lambda *a, **k: self.log_q.put(" ".join(str(x) for x in a)),
                         plugin=plugin)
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
    if plughost.FLAG in sys.argv:   # the copy of the app that runs the plug-in
        plughost.serve(int(sys.argv[sys.argv.index(plughost.FLAG) + 1]))
        sys.exit()
    try:
        import faulthandler
        faulthandler.enable(open(plughost.CRASH_LOG, "a"))
    except Exception:
        pass
    root = tk.Tk()
    App(root)
    root.mainloop()
