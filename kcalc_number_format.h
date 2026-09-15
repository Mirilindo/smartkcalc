/*
    SPDX-FileCopyrightText: 2025 Marlon Pohl <admin@neo8.de>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once
#include <QString>

enum KCalcNumberBase {
    NbBinary = 2,
    NbOctal = 8,
    NbDecimal = 10,
    NbHex = 16,
};

class KCalcNumberFormatter
{
public:
    // TWO separators, because the two places that group have opposite constraints.
    //
    // The RESULT is only ever read, so it follows the locale: LC_NUMERIC says comma in en_US,
    // narrow no-break space in fr_FR, point in de_DE, and that is what a user expects to see.
    // A function rather than a constant, since a QLocale built before the application exists
    // would capture the wrong locale.
    static QString displayGroupSeparator();

    // The INPUT line is parsed back, so its separator has to be one the parser skips, and only
    // two characters qualify: U+0020 and U+2009 (kcalc_parser.cpp, token Stub). The locale's
    // is not usable there -- and not merely inconvenient, actively wrong: the number pattern
    // accepts BOTH "." and "," as the DECIMAL point in every locale ("[.,]"), so grouping
    // 1234 as "1,234" would parse as 1.234, and fr_FR's own U+202F is not skipped either.
    static const QString InputGroupSeparator;

    static QString formatNumber(const QString &string, KCalcNumberBase base);
    static QString formatDecimalNumber(QString string, bool explicitGrouping);
    static QString groupDigits(const QString &displayString, uint numDigits, const QString &separator);
    static QString stripGrouping(const QString &text);
    static QString groupDecimalExpression(const QString &text);

private:
    KCalcNumberFormatter() = default;
    ~KCalcNumberFormatter() = default;
};