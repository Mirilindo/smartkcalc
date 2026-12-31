/*
    SPDX-FileCopyrightText: 2001-2013 Evan Teran <evan.teran@gmail.com>
    SPDX-FileCopyrightText: 1996-2000 Bernd Johannes Wuebben <wuebben@kde.org>
    SPDX-FileCopyrightText: 2022 Harald Sitter <sitter@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "kcalc_display.h"

#include <QApplication>
#include <QClipboard>
#include <QLayout>
#include <QMouseEvent>
#include <QPainter>
#include <QStyle>
#include <QStyleOption>

#include <KColorScheme>
#include <KNotification>

#include "kcalc_core.h"
#include "kcalc_settings.h"

enum {
    ErrorTextFontpointReduction = 6
};

const QString KCalcDisplay::m_mathErrorText = QStringLiteral("Math error");
const QString KCalcDisplay::m_syntaxErrorText = QStringLiteral("Syntax error");
const QString KCalcDisplay::m_malformedExpressionText = QStringLiteral("Malformed expression");

KCalcDisplay::KCalcDisplay(QWidget *parent)
    : QFrame(parent)
    , m_usingTempSettings(false)
    , m_beep(false)
    , m_twosComplement(true)
    , m_numBase(NbDecimal)
    , m_precision(9)
    , m_fixedPrecision(-1)
    , m_displayAmount(0)
{
    setAccessibleDescription(i18nc("@label accessibility description of the calculation result display", "Result Display"));
    setFocusPolicy(Qt::StrongFocus);

    setSizePolicy(QSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed));

    setBackgroundRole(QPalette::Base);
    setForegroundRole(QPalette::Text);
    setFrameStyle(QFrame::NoFrame); // set in kalc.ui
    setContentsMargins(6, 0, 6, 6);

    KNumber::setDefaultFloatOutput(true);
    KNumber::setDefaultFractionalInput(true);

    connect(this, &KCalcDisplay::changedText, this, &KCalcDisplay::restoreSettings);
    connect(this, &KCalcDisplay::changedAmount, this, &KCalcDisplay::restoreSettings);

    sendEvent(EventReset);
}

KCalcDisplay::~KCalcDisplay() = default;

KCalcDisplay::Colors KCalcDisplay::colors()
{
    // Ink in both schemes: a dark display is what sets the result and the colored keys off. It is
    // a step deeper under a dark theme, where the window is dark as well.
    const bool darkWindow = QApplication::palette().color(QPalette::Window).lightnessF() < 0.5;
    Colors c;
    if (KCalcSettings::followSystemTheme()) {
        c.base = darkWindow ? QColor(0x0f, 0x1a, 0x24) : QColor(0x1c, 0x29, 0x35);
        c.text = QColor(0xee, 0xf4, 0xf8);
    } else {
        c.base = KCalcSettings::backColor();
        c.text = KCalcSettings::foreColor();
    }
    const auto blend = [](const QColor &a, const QColor &b, qreal share) {
        return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * share, //
                                a.greenF() + (b.greenF() - a.greenF()) * share,
                                a.blueF() + (b.blueF() - a.blueF()) * share);
    };
    c.surround = blend(c.base, c.text, 0.09);
    c.muted = blend(c.text, c.surround, 0.3);
    return c;
}

void KCalcDisplay::changeSettings()
{
    m_basePalette = palette();
    m_baseFont = KCalcSettings::displayFont();

    const Colors display = colors();
    m_basePalette.setColor(QPalette::Text, display.text);
    m_basePalette.setColor(QPalette::Base, display.base);

    setPrecision(KCalcSettings::precision());

    if (!KCalcSettings::fixed()) {
        setFixedPrecision(-1);
    } else {
        setFixedPrecision(KCalcSettings::fixedPrecision());
    }

    setBeep(KCalcSettings::beep());
    setTwosComplement(KCalcSettings::twosComplement());

    updateFont();
    if (!m_usingTempSettings) {
        setPalette(m_basePalette);
        updateDisplay();
    }
}

void KCalcDisplay::updateFromCore(const CalcEngine &core)
{
    bool tmpError = false;
    const KNumber &output = core.lastOutput(tmpError);
    setAmount(output);
}

bool KCalcDisplay::sendEvent(Event event)
{
    switch (event) {
    case EventClear:
    case EventReset:
        m_displayAmount = KNumber::Zero;
        m_text.clear();

        updateDisplay();

        return true;
    case EventError:
        updateDisplay();
        return true;

    default:
        return false;
    }
}

void KCalcDisplay::setTempSettings()
{
    if (m_usingTempSettings) {
        return;
    }
    m_usingTempSettings = true;
    updateFont();

    QPalette tmpPalette = m_basePalette;
    if (m_basePalette.color(QPalette::Base).lightnessF() < 0.5) {
        tmpPalette.setColor(QPalette::Text, QColor(0xff, 0x8f, 0x86)); // the scheme's red is too dark on ink
    } else {
        KColorScheme::adjustForeground(tmpPalette, KColorScheme::NegativeText);
    }
    setPalette(tmpPalette);
}

void KCalcDisplay::showErrorMessage(ErrorMessage errorMessage)
{
    setTempSettings();

    switch (errorMessage) {
    case MathError:
        setUnformattedText(m_mathErrorText);
        break;
    case SyntaxError:
        setUnformattedText(m_syntaxErrorText);
        break;
    case MalformedExpression:
        setUnformattedText(m_malformedExpressionText);
        break;
    default:
        Q_UNREACHABLE();
    }

    if (m_beep) {
        KNotification::beep();
    }
}

void KCalcDisplay::slotCut()
{
    slotCopy();
    sendEvent(EventReset);
}

void KCalcDisplay::slotCopy()
{
    if (!hasResult()) {
        return; // leave the clipboard alone
    }

    QString txt = m_text;

    switch (m_numBase) {
    // Strip whatever that base grouped with: a plain space for the non-decimal bases, the
    // locale's separator for decimal, or the SI one in Science mode. Copying "1,234,567" and pasting it back as a number
    // elsewhere has to yield 1234567.
    case NbHex:
        txt.prepend(QLatin1String("0x"));
        txt.remove(QLatin1Char(' '));
        break;
    case NbBinary:
        txt.prepend(QLatin1String("0b"));
        txt.remove(QLatin1Char(' '));
        break;
    case NbOctal:
        txt.prepend(QLatin1String("0o"));
        txt.remove(QLatin1Char(' '));
        break;
    case NbDecimal:
        txt.remove(KCalcNumberFormatter::displayGroupSeparator());
        txt.remove(KCalcNumberFormatter::SiGroupSeparator);
        break;
    }

    QApplication::clipboard()->setText(txt, QClipboard::Clipboard);
    QApplication::clipboard()->setText(txt, QClipboard::Selection);
    Q_EMIT copied();
}

bool KCalcDisplay::hasResult() const
{
    return !m_text.isEmpty() && !m_usingTempSettings; // the temporary settings are those of an error message
}

void KCalcDisplay::updateCursor()
{
    if (hasResult()) {
        setCursor(Qt::PointingHandCursor); // a click copies
    } else {
        unsetCursor();
    }
}

void KCalcDisplay::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton) {
        slotCopy();
    }
}

void KCalcDisplay::setPrecision(int precision)
{
    m_precision = precision;
}

void KCalcDisplay::setFixedPrecision(int precision)
{
    if (m_fixedPrecision > m_precision) {
        m_fixedPrecision = -1;
    } else {
        m_fixedPrecision = precision;
    }
}

void KCalcDisplay::setBeep(bool flag)
{
    m_beep = flag;
}

void KCalcDisplay::setTwosComplement(bool flag)
{
    m_twosComplement = flag;
}

const KNumber &KCalcDisplay::getAmount() const
{
    return m_displayAmount;
}

QString KCalcDisplay::getAmountQString(bool addPreffix /*= true*/) const
{
    QString amountQString = m_text;

    switch (m_numBase) {
    case NbHex:
        if (addPreffix) {
            amountQString.prepend(QLatin1String("0x"));
        }
        amountQString.remove(QLatin1Char(' '));
        break;
    case NbBinary:
        if (addPreffix) {
            amountQString.prepend(QLatin1String("0b"));
        }
        amountQString.remove(QLatin1Char(' '));
        break;
    case NbOctal:
        if (addPreffix) {
            amountQString.prepend(QLatin1String("0o"));
        }
        amountQString.remove(QLatin1Char(' '));
        break;
    case NbDecimal:
        amountQString = m_lastDecimalAmount;
        break;
    }
    return amountQString;
}

