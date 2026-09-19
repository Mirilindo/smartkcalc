/*
    SPDX-FileCopyrightText: 2026 mirilindo
    SPDX-License-Identifier: GPL-2.0-or-later

    Regression coverage for what this fork adds on top of KCalc. Every case here stands for a
    bug that was actually shipped and then found by using the application, not for a
    hypothetical one -- which is why each test says which one it guards. They were throwaway
    probes first; a probe that is not a test only catches a bug once.
*/

#include "../kcalc_button.h"
#include "../kcalc_input_display.h"
#include "../kcalc_number_format.h"
#include "../kcalc_settings.h"

#include <QKeyEvent>
#include <QLocale>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>

#define QS(s) QStringLiteral(s)

class SmartKCalcForkTest : public QObject
{
    Q_OBJECT

private:
    // Types a string into the widget the way a keyboard would, rather than through setText():
    // the live regrouping hangs off textChanged, and setText() would not exercise the cursor
    // arithmetic that goes with it.
    static void type(KCalcInputDisplay *w, const QString &text)
    {
        for (const QChar &c : text) {
            QKeyEvent press(QEvent::KeyPress, 0, Qt::NoModifier, QString(c));
            QCoreApplication::sendEvent(w, &press);
        }
    }

private Q_SLOTS:
    void initTestCase()
    {
        // Before the settings singleton exists: without it the test read the user's own
        // ~/.config/smartkcalcrc, and a calculator left in science mode switched the result to
        // SI grouping and failed the locale cases.
        QStandardPaths::setTestModeEnabled(true);
        KCalcSettings::setGroupDigits(true);
    }

    // ---------------------------------------------------------------- input line grouping

    void testInputGrouping_data()
    {
        QTest::addColumn<QString>("typed");
        QTest::addColumn<QString>("expected");

        QTest::newRow("short number is left alone") << QS("123") << QS("123");
        QTest::newRow("thousands") << QS("1234") << QS("1 234");
        QTest::newRow("millions") << QS("1234567") << QS("1 234 567");
        // Decimals and exponents are deliberately not grouped: only the integer part of a
        // literal is, which is what every locale convention does.
        QTest::newRow("fraction untouched") << QS("0.1234567") << QS("0.1234567");
        QTest::newRow("exponent untouched") << QS("2e12345") << QS("2e12345");
        // An expression holds several literals, and each is grouped on its own.
        QTest::newRow("several numbers") << QS("12345+1000000") << QS("12 345+1 000 000");
    }

    void testInputGrouping()
    {
        QFETCH(QString, typed);
        QFETCH(QString, expected);

        KCalcInputDisplay input;
        type(&input, typed);
        QCOMPARE(input.text(), expected);
    }

    // Guards: the separator injected into the input line has to be one the parser skips as a
    // Stub token. Only U+0020 and U+2009 qualify (kcalc_parser.cpp). A locale separator here
    // would be read as a decimal point, since the number pattern accepts "[.,]" everywhere.
    void testInputSeparatorIsParserSafe()
    {
        QCOMPARE(KCalcNumberFormatter::InputGroupSeparator.length(), 1);
        const QChar c = KCalcNumberFormatter::InputGroupSeparator.at(0);
        QVERIFY2(c == QChar(0x0020) || c == QChar(0x2009),
                 "the input separator must be a character kcalc_parser skips, or typed "
                 "expressions stop parsing");
    }

    // Guards the orphan separator: deleting the digits to the left of one used to leave a space
    // that nothing ever cleaned up again, because a separator was recognised as "between two
    // digits" rather than "touching a digit without touching a letter".
    void testOrphanSeparatorIsCleanedUp()
    {
        QCOMPARE(KCalcNumberFormatter::stripGrouping(QS(" 234")), QS("234"));
        QCOMPARE(KCalcNumberFormatter::stripGrouping(QS("1 234")), QS("1234"));
        // ... while operator spacing, which sits against letters, survives untouched.
        QCOMPARE(KCalcNumberFormatter::stripGrouping(QS("12 mod 34")), QS("12 mod 34"));
    }

