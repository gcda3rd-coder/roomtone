"""Runs a VST3 in a process of its own, so a plug-in that crashes or hangs can't take AutoSampler down with it.

The app starts a second copy of itself (--plugin-host) and talks to it over a private local connection. In that
process the plug-in lives on the main thread (its window needs that); a small thread reads the app's requests.
PluginProxy looks like the plug-in to autosampler.py: call it to render, load_preset(), raw_state."""
import faulthandler
import os
import queue
import subprocess
import sys
import threading
from multiprocessing.connection import Client, Listener

CRASH_LOG = os.path.join(os.path.expanduser("~"), ".autosampler-crash.log")
KEY_ENV, FLAG = "AUTOSAMPLER_HOST_KEY", "--plugin-host"


class PluginCrashed(RuntimeError):
    pass


class PluginProxy:
    def __init__(self, path, name=None, start_timeout=60):
        self.path, self.lock, self.dead = path, threading.Lock(), False
        key = os.urandom(24)
        listener = Listener(("127.0.0.1", 0), authkey=key)
        try:
            cmd = [sys.executable] + ([] if getattr(sys, "frozen", False) else [os.path.abspath(__file__)])
            self.proc = subprocess.Popen(cmd + [FLAG, str(listener.address[1])], env=dict(os.environ, **{KEY_ENV: key.hex()}),
                                         stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            listener._listener._socket.settimeout(start_timeout)
            try:
                self.conn = listener.accept()
            except Exception as e:
                self.close()
                raise PluginCrashed(f"the plug-in's helper didn't start ({type(e).__name__}); antivirus may be blocking it")
        finally:
            listener.close()
        try:
            self.names, self.name, self.manufacturer_name = self.ask("load", path, name)
        except BaseException:
            self.close()
            raise

    def ask(self, what, *args):
        with self.lock:
            if self.dead:
                raise PluginCrashed("the plug-in stopped working; load it again")
            try:
                self.conn.send((what, args))
                ok, value = self.conn.recv()
            except (EOFError, OSError):
                self.dead = True
                raise PluginCrashed("the plug-in crashed. AutoSampler and your settings are fine: press Load it to start it again") from None
        if not ok:
            raise RuntimeError(value)
        return value

    def alive(self):
        return not self.dead and self.proc.poll() is None

    def show_editor(self):
        self.ask("open")

    def __call__(self, msgs, duration, sample_rate, num_channels, reset=True):
        msgs = [(bytes(m), t) for m, t in msgs]
        return self.ask("render", msgs, dict(duration=duration, sample_rate=sample_rate, num_channels=num_channels, reset=reset))

    def render_live(self, msgs, duration, sample_rate, num_channels, reset=False, out_device=None):
        msgs = [(bytes(m), t) for m, t in msgs]
        return self.ask("render_live", msgs, dict(duration=duration, sample_rate=sample_rate, num_channels=num_channels,
                                                  reset=reset, out_device=out_device))

    def load_preset(self, path):
        self.ask("preset", path)

    @property
    def raw_state(self):
        return self.ask("get_state")

    @raw_state.setter
    def raw_state(self, data):
        self.ask("set_state", data)

    def close(self):
        self.dead = True
        if getattr(self, "conn", None):
            self.conn.close()
        try:
            self.proc.kill()
            self.proc.wait(5)
        except Exception:
            pass


def serve(port):
    """the helper process"""
    try:
        faulthandler.enable(open(CRASH_LOG, "a"))
    except Exception:
        pass
    conn = Client(("127.0.0.1", port), authkey=bytes.fromhex(os.environ.pop(KEY_ENV)))
    import autosampler as core

    asked, wake = queue.Queue(), threading.Event()

    def reader():
        while True:
            try:
                asked.put(conn.recv())
            except (EOFError, OSError):
                os._exit(0)     # AutoSampler has closed
            wake.set()          # if the plug-in's window is open, step out of it to answer

    threading.Thread(target=reader, daemon=True).start()
    plugin, window = None, False
    while True:
        if window and asked.empty():
            wake.clear()
            if asked.empty():
                try:
                    plugin.show_editor(wake)
                except Exception:
                    window = False
                if not wake.is_set():   # the user closed it
                    window = False
                continue
        what, args = asked.get()
        value = None
        try:
            if what == "load":
                names = core.plugin_names(args[0])
                name = args[1] if args[1] in names else (names[0] if len(names) > 1 else None)
                plugin = core.load_plugin(args[0], name)
                value = (names, plugin.name, getattr(plugin, "manufacturer_name", ""))
            elif what == "open":
                window = True
            elif what == "render":
                window = False          # no window while sampling
                value = plugin([(list(m), t) for m, t in args[0]], **args[1])
            elif what == "render_live":
                window = False
                a = args[1]
                value = core.render_live(plugin, [(list(m), t) for m, t in args[0]], a["duration"], a["sample_rate"],
                                         a["num_channels"], a["reset"], a["out_device"])
            elif what == "preset":
                plugin.load_preset(args[0])
            elif what == "get_state":
                value = bytes(plugin.raw_state)
            elif what == "set_state":
                plugin.raw_state = args[0]
            else:
                raise ValueError(what)
            reply = (True, value)
        except BaseException as e:
            reply = (False, str(e) or type(e).__name__)
        conn.send(reply)


if __name__ == "__main__" and FLAG in sys.argv:
    serve(int(sys.argv[sys.argv.index(FLAG) + 1]))
