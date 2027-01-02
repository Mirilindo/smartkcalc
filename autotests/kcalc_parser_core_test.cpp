/*
    SPDX-FileCopyrightText: 2023 Gabriel Barrantes <gabriel.barrantes.dev@outlook.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "../kcalc_core.h"
#include "../kcalc_parser.h"

#include <QElapsedTimer>
#include <QQueue>
#include <QTest>

#define QS(s) QStringLiteral(s)

/**
 * The main test class.
 */
class KCalcParserCoreTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();

    void testParserCore_data();
    void testParserCore();

    void testParserCoreNumeralSystem_data();
    void testParserCoreNumeralSystem();

    void testIntegersOnly_data();
    void testIntegersOnly();

    void testHugeNumbers_data();
    void testHugeNumbers();

    void testParserError_data();
    void testParserError();

    void testCalculationError_data();
    void testCalculationError();

    void cleanupTestCase();

private:
    QQueue<KCalcToken> token_Queue_;
    CalcEngine core;
    KCalcParser parser;

    int input_error_index_;
};

void KCalcParserCoreTest::initTestCase()
{
    // load constants into parser
}

void KCalcParserCoreTest::testParserCore_data()
{
    QTest::addColumn<QString>("input");
    QTest::addColumn<int>("base");
    QTest::addColumn<QString>("expectedResult");

    // Simple operations //
    QTest::newRow("addition test") << QS("1+2") << 10 << QS("3");
    QTest::newRow("subtaction test") << QS("7-2") << 10 << QS("5");
    QTest::newRow("multiplication test 1") << QS("50*2") << 10 << QS("100");
    QTest::newRow("multiplication test 2") << QS("50×2") << 10 << QS("100");
    QTest::newRow("division test") << QS("50÷12") << 10 << QS("25/6");
    QTest::newRow("div test using slash") << QS("1/2") << 10 << QS("1/2");

    QTest::newRow("percentage test 1") << QS("50%") << 10 << QS("1/2");
    QTest::newRow("percentage test 2") << QS("50%+10") << 10 << QS("21/2");
    QTest::newRow("percentage test 2") << QS("50%+10+10") << 10 << QS("41/2");
    QTest::newRow("percentage test 3") << QS("10+50%") << 10 << QS("15");
    QTest::newRow("percentage test 4") << QS("10-50%") << 10 << QS("5");
    QTest::newRow("percentage test 5") << QS("10+20%") << 10 << QS("12");
    QTest::newRow("percentage test 7") << QS("1600-20%") << 10 << QS("1280");
    QTest::newRow("percentage test 8") << QS("10+10+5%") << 10 << QS("21");
    QTest::newRow("percentage test 9") << QS("10+10+10+5%") << 10 << QS("63/2");
    QTest::newRow("percentage test 10") << QS("1985-19.2%") << 10 << QS("1603.88");
    QTest::newRow("percentage test 11") << QS("sin(90)√(4)+50%") << 10 << QS("3");
    QTest::newRow("percentage test 12") << QS("1+sin(90)√(4)-50%") << 10 << QS("3/2");
    QTest::newRow("percentage test 13") << QS("1+sin(90)√(4)+50%") << 10 << QS("9/2");
    QTest::newRow("percentage test 14") << QS("10×50%") << 10 << QS("5");
    QTest::newRow("percentage test 15") << QS("10÷50%") << 10 << QS("20");
    QTest::newRow("percentage test 16") << QS("10+100%+10") << 10 << QS("30");
    QTest::newRow("percentage test 17") << QS("10+100%-10") << 10 << QS("10");
    QTest::newRow("percentage test 18") << QS("11+10+100%-10") << 10 << QS("32");
    QTest::newRow("percentage test 19") << QS("(50%)") << 10 << QS("1/2");
    QTest::newRow("percentage test 20") << QS("(7%") << 10 << QS("7/100");
    // A sign in front is not a subtraction from 0: these were 50% less than 0, so 0.
    QTest::newRow("percentage, minus") << QS("-50%") << 10 << QS("-1/2");
    QTest::newRow("percentage, plus") << QS("+50%") << 10 << QS("1/2");
    QTest::newRow("percentage, minus, times") << QS("-50%×200") << 10 << QS("-100");
    QTest::newRow("percentage, minus, twice") << QS("-10%-10%") << 10 << QS("-9/100");
    QTest::newRow("percentage, minus, in parentheses") << QS("10+(-50%)") << 10 << QS("19/2");
    QTest::newRow("percentage, minus, of parentheses") << QS("-(20+30)%") << 10 << QS("-1/2");
    QTest::newRow("percentage, minus, in a function") << QS("√(-25%×-1)") << 10 << QS("1/2");
    // These do add to a number, or subtract from it.
    QTest::newRow("percentage of a negative number") << QS("-200+10%") << 10 << QS("-220");
    QTest::newRow("percentage of 0") << QS("0-50%") << 10 << QS("0");
    QTest::newRow("percentage of a sum of 0") << QS("-5+5+50%") << 10 << QS("0");
    // The percentage is of what comes before it in the same parentheses: 8-25% is 6 here too.
    QTest::newRow("percentage, minus parentheses") << QS("10-(8-25%)") << 10 << QS("4");
    QTest::newRow("percentage, minus parentheses, plus") << QS("100-(50+10%)") << 10 << QS("45");
    QTest::newRow("percentage, minus parentheses, not closed") << QS("10-(8-25%") << 10 << QS("4");
    QTest::newRow("percentage, minus parentheses, sum") << QS("10-(6+2-25%)") << 10 << QS("4");
    QTest::newRow("percentage, minus parentheses, twice") << QS("10-(8-25%-50%)") << 10 << QS("7");
    QTest::newRow("percentage, minus parentheses, negative") << QS("10-(-8-25%)") << 10 << QS("16");
    QTest::newRow("percentage, sign and parentheses") << QS("-(200+10%)") << 10 << QS("-220");
    QTest::newRow("percentage, plus parentheses") << QS("10+(200+10%)") << 10 << QS("230");
    QTest::newRow("percentage, times parentheses, more") << QS("2×(8-25%-1)") << 10 << QS("10");
    QTest::newRow("percentage, parentheses in parentheses") << QS("5-(3-(8-25%))") << 10 << QS("8");
    QTest::newRow("percentage of parentheses") << QS("20-(8-25%)%") << 10 << QS("94/5");
    QTest::newRow("percentage, in a root") << QS("5×√(100-19%)×2") << 10 << QS("90");
    QTest::newRow("percentage, after OR") << QS("3|8-25%") << 10 << QS("7");

    QTest::newRow("inverse test 1") << QS("10⁻¹") << 10 << QS("1/10");
    QTest::newRow("inverse test 2") << QS("10⁻¹⁻¹") << 10 << QS("10");
    QTest::newRow("sqrt test 2") << QS("√5") << 10 << QS("2.2360679775");
    QTest::newRow("sqrt test 2") << QS("∛5") << 10 << QS("1.70997594668");
    QTest::newRow("square test 1") << QS("2.2360679775²") << 10 << QS("5");
    QTest::newRow("square test 2") << QS("2.2360679775²²") << 10 << QS("25");
    QTest::newRow("power test 1") << QS("5^5") << 10 << QS("3125");
    QTest::newRow("power test 2") << QS("2^2^2") << 10 << QS("16");
    // Chained powers go from the top down, as in 2^3²; see https://bugs.kde.org/show_bug.cgi?id=522216.
    QTest::newRow("chained powers") << QS("2^3^2") << 10 << QS("512");
    QTest::newRow("chained powers, square") << QS("2^3²") << 10 << QS("512");
    QTest::newRow("chained powers, square inside") << QS("2^3²^2") << 10 << QS("2.41785163923e+24"); // 2^81
    QTest::newRow("chained powers, four") << QS("2^2^2^2") << 10 << QS("65536");
    QTest::newRow("chained powers, sum") << QS("1+2^3^2+1") << 10 << QS("514");
    QTest::newRow("chained powers, product") << QS("3×2^3^2÷2") << 10 << QS("768");
    QTest::newRow("chained powers, minus") << QS("1-2^3^2-1") << 10 << QS("-512");
    QTest::newRow("chained powers, negative") << QS("-2^3^2") << 10 << QS("-512");
    QTest::newRow("chained powers, negative exponent") << QS("2^-3^2") << 10 << QS("1/512");
    QTest::newRow("chained powers, negative in parentheses") << QS("2^(-3)^2") << 10 << QS("512");
    QTest::newRow("chained powers, parentheses first") << QS("(2^3)^2") << 10 << QS("64");
    QTest::newRow("chained powers, parentheses last") << QS("2^(3^2)") << 10 << QS("512");
    QTest::newRow("chained powers, root sign") << QS("√(16)^2^3") << 10 << QS("65536");
    QTest::newRow("power of a root") << QS("27⌄3^2") << 10 << QS("9");
    QTest::newRow("root of a power") << QS("2^27⌄3") << 10 << QS("512");
    QTest::newRow("sin test") << QS("sin(90)") << 10 << QS("1");
    QTest::newRow("sin test2") << QS("sin(45)") << 10 << QS("0.707106781187");
    QTest::newRow("cos test") << QS("cos(90)") << 10 << QS("0");
    QTest::newRow("tan test") << QS("tan(45)") << 10 << QS("1");
    QTest::newRow("asin test") << QS("asin(0.707106781187)") << 10 << QS("45");
    QTest::newRow("asin test") << QS("asin(1)") << 10 << QS("90");
    QTest::newRow("acos test") << QS("acos(0)") << 10 << QS("90");
    QTest::newRow("atan test") << QS("atan(1)") << 10 << QS("45");

    QTest::newRow("sinh test 1") << QS("sinh(1)") << 10 << QS("1.17520119364");
    QTest::newRow("cosh test 1") << QS("cosh(1)") << 10 << QS("1.54308063482");
    QTest::newRow("tanh test 1") << QS("tanh(2000.90645)") << 10 << QS("1");
    QTest::newRow("tanh test 2") << QS("tanh(0.5)") << 10 << QS("0.46211715726");
    QTest::newRow("asinh test 1") << QS("asinh(1.17520119364)") << 10 << QS("0.999999999998");
    QTest::newRow("acosh test 2") << QS("acosh(1.54308063481)") << 10 << QS("0.999999999996");
    QTest::newRow("atanh test 3") << QS("atanh(0.46211715726)") << 10 << QS("0.5");

    QTest::newRow("ln test 1") << QS("ln(2.71)") << 10 << QS("0.996948634892");
    QTest::newRow("ln test 2") << QS("ln(2.718281828460)") << 10 << QS("1");
    QTest::newRow("log test 1") << QS("log(10)") << 10 << QS("1");
    QTest::newRow("log test 2") << QS("log(100)") << 10 << QS("2");
    QTest::newRow("log test 3") << QS("log(1000)") << 10 << QS("3");

    QTest::newRow("exp test") << QS("exp(1)") << 10 << QS("2.71828182846");
    // An odd root of a negative number was only real when it was exact.
    QTest::newRow("odd root") << QS("(-26)⌄3") << 10 << QS("-2.96249606841");
    QTest::newRow("odd root, exact") << QS("(-27)⌄3") << 10 << QS("-3");
    QTest::newRow("odd root, decimals") << QS("(-2.5)⌄5") << 10 << QS("-1.20112443398");
    QTest::newRow("odd root, negative") << QS("(-26)⌄-3") << 10 << QS("-0.33755319059");
    QTest::newRow("odd root, positive number") << QS("26⌄3") << 10 << QS("2.96249606841");
    QTest::newRow("even root") << QS("(-4)⌄2") << 10 << QS("2i");
    QTest::newRow("fractional root") << QS("(-4)⌄0.5") << 10 << QS("16");
    QTest::newRow("power, not a root") << QS("(-26)^(1÷3)") << 10 << QS("1.4812480342+2.56559685385i");
    // The gamma function of an integer is a factorial, so it is exact.
    QTest::newRow("gamma, modulo") << QS("Γ(29)mod82") << 10 << QS("48");
    QTest::newRow("gamma, modulo, larger") << QS("Γ(47)mod77") << 10 << QS("0");
    QTest::newRow("gamma, last digits") << QS("Γ(40)-39!+1") << 10 << QS("1");
    QTest::newRow("gamma, one") << QS("Γ(1)") << 10 << QS("1");
    QTest::newRow("gamma, decimals") << QS("Γ(0.5)") << 10 << QS("1.77245385091");
    QTest::newRow("gamma, negative decimals") << QS("Γ(-1.5)") << 10 << QS("2.36327180121");
    // A very small complex number froze the window: as many digits as its exponent were used.
    QTest::newRow("small complex, sine") << QS("sin((3+4i)*1e-99999)") << 10 << QS("5.23598775598e-100001+6.98131700798e-100001i");
    QTest::newRow("small complex, cosine") << QS("cos((3+4i)*1e-99999)") << 10 << QS("1-3.65540903744e-200001i");
    QTest::newRow("small complex, tangent") << QS("tan((3+4i)*1e-99999)") << 10 << QS("5.23598775598e-100001+6.98131700798e-100001i");
    QTest::newRow("small complex, arc sine") << QS("asin((3+4i)*1e-99999)") << 10 << QS("1.71887338539e-99997+2.29183118052e-99997i");
    QTest::newRow("small complex, arc tangent") << QS("atan((3+4i)*1e-99999)") << 10 << QS("1.71887338539e-99997+2.29183118052e-99997i");
    QTest::newRow("small complex, sinh") << QS("sinh((3+4i)*1e-99999)") << 10 << QS("3e-99999+4e-99999i");
    QTest::newRow("small complex, cosh") << QS("cosh((3+4i)*1e-99999)") << 10 << QS("1+1.2e-199997i");
    QTest::newRow("small complex, tanh") << QS("tanh((3+4i)*1e-99999)") << 10 << QS("3e-99999+4e-99999i");
    QTest::newRow("small complex, asinh") << QS("asinh((3+4i)*1e-99999)") << 10 << QS("3e-99999+4e-99999i");
    QTest::newRow("small complex, atanh") << QS("atanh((3+4i)*1e-99999)") << 10 << QS("3e-99999+4e-99999i");
    QTest::newRow("small complex, exp") << QS("exp((3+4i)*1e-99999)") << 10 << QS("1+4e-99999i");
    QTest::newRow("small complex, power") << QS("2^((3+4i)*1e-99999)") << 10 << QS("1+2.77258872224e-99999i");
    QTest::newRow("small complex, power of 0") << QS("0^((3+4i)*1e-99999)") << 10 << QS("0");
    QTest::newRow("complex, not that small") << QS("sin((3+4i)*1e-3)") << 10 << QS("5.23598776635e-05+6.98131700408e-05i");
    QTest::newRow("complex, one small part") << QS("sin(2+1e-999*i)") << 10 << QS("0.0348994967025+1.74426604457e-1001i");
    QTest::newRow("exp10 test") << QS("5⏨2") << 10 << QS("500");
    // What follows is part of the exponent, as it is with 10^ and exp(.
    QTest::newRow("exp10, square") << QS("⏨3²") << 10 << QS("1000000000");
    QTest::newRow("exp10, factorial") << QS("⏨3!") << 10 << QS("1000000");
    QTest::newRow("exp10, power") << QS("⏨3^2") << 10 << QS("1000000000");
    QTest::newRow("exp10, number before") << QS("3⏨2²") << 10 << QS("30000");
    QTest::newRow("exp10, negative") << QS("5⏨-2") << 10 << QS("1/20");
    QTest::newRow("exp10, division") << QS("1÷2⏨3+1") << 10 << QS("501");
    QTest::newRow("exp10, in a power") << QS("2^⏨1") << 10 << QS("1024");
    // the root took the 10 alone: 5⌄⏨2 was (5⌄10)²
    QTest::newRow("exp10, root") << QS("1024⌄⏨1") << 10 << QS("2");
    QTest::newRow("exp10, root, square") << QS("(2^81)⌄⏨0²") << 10 << QS("2.41785163923e+24");
    QTest::newRow("exp10, root of 100") << QS("5⌄⏨2") << 10 << QS("1.01622459127");
    QTest::newRow("exp10, negative root") << QS("5⌄-⏨2") << 10 << QS("0.984034443363");
    QTest::newRow("exp10, root with a square") << QS("5⌄⏨2²") << 10 << QS("1.00016095674");
    QTest::newRow("exp10, between two roots") << QS("5⌄⏨2⌄3") << 10 << QS("1.00537920931");
    QTest::newRow("exp10, powers from the top") << QS("2^⏨1^2") << 10 << QS("1024");
    QTest::newRow("exp10, function") << QS("log⏨3") << 10 << QS("3");
    QTest::newRow("exp10, function, sign") << QS("log⏨-3") << 10 << QS("-3");
    QTest::newRow("exp10, function, sign before") << QS("atan-⏨0") << 10 << QS("-45");
    QTest::newRow("exp10, twice") << QS("⏨⏨1") << 10 << QS("10000000000");

    QTest::newRow("- test 1") << QS("-590") << 10 << QS("-590");
    QTest::newRow("- test 2") << QS("-1cos(45)") << 10 << QS("-0.707106781187");
    QTest::newRow("- test 3") << QS("-cos(45)") << 10 << QS("-0.707106781187");
    QTest::newRow("- test 4") << QS("-20-cos(45)") << 10 << QS("-20.7071067812");
    QTest::newRow("- test 5") << QS("-1×-1") << 10 << QS("1");
    QTest::newRow("- test 6") << QS("-1÷-1") << 10 << QS("1");
    QTest::newRow("- test 7") << QS("-7 mod 5") << 10 << QS("-2");
    QTest::newRow("- test 8") << QS("5×--5") << 10 << QS("25");
    QTest::newRow("- test 9") << QS("5×---5") << 10 << QS("-25");
    QTest::newRow("- test 10") << QS("7 mod -5") << 10 << QS("2");
    QTest::newRow("-- test 1") << QS("--5") << 10 << QS("5");
    QTest::newRow("-- test 2") << QS("--5+6") << 10 << QS("11");
    QTest::newRow("-- test 3") << QS("--4--9+100") << 10 << QS("113");
    QTest::newRow("-- test 4") << QS("--4--9-100") << 10 << QS("-87");
    QTest::newRow("-- test 5") << QS("--4--9×100") << 10 << QS("904");
    QTest::newRow("-- test 6") << QS("--4×45--9×100") << 10 << QS("1080");
    QTest::newRow("-- test 7") << QS("--4×45--9×100") << 10 << QS("1080");

    QTest::newRow("+ test 1") << QS("+7") << 10 << QS("7");
    QTest::newRow("++ test 1") << QS("++7") << 10 << QS("7");
    QTest::newRow("+++ test 1") << QS("+++7") << 10 << QS("7");
    QTest::newRow("+++ test 2") << QS("+++7-7²") << 10 << QS("-42");
    QTest::newRow("+++ test 3") << QS("+++7--7²") << 10 << QS("56");
    QTest::newRow("+ test 2") << QS("+7--1") << 10 << QS("8");
    QTest::newRow("+ test 3") << QS("+7--20") << 10 << QS("27");
    QTest::newRow("+ test 4") << QS("+7-20") << 10 << QS("-13");
    QTest::newRow("+ test 5") << QS("+7-20+30") << 10 << QS("17");
    QTest::newRow("+ test 6") << QS("+7----1") << 10 << QS("8");

    QTest::newRow("order test 1") << QS("(-58) >> 2") << 10 << QS("-15");
    QTest::newRow("order test 2") << QS("-58 >> 2") << 10 << QS("-15");
    QTest::newRow("order test 3") << QS("58 >> 2") << 10 << QS("14");
    QTest::newRow("order test 4") << QS("-1&2") << 10 << QS("2");
    QTest::newRow("order test 5") << QS("-7 div 2") << 10 << QS("-3");
    QTest::newRow("order test 6") << QS("-42 mod 256") << 10 << QS("-42");
    QTest::newRow("order test 7") << QS("- 5 nCm  4") << 10 << QS("-5");
    QTest::newRow("order test 8") << QS("(- 5) nCm  4") << 10 << QS("70");
    QTest::newRow("order test 9") << QS("- (5 nCm 4)") << 10 << QS("-5");
    QTest::newRow("order test 10") << QS("-2*2⊕4") << 10 << QS("-8");
    // nCm goes before × and ÷, as in KCalc until 2024: 10 nCm 3 ÷ 5 nCm 2 was ((10 nCm 3) ÷ 5) nCm 2.
    QTest::newRow("nCm after ÷") << QS("10 nCm 3÷5 nCm 2") << 10 << QS("12");
    QTest::newRow("nCm after ÷, n would be a fraction") << QS("6÷4 nCm 2") << 10 << QS("1");
    QTest::newRow("nCm after ×") << QS("3×5 nCm 2") << 10 << QS("30");
    QTest::newRow("nCm after mod") << QS("10 mod 3 nCm 2") << 10 << QS("1");
    QTest::newRow("nCm after div") << QS("20 div 3 nCm 2") << 10 << QS("6");
    QTest::newRow("nCm before ×") << QS("5 nCm 2×3") << 10 << QS("30");
    QTest::newRow("nCm after nCm") << QS("5 nCm 2 nCm 3") << 10 << QS("120");
    QTest::newRow("nCm before a power") << QS("5 nCm 2^2") << 10 << QS("5");
    QTest::newRow("nCm after a power") << QS("2^3 nCm 2") << 10 << QS("28");
    QTest::newRow("nCm after -") << QS("1-5 nCm 2") << 10 << QS("-9");

    QTest::newRow("0b test 1") << QS("0b010") << 10 << QS("2");
    QTest::newRow("0b test 2") << QS("0b111") << 10 << QS("7");
    QTest::newRow("0o (octal) test 1") << QS("0o777") << 10 << QS("511");
    QTest::newRow("0o (octal) test 2") << QS("0o11") << 10 << QS("9");
    QTest::newRow("0o (octal) 22 digits") << QS("0o1000000000000000000000-0x7FFFFFFFFFFFFFF8") << 10 << QS("8");
    QTest::newRow("0o (octal) 64 bits") << QS("0o1777777777777777777777-0xFFFFFFFFFFFFFFF0") << 10 << QS("15");
    QTest::newRow("base 8, 22 digits") << QS("1000000000000000000000-777777777777777777775") << 8 << QS("3");
    QTest::newRow("base 8, 64 bits") << QS("1777777777777777777777-1777777777777777777775") << 8 << QS("2");
    QTest::newRow("0x test 1") << QS("0x0aA") << 10 << QS("170");
    QTest::newRow("0x test 2") << QS("0xff") << 10 << QS("255");
    QTest::newRow("0x test 2") << QS("0xFF") << 10 << QS("255");
    QTest::newRow("0x test 2") << QS("0x0000000F") << 10 << QS("15");

    QTest::newRow("& test 1") << QS("0b10 & 0b100") << 10 << QS("0");
    QTest::newRow("& test 2") << QS("0b10 & 0b11 & 0b110") << 10 << QS("2");
    QTest::newRow("| test 1") << QS("0b10 | 0b1") << 10 << QS("3");
    // Without spaces, | was read as the e of an exponent.
    QTest::newRow("| test 2") << QS("6|1") << 10 << QS("7");
    QTest::newRow("| test 3") << QS("6|-1") << 10 << QS("-1");
    QTest::newRow("exponent, small e") << QS("6e1") << 10 << QS("60");
    QTest::newRow("exponent, capital E") << QS("6E1") << 10 << QS("60");
    QTest::newRow("~ test 1") << QS("~~0b10") << 10 << QS("2");
    QTest::newRow("~ test 2") << QS("~245") << 10 << QS("-246");
    QTest::newRow("~ test 3") << QS("~0") << 10 << QS("-1");
    QTest::newRow("~ test 4") << QS("~(0-246)") << 10 << QS("245");
    QTest::newRow("~ test 5") << QS("~5+6") << 10 << QS("0");
    QTest::newRow("~ test 6") << QS("~F5 >> 3C") << 16 << QS("15"); // no sign outside decimal
    // A power or a root applies to the 50%, which is then 1/2: it was ignored.
    QTest::newRow("percentage, square") << QS("100+50%²") << 10 << QS("401/4");
    QTest::newRow("percentage, square, other number") << QS("200+50%²") << 10 << QS("801/4");
    QTest::newRow("percentage, minus, square") << QS("100-50%²") << 10 << QS("399/4");
    QTest::newRow("percentage, cube") << QS("100+50%³") << 10 << QS("801/8");
    QTest::newRow("percentage, power") << QS("100+50%^2") << 10 << QS("401/4");
    QTest::newRow("percentage, reciprocal") << QS("100+50%⁻¹") << 10 << QS("102");
    QTest::newRow("percentage, root") << QS("100+25%⌄2") << 10 << QS("201/2");
    QTest::newRow("percentage, square, in parentheses") << QS("2×(100+50%²)") << 10 << QS("401/2");
    QTest::newRow("percentage, square, then percentage") << QS("100+50%²+10%") << 10 << QS("4411/40");
    QTest::newRow("percentage, multiplication") << QS("100+50%×2") << 10 << QS("200");
    QTest::newRow("percentage, modulo") << QS("100+50% mod 7") << 10 << QS("101");
    QTest::newRow("percentage, twice") << QS("100+50%%") << 10 << QS("201/2");
    QTest::newRow("percentage, square of the parentheses") << QS("(100+50%)²") << 10 << QS("22500");
    // The sign belongs to the next number only: 8&-4+4 was 8&-(4+4).
    QTest::newRow("sign after and") << QS("8&-4+4") << 10 << QS("0");
    QTest::newRow("sign after or") << QS("8|-4+4") << 10 << QS("8");
    QTest::newRow("sign after xor") << QS("8⊕-4+4") << 10 << QS("8");
    QTest::newRow("sign after <<") << QS("1<<-1+3") << 10 << QS("4");
    QTest::newRow("sign after >>") << QS("16>>-1+3") << 10 << QS("4");
    QTest::newRow("sign after and, minus") << QS("7&-4-4") << 10 << QS("0");
    QTest::newRow("sign after and, twice") << QS("8&--4+4") << 10 << QS("8");
    QTest::newRow("sign after and, product") << QS("15&-4×2+3") << 10 << QS("11");
    QTest::newRow("sign after and, square") << QS("15&-3²+2") << 10 << QS("9");
    QTest::newRow("sign after and, next operator") << QS("8&-4+4|1") << 10 << QS("1");
    QTest::newRow("sign after and, percentage") << QS("15&-400%+9") << 10 << QS("5");
    QTest::newRow("sign after and, in parentheses") << QS("(8&-4+4)+1") << 10 << QS("1");
    QTest::newRow("sign after and, hexadecimal") << QS("FF&-1+1") << 16 << QS("0");
    QTest::newRow("<< test 1") << QS("0b10<<1") << 10 << QS("4");
    QTest::newRow(">> test 1") << QS("0b10>>1") << 10 << QS("1");

    QTest::newRow("mod test 1") << QS("15 mod 10") << 10 << QS("5");
    QTest::newRow("mod test 2") << QS("100 mod 101 mod 90 mod 8") << 10 << QS("2");
    QTest::newRow("mod test 3") << QS("5.5 mod 2") << 10 << QS("1.5");
    QTest::newRow("mod test 4") << QS("7 mod 2.5") << 10 << QS("2");
    QTest::newRow("div test 1") << QS("15 div 10") << 10 << QS("1");
    QTest::newRow("div test 2") << QS("25 div 10") << 10 << QS("2");
    QTest::newRow("factorial test 1") << QS("5!") << 10 << QS("120");

    QTest::newRow("0x test 1") << QS("0xA+10") << 10 << QS("20");
    QTest::newRow("0b test 1") << QS("0b100+1") << 10 << QS("5");
    QTest::newRow("0o test 1") << QS("0o10+8") << 10 << QS("16");

    QTest::newRow("base test 1") << QS("0xFF & 0b1111 & 0o7") << 10 << QS("7");
    QTest::newRow("base test 2") << QS("0xFF & 0b1111 & 0o7") << 2 << QS("7");
    QTest::newRow("base test 3") << QS("0xFF & 0b1111 & 0o7") << 8 << QS("7");
    QTest::newRow("base test 4") << QS("0xFF & 0b1111 & 0o7") << 16 << QS("7");
    QTest::newRow("base test 5") << QS("010+10") << 2 << QS("4");
    QTest::newRow("base test 6") << QS("010+10") << 16 << QS("32");
    QTest::newRow("base test 7") << QS("010+10") << 8 << QS("16");
    QTest::newRow("base test 8") << QS("010+10") << 10 << QS("20");
    // parenthesis input
    QTest::newRow("parenthesis test 1") << QS("(√5)²") << 10 << QS("5");
    QTest::newRow("parenthesis test 2") << QS("(1+3)") << 10 << QS("4");
    QTest::newRow("parenthesis test 3") << QS("(1+3)²") << 10 << QS("16");
    QTest::newRow("parenthesis test 4") << QS("5×(1+3)") << 10 << QS("20");
    QTest::newRow("parenthesis test 5") << QS("5×(1+3)+2") << 10 << QS("22");
    QTest::newRow("parenthesis test 6") << QS("5×(1+3)-2") << 10 << QS("18");
    QTest::newRow("parenthesis test 7") << QS("2(5×(1+3)-2)") << 10 << QS("36");
    QTest::newRow("parenthesis test 8") << QS("5×(1+3)²") << 10 << QS("80");
    QTest::newRow("parenthesis test 9") << QS("cos(1+2+87)") << 10 << QS("0");
    QTest::newRow("parenthesis test 10") << QS("(1)(2)(3)") << 10 << QS("6");
    QTest::newRow("parenthesis test 11") << QS("(((((-1)))))") << 10 << QS("-1");
    QTest::newRow("parenthesis test 12") << QS("(((((-1)))))+2") << 10 << QS("1");
    QTest::newRow("parenthesis test 13") << QS("√(1+2+3!+91)") << 10 << QS("10");
    QTest::newRow("parenthesis test 14") << QS("sin(sin(sin(sin(0))))") << 10 << QS("0");
    QTest::newRow("parenthesis test 15") << QS("ln(exp(1))") << 10 << QS("1");
    QTest::newRow("parenthesis test 16") << QS("ln(exp(100.45))") << 10 << QS("100.45");
    // complex numbers related tests
    QTest::newRow("1+i") << QS("1+i") << 10 << QS("1+i");
    QTest::newRow("1+i+1") << QS("1+i+1") << 10 << QS("2+i");
    QTest::newRow("5*i") << QS("5*i") << 10 << QS("5i");
    QTest::newRow("i*i") << QS("i*i") << 10 << QS("-1");
    QTest::newRow("(1+i)(2+3i)") << QS("(1+i)(2+3i)") << 10 << QS("-1+5i");
    QTest::newRow("√(-1)") << QS("√(-1)") << 10 << QS("i");
    QTest::newRow("1+i+1+i") << QS("1+i+1+i") << 10 << QS("2+2i");
    QTest::newRow("arg(i)") << QS("arg(i)") << 10 << QS("90");
    QTest::newRow("arg(-i)") << QS("arg(-i)") << 10 << QS("-90");
    QTest::newRow("re(1+5i)") << QS("re(1+5i)") << 10 << QS("1");
    QTest::newRow("img(1+5i)") << QS("im(1+5i)") << 10 << QS("5");
    QTest::newRow("conj(1+5i)") << QS("conj(1+5i)") << 10 << QS("1-5i");
    QTest::newRow("5.555i+i") << QS("5.555i+i") << 10 << QS("6.555i");
    // complex polar
    QTest::newRow("1∠(90)") << QS("1∠(90)") << 10 << QS("i");
    QTest::newRow("1∠(180)") << QS("1∠(180)") << 10 << QS("-1");
    QTest::newRow("1∠(45)") << QS("1∠(45)") << 10 << QS("0.707106781187+0.707106781187i");
    QTest::newRow("1∠(90)*1∠(-90)") << QS("1∠(90)*1∠(-90)") << 10 << QS("1");
    QTest::newRow("arg(1∠(45))") << QS("arg(1∠(45))") << 10 << QS("45");
    QTest::newRow("-5∠(180)") << QS("-5∠(180)") << 10 << QS("5");
    // random input test (these are inputs that generated errors on production
    // or variations of those )
    QTest::newRow("Minus (-) second to last test 1") << QS("8-3*2+1") << 10 << QS("3");
    QTest::newRow("Minus (-) second to last test 2") << QS("8-3*2-1") << 10 << QS("1");
    QTest::newRow("Minus (-) second to last test 3") << QS("8-(3*2)+1") << 10 << QS("3");
    QTest::newRow("Minus (-) second to last test 4") << QS("8-(3*2+1)+1") << 10 << QS("2");
    QTest::newRow("Minus (-) second to last test 5") << QS("8-3*2-1") << 10 << QS("1");
    QTest::newRow("Minus (-) second to last test 6") << QS("8-6-1") << 10 << QS("1");
    QTest::newRow("Minus (-) second to last test 7") << QS("10-1-1-1-1-1-1") << 10 << QS("4");
    QTest::newRow("Minus (-) second to last test 8") << QS("-10-1-1-1-1-1-1") << 10 << QS("-16");
    QTest::newRow("Minus (-) second to last test 9") << QS("--10-1+1-1+1-1+1") << 10 << QS("10");
    QTest::newRow("Minus (-) second to last test 10") << QS("--10-1+1-1+1-1+1/5") << 10 << QS("46/5");
    QTest::newRow("Minus (-) second to last test 11") << QS("8 - 7 mod 2 +1") << 10 << QS("8");
    QTest::newRow("Minus (-) second to last test 12") << QS("8-sin(90)-1") << 10 << QS("6");
    QTest::newRow("Minus (-) second to last test 13") << QS("8-sin(90)+1") << 10 << QS("8");
    QTest::newRow("Minus (-) second to last test 14") << QS("8-cos(0)sin(90)-1") << 10 << QS("6");
    QTest::newRow("Minus (-) second to last test 15") << QS("8-cos(0)sin(90)+1") << 10 << QS("8");
    QTest::newRow("Minus (-) second to last test 16") << QS("8-cos(90)sin(90)+1") << 10 << QS("9");
    QTest::newRow("Minus (-) second to last test 17") << QS("8-√4+1") << 10 << QS("7");
    QTest::newRow("Minus (-) second to last test 18") << QS("8-√4-1") << 10 << QS("5");

    QTest::newRow("Combined binary opearators test 1") << QS("5×3^3+2") << 10 << QS("137");
    QTest::newRow("Combined binary opearators test 2") << QS("5×3^3+2×3^2") << 10 << QS("153");
    QTest::newRow("Combined binary opearators test 3") << QS("7×4^5+5×3^4") << 10 << QS("7573");

    QTest::newRow("Decimal without leading zero test 1") << QS(".5+.5") << 10 << QS("1");
    QTest::newRow("Decimal without leading zero test 2") << QS(".5+5") << 10 << QS("5.5");
    QTest::newRow("Decimal without leading zero test 3") << QS("5.5+0.5") << 10 << QS("6");
    QTest::newRow("Decimal without leading zero test 4") << QS(".1") << 10 << QS("0.1");
    QTest::newRow("Decimal without leading zero test 5") << QS("cos(.1)") << 10 << QS("0.999998476913");

    QTest::newRow("Scientific notation 1") << QS("1e30+1e30") << 10 << QS("2e+30");
    QTest::newRow("Scientific notation 2") << QS("1E30+1E30") << 10 << QS("2e+30");
    QTest::newRow("Scientific notation 3") << QS("1e30+1E30") << 10 << QS("2e+30");
    QTest::newRow("Scientific notation 4") << QS("1E-30+1E-30") << 10 << QS("2e-30");
    QTest::newRow("Scientific notation 5") << QS("1E+30+1E+30") << 10 << QS("2e+30");
    QTest::newRow("Scientific notation 6") << QS("1E2+201") << 10 << QS("301");
    QTest::newRow("Scientific notation 6") << QS("log(1E20)") << 10 << QS("20");
}