KNumber KCalcDisplay::last64Bits(const KNumber &number) const
{
    const KNumber integer = number.integerPart();
    const KNumber limit = KNumber(2).pow(KNumber(64));
    const bool isNegative = integer < KNumber::Zero;
    if (integer.abs() < limit && !(integer < -KNumber(2).pow(KNumber(63)))) {
        return integer;
    }
    // Without two's complement, a negative number is a sign and its 64 bits.
    return m_twosComplement || !isNegative ? integer % limit : -(integer.abs() % limit);
}

bool KCalcDisplay::isOver64Bits() const
{
    return m_isOver64Bits;
}

bool KCalcDisplay::setAmount(const KNumber &newAmount)
{
    QString displayStr;

    if ((m_numBase != NbDecimal) && (newAmount.type() != KNumber::TypeError)) {
        const KNumber integer = newAmount.integerPart();
        m_displayAmount = last64Bits(integer);
        m_isOver64Bits = !(m_displayAmount == integer);

        if (m_twosComplement) {
            // treat number as 64-bit unsigned
            const quint64 tmpWorkaround = m_displayAmount.toUint64();
            displayStr = QString::number(tmpWorkaround, m_numBase).toUpper();
        } else {
            displayStr = QString::number(m_displayAmount.abs().toUint64(), m_numBase).toUpper();
            if (m_displayAmount < KNumber::Zero) {
                displayStr.prepend(QLocale().negativeSign());
            }
        }
    } else {
        // numBase == NbDecimal || newAmount.type() == KNumber::TypeError
        m_displayAmount = newAmount;
        m_isOver64Bits = false;
        m_lastDecimalAmount = m_displayAmount.toQString(KCalcSettings::precision(), m_fixedPrecision);
        if (KCalcSettings::forceScientificNotation() && newAmount.type() != KNumber::TypeError && m_displayAmount.toInt64() != 0
            && !m_lastDecimalAmount.contains(QLatin1String("e"))) {
            QString displayAmountNoLocale = m_lastDecimalAmount.replace(KNumber::decimalSeparator(), QLatin1String("."));
            double precision = displayAmountNoLocale.length() - displayAmountNoLocale.count(QLatin1String(".")) - 1;
            if (m_displayAmount.integerPart().toInt64() < 0)
                precision--;
            for (int i = precision; i >= 0; i--) {
                if (displayAmountNoLocale.at(i).toLatin1() == '0')
                    precision--;
                else
                    break;
            }
            displayStr = QString::number(displayAmountNoLocale.toDouble(), 'e', precision);
        } else {
            displayStr = m_lastDecimalAmount;
        }
    }

    // TODO: to avoid code duplication, don't format complex number for now,
    //       we need to mode this functionality to the KNumber library
    if (m_displayAmount.type() != KNumber::TypeComplex) {
        displayStr = KCalcNumberFormatter::formatNumber(displayStr, m_numBase);
    }

    setText(displayStr);

    Q_EMIT changedAmount(m_displayAmount);
    return true;
}

