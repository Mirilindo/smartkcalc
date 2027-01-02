/*
    SPDX-FileCopyrightText: 2023 Gabriel Barrantes <gabriel.barrantes.dev@outlook.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "kcalc_input_display.h"

#include "kcalc_number_format.h"

#include <QPainter>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QStyleOptionFrame>

#include <algorithm>

//------------------------------------------------------------------------------
// Name: KCalcInputDisplay
// Desc: constructor
//------------------------------------------------------------------------------
KCalcInputDisplay::KCalcInputDisplay(QWidget *parent)
    : QLineEdit(parent)
    , m_overwrite(false)
    , m_hardOverwrite(false)
    , m_hasResult(false)
{
    setFrame(false);

    // Connected here (rather than by the owner) so it always runs before any external
    // slot connected to textChanged() later (e.g. KCalculator::slotInputChanged), and
    // so it also covers keyboard typing, not just button clicks.
    connect(this, &QLineEdit::textChanged, this, &KCalcInputDisplay::trackExactNumbers);
    connect(this, &QLineEdit::textChanged, this, &KCalcInputDisplay::regroupDigits);
    connect(this, &QLineEdit::textChanged, this, [this]() {
        showExpression(QString());
    });
}

//------------------------------------------------------------------------------
// Name: showExpression
// Desc: after =, the text of the line is the result, ready for what comes next. This draws
//       the calculation it comes from instead, until the text changes or gets the focus:
//       only the looks differ, every key still finds the result in text().
//------------------------------------------------------------------------------
void KCalcInputDisplay::showExpression(const QString &expression)
{
    m_expression = expression;
    update();
}

QString KCalcInputDisplay::shownExpression() const
{
    return m_expression;
}

//------------------------------------------------------------------------------
// Name: paintEvent
// Desc: see showExpression()
//------------------------------------------------------------------------------
void KCalcInputDisplay::paintEvent(QPaintEvent *e)
{
    if (m_expression.isEmpty()) {
        QLineEdit::paintEvent(e);
        return;
    }

    QPainter p(this);
    QStyleOptionFrame option;
    initStyleOption(&option);
    style()->drawPrimitive(QStyle::PE_PanelLineEdit, &option, &p, this);
    const QRect area = style()->subElementRect(QStyle::SE_LineEditContents, &option, this).marginsRemoved(textMargins()).adjusted(2, 1, -2, -1);
    p.setPen(palette().color(QPalette::Text));
    p.drawText(area, Qt::AlignRight | Qt::AlignVCenter | Qt::TextSingleLine, fontMetrics().elidedText(m_expression, Qt::ElideLeft, area.width()));
}

//------------------------------------------------------------------------------
// Name: ~KCalcInputDisplay
// Desc:
//------------------------------------------------------------------------------
KCalcInputDisplay::~KCalcInputDisplay() = default;

//------------------------------------------------------------------------------
// Name: reset
// Desc:
//------------------------------------------------------------------------------
void KCalcInputDisplay::reset(bool clearRedoUndo /*=false*/)
{
    this->clear();
    m_overwrite = false;
    m_hardOverwrite = false;
    m_hasResult = false;
    if (clearRedoUndo) {
        this->setText(QStringLiteral(""));
    }
}

//------------------------------------------------------------------------------
// Name: insertToken
// Desc:
//------------------------------------------------------------------------------
void KCalcInputDisplay::insertToken(const QString &token, Group group)
{
    if (m_overwrite || m_hardOverwrite) {
        this->clear();
        m_overwrite = false;
        m_hardOverwrite = false;
    }

    groupValues(group);
    this->insert(token);
    m_hasResult = false;
}

//------------------------------------------------------------------------------
// Name: endsWithValue
// Desc: rather than with an operator or an opening parenthesis, which wait for a number
//------------------------------------------------------------------------------
static bool endsWithValue(const QString &line)
{
    static const QRegularExpression value(QStringLiteral("[\\d.,\\p{L}∞₀)²³¹%‰!‼](?<!mod|div|nCm) *$"));
    return line.contains(value);
}

