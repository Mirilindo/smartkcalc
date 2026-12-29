/*
    SPDX-FileCopyrightText: 2023 Gabriel Barrantes <gabriel.barrantes.dev@outlook.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "kcalc_display_frame.h"

#include <QPainter>

//------------------------------------------------------------------------------
// Name: KCalcDisplayFrame
// Desc: constructor
//------------------------------------------------------------------------------
KCalcDisplayFrame::KCalcDisplayFrame(QWidget *parent)
    : QFrame(parent)
{
    m_fillColor = palette().color(QPalette::Base);
}

//------------------------------------------------------------------------------
// Name: setFillColor
// Desc: the background the display and the input line are drawn with
//------------------------------------------------------------------------------
void KCalcDisplayFrame::setFillColor(const QColor &color)
{
    m_fillColor = color;
    update();
}

//------------------------------------------------------------------------------
// Name: paintEvent
// Desc: one block, rounded like the keys and aligned with the edges of the keypad.
//       The margins of DisplayLayout (kcalc.ui) keep the children inside it.
//------------------------------------------------------------------------------
void KCalcDisplayFrame::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(m_fillColor);
    painter.drawRoundedRect(rect().adjusted(8, 8, -8, 0), 8, 8);
}

#include "moc_kcalc_display_frame.cpp"
