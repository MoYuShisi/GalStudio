#include "Theme.h"

#include <QApplication>
#include <QFont>
#include <QPalette>
#include <QStyleFactory>

namespace Theme {

QString styleSheet()
{
    return QStringLiteral(R"(
* {
    outline: none;
}
QWidget {
    background-color: #323232;
    color: #d7d7d7;
    font-size: 12px;
}
QMainWindow, QDialog {
    background-color: #323232;
}
QMenuBar {
    background-color: #3a3a3a;
    border-bottom: 1px solid #1a1a1a;
    padding: 1px 4px;
}
QMenuBar::item {
    background: transparent;
    padding: 4px 10px;
    border: none;
}
QMenuBar::item:selected {
    background-color: #2d8ceb;
    color: #ffffff;
}
QMenuBar::item:pressed {
    background-color: #1f66ad;
}
QMenu {
    background-color: #2f2f2f;
    border: 1px solid #1a1a1a;
    padding: 3px;
}
QMenu::item {
    padding: 5px 28px 5px 24px;
    border: none;
    background: transparent;
}
QMenu::item:selected {
    background-color: #2d8ceb;
    color: #ffffff;
}
QMenu::item:disabled {
    color: #6c6c6c;
}
QMenu::separator {
    height: 1px;
    background-color: #454545;
    margin: 4px 8px;
}
QMenu::indicator {
    width: 14px;
    height: 14px;
    left: 5px;
}

QToolBar {
    background-color: #3a3a3a;
    border: none;
    border-bottom: 1px solid #1a1a1a;
    spacing: 2px;
    padding: 2px;
}
QToolBar::separator {
    width: 1px;
    background-color: #4a4a4a;
    margin: 4px 4px;
}
QToolButton {
    background: transparent;
    border: 1px solid transparent;
    padding: 3px 5px;
    color: #d7d7d7;
}
QToolButton:hover {
    background-color: #454545;
    border: 1px solid #555555;
}
QToolButton:pressed, QToolButton:checked {
    background-color: #1f66ad;
    border: 1px solid #2d8ceb;
    color: #ffffff;
}

QDockWidget {
    color: #c8c8c8;
    titlebar-close-icon: none;
    titlebar-normal-icon: none;
}
QDockWidget::title {
    background-color: #3a3a3a;
    padding: 3px 8px;
    border-bottom: 1px solid #1a1a1a;
    text-align: left;
}
QDockWidget::close-button, QDockWidget::float-button {
    background: transparent;
    border: none;
    icon-size: 10px;
}
QDockWidget::close-button:hover, QDockWidget::float-button:hover {
    background-color: #4a4a4a;
}

QTabWidget::pane {
    border: none;
    border-top: 1px solid #1a1a1a;
    background-color: #2b2b2b;
    top: -1px;
}
QTabBar {
    background-color: #323232;
}
QTabBar::tab {
    background-color: #2b2b2b;
    color: #a8a8a8;
    padding: 5px 14px;
    border: none;
    border-right: 1px solid #1f1f1f;
    min-width: 40px;
}
QTabBar::tab:selected {
    background-color: #3c3c3c;
    color: #ffffff;
    border-bottom: 2px solid #2d8ceb;
}
QTabBar::tab:hover:!selected {
    background-color: #383838;
    color: #d0d0d0;
}

QPushButton {
    background-color: #3f3f3f;
    border: 1px solid #1e1e1e;
    padding: 4px 12px;
    min-height: 18px;
    color: #e0e0e0;
}
QPushButton:hover {
    background-color: #4a4a4a;
    border: 1px solid #555555;
}
QPushButton:pressed {
    background-color: #1f66ad;
    border: 1px solid #2d8ceb;
}
QPushButton:checked {
    background-color: #1f66ad;
    border: 1px solid #2d8ceb;
}
QPushButton:disabled {
    background-color: #343434;
    color: #767676;
    border: 1px solid #2a2a2a;
}
QPushButton:default {
    border: 1px solid #2d8ceb;
}

QLineEdit, QTextEdit, QPlainTextEdit, QSpinBox, QDoubleSpinBox, QComboBox {
    background-color: #262626;
    border: 1px solid #1a1a1a;
    color: #e2e2e2;
    padding: 3px 5px;
    selection-background-color: #2d8ceb;
    selection-color: #ffffff;
}
QLineEdit:focus, QTextEdit:focus, QPlainTextEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus {
    border: 1px solid #2d8ceb;
}
QLineEdit:disabled, QTextEdit:disabled, QSpinBox:disabled, QDoubleSpinBox:disabled, QComboBox:disabled {
    color: #6f6f6f;
    background-color: #2c2c2c;
}
QComboBox::drop-down {
    border: none;
    width: 18px;
}
QComboBox::down-arrow {
    width: 0;
    height: 0;
    border-left: 4px solid transparent;
    border-right: 4px solid transparent;
    border-top: 5px solid #b0b0b0;
    margin-right: 6px;
}
QComboBox QAbstractItemView {
    background-color: #2f2f2f;
    border: 1px solid #1a1a1a;
    selection-background-color: #2d8ceb;
    selection-color: #ffffff;
    outline: none;
}
QSpinBox::up-button, QDoubleSpinBox::up-button {
    background-color: #3a3a3a;
    border: 1px solid #1a1a1a;
    width: 14px;
}
QSpinBox::down-button, QDoubleSpinBox::down-button {
    background-color: #3a3a3a;
    border: 1px solid #1a1a1a;
    width: 14px;
}
QSpinBox::up-arrow, QDoubleSpinBox::up-arrow {
    width: 0; height: 0;
    border-left: 3px solid transparent;
    border-right: 3px solid transparent;
    border-bottom: 4px solid #b0b0b0;
}
QSpinBox::down-arrow, QDoubleSpinBox::down-arrow {
    width: 0; height: 0;
    border-left: 3px solid transparent;
    border-right: 3px solid transparent;
    border-top: 4px solid #b0b0b0;
}

QCheckBox {
    spacing: 6px;
    color: #d7d7d7;
}
QCheckBox::indicator {
    width: 13px;
    height: 13px;
    background-color: #262626;
    border: 1px solid #1a1a1a;
}
QCheckBox::indicator:checked {
    background-color: #2d8ceb;
    border: 1px solid #2d8ceb;
}
QRadioButton::indicator {
    width: 12px;
    height: 12px;
    background-color: #262626;
    border: 1px solid #1a1a1a;
    border-radius: 6px;
}
QRadioButton::indicator:checked {
    background-color: #2d8ceb;
    border: 1px solid #2d8ceb;
}

QListWidget, QTreeWidget, QTreeView, QTableWidget, QTableView {
    background-color: #262626;
    border: 1px solid #1a1a1a;
    alternate-background-color: #2a2a2a;
    selection-background-color: #2d5f8f;
    selection-color: #ffffff;
    gridline-color: #333333;
}
QListWidget::item, QTreeWidget::item, QTableWidget::item {
    padding: 3px;
}
QListWidget::item:selected, QTreeWidget::item:selected, QTableWidget::item:selected {
    background-color: #2d5f8f;
    color: #ffffff;
}
QListWidget::item:hover, QTreeWidget::item:hover {
    background-color: #383838;
}
QHeaderView::section {
    background-color: #3a3a3a;
    color: #c9c9c9;
    border: none;
    border-right: 1px solid #1a1a1a;
    border-bottom: 1px solid #1a1a1a;
    padding: 4px 6px;
}
QTableCornerButton::section {
    background-color: #3a3a3a;
    border: 1px solid #1a1a1a;
}

QScrollBar:vertical {
    background-color: #2b2b2b;
    width: 11px;
    margin: 0;
    border: none;
}
QScrollBar::handle:vertical {
    background-color: #4d4d4d;
    min-height: 24px;
    border: none;
}
QScrollBar::handle:vertical:hover {
    background-color: #5f5f5f;
}
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
    height: 0;
}
QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical {
    background: #2b2b2b;
}
QScrollBar:horizontal {
    background-color: #2b2b2b;
    height: 11px;
    margin: 0;
    border: none;
}
QScrollBar::handle:horizontal {
    background-color: #4d4d4d;
    min-width: 24px;
    border: none;
}
QScrollBar::handle:horizontal:hover {
    background-color: #5f5f5f;
}
QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal {
    width: 0;
}
QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal {
    background: #2b2b2b;
}

QSlider::groove:horizontal {
    height: 3px;
    background-color: #1e1e1e;
    border: none;
}
QSlider::sub-page:horizontal {
    background-color: #2d8ceb;
}
QSlider::handle:horizontal {
    background-color: #c8c8c8;
    width: 10px;
    margin: -5px 0;
    border: 1px solid #1a1a1a;
}
QSlider::handle:horizontal:hover {
    background-color: #ffffff;
}

QStatusBar {
    background-color: #3a3a3a;
    border-top: 1px solid #1a1a1a;
    color: #a8a8a8;
}
QStatusBar::item {
    border: none;
}
QStatusBar QLabel {
    color: #a8a8a8;
    padding: 0 6px;
}

QSplitter::handle {
    background-color: #1e1e1e;
}
QSplitter::handle:horizontal {
    width: 3px;
}
QSplitter::handle:vertical {
    height: 3px;
}

QGroupBox {
    border: 1px solid #1e1e1e;
    margin-top: 14px;
    padding-top: 6px;
    color: #b8b8b8;
}
QGroupBox::title {
    subcontrol-origin: margin;
    left: 8px;
    padding: 0 4px;
    color: #b8b8b8;
}

QToolTip {
    background-color: #1f1f1f;
    color: #dcdcdc;
    border: 1px solid #555555;
    padding: 3px 6px;
}

QProgressBar {
    background-color: #262626;
    border: 1px solid #1a1a1a;
    text-align: center;
    color: #d7d7d7;
}
QProgressBar::chunk {
    background-color: #2d8ceb;
}

QScrollArea {
    border: none;
    background-color: #2b2b2b;
}

QFrame[frameShape="4"], QFrame[frameShape="5"] {
    background-color: #1e1e1e;
    border: none;
}

QMessageBox {
    background-color: #323232;
}

QDockWidget > QWidget {
    background-color: #2b2b2b;
}

QInputDialog, QFileDialog {
    background-color: #323232;
}

QCalendarWidget QWidget {
    background-color: #2b2b2b;
}
)");
}