void KCalcParserCoreTest::testParserCore()
{
    QFETCH(QString, input);
    QFETCH(int, base);
    QFETCH(QString, expectedResult);

    KCalcParser::ParsingResult parsing_result;
    int calculation_result, errorIndex;
    parsing_result = parser.stringToTokenQueue(input, base, token_Queue_, errorIndex);
    QCOMPARE_NE(parsing_result, KCalcParser::ParsingResult::InvalidToken); // successful parsing

    calculation_result = core.calculate(token_Queue_, errorIndex);

    QCOMPARE(calculation_result, 0); // successful calculation

    QString coreResult = core.getResult().toQString(12, -1);
    coreResult.replace(KNumber::decimalSeparator().at(0), QLatin1Char('.'));
    coreResult.replace(QLatin1Char(','), QLatin1Char('.'));
    QCOMPARE(coreResult, expectedResult);
}

void KCalcParserCoreTest::testParserCoreNumeralSystem_data()
{
    QTest::addColumn<QString>("input");
    QTest::addColumn<int>("base");
    QTest::addColumn<QString>("expectedResult");

    QTest::newRow("Parse on Numeral mode test 1") << QS("ffff") << 16 << QS("65535");
    QTest::newRow("Parse on Numeral mode test 2") << QS("af+FF") << 16 << QS("430");
    QTest::newRow("Parse on Numeral mode test 3") << QS("ab+dDd") << 16 << QS("3720");
}