    // Guards the parse of a grouped input: the parser skips a grouping space but still sees two
    // adjacent numbers, which the engine MULTIPLIES -- "12 345.6x3" came out as 12 441.6 (that
    // is 12 x 345.6 x 3) for as long as the input line was grouped. commitInput() therefore
    // parses the stripped text, and needs the index map to put an error cursor back in place.
    void testStripGroupingMapsIndicesBack()
    {
        QList<int> map;
        const QString raw = KCalcNumberFormatter::stripGrouping(QS("12 345.6\u00D73"), &map);
        QCOMPARE(raw, QS("12345.6\u00D73"));
        QCOMPARE(map.size(), raw.size() + 1);
        QCOMPARE(map.at(1), 1); // "2" does not move
        QCOMPARE(map.at(2), 3); // "3" sits after the removed space
        QCOMPARE(map.last(), 10); // the end maps to the end of the shown text
    }

    // Guards the base switch: the input line is not cleared when the numeral system changes, so
    // decimal grouping left in place made the parser read "1 234ABCD" as two numbers.
    void testBaseSwitchStripsGrouping()
    {
        KCalcInputDisplay input;
        type(&input, QS("1234567"));
        QCOMPARE(input.text(), QS("1 234 567"));

        input.setNumberBase(16);
        QCOMPARE(input.text(), QS("1234567"));

        input.setNumberBase(10);
        QCOMPARE(input.text(), QS("1 234 567"));
    }

    // Guards the double evaluation: the splice used to re-emit textChanged from inside the slot
    // handling it, so everything downstream (a full parse and evaluation) ran twice per
    // regrouping keystroke, the second time with a stale signal argument.
    void testRegroupingEmitsTextChangedOnce()
    {
        KCalcInputDisplay input;
        type(&input, QS("123"));

        QSignalSpy spy(&input, &QLineEdit::textChanged);
        type(&input, QS("4")); // the keystroke that introduces a separator
        QCOMPARE(input.text(), QS("1 234"));
        QCOMPARE(spy.count(), 1);
    }

    // Guards the cursor: the rewrite is a minimal splice precisely so that typing inside an
    // already grouped number leaves the caret where the typing put it.
    void testCursorSurvivesInsertionMidNumber()
    {
        KCalcInputDisplay input;
        type(&input, QS("1234"));
        QCOMPARE(input.text(), QS("1 234"));

        input.setCursorPosition(3); // 1 2|34
        type(&input, QS("9"));
        QCOMPARE(input.text(), QS("12 934"));
        QCOMPARE(input.cursorPosition(), 4); // 12 9|34
    }

    // ---------------------------------------------------------------- result formatting

    // The result is only ever read, so unlike the input line it follows LC_NUMERIC.
    void testDisplayGroupingFollowsLocale_data()
    {
        QTest::addColumn<QLocale>("locale");
        QTest::addColumn<QString>("expected");

        QTest::newRow("en_US") << QLocale(QLocale::English, QLocale::UnitedStates) << QS("1,234,567.891");
        QTest::newRow("de_DE") << QLocale(QLocale::German, QLocale::Germany) << QS("1.234.567,891");
    }

    void testDisplayGroupingFollowsLocale()
    {
        QFETCH(QLocale, locale);
        QFETCH(QString, expected);

        const QLocale previous = QLocale();
        QLocale::setDefault(locale);
        const QString formatted = KCalcNumberFormatter::formatNumber(QS("1234567.891"), NbDecimal);
        QLocale::setDefault(previous);

        QCOMPARE(formatted, expected);
    }