void KCalcDisplay::setUnformattedText(const QString &string)
{
    m_text = string;
    updateFont();
    update();
    updateCursor();
    setAccessibleName(m_text);
}

void KCalcDisplay::setText(const QString &string)
{
    // note that "C" locale is being used internally
    m_text = string;
    // m_text = formatNumber(m_text);

    updateFont();
    update();
    setAccessibleName(m_text); // "Labels should be represented by only QAccessibleInterface and return their text as name"
    Q_EMIT changedText(m_text);
    updateCursor();
}

void KCalcDisplay::setFont(const QFont &font)
{
    // Overwrite current baseFont
    m_baseFont = font;
    updateFont();
}

qreal KCalcDisplay::normalPointSize() const
{
    // constants arbitrarily chosen, adjust/increase if scaling issues arise
    return qMax(double(baseFont().pointSize()), qMin(resultRect().height() / 2.66, resultRect().width() / 14.55));
}

void KCalcDisplay::updateFont()
{
    // Make a working copy of the font
    QFont newFont(baseFont());
    newFont.setPointSizeF(normalPointSize());

    // An error message is longer than most results. Decided here, for every new size of the font.
    if (m_usingTempSettings) {
        newFont.setPointSize(newFont.pointSize() - ErrorTextFontpointReduction);
    }

    // Smaller when the text would not fit: it is aligned on the right, so that a long number lost
    // its beginning, sign included, and read as another number.
    const int available = resultRect().width() - 4 * textMargin();
    for (int width; available > 0 && newFont.pointSizeF() > 1.5 && (width = QFontMetrics(newFont, this).horizontalAdvance(m_text)) > available;) {
        newFont.setPointSizeF(qMax(1.0, qMin(newFont.pointSizeF() * available / width, newFont.pointSizeF() - 0.25)));
    }

    QFrame::setFont(newFont);
}