//------------------------------------------------------------------------------
// Name: insertExponent
// Desc: writes the power of ten as a part of the number just typed, 5e3, so that 1÷5e3 divides
//       by 5000. What is not a typed number cannot take an "e", it is multiplied: (2+3)×10^3.
//       So is a result whose value has more digits than its text.
//------------------------------------------------------------------------------
void KCalcInputDisplay::insertExponent()
{
    if (m_overwrite || m_hardOverwrite) {
        this->clear();
        m_overwrite = false;
        m_hardOverwrite = false;
    }
    const int cursor = hasSelectedText() ? selectionStart() : cursorPosition();
    const QString before = KCalcNumberFormatter::stripGrouping(text().first(cursor));

    static const QRegularExpression unfinished(QStringLiteral("\\d[eE][+-]?$"));
    static const QRegularExpression number(QStringLiteral("[\\d.,]$"));
    static const QRegularExpression exponent(QStringLiteral("\\d[eE][+-]?\\d+$"));

    const bool hasMoreDigits = std::any_of(m_exactNumbers.cbegin(), m_exactNumbers.cend(), [&before](const KCalcExactNumber &exact) {
        const QString digits =
            before.mid(exact.start).replace(QLatin1Char(','), KNumber::decimalSeparator()).replace(QLatin1Char('.'), KNumber::decimalSeparator());
        return exact.end == before.length() && !(KNumber(digits) == exact.value);
    });
    if (before.contains(unfinished)) {
        return; // already there
    }
    if (before.contains(number) && !before.contains(exponent) && !hasMoreDigits) {
        m_exponentLine = before + QStringLiteral("e"); // first: the line is read as soon as it changes
        insertToken(QStringLiteral("e"));
    } else if (endsWithValue(before)) {
        insertToken(QStringLiteral("×10^"), Group::Complex);
    } else {
        m_exponentLine = before + QStringLiteral("1e");
        insertToken(QStringLiteral("1e"));
    }
}

//------------------------------------------------------------------------------
// Name: hasUnfinishedExponent
// Desc: whether the exponent key still waits for its digits: 5e would be 5 times the constant e
//------------------------------------------------------------------------------
bool KCalcInputDisplay::hasUnfinishedExponent() const
{
    static const QRegularExpression digits(QStringLiteral("^[+-]?\\d"));
    const QString line = KCalcNumberFormatter::stripGrouping(text());
    return !m_exponentLine.isEmpty() && !line.mid(m_exponentLine.length()).contains(digits);
}

//------------------------------------------------------------------------------
// Name: toggleNextSign
// Desc: where the line waits for a number, as after "5×" or "exp(", writes its sign, or removes
//       it again. Returns false if the line is complete: the sign key then applies to all of it.
//------------------------------------------------------------------------------
bool KCalcInputDisplay::toggleNextSign()
{
    const QString line = text();
    const bool exponent = hasUnfinishedExponent() && (line.endsWith(QLatin1Char('e')) || line.endsWith(QLatin1String("e-")));
    if (cursorPosition() != line.length() || (endsWithValue(line) && !exponent)) {
        return false;
    }
    // In 5- the minus is an operator, in 5×- a sign.
    if (line.endsWith(QLatin1Char('-')) && (exponent || !endsWithValue(line.chopped(1)))) {
        backspace();
        return true;
    }
    insertToken(QStringLiteral("-"));
    if (!exponent) {
        m_signLine = text();
    }
    return true;
}

//------------------------------------------------------------------------------
// Name: insertExactNumber
// Desc: like insertToken(), for a number that has more digits than its text. The line remembers
//       its value for as long as these digits are left alone.
//------------------------------------------------------------------------------
void KCalcInputDisplay::insertExactNumber(const QString &number, const KNumber &value)
{
    m_insertedNumber = number;
    m_insertedValue = value;
    insertToken(number);
    m_insertedNumber.clear();

    int start = cursorPosition();
    for (int left = number.length(); left > 0 && start > 0; --start) {
        if (text().at(start - 1) != QLatin1Char(' ')) { // digit grouping
            --left;
        }
    }
    m_values.append({start, text().first(cursorPosition()), value.type() == KNumber::TypeComplex});
    if (start > 0 && text().at(start - 1) != QLatin1Char('(')) {
        groupValues(Group::Complex); // for what is before it: 2×(1+2i)
    }
}

//------------------------------------------------------------------------------
// Name: groupValues
// Desc: puts the values that need them between parentheses, before a key is added, see Group
//------------------------------------------------------------------------------
void KCalcInputDisplay::groupValues(Group group)
{
    if (group == Group::Nothing || hasSelectedText()) {
        return;
    }
    // The sign key gives its sign to the number that follows, as it does to a result.
    static const QRegularExpression number(QStringLiteral("^-?([\\d.,A-F ]+(e[+-]?\\d+)?|\\p{L}₀?)$"));
    const QString before = text().first(cursorPosition());
    if (!m_signLine.isEmpty() && before.startsWith(m_signLine) && before.sliced(m_signLine.length()).contains(number)) {
        m_values.append({int(m_signLine.length()) - 1, before, false});
    }
    const QList<Value> values = m_values; // it changes along with the text
    for (auto value = values.crbegin(); value != values.crend(); ++value) {
        const int cursor = cursorPosition();
        const int end = value->line.length();
        if (cursor < end || !text().startsWith(value->line)) {
            continue;
        }
        const bool isNegative = QStringView(value->line).sliced(value->start).startsWith(QLatin1Char('-'));
        const bool needed = cursor == end ? value->isComplex || (isNegative && group != Group::Complex) //
                                          : isNegative && group == Group::Term && isMultiplied(end);
        if (needed) {
            setCursorPosition(value->start);
            insert(QStringLiteral("("));
            setCursorPosition(end + 1);
            insert(QStringLiteral(")"));
            setCursorPosition(cursor + 2);
        }
    }
}

