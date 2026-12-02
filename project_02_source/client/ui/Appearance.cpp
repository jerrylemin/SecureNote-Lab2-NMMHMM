#include "Appearance.hpp"

#include <QApplication>
#include <QColor>
#include <QPalette>

namespace sn {
void applyAppearance(QApplication& application)
{
    application.setStyle(QStringLiteral("Fusion"));
    application.setEffectEnabled(Qt::UI_General, false);
    const QColor canvas("#111821");
    const QColor surface("#192430");
    const QColor text("#eff4fb");
    const QColor accent("#77dfc5");
    QPalette palette;
    palette.setColor(QPalette::Window, canvas);
    palette.setColor(QPalette::WindowText, text);
    palette.setColor(QPalette::Text, text);
    palette.setColor(QPalette::ButtonText, text);
    palette.setColor(QPalette::Base, surface);
    palette.setColor(QPalette::Button, surface);
    palette.setColor(QPalette::Highlight, accent);
    palette.setColor(QPalette::HighlightedText, QColor("#111821"));
    palette.setColor(QPalette::Link, accent);
    palette.setColor(QPalette::Disabled, QPalette::Text, QColor("#8795a5"));
    palette.setColor(QPalette::Disabled, QPalette::ButtonText, QColor("#8795a5"));
    palette.setColor(QPalette::AlternateBase, QColor("#202d3b"));
    palette.setColor(QPalette::PlaceholderText, QColor("#a6b4c3"));
    palette.setColor(QPalette::ToolTipBase, surface);
    palette.setColor(QPalette::ToolTipText, text);
    application.setPalette(palette);
    application.setStyleSheet(QStringLiteral(R"(
        QPushButton, QLineEdit, QComboBox {
            min-height: 22px;
            padding: 5px 10px;
        }
        QPushButton[primary="true"]:enabled {
            background-color: #77dfc5;
            color: #111821;
            border: 1px solid #77dfc5;
            border-radius: 5px;
            font-weight: bold;
        }
        QPushButton[primary="true"]:hover { background-color: #9cedd8; }
        QPushButton[primary="true"]:pressed { background-color: #5abca5; }
        QPushButton[primary="true"]:focus { border-color: #ffffff; }
        QListWidget::item { padding: 5px; }
        QMenu::item { padding: 7px 24px; }
        QMenu::item:checked { font-weight: bold; }
        QFrame#notesNavigation { background-color: #192430; border-radius: 8px; }
    )"));
}
}
