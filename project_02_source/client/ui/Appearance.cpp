#include "Appearance.hpp"

#include <QApplication>
#include <QColor>
#include <QPalette>
#include <QStyleFactory>
#include <QStyleHints>

namespace sn {
void applyAppearance(const QString& setting)
{
    const bool dark = setting == "dark"
        || (setting == "system" && QApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark);
    const QColor canvas(dark ? "#161822" : "#f7f7fb");
    const QColor surface(dark ? "#1e2131" : "#ffffff");
    const QColor text(dark ? "#eef0fb" : "#182039");
    const QColor accent(dark ? "#a69cff" : "#5648d1");
    QPalette palette;
    palette.setColor(QPalette::Window, canvas);
    palette.setColor(QPalette::WindowText, text);
    palette.setColor(QPalette::Text, text);
    palette.setColor(QPalette::ButtonText, text);
    palette.setColor(QPalette::Base, surface);
    palette.setColor(QPalette::Button, surface);
    palette.setColor(QPalette::Highlight, accent);
    palette.setColor(QPalette::HighlightedText, QColor(dark ? "#161822" : "#ffffff"));
    palette.setColor(QPalette::Link, accent);
    palette.setColor(QPalette::Disabled, QPalette::Text, QColor(dark ? "#8a8da3" : "#666c80"));
    palette.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(dark ? "#8a8da3" : "#666c80"));
    QApplication::setPalette(palette);
}
}