void KCalcParserCoreTest::testParserCoreNumeralSystem()
{
    QFETCH(QString, input);
    QFETCH(int, base);
    QFETCH(QString, expectedResult);

    parser.setNumeralMode(true);
    KCalcParser::ParsingResult parsing_result;
    int calculation_result, errorIndex;
    parsing_result = parser.stringToTokenQueue(input, base, token_Queue_, errorIndex);
    QCOMPARE_NE(parsing_result, KCalcParser::ParsingResult::InvalidToken); // successful parsing

    calculation_result = core.calculate(token_Queue_, errorIndex);

    QCOMPARE(calculation_result, 0); // successful calculation

    QString coreResult = core.getResult().toQString(12, -1);
    coreResult.replace(KNumber::decimalSeparator().at(0), QLatin1Char('.'));
    coreResult.replace(QLatin1Char(','), QLatin1Char('.'));
    QCOMPARE(coreResult, expectedResult);

    parser.setNumeralMode(false);
}

// Outside decimal: every step keeps its integer part, and isCut() tells when that dropped something.
void KCalcParserCoreTest::testIntegersOnly_data()
{
    QTest::addColumn<QString>("input");
    QTest::addColumn<QString>("expectedResult");
    QTest::addColumn<bool>("expectedCut");

    QTest::newRow("chained powers") << QS("2^3^2") << QS("512") << false;
    QTest::newRow("division") << QS("7÷2") << QS("3") << true;
    QTest::newRow("exact division") << QS("8÷2") << QS("4") << false;
    QTest::newRow("negative division") << QS("(0-7)÷2") << QS("-3") << true;
    QTest::newRow("division, multiplication") << QS("7÷2×2") << QS("6") << true;
    QTest::newRow("multiplication, division") << QS("7×2÷2") << QS("7") << false;
    QTest::newRow("two divisions") << QS("5÷2+5÷2") << QS("4") << true;
    QTest::newRow("minus a division") << QS("9-7÷2") << QS("6") << true;
    QTest::newRow("minus a division, plus") << QS("9-7÷2+1") << QS("7") << true;
    QTest::newRow("times minus a division") << QS("3×-7÷2") << QS("-10") << true;
    QTest::newRow("times parentheses") << QS("2×(7÷2)") << QS("6") << true;
    QTest::newRow("divided by parentheses") << QS("8÷(5÷2)") << QS("4") << true;
    QTest::newRow("and") << QS("7÷2&1") << QS("1") << true;
    QTest::newRow("left shift") << QS("7÷2<<1") << QS("6") << true;
    QTest::newRow("factorial") << QS("(7÷2)!") << QS("6") << true;
    QTest::newRow("square root, square") << QS("√(2)²") << QS("1") << true;
    QTest::newRow("square root, times") << QS("√2×2") << QS("2") << true;
    QTest::newRow("root of a root") << QS("√√(80)") << QS("2") << true; // 8, then 2
    QTest::newRow("exact square root") << QS("√(144)") << QS("12") << false;
    QTest::newRow("cube root of a sum") << QS("∛(20+7)") << QS("3") << false;
    QTest::newRow("exact cube root, negative") << QS("∛(0-27)") << QS("-3") << false;
    QTest::newRow("square root of a negative, square") << QS("√(0-2)²") << QS("-2") << false;
    QTest::newRow("cube root, square") << QS("∛5²") << QS("1") << true;
    QTest::newRow("reciprocal, times") << QS("9×5⁻¹") << QS("0") << true;
    QTest::newRow("reciprocal, minus") << QS("2⁻¹-5") << QS("-5") << true;
    QTest::newRow("square root, division") << QS("√5÷7×7") << QS("0") << true;
    QTest::newRow("negative power") << QS("2^-1") << QS("0") << true;
    // A percentage is only a step of the calculation it is in.
    QTest::newRow("plus percent") << QS("200+10%") << QS("220") << false;
    QTest::newRow("minus percent") << QS("200-50%") << QS("100") << false;
    QTest::newRow("times percent") << QS("200×50%") << QS("100") << false;
    QTest::newRow("divided by percent") << QS("100÷50%") << QS("200") << false;
    QTest::newRow("plus percent, cut") << QS("5+10%") << QS("5") << true;
    QTest::newRow("minus percent, cut") << QS("7-50%") << QS("4") << true; // 7-3, as 7-7÷2
    QTest::newRow("percent alone") << QS("50%") << QS("0") << true;
    QTest::newRow("a number with decimals") << QS("3.5×2") << QS("6") << true;
    QTest::newRow("after a cut") << QS("1+1") << QS("2") << false;
}

