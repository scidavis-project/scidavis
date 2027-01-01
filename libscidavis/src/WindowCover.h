// The picture of a window in its place while Qt makes the window anew.
#ifndef WINDOWCOVER_H
#define WINDOWCOVER_H

class QWidget;

//! Call it before a 3D plot (QOpenGLWidget) gets into the window \a w that is on the screen. A window can
//! show OpenGL only if it was made for it, so Qt destroys it at the first 3D plot and makes another one:
//! the program would vanish for a moment and come back white. Until the new window is painted its picture
//! stays on the screen. Does nothing when the window is ready for OpenGL already, and outside of Windows.
//!
//! A window that is ready from the start is no way out: each repaint of it waits for the screen.
void coverWindowForOpenGL(QWidget *w);

#endif // WINDOWCOVER_H