void KCalcDisplay::restoreSettings()
{
    if (m_usingTempSettings) {
        m_usingTempSettings = false;
        updateFont();
        setPalette(m_basePalette);
    }
}

const QFont &KCalcDisplay::baseFont() const
{
    return m_baseFont;
}

QString KCalcDisplay::text() const
{
    return m_text;
}

int KCalcDisplay::setBase(KCalcNumberBase base)
{
    switch (base) {
    case NbHex:
        m_numBase = NbHex;
        break;
    case NbDecimal:
        m_numBase = NbDecimal;
        break;
    case NbOctal:
        m_numBase = NbOctal;
        break;
    case NbBinary:
        m_numBase = NbBinary;
        break;
    default:
        Q_ASSERT(0);
    }

    setAmount(m_displayAmount);

    return m_numBase;
}

void KCalcDisplay::setStatusText(int i, const QString &text)
{
    if (i < NumStatusText) {
        m_strStatus[i] = text;
    }

    update();
}

QString KCalcDisplay::statusText(int i) const
{
    return i < NumStatusText ? m_strStatus[i] : QString();
}

void KCalcDisplay::updateDisplay()
{
    QString txt = m_text;
    // Strip both the stray spaces the value may carry and the locale's group separator, before
    // re-grouping from scratch. Safe whatever the locale: this string holds digits and the
    // DECIMAL separator only, and no locale uses one character for both roles.
    txt.remove(QLatin1Char(' '));
    txt.remove(KCalcNumberFormatter::displayGroupSeparator());

    setText(KCalcNumberFormatter::formatNumber(txt, m_numBase));
}

void KCalcDisplay::initStyleOption(QStyleOptionFrame *option) const
{
    if (!option) {
        return;
    }

    option->initFrom(this);
    option->state &= ~QStyle::State_HasFocus; // don't draw focus highlight

    if (frameShadow() == QFrame::Sunken) {
        option->state |= QStyle::State_Sunken;
    } else if (frameShadow() == QFrame::Raised) {
        option->state |= QStyle::State_Raised;
    }

    option->lineWidth = style()->pixelMetric(QStyle::PM_DefaultFrameWidth, option, this);
    option->midLineWidth = 0;
}