void KCalcParserCoreTest::testIntegersOnly()
{
    QFETCH(QString, input);
    QFETCH(QString, expectedResult);
    QFETCH(bool, expectedCut);

    int errorIndex;
    QCOMPARE_NE(parser.stringToTokenQueue(input, 10, token_Queue_, errorIndex), KCalcParser::ParsingResult::InvalidToken);
    core.setIntegersOnly(true);
    const CalcEngine::ResultCode calculation_result = core.calculate(token_Queue_, errorIndex);
    core.setIntegersOnly(false);
    QCOMPARE(calculation_result, CalcEngine::ResultCode::Success);
    QCOMPARE(core.getResult().toQString(), expectedResult);
    QCOMPARE(core.isCut(), expectedCut);

    core.calculate(token_Queue_, errorIndex); // in decimal, nothing is ever dropped
    QVERIFY(!core.isCut());
}

// Beyond 10 million digits a number is rounded: 9^9^9 has 370 million digits, and took 9 seconds
// to be shown as "inf". What depends on the last digits is an error. The values were computed apart.
void KCalcParserCoreTest::testHugeNumbers_data()
{
    QTest::addColumn<QString>("input");
    QTest::addColumn<QString>("expectedResult"); // none for a math error
    QTest::addColumn<bool>("isRounded");
    const QString error;

    QTest::newRow("power") << QS("9^9^9") << QS("4.28124773176e+369693099") << true;
    QTest::newRow("negative base") << QS("(0-9)^9^9") << QS("-4.28124773176e+369693099") << true;
    QTest::newRow("negative exponent") << QS("9^-9^9") << QS("2.33576766087e-369693100") << true;
    QTest::newRow("decimals") << QS("9.5^9^9") << QS("1.85288466879e+378790157") << true;
    QTest::newRow("fraction") << QS("(1÷3)^9^9") << QS("1.52832184466e-184846550") << true;
    QTest::newRow("power of ten") << QS("10^999999999") << QS("1e+999999999") << true;
    QTest::newRow("one") << QS("1^9^9") << QS("1") << false;
    // Above an exponent of 1000000000, everything was an error.
    QTest::newRow("one, huge exponent") << QS("1^9999999999") << QS("1") << false;
    QTest::newRow("one, huge negative exponent") << QS("1^-9999999999") << QS("1") << false;
    QTest::newRow("one, huge exponent with decimals") << QS("1^9999999999.5") << QS("1") << false;
    QTest::newRow("zero, huge exponent") << QS("0^9999999999") << QS("0") << false;
    QTest::newRow("zero, huge negative exponent") << QS("0^-9999999999") << error << false;
    QTest::newRow("minus one, huge odd exponent") << QS("(0-1)^9999999999") << QS("-1") << false;
    QTest::newRow("minus one, huge even exponent") << QS("(0-1)^10000000000") << QS("1") << false;
    QTest::newRow("minus one, huge negative exponent") << QS("(0-1)^-9999999999") << QS("-1") << false;
    QTest::newRow("minus one, huge exponent with decimals") << QS("(0-1)^9999999999.5") << error << false;
    QTest::newRow("minus one, huge rounded exponent") << QS("(0-1)^(9^9^9)") << error << false;
    QTest::newRow("almost one, huge exponent") << QS("(1+√2×10^-40)^10^40") << error << false; // 4.11, not 1
    QTest::newRow("one, largest exponent") << QS("1^9223372036854775807") << QS("1") << false;
    QTest::newRow("two, huge exponent") << QS("2^9999999999") << error << false;
    QTest::newRow("minus one") << QS("(0-1)^9^9") << QS("-1") << false;
    QTest::newRow("zero") << QS("0^9^9") << QS("0") << false;
    QTest::newRow("divided") << QS("9^9^9÷9") << QS("4.75694192417e+369693098") << true;
    QTest::newRow("minus itself") << QS("9^9^9-9^9^9") << QS("0") << false;
    QTest::newRow("square root") << QS("√(9^9^9)") << QS("6.54312443085e+184846549") << true;
    QTest::newRow("integer division") << QS("9^9^9 div 7") << QS("6.11606818822e+369693098") << true;
    QTest::newRow("as a divisor") << QS("7 mod (9^9^9)") << QS("7") << false;
    QTest::newRow("times i twice") << QS("9^9^9×i×i") << QS("-4.28124773176e+369693099") << true;
    QTest::newRow("typed") << QS("2×1e99999999") << QS("2e+99999999") << true;
    QTest::newRow("typed, negative exponent") << QS("2×1e-99999999") << QS("2e-99999999") << true;
    // 64 bits below the limit, then just above it.
    QTest::newRow("largest exact power") << QS("9^10585215 mod 10007") << QS("709") << false;
    QTest::newRow("smallest rounded power") << QS("9^10585300") << QS("1.7185734003e+10100943") << true;
    QTest::newRow("smallest rounded power, modulo") << QS("9^10585300 mod 10007") << error << false;

    QTest::newRow("modulo") << QS("9^9^9 mod 7") << error << false;
    QTest::newRow("and") << QS("9^9^9&1") << error << false;
    QTest::newRow("and, second") << QS("1&(9^9^9)") << error << false;
    QTest::newRow("or") << QS("9^9^9 | 1") << error << false;
    QTest::newRow("exclusive or") << QS("9^9^9⊕1") << error << false;
    QTest::newRow("shift") << QS("9^9^9<<1") << error << false;
    QTest::newRow("sine") << QS("sin(9^9^9)") << error << false;
    QTest::newRow("cosine") << QS("cos(9^9^9)") << error << false;
    QTest::newRow("tangent") << QS("tan(9^9^9)") << error << false;
    QTest::newRow("larger still") << QS("9^9^9^9") << error << false;
    QTest::newRow("larger still, by powers") << QS("(9^9^9)^9999") << error << false;
    QTest::newRow("typed, larger still") << QS("1e99999999999999") << error << false;

    // All the digits of a factorial were calculated, whatever its size.
    QTest::newRow("factorial") << QS("9999999!") << QS("1.20242340052e+65657052") << true;
    QTest::newRow("large factorial") << QS("999999999!") << QS("9.90462657922e+8565705513") << true;
    QTest::newRow("ratio of factorials") << QS("9999999!÷9999998!") << QS("9999999") << false;
    QTest::newRow("largest exact factorial, modulo") << QS("1739683! mod 1739687") << QS("289948") << false;
    QTest::newRow("smallest rounded factorial, modulo") << QS("1739684! mod 1739687") << error << false;
    // These three were right, but took 7 seconds or more.
    QTest::newRow("exponential") << QS("exp(99999)") << QS("1.03251374859e+43429") << false;
    QTest::newRow("exponential, negative") << QS("exp(0-99999)") << QS("9.6851010591e-43430") << true;
    QTest::newRow("power of decimals") << QS("2.718281828^999999") << QS("1.11566916267e+434294") << false;
    QTest::newRow("largest exponential") << QS("exp(1000000000)") << QS("8.00298177066e+434294481") << true;
    QTest::newRow("exponential, too large") << QS("exp(1000000001)") << error << false;
    // A small one keeps more digits than are shown.
    QTest::newRow("exponential, modulo") << QS("exp(100) mod 7") << QS("2.77374192242") << false;
    // These have all their digits up to 1000.
    QTest::newRow("exponential, large, modulo") << QS("exp(300) mod 7") << QS("3.31302812063") << false;
    QTest::newRow("exponential, largest exact, modulo") << QS("exp(1000) mod 7") << QS("6.22675780833") << false;
    QTest::newRow("exponential, cosine") << QS("cos(exp(300))") << QS("-0.710959395916") << true;
    // A rounded number looks like an integer once it is large, but its last digits are not known.
    QTest::newRow("rounded, modulo") << QS("exp(1001) mod 7") << error << false;
    QTest::newRow("rounded, smaller, modulo") << QS("exp(80.5) mod 7") << error << false;
    QTest::newRow("rounded, still has decimals") << QS("exp(60.5) mod 7") << error << false;
    QTest::newRow("rounded, few digits lost") << QS("exp(40.5) mod 7") << QS("4.02317218757") << true;
    QTest::newRow("rounded, after other operations") << QS("(exp(1001)+1)×7 mod 7") << error << false;
    QTest::newRow("rounded, second of a sum") << QS("(1+exp(1001)) mod 7") << error << false;
    QTest::newRow("rounded, second of a difference") << QS("(1-exp(1001)) mod 7") << error << false;
    QTest::newRow("rounded, second of a product") << QS("(7×exp(1001)) mod 7") << error << false;
    QTest::newRow("rounded, divisor") << QS("10^50 mod √(2)") << error << false;
    QTest::newRow("rounded, large divisor") << QS("7 mod exp(1001)") << QS("7") << false;
    QTest::newRow("rounded, both") << QS("exp(1001) mod exp(999.5)") << QS("5.75574380142e+433") << false;
    QTest::newRow("rounded, and") << QS("exp(1001)&1") << error << false;
    QTest::newRow("rounded, and, second") << QS("1&exp(1001)") << error << false;
    QTest::newRow("rounded, or") << QS("exp(1001)|1") << error << false;
    QTest::newRow("rounded, shift") << QS("exp(1001)<<1") << error << false;
    QTest::newRow("rounded, complement") << QS("~exp(1001)") << error << false;
    QTest::newRow("rounded, sine") << QS("sin(exp(80.5))") << error << false;
    QTest::newRow("rounded, cosine") << QS("cos(exp(1001))") << error << false;
    QTest::newRow("rounded, tangent") << QS("tan(exp(1001))") << error << false;
    QTest::newRow("rounded, last digit") << QS("exp(1001)+1-exp(1001)") << QS("1") << false;
    QTest::newRow("rounded, small again") << QS("(exp(1001)÷exp(1001)) mod 7") << QS("1") << false;
    QTest::newRow("rounded, quotient") << QS("exp(1001)÷7") << QS("7.65029787144e+433") << false;
    QTest::newRow("rounded, small again, times exact") << QS("exp(1001)÷exp(1001)×10^40 mod 7") << QS("4") << false;
    QTest::newRow("rounded, second of a division") << QS("10^900÷exp(1001) mod 7") << error << false;
    QTest::newRow("rounded, second of a modulo") << QS("10^880 mod exp(2001) mod 7") << error << false;
    QTest::newRow("rounded, xor") << QS("exp(1001)⊕1") << error << false;
    QTest::newRow("rounded, right shift") << QS("exp(1001)>>1") << error << false;
    QTest::newRow("root, not exact") << QS("10^(1/2)") << QS("3.16227766017") << true;
    QTest::newRow("power of a fraction") << QS("8^(2/3)") << QS("4") << false;
    // The application closed: no memory for so many bits.
    QTest::newRow("left shift, too large") << QS("1<<99999999999999") << error << false;
    QTest::newRow("left shift, too large, negative") << QS("(0-1)<<99999999999999") << error << false;
    QTest::newRow("right shift by a negative, too large") << QS("1>>(0-99999999999999)") << error << false;
    QTest::newRow("left shift, largest exact, modulo") << QS("(1<<33554495) mod 10007") << QS("9020") << false;
    QTest::newRow("left shift, smallest rounded") << QS("1<<33554496") << QS("6.10080402365e+10100909") << true;
    QTest::newRow("left shift, size of the number") << QS("2^33554400<<96") << QS("6.10080402365e+10100909") << true;
    QTest::newRow("left shift, rounded, negative") << QS("(0-1)<<1000000000") << QS("-4.61297600117e+301029995") << true;
    QTest::newRow("left shift, zero") << QS("0<<99999999999999") << QS("0") << false;
    QTest::newRow("right shift, large") << QS("1>>99999999999999") << QS("0") << false;
    QTest::newRow("right shift, large, negative") << QS("(0-5)>>99999999999999") << QS("-1") << false;
    // Only the last 64 bits of the second number were read.
    QTest::newRow("left shift, beyond 64 bits") << QS("1<<18446744073709551617") << error << false;
    QTest::newRow("right shift, beyond 64 bits") << QS("8>>18446744073709551617") << QS("0") << false;
    QTest::newRow("right shift, beyond 64 bits, negative") << QS("(0-8)>>18446744073709551617") << QS("-1") << false;
    QTest::newRow("left shift by -2^63") << QS("8<<(0-9223372036854775808)") << QS("0") << false;
    QTest::newRow("exact root, modulo") << QS("(10^80)^(1/2) mod 7") << QS("4") << false;
    QTest::newRow("exact square root, modulo") << QS("√(10^80) mod 7") << QS("4") << false;

    // Combinations took from seconds to minutes. They keep all their digits up to the same size.
    QTest::newRow("combinations") << QS("100000000 nCm 50000000") << QS("2.93993805548e+30102995") << true;
    QTest::newRow("combinations, large exact") << QS("1000000 nCm 500000 mod 1000003") << QS("375001") << false;
    QTest::newRow("combinations, m small") << QS("100000000 nCm 500000 mod 1000003") << QS("136654") << false;
    QTest::newRow("combinations, m just over n÷16") << QS("16016 nCm 1002 mod 1000003") << QS("801423") << false;
    QTest::newRow("combinations, m just under n÷16") << QS("16016 nCm 1001 mod 1000003") << QS("959778") << false;
    QTest::newRow("combinations, m is 1000") << QS("16016 nCm 1000 mod 1000003") << QS("979940") << false;
    QTest::newRow("combinations, largest exact") << QS("100000000 nCm 6205398 mod 1000003") << QS("310507") << false;
    QTest::newRow("combinations, largest exact, m near n÷2") << QS("33554400 nCm 16500048 mod 1000003") << QS("513401") << false;
    QTest::newRow("combinations, last digit") << QS("100000000 nCm 500000+1-100000000 nCm 500000") << QS("1") << false;
    QTest::newRow("combinations, smallest rounded") << QS("100000000 nCm 6205399") << QS("1.64393191168e+10100910") << true;
    QTest::newRow("combinations, smallest rounded, modulo") << QS("100000000 nCm 6205399 mod 1000003") << error << false;
    QTest::newRow("combinations, n beyond 64 bits") << QS("100000000000000000000 nCm 800000") << QS("1.75911435367e+11624960") << true;
    QTest::newRow("combinations, n far larger") << QS("2^1000 nCm 40000") << QS("3.20672283766e+11874486") << true;
    QTest::newRow("combinations, n with 600000 digits") << QS("2^2000000 nCm 3") << QS("1.56975775329e+1806179") << false;
    QTest::newRow("combinations, n-m small") << QS("100000000000000000000 nCm 99999999999999999997") << QS("1.66666666667e+59") << false;
    QTest::newRow("combinations, too large") << QS("1180591620717411303424 nCm 590295810358705651712") << error << false;
    QTest::newRow("combinations, n negative, rounded") << QS("(0-100000000) nCm 50000001") << QS("-6.05413255223e+41465184") << true;
    QTest::newRow("combinations, n negative, m odd") << QS("(0-5) nCm 3") << QS("-35") << false;
    QTest::newRow("combinations, n negative, m even") << QS("(0-5) nCm 2") << QS("15") << false;
    QTest::newRow("combinations, m above n") << QS("5 nCm 7") << QS("0") << false;
    // The sign of m was ignored, and only its last 64 bits were read.
    QTest::newRow("combinations, m negative") << QS("5 nCm (0-2)") << QS("0") << false;
    QTest::newRow("combinations, both negative") << QS("(0-5) nCm (0-2)") << QS("0") << false;
    QTest::newRow("combinations, m beyond 64 bits") << QS("20 nCm 18446744073709551618") << QS("0") << false;
}

