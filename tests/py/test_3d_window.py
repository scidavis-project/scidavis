"""The first 3D plot: Qt makes the window of the program anew for OpenGL. Its picture stays on the screen meanwhile."""
import ctypes, os, sys
from ctypes import wintypes
sys.path.insert(0, os.environ["SCIDAVIS_TESTS_DIR"])
from plot3d_case import *

Q = QtTest.QTest


def tests():
    if not opengl():                                            # GitHub, or without a screen
        check("no OpenGL here: nothing to test", True)
        return
    u = ctypes.windll.user32

    def rect(h):
        r = wintypes.RECT()
        u.GetWindowRect(wintypes.HWND(h), ctypes.byref(r))
        return r.left, r.top, r.right, r.bottom

    def covers():
        """The windows of this program that are a picture and nothing else."""
        out = []

        def look(h, _):
            pid, name = wintypes.DWORD(), ctypes.create_unicode_buffer(40)
            u.GetWindowThreadProcessId(wintypes.HWND(h), ctypes.byref(pid))
            u.GetClassNameW(wintypes.HWND(h), name, 40)
            if pid.value == os.getpid() and name.value == "Static" and u.IsWindowVisible(wintypes.HWND(h)):
                out.append(h)
            return True
        proto = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
        u.EnumThreadWindows(ctypes.windll.kernel32.GetCurrentThreadId(), proto(look), 0)
        return out

    seen = []

    class Watch(QtCore.QObject):
        def eventFilter(self, o, e):
            if e.type() == QtCore.QEvent.Type.Hide and o is M.app:
                seen.append([rect(h) for h in covers()])
            return False
    watch = Watch()
    M.app.installEventFilter(watch)
    old, place = int(M.app.winId()), rect(int(M.app.winId()))
    check("no picture before", covers() == [])
    surface("x*y", -1, 1, -2, 2, -3, 3)
    new = int(M.app.winId())
    check("the window was made anew", old != new)
    check("its picture was in its place", seen == [[place]], (seen, place))
    Q.qWait(700)
    check("the picture is gone", covers() == [])
    check("the window is where it was", M.app.isVisible() and rect(new) == place, (rect(new), place))
    surface("x+y", -1, 1, -2, 2, -3, 3)
    check("the second plot: the same window, no picture", int(M.app.winId()) == new and covers() == [] and len(seen) == 1, seen)
    M.app.removeEventFilter(watch)


start(tests, lang="muParser")
