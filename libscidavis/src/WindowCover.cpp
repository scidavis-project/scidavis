#include "WindowCover.h"

#include <QtGlobal>

#ifdef Q_OS_WIN
#include <QGuiApplication>
#include <QTimer>
#include <QWidget>
#include <QWindow>
#include <qt_windows.h>

static HWND s_cover = nullptr;
static HBITMAP s_picture = nullptr;

static void removeCover()
{
    if (s_cover)
        DestroyWindow(s_cover);
    if (s_picture)
        DeleteObject(s_picture);
    s_cover = nullptr;
    s_picture = nullptr;
}

void coverWindowForOpenGL(QWidget *w)
{
    w = w ? w->window() : nullptr;
    const QWindow *window = w ? w->windowHandle() : nullptr;
    if (s_cover || !window || !w->isVisible() || w->isMinimized()
        || window->surfaceType() == QSurface::OpenGLSurface || QGuiApplication::platformName() != "windows")
        return;
    RECT r;
    const HWND handle = reinterpret_cast<HWND>(w->winId());
    if (!GetWindowRect(handle, &r))
        return;
    const int width = r.right - r.left, height = r.bottom - r.top;

    HDC screen = GetDC(nullptr);
    HDC memory = CreateCompatibleDC(screen);
    s_picture = CreateCompatibleBitmap(screen, width, height);
    HGDIOBJ old = SelectObject(memory, s_picture);
    bool ok = BitBlt(memory, 0, 0, width, height, screen, r.left, r.top, SRCCOPY);
    if (!ok) { // the screen cannot be read on a desktop that is not shown: the window without its frame
        HDC own = GetWindowDC(handle);
        ok = BitBlt(memory, 0, 0, width, height, own, 0, 0, SRCCOPY);
        ReleaseDC(handle, own);
    }
    SelectObject(memory, old);
    DeleteDC(memory);
    ReleaseDC(nullptr, screen);

    // a window of Windows, not of Qt: it must be painted at once, before the events are handled again
    if (ok)
        s_cover = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"STATIC", L"",
                                  WS_POPUP | SS_BITMAP, r.left, r.top, width, height, nullptr, nullptr,
                                  GetModuleHandleW(nullptr), nullptr);
    if (!s_cover) {
        removeCover();
        return;
    }
    SendMessageW(s_cover, STM_SETIMAGE, IMAGE_BITMAP, reinterpret_cast<LPARAM>(s_picture));
    ShowWindow(s_cover, SW_SHOWNOACTIVATE);
    UpdateWindow(s_cover);

    // the first timer waits for the work that goes on now (a project or a folder is opened), the
    // second one for the first picture of the new window
    QTimer::singleShot(0, qApp, [] { QTimer::singleShot(250, qApp, removeCover); });
}
#else
void coverWindowForOpenGL(QWidget *) { }
#endif