void KCalcParserCoreTest::testHugeNumbers()
{
    QFETCH(QString, input);
    QFETCH(QString, expectedResult);
    QFETCH(bool, isRounded);

    // As in the application, see KCalculator::updateSettings(): this also sets the range of numbers.
    KNumber::setDefaultFloatPrecision(12 + 20);
    KNumber::setDefaultFractionalInput(true);
    KNumber::setDefaultFloatOutput(true);
    const auto restore = qScopeGuard([]() {
        KNumber::setDefaultFractionalInput(false);
        KNumber::setDefaultFloatOutput(false);
    });
    int errorIndex;
    for (const int angle : {KCalcParser::Degrees, KCalcParser::Radians, KCalcParser::Gradians}) {
        parser.setTrigonometricMode(angle);
        QCOMPARE_NE(parser.stringToTokenQueue(input, 10, token_Queue_, errorIndex), KCalcParser::ParsingResult::InvalidToken);
        QElapsedTimer timer;
        timer.start();
        const CalcEngine::ResultCode code = core.calculate(token_Queue_, errorIndex);
        QVERIFY2(timer.elapsed() < 4000, qPrintable(QS("%1 ms").arg(timer.elapsed())));
        QCOMPARE(code, expectedResult.isEmpty() ? CalcEngine::ResultCode::MathError : CalcEngine::ResultCode::Success);
        if (expectedResult.isEmpty() && !input.contains(QLatin1Char('('))) {
            break; // no angle in there
        }
        if (!expectedResult.isEmpty()) {
            QCOMPARE(core.getResult().toQString(12, -1).replace(QLatin1Char(','), QLatin1Char('.')), expectedResult);
            // Not only its text: a number with all its digits would show the same.
            QCOMPARE(core.getResult().type() == KNumber::TypeFloat, isRounded);
            break;
        }
    }
    parser.setTrigonometricMode(KCalcParser::Degrees);

    if (isRounded && (input.startsWith(QS("9^9^9")) || input.startsWith(QS("100000000 nCm")))) { // the last 64 bits are not known
        core.setIntegersOnly(true);
        const CalcEngine::ResultCode code = core.calculate(token_Queue_, errorIndex);
        core.setIntegersOnly(false);
        QCOMPARE(code, CalcEngine::ResultCode::MathError);
    }
}

