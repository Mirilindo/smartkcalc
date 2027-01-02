/*
    SPDX-FileCopyrightText: 2026 mirilindo
    SPDX-License-Identifier: GPL-2.0-or-later

    Drives the real main window, where smartkcalc_fork_test only builds isolated widgets: what
    is guarded here is that KCalculator itself reacts to the right event.

    Holding Ctrl shows each key's shortcut in place of its label. The labels used to come back
    only when KCalculator saw the Ctrl release, so releasing it anywhere else left the
    shortcuts on the keys (https://bugs.kde.org/show_bug.cgi?id=531066).
*/

#include "../kcalc.h"
#include "../kcalc_bitset.h"
#include "../kcalc_const_menu.h"
#include "../kcalc_input_display.h"
#include "../kcalc_number_format.h"
#include "../kcalc_settings.h"

#include <KAboutData>
#include <KConfigDialog>
#include <KLocalizedString>

#include <QClipboard>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QMenuBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QStatusBar>
#include <QStyle>
#include <QTemporaryDir>
#include <QTest>
#include <QTextEdit>
#include <QWindow>

#include <algorithm>
#include <array>
#include <clocale>
#include <cmath>
#include <memory>

#define QS(s) QStringLiteral(s)

class SmartKCalcWindowTest : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_home;
    std::unique_ptr<KCalculator> m_calc;

    QString label(const QString &name) const
    {
        const auto *const button = m_calc->findChild<QAbstractButton *>(name);
        return button ? button->text() : QS("no such key: ") + name;
    }

    // Through the window system rather than straight to a widget, so that an open menu gets
    // the key exactly as it would from a real keyboard.
    void pressCtrl()
    {
        QTest::keyPress(m_calc->windowHandle(), Qt::Key_Control);
    }

    void releaseCtrl()
    {
        QTest::keyRelease(m_calc->windowHandle(), Qt::Key_Control, Qt::ControlModifier);
    }

    void activate(QWidget *w)
    {
        w->activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(w));
    }

    void checkEveryMenu()
    {
        QStringList checked;
        const auto entries = m_calc->menuBar()->actions();
        for (const QAction *const entry : entries) {
            QMenu *const menu = entry->menu();
            if (!menu) {
                continue; // a separator
            }
            checked << entry->text().remove(QLatin1Char('&'));

            pressCtrl();
            QCOMPARE(label(QS("pbSin")), QS("S"));
            menu->popup(m_calc->mapToGlobal(QPoint(10, 10)));
            QVERIFY(QTest::qWaitForWindowExposed(menu));
            releaseCtrl();
            menu->close();
            QVERIFY2(label(QS("pbSin")) == QS("sin"), qPrintable(checked.constLast()));
        }
        QCOMPARE(checked, QStringList({QS("File"), QS("Edit"), QS("Constants"), QS("Settings"), QS("Help")}));
    }

