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

#include <QFile>
#include <QLocale>
#include <QMenu>
#include <QMenuBar>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QWindow>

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
