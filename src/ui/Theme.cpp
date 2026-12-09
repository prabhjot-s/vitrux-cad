#include "Theme.h"

namespace vtx {

namespace {
bool g_dark = false;
ThemeColors g_light;
ThemeColors g_darkColors{
    QColor(38, 38, 42),
    QColor(46, 46, 52),
    QColor(18, 18, 20),
    QColor(18, 18, 20),
    QColor(235, 235, 235),
    QColor(175, 175, 185),
    QColor(72, 72, 80),
    QColor(42, 42, 48),
    QColor(80, 80, 88),
    QColor(0, 120, 215),
    QColor(52, 52, 58),
    QColor(60, 160, 60, 90),
    QColor(235, 235, 240)
};
}

const ThemeColors& Theme::colors() {
    return g_dark ? g_darkColors : g_light;
}

void Theme::setDarkMode(bool dark) {
    g_dark = dark;
}

bool Theme::isDarkMode() {
    return g_dark;
}

QString Theme::styleSheet() {
    if (g_dark) {
        return R"(
            QMainWindow, QDialog, QWidget { background-color: #26262A; color: #EBEBEB; font-size: 11px; }
            QLineEdit, QComboBox, QSpinBox, QDoubleSpinBox {
                background-color: #1E1E22; color: #EBEBEB; border: 1px solid #505058; padding: 2px 4px; border-radius: 2px;
            }
            QPushButton { background-color: #36363C; border: 1px solid #55555E; padding: 3px 7px; border-radius: 2px; }
            QPushButton:hover { background-color: #44444C; }
            QPushButton:checked { background-color: #2A5B84; border-color: #0078D7; }
            QTableWidget, QListWidget { background-color: #1E1E22; alternate-background-color: #26262A; gridline-color: #44444C; border: 1px solid #505058; }
            QHeaderView::section { background-color: #303036; color: #EBEBEB; border: 1px solid #44444C; padding: 2px 4px; }
            QGroupBox { border: 1px solid #505058; margin-top: 8px; padding-top: 6px; }
            QGroupBox::title { subcontrol-origin: margin; left: 8px; padding: 0 3px; }
            QTabWidget::pane { border: 1px solid #505058; top: -1px; }
            QTabBar::tab { background: #303036; border: 1px solid #505058; padding: 4px 10px; }
            QTabBar::tab:selected { background: #26262A; border-bottom-color: #26262A; }
        )";
    }
    return R"(
        QMainWindow, QDialog, QWidget { background-color: #F0F0F0; color: #111111; font-size: 11px; }
        QMenuBar { background-color: #F0F0F0; border-bottom: 1px solid #D4D4D4; }
        QMenuBar::item { padding: 3px 8px; }
        QMenuBar::item:selected { background-color: #CCE4F7; }
        QMenu { background-color: #FFFFFF; border: 1px solid #B0B0B0; }
        QMenu::item { padding: 4px 20px 4px 24px; }
        QMenu::item:selected { background-color: #0078D7; color: #FFFFFF; }
        QLineEdit, QComboBox, QSpinBox, QDoubleSpinBox {
            background-color: #FFFFFF; color: #111111; border: 1px solid #B8B8B8; padding: 2px 4px; min-height: 18px;
        }
        QLineEdit:read-only { background-color: #F4F4F4; color: #333333; }
        QPushButton {
            background-color: #F6F6F6; color: #111111; border: 1px solid #B8B8B8; padding: 2px 6px; min-height: 18px;
        }
        QPushButton:hover { background-color: #E5F1FB; border-color: #0078D7; }
        QPushButton:pressed { background-color: #CCE4F7; }
        QPushButton:checked { background-color: #CCE4F7; border-color: #0078D7; }
        QPushButton:disabled { color: #9A9A9A; background-color: #EAEAEA; border-color: #D0D0D0; }
        QTableWidget, QListWidget {
            background-color: #FFFFFF; gridline-color: #DCDCDC; border: 1px solid #A0A0A0;
            selection-background-color: #0078D7; selection-color: #FFFFFF;
        }
        QHeaderView::section {
            background-color: #F2F2F2; color: #111111; border: none; border-right: 1px solid #D0D0D0;
            border-bottom: 1px solid #B8B8B8; padding: 2px 5px; font-weight: normal;
        }
        QGroupBox { border: 1px solid #CCCCCC; margin-top: 7px; padding-top: 6px; }
        QGroupBox::title { subcontrol-origin: margin; left: 7px; padding: 0 3px; color: #222222; }
        QTabWidget::pane { border: 1px solid #C8C8C8; top: -1px; background: #F0F0F0; }
        QTabBar::tab {
            background: #E6E6E6; border: 1px solid #C8C8C8; padding: 3px 10px; margin-right: 1px;
        }
        QTabBar::tab:selected { background: #F0F0F0; border-bottom-color: #F0F0F0; }
        QSplitter::handle { background: #DCDCDC; width: 3px; height: 3px; }
        QCheckBox, QRadioButton { spacing: 5px; padding-right: 4px; }
        QCheckBox::indicator {
            width: 13px; height: 13px; border: 1px solid #767676; background: #FFFFFF; border-radius: 2px;
        }
        QCheckBox::indicator:hover { border-color: #0078D7; }
        QCheckBox::indicator:checked {
            background: #0078D7; border-color: #005A9E;
        }
        QRadioButton::indicator {
            width: 12px; height: 12px; border: 1px solid #767676; background: #FFFFFF; border-radius: 6px;
        }
        QRadioButton::indicator:checked {
            width: 6px; height: 6px; border: 4px solid #0078D7; background: #FFFFFF; border-radius: 7px;
        }
    )";
}

} // namespace vtx
