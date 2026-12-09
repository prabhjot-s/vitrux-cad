#pragma once

#include <QColor>
#include <QPalette>
#include <QString>

namespace vtx {

struct ThemeColors {
    QColor windowBg = QColor(240, 240, 240);
    QColor panelBg = QColor(245, 245, 245);
    QColor chartBg = Qt::white;
    QColor schematicBg = Qt::white;
    QColor text = Qt::black;
    QColor subText = QColor(80, 80, 80);
    QColor gridMajor = QColor(180, 180, 180);
    QColor gridMinor = QColor(228, 228, 228);
    QColor border = QColor(185, 185, 185);
    QColor selection = QColor(0, 120, 215);
    QColor tableFooter = QColor(160, 160, 160);
    QColor optimizeFill = QColor(144, 238, 144, 110);
    QColor onAxisLine = QColor(45, 45, 48); // WindowFrame equivalent
};

class Theme {
public:
    static const ThemeColors& colors();
    static void setDarkMode(bool dark);
    static bool isDarkMode();
    static QString styleSheet();
};

} // namespace vtx
