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
#include "../kcalc_settings.h"

#include <KAboutData>
#include <KLocalizedString>

#include <QClipboard>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QMenuBar>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QWindow>

#include <clocale>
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
