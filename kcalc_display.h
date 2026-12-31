/*
    SPDX-FileCopyrightText: 2001-2013 Evan Teran <evan.teran@gmail.com>
    SPDX-FileCopyrightText: 1996-2000 Bernd Johannes Wuebben <wuebben@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include "kcalc_number_format.h"
#include "knumber.h"
#include <QColor>
#include <QFrame>
#include <QList>

class CalcEngine;
class QStyleOptionFrame;

/*
  This class provides a pocket calculator display.

  When one uses "setAmount", the given amount is displayed, and the
  amount which was possibly typed in before is lost. At the same time
  this new value can not be modified.

  TODO: Check overflows, number of digits and such...
*/

class KCalcDisplay : public QFrame
{
    Q_OBJECT

public:
    explicit KCalcDisplay(QWidget *parent = nullptr);
    ~KCalcDisplay() override;

    enum Event {
        EventReset, // resets display
        EventClear, // if no error reset display
        EventError,
    };

    enum ErrorMessage {
        MathError,
        SyntaxError,
        MalformedExpression,
    };

    bool sendEvent(Event event);
    const KNumber &getAmount() const;
    QString getAmountQString(bool addPreffix = true) const;
    bool setAmount(const KNumber &newAmount);
    int setBase(KCalcNumberBase base);
    void setBeep(bool flag);
    void setTwosComplement(bool flag);
    void setFixedPrecision(int precision);
    void setPrecision(int precision);
    void setText(const QString &string);
    void setFont(const QFont &font);
    const QFont &baseFont() const;
    QString text() const;
    void updateDisplay();
    void setStatusText(int i, const QString &text);
    // Outside decimal the display has 64 bits. Larger numbers only keep their last ones there.
    KNumber last64Bits(const KNumber &number) const;
    bool isOver64Bits() const; // whether the number on display had more
    QString statusText(int i) const;
    QRect statusRect() const; // of the first status text
    QSize sizeHint() const override;

    void changeSettings();

    // The display is drawn in two tones: the result on its own surface, everything else around it.
    struct Colors {
        QColor base; // behind the result
        QColor text;
        QColor surround;
        QColor muted; // secondary text, on the surround
    };
    static Colors colors();
    void updateFromCore(const CalcEngine &core);

public Q_SLOTS:
    void showErrorMessage(ErrorMessage errorMessage);
    void slotCut();
    void slotCopy();

Q_SIGNALS:
    void copied();
    void changedText(const QString &);
    void changedAmount(const KNumber &);

protected:
    void mousePressEvent(QMouseEvent *) override;
    void paintEvent(QPaintEvent *p) override;
    bool event(QEvent *e) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    bool hasResult() const;
    void updateCursor();
    void initStyleOption(QStyleOptionFrame *option) const override;
    void setUnformattedText(const QString &string);
    void updateFont();
    qreal normalPointSize() const; // of the result, when it is short enough
    QFont statusFont() const;
    QRect resultRect() const; // what is left to the result above the value in the other bases
    int textMargin() const;

private Q_SLOTS:
    void restoreSettings();
    void setTempSettings();

private:
    enum {
        NumStatusText = 4,
    };

    QString m_text;
    bool m_usingTempSettings;
    bool m_beep;
    bool m_isOver64Bits = false;
    bool m_twosComplement;
    KCalcNumberBase m_numBase;

    int m_precision;
    int m_fixedPrecision; // "-1" = no fixed_precision

    KNumber m_displayAmount;

    QFont m_baseFont;
    QPalette m_basePalette;

    QString m_lastDecimalAmount;

    // only used for input of new numbers
    QString m_strStatus[NumStatusText];

    static const QString m_mathErrorText;
    static const QString m_syntaxErrorText;
    static const QString m_malformedExpressionText;
};
