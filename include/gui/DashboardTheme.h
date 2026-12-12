// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#pragma once
#include <QString>

namespace PiDroid {
namespace Theme {

inline QString styleSheet()
{
    return QString::fromUtf8(R"(
QMainWindow, QDialog { background:#0B1A1F; }
QMenu { background:#112A31; border:1px solid #1E4A52; }
QMenu::item:selected { background:#14A89A; color:#06201C; }
QWidget { color:#E6F4F1; font-size:13px; }
QLabel { background:transparent; }
QFrame[panel="true"] { background:#112A31; border:1px solid #1E4A52; border-radius:12px; }
QLabel[role="title"] { color:#7FA3A8; font-size:11px; letter-spacing:1px; }
QLabel[role="big"] { font-size:20px; font-weight:bold; color:#E6F4F1; }
QPushButton { background:#163640; border:1px solid #1E4A52; border-radius:8px; padding:6px 14px; }
QPushButton:hover { border-color:#2DD4BF; }
QPushButton:pressed { background:#1B4651; }
QPushButton:disabled { color:#5C7C81; border-color:#173038; }
QPushButton#btnConnect { background:#14A89A; border-color:#2DD4BF; color:#06201C; font-weight:bold; }
QPushButton#btnConnect:disabled { background:#163640; color:#5C7C81; border-color:#173038; }
QPushButton#btnPtt { background:#4A1F22; border:2px solid #F0524F; border-radius:14px; font-size:22px; font-weight:bold; min-height:64px; }
QPushButton#btnPtt:pressed { background:#F0524F; color:#1A0707; }
QTextEdit, QPlainTextEdit, QLineEdit, QComboBox, QSpinBox, QDateEdit, QTimeEdit, QListWidget, QTableWidget {
    background:#0F2429; border:1px solid #1E4A52; border-radius:8px; padding:4px;
    selection-background-color:#14A89A; }
QTextEdit { font-family:monospace; font-size:12px; }
QComboBox QAbstractItemView { background:#0F2429; selection-background-color:#14A89A; }
QCalendarWidget QWidget#qt_calendar_navigationbar { background:#112A31; }
QCalendarWidget QWidget { alternate-background-color:#112A31; }
QCalendarWidget QToolButton { background:#163640; color:#E6F4F1; border:none; border-radius:6px; padding:4px 8px; }
QCalendarWidget QToolButton:hover { background:#1E4A52; }
QCalendarWidget QMenu { background:#112A31; color:#E6F4F1; }
QCalendarWidget QAbstractItemView:enabled { background:#0F2429; color:#E6F4F1;
    selection-background-color:#14A89A; selection-color:#06201C; }
QCalendarWidget QAbstractItemView:disabled { color:#5C7C81; }
QCheckBox { spacing:8px; background:transparent; }
QCheckBox::indicator { width:18px; height:18px; border:1px solid #2A6A72; border-radius:4px; background:#0F2429; }
QCheckBox::indicator:hover { border-color:#2DD4BF; }
QCheckBox::indicator:checked { background:#14A89A; border-color:#2DD4BF; image:url(:/data/check.png); }
QCheckBox::indicator:disabled { background:#112A31; border-color:#173038; }
QTabWidget::pane { border:1px solid #1E4A52; border-radius:8px; }
QTabBar::tab { background:#112A31; padding:6px 14px; border:1px solid #1E4A52;
    border-top-left-radius:8px; border-top-right-radius:8px; }
QTabBar::tab:selected { background:#163640; color:#2DD4BF; }
QProgressBar { background:#0F2429; border:1px solid #1E4A52; border-radius:6px; }
QProgressBar::chunk { background:#2DD4BF; border-radius:5px; }
QToolTip { background:#112A31; color:#E6F4F1; border:1px solid #2DD4BF; padding:4px; }
QScrollBar:vertical { background:#0B1A1F; width:10px; }
QScrollBar::handle:vertical { background:#1E4A52; border-radius:5px; min-height:24px; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height:0; }
)");
}

} // namespace Theme
} // namespace PiDroid
