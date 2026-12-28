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


def make_movable(seconds=8.0):
    """Windows: the plug-in's window gets a normal frame, opens beside AutoSampler (not on top of it), and follows the
    mouse when you drag its title bar. Some plug-in windows can't be moved the usual way, so the drag is done here."""
    if sys.platform != "win32":
        return
    import ctypes
    import time
    from ctypes import wintypes
    u = ctypes.windll.user32
    pid = os.getpid()
    GWL_STYLE, GWL_EXSTYLE = -16, -20
    WS_CAPTION, WS_SYSMENU, WS_MINIMIZEBOX, WS_POPUP, WS_EX_TOPMOST = 0x00C00000, 0x00080000, 0x00020000, 0x80000000, 0x8
    NOSIZE, NOMOVE, NOZORDER, NOACTIVATE, FRAMECHANGED = 0x1, 0x2, 0x4, 0x10, 0x20
    get = getattr(u, "GetWindowLongPtrW", u.GetWindowLongW)
    put = getattr(u, "SetWindowLongPtrW", u.SetWindowLongW)
    get.restype = ctypes.c_ssize_t
    put.argtypes = [wintypes.HWND, ctypes.c_int, ctypes.c_ssize_t]
    put.restype = ctypes.c_ssize_t
    u.SetWindowPos.argtypes = [wintypes.HWND, wintypes.HWND, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_uint]
    found = []
    proto = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)

    def rect(h):
        r = wintypes.RECT()
        u.GetWindowRect(h, ctypes.byref(r))
        return r

    def each(hwnd, _):
        owner = wintypes.DWORD()
        u.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        r = rect(hwnd)
        if owner.value == pid and u.IsWindowVisible(hwnd) and (r.right - r.left) >= 300 and (r.bottom - r.top) >= 200:
            found.append(hwnd)
            return False
        return True

    cb = proto(each)
    end = time.time() + seconds
    while time.time() < end and not found:
        u.EnumWindows(cb, 0)
        time.sleep(0.2)
    if not found:
        return
    hwnd = found[0]
    st = get(hwnd, GWL_STYLE)
    want = (st & ~WS_POPUP) | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX
    if want != st:
        put(hwnd, GWL_STYLE, want)
    if get(hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST:
        u.SetWindowPos(hwnd, wintypes.HWND(-2), 0, 0, 0, 0, NOSIZE | NOMOVE | NOACTIVATE)   # not always-on-top
    # open it beside AutoSampler's window, so neither covers the other (as far as the screen allows)
    try:
        r = rect(hwnd)
        w, h = r.right - r.left, r.bottom - r.top
        sw, sh = u.GetSystemMetrics(0), u.GetSystemMetrics(1)
        app = u.FindWindowW(None, "AutoSampler")
        x, y = max(0, sw - w), 0
        if app:
            a = rect(app)
            if a.right + w <= sw:
                x, y = a.right, max(0, a.top)
            elif a.left - w >= 0:
                x, y = a.left - w, max(0, a.top)
        u.SetWindowPos(hwnd, None, x, min(y, max(0, sh - h)), 0, 0, NOSIZE | NOZORDER | FRAMECHANGED)
    except Exception:
        pass
    # drag by the title bar, done here: while the left button is held on it, the window follows the mouse
    pt = wintypes.POINT()
    VK_LBUTTON = 0x01
    was_down, grab = False, None
    while u.IsWindow(hwnd) and u.IsWindowVisible(hwnd):
        down = bool(u.GetAsyncKeyState(VK_LBUTTON) & 0x8000)
        u.GetCursorPos(ctypes.byref(pt))
        r = rect(hwnd)
        if down and not was_down:
            top = wintypes.POINT(0, 0)
            u.ClientToScreen(hwnd, ctypes.byref(top))     # where the plug-in's own picture starts: above it is the title bar
            on_bar = r.left <= pt.x < r.right - 140 and r.top <= pt.y < max(top.y, r.top + 8)
            grab = (pt.x - r.left, pt.y - r.top) if on_bar and u.WindowFromPoint(pt) == hwnd else None
        if down and grab:
            nx, ny = pt.x - grab[0], pt.y - grab[1]
            if (nx, ny) != (r.left, r.top):
                u.SetWindowPos(hwnd, None, nx, ny, 0, 0, NOSIZE | NOZORDER | NOACTIVATE)
        if not down:
            grab = None
        was_down = down
        time.sleep(0.012)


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
                threading.Thread(target=make_movable, daemon=True).start()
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