void KCalcParserCoreTest::testParserError_data()
{
    QTest::addColumn<QString>("input");
    QTest::addColumn<int>("expectedErrorIndex");

    // invalid characters in input //
    QTest::newRow("parsing error test 1") << QS("1+s2") << 2;
    QTest::newRow("parsing error test 2") << QS("126d") << 3;
    QTest::newRow("parsing error test 3") << QS("1+1+1+1+1+m") << 10;
    // Symbols that were read, but had no calculation: the window froze.
    QTest::newRow("radian") << QS("rad") << 0;
    QTest::newRow("gradian") << QS("1+gon") << 2;
    QTest::newRow("per mille") << QS("5‰") << 1;
    QTest::newRow("double factorial") << QS("5‼") << 1;
    QTest::newRow("two's complement") << QS("~₂5") << 1;
    // more than 64 bits
    QTest::newRow("0o (octal) 2^64") << QS("0o2000000000000000000000") << 0;
    QTest::newRow("0o (octal) 23 digits") << QS("1+0o10000000000000000000000") << 2;
    // The exponent is a whole number: 5e2.5 was read as 5e2 times .5.
    QTest::newRow("exponent with a decimal point") << QS("1+5e2.5") << 5;
    QTest::newRow("exponent with a decimal comma") << QS("1+5e2,5") << 5;
}

