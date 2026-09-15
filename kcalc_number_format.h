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
    // The one separator every base groups with -- decimal (formatDecimalNumber) as well as
    // binary, octal and hex (groupDigits). Kept as a plain, wide space rather than the
    // locale's (often narrow/no-break) group separator: it needs to stay clearly visible,
    // and the input parser already treats a plain space as an ignorable token, so it can be
    // inserted into typed expressions too. Change it here and nowhere else.
    static const QString GroupSeparator;

    static QString formatNumber(const QString &string, KCalcNumberBase base);
    static QString formatDecimalNumber(QString string, bool explicitGrouping);
    static QString groupDigits(const QString &displayString, uint numDigits);
    static QString stripGrouping(const QString &text);
    static QString groupDecimalExpression(const QString &text);

private:
    KCalcNumberFormatter() = default;
    ~KCalcNumberFormatter() = default;
};