//------------------------------------------------------------------------------
// Name: isMultiplied
// Desc: whether what follows a value multiplies or divides it, "×" or nothing at all as in -3(4),
//       rather than being added to it, closing a parenthesis, or making it a longer number
//------------------------------------------------------------------------------
bool KCalcInputDisplay::isMultiplied(int end) const
{
    const QChar next = text().at(end);
    const bool isDigit = next.isDigit() || (m_numberBase == 16 && next >= QLatin1Char('A') && next <= QLatin1Char('F'));
    return !isDigit && !next.isSpace() && !QStringLiteral("+-.,eE)").contains(next);
}

//------------------------------------------------------------------------------
// Name: exactNumbers
// Desc: in decimal only: their text would be another number in another base
//------------------------------------------------------------------------------
QList<KCalcExactNumber> KCalcInputDisplay::exactNumbers() const
{
    return m_numberBase == 10 ? m_exactNumbers : QList<KCalcExactNumber>();
}

//------------------------------------------------------------------------------
// Name: trackExactNumbers
// Desc: follows the exact numbers through a change of the text: they move with what is written
//       before them, and are forgotten once changed themselves
//------------------------------------------------------------------------------
void KCalcInputDisplay::trackExactNumbers()
{
    m_values.removeIf([line = text()](const Value &value) {
        return !line.startsWith(value.line);
    });
    if (!text().startsWith(m_signLine)) {
        m_signLine.clear();
    }

    QList<int> rawToText;
    const QString raw = KCalcNumberFormatter::stripGrouping(text(), &rawToText);

    // What changed is between the longest common start and the longest common end.
    const int shorter = qMin(raw.length(), m_trackedText.length());
    int before = 0;
    while (before < shorter && raw.at(before) == m_trackedText.at(before)) {
        ++before;
    }
    int after = 0;
    while (after < shorter - before && raw.at(raw.length() - 1 - after) == m_trackedText.at(m_trackedText.length() - 1 - after)) {
        ++after;
    }
    const int changedUntil = m_trackedText.length() - after;
    const int shift = raw.length() - m_trackedText.length();
    m_exactNumbers.removeIf([before, changedUntil](const KCalcExactNumber &number) {
        return number.end > before && number.start < changedUntil;
    });
    for (KCalcExactNumber &number : m_exactNumbers) {
        if (number.start >= changedUntil) {
            number.start += shift;
            number.end += shift;
        }
    }
    m_trackedText = raw;
    if (!raw.startsWith(m_exponentLine)) {
        m_exponentLine.clear();
    }

    if (m_insertedNumber.isEmpty() || m_numberBase != 10) {
        return;
    }
    const int cursor = std::lower_bound(rawToText.cbegin(), rawToText.cend(), cursorPosition()) - rawToText.cbegin();
    const int start = cursor - m_insertedNumber.length();
    if (start < 0 || raw.mid(start, m_insertedNumber.length()) != m_insertedNumber) {
        return; // not there yet: the line is being cleared first
    }
    // The sign is not part of the number for the parser, and a complex one is two numbers.
    static const QRegularExpression digits(QStringLiteral("\\d+([.,]\\d+)?(e[+-]?\\d+)?"));
    auto it = digits.globalMatch(m_insertedNumber);
    while (it.hasNext()) {
        const QRegularExpressionMatch match = it.next();
        const bool imaginary = m_insertedNumber.mid(match.capturedEnd()).startsWith(QLatin1Char('i'));
        const KNumber part = imaginary ? m_insertedValue.imaginaryPart() : m_insertedValue.realPart();
        m_exactNumbers.append({start + int(match.capturedStart()), start + int(match.capturedEnd()), part.abs()});
    }
}

//------------------------------------------------------------------------------
// Name: insertTokenNumeric
// Desc:
//------------------------------------------------------------------------------
void KCalcInputDisplay::insertTokenNumeric(const QString &token)
{
    if (m_overwrite || m_hardOverwrite || m_hasResult) {
        this->clear();
        m_overwrite = false;
        m_hardOverwrite = false;
        m_hasResult = false;
    }

    this->insert(token);
}