    // A hex number is not a locale-formatted quantity: grouping it with a locale separator
    // would produce "DE,AD,BE,EF" in en_US.
    void testNonDecimalBasesKeepAPlainSpace()
    {
        const QLocale previous = QLocale();
        QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));
        KCalcSettings::setHexadecimalGrouping(2);
        const QString formatted = KCalcNumberFormatter::formatNumber(QS("DEADBEEF"), NbHex);
        QLocale::setDefault(previous);

        QCOMPARE(formatted, QS("DE AD BE EF"));
    }

    // ------------------------------------------------- SI grouping in science mode

    // The fraction is grouped only in science mode, and then on BOTH sides with the SI
    // separator -- never the locale's. Grouping the fraction while the integer part kept the
    // locale separator would render "1,234,567.891 234 567" in en_US, a form the SI forbids
    // precisely because the comma is ambiguous.
    void testScienceModeGroupsTheFractionTheSiWay()
    {
        const QChar si(0x202f); // narrow no-break space
        const QLocale previous = QLocale();
        const auto previousMode = KCalcSettings::calculatorMode();

        QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));
        KCalcSettings::setCalculatorMode(KCalcSettings::EnumCalculatorMode::science);
        const QString formatted = KCalcNumberFormatter::formatNumber(QS("1234567.891234567"), NbDecimal);

        KCalcSettings::setCalculatorMode(previousMode);
        QLocale::setDefault(previous);

        QCOMPARE(formatted, QS("1") + si + QS("234") + si + QS("567.891") + si + QS("234") + si + QS("567"));
    }

    // Every other mode keeps the locale's own grouping, integer part only.
    void testOtherModesLeaveTheFractionAlone()
    {
        const QLocale previous = QLocale();
        const auto previousMode = KCalcSettings::calculatorMode();

        QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));
        KCalcSettings::setCalculatorMode(KCalcSettings::EnumCalculatorMode::simple);
        const QString formatted = KCalcNumberFormatter::formatNumber(QS("1234567.891234567"), NbDecimal);

        KCalcSettings::setCalculatorMode(previousMode);
        QLocale::setDefault(previous);

        QCOMPARE(formatted, QS("1,234,567.891234567"));
    }

    // The exponent is a magnitude, not a quantity: grouping must stop at the 'e'.
    void testScienceGroupingStopsAtTheExponent()
    {
        const QChar si(0x202f);
        const QLocale previous = QLocale();
        const auto previousMode = KCalcSettings::calculatorMode();

        QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));
        KCalcSettings::setCalculatorMode(KCalcSettings::EnumCalculatorMode::science);
        const QString formatted = KCalcNumberFormatter::formatNumber(QS("1.23456789e+42"), NbDecimal);

        KCalcSettings::setCalculatorMode(previousMode);
        QLocale::setDefault(previous);

        QCOMPARE(formatted, QS("1.234") + si + QS("567") + si + QS("89e+42"));
    }

    // ---------------------------------------------------------------- key labels

    // Guards the Ctrl relabelling bug: holding Ctrl swaps a key's label for its shortcut and
    // restores it on release from the NORMAL-mode label. setText() only records that label when
    // it is still empty, and kcalc.ui had already filled it with a literal ".", so the decimal
    // key came back as "." for good in every comma locale.
    void testAccelModeRestoresTheLocaleDecimalSeparator()
    {
        KCalcButton button(nullptr);
        button.setText(QS(".")); // what setupUi() does, from kcalc.ui
        button.addMode(ModeNormal, QS(","), QS("Decimal point")); // what kcalc.cpp must do
        button.setShortcut(QKeySequence(QS(",")));

        button.slotSetAccelDisplayMode(true);
        QCOMPARE(button.text(), QS(","));
        button.slotSetAccelDisplayMode(false);
        QCOMPARE(button.text(), QS(","));
    }

    // Guards the vanishing keys: eleven keys have no shortcut, and swapping their label for an
    // empty string blanked them out entirely while Ctrl was held -- square root among them,
    // which this fork put on the Simple keypad.
    void testAccelModeKeepsTheLabelWhenThereIsNoShortcut()
    {
        KCalcButton button(nullptr);
        button.addMode(ModeNormal, QS("&radic;x"), QS("Square root"));
        QVERIFY(button.shortcut().isEmpty());

        button.slotSetAccelDisplayMode(true);
        QCOMPARE(button.text(), QS("&radic;x"));
        button.slotSetAccelDisplayMode(false);
        QCOMPARE(button.text(), QS("&radic;x"));
    }
};

QTEST_MAIN(SmartKCalcForkTest)

#include "smartkcalc_fork_test.moc"