void apply(QApplication &app)
{
    app.setStyle(QStyleFactory::create("Fusion"));

    QPalette p;
    p.setColor(QPalette::Window, WindowBg);
    p.setColor(QPalette::WindowText, Text);
    p.setColor(QPalette::Base, PanelDeep);
    p.setColor(QPalette::AlternateBase, PanelBg);
    p.setColor(QPalette::ToolTipBase, QColor(0x1f, 0x1f, 0x1f));
    p.setColor(QPalette::ToolTipText, Text);
    p.setColor(QPalette::Text, Text);
    p.setColor(QPalette::Button, QColor(0x3f, 0x3f, 0x3f));
    p.setColor(QPalette::ButtonText, Text);
    p.setColor(QPalette::BrightText, Qt::white);
    p.setColor(QPalette::Highlight, Accent);
    p.setColor(QPalette::HighlightedText, Qt::white);
    p.setColor(QPalette::Link, Accent);
    p.setColor(QPalette::Disabled, QPalette::Text, QColor(0x76, 0x76, 0x76));
    p.setColor(QPalette::Disabled, QPalette::WindowText, QColor(0x76, 0x76, 0x76));
    p.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(0x76, 0x76, 0x76));
    app.setPalette(p);

    QFont f(QStringLiteral("Microsoft YaHei UI"));
    f.setPointSizeF(9.0);
    app.setFont(f);

    app.setStyleSheet(styleSheet());
}

} // namespace Theme