//------------------------------------------------------------------------------
// Name: insertTokenFunction
// Desc:
//------------------------------------------------------------------------------
void KCalcInputDisplay::insertTokenFunction(const QString &token)
{
    if (m_overwrite || m_hardOverwrite) {
        m_overwrite = false;
        m_hardOverwrite = false;
        this->clear();
        this->insert(token);
        this->insert(QStringLiteral("("));
    } else if (m_hasResult) {
        this->home(false);
        this->insert(token);
        this->insert(QStringLiteral("("));
        this->end(false);
        this->insert(QStringLiteral(")"));
    } else {
        groupValues(Group::Complex);
        this->insert(token);
        this->insert(QStringLiteral("("));
    }
}

//------------------------------------------------------------------------------
// Name: setHasResult
// Desc:
//------------------------------------------------------------------------------
void KCalcInputDisplay::setHasResult()
{
    m_hasResult = true;
    this->clearFocus();
}

//------------------------------------------------------------------------------
// Name: slotSetOverwrite
// Desc: when set, inserting to the display will clear it, and then insert.
//       (It can be reset refocusing the display)
//------------------------------------------------------------------------------
void KCalcInputDisplay::slotSetOverwrite()
{
    m_overwrite = true;
    this->clearFocus();
    // this->focusNextChild(); /* workaround to defocus the QWidget,
    // although it works, it can lead to
    // issues if the GUI changes */
}

//------------------------------------------------------------------------------
// Name: slotSetHardOverwrite
// Desc: when set, focusing or inserting to the display will clear it,
//       and then insert (if requested),
//------------------------------------------------------------------------------
void KCalcInputDisplay::slotSetHardOverwrite()
{
    m_hardOverwrite = true;
    m_overwrite = true;
    this->focusNextChild(); /* workaround to defocus the QWidget,
                               although it works, it can lead to
                               issues if the GUI changes */
}

//------------------------------------------------------------------------------
// Name: clearHasResult
// Desc:
//------------------------------------------------------------------------------
void KCalcInputDisplay::clearHasResult()
{
    m_hasResult = false;
}

//------------------------------------------------------------------------------
// Name: slotClearOverwrite
// Desc: resets Overwrite/hardOverwrite flags,
//       deletes finishing '=' when required
//------------------------------------------------------------------------------
void KCalcInputDisplay::slotClearOverwrite()
{
    m_overwrite = false;
    int tmpCursorPosition = this->cursorPosition();
    if (this->text().endsWith(QLatin1String("="))) {
        this->end(false);
        this->backspace();
    }
    this->setCursorPosition(tmpCursorPosition);

    if (m_hardOverwrite) {
        m_hardOverwrite = false;
        this->clear();
    }
}

//------------------------------------------------------------------------------
// Name: keyPressEvent
// Desc:
//------------------------------------------------------------------------------
void KCalcInputDisplay::keyPressEvent(QKeyEvent *event)
{
    if (event->matches(QKeySequence::Undo)) {
        undoCalculation();
    } else if (event->matches(QKeySequence::Redo)) {
        redoCalculation();
    } else if (event->text() == QLatin1String("=")) {
        Q_EMIT equalTyped(); // written in the line, it would be skipped by the calculation
    } else {
        const QString before = text();
        QLineEdit::keyPressEvent(event);
        if (text() != before) {
            Q_EMIT typed();
        }
    }
}

//------------------------------------------------------------------------------
// Name: undoCalculation
// Desc: a space put between the digits is a step of its own for QLineEdit. It is not one for the
//       user, and regroupDigits() would put it back at once: go on to a line that needs no change.
//       The digits of a number go together, as they do in a short one without spaces.
//------------------------------------------------------------------------------
void KCalcInputDisplay::undoCalculation()
{
    static const QRegularExpression inNumber(QStringLiteral("[\\dA-F.,]$"));
    const QString before = KCalcNumberFormatter::stripGrouping(text());
    const auto isCutNumber = [&before, this]() {
        const QString now = KCalcNumberFormatter::stripGrouping(text());
        return now.contains(inNumber) && before.startsWith(now) && before.first(qMin(now.length() + 1, before.length())).contains(inNumber);
    };

    if (isUndoAvailable()) {
        m_undoneTexts << text();
    }

    m_reformatting = true;
    do {
        QLineEdit::undo();
    } while (isUndoAvailable() && (text().isEmpty() || text() != groupedText() || isCutNumber()));
    m_reformatting = false;
    QLineEdit::deselect();
}