void KCalcDisplay::paintEvent(QPaintEvent *)
{
    QPainter painter(this);

    // Our own surface rather than the style's line edit panel, which put a thin square frame
    // around the result.
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(palette().color(QPalette::Base));
    painter.drawRoundedRect(rect(), 6, 6);
    painter.setPen(palette().color(QPalette::Text));

    // draw display text
    QRect cr = resultRect();
    cr.adjust(textMargin() * 2, 0, -textMargin() * 2, 0); // provide a margin

    // A long result can reach the status text: it is drawn a bit lower.
    const int align = QStyle::visualAlignment(layoutDirection(), Qt::AlignRight | Qt::AlignVCenter);
    const QFontMetrics metrics(font(), this);
    const QRect line = QStyle::alignedRect(Qt::LeftToRight, Qt::Alignment(align), QSize(metrics.horizontalAdvance(m_text), metrics.height()), cr);
    const QRect digits = metrics.tightBoundingRect(m_text).translated(line.left(), line.top() + metrics.ascent());
    const QRect status = statusRect();
    if (!m_strStatus[0].isEmpty() && status.adjusted(-2, -2, 2, 2).intersects(digits)) {
        cr.setTop(status.bottom() + 1);
    }
    painter.drawText(cr, align | Qt::TextSingleLine, m_text);

    painter.setFont(statusFont());
    const QFontMetrics fm(statusFont());
    const int w = fm.boundingRect(QStringLiteral("________")).width();
    for (int n = 0; n < NumStatusText; ++n) {
        painter.drawText(5 + n * w, fm.ascent() + 2, m_strStatus[n]);
    }
}

QFont KCalcDisplay::statusFont() const
{
    // Half of the normal size of the result, but not smaller than 7pt. It stays the same when a
    // long result shrinks.
    QFont statusFont(font());
    statusFont.setPointSizeF(qMax(normalPointSize() / 2.0, 7.0));
    return statusFont;
}

QRect KCalcDisplay::statusRect() const
{
    const QFontMetrics fm(statusFont());
    return fm.tightBoundingRect(m_strStatus[0]).translated(5, fm.ascent() + 2);
}

int KCalcDisplay::textMargin() const
{
    return style()->pixelMetric(QStyle::PM_DefaultFrameWidth, nullptr, nullptr);
}

QRect KCalcDisplay::resultRect() const
{
    QRect rect = contentsRect();
    if (layout() && !layout()->isEmpty()) {
        rect.setBottom(rect.bottom() - layout()->sizeHint().height());
    }
    return rect;
}

bool KCalcDisplay::event(QEvent *e)
{
    const bool handled = QFrame::event(e);
    if (e->type() == QEvent::LayoutRequest) {
        updateFont(); // the row under the result came or went
        update();
    }
    return handled;
}

void KCalcDisplay::resizeEvent(QResizeEvent *event)
{
    QFrame::resizeEvent(event);

    // Update font size
    updateFont();
}

QSize KCalcDisplay::sizeHint() const
{
    // font metrics of base font
    const QFontMetrics fmBase(baseFont());

    // basic size
    QSize sz = fmBase.size(0, QStringLiteral("M"));

    // expanded by 3/4 font height to make room for the status texts
    QFont fnt(baseFont());
    fnt.setPointSize(qMax(((fnt.pointSize() * 3) / 4), 7));

    const QFontMetrics fm(fnt);
    sz.setHeight(sz.height() + fm.height());

    QStyleOptionFrame option;
    initStyleOption(&option);

    return (style()->sizeFromContents(QStyle::CT_LineEdit, &option, sz, this));
}

#include "moc_kcalc_display.cpp"
