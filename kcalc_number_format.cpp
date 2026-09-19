/*
    SPDX-FileCopyrightText: 2025 Marlon Pohl <admin@neo8.de>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "kcalc_number_format.h"

#include "kcalc_settings.h"

#include <QRegularExpression>

const QString KCalcNumberFormatter::InputGroupSeparator = QStringLiteral(" ");
const QString KCalcNumberFormatter::SiGroupSeparator = QStringLiteral("\u202F"); // narrow no-break space

QString KCalcNumberFormatter::displayGroupSeparator()
{
    return QLocale().groupSeparator();
}

// KCalcNumberFormatter
QString KCalcNumberFormatter::formatNumber(const QString &string, const KCalcNumberBase base)
{
    QString formattedNumber = string;
    const bool groupDigits_ = KCalcSettings::groupDigits();
    const bool special = (string.contains(QLatin1String("nan")) || string.contains(QLatin1String("inf")));

    // The decimal mode needs special treatment for two reasons, because: a) it uses KGlobal::locale() to get a localized
    // format and b) it has possible numbers after the decimal place. Neither applies to Binary, Hexadecimal or Octal.

    if ((groupDigits_ || base == NbDecimal) && !special) {
        switch (base) {
        case NbDecimal:
            formattedNumber = formatDecimalNumber(string, groupDigits_);
            break;
        // Only the decimal result follows the locale. A hex or binary number is not a
        // locale-formatted quantity, and "DE,AD,BE,EF" in en_US would be nonsense, so those
        // keep a plain space whatever LC_NUMERIC says.
        case NbBinary:
            formattedNumber = groupDigits(string, KCalcSettings::binaryGrouping(), QStringLiteral(" "));
            break;
        case NbOctal:
            formattedNumber = groupDigits(string, KCalcSettings::octalGrouping(), QStringLiteral(" "));
            break;
        case NbHex:
            formattedNumber = groupDigits(string, KCalcSettings::hexadecimalGrouping(), QStringLiteral(" "));
            break;
        }
    }

    return formattedNumber;
}

QString KCalcNumberFormatter::formatDecimalNumber(QString string, bool explicitGrouping)
{
    QLocale locale;

    string.replace(QLatin1Char('.'), locale.decimalPoint());

    if (explicitGrouping && !(locale.numberOptions() & QLocale::OmitGroupSeparator)) {
        // Science mode alone follows the SI: groups of three on BOTH sides of the decimal
        // marker. It is deliberately all-or-nothing -- grouping the fraction while the
        // integer part still used the locale separator would produce "1,234,567.891 234 567"
        // in en_US, which the SI forbids precisely because it is ambiguous. So the separator
        // below is the SI one for the whole number, not just for the fraction.
        const bool si = KCalcSettings::calculatorMode() == KCalcSettings::EnumCalculatorMode::science;
        const QString separator = si ? SiGroupSeparator : displayGroupSeparator();
        const int groupSize = 3;

        // The fraction is grouped FIRST, left to right: every insertion lands after the
        // decimal marker, so the integer part's indices below stay valid.
        if (si) {
            const int dot = string.indexOf(locale.decimalPoint());
            if (dot >= 0) {
                int end = string.indexOf(QLatin1Char('e'), dot);
                if (end < 0) {
                    end = string.length();
                }
                for (int p = dot + 1 + groupSize; p < end; p += groupSize + separator.length()) {
                    string.insert(p, separator);
                    end += separator.length();
                }
            }
        }

        // find position after last digit
        int pos = string.indexOf(locale.decimalPoint());
        if (pos < 0) {
            // do not group digits after the exponent part
            const int expPos = string.indexOf(QLatin1Char('e'));
            if (expPos > 0) {
                pos = expPos;
            } else {
                pos = string.length();
            }
        }

        // find first digit to not group leading spaces or signs
        int firstDigitPos = 0;
        for (int i = 0, total = string.length(); i < total; ++i) {
            if (string.at(i).isDigit()) {
                firstDigitPos = i;
                break;
            }
        }

        string.reserve(string.length() + (pos - 1) / groupSize);
        while ((pos -= groupSize) > firstDigitPos) {
            string.insert(pos, separator);
        }
    }

    string.replace(QLatin1Char('-'), locale.negativeSign());
    string.replace(QLatin1Char('+'), locale.positiveSign());

    // Digits in unicode is encoded in contiguous range and with the digit zero as the first.
    // To convert digits to other locales,
    // just add the digit value and the leading zero's code point.
    // ref: Unicode15 chapter 4.6 Numeric Value https://www.unicode.org/versions/Unicode15.0.0/ch04.pdf

    // QLocale switched return type of many functions from QChar to QString,
    // because UTF-16 may need surrogate pairs to represent these fields.
    // We only need digits, thus we only need the first QChar with Qt>=6.

    auto zero = locale.zeroDigit().at(0).unicode();

    for (auto &i : string) {
        if (i.isDigit()) {
            i = QChar(zero + i.digitValue());
        }
    }

    return string;
}

QString KCalcNumberFormatter::groupDigits(const QString &displayString, const uint numDigits, const QString &separator)
{
    QString tmpDisplayString;
    const int stringLength = displayString.length();

    for (int i = stringLength; i > 0; i--) {
        if (i % numDigits == 0 && i != stringLength) {
            tmpDisplayString = tmpDisplayString + separator;
        }

        tmpDisplayString = tmpDisplayString + displayString[stringLength - i];
    }

    return tmpDisplayString;
}

// Removes the grouping separators from a free-form expression, leaving the bare literals.
// If rawToText is given, it receives, for every index of the returned string, the index of
// the same character in text (plus one trailing entry for the end position), so that a
// position found in the stripped string can be shown at the right place in the input line.
QString KCalcNumberFormatter::stripGrouping(const QString &text, QList<int> *rawToText)
{
    // A grouping space is recognizable because it always touches a digit without touching a
    // letter: operator spacing (" mod ", " and ", ...) uses a thin space and in any case sits
    // against letters. Matching on one side only -- "strictly between two digits" -- would miss
    // a separator whose left-hand digits have since been deleted ("1 234" minus its "1" leaves
    // " 234"), and such an orphan would then never be cleaned up again.
    static const QRegularExpression groupingSpaceRegex(QStringLiteral("(?<![A-Za-z]) (?=\\d)|(?<=\\d) (?![A-Za-z])"));
    QString raw;
    raw.reserve(text.size());
    if (rawToText) {
        rawToText->clear();
    }
    int lastEnd = 0;
    auto keep = [&](int from, int to) {
        raw += text.mid(from, to - from);
        if (rawToText) {
            for (int i = from; i < to; ++i) {
                rawToText->append(i);
            }
        }
    };
    auto it = groupingSpaceRegex.globalMatch(text);
    while (it.hasNext()) {
        const QRegularExpressionMatch match = it.next();
        keep(lastEnd, match.capturedStart());
        lastEnd = match.capturedEnd();
    }
    keep(lastEnd, text.size());
    if (rawToText) {
        // One past the end, so that an error index pointing after the last character maps too.
        rawToText->append(text.size());
    }
    return raw;
}

// Groups the digits of every plain decimal number literal found in a free-form expression
// (e.g. the input line, which can contain multiple numbers, operators and function names),
// leaving fractional digits, exponent digits, and everything else untouched. Used to keep
// the input line grouped live, mirroring what formatDecimalNumber() does for a single result.
QString KCalcNumberFormatter::groupDecimalExpression(const QString &text)
{
    QString raw = stripGrouping(text);

    if (!KCalcSettings::groupDigits()) {
        return raw;
    }

    static const QRegularExpression digitsRunRegex(QStringLiteral("\\d+"));
    QString result;
    result.reserve(raw.size() + raw.size() / 3);
    int lastEnd = 0;
    auto it = digitsRunRegex.globalMatch(raw);
    while (it.hasNext()) {
        const QRegularExpressionMatch match = it.next();
        const int start = match.capturedStart();
        result += raw.mid(lastEnd, start - lastEnd);

        const QString run = match.captured();
        bool groupable = true;
        if (start > 0) {
            const QChar prev = raw.at(start - 1);
            if (prev == QLatin1Char('.') || prev == QLatin1Char(',')) {
                groupable = false; // fractional part, never grouped
            } else if (prev == QLatin1Char('+') || prev == QLatin1Char('-')) {
                if (start > 1 && (raw.at(start - 2) == QLatin1Char('e') || raw.at(start - 2) == QLatin1Char('E'))) {
                    groupable = false; // signed exponent
                }
            } else if (prev == QLatin1Char('e') || prev == QLatin1Char('E')) {
                groupable = false; // exponent
            }
        }

        result += groupable ? groupDigits(run, 3, InputGroupSeparator) : run;
        lastEnd = match.capturedEnd();
    }
    result += raw.mid(lastEnd);

    return result;
}