//------------------------------------------------------------------------------
// Name: redoCalculation
// Desc: goes back through the lines that undoCalculation() left
//------------------------------------------------------------------------------
void KCalcInputDisplay::redoCalculation()
{
    const QString target = m_undoneTexts.isEmpty() ? QString() : m_undoneTexts.takeLast();

    m_reformatting = true;
    do {
        QLineEdit::redo();
    } while (isRedoAvailable() && text() != target);
    m_reformatting = false;
    QLineEdit::deselect();
}

//------------------------------------------------------------------------------
// Name: focusInEvent
// Desc: focusIn, if hardOverwrite, display is cleared,
//       then clears overwrite and hardOverwrite flags.
//------------------------------------------------------------------------------
void KCalcInputDisplay::focusInEvent(QFocusEvent *e)
{
    QLineEdit::focusInEvent(e);
    showExpression(QString()); // about to be edited: show what is really there
    slotClearOverwrite();
    clearHasResult();
}

//------------------------------------------------------------------------------
// Name: setNumberBase
// Desc: called by the owner whenever the numeral system changes; digit grouping
//       while typing only makes sense (and is only implemented) for decimal
//------------------------------------------------------------------------------
void KCalcInputDisplay::setNumberBase(int base)
{
    m_numberBase = base;

    const QString before = text();
    regroupDigits();
    if (text() != before) {
        // regroupDigits() splices with its own signals blocked (see there), which is right
        // when it runs from inside a textChanged emission but leaves a change made from here
        // unannounced -- so say it explicitly rather than rely on the caller doing it.
        Q_EMIT textChanged(text());
    }
}

//------------------------------------------------------------------------------
// Name: groupedText
// Desc: the line as regroupDigits() leaves it. Outside base 10 there is nothing to group -- but
//       the separators left over from decimal input must still go, or a base switch would leave
//       them in place and the parser would read the literal as two numbers ("1 234" typed in
//       Dec, then ABCD appended in Hex).
//------------------------------------------------------------------------------
QString KCalcInputDisplay::groupedText() const
{
    return m_numberBase == 10 ? KCalcNumberFormatter::groupDecimalExpression(text()) : KCalcNumberFormatter::stripGrouping(text());
}

//------------------------------------------------------------------------------
// Name: regroupDigits
// Desc: keeps every decimal number literal in the (possibly multi-number)
//       expression grouped by thousands while the user types, using a minimal
//       splice (common prefix/suffix) so undo/redo and the cursor position stay
//       sane instead of resetting the whole line on every keystroke
//------------------------------------------------------------------------------
void KCalcInputDisplay::regroupDigits()
{
    if (m_reformatting) {
        return;
    }

    const QString rawText = text();
    const QString formatted = groupedText();
    if (formatted == rawText) {
        return;
    }

    const int oldCursor = cursorPosition();

    int prefixLen = 0;
    const int minLen = qMin(rawText.length(), formatted.length());
    while (prefixLen < minLen && rawText.at(prefixLen) == formatted.at(prefixLen)) {
        ++prefixLen;
    }

    int suffixLen = 0;
    const int maxSuffix = minLen - prefixLen;
    while (suffixLen < maxSuffix && rawText.at(rawText.length() - 1 - suffixLen) == formatted.at(formatted.length() - 1 - suffixLen)) {
        ++suffixLen;
    }

    const int oldMidStart = prefixLen;
    const int oldMidEnd = rawText.length() - suffixLen;
    const QString replacement = formatted.mid(prefixLen, formatted.length() - suffixLen - prefixLen);

    {
        // The splice must not re-emit textChanged from inside this very slot: the emission
        // that called us carries on to the slots connected after us once we return, and by
        // then text() already holds the regrouped string. Without this, everything downstream
        // (KCalculator::slotInputChanged, i.e. a full parse and evaluation) ran twice per
        // regrouping keystroke, the second time with a stale signal argument. Blocking an
        // emission already under way is not possible, which is exactly what makes this safe.
        const QSignalBlocker blocker(this);
        m_reformatting = true;
        setSelection(oldMidStart, oldMidEnd - oldMidStart);
        insert(replacement);
        m_reformatting = false;
    }

    const int delta = formatted.length() - rawText.length();
    int newCursor;
    if (oldCursor <= oldMidStart) {
        newCursor = oldCursor;
    } else if (oldCursor >= oldMidEnd) {
        newCursor = oldCursor + delta;
    } else {
        newCursor = oldMidStart + replacement.length();
    }
    setCursorPosition(newCursor);
}

#include "moc_kcalc_input_display.cpp"