void KCalcParserCoreTest::testParserError()
{
    QFETCH(QString, input);
    QFETCH(int, expectedErrorIndex);

    KCalcParser::ParsingResult parsing_result;
    int errorIndex;
    parsing_result = parser.stringToTokenQueue(input, 10, token_Queue_, errorIndex);

    QCOMPARE_EQ(parsing_result, KCalcParser::ParsingResult::InvalidToken); // fail on parsing
    QCOMPARE(errorIndex, expectedErrorIndex); // index indicating error position
}

void KCalcParserCoreTest::testCalculationError_data()
{
    QTest::addColumn<QString>("input");
    QTest::addColumn<int>("expectedErrorIndex");

    // invalid input //
    QTest::newRow("calculation error test 1") << QS("1××5") << 3;
    QTest::newRow("calculation error test 2") << QS("1+8×!+2") << 5;
    QTest::newRow("calculation error test 3") << QS("tan(%)+2+3") << 5;
}

void KCalcParserCoreTest::testCalculationError()
{
    QFETCH(QString, input);
    QFETCH(int, expectedErrorIndex);

    int parsing_result, calculation_result, errorIndex;
    parsing_result = parser.stringToTokenQueue(input, 10, token_Queue_, errorIndex);

    QCOMPARE(parsing_result, 0); // successful parsing

    calculation_result = core.calculate(token_Queue_, errorIndex);

    QCOMPARE_NE(calculation_result, 0); // fail on calculation

    errorIndex = token_Queue_.at(errorIndex).getStringIndex();

    QCOMPARE(errorIndex, expectedErrorIndex); // index indicating error position
}

void KCalcParserCoreTest::cleanupTestCase()
{
}

QTEST_GUILESS_MAIN(KCalcParserCoreTest)

#include "kcalc_parser_core_test.moc"
