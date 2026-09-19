/*
    SPDX-FileCopyrightText: 2026 Mirilindo
    SPDX-License-Identifier: GPL-2.0-or-later
*/

// End-to-end check of a GROUPED input: the text is grouped exactly as the input line shows it,
// then goes through the same path as KCalculator::commitInput() -- stripGrouping(), parser,
// engine. The expected values were computed independently (exact fractions, not KCalc).
//
// Why it exists: every grouping test used to compare TEXT only, and "12 345.6x3" silently
// evaluated to 12 x 345.6 x 3 = 12 441.6 for days, one of them read as a success.

#include "../kcalc_core.h"
#include "../kcalc_number_format.h"
#include "../kcalc_parser.h"
#include "../kcalc_settings.h"

#include <QQueue>
#include <QStandardPaths>
#include <QTest>

#define QS(s) QStringLiteral(s)

class SmartKCalcGroupedCalcTest : public QObject
{
    Q_OBJECT

private:
    static KNumber evaluate(const QString &input)
    {
        QQueue<KCalcToken> tokens;
        KCalcParser parser;
        CalcEngine core;
        int errorIndex = 0;
        if (parser.stringToTokenQueue(input, 10, tokens, errorIndex) == KCalcParser::ParsingResult::InvalidToken) {
            return KNumber::NaN;
        }
        if (core.calculate(tokens, errorIndex) != 0) {
            return KNumber::NaN;
        }
        return core.getResult();
    }

private Q_SLOTS:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        KCalcSettings::setGroupDigits(true);
        // The engine set up exactly as the application does (kcalc_display.cpp, kcalc.cpp): without
        // FractionalInput, "12345.6789" is read as a float and 12345.6789-12345 shows
        // 0,678900000001, a result the application itself never produces.
        KNumber::setDefaultFloatOutput(true);
        KNumber::setDefaultFractionalInput(true);
        KNumber::setDefaultFloatPrecision(KCalcSettings::precision());
    }

    void testGroupedInputComputes_data()
    {
        QTest::addColumn<QString>("typed");
        QTest::addColumn<QString>("expected");

        QTest::newRow("the capture that exposed the bug") << QS("12345.6×3") << QS("185184/5");
        QTest::newRow("same, with a comma decimal") << QS("12345,6×3") << QS("185184/5");
        QTest::newRow("million plus one") << QS("1234567+1") << QS("1234568");
        QTest::newRow("crossing a group boundary down") << QS("1000000-1") << QS("999999");
        QTest::newRow("two grouped operands") << QS("1234×5678") << QS("7006652");
        QTest::newRow("grouped dividend") << QS("98765÷5") << QS("19753");
        QTest::newRow("fraction stays ungrouped") << QS("1234.5678×2") << QS("6172839/2500");
        QTest::newRow("parentheses") << QS("(1200+3400)×2") << QS("9200");
        QTest::newRow("leading minus") << QS("-1500+2000") << QS("500");
        QTest::newRow("long decimal") << QS("1234567.891+0.109") << QS("1234568");
        QTest::newRow("percentage on a grouped base") << QS("2500+10%") << QS("2750");
        QTest::newRow("percentage discount") << QS("16000-20%") << QS("12800");
        QTest::newRow("chain back to itself") << QS("1234×1000÷1234") << QS("1000");
        QTest::newRow("eighteen digits") << QS("999999999×999999999") << QS("999999998000000001");
        QTest::newRow("grouped on the right") << QS("3×12345") << QS("37035");
        QTest::newRow("grouped divided") << QS("100000÷8") << QS("12500");
        QTest::newRow("only the fraction survives") << QS("12345.6789-12345") << QS("6789/10000");
        QTest::newRow("precedence") << QS("5+1234×2") << QS("2473");
        QTest::newRow("non-integer quotient") << QS("10000÷3") << QS("10000/3");
        QTest::newRow("slash division") << QS("250000/1000") << QS("250");
    }

    void testGroupedInputComputes()
    {
        QFETCH(QString, typed);
        QFETCH(QString, expected);

        const QString shown = KCalcNumberFormatter::groupDecimalExpression(typed);
        const KNumber grouped = evaluate(KCalcNumberFormatter::stripGrouping(shown));
        const KNumber plain = evaluate(typed);

        // 1. What the fork is responsible for: grouping must never change the result, to the bit.
        QVERIFY2(grouped == plain,
                 qPrintable(QS("shown \"%1\" gave %2, typed without grouping gives %3").arg(shown, grouped.toQString(20, -1), plain.toQString(20, -1))));

        // 2. And the result is EXACT: set up like the application, the engine reads decimals as
        // fractions, so there is no rounding to excuse.
        const KNumber want(expected);
        QVERIFY2(grouped == want, qPrintable(QS("shown \"%1\" gave %2, expected %3").arg(shown, grouped.toQString(20, -1), expected)));
    }

    // The cases above only mean something if the input line really is grouped.
    void testTheInputIsReallyGrouped()
    {
        QCOMPARE(KCalcNumberFormatter::groupDecimalExpression(QS("12345.6×3")), QS("12 345.6×3"));
    }
};

QTEST_GUILESS_MAIN(SmartKCalcGroupedCalcTest)

#include "smartkcalc_grouped_calc_test.moc"