private Q_SLOTS:
    void initTestCase()
    {
        // KCalculator saves its settings when it goes away. Neither the user's own smartkcalcrc
        // nor the one the other tests share may receive them: a calculator left in science mode
        // there makes smartkcalc_fork_test fail.
        QVERIFY(m_home.isValid());
        qputenv("XDG_CONFIG_HOME", QFile::encodeName(m_home.path()));
        qputenv("XDG_STATE_HOME", QFile::encodeName(m_home.path()));
        QCOMPARE(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation), m_home.path());
        QLocale::setDefault(QLocale(QLocale::French, QLocale::France)); // a comma locale
        KNumber::setDecimalSeparator(QLocale().decimalPoint()); // done by main(), like the domain below
        KLocalizedString::setApplicationDomain(QByteArrayLiteral("kcalc")); // done by main() in the application
        KLocalizedString::setLanguages({QS("en_US")});
        // The component name is what createGUI() looks the menus up by.
        KAboutData::setApplicationData(KAboutData(QS("smartkcalc"), QS("SmartKCalc"), QS("test")));
    }

    void init()
    {
        KCalcSettings::setCalculatorMode(KCalcSettings::EnumCalculatorMode::science);
        m_calc = std::make_unique<KCalculator>();
        m_calc->show();
        activate(m_calc.get());
        QCOMPARE(label(QS("pbSin")), QS("sin"));
        QCOMPARE(label(QS("pbPeriod")), QS(","));
    }

    void cleanup()
    {
        m_calc.reset();
    }

    void testKeysThatGoTogetherShareAShade()
    {
        const auto style = [this](const char *name) {
            const auto *const key = m_calc->findChild<QAbstractButton *>(QLatin1String(name));
            return key ? key->styleSheet() : QString();
        };
        const QString trig = style("pbSin");
        const QString log = style("pbLog");
        const QString function = style("pbMod");
        const QString power = style("pbSquare");
        const QString stat = style("pbMean");
        const QString statData = style("pbDat");
        QVERIFY(!trig.isEmpty() && !log.isEmpty() && !function.isEmpty() && !stat.isEmpty() && !statData.isEmpty());

        QCOMPARE(style("pbCos"), trig);
        QCOMPARE(style("pbTan"), trig);
        QCOMPARE(style("pbHyp"), trig);
        QCOMPARE(style("pbLn"), log);
        QCOMPARE(style("pbCSt"), statData);
        QCOMPARE(style("pbReci"), function);
        QCOMPARE(style("pbFactorial"), function);
        QCOMPARE(style("pbPower"), power);
        QCOMPARE(style("pbEE"), power);
        QVERIFY(trig != log && trig != function && log != function);
        QVERIFY(stat != statData);
        QVERIFY(power != function && power != trig && power != log);
        const QString imaginary = style("pbI");
        QVERIFY(imaginary != trig && imaginary != log && imaginary != power && imaginary != function);

        // A color picked for the family wins over its shades.
        const QColor before = KCalcSettings::functionButtonsColor();
        KCalcSettings::setFunctionButtonsColor(QColor(0xf5, 0xd9, 0x0a));
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "setColors"));
        QVERIFY(style("pbSin").contains(QS("#f5d90a")));
        QCOMPARE(style("pbLog"), style("pbSin"));
        KCalcSettings::setFunctionButtonsColor(before);
    }

    // Under a light theme and a dark one, no key melts into what it sits on.
    void testKeysStandOutFromTheBackground()
    {
        // Distance in OKLab, times 100: unlike a contrast ratio it counts the hue, which is what tells
        // a pastel key from a grey of the same lightness.
        const auto distance = [](const QColor &first, const QColor &second) {
            const auto lab = [](const QColor &c) {
                const auto channel = [](double v) {
                    return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
                };
                const double r = channel(c.redF());
                const double g = channel(c.greenF());
                const double b = channel(c.blueF());
                const double l = std::cbrt(0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b);
                const double m = std::cbrt(0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b);
                const double s = std::cbrt(0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b);
                return std::array{0.2104542553 * l + 0.7936177850 * m - 0.0040720468 * s,
                                  1.9779984951 * l - 2.4285922050 * m + 0.4505937099 * s,
                                  0.0259040371 * l + 0.7827717662 * m - 0.8086757660 * s};
            };
            const auto a = lab(first);
            const auto b = lab(second);
            return 100 * std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]);
        };
        const QPalette before = QApplication::palette();
        const auto restore = qScopeGuard([&before] {
            QApplication::setPalette(before);
        });
        for (const QColor &theme : {QColor(0xef, 0xf0, 0xf1), QColor(0x20, 0x23, 0x26)}) {
            QApplication::setPalette(QPalette(theme));
            QCoreApplication::processEvents();
            const bool dark = theme.lightnessF() < 0.5;
            const auto *const frame = m_calc->findChild<QWidget *>(QS("calc_display_frame"));
            // Read off the pixels, in the margin beside the display.
            const QColor body = m_calc->grab().toImage().pixelColor(frame->mapTo(m_calc.get(), QPoint(3, frame->height() / 2)));
            QCOMPARE(body == theme, dark);
            for (const char *mode : {"slotSetStatisticMode", "slotSetNumeralMode", "slotSetSimpleMode"}) {
                QVERIFY(QMetaObject::invokeMethod(m_calc.get(), mode));
                const auto keys = m_calc->findChildren<KCalcButton *>();
                for (const KCalcButton *const key : keys) {
                    if (!key->isVisible() || !key->isEnabled()) {
                        continue;
                    }
                    static const QRegularExpression fill(QS("background-color: (#[0-9a-f]{6})"));
                    const QColor color(fill.match(key->styleSheet()).captured(1));
                    QVERIFY2(color.isValid(), qPrintable(key->objectName()));
                    const double apart = distance(color, body);
                    QVERIFY2(apart > 6, qPrintable(QS("%1 %2 on %3: %4").arg(key->objectName(), color.name(), body.name()).arg(apart)));
                    if (!dark && key->objectName() == QS("pb5")) {
                        QVERIFY(apart > 9); // the digits, white on a light theme, are why it is not used as it is
                    }
                }
            }
        }
    }

    void testToggledKeysLightUp()
    {
        const auto key = [this](const char *name) {
            return m_calc->findChild<QAbstractButton *>(QLatin1String(name));
        };
        const QString shift = key("pbShift")->styleSheet();
        const QString trig = key("pbSin")->styleSheet();
        const QString log = key("pbLog")->styleSheet();

        key("pbShift")->click();
        QVERIFY(key("pbShift")->styleSheet() != shift);
        key("pbShift")->click();
        QCOMPARE(key("pbShift")->styleSheet(), shift);

        key("pbHyp")->click();
        QVERIFY(key("pbHyp")->styleSheet() != trig);
        QCOMPARE(key("pbSin")->styleSheet(), key("pbHyp")->styleSheet());
        QCOMPARE(key("pbTan")->styleSheet(), key("pbHyp")->styleSheet());
        QCOMPARE(key("pbLog")->styleSheet(), log);
        key("pbHyp")->click();
        QCOMPARE(key("pbSin")->styleSheet(), trig);
    }

    void testOpenParenthesesShowOnTheClosingKey()
    {
        const auto *const close = m_calc->findChild<KCalcButton *>(QS("pbParenClose"));
        auto *const input = m_calc->findChild<QLineEdit *>(QS("input_display"));
        const QString idle = close->styleSheet();
        const auto type = [input](const QString &expression) {
            input->clear();
            input->insert(expression);
        };

        type(QS("(5+3"));
        QCOMPARE(close->badge(), 1);
        QVERIFY(close->styleSheet() != idle);
        QCOMPARE(close->text(), QS(")"));
        type(QS("((1+2)*(3"));
        QCOMPARE(close->badge(), 2);
        type(QS("(5+3)"));
        QCOMPARE(close->badge(), 0);
        QCOMPARE(close->styleSheet(), idle);
        type(QS("5)+(3")); // a stray one closes nothing
        QCOMPARE(close->badge(), 1);

        m_calc->findChild<QAbstractButton *>(QS("pbSin"))->click(); // inserts "sin("
        QCOMPARE(close->badge(), 2);
        m_calc->findChild<QAbstractButton *>(QS("pbAllClear"))->click();
        QCOMPARE(close->badge(), 0);
        QCOMPARE(close->styleSheet(), idle);
    }

    // Shift used to go off whenever the display was refreshed, and these keys start by emptying
    // the input line: they showed the sum and gave the count if something was on the line.
    void testShiftedStatisticsKeys()
    {
        const auto key = [this](const char *name) {
            return m_calc->findChild<QAbstractButton *>(QLatin1String(name));
        };
        auto *const input = m_calc->findChild<QLineEdit *>(QS("input_display"));
        auto *const display = m_calc->findChild<KCalcDisplay *>(QS("calc_display"));
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetStatisticMode"));
        for (const char *const digit : {"pb2", "pb4"}) {
            key(digit)->click();
            key("pbDat")->click();
        }

        const struct {
            const char *name;
            QString normal, shifted;
        } keys[] = {
            {"pbNData", QS("2"), QS("6")}, // count, sum
            {"pbMean", QS("3"), QS("20")}, // mean, sum of squares
            {"pbSd", QS("1"), QS("1,41421356237")}, // over N, over N-1
        };
        for (const auto &k : keys) {
            for (const bool emptyLine : {false, true}) {
                for (const bool shift : {true, false}) {
                    key("pbAllClear")->click();
                    if (!emptyLine) {
                        key("pb7")->click();
                    }
                    QCOMPARE(input->text().isEmpty(), emptyLine);
                    if (shift) {
                        key("pbShift")->click();
                    }
                    key(k.name)->click();
                    QCOMPARE(display->text(), shift ? k.shifted : k.normal);
                    QVERIFY(!key("pbShift")->isChecked());
                }
            }
        }
    }

    // The line said "Mean =" and held just that: with 3 on display, + 1 = gave 1, and MS kept nothing.
    void testStatisticsResultsCanBeUsed()
    {
        const auto press = [this](const QStringList &names) {
            for (const QString &name : names) {
                m_calc->findChild<QAbstractButton *>(QS("pb") + name)->click();
            }
        };
        auto *const input = m_calc->findChild<KCalcInputDisplay *>(QS("input_display"));
        auto *const display = m_calc->findChild<KCalcDisplay *>(QS("calc_display"));
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetStatisticMode"));
        press({QS("2"), QS("Dat"), QS("4"), QS("Dat"), QS("9"), QS("Dat")});

        const struct {
            QStringList keys;
            QString label, result, plusOne;
        } results[] = {
            {{QS("NData")}, QS("Number of data entered ="), QS("3"), QS("4")},
            {{QS("Shift"), QS("NData")}, QS("Sum of all data items ="), QS("15"), QS("16")},
            {{QS("Mean")}, QS("Mean ="), QS("5"), QS("6")},
            {{QS("Shift"), QS("Mean")}, QS("Sum of squares ="), QS("101"), QS("102")},
            {{QS("Sd")}, QS("σN ="), QS("2,94392028878"), QS("3,94392028878")},
            {{QS("Shift"), QS("Sd")}, QS("σN-1 ="), QS("3,60555127546"), QS("4,60555127546")},
            {{QS("Med")}, QS("Median ="), QS("4"), QS("5")},
        };
        for (const auto &r : results) {
            press(r.keys);
            QCOMPARE(input->shownExpression(), r.label);
            QCOMPARE(display->text(), r.result);
            press({QS("Equal")}); // nothing more to do
            QCOMPARE(input->shownExpression(), r.label);
            QCOMPARE(display->text(), r.result);

            press({QS("Plus"), QS("1"), QS("Equal")});
            QCOMPARE(input->shownExpression(), r.result + QS("+1 ="));
            QCOMPARE(display->text(), r.plusOne);
        }

        // A function applies to it, a digit starts anew, and the memory takes it.
        press({QS("Mean"), QS("Square"), QS("Equal")});
        QCOMPARE(display->text(), QS("25"));
        press({QS("Mean"), QS("7"), QS("Plus"), QS("1"), QS("Equal")});
        QCOMPARE(display->text(), QS("8"));
        press({QS("Mean"), QS("MemStore"), QS("AllClear"), QS("MemRecall"), QS("Plus"), QS("1"), QS("Equal")});
        QCOMPARE(display->text(), QS("6"));

        // Right after a message, or in the middle of a calculation; the data are still there.
        press({QS("8"), QS("Dat"), QS("NData"), QS("Plus"), QS("1"), QS("Equal")});
        QCOMPARE(display->text(), QS("5"));
        press({QS("7"), QS("Plus"), QS("Med")});
        QCOMPARE(display->text(), QS("6"));
        press({QS("Mean"), QS("NData")});
        QCOMPARE(input->text(), QS("4"));
    }

    // The mean of nothing was 0, and so was the deviation over N-1 of a single number.
    void testStatisticsWithoutEnoughData()
    {
        const auto press = [this](const QStringList &names) {
            for (const QString &name : names) {
                m_calc->findChild<QAbstractButton *>(QS("pb") + name)->click();
            }
        };
        auto *const input = m_calc->findChild<KCalcInputDisplay *>(QS("input_display"));
        auto *const display = m_calc->findChild<KCalcDisplay *>(QS("calc_display"));
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetStatisticMode"));

        const struct {
            QStringList data, key;
            QString label;
        } errors[] = {
            {{}, {QS("Mean")}, QS("Mean =")},
            {{}, {QS("Sd")}, QS("σN =")},
            {{}, {QS("Med")}, QS("Median =")},
            {{}, {QS("Shift"), QS("Sd")}, QS("σN-1 =")},
            {{QS("5"), QS("Dat")}, {QS("Shift"), QS("Sd")}, QS("σN-1 =")},
        };
        for (const auto &e : errors) {
            press({QS("CSt")});
            press(e.data);
            press(e.key);
            for (int i = 0; i < 2; ++i) { // = has nothing to do
                QCOMPARE(display->text(), QS("Math error"));
                QCOMPARE(input->shownExpression(), e.label);
                QVERIFY(input->text().isEmpty());
                press({QS("Equal")});
            }

            // The next key starts anew, and the error does not stick to the keys that always have a result.
            press({QS("7"), QS("Plus"), QS("1"), QS("Equal")});
            QCOMPARE(display->text(), QS("8"));
            for (const QStringList &key : {QStringList{QS("NData")}, QStringList{QS("Shift"), QS("NData")}, QStringList{QS("Shift"), QS("Mean")}}) {
                press(e.key);
                QCOMPARE(display->text(), QS("Math error"));
                press(key);
                QVERIFY(display->text() != QS("Math error"));
            }
        }

        // The history says it too, and the message goes with the next key, even an incomplete one.
        press({QS("CSt")});
        m_calc->activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(m_calc.get()));
        input->setFocus();
        QVERIFY(input->hasFocus());
        press({QS("Mean")});
        QVERIFY(!input->hasFocus());
        const QString history = m_calc->findChild<QTextEdit *>(QS("calc_history"))->toPlainText();
        QCOMPARE(history.section(QLatin1Char('\n'), 0, 0).simplified(), QS("Mean = Math error"));
        press({QS("Plus")});
        QCOMPARE(input->shownExpression(), QString());
        QCOMPARE(display->text(), QString());

        // These are 0, not errors.
        for (const QStringList &key : {QStringList{QS("NData")}, QStringList{QS("Shift"), QS("NData")}, QStringList{QS("Shift"), QS("Mean")}}) {
            press({QS("CSt")});
            press(key);
            QCOMPARE(display->text(), QS("0"));
        }
        press({QS("5"), QS("Dat"), QS("Sd")});
        QCOMPARE(display->text(), QS("0"));

        // The memory keeps what it had.
        press({QS("9"), QS("MemStore"), QS("CSt"), QS("Mean"), QS("MemStore"), QS("AllClear"), QS("MemRecall"), QS("Plus"), QS("1"), QS("Equal")});
        QCOMPARE(display->text(), QS("10"));
    }

    // The same cause, the other way round: nothing refreshed the display while the expression
    // was incomplete, so Shift stayed on and changed the next key too.
    void testShiftLeavesTheNextKeyAlone_data()
    {
        QTest::addColumn<QStringList>("keys");
        QTest::addColumn<QString>("result");
        QTest::newRow("10^x") << QStringList{QS("Shift"), QS("Log"), QS("Sqrt"), QS("9")} << QS("1000");
        QTest::newRow("root") << QStringList{QS("2"), QS("7"), QS("Shift"), QS("Power"), QS("Sqrt"), QS("9")} << QS("3");
        QTest::newRow("div") << QStringList{QS("1"), QS("7"), QS("Shift"), QS("Mod"), QS("Sqrt"), QS("9")} << QS("5");
        QTest::newRow("nCm") << QStringList{QS("5"), QS("Shift"), QS("Reci"), QS("Sqrt"), QS("4")} << QS("10");
    }

    void testShiftLeavesTheNextKeyAlone()
    {
        QFETCH(const QStringList, keys);
        QFETCH(const QString, result);
        for (const QString &name : keys + QStringList{QS("ParenClose"), QS("Equal")}) {
            m_calc->findChild<QAbstractButton *>(QS("pb") + name)->click();
        }
        QString shown = m_calc->findChild<QLineEdit *>(QS("input_display"))->text(); // = moves the result there
        QCOMPARE(shown.remove(QRegularExpression(QS("\\s"))), result);
    }

    // Whatever the key, in every mode: it is the key that used Shift that switches it off.
    void testEveryKeySwitchesShiftOff()
    {
        auto *const shift = m_calc->findChild<QAbstractButton *>(QS("pbShift"));
        for (const char *const mode : {"slotSetScienceMode", "slotSetStatisticMode", "slotSetNumeralMode"}) {
            QVERIFY(QMetaObject::invokeMethod(m_calc.get(), mode));
            int checked = 0;
            for (auto *const button : m_calc->findChildren<KCalcButton *>()) {
                if (button == shift || button->objectName() == QS("pbHyp") || !button->isVisible()) {
                    continue;
                }
                for (const char *const name : {"pb1", "pbMemStore", "pbAllClear", "pb1"}) { // MR and MC need a memory
                    m_calc->findChild<QAbstractButton *>(QLatin1String(name))->click();
                }
                if (!button->isEnabled()) {
                    continue; // a digit of another base
                }
                shift->click();
                QVERIFY(shift->isChecked());
                button->click();
                QVERIFY2(!shift->isChecked(), qPrintable(button->objectName()));
                ++checked;
            }
            QVERIFY(checked > 30);
        }

        // Hyp goes with Shift: together they turn sin into asinh.
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetScienceMode"));
        auto *const hyp = m_calc->findChild<QAbstractButton *>(QS("pbHyp"));
        shift->click();
        hyp->click();
        QVERIFY(shift->isChecked() && hyp->isChecked());
        m_calc->findChild<QAbstractButton *>(QS("pbSin"))->click();
        QVERIFY(!shift->isChecked());
        QCOMPARE(m_calc->findChild<QLineEdit *>(QS("input_display"))->text(), QS("asinh("));
    }

    // Outside decimal only whole numbers are shown, and 1/x was 0 for nearly all of them. With
    // Shift the key is nCm, which is right in every base.
    void testReciprocalNeedsDecimals()
    {
        const auto key = [this](const char *name) {
            return m_calc->findChild<QAbstractButton *>(QLatin1String(name));
        };
        auto *const shift = key("pbShift");
        auto *const reci = key("pbReci");
        auto *const input = m_calc->findChild<QLineEdit *>(QS("input_display"));
        auto *const display = m_calc->findChild<KCalcDisplay *>(QS("calc_display"));
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetNumeralMode"));

        const struct {
            const char *base;
            bool decimal;
            QStringList five, two;
            QString ten;
        } bases[] = {
            {"hexButton", false, {QS("pb5")}, {QS("pb2")}, QS("A")},
            {"decButton", true, {QS("pb5")}, {QS("pb2")}, QS("10")},
            {"octButton", false, {QS("pb5")}, {QS("pb2")}, QS("12")},
            {"binButton", false, {QS("pb1"), QS("pb0"), QS("pb1")}, {QS("pb1"), QS("pb0")}, QS("1010")},
        };
        for (const auto &b : bases) {
            key("pbAllClear")->click();
            key(b.base)->click();
            QCOMPARE(reci->isEnabled(), b.decimal);
            shift->click();
            QVERIFY(reci->isEnabled());
            shift->click();
            QCOMPARE(reci->isEnabled(), b.decimal);

            for (const QString &digit : b.five) {
                m_calc->findChild<QAbstractButton *>(digit)->click();
            }
            shift->click();
            reci->click(); // nCm
            QCOMPARE(reci->isEnabled(), b.decimal); // Shift went off
            for (const QString &digit : b.two) {
                m_calc->findChild<QAbstractButton *>(digit)->click();
            }
            key("pbEqual")->click();
            QCOMPARE(display->text().remove(QLatin1Char(' ')), b.ten);

            // The keys that are right on whole numbers stay.
            for (const char *const name : {"pbSqrt", "pbPercent", "pbPower", "pbSquare", "pbFactorial", "pbMod"}) {
                QVERIFY2(key(name)->isEnabled(), name);
            }
        }

        // The base changes while Shift is on.
        key("decButton")->click();
        shift->click();
        key("hexButton")->click();
        QVERIFY(shift->isChecked() && reci->isEnabled());
        shift->click();
        QVERIFY(!reci->isEnabled());

        // The other modes are always decimal.
        for (const char *const mode : {"slotSetScienceMode", "slotSetStatisticMode"}) {
            QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetNumeralMode"));
            key("hexButton")->click();
            QVERIFY(!reci->isEnabled());
            QVERIFY(QMetaObject::invokeMethod(m_calc.get(), mode));
            QVERIFY2(reci->isEnabled(), mode);
            input->clear();
            key("pb4")->click();
            reci->click();
            QCOMPARE(display->text(), QS("0,25"));
        }
    }

    // Outside decimal 7÷2 showed 3, but went on as 3.5: 7÷2×2 was 7, and 5÷2+5÷2 was 5. What is on
    // display is now what is calculated with, and the display tells when a fraction was dropped.
    void testOnlyIntegersOutsideDecimal()
    {
        const auto click = [this](const char *name) {
            m_calc->findChild<QAbstractButton *>(QLatin1String(name))->click();
        };
        auto *const input = m_calc->findChild<KCalcInputDisplay *>(QS("input_display"));
        auto *const display = m_calc->findChild<KCalcDisplay *>(QS("calc_display"));
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetNumeralMode"));
        const QString cut = QS("integer part");
        const struct {
            const char *base;
            QString line, result;
            bool isCut;
        } cases[] = {
            {"hexButton", QS("7÷2"), QS("3"), true},
            {"hexButton", QS("7÷2×2"), QS("6"), true},
            {"hexButton", QS("8÷2"), QS("4"), false},
            {"hexButton", QS("5÷2+5÷2"), QS("4"), true},
            {"hexButton", QS("∛(1B)"), QS("3"), false},
            {"hexButton", QS("1B0829⌄6"), QS("B"), false}, // computed as slightly more
            {"hexButton", QS("8000000000000000⌄3F"), QS("2"), false},
            {"hexButton", QS("8000000000000001⌄3F"), QS("2"), true},
            {"hexButton", QS("FFFFFFFFFFFFFFFF÷2"), QS("7FFFFFFFFFFFFFFF"), true},
            {"octButton", QS("7÷2×2"), QS("6"), true},
            {"binButton", QS("111÷10×10"), QS("110"), true},
            {"binButton", QS("1÷10-1"), QString(64, QLatin1Char('1')), true},
            {"decButton", QS("7÷2×2"), QS("7"), false},
            {"decButton", QS("7÷2"), QS("3,5"), false},
        };
        for (const auto &c : cases) {
            click("pbAllClear");
            click(c.base);
            input->insert(c.line);
            // the same while typing and after =
            for (int i = 0; i < 2; ++i) {
                QCOMPARE(display->text().remove(QLatin1Char(' ')), c.result);
                QCOMPARE(display->statusText(0), c.isCut ? cut : QString());
                click("pbEqual");
            }
        }

        // It goes with the result it is about.
        click("hexButton");
        for (const char *const next : {"pbClear", "pbAllClear", "pbPlus", "pb5"}) {
            click("pbAllClear");
            input->insert(QS("7÷2"));
            click("pbEqual");
            QCOMPARE(display->statusText(0), cut);
            QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "updateSettings")); // the result stays
            QCOMPARE(display->statusText(0), cut);
            click(next);
            QCOMPARE(display->statusText(0), QString());
        }
        click("pbAllClear");
        input->insert(QS("7÷2"));
        click("decButton");
        QCOMPARE(display->text(), QS("3")); // what was on display
        QCOMPARE(display->statusText(0), QString());

        // Nor is it left from a calculation that had it before.
        click("hexButton");
        click("pbAllClear");
        input->insert(QS("7÷2"));
        QCOMPARE(display->statusText(0), cut);
        input->insert(QS("÷0")); // Math error
        click("pbEqual");
        QCOMPARE(display->statusText(0), QString());
    }

    // Outside decimal 5-7 is FFFFFFFFFFFFFFFE. The line took that over for the next calculation,
    // where it was a huge positive number: 5-7 = +3 was 0, and so was 5 ± ±. It takes -2 now.
    void testNegativeResultsKeepTheirSign_data()
    {
        QTest::addColumn<QString>("base");
        QTest::addColumn<QString>("keys");
        QTest::addColumn<QString>("line"); // before =
        QTest::addColumn<QString>("result");
        const QString hex = QS("hexButton");
        const QString oct = QS("octButton");
        const QString bin = QS("binButton");
        const QString minus2 = QS("5 Minus 7 Equal ");
        QTest::newRow("plus") << hex << minus2 + QS("Plus 3") << QS("-2+3") << QS("1");
        QTest::newRow("minus") << hex << minus2 + QS("Minus 1") << QS("-2-1") << QS("FFFFFFFFFFFFFFFD");
        QTest::newRow("times") << hex << minus2 + QS("Multiplication 2") << QS("-2×2") << QS("FFFFFFFFFFFFFFFC");
        QTest::newRow("divided") << hex << minus2 + QS("Division 2") << QS("-2÷2") << QS("FFFFFFFFFFFFFFFF");
        QTest::newRow("square") << hex << minus2 + QS("Square") << QS("(-2)²") << QS("4");
        QTest::newRow("and") << hex << minus2 + QS("AND F") << QS("-2&F") << QS("E");
        QTest::newRow("= twice") << hex << minus2 + QS("Equal Plus 3") << QS("-2+3") << QS("1");
        QTest::newRow("memory") << hex << minus2 + QS("MemStore AllClear 3 Plus MemRecall") << QS("3+-2") << QS("1");
        QTest::newRow("two digits") << hex << QS("0 Minus 1 A Equal Plus 1 B") << QS("-1A+1B") << QS("1");
        QTest::newRow("smallest") << hex << QS("0 Minus 8") + QS(" 0").repeated(15) + QS(" Equal Plus 1") << QS("-8000000000000000+1")
                                  << QS("8000000000000001");
        QTest::newRow("octal") << oct << minus2 + QS("Plus 3") << QS("-2+3") << QS("1"); // Syntax error
        QTest::newRow("binary") << bin << QS("1 Minus 1 0 Equal Plus 1 1") << QS("-1+11") << QS("10");
        QTest::newRow("sign key") << hex << QS("5 PlusMinus") << QS("-5") << QS("FFFFFFFFFFFFFFFB");
        QTest::newRow("sign key, twice") << hex << QS("5 PlusMinus PlusMinus Plus 1") << QS("5+1") << QS("6");
        QTest::newRow("sign key, plus") << hex << QS("5 PlusMinus Plus 8") << QS("-5+8") << QS("3");
        QTest::newRow("sign key, octal") << oct << QS("5 PlusMinus Plus 6") << QS("-5+6") << QS("1");
        // these are not negative: they stay as they are on display
        QTest::newRow("positive") << hex << QS("7 Plus 8 Equal Plus 1") << QS("F+1") << QS("10");
        QTest::newRow("complement") << hex << QS("Cmp 5 Equal Plus 1") << QS("FFFFFFFFFFFFFFFA+1") << QS("FFFFFFFFFFFFFFFB");
        QTest::newRow("decimal") << QS("decButton") << minus2 + QS("Plus 3") << QS("-2+3") << QS("1");
        QTest::newRow("decimal, large") << QS("decButton") << QS("0 Minus 2 Power 6 6 Equal Division 2") << QS("-7,37869762948e+19÷2")
                                        << QS("-3,68934881474e+19");
        QTest::newRow("a number alone") << hex << QS("5") << QS("5") << QString();
    }

    void testNegativeResultsKeepTheirSign()
    {
        QFETCH(const QString, base);
        QFETCH(const QString, keys);
        QFETCH(const QString, line);
        QFETCH(const QString, result);
        const auto click = [this](const QString &name) {
            auto *button = m_calc->findChild<QAbstractButton *>(name);
            QVERIFY2(button && button->isEnabled(), qPrintable(name));
            button->click();
        };
        auto *const input = m_calc->findChild<QLineEdit *>(QS("input_display"));
        auto *const display = m_calc->findChild<KCalcDisplay *>(QS("calc_display"));
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetNumeralMode"));
        click(base);
        for (const QString &name : keys.split(QLatin1Char(' '))) {
            click(QS("pb") + name);
        }
        QCOMPARE(input->text().remove(QLatin1Char(' ')).remove(QChar(0x2009)), line);
        // the same while typing and after =
        QCOMPARE(display->text().remove(QLatin1Char(' ')), result);
        click(QS("pbEqual"));
        QCOMPARE(display->text().remove(QLatin1Char(' ')), result.isEmpty() ? line : result);
    }

    // 64 bits take 22 octal digits, but the line only took 21: 2^77 = showed 1000000000000000000000,
    // and + 1 after it was a Syntax error.
    void testOctalNumbersOf64Bits_data()
    {
        QTest::addColumn<QString>("keys");
        QTest::addColumn<QString>("result");
        const QString large = QS("2 Power 7 7 Equal "); // 2^63
        const QString largest = QS("1") + QS(" 7").repeated(21);
        QTest::newRow("typed") << largest + QS(" Minus 1") << QS("1777777777777777777776");
        QTest::newRow("after =") << large + QS("Plus 1") << QS("1000000000000000000001");
        QTest::newRow("complement") << QS("Cmp 5 Equal Plus 1") << QS("1777777777777777777773");
        QTest::newRow("memory") << large + QS("MemStore AllClear 1 Plus MemRecall") << QS("1000000000000000000001");
        QTest::newRow("sign key") << large + QS("PlusMinus Plus 1") << QS("1000000000000000000001"); // -2^63+1
        QTest::newRow("65 bits") << QS("2") + QS(" 0").repeated(21) << QS("Syntaxerror");
    }

    void testOctalNumbersOf64Bits()
    {
        QFETCH(const QString, keys);
        QFETCH(const QString, result);
        const auto click = [this](const QString &name) {
            auto *button = m_calc->findChild<QAbstractButton *>(name);
            QVERIFY2(button && button->isEnabled(), qPrintable(name));
            button->click();
        };
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetNumeralMode"));
        click(QS("octButton"));
        for (const QString &name : keys.split(QLatin1Char(' '))) {
            click(QS("pb") + name);
        }
        click(QS("pbEqual"));
        QCOMPARE(m_calc->findChild<KCalcDisplay *>(QS("calc_display"))->text().remove(QLatin1Char(' ')), result);
    }

    // Next to other windows, a tiling desktop can give less width than the keys need. The window then
    // took its minimum height too, and left the rest of its place empty.
    void testNarrowWindowKeepsItsHeight()
    {
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetNumeralMode"));
        QTest::qWait(20);
        const QSize smallest = m_calc->minimumSize();
        const QSize large = smallest + QSize(300, 300);
        const struct {
            QSize given, expected;
        } sizes[] = {
            {{smallest.width() - 50, large.height()}, {smallest.width(), large.height()}},
            {{large.width(), smallest.height() - 50}, {large.width(), smallest.height()}},
            {smallest - QSize(50, 50), smallest},
            {large, large},
        };
        for (const auto &size : sizes) {
            m_calc->resize(large + QSize(10, 10));
            m_calc->windowHandle()->setMinimumSize({}); // the desktop does not ask
            m_calc->windowHandle()->resize(size.given);
            QTRY_COMPARE(m_calc->size(), size.expected);
        }
    }

    // A result of more than 64 bits was 0 outside decimal. It is now its last 64 bits, and the
    // display tells it.
    void testLast64Bits_data()
    {
        QTest::addColumn<QString>("base");
        QTest::addColumn<bool>("twosComplement");
        QTest::addColumn<QString>("expression");
        QTest::addColumn<QString>("result");
        QTest::addColumn<QString>("note");
        const QString hex = QS("hexButton");
        const QString over = QS("last 64 bits");
        const QString max = QS("FFFFFFFFFFFFFFFF");
        QTest::newRow("largest") << hex << true << max + QS("+0") << max << QString();
        QTest::newRow("largest + 1") << hex << true << max + QS("+1") << QS("0") << over;
        QTest::newRow("largest + 2") << hex << true << max + QS("+2") << QS("1") << over;
        QTest::newRow("largest × 2") << hex << true << max + QS("×2") << QS("FFFFFFFFFFFFFFFE") << over;
        QTest::newRow("power") << hex << true << QS("2^40+5") << QS("5") << over;
        QTest::newRow("factorial") << hex << true << QS("15!") << QS("C5077D36B8C40000") << over;
        QTest::newRow("smallest") << hex << true << QS("0-8000000000000000") << QS("8000000000000000") << QString();
        QTest::newRow("smallest - 1") << hex << true << QS("0-8000000000000001") << QS("7FFFFFFFFFFFFFFF") << over;
        QTest::newRow("octal") << QS("octButton") << true << QS("2^100+3") << QS("3") << over;
        QTest::newRow("binary") << QS("binButton") << true << QS("10^1000000+1") << QS("1") << over;
        QTest::newRow("with a fraction") << hex << true << QS("5÷2+") + max << QS("1") << QS("integer part, last 64 bits");
        QTest::newRow("on the way only") << hex << true << max + QS("+2-2") << max << QString();
        QTest::newRow("negative") << hex << true << QS("5-7") << QS("FFFFFFFFFFFFFFFE") << QString();
        QTest::newRow("decimal") << QS("decButton") << true << QS("2^64+5") << QS("1,84467440737e+19") << QString();
        // Without two's complement: a sign, then 64 bits. This was 0 from 8000000000000000 on.
        QTest::newRow("sign, largest") << hex << false << max + QS("+0") << max << QString();
        QTest::newRow("sign, largest + 2") << hex << false << max + QS("+2") << QS("1") << over;
        QTest::newRow("sign, negative") << hex << false << QS("5-7") << QS("-2") << QString();
        QTest::newRow("sign, smallest") << hex << false << QS("0-") + max << QS("-") + max << QString();
        QTest::newRow("sign, smallest - 2") << hex << false << QS("0-") + max + QS("-2") << QS("-1") << over;
    }

    void testLast64Bits()
    {
        QFETCH(const QString, base);
        QFETCH(const bool, twosComplement);
        QFETCH(const QString, expression);
        QFETCH(const QString, result);
        QFETCH(const QString, note);
        const bool before = KCalcSettings::twosComplement();
        const auto restore = qScopeGuard([this, before] {
            KCalcSettings::setTwosComplement(before);
            QMetaObject::invokeMethod(m_calc.get(), "updateSettings");
        });
        KCalcSettings::setTwosComplement(twosComplement);
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "updateSettings"));
        auto *const input = m_calc->findChild<QLineEdit *>(QS("input_display"));
        auto *const display = m_calc->findChild<KCalcDisplay *>(QS("calc_display"));
        auto *const history = m_calc->findChild<QTextEdit *>(QS("calc_history"));
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetNumeralMode"));
        m_calc->findChild<QAbstractButton *>(base)->click();
        input->insert(expression);
        // the same while typing and after =
        for (int i = 0; i < 2; ++i) {
            QCOMPARE(display->text().remove(QLatin1Char(' ')).replace(QChar(0x2212), QLatin1Char('-')), result);
            QCOMPARE(display->statusText(0), note);
            m_calc->findChild<QAbstractButton *>(QS("pbEqual"))->click();
            if (i == 0) {
                const QString line = history->toPlainText().section(QLatin1Char('\n'), 0, 0);
                QVERIFY2(note.isEmpty() ? !line.contains(QLatin1Char('(')) : line.endsWith(QS(" (%1)").arg(note)), qPrintable(line));
            }
        }
        // It is about this result only: gone in the decimal modes, and with the next key.
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetScienceMode"));
        QCOMPARE(display->statusText(0), QString());
    }

    // What goes on after = is what was on display.
    void testLast64BitsAreCarriedOver()
    {
        const auto click = [this](const char *name) {
            m_calc->findChild<QAbstractButton *>(QLatin1String(name))->click();
        };
        auto *const input = m_calc->findChild<QLineEdit *>(QS("input_display"));
        auto *const display = m_calc->findChild<KCalcDisplay *>(QS("calc_display"));
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetNumeralMode"));
        click("hexButton");
        input->insert(QS("FFFFFFFFFFFFFFFF+4"));
        click("pbEqual");
        click("pbPlus");
        QCOMPARE(input->text(), QS("3+"));
        click("pb2");
        QCOMPARE(display->text(), QS("5"));
        QCOMPARE(display->statusText(0), QString());
    }

    // The other bases, and the bits, show the same 64 bits. In decimal the display has the whole
    // number, so that the small values tell by themselves that they have only the end of it.
    void testLast64BitsInTheOtherBases()
    {
        auto *const input = m_calc->findChild<QLineEdit *>(QS("input_display"));
        auto *const bits = m_calc->findChild<KCalcBitset *>(QS("mBitset"));
        const auto values = [this] {
            QStringList list;
            for (const QLabel *label : m_calc->findChildren<QLabel *>()) {
                if (label->parentWidget()->inherits("KCalcNumeralSystemLabel") && label->isVisible() && !label->text().startsWith(QLatin1Char('<'))) {
                    list << label->text();
                }
            }
            return list.join(QLatin1Char('|'));
        };
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetNumeralMode"));
        m_calc->findChild<QAbstractButton *>(QS("decButton"))->click();
        input->insert(QS("2^64+5"));
        QCOMPARE(values(), QS("…5|…5|…101"));
        QCOMPARE(bits->getValue(), 5);
        input->setText(QS("2+3")); // the same bits, but all of them
        QCOMPARE(values(), QS("5|5|101"));
        input->clear();
        input->insert(QS("1÷0"));
        QVERIFY2(!values().contains(QChar(0x2026)), qPrintable(values()));

        input->clear();
        m_calc->findChild<QAbstractButton *>(QS("hexButton"))->click();
        input->insert(QS("FFFFFFFFFFFFFFFF+6"));
        QCOMPARE(values(), QS("5|5|101"));
        QCOMPARE(bits->getValue(), 5);

        // Too large in hexadecimal, but not once read in decimal.
        auto *const display = m_calc->findChild<KCalcDisplay *>(QS("calc_display"));
        input->setText(QS("9999999999999999×100"));
        QCOMPARE(display->statusText(0), QS("last 64 bits"));
        m_calc->findChild<QAbstractButton *>(QS("decButton"))->click();
        QCOMPARE(display->statusText(0), QString());
    }

    // The size of "integer part" does not follow the one of the result, and they never touch.
    void testIntegerPartStaysReadable()
    {
        auto *const input = m_calc->findChild<QLineEdit *>(QS("input_display"));
        auto *const display = m_calc->findChild<KCalcDisplay *>(QS("calc_display"));
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetNumeralMode"));
        m_calc->findChild<QAbstractButton *>(QS("binButton"))->click();
        for (const QSize &size : {m_calc->minimumSize(), QSize(560, 700), QSize(950, 1000)}) {
            m_calc->resize(size.expandedTo(m_calc->minimumSize()));
            input->clear();
            input->insert(QS("11÷10"));
            QTest::qWait(20);
            const QRect place = display->statusRect();
            const auto drawn = [display, place] {
                return display->grab().toImage().copy(place);
            };
            const QImage expected = drawn();
            QVERIFY(place.height() > 5 && display->rect().contains(place));
            for (int digits = 2; digits <= 64; ++digits) {
                input->clear();
                input->insert(QString(digits, QLatin1Char('1')) + QS("÷10"));
                QCOMPARE(display->statusText(0), QS("integer part"));
                QCOMPARE(display->statusRect(), place);
                QVERIFY2(drawn() == expected, qPrintable(QString::number(digits)));
            }
            input->clear();
            QVERIFY(drawn() != expected);
        }
    }

    // Cmp 1 was 1.84467440737e+19 in decimal, where 5 - 7, the same 64 bits, is -2.
    void testBitwiseKeysNeedIntegers()
    {
        const auto press = [this](const QStringList &names) {
            for (const QString &name : names) {
                m_calc->findChild<QAbstractButton *>(QS("pb") + name)->click();
            }
        };
        auto *const display = m_calc->findChild<KCalcDisplay *>(QS("calc_display"));
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetNumeralMode"));
        m_calc->findChild<QAbstractButton *>(QS("decButton"))->click();

        const struct {
            QString key, whole;
        } keys[] = {{QS("AND"), QS("2")}, {QS("OR"), QS("7")}, {QS("XOR"), QS("5")}};
        for (const auto &k : keys) {
            press({QS("AllClear"), QS("2"), QS("Period"), QS("5"), k.key, QS("2")});
            QCOMPARE(display->text(), QString()); // no 0 while typing either
            press({QS("Equal")});
            QCOMPARE(display->text(), QS("Math error"));

            press({QS("AllClear"), QS("6"), k.key, QS("3"), QS("Equal")});
            QCOMPARE(display->text(), k.whole);
        }
    }

    void testComplementHasASignInDecimal()
    {
        const auto key = [this](const QString &name) {
            m_calc->findChild<QAbstractButton *>(name)->click();
        };
        auto *const display = m_calc->findChild<KCalcDisplay *>(QS("calc_display"));
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetNumeralMode"));

        const struct {
            QString base;
            QStringList keys;
            QString result;
        } results[] = {
            {QS("decButton"), {QS("Cmp"), QS("1")}, QS("-2")},
            {QS("decButton"), {QS("5"), QS("Minus"), QS("7")}, QS("-2")},
            {QS("decButton"), {QS("Cmp"), QS("2"), QS("4"), QS("5")}, QS("-246")},
            {QS("decButton"), {QS("Cmp"), QS("5"), QS("AND"), QS("2"), QS("5"), QS("5")}, QS("250")},
            {QS("hexButton"), {QS("Cmp"), QS("1")}, QS("FFFFFFFFFFFFFFFE")},
            {QS("hexButton"), {QS("5"), QS("Minus"), QS("7")}, QS("FFFFFFFFFFFFFFFE")},
            {QS("hexButton"), {QS("Cmp"), QS("1"), QS("Rsh"), QS("4")}, QS("FFFFFFFFFFFFFFF")},
            {QS("octButton"), {QS("Cmp"), QS("1")}, QS("1777777777777777777776")},
            {QS("binButton"), {QS("Cmp"), QS("1")}, QString(63, QLatin1Char('1')) + QLatin1Char('0')},
        };
        for (const auto &r : results) {
            key(QS("pbAllClear"));
            key(r.base);
            for (const QString &name : r.keys) {
                key(QS("pb") + name);
            }
            key(QS("pbEqual"));
            QCOMPARE(display->text().remove(QLatin1Char(' ')), r.result);
        }

        // It goes on as any negative result does, and back to where it came from.
        key(QS("pbAllClear"));
        key(QS("decButton"));
        for (const char *const name : {"Cmp", "5", "Equal", "Plus", "6", "Equal"}) {
            key(QS("pb") + QLatin1String(name));
        }
        QCOMPARE(display->text(), QS("0"));
        for (const char *const name : {"AllClear", "Cmp", "5", "Equal", "MemStore", "AllClear", "Cmp", "MemRecall", "Equal"}) {
            key(QS("pb") + QLatin1String(name));
        }
        QCOMPARE(display->text(), QS("5"));

        for (const char *const name : {"AllClear", "Cmp", "0", "Period", "5", "Equal"}) { // no bits to turn over
            key(QS("pb") + QLatin1String(name));
        }
        QCOMPARE(display->text(), QS("Math error"));

        // Up to the ends of the 64 bits, and with a number written without a sign.
        const auto type = [&key](const QString &digits) {
            for (const QChar digit : digits) {
                key(QS("pb") + digit);
            }
        };
        const struct {
            QString number, added, sum;
        } ends[] = {
            {QS("0"), QS("1"), QS("0")},
            {QS("9223372036854775807"), QS("9223372036854775807"), QS("-1")},
            {QS("9223372036854775808"), QS("1"), QS("9,22337203685e+18")},
            {QS("18446744073709551370"), QS("0"), QS("245")},
            {QS("18446744073709551615"), QS("0"), QS("0")},
        };
        for (const auto &e : ends) {
            key(QS("pbAllClear"));
            key(QS("pbCmp"));
            type(e.number);
            key(QS("pbPlus"));
            type(e.added);
            key(QS("pbEqual"));
            QCOMPARE(display->text(), e.sum);
        }
    }

    void testTypingSwitchesShiftOff()
    {
        auto *const shift = m_calc->findChild<QAbstractButton *>(QS("pbShift"));
        auto *const input = m_calc->findChild<QLineEdit *>(QS("input_display"));

        // Through the shortcut of a key. S stands for sin, so asin here.
        shift->click();
        QTest::keyClick(m_calc->windowHandle(), Qt::Key_S);
        QTRY_VERIFY(!shift->isChecked());
        QCOMPARE(input->text(), QS("asin("));

        // Backspace held with Shift is not the shortcut of a key: keyPressEvent() handles it.
        shift->click();
        QTest::keyClick(m_calc->windowHandle(), Qt::Key_Backspace, Qt::ShiftModifier);
        QVERIFY(input->text() != QS("asin(") && !shift->isChecked());

        // Straight into the input line, when it has the focus: no key is clicked then.
        m_calc->findChild<QAbstractButton *>(QS("pbAllClear"))->click();
        input->setFocus();
        shift->click();
        QTest::keyClick(m_calc->windowHandle(), Qt::Key_Left);
        QVERIFY(shift->isChecked()); // moving the cursor types nothing
        QTest::keyClick(m_calc->windowHandle(), Qt::Key_7);
        QCOMPARE(input->text(), QS("7"));
        QVERIFY(!shift->isChecked());
    }

    void testShiftStoresAConstant()
    {
        const auto key = [this](const char *name) {
            return m_calc->findChild<QAbstractButton *>(QLatin1String(name));
        };
        const auto restore = qScopeGuard([]() {
            KCalcSettings::setValueConstant(0, QS("0"));
        });
        for (const char *const name : {"pb4", "pbPlus", "pb2"}) {
            key(name)->click();
        }
        key("pbShift")->click();
        key("pbC1")->click();
        QCOMPARE(KCalcSettings::valueConstant(0), QS("6"));
        key("pbAllClear")->click();
        key("pbC1")->click();
        QCOMPARE(m_calc->findChild<QLineEdit *>(QS("input_display"))->text(), QS("6"));
    }

    // The text of the display was stored, with its groups of digits: "Syntax error" once recalled.
    void testSeventhConstant()
    {
        auto *const input = m_calc->findChild<KCalcInputDisplay *>(QS("input_display"));
        auto *const c6 = m_calc->findChild<QAbstractButton *>(QS("pbC6"));
        auto *const c7 = m_calc->findChild<QAbstractButton *>(QS("pbC7"));
        QVERIFY(c7);
        const QString name = KCalcSettings::nameConstant(6);
        const QString value = KCalcSettings::valueConstant(6);
        const QString sixth = KCalcSettings::valueConstant(5);
        const auto restore = qScopeGuard([&]() {
            KCalcSettings::setNameConstant(6, name);
            KCalcSettings::setValueConstant(6, value);
            QMetaObject::invokeMethod(m_calc.get(), "slotConstantsShow", Q_ARG(bool, false));
            input->reset(true);
        });
        QCOMPARE(name, QS("C7"));
        QCOMPARE(value, QS("0"));
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetScienceMode"));
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotConstantsShow", Q_ARG(bool, true)));
        QCoreApplication::processEvents();
        QVERIFY(c7->isVisible());
        QCOMPARE(c7->text(), QS("C7"));
        QCOMPARE(c7->x(), c6->x());
        QVERIFY(c7->y() > c6->geometry().bottom());
        QCOMPARE(c7->styleSheet(), c6->styleSheet()); // the colour of its family

        input->reset(true);
        input->insert(QS("2×21"));
        m_calc->findChild<QAbstractButton *>(QS("pbEqual"))->click();
        m_calc->findChild<QAbstractButton *>(QS("pbShift"))->click();
        c7->click();
        QCOMPARE(KCalcSettings::valueConstant(6), QS("42"));
        QCOMPARE(KCalcSettings::valueConstant(5), sixth);
        input->reset(true);
        c7->click();
        QCOMPARE(input->text(), QS("42"));

        // Its line on the settings page.
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "showSettings"));
        auto *const dialog = KConfigDialog::exists(QS("settings"));
        QVERIFY(dialog);
        const auto close = qScopeGuard([dialog]() {
            delete dialog;
        });
        auto *const field = dialog->findChild<QLineEdit *>(QS("kcfg_valueConstant6"));
        QVERIFY(field);
        QCOMPARE(field->text(), QS("42"));
        const QMenu *const predefined = dialog->findChild<QPushButton *>(QS("pushButton6"))->menu();
        QVERIFY(predefined);
        for (QAction *const constant : predefined->findChildren<QAction *>()) {
            if (constant->data().isValid() && constant->text() == QS("Standard Atmosphere")) {
                constant->trigger();
            }
        }
        QCOMPARE(field->text(), QS("101325"));
        QCOMPARE(dialog->findChild<QLineEdit *>(QS("kcfg_nameConstant6"))->text(), QS("atm"));
        QVERIFY(dialog->findChild<QLineEdit *>(QS("kcfg_valueConstant5"))->text() != QS("101325"));
    }

    // Alt+1 to Alt+7 were declared, and erased when the keys got their text.
    void testConstantShortcuts()
    {
        auto *const input = m_calc->findChild<KCalcInputDisplay *>(QS("input_display"));
        QStringList names;
        QStringList values;
        for (int i = 0; i < 7; ++i) {
            names << KCalcSettings::nameConstant(i);
            values << KCalcSettings::valueConstant(i);
            KCalcSettings::setValueConstant(i, QString::number(11 * (i + 1)));
        }
        const auto restore = qScopeGuard([&]() {
            for (int i = 0; i < 7; ++i) {
                KCalcSettings::setNameConstant(i, names.at(i));
                KCalcSettings::setValueConstant(i, values.at(i));
            }
            QMetaObject::invokeMethod(m_calc.get(), "changeButtonNames");
            QMetaObject::invokeMethod(m_calc.get(), "slotConstantsShow", Q_ARG(bool, false));
            QMetaObject::invokeMethod(m_calc.get(), "slotSetScienceMode");
            input->reset(true);
        });
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetScienceMode"));
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotConstantsShow", Q_ARG(bool, true)));
        activate(m_calc.get());
        const auto press = [&](int i) {
            QTest::keyClick(m_calc->windowHandle(), static_cast<Qt::Key>(Qt::Key_1 + i), Qt::AltModifier);
        };
        for (const bool inTheLine : {false, true}) {
            for (int i = 0; i < 7; ++i) {
                input->reset(true);
                if (inTheLine) {
                    QTest::mouseClick(input, Qt::LeftButton);
                    QVERIFY(input->hasFocus());
                }
                press(i);
                QTRY_COMPARE(input->text(), QString::number(11 * (i + 1)));
            }
        }

        // Another name for the key, then Shift on and off: the shortcut stays.
        KCalcSettings::setNameConstant(6, QS("atm"));
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "changeButtonNames"));
        m_calc->findChild<QAbstractButton *>(QS("pbShift"))->click();
        m_calc->findChild<QAbstractButton *>(QS("pbShift"))->click();
        auto *const c7 = m_calc->findChild<QAbstractButton *>(QS("pbC7"));
        QCOMPARE(c7->text(), QS("atm"));
        input->reset(true);
        press(6);
        QTRY_COMPARE(input->text(), QS("77"));

        // Shown while Ctrl is held, as for the other keys.
        QTest::keyPress(m_calc.get(), Qt::Key_Control);
        QCOMPARE(c7->text(), QKeySequence(QS("Alt+7")).toString(QKeySequence::NativeText));
        QTest::keyRelease(m_calc.get(), Qt::Key_Control);
        QCOMPARE(c7->text(), QS("atm"));

        // Nothing where the keys are hidden.
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetSimpleMode"));
        input->reset(true);
        input->clearFocus(); // in the line, Alt+1 types a 1
        press(0);
        QCoreApplication::processEvents();
        QCOMPARE(input->text(), QString());
    }

    void testConstantsKeepTheirValue_data()
    {
        QTest::addColumn<QString>("before"); // in C1
        QTest::addColumn<QString>("steps");
        QTest::addColumn<QString>("stored");
        QTest::addColumn<QString>("line"); // once recalled
        QTest::addColumn<QString>("result"); // of the line and the last steps
        const QString store = QS(" Shift C1 AllClear C1");
        QTest::newRow("exact") << QS("0") << QS("9 8 Division 5 7") + store + QS(" | Multiplication 3") << QS("1.719298245614035087719") << QS("1,71929824561")
                               << QS("5,15789473684");
        QTest::newRow("number alone") << QS("0") << QS("1 2 3 4 5 Period 5") + store + QS(" | Plus 1") << QS("12345.5") << QS("12 345,5") << QS("12346,5");
        QTest::newRow("negative") << QS("0") << QS("5 Minus 8") + store + QS(" | Square") << QS("-3") << QS("-3") << QS("9");
        QTest::newRow("complex") << QS("0") << QS("1 Plus 2 I Shift C1 AllClear 2 Multiplication C1 |") << QS("1+2i") << QS("2×(1+2i)") << QS("2+4i");
        // What is no number leaves the constant as it was.
        QTest::newRow("after an error") << QS("7") << QS("1 Division 0 Equal") + store + QS(" | Plus 1") << QS("7") << QS("7") << QS("8");
        QTest::newRow("unfinished") << QS("7") << QS("5 Plus") + store + QS(" | Plus 1") << QS("7") << QS("7") << QS("8");
        QTest::newRow("malformed") << QS("7+)") << QS("C1") + store + QS(" |") << QS("7+)") << QS("7+)") << QString();
        QTest::newRow("no number") << QS("Math error") << QS("5 Equal AllClear C1") + store + QS(" |") << QS("Math error") << QS("Math error") << QString();
        // From the settings, or from versions 1.0 and 1.1.
        QTest::newRow("expression") << QS("2π") << QS("C1 | Multiplication 3") << QS("2π") << QS("2π") << QS("18,8495559215");
        QTest::newRow("with groups") << QS("1.719\u202f298\u202f245\u202f61") << QS("C1 | Multiplication 3") << QS("1.719\u202f298\u202f245\u202f61")
                                     << QS("1,71929824561") << QS("5,15789473683");
    }

    void testConstantsKeepTheirValue()
    {
        QFETCH(QString, before);
        QFETCH(QString, steps);
        QFETCH(QString, stored);
        QFETCH(QString, line);
        QFETCH(QString, result);
        const auto restore = qScopeGuard([]() {
            KCalcSettings::setValueConstant(0, QS("0"));
        });
        KCalcSettings::setValueConstant(0, before);
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetScienceMode"));
        const QStringList names = QS("AllClear ").append(steps).split(QLatin1Char(' '));
        for (const QString &name : names) {
            if (name == QLatin1Char('|')) {
                QCOMPARE(KCalcSettings::valueConstant(0), stored);
                QCOMPARE(m_calc->findChild<QLineEdit *>(QS("input_display"))->text(), line);
                continue;
            }
            auto *const key = m_calc->findChild<QAbstractButton *>(QS("pb") + name);
            QVERIFY2(key, qPrintable(name));
            key->click();
        }
        QCOMPARE(m_calc->findChild<KCalcDisplay *>()->text().remove(QChar(0x202f)), result);
    }

    // Simple mode hides Shift: it must not come back pressed but without effect.
    void testShiftIsOffAfterSimpleMode()
    {
        auto *const shift = m_calc->findChild<QAbstractButton *>(QS("pbShift"));
        const QString root = label(QS("pbSqrt"));
        shift->click();
        QVERIFY(label(QS("pbSqrt")) != root);
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetSimpleMode"));
        QCOMPARE(label(QS("pbSqrt")), root);
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetScienceMode"));
        QVERIFY(!shift->isChecked());
        shift->click();
        QVERIFY(label(QS("pbSin")) != QS("sin"));
    }

    void testMemoryKeysFollowTheMemory()
    {
        const auto key = [this](const char *name) {
            return m_calc->findChild<QAbstractButton *>(QLatin1String(name));
        };
        auto *const input = m_calc->findChild<QLineEdit *>(QS("input_display"));
        QVERIFY(!key("pbMemRecall")->isEnabled() && !key("pbMemClear")->isEnabled());
        QVERIFY(key("pbMemStore")->isEnabled() && key("pbMemPlusMinus")->isEnabled());

        input->insert(QS("5+3"));
        key("pbMemStore")->click();
        QVERIFY(key("pbMemRecall")->isEnabled() && key("pbMemClear")->isEnabled());
        key("pbAllClear")->click(); // clears the display, not the memory
        QVERIFY(key("pbMemRecall")->isEnabled());
        key("pbMemRecall")->click();
        QCOMPARE(input->text(), QS("8"));

        key("pbMemClear")->click();
        QVERIFY(!key("pbMemRecall")->isEnabled() && !key("pbMemClear")->isEnabled());

        key("pbAllClear")->click();
        input->insert(QS("0")); // a stored zero is a memory too
        key("pbMemPlusMinus")->click();
        QVERIFY(key("pbMemRecall")->isEnabled() && key("pbMemClear")->isEnabled());
    }

    // MR wrote the memory in decimal whatever the base: 1B came back as 27, read as hexadecimal
    // (https://bugs.kde.org/show_bug.cgi?id=498233).
    void testMemoryIsRecalledInTheCurrentBase_data()
    {
        QTest::addColumn<QString>("stored"); // an expression, in decimal
        QTest::addColumn<QString>("base");
        QTest::addColumn<QString>("recalled");
        QTest::addColumn<QString>("plusThree");
        QTest::newRow("hex") << QS("27") << QS("hexButton") << QS("1B") << QS("1E");
        QTest::newRow("oct") << QS("27") << QS("octButton") << QS("33") << QS("36");
        QTest::newRow("bin") << QS("27") << QS("binButton") << QS("11011") << QS("11110");
        QTest::newRow("dec") << QS("27") << QS("decButton") << QS("27") << QS("30");
        QTest::newRow("zero") << QS("0") << QS("hexButton") << QS("0") << QS("3");
        // With a sign: FFFFFFFFFFFFFFE5, as in the display, would be read as 2^64-27.
        QTest::newRow("negative") << QS("0-27") << QS("hexButton") << QS("-1B") << QS("FFFFFFFFFFFFFFE8");
        QTest::newRow("small negative") << QS("0-2") << QS("hexButton") << QS("-2") << QS("1");
        // Whole numbers only in these bases, as in the display.
        QTest::newRow("fraction, hex") << QS("3,7") << QS("hexButton") << QS("3") << QS("6");
        QTest::newRow("negative fraction, hex") << QS("0-3,7") << QS("hexButton") << QS("-3") << QS("0");
        QTest::newRow("fraction, dec") << QS("3,7") << QS("decButton") << QS("3,7") << QS("6,7");
        QTest::newRow("64 bits") << QS("2^64-1") << QS("hexButton") << QS("FFFFFFFFFFFFFFFF") << QString();
        // Too large for these bases: refused, rather than recalled as something else.
        QTest::newRow("65 bits") << QS("2^64") << QS("hexButton") << QString() << QString();
    }

    void testMemoryIsRecalledInTheCurrentBase()
    {
        QFETCH(const QString, stored);
        QFETCH(const QString, base);
        QFETCH(const QString, recalled);
        QFETCH(const QString, plusThree);
        const auto click = [this](const QString &name) {
            m_calc->findChild<QAbstractButton *>(name)->click();
        };
        auto *const input = m_calc->findChild<QLineEdit *>(QS("input_display"));
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetNumeralMode"));
        click(QS("decButton"));
        input->insert(stored);
        click(QS("pbMemStore"));
        click(QS("pbAllClear"));

        click(base);
        click(QS("pbMemRecall"));
        if (recalled.isEmpty()) {
            click(QS("pbEqual"));
            QCOMPARE(m_calc->findChild<KCalcDisplay *>(QS("calc_display"))->text(), QS("Syntax error"));
            return;
        }
        QCOMPARE(input->text(), recalled);

        if (!plusThree.isEmpty()) {
            click(QS("pbAllClear"));
            input->insert(base == QS("binButton") ? QS("11+") : QS("3+"));
            click(QS("pbMemRecall"));
            click(QS("pbEqual"));
            QCOMPARE(m_calc->findChild<KCalcDisplay *>(QS("calc_display"))->text().remove(QLatin1Char(' ')), plusThree);
        }

        // The memory itself is untouched: back in decimal, nothing was lost.
        click(QS("pbAllClear"));
        click(QS("decButton"));
        click(QS("pbMemRecall"));
        if (stored.toInt() != 0 || stored.contains(QLatin1Char(','))) { // else the expression, not its value
            QCOMPARE(input->text(), QString(stored).replace(QS("0-"), QS("-")));
        }
    }

    // The engine used to work with no more digits than the display shows, so that rounding errors
    // showed there. The expected values were computed apart, with GNU bc.
    void testEveryDigitShownIsRight_data()
    {
        QTest::addColumn<QString>("mode");
        QTest::addColumn<QString>("key"); // the angle unit or the base
        QTest::addColumn<int>("precision");
        QTest::addColumn<QString>("expression");
        QTest::addColumn<QString>("expected");
        const QString science = QS("slotSetScienceMode");
        const QString numeral = QS("slotSetNumeralMode");
        const QString rad = QS("radRadio");
        const QString hex = QS("hexButton");
        QTest::newRow("ln") << science << rad << 12 << QS("ln(1,0001)") << QS("9,99950003333e-05");
        QTest::newRow("cancellation") << science << rad << 12 << QS("√(100000001)-10000") << QS("4,9999999875e-05");
        QTest::newRow("cos, large angle") << science << rad << 12 << QS("cos(71067+675,115)") << QS("0,761506156174");
        QTest::newRow("tan, large angle") << science << rad << 12 << QS("tan(320,138×27,645×(449,325+99981))") << QS("-20,4396083158");
        QTest::newRow("30 digits") << science << rad << 30 << QS("ln(1,0001)") << QS("9,99950003333083353331666809511e-05");
        // These bases drop what follows the decimal separator: just below B would show as A.
        QTest::newRow("sixth root, hex") << numeral << hex << 12 << QS("1B0829⌄6") << QS("B");
    }

    void testEveryDigitShownIsRight()
    {
        QFETCH(const QString, mode);
        QFETCH(const QString, key);
        QFETCH(const int, precision);
        QFETCH(const QString, expression);
        QFETCH(const QString, expected);
        const auto before = KCalcSettings::precision();
        const auto restore = qScopeGuard([this, before] {
            KCalcSettings::setPrecision(before);
            QMetaObject::invokeMethod(m_calc.get(), "updateSettings");
        });
        KCalcSettings::setPrecision(precision);
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "updateSettings"));
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), mode.toLatin1().constData()));
        m_calc->findChild<QAbstractButton *>(key)->click();

        m_calc->findChild<QLineEdit *>(QS("input_display"))->insert(expression);
        m_calc->findChild<QAbstractButton *>(QS("pbEqual"))->click();
        QString shown = m_calc->findChild<KCalcDisplay *>(QS("calc_display"))->text();
        shown.remove(QChar(0x202f)); // the grouping, tested elsewhere
        QCOMPARE(shown, expected);
    }

    // The result used to move to the input line and leave the display empty
    // (https://bugs.kde.org/show_bug.cgi?id=523440). Now it stays, and the line shows the
    // calculation, but every key must go on as if the line held the result: it does.
    void testResultStaysAfterEqual()
    {
        const auto click = [this](const char *name) {
            m_calc->findChild<QAbstractButton *>(QLatin1String(name))->click();
        };
        auto *const input = m_calc->findChild<KCalcInputDisplay *>(QS("input_display"));
        auto *const result = m_calc->findChild<KCalcDisplay *>(QS("calc_display"));
        const auto calculate = [&]() {
            for (const char *const name : {"pbAllClear", "pb1", "pb2", "pbPlus", "pb3", "pb0", "pbEqual"}) {
                click(name);
            }
            QCOMPARE(input->shownExpression(), QS("12+30 ="));
            QCOMPARE(result->text(), QS("42"));
            QCOMPARE(input->text(), QS("42")); // what the next key finds
        };
        calculate();

        QApplication::clipboard()->clear();
        QTest::keyClick(m_calc->windowHandle(), Qt::Key_C, Qt::ControlModifier);
        QTRY_COMPARE(QApplication::clipboard()->text(), QS("42"));

        click("pbEqual"); // nothing more to do
        QCOMPARE(input->shownExpression(), QS("12+30 ="));
        click("pbShift"); // not a key that calculates
        QCOMPARE(input->shownExpression(), QS("12+30 ="));
        click("pbShift");

        const struct {
            const char *key;
            QString line, result;
        } next[] = {
            {"pb7", QS("7"), QString()},
            {"pbMultiplication", QS("42×"), QString()},
            {"pbSquare", QS("42²"), QS("1764")},
            {"pbPlusMinus", QS("-42"), QString()},
            {"pbBackspace", QS("4"), QString()},
            {"pbClear", QString(), QString()},
            {"pbMemStore", QS("M =42"), QString()},
        };
        for (const auto &n : next) {
            calculate();
            click(n.key);
            QVERIFY(input->shownExpression().isEmpty());
            QCOMPARE(input->text(), n.line);
            QString shown = result->text();
            QCOMPARE(shown.remove(QChar(0x202F)), n.result); // digit grouping
        }

        calculate();
        input->setFocus(); // about to be edited
        QVERIFY(input->shownExpression().isEmpty());
        QCOMPARE(input->text(), QS("42"));
        QTest::keyClick(m_calc->windowHandle(), Qt::Key_1);
        QCOMPARE(input->text(), QS("421"));
        QVERIFY(result->text().isEmpty());

        // Drawn, not only known: the line differs from the one that just holds the result.
        calculate();
        const QImage expression = input->grab().toImage();
        input->showExpression(QString());
        QVERIFY(input->grab().toImage() != expression);

        click("pbAllClear"); // an error stays an error
        input->insert(QS("1÷0"));
        click("pbEqual");
        QVERIFY(input->shownExpression().isEmpty());
        click("pbAllClear"); // and nothing gives nothing
        click("pbEqual");
        QVERIFY(input->shownExpression().isEmpty());

        // Even when the result, on 64 bits, is more than the line can read back.
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetNumeralMode"));
        click("octButton");
        click("pbAllClear");
        input->insert(QS("5-7"));
        const QString before = result->text();
        QVERIFY(!before.isEmpty());
        click("pbEqual");
        QCOMPARE(input->shownExpression(), QS("5-7 ="));
        QCOMPARE(result->text(), before);
    }

    // After =, or from the memory, the next key only found the digits on display: 1÷3 = ×3 = gave
    // 0,999999999999 (https://bugs.kde.org/show_bug.cgi?id=529453). The values were computed apart.
    void testResultsKeepTheirValue_data()
    {
        QTest::addColumn<QString>("steps"); // keys, or text typed in the line between quotes
        QTest::addColumn<QString>("line");
        QTest::addColumn<QString>("expected");
        QTest::addColumn<int>("digits"); // shown in the end, 12 until then
        QTest::newRow("third") << QS("1 Division 3 Equal Multiplication 3") << QS("0,333333333333×3") << QS("1") << 12;
        QTest::newRow("root") << QS("'√2' Equal Square") << QS("1,41421356237²") << QS("2") << 12;
        QTest::newRow("large") << QS("'123456789×123456789' Equal '-15241578750190520'") << QString() << QS("1") << 12;
        QTest::newRow("grouped") << QS("'10000÷3' Equal Multiplication 3") << QS("3 333,33333333×3") << QS("10000") << 12;
        QTest::newRow("negative") << QS("'0-1÷3' Equal Multiplication 3") << QS("-0,333333333333×3") << QS("-1") << 12;
        QTest::newRow("sign") << QS("1 Division 3 PlusMinus Multiplication 3") << QS("-0,333333333333×3") << QS("-1") << 12;
        QTest::newRow("sign twice") << QS("1 Division 3 PlusMinus PlusMinus Multiplication 3") << QS("0,333333333333×3") << QS("1") << 12;
        QTest::newRow("function") << QS("'1+1÷3000000000' Equal Ln") << QS("ln(1,00000000033)") << QS("3,33333333278e-10") << 12;
        QTest::newRow("chained") << QS("1 Division 3 Equal Division 3 Equal Multiplication 9") << QS("0,111111111111×9") << QS("1") << 12;
        QTest::newRow("huge") << QS("9 Power 9 Power 9 Equal Division 9") << QS("4,28124773176e+369693099÷9") << QS("4,75694192417e+369693098") << 12;
        QTest::newRow("huge, changed") << QS("9 Power 9 Power 9 Equal Backspace") << QS("4,28124773176e+36969309") << QS("4,28124773176e+36969309") << 12;
        QTest::newRow("chained powers") << QS("2 Power 3 Power 2") << QS("2^3^2") << QS("512") << 12;
        QTest::newRow("power of a power") << QS("2 Power 3 Equal Power 2") << QS("8^2") << QS("64") << 12;
        QTest::newRow("complex") << QS("'√2+√3×i' Equal '-√2-√3×i'") << QS("1,41421356237+1,73205080757i-√2-√3×i") << QS("0") << 12;
        QTest::newRow("statistics") << QS("1 Dat 1 Dat 2 Dat Mean Multiplication 3") << QS("1,33333333333×3") << QS("4") << 12;
        QTest::newRow("memory") << QS("1 Division 3 MemStore AllClear MemRecall Multiplication 3") << QS("0,333333333333×3") << QS("1") << 12;
        QTest::newRow("memory, after =") << QS("1 Division 3 Equal MemStore 3 Multiplication MemRecall") << QS("3×0,333333333333") << QS("1") << 12;
        QTest::newRow("memory, twice") << QS("'√2' MemStore AllClear MemRecall Multiplication MemRecall") << QS("1,41421356237×1,41421356237") << QS("2") << 12;
        QTest::newRow("two values") << QS("'√2' MemStore AllClear '√3' Equal Multiplication MemRecall Minus '√6'") << QS("1,73205080757×1,41421356237-√6")
                                    << QS("0") << 12;
        // Changed by hand, it is what the line says and nothing else.
        QTest::newRow("shortened") << QS("1 Division 3 Equal Backspace Multiplication 3") << QS("0,33333333333×3") << QS("0,99999999999") << 12;
        QTest::newRow("last digit") << QS("1 Division 3 Equal Backspace '4' Multiplication 3") << QS("0,333333333334×3") << QS("1,000000000002") << 20;
        QTest::newRow("lengthened") << QS("1 Division 3 Equal '3' Multiplication 3") << QS("0,3333333333333×3") << QS("0,9999999999999") << 20;
        QTest::newRow("exponent") << QS("1 Division 3 Equal 'e2' Multiplication 3") << QS("0,333333333333e2×3") << QS("99,9999999999") << 12;
        QTest::newRow("typed again") << QS("1 Division 3 Equal AllClear '0,333333333333' Multiplication 3") << QS("0,333333333333×3") << QS("0,999999999999")
                                     << 12;
        QTest::newRow("typed before") << QS("1 Division 3 Equal Home '3×' End") << QS("3×0,333333333333") << QS("1") << 12;
        QTest::newRow("digit before") << QS("1 Division 3 Equal Home '1' End Multiplication 3") << QS("10,333333333333×3") << QS("30,999999999999") << 20;
    }

    void testResultsKeepTheirValue()
    {
        QFETCH(const QString, steps);
        QFETCH(const QString, line);
        QFETCH(const QString, expected);
        QFETCH(const int, digits);
        const auto before = KCalcSettings::precision();
        const auto restore = qScopeGuard([this, before] {
            KCalcSettings::setPrecision(before);
            QMetaObject::invokeMethod(m_calc.get(), "updateSettings");
        });
        auto *const input = m_calc->findChild<KCalcInputDisplay *>(QS("input_display"));
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetStatisticMode")); // has every key used here
        for (const QString &step : steps.split(QLatin1Char(' '))) {
            if (step.startsWith(QLatin1Char('\''))) {
                input->insert(step.sliced(1).chopped(1));
            } else if (step == QS("Home")) {
                input->home(false);
            } else if (step == QS("End")) {
                input->end(false);
            } else {
                auto *const key = m_calc->findChild<QAbstractButton *>(QS("pb") + step);
                QVERIFY2(key, qPrintable(step));
                key->click();
            }
        }
        if (!line.isEmpty()) {
            QCOMPARE(input->text(), line);
        }
        KCalcSettings::setPrecision(digits);
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "updateSettings"));
        m_calc->findChild<QAbstractButton *>(QS("pbEqual"))->click();
        QString shown = m_calc->findChild<KCalcDisplay *>(QS("calc_display"))->text();
        shown.remove(QChar(0x202f)); // the grouping, tested elsewhere
        QCOMPARE(shown, expected);
    }

    // A result was put back in the line as it is written: 5-8 = x² = read -3², which is -9. The
    // values were computed apart. See also https://bugs.kde.org/show_bug.cgi?id=497850.
    void testResultsAreTakenAsAWhole_data()
    {
        QTest::addColumn<QString>("steps"); // as in testResultsKeepTheirValue()
        QTest::addColumn<QString>("line");
        QTest::addColumn<QString>("expected");
        const QString thin = QChar(0x2009);
        const QString minus3 = QS("'5-8' Equal ");
        QTest::newRow("square") << minus3 + QS("Square") << QS("(-3)²") << QS("9");
        QTest::newRow("cube") << minus3 + QS("Shift Square") << QS("(-3)³") << QS("-27");
        QTest::newRow("power") << minus3 + QS("Power 2") << QS("(-3)^2") << QS("9");
        QTest::newRow("root") << QS("'0-8' Equal Shift Power 3") << QS("(-8)⌄3") << QS("-2");
        QTest::newRow("reciprocal, squared") << minus3 + QS("Reci Square") << QS("(-3)⁻¹²") << QS("0,111111111111");
        QTest::newRow("percent") << QS("'0-50' Equal Percent") << QS("(-50)%") << QS("-0,5");
        QTest::newRow("modulo") << QS("'0-7' Equal Mod 3") << QS("(-7)") + thin + QS("mod") + thin + QS("3") << QS("2");
        QTest::newRow("integer division") << QS("'0-7' Equal Shift Mod 2") << QS("(-7)") + thin + QS("div") + thin + QS("2") << QS("-3");
        QTest::newRow("binomial") << minus3 + QS("Shift Reci 2") << QS("(-3)") + thin + QS("nCm") + thin + QS("2") << QS("6");
        QTest::newRow("factorial") << minus3 + QS("Factorial") << QS("(-3)!") << QS("Math error"); // it has none
        QTest::newRow("grouped digits") << QS("'0-1234' Equal Square") << QS("(-1 234)²") << QS("1522756");
        QTest::newRow("exact") << QS("'0-√2' Equal Square") << QS("(-1,41421356237)²") << QS("2");
        QTest::newRow("sign key") << QS("2 PlusMinus Square") << QS("(-2)²") << QS("4");
        QTest::newRow("statistics") << QS("'0-3' Dat Mean Square") << QS("(-3)²") << QS("9");
        // No parentheses where they change nothing.
        QTest::newRow("positive") << QS("'8-5' Equal Square") << QS("3²") << QS("9");
        QTest::newRow("plus") << minus3 + QS("Plus 1") << QS("-3+1") << QS("-2");
        QTest::newRow("minus") << minus3 + QS("Minus 1") << QS("-3-1") << QS("-4");
        QTest::newRow("times") << minus3 + QS("Multiplication 4") << QS("-3×4") << QS("-12");
        QTest::newRow("divided by") << minus3 + QS("Division 4") << QS("-3÷4") << QS("-0,75");
        QTest::newRow("function") << QS("'0-8' Equal Shift Sqrt") << QS("∛(-8)") << QS("-2");
        // Until it is a modulo: -3×4 mod 5 is -(3×4 mod 5).
        const QString mod5 = thin + QS("mod") + thin + QS("5");
        QTest::newRow("times, modulo") << minus3 + QS("Multiplication 4 Mod 5") << QS("(-3)×4") + mod5 << QS("3");
        QTest::newRow("plus, modulo") << minus3 + QS("Plus 7 Mod 5") << QS("-3+7") + mod5 << QS("-1");
        QTest::newRow("lengthened, modulo") << QS("'0-31' Equal '4' Multiplication 2 Mod 5") << QS("-314×2") + mod5 << QS("-3");
        // A complex number is a sum.
        const QString complex = QS("'1+2×i' Equal ");
        QTest::newRow("complex, square") << complex + QS("Square") << QS("(1+2i)²") << QS("-3+4i");
        QTest::newRow("complex, times") << complex + QS("Multiplication 3") << QS("(1+2i)×3") << QS("3+6i");
        QTest::newRow("complex, divided by") << complex + QS("Division 2") << QS("(1+2i)÷2") << QS("0,5+i");
        QTest::newRow("complex, times i") << complex + QS("I") << QS("(1+2i)i") << QS("-2+i");
        QTest::newRow("complex, power of ten") << complex + QS("Shift Log 2") << QS("(1+2i)⏨2") << QS("100+200i");
        QTest::newRow("complex, parenthesis") << complex + QS("ParenOpen 3 ParenClose") << QS("(1+2i)(3)") << QS("3+6i");
        QTest::newRow("complex, plus") << complex + QS("Plus 1") << QS("1+2i+1") << QS("2+2i");
        QTest::newRow("imaginary, square") << QS("'4×i' Equal Square") << QS("(4i)²") << QS("-16");
        // The memory too, wherever it is recalled.
        const QString memory = QS("'5-8' MemStore AllClear ");
        QTest::newRow("memory") << memory + QS("MemRecall Square") << QS("(-3)²") << QS("9");
        QTest::newRow("memory, after minus") << memory + QS("5 Minus MemRecall Square") << QS("5-(-3)²") << QS("-4");
        QTest::newRow("memory, plus") << memory + QS("MemRecall Plus 5") << QS("-3+5") << QS("2");
        QTest::newRow("memory, twice, modulo") << memory + QS("MemRecall Multiplication MemRecall Mod 5") << QS("(-3)×(-3)") + mod5 << QS("4");
        QTest::newRow("memory, in parentheses") << memory + QS("ParenOpen MemRecall ParenClose Multiplication 4 Mod 5") << QS("(-3)×4") + mod5 << QS("3");
        const QString complexMemory = QS("'1+2×i' MemStore AllClear ");
        QTest::newRow("complex memory, last") << complexMemory + QS("2 Multiplication MemRecall") << QS("2×(1+2i)") << QS("2+4i");
        QTest::newRow("complex memory, twice") << complexMemory + QS("MemRecall Multiplication MemRecall") << QS("(1+2i)×(1+2i)") << QS("-3+4i");
        QTest::newRow("complex memory, function") << complexMemory + QS("MemRecall Sqrt 4 ParenClose") << QS("(1+2i)√(4)") << QS("2+4i");
        // What is typed is read as it is written.
        QTest::newRow("typed") << QS("'-3' Square") << QS("-3²") << QS("-9");
        QTest::newRow("typed again") << minus3 + QS("AllClear '-3' Square") << QS("-3²") << QS("-9");
        QTest::newRow("changed") << QS("'0-31' Equal Backspace Square") << QS("-3²") << QS("-9");
        QTest::newRow("changed back") << QS("'0-31' Equal Backspace '1' Square") << QS("-31²") << QS("-961");
    }

    void testResultsAreTakenAsAWhole()
    {
        QFETCH(const QString, steps);
        QFETCH(const QString, line);
        QFETCH(const QString, expected);
        auto *const input = m_calc->findChild<KCalcInputDisplay *>(QS("input_display"));
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetStatisticMode"));
        for (const QString &step : steps.split(QLatin1Char(' '))) {
            if (step.startsWith(QLatin1Char('\''))) {
                input->insert(step.sliced(1).chopped(1));
                continue;
            }
            auto *const key = m_calc->findChild<QAbstractButton *>(QS("pb") + step);
            QVERIFY2(key, qPrintable(step));
            key->click();
        }
        QCOMPARE(input->text(), line);
        m_calc->findChild<QAbstractButton *>(QS("pbEqual"))->click();
        QString shown = m_calc->findChild<KCalcDisplay *>(QS("calc_display"))->text();
        shown.remove(QChar(0x202f));
        QCOMPARE(shown, expected);
    }

    // Only the first digits of 9^9^9 are known, not its last 64 bits.
    // exp(1001) has 435 digits, and only the first ones are known: 3 was shown for the remainder.
    void testRoundedNumberHasNoRemainder()
    {
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetScienceMode"));
        auto *const result = m_calc->findChild<KCalcDisplay *>(QS("calc_display"));
        const auto press = [this](const char *keys) {
            const auto names = QString::fromLatin1(keys).split(QLatin1Char(' '));
            for (const QString &name : names) {
                m_calc->findChild<QAbstractButton *>(QS("pb") + name)->click();
            }
        };
        press("AllClear Shift Ln 1 0 0 1 ParenClose Mod 7 Equal");
        QCOMPARE(result->text(), QS("Math error"));
        press("AllClear Shift Ln 1 0 0 1 ParenClose Equal");
        QVERIFY2(result->text().endsWith(QS("e+434")), qPrintable(result->text()));
        press("Mod 7 Equal"); // from the result
        QCOMPARE(result->text(), QS("Math error"));
        press("AllClear Shift Ln 1 0 0 0 ParenClose Mod 7 Equal");
        QVERIFY2(result->text().startsWith(QS("6,226")), qPrintable(result->text()));
        press("AllClear");
    }

    void testPowerKeysAfterPercentage()
    {
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetScienceMode"));
        auto *const result = m_calc->findChild<KCalcDisplay *>(QS("calc_display"));
        const std::pair<const char *, QString> cases[] = {{"Square", QS("100,25")},
                                                          {"Shift Square", QS("100,125")},
                                                          {"Power 2", QS("100,25")},
                                                          {"Reci", QS("102")},
                                                          {"Shift Power 1", QS("100,5")},
                                                          {"Multiplication 2", QS("200")}};
        for (const auto &[keys, expected] : cases) {
            const auto names = QString(QS("AllClear 1 0 0 Plus 5 0 Percent ") + QLatin1String(keys) + QS(" Equal")).split(QLatin1Char(' '));
            for (const QString &name : names) {
                m_calc->findChild<QAbstractButton *>(QS("pb") + name)->click();
            }
            QVERIFY2(QString(result->text()).remove(QChar(0x202F)) == expected, qPrintable(QLatin1String(keys) + QS(": ") + result->text()));
        }
        m_calc->findChild<QAbstractButton *>(QS("pbAllClear"))->click();
    }

    // The number was rounded to 12 digits first: 123456789013.00
    void testFixedDecimalsOfLargeNumbers()
    {
        const auto restore = qScopeGuard([] {
            KCalcSettings::setFixed(false);
            KCalcSettings::setFixedPrecision(2);
        });
        KCalcSettings::setFixed(true);
        KCalcSettings::setFixedPrecision(2);
        KCalcDisplay display;
        display.changeSettings();
        const auto shown = [&display](const KNumber &number) {
            display.setAmount(number);
            return display.text().remove(QChar(0x202F));
        };

        QCOMPARE(shown(KNumber(QS("123456789012,555"))), QS("123456789012,56"));
        QCOMPARE(shown(KNumber(QS("-123456789012,555"))), QS("-123456789012,56"));
        QCOMPARE(shown(KNumber(QS("12345678901,555"))), QS("12345678901,56"));
        QCOMPARE(shown(KNumber(QS("1234567890,555"))), QS("1234567890,56"));
        QCOMPARE(shown(KNumber(QS("999999999999,99"))), QS("999999999999,99"));
        QCOMPARE(shown(KNumber(1000000) / KNumber(3)), QS("333333,33"));
        QCOMPARE(shown((KNumber(1) / KNumber(8)).sqrt() * (KNumber(1) / KNumber(8)).sqrt()), QS("0,13"));
        QCOMPARE(shown(KNumber(QS("123456789012"))), QS("123456789012,00"));
        QCOMPARE(shown(KNumber(0)), QS("0"));
        // More than 12 digits before the decimals
        QCOMPARE(shown(KNumber(QS("999999999999,999"))), QS("1,00e+12"));
        QCOMPARE(shown(KNumber(QS("1234567890123,5"))), QS("1,23e+12"));
        QCOMPARE(shown(KNumber(QS("0,00001"))), QS("1,00e-05"));
    }

    // One digit was lost in 57.5105, 0.5 was not in scientific notation and 3.5+2i showed 0.
    void testForceScientificNotation()
    {
        KCalcSettings::setForceScientificNotation(true);
        KCalcSettings::setFixedPrecision(2);
        const auto restore = qScopeGuard([] {
            KCalcSettings::setForceScientificNotation(false);
            KCalcSettings::setFixed(false);
            KCalcSettings::setFixedPrecision(2);
        });
        KCalcDisplay display;
        const auto shown = [&display](const KNumber &number) {
            display.setAmount(number);
            return display.text().remove(QChar(0x202F));
        };
        const KNumber third = KNumber(1) / KNumber(3);

        display.changeSettings();
        QCOMPARE(shown(KNumber(QS("57,5105"))), QS("5,75105e+01"));
        QCOMPARE(shown(KNumber(QS("-57,5105"))), QS("-5,75105e+01"));
        QCOMPARE(shown(KNumber(QS("10,01"))), QS("1,001e+01"));
        QCOMPARE(shown(KNumber(1) / KNumber(7)), QS("1,42857142857e-01"));
        QCOMPARE(shown(KNumber(QS("0,5"))), QS("5e-01"));
        QCOMPARE(shown(KNumber(QS("-0,00105"))), QS("-1,05e-03"));
        QCOMPARE(shown(KNumber(5)), QS("5e+00"));
        QCOMPARE(shown(KNumber(1200)), QS("1,2e+03"));
        QCOMPARE(shown(KNumber(0)), QS("0"));
        QCOMPARE(shown(KNumber(QS("1e100"))), QS("1e+100"));
        QCOMPARE(shown(KNumber(QS("3,5")) + KNumber(2) * KNumber(-1).sqrt()), QS("3,5+2i"));
        QCOMPARE(shown(KNumber::PosInfinity), QS("inf"));

        KCalcSettings::setFixed(true);
        display.changeSettings();
        QCOMPARE(shown(KNumber(QS("57,5105"))), QS("5,75e+01"));
        QCOMPARE(shown(KNumber(QS("0,001"))), QS("1,00e-03"));
        QCOMPARE(shown(third), QS("3,33e-01"));
        QCOMPARE(shown(KNumber(QS("99,96"))), QS("1,00e+02")); // not 10,00e+01
        QCOMPARE(shown(KNumber(QS("-0,09996"))), QS("-1,00e-01"));

        KCalcSettings::setForceScientificNotation(false);
        QCOMPARE(shown(KNumber(QS("57,5105"))), QS("57,51"));
        QCOMPARE(shown(KNumber(QS("9,9996e20"))), QS("1,00e+21"));

        KCalcSettings::setFixedPrecision(0);
        display.changeSettings();
        QCOMPARE(shown(KNumber(QS("57,5105"))), QS("58")); // not 58,
        KCalcSettings::setForceScientificNotation(true);
        QCOMPARE(shown(KNumber(QS("57,5105"))), QS("6e+01"));
    }

    void testSignAfterBitwiseKeys()
    {
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetNumeralMode"));
        m_calc->findChild<QAbstractButton *>(QS("decButton"))->click();
        auto *const result = m_calc->findChild<KCalcDisplay *>(QS("calc_display"));
        const std::pair<const char *, QString> cases[] = {{"8 AND Minus 4 Plus 4 Equal", QS("0")},
                                                          {"8 AND PlusMinus 4 Plus 4 Equal", QS("0")},
                                                          {"8 OR Minus 4 Plus 4 Equal", QS("8")},
                                                          {"8 XOR Minus 4 Plus 4 Equal", QS("8")},
                                                          {"1 Lsh Minus 1 Plus 3 Equal", QS("4")},
                                                          {"1 6 Rsh Minus 1 Plus 3 Equal", QS("4")}};
        for (const auto &[keys, expected] : cases) {
            m_calc->findChild<QAbstractButton *>(QS("pbAllClear"))->click();
            const auto names = QString::fromLatin1(keys).split(QLatin1Char(' '));
            for (const QString &name : names) {
                auto *const key = m_calc->findChild<QAbstractButton *>(QS("pb") + name);
                QVERIFY2(key, qPrintable(name));
                key->click();
            }
            QVERIFY2(result->text() == expected, qPrintable(QLatin1String(keys) + QS(": ") + result->text()));
        }
        m_calc->findChild<QAbstractButton *>(QS("pbAllClear"))->click();
    }

    // The application closed.
    void testHugeShift()
    {
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetNumeralMode"));
        auto *const input = m_calc->findChild<KCalcInputDisplay *>(QS("input_display"));
        auto *const result = m_calc->findChild<KCalcDisplay *>(QS("calc_display"));
        for (const char *const base : {"decButton", "hexButton"}) {
            m_calc->findChild<QAbstractButton *>(QLatin1String(base))->click();
            input->clear();
            input->insert(QS("1<<99999999999999"));
            m_calc->findChild<QAbstractButton *>(QS("pbEqual"))->click();
            QCOMPARE(result->text(), QS("Math error"));
            m_calc->findChild<QAbstractButton *>(QS("pbAllClear"))->click();
        }
        m_calc->findChild<QAbstractButton *>(QS("decButton"))->click();
    }

    void testHugeNumbersInOtherBases()
    {
        const auto click = [this](const char *name) {
            m_calc->findChild<QAbstractButton *>(QLatin1String(name))->click();
        };
        const auto shown = [this]() {
            const auto labels = m_calc->findChild<QWidget *>(QS("numeralSystemView"))->findChildren<QLabel *>();
            return std::any_of(labels.cbegin(), labels.cend(), [this](const QLabel *label) {
                return label->isVisibleTo(m_calc.get());
            });
        };
        auto *const input = m_calc->findChild<KCalcInputDisplay *>(QS("input_display"));
        auto *const result = m_calc->findChild<KCalcDisplay *>(QS("calc_display"));
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetNumeralMode"));
        click("decButton");
        input->insert(QS("9^9"));
        QVERIFY(shown());
        input->insert(QS("^9"));
        QCOMPARE(result->text(), QS("4,28124773176e+369693099"));
        QVERIFY(!shown());
        click("pbAllClear");
        // In binary: 3 to the power of 2^27-1.
        const std::pair<const char *, QString> bases[] = {{"hexButton", QS("9^9^9")},
                                                          {"octButton", QS("7^7^11")},
                                                          {"binButton", QS("11^") + QString(27, QLatin1Char('1'))}};
        for (const auto &[base, huge] : bases) {
            click(base);
            input->insert(huge);
            click("pbEqual");
            QCOMPARE(result->text(), QS("Math error"));
            click("pbAllClear");
        }
        click("decButton");
    }

    // x·10ʸ wrote a sign read as "times 10 to the power": 1÷5⏨3 was (1÷5)×1000. The number is now
    // written as one, 5e3. The values were computed apart. See https://bugs.kde.org/show_bug.cgi?id=528034.
    void testExponentKeyMakesOneNumber_data()
    {
        QTest::addColumn<QString>("steps"); // as in testResultsKeepTheirValue()
        QTest::addColumn<QString>("line");
        QTest::addColumn<QString>("expected");
        const QString thin = QChar(0x2009);
        QTest::newRow("divided by") << QS("1 Division 5 EE 3") << QS("1÷5e3") << QS("0,0002");
        QTest::newRow("both sides") << QS("3 EE 8 Division 3 EE 8") << QS("3e8÷3e8") << QS("1");
        QTest::newRow("negative exponent") << QS("1 Division 5 EE Minus 3") << QS("1÷5e-3") << QS("200");
        QTest::newRow("positive exponent") << QS("1 Division 5 EE Plus 3") << QS("1÷5e+3") << QS("0,0002");
        QTest::newRow("square") << QS("3 EE 8 Square") << QS("3e8²") << QS("9e+16");
        QTest::newRow("cube") << QS("2 EE 3 Shift Square") << QS("2e3³") << QS("8000000000");
        QTest::newRow("reciprocal") << QS("5 EE 3 Reci") << QS("5e3⁻¹") << QS("0,0002");
        QTest::newRow("percent") << QS("'200+' 1 EE 1 Percent") << QS("200+1e1%") << QS("220");
        QTest::newRow("power") << QS("2 EE 3 Power 2") << QS("2e3^2") << QS("4000000");
        QTest::newRow("in a power") << QS("2 Power 3 EE 1") << QS("2^3e1") << QS("1073741824");
        QTest::newRow("modulo") << QS("'17' Mod 1 EE 1") << QS("17") + thin + QS("mod") + thin + QS("1e1") << QS("7");
        QTest::newRow("decimals") << QS("1 Division '2,5' EE 3") << QS("1÷2,5e3") << QS("0,0004");
        QTest::newRow("grouped digits") << QS("'12345' EE 3") << QS("12 345e3") << QS("12345000");
        // With nothing to multiply, it is a power of ten.
        QTest::newRow("empty line") << QS("EE 3 Plus 1") << QS("1e3+1") << QS("1001");
        QTest::newRow("after an operator") << QS("1 Division EE 3") << QS("1÷1e3") << QS("0,001");
        QTest::newRow("after a root sign") << QS("8 Shift Power EE 0") << QS("8⌄1e0") << QS("8");
        QTest::newRow("after modulo") << QS("'17' Mod EE 1") << QS("17") + thin + QS("mod") + thin + QS("1e1") << QS("7");
        QTest::newRow("in a function") << QS("Log EE 3 ParenClose") << QS("log(1e3)") << QS("3");
        // Only a number can be written with an "e".
        QTest::newRow("parentheses") << QS("'(2+3)' EE 3") << QS("(2+3)×10^3") << QS("5000");
        QTest::newRow("after a square") << QS("3 Square EE 3") << QS("3²×10^3") << QS("9000");
        QTest::newRow("after an exponent") << QS("5 EE 3 EE 2") << QS("5e3×10^2") << QS("500000");
        QTest::newRow("after i") << QS("2 I EE 3") << QS("2i×10^3") << QS("2000i");
        QTest::newRow("after π") << QS("'π' EE 3") << QS("π×10^3") << QS("3141,59265359");
        // A result keeps its value, see testResultsKeepTheirValue().
        QTest::newRow("result") << QS("'2+3' Equal EE 3 Square") << QS("5e3²") << QS("25000000");
        QTest::newRow("result with a comma") << QS("'5÷2' Equal EE 3") << QS("2,5e3") << QS("2500");
        QTest::newRow("rounded result") << QS("'1÷3' Equal EE 3 Multiplication 3") << QS("0,333333333333×10^3×3") << QS("1000");
        QTest::newRow("typed after a rounded result") << QS("'1÷3' Equal Multiplication 5 EE 3") << QS("0,333333333333×5e3") << QS("1666,66666667");
        QTest::newRow("complex result") << QS("'1+2×i' Equal EE 3") << QS("(1+2i)×10^3") << QS("1000+2000i");
        QTest::newRow("memory") << QS("5 MemStore AllClear 1 Division MemRecall EE 3") << QS("1÷5e3") << QS("0,0002");
        QTest::newRow("after storing") << QS("5 MemStore EE 3") << QS("1e3") << QS("1000"); // the line starts over
        QTest::newRow("after an error") << QS("'1÷0' Equal Backspace 5 EE 3") << QS("1÷5e3") << QS("0,0002");
        // Until the exponent is there, it is no number; "5e" would be 5 times the constant e.
        QTest::newRow("pressed twice") << QS("5 EE EE 3") << QS("5e3") << QS("5000");
        QTest::newRow("pressed after the sign") << QS("5 EE Minus EE 3") << QS("5e-3") << QS("0,005");
        QTest::newRow("no exponent") << QS("5 EE") << QS("5e") << QS("Malformed expression");
        QTest::newRow("no exponent, empty line") << QS("EE") << QS("1e") << QS("Malformed expression");
        QTest::newRow("no exponent, sign") << QS("5 EE Minus") << QS("5e-") << QS("Malformed expression");
        QTest::newRow("parenthesis as exponent") << QS("5 EE '(2+1)'") << QS("5e(2+1)") << QS("Malformed expression");
        QTest::newRow("corrected") << QS("5 EE Backspace Multiplication 3") << QS("5×3") << QS("15");
        QTest::newRow("the constant e") << QS("5 EE AllClear '5e'") << QS("5e") << QS("13,5914091423");
        QTest::newRow("exponent with a comma") << QS("5 EE 2 Period 5") << QS("5e2,5") << QS("Syntax error");
        // The other key keeps its own sign.
        QTest::newRow("10 to the power of x") << QS("1 Division 2 Shift Log 3") << QS("1÷2⏨3") << QS("500");
        QTest::newRow("10 to the power of x, square") << QS("Shift Log 3 Square") << QS("⏨3²") << QS("1000000000");
        QTest::newRow("10 to the power of x, root") << QS("5 Shift Power Shift Log 2") << QS("5⌄⏨2") << QS("1,01622459127");
        QTest::newRow("10 to the power of x, sign") << QS("Shift Log PlusMinus 3") << QS("⏨-3") << QS("0,001");
        QTest::newRow("exponent, square") << QS("3 EE 8 Square") << QS("3e8²") << QS("9e+16");
    }

    void testExponentKeyMakesOneNumber()
    {
        testResultsAreTakenAsAWhole(); // the same steps and checks
    }

    void testExponentKeyWhereTheCursorIs()
    {
        auto *const input = m_calc->findChild<KCalcInputDisplay *>(QS("input_display"));
        auto *const key = m_calc->findChild<QAbstractButton *>(QS("pbEE"));
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetScienceMode"));
        input->insert(QS("1÷53+(2)"));
        input->setCursorPosition(3);
        key->click();
        QCOMPARE(input->text(), QS("1÷5e3+(2)"));
        input->clear();
        input->insert(QS("1÷(2)3"));
        input->setSelection(2, 3);
        key->click();
        QCOMPARE(input->text(), QS("1÷1e3"));
    }

    // The sign key put the whole line between –( and ), even one that still waited for a number:
    // cos( ± 60 ) = read –(cos()60), which is -0.5. The values were computed apart.
    void testSignKeyBeforeANumber_data()
    {
        QTest::addColumn<QString>("steps"); // as in testResultsKeepTheirValue()
        QTest::addColumn<QString>("line");
        QTest::addColumn<QString>("expected");
        const QString mod = QChar(0x2009) + QS("mod") + QChar(0x2009);
        QTest::newRow("exp") << QS("Shift Ln PlusMinus 2 ParenClose") << QS("exp(-2)") << QS("0,135335283237");
        QTest::newRow("cos") << QS("Cos PlusMinus 6 0 ParenClose") << QS("cos(-60)") << QS("0,5");
        QTest::newRow("cube root") << QS("2 6 PlusMinus Shift Power 3") << QS("(-26)⌄3") << QS("-2,96249606841");
        QTest::newRow("square root") << QS("4 PlusMinus Shift Power 2") << QS("(-4)⌄2") << QS("2i");
        QTest::newRow("root, fraction") << QS("4 PlusMinus Shift Power Period 5") << QS("(-4)⌄,5") << QS("16");
        QTest::newRow("empty line") << QS("PlusMinus 3 Plus 5") << QS("-3+5") << QS("2");
        QTest::newRow("times") << QS("5 Multiplication PlusMinus 3") << QS("5×-3") << QS("-15");
        QTest::newRow("power") << QS("2 Power PlusMinus 3") << QS("2^-3") << QS("0,125");
        QTest::newRow("modulo") << QS("1 7 Mod PlusMinus 5") << QS("17") + mod + QS("-5") << QS("2");
        QTest::newRow("minus") << QS("5 Minus PlusMinus 3") << QS("5--3") << QS("8");
        QTest::newRow("exponent") << QS("5 EE PlusMinus 3") << QS("5e-3") << QS("0,005");
        QTest::newRow("after an error") << QS("5 Multiplication Equal PlusMinus 3") << QS("5×-3") << QS("-15");
        QTest::newRow("exact result") << QS("1 Division 3 Equal Multiplication PlusMinus 3") << QS("0,333333333333×-3") << QS("-1");
        // Pressed again, it takes its sign back, but not the operator before it.
        QTest::newRow("twice") << QS("5 Multiplication PlusMinus PlusMinus 3") << QS("5×3") << QS("15");
        QTest::newRow("minus, twice") << QS("5 Minus PlusMinus PlusMinus 3") << QS("5-3") << QS("2");
        QTest::newRow("exponent, twice") << QS("5 EE PlusMinus PlusMinus 3") << QS("5e3") << QS("5000");
        // The sign belongs to the number, as in testResultsAreTakenAsAWhole().
        QTest::newRow("square") << QS("PlusMinus 3 Square") << QS("(-3)²") << QS("9");
        QTest::newRow("grouped digits, square") << QS("PlusMinus 1 2 3 4 Square") << QS("(-1 234)²") << QS("1522756");
        QTest::newRow("exponent, square") << QS("PlusMinus 5 EE PlusMinus 1 Square") << QS("(-5e-1)²") << QS("0,25");
        QTest::newRow("constant, square") << QS("PlusMinus I Square") << QS("(-i)²") << QS("-1");
        QTest::newRow("negative memory, square") << QS("'5-8' MemStore AllClear PlusMinus MemRecall Square") << QS("(--3)²") << QS("9");
        QTest::newRow("percent") << QS("PlusMinus 5 0 Percent") << QS("(-50)%") << QS("-0,5");
        QTest::newRow("then modulo") << QS("PlusMinus 7 Mod 3") << QS("(-7)") + mod + QS("3") << QS("2");
        QTest::newRow("times, then modulo") << QS("PlusMinus 3 Multiplication 4 Mod 5") << QS("(-3)×4") + mod + QS("5") << QS("3");
        QTest::newRow("minus key, square") << QS("PlusMinus 5 AllClear Minus 3 Square") << QS("-3²") << QS("-9");
        QTest::newRow("parentheses, square") << QS("PlusMinus ParenOpen 2 Plus 3 ParenClose Square") << QS("-(2+3)²") << QS("-25");
        // A complete line is taken as a whole.
        QTest::newRow("sum") << QS("5 Minus 8 PlusMinus") << QS("3") << QS("3");
        QTest::newRow("parentheses") << QS("ParenOpen 2 Plus 3 ParenClose PlusMinus") << QS("-5") << QS("-5");
        QTest::newRow("after a square") << QS("5 Square PlusMinus") << QS("-25") << QS("-25");
        QTest::newRow("after a percent") << QS("5 0 Percent PlusMinus") << QS("-0,5") << QS("-0,5");
        QTest::newRow("after a factorial") << QS("5 Factorial PlusMinus") << QS("-120") << QS("-120");
        QTest::newRow("after π") << QS("'π' PlusMinus") << QS("-3,14159265359") << QS("-3,14159265359");
        QTest::newRow("after an exponent") << QS("5 EE 3 PlusMinus") << QS("-5 000") << QS("-5000");
    }

    void testSignKeyBeforeANumber()
    {
        QTest::mouseClick(m_calc->findChild<QWidget *>(QS("degRadio")), Qt::LeftButton); // kept from one test to the next
        testResultsAreTakenAsAWhole(); // the same steps and checks
    }

    void testSignKeyWhereTheCursorIs()
    {
        auto *const input = m_calc->findChild<KCalcInputDisplay *>(QS("input_display"));
        auto *const key = m_calc->findChild<QAbstractButton *>(QS("pbPlusMinus"));
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetScienceMode"));
        input->insert(QS("5×"));
        input->setCursorPosition(1);
        key->click();
        QCOMPARE(input->text(), QS("–(5×)")); // not at the end: the whole line
        input->clear();
        input->insert(QS("(2+3) ")); // complete, in spite of the space
        key->click();
        QCOMPARE(input->text(), QS("-5"));
        input->clear();
        input->insert(QS("17 mod "));
        key->click();
        QCOMPARE(input->text(), QS("17 mod -"));
        input->clear();
        input->insert(QS("5"));
        m_calc->findChild<QAbstractButton *>(QS("pbEE"))->click();
        input->insert(QS("(2")); // no exponent any more: 5 times the constant e times 2
        key->click();
        QCOMPARE(input->text(), QS("-27,1828182846"));
    }

    void testSignKeyInHex()
    {
        const auto click = [this](const QString &names) {
            for (const QString &name : names.split(QLatin1Char(' '))) {
                m_calc->findChild<QAbstractButton *>(name)->click();
            }
        };
        auto *const input = m_calc->findChild<KCalcInputDisplay *>(QS("input_display"));
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetNumeralMode"));
        click(QS("hexButton pb5 pbMultiplication pbPlusMinus pb3 pbEqual"));
        QCOMPARE(m_calc->findChild<KCalcDisplay *>(QS("calc_display"))->text().remove(QLatin1Char(' ')), QS("FFFFFFFFFFFFFFF1"));
        click(QS("pbAllClear pbPlusMinus pbF pbF pbSquare"));
        QCOMPARE(input->text(), QS("(-FF)²"));
        click(QS("pbAllClear pb5 pbE pbPlusMinus")); // a digit here, not an exponent
        QCOMPARE(input->text(), QS("-5E"));
        click(QS("pbAllClear decButton"));
    }

    // Written with its sign in the other bases as well, see testMemoryIsRecalledInTheCurrentBase().
    void testNegativeMemoryIsTakenAsAWholeInHex()
    {
        const auto click = [this](const char *name) {
            m_calc->findChild<QAbstractButton *>(QLatin1String(name))->click();
        };
        auto *const input = m_calc->findChild<KCalcInputDisplay *>(QS("input_display"));
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetNumeralMode"));
        click("decButton");
        input->insert(QS("5-32"));
        click("pbMemStore");
        click("pbAllClear");
        click("hexButton");
        click("pbMemRecall");
        click("pbSquare");
        QCOMPARE(input->text(), QS("(-1B)²"));
        click("pbEqual");
        QCOMPARE(input->text(), QS("2D9"));
    }

    // The value in the other bases follows too, but a base that reads the line otherwise does not
    // get a value meant for decimal.
    void testResultsKeepTheirValueInTheOtherBases()
    {
        const auto click = [this](const char *name) {
            m_calc->findChild<QAbstractButton *>(QLatin1String(name))->click();
        };
        auto *const input = m_calc->findChild<KCalcInputDisplay *>(QS("input_display"));
        auto *const result = m_calc->findChild<KCalcDisplay *>(QS("calc_display"));
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetNumeralMode"));
        click("decButton");
        input->insert(QS("94435851303836+103"));
        click("pbEqual");
        QCOMPARE(input->text(), QS("9,44358513039e+13"));
        const auto shownInHex = [this]() {
            const auto labels = m_calc->findChild<QWidget *>(QS("numeralSystemView"))->findChildren<QLabel *>();
            return std::any_of(labels.cbegin(), labels.cend(), [](const QLabel *label) {
                return label->accessibleName() == QS("55 E3 8F 5E FC 03"); // text() may be shortened
            });
        };
        QVERIFY(shownInHex());
        click("pbMinus");
        click("pbBackspace"); // the line is read again: this gave 55 E3 8F 5E FB DC
        QVERIFY(shownInHex());
        click("pbMinus");
        input->insert(QS("94435851303900"));
        click("pbEqual");
        QCOMPARE(result->text(), QS("39"));

        click("pbAllClear");
        input->insert(QS("40+2"));
        click("pbEqual");
        click("hexButton");
        click("pbPlus");
        click("pb1");
        click("pbEqual");
        QCOMPARE(input->text(), QS("2B"));

        click("pbAllClear");
        input->insert(QS("A+6"));
        click("pbEqual");
        QCOMPARE(input->text(), QS("10"));
        click("decButton");
        click("pbMultiplication");
        click("pb2");
        click("pbEqual");
        QCOMPARE(input->text(), QS("32")); // 10 in hexadecimal is 16
    }

    // The line kept its text, and so changed its value: 42 in hexadecimal, 66, became 42 in decimal
    // (https://bugs.kde.org/show_bug.cgi?id=492100).
    void testChangingTheBaseConvertsTheResult_data()
    {
        QTest::addColumn<QString>("from");
        QTest::addColumn<QString>("line");
        QTest::addColumn<QString>("to");
        QTest::addColumn<QString>("shown"); // none when the line stays as it is
        QTest::addColumn<QString>("note");
        QTest::addColumn<QString>("plusOne");
        const QString hex = QS("hexButton"), dec = QS("decButton"), oct = QS("octButton"), bin = QS("binButton"), none;
        QTest::newRow("hex to dec") << hex << QS("42") << dec << QS("66") << none << QS("67");
        QTest::newRow("dec to hex") << dec << QS("42") << hex << QS("2A") << none << QS("2B");
        QTest::newRow("dec to oct") << dec << QS("42") << oct << QS("52") << none << QS("53");
        QTest::newRow("dec to bin") << dec << QS("42") << bin << QS("10 1010") << none << QS("10 1011");
        QTest::newRow("bin to hex") << bin << QS("11111") << hex << QS("1F") << none << QS("20");
        QTest::newRow("expression") << dec << QS("10+20+30") << hex << QS("3C") << none << QS("3D");
        QTest::newRow("zero") << dec << QS("0") << hex << QS("0") << none << QS("1");
        QTest::newRow("grouped") << dec << QS("1000000") << hex << QS("F 4240") << none << QS("F 4241");
        QTest::newRow("fraction") << dec << QS("3,7") << hex << QS("3") << QS("integer part") << QS("4");
        QTest::newRow("negative fraction") << dec << QS("-3,7") << oct << QS("1 777 777 777 777 777 777 775") << QS("integer part")
                                           << QS("1 777 777 777 777 777 777 776");
        QTest::newRow("negative") << dec << QS("-5") << hex << QS("FFFF FFFF FFFF FFFB") << none << QS("FFFF FFFF FFFF FFFC");
        QTest::newRow("64 bits") << hex << QS("FFFFFFFFFFFFFFFF") << dec << QS("1,84467440737e+19") << none << none;
        QTest::newRow("65 bits") << dec << QS("2^64+5") << hex << QS("5") << QS("last 64 bits") << QS("6");
        QTest::newRow("integer division") << hex << QS("7÷2") << dec << QS("3") << none << QS("4");
        QTest::newRow("unfinished") << hex << QS("FF+") << dec << none << none << none;
        QTest::newRow("math error") << dec << QS("1÷0") << hex << none << none << none;
        QTest::newRow("complex") << dec << QS("√(-4)") << hex << none << none << none;
        QTest::newRow("rounded") << dec << QS("9^9^9") << hex << none << none << none; // its last 64 bits are not known
        QTest::newRow("a hair off an integer") << dec << QS("1771561⌄6") << hex << QS("B") << none << QS("C");
        QTest::newRow("a hair off, calculated") << dec << QS("exp(ln(5))") << hex << QS("5") << none << QS("6");
    }

    void testChangingTheBaseConvertsTheResult()
    {
        QFETCH(const QString, from);
        QFETCH(const QString, line);
        QFETCH(const QString, to);
        QFETCH(const QString, shown);
        QFETCH(const QString, note);
        QFETCH(const QString, plusOne);
        const auto click = [this](const QString &name) {
            m_calc->findChild<QAbstractButton *>(name)->click();
        };
        const auto plain = [](QString text) {
            return text.remove(QLatin1Char(' ')).remove(QChar(0x202F));
        };
        auto *const input = m_calc->findChild<KCalcInputDisplay *>(QS("input_display"));
        auto *const result = m_calc->findChild<KCalcDisplay *>(QS("calc_display"));
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetNumeralMode"));

        for (const bool equal : {false, true}) {
            if (equal && shown.isEmpty()) {
                break;
            }
            click(from);
            click(QS("pbAllClear"));
            input->insert(line);
            if (equal) {
                click(QS("pbEqual"));
            }
            const QString before = input->text();
            click(to);
            if (shown.isEmpty()) {
                QCOMPARE(input->text(), before);
                continue;
            }
            QCOMPARE(plain(result->text()), plain(shown));
            QCOMPARE(result->statusText(0), equal && from != QS("decButton") ? QString() : note);
            QCOMPARE(input->shownExpression().trimmed(), QString()); // the line looks empty
            QVERIFY(!input->shownExpression().isEmpty());
            if (!plusOne.isEmpty()) {
                click(QS("pbPlus"));
                click(QS("pb1"));
                click(QS("pbEqual"));
                QCOMPARE(plain(result->text()), plain(plusOne));
            }
        }
        click(QS("pbAllClear"));
        click(QS("decButton"));
    }

    // Ctrl+Z only took a grouping space away, which came back at once: 1 234 567 stayed forever.
    void testUndoGoesThroughTheGrouping_data()
    {
        QTest::addColumn<QString>("typed");
        QTest::addColumn<QStringList>("undone"); // before the empty line
        QTest::newRow("3 digits") << QS("123") << QStringList();
        QTest::newRow("4 digits") << QS("1234") << QStringList();
        QTest::newRow("7 digits") << QS("1234567") << QStringList();
        QTest::newRow("decimals") << QS("1234567,125") << QStringList();
        QTest::newRow("expression") << QS("12345+6789") << QStringList{QS("12 345")};
        QTest::newRow("longer expression") << QS("1234+5678*91011") << QStringList{QS("1 234+5 678"), QS("1 234")};
    }

    void testUndoGoesThroughTheGrouping()
    {
        QFETCH(const QString, typed);
        QFETCH(const QStringList, undone);
        auto *const input = m_calc->findChild<KCalcInputDisplay *>(QS("input_display"));
        const auto press = [this](Qt::KeyboardModifiers modifiers) {
            QTest::keyClick(m_calc->windowHandle(), Qt::Key_Z, modifiers);
        };
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetScienceMode"));
        input->reset(true);
        activate(m_calc.get());
        input->setFocus();
        QTest::keyClicks(input, typed);
        const QString line = input->text();

        for (const QString &expected : undone + QStringList{QString()}) {
            press(Qt::ControlModifier);
            QCOMPARE(input->text(), expected);
        }
        QStringList redone = undone; // the same steps, the other way
        std::reverse(redone.begin(), redone.end());
        for (const QString &expected : redone + QStringList{line}) {
            press(Qt::ControlModifier | Qt::ShiftModifier);
            QCOMPARE(input->text(), expected);
        }
        press(Qt::ControlModifier | Qt::ShiftModifier); // nothing left
        QCOMPARE(input->text(), line);

        press(Qt::ControlModifier);
        QTest::keyClicks(input, QS("7")); // goes on where it was
        QCOMPARE(KCalcNumberFormatter::stripGrouping(input->text()), KCalcNumberFormatter::stripGrouping(undone.value(0)) + QS("7"));
        const QString other = input->text();
        press(Qt::ControlModifier | Qt::ShiftModifier); // what was undone before the 7 is lost
        QCOMPARE(input->text(), other);
        QTest::keyClicks(input, QS("8888"));
        const QString longer = input->text();
        press(Qt::ControlModifier);
        QVERIFY(input->text() != longer);
        press(Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(input->text(), longer);

        input->reset(true);
        input->insert(QS("1234+5"));
        m_calc->findChild<QAbstractButton *>(QS("pbEqual"))->click();
        press(Qt::ControlModifier);
        QCOMPARE(input->text(), QS("1 234+5"));
        QVERIFY(!input->hasSelectedText()); // the next key would replace it
        input->reset(true);
    }

    // A negative angle had 360 added, where a very small one was lost: the sine was 0, or an error.
    void testSmallNegativeAngles_data()
    {
        QTest::addColumn<QString>("unit");
        QTest::addColumn<QString>("line");
        QTest::addColumn<QString>("expected");
        const QString deg = QS("degRadio"), grad = QS("gradRadio");
        QTest::newRow("sin") << deg << QS("sin(-√(2)*1e-28)") << QS("-2,46826829898e-30");
        QTest::newRow("sin, smaller") << deg << QS("sin(-√(2)*1e-40)") << QS("-2,46826829898e-42");
        QTest::newRow("tan") << deg << QS("tan(-√(2)*1e-40)") << QS("-2,46826829898e-42");
        QTest::newRow("cos") << deg << QS("cos(-√(2)*1e-40)") << QS("1");
        QTest::newRow("sin, positive") << deg << QS("sin(√(2)*1e-40)") << QS("2,46826829898e-42");
        QTest::newRow("sin, gradians") << grad << QS("sin(-√(2)*1e-40)") << QS("-2,22144146908e-42");
        QTest::newRow("sin(-30)") << deg << QS("sin(-30)") << QS("-0,5");
        QTest::newRow("sin(-90)") << deg << QS("sin(-90)") << QS("-1");
        QTest::newRow("sin(-450)") << deg << QS("sin(-450)") << QS("-1");
        QTest::newRow("sin(-300), gradians") << grad << QS("sin(-300)") << QS("1");
        QTest::newRow("tan(-90)") << deg << QS("tan(-90)") << QS("Math error");
        // The values that are known exactly were rounded: tan(225) div 1 was 0.
        QTest::newRow("tan(45)") << deg << QS("tan(45)-1") << QS("0");
        QTest::newRow("tan(135)") << deg << QS("tan(135)+1") << QS("0");
        QTest::newRow("tan(225)") << deg << QS("tan(225) div 1") << QS("1");
        QTest::newRow("tan(-45)") << deg << QS("tan(-45)+1") << QS("0");
        QTest::newRow("tan(-135)") << deg << QS("tan(-135)-1") << QS("0");
        QTest::newRow("tan(405)") << deg << QS("tan(405)-1") << QS("0");
        QTest::newRow("tan(180)") << deg << QS("tan(180)") << QS("0");
        QTest::newRow("sin(150)") << deg << QS("sin(150)-1÷2") << QS("0");
        QTest::newRow("sin(210)") << deg << QS("sin(210)+1÷2") << QS("0");
        QTest::newRow("sin(-30), exact") << deg << QS("sin(-30)+1÷2") << QS("0");
        QTest::newRow("cos(60)") << deg << QS("cos(60)*2 div 1") << QS("1");
        QTest::newRow("cos(120)") << deg << QS("cos(120)+1÷2") << QS("0");
        QTest::newRow("cos(-300)") << deg << QS("cos(-300)-1÷2") << QS("0");
        QTest::newRow("division by 0") << deg << QS("1÷(tan(45)-1)") << QS("Math error");
        QTest::newRow("sin(60)") << deg << QS("sin(60)") << QS("0,866025403784");
        QTest::newRow("tan(50), gradians") << grad << QS("tan(50)-1") << QS("0");
        QTest::newRow("cos(200/3), gradians") << grad << QS("cos(200÷3)-1÷2") << QS("0");
        QTest::newRow("sin(-500/3), gradians") << grad << QS("sin(-500÷3)+1÷2") << QS("0");
        QTest::newRow("sin(30), gradians") << grad << QS("sin(30)") << QS("0,45399049974");
        QTest::newRow("sin(-22.5)") << deg << QS("sin(-22,5)") << QS("-0,382683432365");
    }
    void testSmallNegativeAngles()
    {
        QFETCH(const QString, unit);
        QFETCH(const QString, line);
        QFETCH(const QString, expected);
        auto *const input = m_calc->findChild<KCalcInputDisplay *>(QS("input_display"));
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetScienceMode"));
        m_calc->findChild<QAbstractButton *>(unit)->click();
        input->reset(true);
        input->insert(line);
        m_calc->findChild<QAbstractButton *>(QS("pbEqual"))->click();
        const QString result = m_calc->findChild<KCalcDisplay *>(QS("calc_display"))->text();
        m_calc->findChild<QAbstractButton *>(QS("degRadio"))->click();
        input->reset(true);
        QCOMPARE(KCalcNumberFormatter::stripGrouping(result).remove(QChar(0x202f)), expected);
    }

    // Pi is rounded: its sine was -2,99476980972e-33, and its tangent the opposite.
    void testSineOfPiIsZero_data()
    {
        QTest::addColumn<QString>("line");
        QTest::addColumn<QString>("expected");
        QTest::newRow("sin(pi)") << QS("sin(π)") << QS("0");
        QTest::newRow("sin(-2pi)") << QS("sin(-2π)") << QS("0");
        QTest::newRow("sin(pi), by roots") << QS("sin(∛(∛(π))^9)") << QS("0");
        QTest::newRow("sin(3pi)") << QS("sin(3π)") << QS("0");
        QTest::newRow("sin(1000000pi)") << QS("sin(1000000π)") << QS("0");
        QTest::newRow("cos(pi/2)") << QS("cos(π/2)") << QS("0");
        QTest::newRow("tan(pi)") << QS("tan(π)") << QS("0");
        QTest::newRow("tan(pi/2)") << QS("tan(π/2)") << QS("Math error");
        QTest::newRow("asin") << QS("cos(asin(1))") << QS("0");
        QTest::newRow("typed") << QS("sin(3,141592653589793238462643383279502884197)") << QS("0");
        // complex numbers, where it is one of the two parts
        QTest::newRow("tan(asin(2))") << QS("tan(asin(2))") << QS("1,15470053838i");
        QTest::newRow("sin(asin(2))") << QS("sin(asin(2))") << QS("2");
        QTest::newRow("exp(i*pi)") << QS("exp(i*π)") << QS("-1");
        QTest::newRow("exp(i*pi/2)") << QS("exp(i*π/2)") << QS("i");
        QTest::newRow("sinh(i*pi)") << QS("sinh(i*π)") << QS("0");
        QTest::newRow("cosh(i*pi/2)") << QS("cosh(i*π/2)") << QS("0");
        QTest::newRow("tanh(i*pi)") << QS("tanh(i*π)") << QS("0");
        QTest::newRow("tanh(i*pi/2)") << QS("tanh(i*π/2)") << QS("Math error");
        // really that small
        QTest::newRow("small exponent") << QS("exp(1e-40i)") << QS("1+1e-40i");
        QTest::newRow("small result") << QS("exp(-100+i)") << QS("2,00996562785e-44+3,1303359951e-44i");
        QTest::newRow("small part") << QS("sin(2+1e-50i)") << QS("0,909297426826-4,16146836547e-51i");
        QTest::newRow("small angle") << QS("sin(1e-50)") << QS("1e-50");
        QTest::newRow("close to pi") << QS("sin(π+1e-20)") << QS("-1e-20");
        QTest::newRow("21 digits") << QS("sin(3,14159265358979323846)") << QS("2,64338327951e-21");
        QTest::newRow("large integer") << QS("sin(5706674932067741)") << QS("4,23754646451e-16");
        QTest::newRow("cos(pi)") << QS("cos(π)") << QS("-1");
    }

    void testSineOfPiIsZero()
    {
        QFETCH(const QString, line);
        QFETCH(const QString, expected);
        auto *const input = m_calc->findChild<KCalcInputDisplay *>(QS("input_display"));
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetScienceMode"));
        m_calc->findChild<QAbstractButton *>(QS("radRadio"))->click();
        input->reset(true);
        input->insert(line);
        m_calc->findChild<QAbstractButton *>(QS("pbEqual"))->click();
        const QString result = m_calc->findChild<KCalcDisplay *>(QS("calc_display"))->text();
        m_calc->findChild<QAbstractButton *>(QS("degRadio"))->click();
        input->reset(true);
        QCOMPARE(KCalcNumberFormatter::stripGrouping(result).remove(QChar(0x202f)), expected);
    }

    // What the rounding leaves is no result. A small number with right digits is one.
    void testSubtractionResidues_data()
    {
        QTest::addColumn<int>("digits");
        QTest::addColumn<QString>("line");
        QTest::addColumn<QString>("expected");
        QTest::newRow("cube of a cube root") << 12 << QS("∛(5)³-5") << QS("0");
        QTest::newRow("square of a square root") << 12 << QS("√(5)²-5") << QS("0");
        QTest::newRow("exp and ln") << 12 << QS("exp(ln(5))-5") << QS("0");
        QTest::newRow("sum of logarithms") << 12 << QS("ln(2)+ln(3)-ln(6)") << QS("0");
        QTest::newRow("tangent") << 12 << QS("tan(π÷4)-1") << QS("0");
        QTest::newRow("written as an addition") << 12 << QS("-5+∛(5)³") << QS("0");
        QTest::newRow("several roundings") << 12 << QS("cosh(3)²-sinh(3)²-1") << QS("0");
        QTest::newRow("product of two roots") << 12 << QS("(√(56)+1)×(√(56)-1)-56+1") << QS("0");
        QTest::newRow("seventh root") << 12 << QS("(901⌄7)^7-901") << QS("0");
        QTest::newRow("its inverse") << 12 << QS("1÷(∛(5)³-5)") << QS("Math error");
        QTest::newRow("50 digits") << 50 << QS("∛(5)³-5") << QS("0");
        QTest::newRow("200 digits") << 200 << QS("∛(7)³-7") << QS("0");
        QTest::newRow("small, but right") << 12 << QS("1-tanh(20)") << QS("8,49670851058e-18");
        QTest::newRow("small difference") << 12 << QS("√(5)+10^(-18)-√(5)") << QS("1e-18");
        QTest::newRow("smaller, but still right") << 12 << QS("√(5)+2^(-94)-√(5)") << QS("5,04870979341e-29");
        QTest::newRow("exact numbers") << 12 << QS("1+10^(-60)-1") << QS("1e-60");
        QTest::newRow("nothing to subtract from") << 12 << QS("0-exp(-200,5)") << QS("-8,39375673336e-88");
        QTest::newRow("nothing to add") << 12 << QS("exp(-200,5)+0") << QS("8,39375673336e-88");
        QTest::newRow("two small numbers") << 12 << QS("exp(-200,5)-exp(-201,5)") << QS("5,30586619696e-88");
    }

    void testSubtractionResidues()
    {
        testMathematicalConstantsHaveEnoughDigits(); // the same way: in radians, with that many digits
    }

    // MPC takes as many digits as the difference between the two parts of a complex number: with the
    // first ones, the window never answered.
    void testVeryDifferentPartsDoNotFreeze_data()
    {
        QTest::addColumn<int>("digits");
        QTest::addColumn<QString>("line");
        QTest::addColumn<QString>("expected");
        QTest::newRow("as typed") << 12 << QS("acos(atanh(exp(99999999)))") << QS("Math error");
        QTest::newRow("function, small real part") << 12 << QS("cosh(exp(-99999999)+2i)") << QS("Math error");
        QTest::newRow("function, small imaginary part") << 12 << QS("sin(2+i×exp(-99999999))") << QS("Math error");
        QTest::newRow("function, large number") << 12 << QS("atan(exp(99999999)+2i)") << QS("Math error");
        QTest::newRow("power of 10") << 12 << QS("⏨(2+i×exp(-99999999))") << QS("Math error");
        QTest::newRow("reciprocal") << 12 << QS("(2+i×exp(-99999999))⁻¹") << QS("Math error");
        QTest::newRow("division by it") << 12 << QS("3÷(2+i×exp(-99999999))") << QS("Math error");
        QTest::newRow("division of it") << 12 << QS("(exp(99999999)+2i)÷(1+i)") << QS("Math error");
        QTest::newRow("integer power") << 12 << QS("(2+i×exp(-99999999))^5") << QS("Math error");
        QTest::newRow("power with decimals") << 12 << QS("(2+i×exp(-99999999))^2,5") << QS("Math error");
        QTest::newRow("cube root") << 12 << QS("∛(2+i×exp(-99999999))") << QS("Math error");
        QTest::newRow("as an exponent") << 12 << QS("(1+i)^(2+i×exp(-99999999))") << QS("Math error");
        QTest::newRow("small exponent") << 12 << QS("i^exp(-99999999)") << QS("Math error");
        QTest::newRow("large real number") << 12 << QS("asin(exp(99999999))") << QS("1,57079632679+99999999,6931i");
        QTest::newRow("large, two similar parts") << 12 << QS("(3+4i)^60000÷(1+i)") << QS("8,7319767788e+41937-7,03544356229e+41937i");
        QTest::newRow("large reciprocal") << 12 << QS("((1+i)^200000)⁻¹") << QS("1,0009989038e-30103");
        QTest::newRow("small parts") << 12 << QS("(2+i×exp(-999))^5") << QS("32+1,10383094666e-432i");
        QTest::newRow("only small") << 12 << QS("sin(exp(-99999999)×(1+i))÷exp(-99999999)") << QS("1+i");
    }

    void testVeryDifferentPartsDoNotFreeze()
    {
        testMathematicalConstantsHaveEnoughDigits(); // the same way: in radians, with that many digits
    }

    // Exactly in the middle, a number is rounded up, like with fixed decimals. In binary it was often
    // a little below.
    void testMiddleIsRoundedUp_data()
    {
        QTest::addColumn<int>("digits");
        QTest::addColumn<QString>("line");
        QTest::addColumn<QString>("expected");
        QTest::newRow("decimal") << 12 << QS("166,55³") << QS("4619914,21138");
        QTest::newRow("negative") << 12 << QS("-166,55³") << QS("-4619914,21138");
        QTest::newRow("even digit before") << 12 << QS("3364056224,155+0") << QS("3364056224,16");
        QTest::newRow("exact in binary too") << 12 << QS("100000000000,5+0") << QS("100000000001");
        QTest::newRow("integer") << 12 << QS("1234567890125+0") << QS("1,23456789013e+12");
        QTest::newRow("20 digits") << 20 << QS("-685847195406135895,255+0") << QS("-685847195406135895,26");
        QTest::newRow("below the middle") << 12 << QS("3364056224,15499+0") << QS("3364056224,15");
        QTest::newRow("above the middle") << 12 << QS("3364056224,14501+0") << QS("3364056224,15");
        QTest::newRow("no rounding") << 12 << QS("2,5×2,5") << QS("6,25");
        QTest::newRow("carried over") << 12 << QS("999999999999,5+0") << QS("1e+12");
    }

    void testMiddleIsRoundedUp()
    {
        testMathematicalConstantsHaveEnoughDigits(); // the same way: in radians, with that many digits
    }

    // A rounded number this large has no digit after the point: it becomes an integer, which kept
    // about 20 digits only.
    void testLargeRoundedNumbersKeepTheirDigits_data()
    {
        QTest::addColumn<int>("digits");
        QTest::addColumn<QString>("line");
        QTest::addColumn<QString>("expected");
        QTest::newRow("power of 10") << 30 << QS("⏨(57,8)") << QS("6,30957344480193249434360136622e+57");
        QTest::newRow("power of 2") << 30 << QS("2^200,5") << QS("2,27255357608436091614165790295e+60");
        QTest::newRow("negative") << 30 << QS("-2^200,5") << QS("-2,27255357608436091614165790295e+60");
        QTest::newRow("no longer complex") << 30 << QS("2^200,5+i-i") << QS("2,27255357608436091614165790295e+60");
        QTest::newRow("its logarithm") << 12 << QS("log(⏨(57,8))-57,8") << QS("0");
        QTest::newRow("exp and ln") << 12 << QS("ln(exp(90,8))-90,8") << QS("0");
    }

    void testLargeRoundedNumbersKeepTheirDigits()
    {
        testMathematicalConstantsHaveEnoughDigits(); // the same way: in radians, with that many digits
    }

    // They came from a list with less than 40 digits, and up to 200 can be displayed.
    void testMathematicalConstantsHaveEnoughDigits_data()
    {
        QTest::addColumn<int>("digits");
        QTest::addColumn<QString>("line");
        QTest::addColumn<QString>("expected");
        QTest::newRow("pi") << 50 << QS("π") << QS("3,1415926535897932384626433832795028841971693993751");
        QTest::newRow("e") << 50 << QS("e") << QS("2,7182818284590452353602874713526624977572470937");
        QTest::newRow("golden ratio") << 50 << QS("φ") << QS("1,6180339887498948482045868343656381177203091798058");
        QTest::newRow("sin(pi), 50 digits") << 50 << QS("sin(π)") << QS("0");
        QTest::newRow("sin(pi), 200 digits") << 200 << QS("sin(π)") << QS("0");
        QTest::newRow("golden ratio, 200 digits") << 200 << QS("φ²-φ") << QS("1");
        QTest::newRow("ln(e), 200 digits") << 200 << QS("ln(e)") << QS("1");
        QTest::newRow("default") << 12 << QS("π") << QS("3,14159265359");
    }

    void testMathematicalConstantsHaveEnoughDigits()
    {
        QFETCH(const int, digits);
        QFETCH(const QString, line);
        QFETCH(const QString, expected);
        auto *const input = m_calc->findChild<KCalcInputDisplay *>(QS("input_display"));
        const auto before = KCalcSettings::precision();
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetScienceMode"));
        KCalcSettings::setPrecision(digits);
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "updateSettings"));
        m_calc->findChild<QAbstractButton *>(QS("radRadio"))->click();
        input->reset(true);
        input->insert(line);
        m_calc->findChild<QAbstractButton *>(QS("pbEqual"))->click();
        const QString result = m_calc->findChild<KCalcDisplay *>(QS("calc_display"))->text();
        m_calc->findChild<QAbstractButton *>(QS("degRadio"))->click();
        input->reset(true);
        KCalcSettings::setPrecision(before);
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "updateSettings"));
        QCOMPARE(KCalcNumberFormatter::stripGrouping(result).remove(QChar(0x202f)), expected);
    }

    // CODATA 2022, physics.nist.gov/constants. The menu writes the symbol, the value is used after.
    void testPhysicalConstants_data()
    {
        QTest::addColumn<QString>("symbol");
        QTest::addColumn<QString>("expected");
        QTest::newRow("Fine-Structure Constant") << QS("α") << QS("0,0072973525643");
        QTest::newRow("Permeability of Vacuum") << QS("μ₀") << QS("1,25663706127e-06");
        QTest::newRow("Permittivity of Vacuum") << QS("ε₀") << QS("8,8541878188e-12");
        QTest::newRow("Impedance of Vacuum") << QS("Z₀") << QS("376,730313412");
        QTest::newRow("Atomic Mass Unit") << QS("mₐ") << QS("1,66053906892e-27");
        QTest::newRow("Gravitational Constant") << QS("G") << QS("6,6743e-11");
        QTest::newRow("Light Speed") << QS("c") << QS("299792458");
        QTest::newRow("Planck's Constant") << QS("h") << QS("6,62607015e-34");
        QTest::newRow("Elementary Charge") << QS("ᵉ") << QS("1,602176634e-19");
        QTest::newRow("Boltzmann Constant") << QS("k") << QS("1,380649e-23");
        QTest::newRow("Avogadro's Number") << QS("Nₐ") << QS("6,02214076e+23");
        QTest::newRow("Molar Gas Constant") << QS("R") << QS("8,31446261815");
        QTest::newRow("Stefan-Boltzmann Constant") << QS("σ") << QS("5,67037441918e-08");
        QTest::newRow("Reduced Planck Constant") << QS("ℏ") << QS("1,05457181765e-34");
        QTest::newRow("Electron Mass") << QS("mₑ") << QS("9,1093837139e-31");
        QTest::newRow("Proton Mass") << QS("mₚ") << QS("1,67262192595e-27");
        QTest::newRow("Neutron Mass") << QS("mₙ") << QS("1,67492750056e-27");
        QTest::newRow("Bohr Radius") << QS("a₀") << QS("5,29177210544e-11");
        QTest::newRow("Rydberg Constant") << QS("R∞") << QS("10973731,5682");
        QTest::newRow("Faraday Constant") << QS("ℱ") << QS("96485,3321233");
        QTest::newRow("Standard Atmosphere") << QS("atm") << QS("101325");
        QTest::newRow("Earth Acceleration") << QS("g") << QS("9,80665");
    }

    void testPhysicalConstants()
    {
        QFETCH(const QString, symbol);
        QFETCH(const QString, expected);
        auto *const input = m_calc->findChild<KCalcInputDisplay *>(QS("input_display"));
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetScienceMode"));
        input->reset(true);
        const QList<QAction *> bar = m_calc->findChild<QMenuBar *>()->actions();
        for (const QAction *const top : bar) {
            auto *const menu = qobject_cast<KCalcConstMenu *>(top->menu());
            for (QAction *const constant : menu ? menu->findChildren<QAction *>() : QList<QAction *>()) {
                if (input->text().isEmpty() && constant->data().isValid()
                    && constant->text().remove(QLatin1Char('&')) == QLatin1String(QTest::currentDataTag())) {
                    constant->trigger();
                }
            }
        }
        QCOMPARE(input->text(), symbol);
        m_calc->findChild<QAbstractButton *>(QS("pbEqual"))->click();
        const QString result = m_calc->findChild<KCalcDisplay *>(QS("calc_display"))->text();
        input->reset(true);
        QCOMPARE(KCalcNumberFormatter::stripGrouping(result).remove(QChar(0x202f)), expected);
    }

    // A symbol is up to three characters long, and must not hide what was there before.
    void testConstantsInACalculation_data()
    {
        QTest::addColumn<int>("base");
        QTest::addColumn<QString>("line");
        QTest::addColumn<QString>("expected");
        QTest::newRow("E=mc²") << 10 << QS("mₑ×c²") << QS("8,18710578797e-14");
        QTest::newRow("no × sign") << 10 << QS("2atm") << QS("202650");
        QTest::newRow("at the end") << 10 << QS("1÷a₀×a₀") << QS("1");
        QTest::newRow("R alone") << 10 << QS("R-8,31446261815324") << QS("0");
        QTest::newRow("Faraday") << 10 << QS("Nₐ×ᵉ-ℱ") << QS("0");
        QTest::newRow("atan") << 10 << QS("atan(1)") << QS("45");
        QTest::newRow("atanh") << 10 << QS("atanh(0)") << QS("0");
        QTest::newRow("unfinished atm") << 10 << QS("at") << QS("Syntax error");
        QTest::newRow("hexadecimal atm") << 16 << QS("atm") << QS("18B CD");
        QTest::newRow("hexadecimal a") << 16 << QS("a+1") << QS("B");
        QTest::newRow("hexadecimal F") << 16 << QS("F+1") << QS("10");
    }

    void testConstantsInACalculation()
    {
        QFETCH(const int, base);
        QFETCH(const QString, line);
        QFETCH(const QString, expected);
        auto *const input = m_calc->findChild<KCalcInputDisplay *>(QS("input_display"));
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), base == 16 ? "slotSetNumeralMode" : "slotSetScienceMode"));
        m_calc->findChild<QAbstractButton *>(base == 16 ? QS("hexButton") : QS("decButton"))->click();
        m_calc->findChild<QAbstractButton *>(QS("degRadio"))->click();
        input->reset(true);
        input->insert(line);
        m_calc->findChild<QAbstractButton *>(QS("pbEqual"))->click();
        const QString result = m_calc->findChild<KCalcDisplay *>(QS("calc_display"))->text();
        input->reset(true);
        m_calc->findChild<QAbstractButton *>(QS("decButton"))->click();
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetScienceMode"));
        QCOMPARE(KCalcNumberFormatter::stripGrouping(result).remove(QChar(0x202f)), expected);
    }

    // Typed in the line, = was written there and skipped by the calculation: 2+3=7 gave 23.
    void testEqualTypedInTheLineCalculates()
    {
        auto *const input = m_calc->findChild<KCalcInputDisplay *>(QS("input_display"));
        auto *const result = m_calc->findChild<KCalcDisplay *>(QS("calc_display"));
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetScienceMode"));
        activate(m_calc.get());
        for (const Qt::KeyboardModifiers modifiers : {Qt::NoModifier, Qt::KeypadModifier, Qt::ShiftModifier}) {
            input->reset(true);
            QTest::mouseClick(input, Qt::LeftButton);
            QVERIFY(input->hasFocus());
            for (const Qt::Key typed : {Qt::Key_2, Qt::Key_Plus, Qt::Key_3}) {
                QTest::keyClick(m_calc->windowHandle(), typed);
            }
            QCOMPARE(input->text(), QS("2+3"));
            QTest::keyClick(m_calc->windowHandle(), Qt::Key_Equal, modifiers);
            QTRY_COMPARE(input->shownExpression(), QS("2+3 ="));
            QCOMPARE(result->text(), QS("5"));
            QTest::keyClick(m_calc->windowHandle(), Qt::Key_7); // starts a new number
            QTRY_COMPARE(input->text(), QS("7"));
        }
        input->reset(true);
    }

    // The result was removed, as if the angle unit could change it.
    void testTheAngleUnitKeepsTheResult()
    {
        const auto click = [this](const char *name) {
            m_calc->findChild<QAbstractButton *>(QLatin1String(name))->click();
        };
        auto *const input = m_calc->findChild<KCalcInputDisplay *>(QS("input_display"));
        auto *const result = m_calc->findChild<KCalcDisplay *>(QS("calc_display"));
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetScienceMode"));
        click("degRadio");
        click("pbAllClear");
        input->insert(QS("sin(90)+2"));
        click("pbEqual");
        QCOMPARE(result->text(), QS("3"));
        click("radRadio");
        QCOMPARE(result->text(), QS("3"));
        click("pbAllClear");
        input->insert(QS("sin(90)+2"));
        QVERIFY(result->text() != QS("3"));
        click("degRadio"); // a line without = is calculated again
        QCOMPARE(result->text(), QS("3"));
        click("pbAllClear");
    }

    // There and back, and through the other modes, which are all in decimal.
    void testTheValueFollowsTheBaseAndTheMode()
    {
        const auto click = [this](const char *name) {
            m_calc->findChild<QAbstractButton *>(QLatin1String(name))->click();
        };
        const uint savedBase = KCalcSettings::baseMode();
        const auto restore = qScopeGuard([savedBase] {
            KCalcSettings::setBaseMode(savedBase);
        });
        auto *const input = m_calc->findChild<KCalcInputDisplay *>(QS("input_display"));
        auto *const result = m_calc->findChild<KCalcDisplay *>(QS("calc_display"));
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetNumeralMode"));
        click("decButton");
        click("pbAllClear");
        input->insert(QS("94435851303836+103"));
        click("hexButton");
        click("octButton");
        click("binButton");
        click("decButton");
        click("pbMinus");
        input->insert(QS("94435851303900"));
        click("pbEqual");
        QCOMPARE(result->text(), QS("39")); // with all its digits

        click("hexButton");
        QCOMPARE(result->text(), QS("27"));
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetScienceMode"));
        QCOMPARE(result->text(), QS("39"));
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetNumeralMode"));
        QCOMPARE(result->text(), QS("27"));
        input->undoCalculation(); // not 94 435 851 303 939, which was in decimal
        QCOMPARE(input->text(), QString());
        input->insert(QS("27"));
        click("pbEqual");
        click("pb5"); // a digit starts a new number, as after =
        QCOMPARE(input->text(), QS("5"));
        click("pbAllClear");
        for (const char *const mode : {"slotSetSimpleMode", "slotSetScienceMode", "slotSetStatisticMode"}) {
            QTest::keyClicks(input, QS("ff"));
            input->insert(QS("&AB"));
            QVERIFY(QMetaObject::invokeMethod(m_calc.get(), mode));
            QCOMPARE(result->text(), QS("171"));
            QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetNumeralMode"));
            QCOMPARE(result->text(), QS("AB"));
            click("pbAllClear");
        }
        click("pbAllClear");
        click("decButton");
    }

    void testClickingTheResultCopiesIt()
    {
        // In a locale whose separator is not the one Science mode groups with.
        const QLocale before;
        const QByteArray numeric = setlocale(LC_NUMERIC, nullptr);
        const auto restore = qScopeGuard([&before, &numeric] {
            setlocale(LC_NUMERIC, numeric.constData());
            QLocale::setDefault(before);
            KNumber::setDecimalSeparator(before.decimalPoint());
        });
        setlocale(LC_NUMERIC, "C"); // what the number library formats with: a point, as in en_US
        QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));
        KNumber::setDecimalSeparator(QLocale().decimalPoint()); // done by main() in the application
        m_calc.reset();
        m_calc = std::make_unique<KCalculator>();
        m_calc->show();
        activate(m_calc.get());
        auto *const display = m_calc->findChild<QWidget *>(QS("calc_display"));
        auto *const input = m_calc->findChild<QLineEdit *>(QS("input_display"));
        const auto *const hint = m_calc->findChild<QLabel *>(QS("copied_label"));
        QClipboard *const clipboard = QGuiApplication::clipboard();

        clipboard->setText(QS("kept"));
        QTest::mouseClick(display, Qt::LeftButton);
        QCOMPARE(clipboard->text(), QS("kept")); // nothing to copy
        QVERIFY(hint && hint->text().isEmpty());

        input->insert(QS("1234567.8912*1"));
        QTest::mouseClick(display, Qt::LeftButton);
        QCOMPARE(clipboard->text(), QS("1234567.8912")); // no grouping
        QCOMPARE(hint->text(), QS("Copied"));
        QTRY_VERIFY(hint->text().isEmpty());

        input->clear();
        input->insert(QS("1/0"));
        m_calc->findChild<QAbstractButton *>(QS("pbEqual"))->click();
        clipboard->setText(QS("kept"));
        QTest::mouseClick(display, Qt::LeftButton);
        QCOMPARE(clipboard->text(), QS("kept")); // an error message is not a result
    }

    void testAngleSelectorInTheDisplay()
    {
        auto *const selector = m_calc->findChild<QWidget *>(QS("angle_selector"));
        const auto *const frame = m_calc->findChild<QWidget *>(QS("calc_display_frame"));
        const auto *const result = m_calc->findChild<KCalcDisplay *>(QS("calc_display"));
        QVERIFY(selector && selector->isVisible() && frame->isAncestorOf(selector));

        // Nothing but the word on each: no radio dot in the margin, no underlined letter.
        const QList<QAbstractButton *> units = selector->findChildren<QAbstractButton *>();
        QCOMPARE(units.size(), 3);
        for (QAbstractButton *const unit : units) {
            QVERIFY(!unit->text().contains(QLatin1Char('&')));
            const QImage image = unit->grab().toImage();
            const QColor background = image.pixelColor(5, image.height() / 2);
            for (int x = 4; x < 8; ++x) {
                for (int y = 3; y < image.height() - 3; ++y) {
                    QCOMPARE(image.pixelColor(x, y), background);
                }
            }
        }

        m_calc->findChild<QLineEdit *>(QS("input_display"))->insert(QS("sin(90)"));
        QTest::mouseClick(m_calc->findChild<QWidget *>(QS("radRadio")), Qt::LeftButton);
        QVERIFY(result->text() != QS("1"));
        QTest::mouseClick(m_calc->findChild<QWidget *>(QS("degRadio")), Qt::LeftButton);
        QCOMPARE(result->text(), QS("1"));

        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetSimpleMode"));
        QVERIFY(!selector->isVisible());
    }

    void testBaseSelectorInTheDisplay()
    {
        const uint savedBase = KCalcSettings::baseMode();
        const auto restore = qScopeGuard([savedBase] {
            KCalcSettings::setBaseMode(savedBase);
        });
        KCalcSettings::setBaseMode(10);
        auto *const selector = m_calc->findChild<QWidget *>(QS("base_selector"));
        const auto *const frame = m_calc->findChild<QWidget *>(QS("calc_display_frame"));
        const auto *const others = m_calc->findChild<QWidget *>(QS("numeralSystemView"));
        const auto *const result = m_calc->findChild<KCalcDisplay *>(QS("calc_display"));
        auto *const input = m_calc->findChild<QLineEdit *>(QS("input_display"));
        const auto key = [this](const char *name) {
            return m_calc->findChild<QAbstractButton *>(QLatin1String(name));
        };
        QVERIFY(selector && !selector->isVisible() && !others->isVisible());

        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetNumeralMode"));
        QVERIFY(selector->isVisible() && frame->isAncestorOf(selector));
        QVERIFY(others->isVisible() && frame->isAncestorOf(others));
        QVERIFY(!m_calc->findChild<QWidget *>(QS("angle_selector"))->isVisible());
        QCOMPARE(selector->findChildren<QAbstractButton *>().size(), 4);
        QVERIFY(key("decButton")->isChecked() && !key("pbA")->isEnabled());

        input->insert(QS("255"));
        QTest::mouseClick(key("hexButton"), Qt::LeftButton);
        QCOMPARE(KCalcSettings::baseMode(), 16U);
        QVERIFY(key("pbA")->isEnabled() && !key("pbPeriod")->isEnabled());
        m_calc->findChild<QAbstractButton *>(QS("pbAllClear"))->click();
        input->insert(QS("FF+1"));
        QCOMPARE(result->text(), QS("1 00")); // hexadecimal digits go in pairs
        QTest::mouseClick(key("binButton"), Qt::LeftButton);
        QVERIFY(!key("pb2")->isEnabled() && key("pb1")->isEnabled());
        QTest::mouseClick(key("octButton"), Qt::LeftButton);
        QVERIFY(!key("pb8")->isEnabled() && key("pb7")->isEnabled());

        // It lies on the result: a click there does not copy, and the result shrinks to leave it room.
        QClipboard *const clipboard = QGuiApplication::clipboard();
        input->clear();
        input->insert(QS("250+5"));
        QVERIFY(!result->text().isEmpty()); // something to copy
        clipboard->setText(QS("kept"));
        const auto rows = others->findChildren<QLabel *>();
        for (QLabel *const row : rows) {
            QTest::mouseClick(row, Qt::LeftButton);
        }
        QCOMPARE(clipboard->text(), QS("kept"));
        m_calc->resize(756, 800);
        QTest::qWait(20);
        const qreal besideOthers = result->font().pointSizeF();
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetScienceMode"));
        QTest::qWait(20);
        QVERIFY(result->font().pointSizeF() > besideOthers);
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetNumeralMode"));
        QTest::qWait(20);
        QCOMPARE(result->font().pointSizeF(), besideOthers);

        // The other modes calculate in decimal, and the base picked here is there on return.
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetScienceMode"));
        QVERIFY(!selector->isVisible() && !others->isVisible());
        QVERIFY(key("decButton")->isChecked() && key("pb9")->isEnabled());
        QCOMPARE(KCalcSettings::baseMode(), 8U);
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetNumeralMode"));
        QVERIFY(key("octButton")->isChecked() && !key("pb8")->isEnabled());
    }

    // There is no status bar: the display alone says what the calculator is set to.
    void testTheDisplaySaysWhatIsSet()
    {
        QVERIFY(!m_calc->findChild<QStatusBar *>());
        const auto *const frame = m_calc->findChild<QWidget *>(QS("calc_display_frame"));
        const auto shown = [frame] {
            QStringList texts;
            const auto labels = frame->findChildren<QLabel *>(QRegularExpression(QS("^(shift|memory)_label$")));
            for (const QLabel *const label : labels) {
                if (label->isVisible() && !label->text().isEmpty()) {
                    texts << label->text();
                }
            }
            const auto switches = frame->findChildren<QPushButton *>();
            for (const QPushButton *const button : switches) {
                if (button->isVisible() && button->isChecked()) {
                    texts << button->text();
                }
            }
            texts.sort();
            return texts;
        };
        KCalcSettings::setBaseMode(16);
        const auto restore = qScopeGuard([] {
            KCalcSettings::setBaseMode(10);
        });
        QTest::mouseClick(m_calc->findChild<QWidget *>(QS("radRadio")), Qt::LeftButton);
        QCOMPARE(shown(), QStringList({QS("Rad")}));
        m_calc->findChild<QLineEdit *>(QS("input_display"))->insert(QS("5"));
        m_calc->findChild<QAbstractButton *>(QS("pbMemStore"))->click();
        for (const auto &[mode, setting] : {std::pair("slotSetStatisticMode", QS("Rad")), std::pair("slotSetNumeralMode", QS("Hex"))}) {
            QVERIFY(QMetaObject::invokeMethod(m_calc.get(), mode));
            auto *const shift = m_calc->findChild<QAbstractButton *>(QS("pbShift"));
            shift->click();
            QStringList expected{QS("M"), QS("Shift"), setting};
            expected.sort();
            QCOMPARE(shown(), expected);
            shift->click();
            expected.removeOne(QS("Shift"));
            QCOMPARE(shown(), expected);
        }
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetScienceMode"));
        QTest::mouseClick(m_calc->findChild<QWidget *>(QS("degRadio")), Qt::LeftButton);
    }

    // An error message is longer than most results: it is set smaller and thinner, and has to stay so.
    void testErrorMessagesFit()
    {
        auto *const input = m_calc->findChild<QLineEdit *>(QS("input_display"));
        auto *const result = m_calc->findChild<KCalcDisplay *>(QS("calc_display"));
        for (const char *mode : {"slotSetSimpleMode", "slotSetScienceMode", "slotSetStatisticMode", "slotSetNumeralMode"}) {
            QVERIFY(QMetaObject::invokeMethod(m_calc.get(), mode));
            for (const QSize &size : {m_calc->minimumSize(), QSize(414, 620), QSize(756, 800)}) {
                m_calc->resize(size.expandedTo(m_calc->minimumSize()));
                input->clear();
                input->insert(QS("5+*3"));
                m_calc->findChild<QAbstractButton *>(QS("pbEqual"))->click();
                QTest::qWait(20);
                QCOMPARE(result->text(), QS("Malformed expression"));
                const QFont error = result->font();
                QVERIFY2(result->fontMetrics().horizontalAdvance(result->text()) <= result->contentsRect().width(), mode);

                m_calc->findChild<QAbstractButton *>(QS("pbAllClear"))->click();
                input->insert(QS("5+3"));
                QTest::qWait(20);
                QCOMPARE(result->text(), QS("8"));
                QCOMPARE(error.weight(), result->font().weight()); // as bold as a result
                QVERIFY(error.pointSizeF() < result->font().pointSizeF());
            }
        }
    }

    // A long result is set smaller rather than cut: it lost its beginning, the minus sign included.
    void testLongResultsFit()
    {
        auto *const input = m_calc->findChild<QLineEdit *>(QS("input_display"));
        auto *const result = m_calc->findChild<KCalcDisplay *>(QS("calc_display"));
        const int margin = result->style()->pixelMetric(QStyle::PM_DefaultFrameWidth, nullptr, nullptr);
        const auto check = [&](const char *where) {
            for (const QSize &size : {m_calc->minimumSize(), QSize(414, 620), QSize(560, 560), QSize(560, 700), QSize(756, 800)}) {
                m_calc->resize(size.expandedTo(m_calc->minimumSize()));
                input->clear();
                input->insert(QS("1+1"));
                QTest::qWait(20);
                const qreal usual = result->font().pointSizeF();
                // typed as well as computed, and shown before the window takes another size
                input->clear();
                input->insert(QLatin1String(where) == QLatin1String("binary") ? QS("0-1") : QS("-1/7*10^20"));
                QTest::qWait(20);
                QVERIFY2(result->text().size() > 16, qPrintable(result->text()));
                QVERIFY2(result->fontMetrics().horizontalAdvance(result->text()) <= result->contentsRect().width() - 4 * margin, where);
                m_calc->resize(m_calc->size() + QSize(200, 200));
                QTest::qWait(20);
                m_calc->resize(m_calc->size() - QSize(200, 200));
                QTest::qWait(20);
                QVERIFY2(result->fontMetrics().horizontalAdvance(result->text()) <= result->contentsRect().width() - 4 * margin, where);
                // the next short one is back to its usual size
                input->clear();
                input->insert(QS("1+1"));
                QTest::qWait(20);
                QCOMPARE(result->font().pointSizeF(), usual);
            }
        };
        for (const char *mode : {"slotSetSimpleMode", "slotSetScienceMode", "slotSetStatisticMode"}) {
            QVERIFY(QMetaObject::invokeMethod(m_calc.get(), mode));
            check(mode);
        }
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetNumeralMode"));
        m_calc->findChild<QAbstractButton *>(QS("binButton"))->click();
        check("binary");
        m_calc->findChild<QAbstractButton *>(QS("decButton"))->click();
    }

    // The light and the dark part of the display keep their size from one mode to the next.
    void testDisplayHasTheSameProportionsInEveryMode()
    {
        const bool bitset = KCalcSettings::showBitset();
        const auto *const frame = m_calc->findChild<QWidget *>(QS("calc_display_frame"));
        const auto *const result = m_calc->findChild<QWidget *>(QS("calc_display"));
        const QSize size(756, 800);
        QRect light;
        QRect dark;
        for (const bool bits : {false, true}) {
            KCalcSettings::setShowBitset(bits);
            for (const char *mode : {"slotSetSimpleMode", "slotSetScienceMode", "slotSetStatisticMode", "slotSetNumeralMode"}) {
                QVERIFY(QMetaObject::invokeMethod(m_calc.get(), mode));
                m_calc->resize(size);
                QTest::qWait(20);
                QCOMPARE(m_calc->size(), size);
                if (light.isNull()) {
                    light = frame->geometry();
                    dark = result->geometry();
                }
                QCOMPARE(frame->geometry(), light);
                QCOMPARE(result->geometry(), dark);
            }
            QCOMPARE(m_calc->findChild<QWidget *>(QS("mBitset"))->isVisible(), bits);
        }
        KCalcSettings::setShowBitset(bitset);

        // As thick below the result as on its sides; the frame leaves 8 px of window on each.
        const int side = dark.left() - 8;
        QCOMPARE(frame->width() - 8 - (dark.right() + 1), side);
        QCOMPARE(frame->height() - (dark.bottom() + 1), side);
    }

    // The value in the other bases comes and goes while one types: the keys must not follow.
    void testKeysStayPutWhileTypingANumber()
    {
        KCalcSettings::setBaseMode(10);
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetNumeralMode"));
        QCoreApplication::processEvents();
        auto *const input = m_calc->findChild<QLineEdit *>(QS("input_display"));
        const auto *const others = m_calc->findChild<QWidget *>(QS("numeralSystemView"));
        const auto place = [this](const char *name) {
            const auto *const w = m_calc->findChild<QWidget *>(QLatin1String(name));
            return QRect(w->mapTo(m_calc.get(), QPoint()), w->size());
        };
        const auto shown = [others] {
            const auto labels = others->findChildren<QWidget *>(Qt::FindDirectChildrenOnly);
            return std::count_if(labels.begin(), labels.end(), [](const QWidget *w) {
                return w->isVisible();
            });
        };
        const QSize window = m_calc->size();
        const QRect seven = place("pb7");
        const QRect result = place("calc_display");
        QCOMPARE(shown(), 0);
        const qreal type = m_calc->findChild<QWidget *>(QS("calc_display"))->font().pointSizeF();
        for (const QString &text : {QS("5"), QS("5+"), QS("5+3"), QS("18446744073709551615"), QString()}) {
            input->clear();
            input->insert(text);
            QCoreApplication::processEvents();
            QCOMPARE(shown(), text.isEmpty() || text == QS("5+") ? 0 : 3);
            QCOMPARE(place("pb7"), seven);
            QCOMPARE(place("calc_display"), result);
            QCOMPARE(m_calc->findChild<QWidget *>(QS("calc_display"))->font().pointSizeF(), type);
            QCOMPARE(m_calc->size(), window);
            QVERIFY(place("calc_display").contains(place("numeralSystemView"))); // 64 binary digits included
        }
    }

    // x² and Dat are two rows high, like +, and every column of the left pad ends level.
    void testTallKeys()
    {
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetStatisticMode"));
        const auto geometry = [this](const char *name) {
            const auto *const key = m_calc->findChild<QAbstractButton *>(QLatin1String(name));
            return key && key->isVisible() ? key->geometry() : QRect();
        };
        const auto level = [](int a, int b) {
            return qAbs(a - b) <= 1;
        };
        QTRY_VERIFY(geometry("pbDat").isValid());
        QVERIFY(level(geometry("pbSquare").top(), geometry("pbTan").top()));
        QVERIFY(level(geometry("pbSquare").bottom(), geometry("pbLog").bottom()));
        QVERIFY(level(geometry("pbDat").top(), geometry("pbLog").top()));
        QVERIFY(level(geometry("pbDat").bottom(), geometry("pbLn").bottom()));
        QVERIFY(level(geometry("pbCSt").bottom(), geometry("pbI").bottom()));
        QVERIFY(level(geometry("pbEE").bottom(), geometry("pbI").bottom()));

        // Same in the numeral system mode, where nothing else fills the last row.
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetNumeralMode"));
        QTRY_VERIFY(geometry("pbCmp").isValid());
        QVERIFY(level(geometry("pbCmp").top(), geometry("pbPower").top()));
        QVERIFY(level(geometry("pbCmp").bottom(), geometry("pbEE").bottom()));
    }

    // A narrow window grows for A to F, and stayed like that in the other bases.
    void testWindowWidthAfterHexadecimal_data()
    {
        QTest::addColumn<bool>("history");
        QTest::newRow("alone") << false;
        QTest::newRow("with the history") << true;
    }

    void testWindowWidthAfterHexadecimal()
    {
        QFETCH(const bool, history);
        const auto key = [this](const char *name) {
            return m_calc->findChild<QAbstractButton *>(QLatin1String(name));
        };
        const QSize before = m_calc->size();
        const auto restore = qScopeGuard([&] {
            key("decButton")->click();
            QMetaObject::invokeMethod(m_calc.get(), "slotHistoryshow", Q_ARG(bool, false));
            QMetaObject::invokeMethod(m_calc.get(), "slotSetScienceMode");
            m_calc->resize(before);
        });
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetNumeralMode"));
        key("decButton")->click();
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotHistoryshow", Q_ARG(bool, history)));
        activate(m_calc.get());
        m_calc->resize(1, 500);
        QTRY_COMPARE(m_calc->width(), m_calc->minimumWidth());
        const int narrowest = m_calc->width();

        for (const int width : {narrowest, narrowest + 20}) {
            for (const char *const base : {"octButton", "binButton", "decButton"}) {
                m_calc->resize(width, 500);
                QCoreApplication::processEvents();
                key("hexButton")->click();
                QTRY_VERIFY(m_calc->width() > narrowest + 20);
                key(base)->click();
                QTRY_COMPARE(m_calc->size(), QSize(width, 500));
            }
        }

        // Not when there was room, nor when it was made larger since.
        m_calc->resize(narrowest + 300, 500);
        key("hexButton")->click();
        key("decButton")->click();
        QTest::qWait(50);
        QCOMPARE(m_calc->width(), narrowest + 300);
        m_calc->resize(narrowest, 500);
        key("hexButton")->click();
        QTRY_VERIFY(m_calc->width() > narrowest + 20);
        m_calc->resize(narrowest + 250, 500);
        key("decButton")->click();
        QTest::qWait(50);
        QCOMPARE(m_calc->width(), narrowest + 250);
    }

    // A to F have the same size, and are only there in hexadecimal.
    void testHexDigits()
    {
        const uint savedBase = KCalcSettings::baseMode();
        const auto restore = qScopeGuard([this, savedBase] {
            m_calc->findChild<QAbstractButton *>(QS("decButton"))->click();
            QMetaObject::invokeMethod(m_calc.get(), "slotSetScienceMode");
            KCalcSettings::setBaseMode(savedBase);
        });
        const auto key = [this](const QString &name) {
            return m_calc->findChild<QAbstractButton *>(name);
        };
        const auto shown = [&key] {
            QString letters;
            for (const QChar letter : QS("ABCDEF")) {
                letters += key(QS("pb") + letter)->isVisible() ? QString(letter) : QString();
            }
            return letters;
        };
        // Started in the base of the last time.
        for (const uint base : {10U, 16U}) {
            QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetScienceMode"));
            QCOMPARE(shown(), QString());
            KCalcSettings::setBaseMode(base);
            QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetNumeralMode"));
            QCOMPARE(shown(), base == 16 ? QS("ABCDEF") : QString());
        }
        m_calc->resize(700, 500);
        for (const char *const base : {"hexButton", "octButton", "hexButton", "binButton", "hexButton", "decButton"}) {
            key(QLatin1String(base))->click();
            const bool hexadecimal = qstrcmp(base, "hexButton") == 0;
            QCOMPARE(shown(), hexadecimal ? QS("ABCDEF") : QString());
            if (hexadecimal) {
                QTRY_VERIFY(key(QS("pbA"))->x() > key(QS("pbMod"))->geometry().right());
                for (const QChar letter : QS("BCDEF")) {
                    const QSize size = key(QS("pb") + letter)->size();
                    QCOMPARE(size.width(), key(QS("pbA"))->width());
                    QVERIFY(qAbs(size.height() - key(QS("pbA"))->height()) <= 1);
                }
                // Six for seven rows: they fill the whole height.
                QVERIFY(qAbs(key(QS("pbA"))->y() - key(QS("pbMod"))->y()) <= 1);
                QVERIFY(qAbs(key(QS("pbF"))->geometry().bottom() - key(QS("pbEE"))->geometry().bottom()) <= 1);
            } else {
                QTRY_VERIFY(qAbs(key(QS("pbMod"))->width() - key(QS("pb7"))->width()) <= 1); // as wide as the digits
            }
        }
    }

    void testCtrlHeldAndReleasedInTheWindow()
    {
        const QString clear = label(QS("pbAllClear"));

        pressCtrl();
        QCOMPARE(label(QS("pbSin")), QS("S"));
        QVERIFY(label(QS("pbAllClear")) != clear);

        releaseCtrl();
        QCOMPARE(label(QS("pbSin")), QS("sin"));
        QCOMPARE(label(QS("pbAllClear")), clear);
        QCOMPARE(label(QS("pbPeriod")), QS(","));
    }

    // The reported bug.
    void testLabelsComeBackWhenAnotherWindowIsActivated()
    {
        const QString clear = label(QS("pbAllClear"));
        const QString sqrt = label(QS("pbSqrt")); // has no shortcut: blank while Ctrl is held
        QVERIFY(!sqrt.isEmpty());
        QWidget other;
        other.show();
        activate(&other); // showing it activates it, but later: wait, or it steals the focus back
        activate(m_calc.get());

        pressCtrl();
        QCOMPARE(label(QS("pbSin")), QS("S"));
        QCOMPARE(label(QS("pbSqrt")), QString());

        activate(&other);
        QCOMPARE(label(QS("pbSin")), QS("sin"));
        QCOMPARE(label(QS("pbSqrt")), sqrt);
        QCOMPARE(label(QS("pbAllClear")), clear);
        QCOMPARE(label(QS("pbPeriod")), QS(","));

        // Back with Ctrl still down: plain labels, and the late release changes nothing.
        activate(m_calc.get());
        QCOMPARE(label(QS("pbSin")), QS("sin"));
        releaseCtrl();
        QCOMPARE(label(QS("pbSin")), QS("sin"));

        // And the hint still works afterwards.
        pressCtrl();
        QCOMPARE(label(QS("pbSin")), QS("S"));
        releaseCtrl();
        QCOMPARE(label(QS("pbSin")), QS("sin"));
    }

    // The label that comes back is the one of the current mode, not the unshifted one.
    void testShiftModeSurvives()
    {
        auto *const shift = m_calc->findChild<QAbstractButton *>(QS("pbShift"));
        QVERIFY(shift);
        shift->click();
        const QString shifted = label(QS("pbSin"));
        QVERIFY(shifted != QS("sin"));

        QWidget other;
        other.show();
        activate(&other); // showing it activates it, but later: wait, or it steals the focus back
        activate(m_calc.get());

        pressCtrl();
        QCOMPARE(label(QS("pbSin")), QS("S"));
        activate(&other);
        QCOMPARE(label(QS("pbSin")), shifted);
        QVERIFY(shift->isChecked());

        activate(m_calc.get());
        releaseCtrl();
        shift->click();
        QCOMPARE(label(QS("pbSin")), QS("sin"));
    }

    void testLabelsComeBackWhenTheSettingsOpen()
    {
        pressCtrl();
        QCOMPARE(label(QS("pbSin")), QS("S"));

        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "showSettings"));
        QTRY_COMPARE(label(QS("pbSin")), QS("sin"));
        QVERIFY(m_calc->isVisible() && !m_calc->isActiveWindow());
    }

    // A menu takes the keyboard without deactivating the window, so it needs its own look.
    // Every one of them: Constants is built apart from the others, and again on a mode change.
    void testCtrlReleasedWhileAMenuIsOpen()
    {
        checkEveryMenu();

        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetSimpleMode"));
        QVERIFY(QMetaObject::invokeMethod(m_calc.get(), "slotSetScienceMode"));
        checkEveryMenu();
    }
};

QTEST_MAIN(SmartKCalcWindowTest)

#include "smartkcalc_window_test.moc"
