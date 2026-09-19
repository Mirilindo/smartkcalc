/*
    SPDX-FileCopyrightText: 2025 Marlon Pohl <admin@neo8.de>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once
#include <QList>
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
    // two characters qualify: U+0020 and U+2009 (kcalc_parser.cpp, token Stub). Skipping is
    // NOT enough on its own, though: "12 345" would still reach the engine as two adjacent
    // numbers, which it multiplies (12 x 345). The input is therefore run through
    // stripGrouping() before it is parsed -- see KCalculator::commitInput(). The locale's
    // is not usable there -- and not merely inconvenient, actively wrong: the number pattern
    // accepts BOTH "." and "," as the DECIMAL point in every locale ("[.,]"), so grouping
    // 1234 as "1,234" would parse as 1.234, and fr_FR's own U+202F is not skipped either.
    static const QString InputGroupSeparator;

    // The SI (BIPM) separator, used for the RESULT in science mode only. The SI groups by
    // three on BOTH sides of the decimal marker and forbids the comma as a thousands
    // separator -- so it cannot be mixed with the locale's own separator, or en_US would
    // render "1,234,567.891 234 567", a form that exists in no standard. In science mode it
    // therefore replaces the locale separator on both sides, which costs nothing in fr_FR
    // (whose separator is already U+202F) and is the whole point in en_US.
    static const QString SiGroupSeparator;

    static QString formatNumber(const QString &string, KCalcNumberBase base);
    static QString formatDecimalNumber(QString string, bool explicitGrouping);
    static QString groupDigits(const QString &displayString, uint numDigits, const QString &separator);
    static QString stripGrouping(const QString &text, QList<int> *rawToText = nullptr);
    static QString groupDecimalExpression(const QString &text);

private:
    KCalcNumberFormatter() = default;
    ~KCalcNumberFormatter() = default;
};