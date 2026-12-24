#pragma once

#include <QString>

class QWindow;

// Okno innego programu jako rodzic naszego (xdg_foreign v2): okno wyboru stoi nad programem, który o nie prosił.
// handle: „wayland:…” z portalu; inny (X11, pusty) albo pulpit bez xdg_foreign – okno zostaje samodzielne.
namespace Foreign { void setParent(QWindow *window, const QString &handle); }
