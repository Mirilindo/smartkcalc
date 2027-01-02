/*
    SPDX-FileCopyrightText: 2001-2013 Evan Teran <evan.teran@gmail.com>
    SPDX-FileCopyrightText: 2006 Michel Marti <mma@objectxp.com>
    SPDX-FileCopyrightText: 1996-2000 Bernd Johannes Wuebben <wuebben@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "kcalc.h"
#include "kcalc_debug.h"
#include "kcalc_version.h"

#include <QActionGroup>
#include <QApplication>
#include <QButtonGroup>
#include <QCommandLineParser>
#include <QCursor>
#include <QDomDocument>
#include <QFile>
#include <QIcon>
#include <QKeyEvent>
#include <QMenuBar>
#include <QShortcut>
#include <QStyle>
#include <QTimer>

#include <KAboutData>
#include <KAcceleratorManager>
#include <KActionCollection>
#include <KColorMimeData>
#include <KConfigDialog>
#include <KCrash>
#include <KIconTheme>
#include <KStandardAction>
#include <KToggleAction>
#include <KToolBar>
#include <KXMLGUIFactory>

#define HAVE_STYLE_MANAGER __has_include(<KStyleManager>)
#if HAVE_STYLE_MANAGER
#include <KStyleManager>
#endif

#include <algorithm>
#include <cmath>

#include "kcalc_bitset.h"
#include "kcalc_const_menu.h"
#include "kcalc_display.h"
#include "kcalc_history.h"
#include "kcalc_number_format.h"
#include "kcalc_settings.h"

namespace
{
const int maxprecision = 1000;

// Digits the engine carries beyond the ones on display. Without any, every step was rounded to
// what the display shows, and the errors showed there too: ln(1.0001) was wrong from its ninth
// digit on. They also bring sqrt(5)^2 back to 5: it came out just below, which is 4 in base 16.
const int guardDigits = 20;

// Corner radius of the keypad buttons, in pixels. Single knob for the rounding:
// 0 gives square keys back, but see setColors() -- the keys are painted by
// stylesheet either way, so 0 is not the same as the pre-fork native rendering.
const int kButtonCornerRadius = 8;

// How much bigger than the default UI font the input line is drawn. Unlike the result
// display and the buttons, it has no geometry of its own to scale against, so the factor
// is flat. It stays under the result's size: the expression is what leads to it.
const qreal kInputFontScale = 1.4;
// Same for the value in the other bases, under the result.
const qreal kOtherBasesFontScale = 1.3;
const int kResultMinimumHeight = 60;

// The two label colors the keys pick from. Deliberately not pure black/white (too harsh on a
// filled key) and deliberately not the palette's text color: the key color is ours, so the
// contrast against it has to be ours too, or a theme whose text happens to match a fill would
// erase the label.
const QColor kKeyTextOnLight(0x1b, 0x1e, 0x20);
const QColor kKeyTextOnDark(0xf2, 0xf5, 0xf7);

// The dark counterpart of the palette documented in kcalc.kcfg, same four tiers and the same
// two signals -- brightness still says how much a key belongs to the number field, so the
// digits stay the lightest surface of the keypad, only now within a dark range. It is built in
// rather than configurable: a user who picks their own color for a role keeps it in both
// schemes (see setColors), and doubling the ten settings entries to hold a second palette
// would double the Settings page for something almost nobody edits twice.
enum KeyRole {
    RoleConstants,
    RoleClear,
    RoleResult,
    RolePlusMinus,
    RoleMulDiv,
    RolePercentSqrt,
    RoleSignParen,
    RoleAdvanced,
    RoleFunction,
    RoleTrig,
    RoleLog,
    RolePower,
    RoleImaginary,
    RoleMemory,
    RoleStat,
    RoleStatData,
    RoleLogic,
    RoleNumber,
    RoleComma
};

QColor darkColorFor(int role)
{
    switch (role) {
    // The whole neutral ramp sits well clear of the window itself (a dark theme's background
    // is around #202326): a key only one step above it reads as a hole rather than a key, so
    // even the quietest tier stays visibly lighter than what it is drawn on.
    case RoleNumber:
        return QColor(0x4d, 0x57, 0x61); // the field: lightest key of the dark keypad
    case RoleComma:
        return QColor(0x41, 0x4a, 0x54); // one step down, adjacent to the digits
    case RolePlusMinus:
    case RoleMulDiv:
        return QColor(0x35, 0x76, 0xb0); // one blue for the four arithmetic operations
    // Red and green are deliberately matched in luminance (both ~0.165), exactly as the light
    // palette matches #c0392b and #15794b (~0.143): the two loudest keys must carry the same
    // weight. It is also what keeps their labels white -- at the earlier #35916a (0.221) the
    // computed contrast tipped the other way and this one key wore a dark label, alone in a
    // keypad of white ones. A tier-1 fill must stay below ~0.195 for the white label to win.
    case RoleResult:
        return QColor(0x2d, 0x7f, 0x5c); // green, never the same as clear
    case RoleClear:
        return QColor(0xb3, 0x54, 0x50); // red
    case RolePercentSqrt:
    case RoleSignParen:
        return QColor(0x39, 0x42, 0x4b);
    // The advanced families: the tier-4 lightness, a low-chroma tint each (OKLCH L 0.37,
    // C 0.045), so only the hue tells them apart -- see the note in kcalc.kcfg.
    case RoleFunction:
        return QColor(0x45, 0x3a, 0x53); // mauve
    // Groups inside a family, a little more chroma so that they can be told apart.
    case RoleTrig:
        return QColor(0x52, 0x4a, 0x7e); // violet
    case RoleLog:
        return QColor(0x6a, 0x3b, 0x56); // pink
    case RolePower:
        return QColor(0x77, 0x42, 0x2f); // peach
    case RoleImaginary:
        return QColor(0x4a, 0x50, 0x23); // olive
    case RoleStatData:
        return QColor(0x29, 0x63, 0x62); // deeper teal
    case RoleMemory:
        return QColor(0x4e, 0x3c, 0x24); // sand
    case RoleStat:
        return QColor(0x1f, 0x47, 0x47); // teal
    case RoleLogic:
        return QColor(0x33, 0x46, 0x2f); // sage
    case RoleAdvanced:
    case RoleConstants:
    default:
        return QColor(0x31, 0x3a, 0x42); // least used, quietest -- but still clearly a key
    }
}

// What the keys sit on under a light theme, whose own background is nearly white: the digits, the
// largest group, barely showed on it. This grey lies between the two neutral groups instead, the
// digits coming out lighter than it and the quiet keys (Shift, parentheses, %) darker. It has to
// stay light and without a hue: a slate deep enough to carry every key took the quiet ones in.
// A dark theme's background needs no help, all the keys being lighter than it already.
const QColor kLightBody(0xdc, 0xdf, 0xe3);

// WCAG relative luminance. Needed rather than QColor::lightness() because the perceived
// weight of a color is not its HSL lightness: a saturated blue and a yellow of the same
// lightness are nowhere near as readable behind the same label.
double relativeLuminance(const QColor &c)
{
    auto channel = [](double v) {
        return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * channel(c.redF()) + 0.7152 * channel(c.greenF()) + 0.0722 * channel(c.blueF());
}

double contrastRatio(const QColor &a, const QColor &b)
{
    const double la = relativeLuminance(a);
    const double lb = relativeLuminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

// Whichever of the two label colors is more readable on this key. Computing it, rather than
// storing it, is what makes any fill safe -- the built-in dark palette, and equally a color
// the user picks by hand in Settings.
QColor keyTextColorFor(const QColor &background)
{
    return contrastRatio(background, kKeyTextOnDark) >= contrastRatio(background, kKeyTextOnLight) ? kKeyTextOnDark : kKeyTextOnLight;
}

QColor mixed(const QColor &a, const QColor &b, qreal share)
{
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * share, //
                            a.greenF() + (b.greenF() - a.greenF()) * share,
                            a.blueF() + (b.blueF() - a.blueF()) * share);
}

// A toggled key (Shift, Hyp) keeps its hue and swaps its tone: deep on a light keypad, bright on
// a dark one. That is the strongest difference available without adding a color to learn.
QColor activeColorFor(const QColor &color)
{
    const qreal hue = qMax(color.hslHueF(), 0.0F); // -1 for a pure grey
    return relativeLuminance(color) > 0.3 ? QColor::fromHslF(hue, color.hslSaturationF() * 0.75, 0.38) //
                                          : QColor::fromHslF(hue, color.hslSaturationF(), 0.80);
}

// Rounded keys. This gives up native button rendering for the whole keypad: Qt only honours
// border-radius once the widget is drawn through the CSS box model, and a button drawn that way
// loses the style's gradient and hover/pressed feedback. Hence every key is painted here,
// feedback included. The feedback shades and the label are derived from the one color of the
// role, which stays the single thing the user picks.
void paintKeys(const QColor &color, const QColor &window, const QList<QAbstractButton *> &buttons)
{
    // Drawn as a keycap: a deeper edge at the bottom, which gives way when the key goes down.
    const QColor edge = color.darker(relativeLuminance(color) < 0.3 ? 150 : 128);
    const QColor textColor = keyTextColorFor(color);
    const QString css =
        QStringLiteral(
            "QPushButton { background-color: %1; color: %6; border: none; border-bottom: 3px solid %5; border-radius: %4px }"
            "QPushButton:hover { background-color: %2 }"
            "QPushButton:pressed, QPushButton:checked { border-bottom: 1px solid %5; margin-top: 2px }"
            "QPushButton:pressed { background-color: %3 }"
            "QPushButton:disabled { color: palette(mid); background-color: %7; border-bottom-color: %8 }")
            .arg(color.name(), color.lighter(112).name(), color.darker(112).name())
            .arg(kButtonCornerRadius)
            .arg(edge.name(), textColor.name(), mixed(color, window, 0.75).name(), mixed(edge, window, 0.75).name()); // a disabled key sinks into the window
    for (QAbstractButton *const btn : buttons) {
        // KCalcButton paints its own label (rich text, for keys like x^2), so the stylesheet's
        // color: never reaches it and has to be pushed in -- before the stylesheet, whose
        // repaint then already has it.
        if (auto *const calcButton = qobject_cast<KCalcButton *>(btn)) {
            calcButton->setTextColor(textColor);
        }
        btn->setStyleSheet(css);
    }
}
}

//------------------------------------------------------------------------------
// Name: KCalculator
// Desc: constructor
//------------------------------------------------------------------------------
KCalculator::KCalculator(QWidget *parent)
    : KXmlGuiWindow(parent)
    , m_memoryNum(0.0)
    , m_baseMode(10)
    , m_core()
{
    // central widget to contain all the elements
    auto const central = new QWidget(this);
    central->setLayoutDirection(Qt::LeftToRight);
    setCentralWidget(central);
    KAcceleratorManager::setNoAccel(central);

    setAutoSaveSettings(QStringLiteral("KCalcMainWindow"));

    // load science constants from xml-file
    loadConstants(QStringLiteral(":/kcalc/scienceconstants.xml"));

    // setup interface (order is critical)
    setupUi(central);
    setupMainActions();
    createGUI();
    // An open menu receives the Ctrl release in our place, without deactivating the window:
    // same stuck shortcuts as in event(), so put the labels back as the menu opens.
    const auto topLevelMenus = menuBar()->actions();
    for (const QAction *const action : topLevelMenus) {
        if (action->menu()) {
            connect(action->menu(), &QMenu::aboutToShow, this, [this]() {
                Q_EMIT switchShowAccels(false);
            });
        }
    }
    setupDisplay();
    setupKeys();

    // Shift is for one key: that key switches it off, once its own slot (connected first) has
    // run. Not the display: it is refreshed while a key is still at work, or not at all.
    const auto keys = findChildren<KCalcButton *>();
    for (const KCalcButton *const key : keys) {
        if (key != pbShift && key != pbHyp) { // Shift and Hyp go together
            connect(key, &KCalcButton::clicked, this, &KCalculator::switchShiftOff);
        }
    }
    connect(input_display, &KCalcInputDisplay::typed, this, &KCalculator::switchShiftOff);

    toolBar()->hide(); // hide by default

    hexButton->setText(i18nc("Hexadecimal numeral system", "Hex"));
    decButton->setText(i18nc("Decimal numeral system", "Dec"));
    octButton->setText(i18nc("Octal numeral system", "Oct"));
    binButton->setText(i18nc("Binary numeral system", "Bin"));
    m_baseChooseGroup = new QButtonGroup(this);
    m_baseChooseGroup->setExclusive(true);
    m_baseChooseGroup->addButton(hexButton, HexMode);
    m_baseChooseGroup->addButton(decButton, DecMode);
    m_baseChooseGroup->addButton(octButton, OctMode);
    m_baseChooseGroup->addButton(binButton, BinMode);
    connect(m_baseChooseGroup, &QButtonGroup::idToggled, this, [this](int, bool checked) {
        if (checked) { // the one that goes off says nothing new
            slotBaseSelected();
        }
    });
    // Only a base the user picked is remembered, not the return to decimal in the other modes.
    connect(m_baseChooseGroup, &QButtonGroup::idClicked, this, [](int base) {
        KCalcSettings::setBaseMode(base);
    });

    m_angleChooseGroup = new QButtonGroup(this);
    m_angleChooseGroup->setExclusive(true);
    m_angleChooseGroup->addButton(degRadio, DegMode);
    m_angleChooseGroup->addButton(radRadio, RadMode);
    m_angleChooseGroup->addButton(gradRadio, GradMode);
    for (QAbstractButton *const button : m_angleChooseGroup->buttons() + m_baseChooseGroup->buttons()) {
        KAcceleratorManager::setNoAccel(button); // no underlined letter, not even one added by the desktop
    }
    connect(m_angleChooseGroup, &QButtonGroup::buttonToggled, this, &KCalculator::slotAngleSelected);

    // additional menu setup
    m_constantsMenu = createConstantsMenu();
    menuBar()->insertMenu((menuBar()->actions)()[2], m_constantsMenu);

    // misc setup
    setColors();
    setBaseFont(KCalcSettings::buttonFont());
    setFonts();

    // Show the result in the app's caption in taskbar (wishlist - bug #52858)
    if (KCalcSettings::captionResult()) {
        connect(calc_display, &KCalcDisplay::changedText, this, &KCalculator::setWindowTitle);
    }

    calc_display->changeSettings();
    calc_history->changeSettings();
    numeralSystemView->changeSettings();
    m_updateHistoryWindow = true;
    setPrecision();

    updateGeometry();

    updateDisplay(UpdateClear);
    // clear history, otherwise we have a leading "0" in it
    calc_history->clearHistory();

    // set angle mode and base mode before mangling GUI
    setAngle();
    setBase();

    // misc settings
    KCalcSettings::EnumCalculatorMode::type calculatorMode = KCalcSettings::calculatorMode();

    switch (calculatorMode) {
    case KCalcSettings::EnumCalculatorMode::science:
        m_actionModeScience->trigger();
        break;
    case KCalcSettings::EnumCalculatorMode::statistics:
        m_actionModeStatistic->trigger();
        break;
    case KCalcSettings::EnumCalculatorMode::numeral:
        m_actionModeNumeral->trigger();
        break;
    case KCalcSettings::EnumCalculatorMode::simple:
    default:
        m_actionModeSimple->trigger();
    }
    m_isStillInLaunch = false;

    calc_display->setFocus();
}

//------------------------------------------------------------------------------
// Name: ~KCalculator
// Desc: deconstructor
//------------------------------------------------------------------------------
KCalculator::~KCalculator()
{
    KCalcSettings::self()->save();
}

//------------------------------------------------------------------------------
// Name: setupMainActions
// Desc: connects all of the basic actions
//------------------------------------------------------------------------------
void KCalculator::setupMainActions()
{
    // file menu
    KStandardAction::quit(this, &KCalculator::close, actionCollection());

    // edit menu
    KStandardAction::undo(input_display, &KCalcInputDisplay::undoCalculation, actionCollection());
    KStandardAction::redo(input_display, &KCalcInputDisplay::redoCalculation, actionCollection());
    KStandardAction::cut(calc_display, &KCalcDisplay::slotCut, actionCollection());
    KStandardAction::copy(calc_display, &KCalcDisplay::slotCopy, actionCollection());
    KStandardAction::paste(this, &KCalculator::slotPaste, actionCollection());

    // mode menu
    auto modeGroup = new QActionGroup(this);

    m_actionModeSimple = actionCollection()->add<KToggleAction>(QStringLiteral("mode_simple"));
    m_actionModeSimple->setActionGroup(modeGroup);
    m_actionModeSimple->setText(i18n("Simple Mode"));
    connect(m_actionModeSimple, &KToggleAction::triggered, this, &KCalculator::slotSetSimpleMode);

    m_actionModeScience = actionCollection()->add<KToggleAction>(QStringLiteral("mode_science"));
    m_actionModeScience->setActionGroup(modeGroup);
    m_actionModeScience->setText(i18n("Science Mode"));
    connect(m_actionModeScience, &KToggleAction::triggered, this, &KCalculator::slotSetScienceMode);

    m_actionModeStatistic = actionCollection()->add<KToggleAction>(QStringLiteral("mode_statistics"));
    m_actionModeStatistic->setActionGroup(modeGroup);
    m_actionModeStatistic->setText(i18n("Statistic Mode"));
    connect(m_actionModeStatistic, &KToggleAction::triggered, this, &KCalculator::slotSetStatisticMode);

    m_actionModeNumeral = actionCollection()->add<KToggleAction>(QStringLiteral("mode_numeral"));
    m_actionModeNumeral->setActionGroup(modeGroup);
    m_actionModeNumeral->setText(i18n("Numeral System Mode"));
    connect(m_actionModeNumeral, &KToggleAction::triggered, this, &KCalculator::slotSetNumeralMode);

    // settings menu
    m_actionHistoryShow = actionCollection()->add<KToggleAction>(QStringLiteral("show_history"));
    m_actionHistoryShow->setText(i18n("Show &History"));
    m_actionHistoryShow->setChecked(true);
    actionCollection()->setDefaultShortcut(m_actionHistoryShow, Qt::CTRL | Qt::Key_H);
    connect(m_actionHistoryShow, &KToggleAction::toggled, this, &KCalculator::slotHistoryshow);

    m_actionConstantsShow = actionCollection()->add<KToggleAction>(QStringLiteral("show_constants"));
    m_actionConstantsShow->setText(i18n("Constants &Buttons"));
    m_actionConstantsShow->setChecked(true);
    connect(m_actionConstantsShow, &KToggleAction::toggled, this, &KCalculator::slotConstantsShow);

    m_actionBitsetShow = actionCollection()->add<KToggleAction>(QStringLiteral("show_bitset"));
    m_actionBitsetShow->setText(i18n("Show B&it Edit"));
    m_actionBitsetShow->setChecked(true);
    connect(m_actionBitsetShow, &KToggleAction::toggled, this, &KCalculator::slotBitsetshow);

    m_actionForceScientificNotation = actionCollection()->add<KToggleAction>(QStringLiteral("force_scientific_notation"));
    m_actionForceScientificNotation->setText(i18nc("Show calculation result on the output display always in scientific notation", "Force scientific notation"));
    m_actionForceScientificNotation->setChecked(KCalcSettings::forceScientificNotation());
    connect(m_actionForceScientificNotation, &KToggleAction::toggled, this, &KCalculator::slotToggleForceScientificNotation);

    KStandardAction::preferences(this, &KCalculator::showSettings, actionCollection());

    KStandardAction::keyBindings(guiFactory(), &KXMLGUIFactory::showConfigureShortcutsDialog, actionCollection());
}

//------------------------------------------------------------------------------
// Name: createConstantsMenu
// Desc: creates and returns a pointer to the constant menu
//------------------------------------------------------------------------------
KCalcConstMenu *KCalculator::createConstantsMenu()
{
    auto const menu = new KCalcConstMenu(i18n("&Constants"), this);
    connect(menu, &KCalcConstMenu::triggeredConstant, this, &KCalculator::slotConstantToDisplay);
    // Not there yet when the constructor connects the other menus, and rebuilt on mode changes.
    connect(menu, &QMenu::aboutToShow, this, [this]() {
        Q_EMIT switchShowAccels(false);
    });
    return menu;
}

//------------------------------------------------------------------------------
// Name: setupNumberKeys
// Desc: sets up number keys and related shortcuts
//------------------------------------------------------------------------------
void KCalculator::setupNumberKeys()
{
    m_numButtonGroup = new QButtonGroup(this);
    connect(m_numButtonGroup, &QButtonGroup::buttonClicked, this, &KCalculator::slotNumberclicked);

    m_numButtonGroup->addButton(pb0, 0);
    m_numButtonGroup->addButton(pb1, 1);
    m_numButtonGroup->addButton(pb2, 2);
    m_numButtonGroup->addButton(pb3, 3);
    m_numButtonGroup->addButton(pb4, 4);
    m_numButtonGroup->addButton(pb5, 5);
    m_numButtonGroup->addButton(pb6, 6);
    m_numButtonGroup->addButton(pb7, 7);
    m_numButtonGroup->addButton(pb8, 8);
    m_numButtonGroup->addButton(pb9, 9);
    m_numButtonGroup->addButton(pbA, 0xA);
    m_numButtonGroup->addButton(pbB, 0xB);
    m_numButtonGroup->addButton(pbC, 0xC);
    m_numButtonGroup->addButton(pbD, 0xD);
    m_numButtonGroup->addButton(pbE, 0xE);
    m_numButtonGroup->addButton(pbF, 0xF);
    connect(this, &KCalculator::switchShowAccels, pb0, &KCalcButton::slotSetAccelDisplayMode);
    connect(this, &KCalculator::switchShowAccels, pb1, &KCalcButton::slotSetAccelDisplayMode);
    connect(this, &KCalculator::switchShowAccels, pb2, &KCalcButton::slotSetAccelDisplayMode);
    connect(this, &KCalculator::switchShowAccels, pb3, &KCalcButton::slotSetAccelDisplayMode);
    connect(this, &KCalculator::switchShowAccels, pb4, &KCalcButton::slotSetAccelDisplayMode);
    connect(this, &KCalculator::switchShowAccels, pb5, &KCalcButton::slotSetAccelDisplayMode);
    connect(this, &KCalculator::switchShowAccels, pb6, &KCalcButton::slotSetAccelDisplayMode);
    connect(this, &KCalculator::switchShowAccels, pb7, &KCalcButton::slotSetAccelDisplayMode);
    connect(this, &KCalculator::switchShowAccels, pb8, &KCalcButton::slotSetAccelDisplayMode);
    connect(this, &KCalculator::switchShowAccels, pb9, &KCalcButton::slotSetAccelDisplayMode);
    connect(this, &KCalculator::switchShowAccels, pbA, &KCalcButton::slotSetAccelDisplayMode);
    connect(this, &KCalculator::switchShowAccels, pbB, &KCalcButton::slotSetAccelDisplayMode);
    connect(this, &KCalculator::switchShowAccels, pbC, &KCalcButton::slotSetAccelDisplayMode);
    connect(this, &KCalculator::switchShowAccels, pbD, &KCalcButton::slotSetAccelDisplayMode);
    connect(this, &KCalculator::switchShowAccels, pbE, &KCalcButton::slotSetAccelDisplayMode);
    connect(this, &KCalculator::switchShowAccels, pbF, &KCalcButton::slotSetAccelDisplayMode);
}

//------------------------------------------------------------------------------
// Name: setupRightKeypad
// Desc: sets up right keypad keys and related shortcuts
//------------------------------------------------------------------------------
void KCalculator::setupRightKeypad()
{
    connect(pbShift, &KCalcButton::toggled, this, &KCalculator::slotShifttoggled);
    connect(this, &KCalculator::switchShowAccels, pbShift, &KCalcButton::slotSetAccelDisplayMode);

    pbBackspace->setShortcut(QKeySequence(Qt::Key_Backspace));
    new QShortcut(Qt::Key_PageUp, pbBackspace, pbBackspace, &KCalcButton::animateClick);
    connect(pbBackspace, &KCalcButton::clicked, this, &KCalculator::slotBackspaceclicked);
    connect(this, &KCalculator::switchShowAccels, pbBackspace, &KCalcButton::slotSetAccelDisplayMode);

    pbClear->setShortcut(QKeySequence(Qt::Key_Escape));
    new QShortcut(Qt::Key_Home, pbClear, pbClear, &KCalcButton::animateClick);
    connect(pbClear, &KCalcButton::clicked, this, &KCalculator::slotClearclicked);
    connect(this, &KCalculator::switchShowAccels, pbClear, &KCalcButton::slotSetAccelDisplayMode);

    pbAllClear->setShortcut(QKeySequence(Qt::Key_Delete));
    new QShortcut(Qt::Key_PageDown, pbAllClear, pbAllClear, &KCalcButton::animateClick);
    connect(pbAllClear, &KCalcButton::clicked, this, &KCalculator::slotAllClearclicked);
    connect(this, &KCalculator::switchShowAccels, pbAllClear, &KCalcButton::slotSetAccelDisplayMode);
    // also clear the content of the history when clicked
    connect(pbAllClear, &KCalcButton::clicked, calc_history, &KCalcHistory::clearHistory);

    pbParenOpen->setShortcut(QKeySequence(Qt::Key_ParenLeft));
    connect(pbParenOpen, &KCalcButton::clicked, this, &KCalculator::slotParenOpenclicked);
    connect(this, &KCalculator::switchShowAccels, pbParenOpen, &KCalcButton::slotSetAccelDisplayMode);

    pbParenClose->setShortcut(QKeySequence(Qt::Key_ParenRight));
    connect(pbParenClose, &KCalcButton::clicked, this, &KCalculator::slotParenCloseclicked);
    connect(this, &KCalculator::switchShowAccels, pbParenClose, &KCalcButton::slotSetAccelDisplayMode);

    pbMemRecall->setDisabled(true); // nothing in memory at start
    connect(pbMemRecall, &KCalcButton::clicked, this, &KCalculator::slotMemRecallclicked);
    connect(this, &KCalculator::switchShowAccels, pbMemRecall, &KCalcButton::slotSetAccelDisplayMode);

    connect(pbMemClear, &KCalcButton::clicked, this, &KCalculator::slotMemClearclicked);
    connect(this, &KCalculator::switchShowAccels, pbMemClear, &KCalcButton::slotSetAccelDisplayMode);

    pbMemPlusMinus->addMode(ModeNormal, i18nc("Add display to memory", "M+"), i18n("Add display to memory"));
    pbMemPlusMinus->addMode(ModeShift, i18nc("Subtract from memory", "M\xe2\x88\x92"), i18n("Subtract from memory"));
    connect(pbMemPlusMinus, &KCalcButton::clicked, this, &KCalculator::slotMemPlusMinusclicked);
    connect(this, &KCalculator::switchShowAccels, pbMemPlusMinus, &KCalcButton::slotSetAccelDisplayMode);
    connect(this, &KCalculator::switchMode, pbMemPlusMinus, &KCalcButton::slotSetMode);

    connect(pbMemStore, &KCalcButton::clicked, this, &KCalculator::slotMemStoreclicked);
    connect(this, &KCalculator::switchShowAccels, pbMemStore, &KCalcButton::slotSetAccelDisplayMode);

    pbPercent->setShortcut(QKeySequence(Qt::Key_Percent));
    connect(pbPercent, &KCalcButton::clicked, this, &KCalculator::slotPercentclicked);
    connect(this, &KCalculator::switchShowAccels, pbPercent, &KCalcButton::slotSetAccelDisplayMode);

    pbPlusMinus->setShortcut(QKeySequence(Qt::Key_Backslash));
    connect(pbPlusMinus, &KCalcButton::clicked, this, &KCalculator::slotPlusMinusclicked);
    connect(this, &KCalculator::switchShowAccels, pbPlusMinus, &KCalcButton::slotSetAccelDisplayMode);
}

//------------------------------------------------------------------------------
// Name: setupNumericKeypad
// Desc: sets up numeric keys and related shortcuts
//------------------------------------------------------------------------------
void KCalculator::setupNumericKeypad()
{
    pbSqrt->addMode(ModeNormal, i18nc("Square root", "&radic;x"), i18n("Square root"));
    pbSqrt->addMode(ModeShift, QStringLiteral("<sup>3</sup>&radic;x"), i18n("Cube root"));
    connect(pbSqrt, &KCalcButton::clicked, this, &KCalculator::slotSqrtclicked);
    connect(this, &KCalculator::switchShowAccels, pbSqrt, &KCalcButton::slotSetAccelDisplayMode);
    connect(this, &KCalculator::switchMode, pbSqrt, &KCalcButton::slotSetMode);

    pbDivision->setShortcut(QKeySequence(Qt::Key_Slash));
    new QShortcut(Qt::Key_division, pbDivision, pbDivision, &KCalcButton::animateClick);
    connect(pbDivision, &KCalcButton::clicked, this, &KCalculator::slotDivisionclicked);
    connect(this, &KCalculator::switchShowAccels, pbDivision, &KCalcButton::slotSetAccelDisplayMode);

    pbMultiplication->setShortcut(QKeySequence(Qt::Key_Asterisk));
    new QShortcut(Qt::Key_X, pbMultiplication, pbMultiplication, &KCalcButton::animateClick);
    new QShortcut(Qt::Key_multiply, pbMultiplication, pbMultiplication, &KCalcButton::animateClick);
    connect(pbMultiplication, &KCalcButton::clicked, this, &KCalculator::slotMultiplicationclicked);
    connect(this, &KCalculator::switchShowAccels, pbMultiplication, &KCalcButton::slotSetAccelDisplayMode);

    pbMinus->setShortcut(QKeySequence(Qt::Key_Minus));
    connect(pbMinus, &KCalcButton::clicked, this, &KCalculator::slotMinusclicked);
    connect(this, &KCalculator::switchShowAccels, pbMinus, &KCalcButton::slotSetAccelDisplayMode);

    pbPlus->setShortcut(QKeySequence(Qt::Key_Plus));
    connect(pbPlus, &KCalcButton::clicked, this, &KCalculator::slotPlusclicked);
    connect(this, &KCalculator::switchShowAccels, pbPlus, &KCalcButton::slotSetAccelDisplayMode);

    // Set decimal separator from locale. addMode() rather than setText(): the key's NORMAL-mode
    // label has to be the locale's separator, not just its current text. KCalcButton::setText()
    // records that label only when it is still empty, and kcalc.ui has already filled it with a
    // literal "." by then -- so with setText() the two disagree, and anything that restores the
    // label from the mode puts the "." back. Holding Ctrl does exactly that (it swaps every
    // label for its shortcut and restores on release), which left the key reading "." for good
    // in every locale that does not use a point.
    pbPeriod->addMode(ModeNormal, QString(QLocale().decimalPoint()), i18n("Decimal point"));
    pbPeriod->setShortcut(QString(QLocale().decimalPoint()));

    // add shortcut for the other decimal separator (point or comma)
    if (QLocale().decimalPoint() == QLatin1Char('.')) {
        new QShortcut(Qt::Key_Comma, pbPeriod, pbPeriod, &KCalcButton::animateClick);
    } else if (QLocale().decimalPoint() == QLatin1Char(',')) {
        new QShortcut(Qt::Key_Period, pbPeriod, pbPeriod, &KCalcButton::animateClick);
    }

    connect(pbPeriod, &KCalcButton::clicked, this, &KCalculator::slotPeriodclicked);
    connect(this, &KCalculator::switchShowAccels, pbPeriod, &KCalcButton::slotSetAccelDisplayMode);

    pbEqual->setShortcut(QKeySequence(Qt::Key_Enter));
    new QShortcut(Qt::Key_Equal, pbEqual, pbEqual, &KCalcButton::animateClick);
    new QShortcut(Qt::Key_Return, pbEqual, pbEqual, &KCalcButton::animateClick);
    connect(pbEqual, &KCalcButton::clicked, this, &KCalculator::slotEqualclicked);
    connect(input_display, &KCalcInputDisplay::equalTyped, pbEqual, &KCalcButton::click);
    connect(this, &KCalculator::switchShowAccels, pbEqual, &KCalcButton::slotSetAccelDisplayMode);
}

//------------------------------------------------------------------------------
// Name: setupLogicKeys
// Desc: sets up logic keys and related shortcuts
//------------------------------------------------------------------------------
void KCalculator::setupLogicKeys()
{
    m_logicButtons.append(pbAND);
    m_logicButtons.append(pbOR);
    m_logicButtons.append(pbXOR);
    m_logicButtons.append(pbLsh);
    m_logicButtons.append(pbRsh);
    m_logicButtons.append(pbCmp);

    pbAND->setShortcut(QKeySequence(Qt::Key_Ampersand));
    connect(this, &KCalculator::switchShowAccels, pbAND, &KCalcButton::slotSetAccelDisplayMode);
    connect(pbAND, &KCalcButton::clicked, this, &KCalculator::slotANDclicked);

    pbOR->setShortcut(QKeySequence(Qt::Key_Bar));
    connect(this, &KCalculator::switchShowAccels, pbOR, &KCalcButton::slotSetAccelDisplayMode);
    connect(pbOR, &KCalcButton::clicked, this, &KCalculator::slotORclicked);

    connect(this, &KCalculator::switchShowAccels, pbXOR, &KCalcButton::slotSetAccelDisplayMode);
    connect(pbXOR, &KCalcButton::clicked, this, &KCalculator::slotXORclicked);

    pbLsh->setShortcut(QKeySequence(Qt::Key_Less));
    connect(this, &KCalculator::switchShowAccels, pbLsh, &KCalcButton::slotSetAccelDisplayMode);
    connect(pbLsh, &KCalcButton::clicked, this, &KCalculator::slotLeftShiftclicked);

    pbRsh->setShortcut(QKeySequence(Qt::Key_Greater));
    connect(this, &KCalculator::switchShowAccels, pbRsh, &KCalcButton::slotSetAccelDisplayMode);
    connect(pbRsh, &KCalcButton::clicked, this, &KCalculator::slotRightShiftclicked);

    pbCmp->setShortcut(QKeySequence(Qt::Key_AsciiTilde));
    connect(this, &KCalculator::switchShowAccels, pbCmp, &KCalcButton::slotSetAccelDisplayMode);
    connect(pbCmp, &KCalcButton::clicked, this, &KCalculator::slotNegateclicked);
}

//------------------------------------------------------------------------------
// Name: setupLogicKeys
// Desc: sets up scientific keys and related shortcuts
//------------------------------------------------------------------------------
void KCalculator::setupScientificKeys()
{
    m_scientificButtons.append(pbHyp);
    m_scientificButtons.append(pbSin);
    m_scientificButtons.append(pbCos);
    m_scientificButtons.append(pbTan);
    m_scientificButtons.append(pbLog);
    m_scientificButtons.append(pbLn);
    m_scientificButtons.append(pbI);

    connect(this, &KCalculator::switchShowAccels, pbHyp, &KCalcButton::slotSetAccelDisplayMode);
    connect(pbHyp, &KCalcButton::toggled, this, &KCalculator::slotHyptoggled);

    pbSin->addMode(ModeNormal, i18nc("Sine", "sin"), i18n("Sine"));
    pbSin->addMode(ModeShift, i18nc("Arc sine", "asin"), i18n("Arc sine"));
    pbSin->addMode(ModeHyperbolic, i18nc("Hyperbolic sine", "sinh"), i18n("Hyperbolic sine"));
    pbSin->addMode(ButtonModeFlags(ModeShift | ModeHyperbolic), i18nc("Inverse hyperbolic sine", "asinh"), i18n("Inverse hyperbolic sine"));
    connect(this, &KCalculator::switchShowAccels, pbSin, &KCalcButton::slotSetAccelDisplayMode);
    connect(this, &KCalculator::switchMode, pbSin, &KCalcButton::slotSetMode);
    connect(pbSin, &KCalcButton::clicked, this, &KCalculator::slotSinclicked);

    pbCos->addMode(ModeNormal, i18nc("Cosine", "cos"), i18n("Cosine"));
    pbCos->addMode(ModeShift, i18nc("Arc cosine", "acos"), i18n("Arc cosine"));
    pbCos->addMode(ModeHyperbolic, i18nc("Hyperbolic cosine", "cosh"), i18n("Hyperbolic cosine"));
    pbCos->addMode(ButtonModeFlags(ModeShift | ModeHyperbolic), i18nc("Inverse hyperbolic cosine", "acosh"), i18n("Inverse hyperbolic cosine"));
    connect(this, &KCalculator::switchShowAccels, pbCos, &KCalcButton::slotSetAccelDisplayMode);
    connect(this, &KCalculator::switchMode, pbCos, &KCalcButton::slotSetMode);
    connect(pbCos, &KCalcButton::clicked, this, &KCalculator::slotCosclicked);

    pbTan->addMode(ModeNormal, i18nc("Tangent", "tan"), i18n("Tangent"));
    pbTan->addMode(ModeShift, i18nc("Arc tangent", "atan"), i18n("Arc tangent"));
    pbTan->addMode(ModeHyperbolic, i18nc("Hyperbolic tangent", "tanh"), i18n("Hyperbolic tangent"));
    pbTan->addMode(ButtonModeFlags(ModeShift | ModeHyperbolic), i18nc("Inverse hyperbolic tangent", "atanh"), i18n("Inverse hyperbolic tangent"));
    connect(this, &KCalculator::switchShowAccels, pbTan, &KCalcButton::slotSetAccelDisplayMode);
    connect(this, &KCalculator::switchMode, pbTan, &KCalcButton::slotSetMode);
    connect(pbTan, &KCalcButton::clicked, this, &KCalculator::slotTanclicked);

    pbLog->addMode(ModeNormal, i18nc("Logarithm to base 10", "log"), i18n("Logarithm to base 10"));
    pbLog->addMode(ModeShift, i18nc("10 to the power of x", "10<sup>x</sup>"), i18n("10 to the power of x"));
    connect(this, &KCalculator::switchShowAccels, pbLog, &KCalcButton::slotSetAccelDisplayMode);
    connect(this, &KCalculator::switchMode, pbLog, &KCalcButton::slotSetMode);
    connect(pbLog, &KCalcButton::clicked, this, &KCalculator::slotLogclicked);
    pbLn->addMode(ModeNormal, i18nc("Natural log", "ln"), i18n("Natural log"));
    pbLn->addMode(ModeShift, i18nc("Exponential function", "e<sup>x</sup>"), i18n("Exponential function"));
    connect(this, &KCalculator::switchShowAccels, pbLn, &KCalcButton::slotSetAccelDisplayMode);
    connect(this, &KCalculator::switchMode, pbLn, &KCalcButton::slotSetMode);
    connect(pbLn, &KCalcButton::clicked, this, &KCalculator::slotLnclicked);
    pbI->addMode(ModeNormal, i18nc("Imaginary unit", "i"), i18n("Imaginary unit"));
    pbI->addMode(ModeShift, i18nc("Polar complex", "∠"), i18n("Polar complex"));
    connect(this, &KCalculator::switchMode, pbI, &KCalcButton::slotSetMode);
    connect(pbI, &KCalcButton::clicked, this, &KCalculator::slotIclicked);
}

//------------------------------------------------------------------------------
// Name: setupStatisticKeys
// Desc: sets up statistical keys and related shortcuts
//------------------------------------------------------------------------------
void KCalculator::setupStatisticKeys()
{
    m_statButtons.append(pbNData);
    m_statButtons.append(pbMean);
    m_statButtons.append(pbSd);
    m_statButtons.append(pbMed);
    m_statButtons.append(pbDat);
    m_statButtons.append(pbCSt);

    pbNData->addMode(ModeNormal, i18nc("Number of data entered", "N"), i18n("Number of data entered"));
    pbNData->addMode(ModeShift, QString::fromUtf8("\xce\xa3") + QLatin1Char('x'), i18n("Sum of all data items"));
    connect(this, &KCalculator::switchShowAccels, pbNData, &KCalcButton::slotSetAccelDisplayMode);
    connect(this, &KCalculator::switchMode, pbNData, &KCalcButton::slotSetMode);
    connect(pbNData, &KCalcButton::clicked, this, &KCalculator::slotStatNumclicked);

    pbMean->addMode(ModeNormal, i18nc("Mean", "Mea"), i18n("Mean"));
    pbMean->addMode(ModeShift, QString::fromUtf8("\xce\xa3") + QLatin1String("x<sup>2</sup>"), i18n("Sum of all data items squared"));
    connect(this, &KCalculator::switchShowAccels, pbMean, &KCalcButton::slotSetAccelDisplayMode);
    connect(this, &KCalculator::switchMode, pbMean, &KCalcButton::slotSetMode);
    connect(pbMean, &KCalcButton::clicked, this, &KCalculator::slotStatMeanclicked);

    pbSd->addMode(ModeNormal, QString::fromUtf8("\xcf\x83") + QLatin1String("<sub>N</sub>"), i18n("Standard deviation"));
    pbSd->addMode(ModeShift, QString::fromUtf8("\xcf\x83") + QLatin1String("<sub>N-1</sub>"), i18n("Sample standard deviation"));
    connect(this, &KCalculator::switchShowAccels, pbSd, &KCalcButton::slotSetAccelDisplayMode);
    connect(this, &KCalculator::switchMode, pbSd, &KCalcButton::slotSetMode);
    connect(pbSd, &KCalcButton::clicked, this, &KCalculator::slotStatStdDevclicked);

    connect(this, &KCalculator::switchShowAccels, pbMed, &KCalcButton::slotSetAccelDisplayMode);
    connect(pbMed, &KCalcButton::clicked, this, &KCalculator::slotStatMedianclicked);

    pbDat->addMode(ModeNormal, i18nc("Enter data", "Dat"), i18n("Enter data"));
    pbDat->addMode(ModeShift, i18nc("Delete last data item", "CDat"), i18n("Delete last data item"));
    connect(this, &KCalculator::switchShowAccels, pbDat, &KCalcButton::slotSetAccelDisplayMode);
    connect(this, &KCalculator::switchMode, pbDat, &KCalcButton::slotSetMode);
    connect(pbDat, &KCalcButton::clicked, this, &KCalculator::slotStatDataInputclicked);

    connect(this, &KCalculator::switchShowAccels, pbCSt, &KCalcButton::slotSetAccelDisplayMode);
    connect(pbCSt, &KCalcButton::clicked, this, &KCalculator::slotStatClearDataclicked);
}

//------------------------------------------------------------------------------
// Name: setupConstantsKeys
// Desc: sets up constants keys and related shortcuts
//------------------------------------------------------------------------------
void KCalculator::setupConstantsKeys()
{
    m_constButtons.append(pbC1);
    m_constButtons.append(pbC2);
    m_constButtons.append(pbC3);
    m_constButtons.append(pbC4);
    m_constButtons.append(pbC5);
    m_constButtons.append(pbC6);
    m_constButtons.append(pbC7);

    pbC1->setButtonNumber(0);
    connect(this, &KCalculator::switchShowAccels, pbC1, &KCalcConstButton::slotSetAccelDisplayMode);
    connect(this, &KCalculator::switchMode, pbC1, &KCalcConstButton::slotSetMode);
    connect(pbC1, &KCalcConstButton::constButtonClicked, this, &KCalculator::slotConstclicked);

    pbC2->setButtonNumber(1);
    connect(this, &KCalculator::switchShowAccels, pbC2, &KCalcConstButton::slotSetAccelDisplayMode);
    connect(this, &KCalculator::switchMode, pbC2, &KCalcConstButton::slotSetMode);
    connect(pbC2, &KCalcConstButton::constButtonClicked, this, &KCalculator::slotConstclicked);

    pbC3->setButtonNumber(2);
    connect(this, &KCalculator::switchShowAccels, pbC3, &KCalcConstButton::slotSetAccelDisplayMode);
    connect(this, &KCalculator::switchMode, pbC3, &KCalcConstButton::slotSetMode);
    connect(pbC3, &KCalcConstButton::constButtonClicked, this, &KCalculator::slotConstclicked);

    pbC4->setButtonNumber(3);
    connect(this, &KCalculator::switchShowAccels, pbC4, &KCalcConstButton::slotSetAccelDisplayMode);
    connect(this, &KCalculator::switchMode, pbC4, &KCalcConstButton::slotSetMode);
    connect(pbC4, &KCalcConstButton::constButtonClicked, this, &KCalculator::slotConstclicked);

    pbC5->setButtonNumber(4);
    connect(this, &KCalculator::switchShowAccels, pbC5, &KCalcConstButton::slotSetAccelDisplayMode);
    connect(this, &KCalculator::switchMode, pbC5, &KCalcConstButton::slotSetMode);
    connect(pbC5, &KCalcConstButton::constButtonClicked, this, &KCalculator::slotConstclicked);

    pbC6->setButtonNumber(5);
    connect(this, &KCalculator::switchShowAccels, pbC6, &KCalcConstButton::slotSetAccelDisplayMode);
    connect(this, &KCalculator::switchMode, pbC6, &KCalcConstButton::slotSetMode);
    connect(pbC6, &KCalcConstButton::constButtonClicked, this, &KCalculator::slotConstclicked);

    pbC7->setButtonNumber(6);
    connect(this, &KCalculator::switchShowAccels, pbC7, &KCalcConstButton::slotSetAccelDisplayMode);
    connect(this, &KCalculator::switchMode, pbC7, &KCalcConstButton::slotSetMode);
    connect(pbC7, &KCalcConstButton::constButtonClicked, this, &KCalculator::slotConstclicked);

    changeButtonNames();
}

//------------------------------------------------------------------------------
// Name: setupMiscKeys
// Desc: sets up misc keys and related shortcuts
//------------------------------------------------------------------------------
void KCalculator::setupMiscKeys()
{
    pbMod->addMode(ModeNormal, i18nc("Modulo", "mod"), i18n("Modulo"));
    pbMod->addMode(ModeShift, i18nc("Integer division", "IntDiv"), i18n("Integer division"));
    connect(this, &KCalculator::switchMode, pbMod, &KCalcButton::slotSetMode);
    connect(this, &KCalculator::switchShowAccels, pbMod, &KCalcButton::slotSetAccelDisplayMode);
    pbMod->setShortcut(QKeySequence(Qt::Key_Colon));
    connect(pbMod, &KCalcButton::clicked, this, &KCalculator::slotModclicked);

    pbReci->addMode(ModeNormal, i18nc("Reciprocal", "1/x"), i18n("Reciprocal"));
    pbReci->addMode(ModeShift, i18nc("n Choose m", "nCm"), i18n("n Choose m"));
    connect(this, &KCalculator::switchMode, pbReci, &KCalcButton::slotSetMode);
    connect(this, &KCalculator::switchShowAccels, pbReci, &KCalcButton::slotSetAccelDisplayMode);
    connect(pbReci, &KCalcButton::clicked, this, &KCalculator::slotReciclicked);

    pbFactorial->addMode(ModeNormal, i18nc("Factorial", "x!"), i18n("Factorial"));
    pbFactorial->addMode(ModeShift, QStringLiteral("&#915;"), i18n("Gamma"));
    pbFactorial->setShortcut(QKeySequence(Qt::Key_Exclam));
    connect(this, &KCalculator::switchShowAccels, pbFactorial, &KCalcButton::slotSetAccelDisplayMode);
    connect(this, &KCalculator::switchMode, pbFactorial, &KCalcButton::slotSetMode);
    connect(pbFactorial, &KCalcButton::clicked, this, &KCalculator::slotFactorialclicked);

    pbSquare->addMode(ModeNormal, i18nc("Square", "x<sup>2</sup>"), i18n("Square"));
    pbSquare->addMode(ModeShift, QStringLiteral("x<sup>3</sup>"), i18n("Third power"));
    pbSquare->setShortcut(QKeySequence(Qt::Key_BracketLeft));
    new QShortcut(Qt::Key_twosuperior, pbSquare, pbSquare, &KCalcButton::animateClick);
    connect(this, &KCalculator::switchShowAccels, pbSquare, &KCalcButton::slotSetAccelDisplayMode);
    connect(this, &KCalculator::switchMode, pbSquare, &KCalcButton::slotSetMode);
    connect(pbSquare, &KCalcButton::clicked, this, &KCalculator::slotSquareclicked);

    pbPower->addMode(ModeNormal, i18nc("x to the power of y", "x<sup>y</sup>"), i18n("x to the power of y"));
    pbPower->addMode(ModeShift, i18nc("x to the power of 1/y", "x<sup>1/y</sup>"), i18n("x to the power of 1/y"));
    connect(this, &KCalculator::switchShowAccels, pbPower, &KCalcButton::slotSetAccelDisplayMode);
    connect(this, &KCalculator::switchMode, pbPower, &KCalcButton::slotSetMode);
    pbPower->setShortcut(QKeySequence(Qt::Key_AsciiCircum));
    connect(pbPower, &KCalcButton::clicked, this, &KCalculator::slotPowerclicked);

    pbEE->addMode(ModeNormal,
                  QStringLiteral("x<small>"
                                 "\xb7"
                                 "10</small><sup>y</sup>"),
                  i18n("Exponent"));
    connect(this, &KCalculator::switchShowAccels, pbEE, &KCalcButton::slotSetAccelDisplayMode);
    connect(pbEE, &KCalcButton::clicked, this, &KCalculator::slotEEclicked);
}

//------------------------------------------------------------------------------
// Name: setupDisplay
// Desc:
//------------------------------------------------------------------------------
void KCalculator::setupDisplay()
{
    connect(input_display, &KCalcInputDisplay::textChanged, this, &KCalculator::slotInputChanged);
    connect(input_display, &KCalcInputDisplay::textChanged, this, &KCalculator::updateOpenParentheses);

    setMemoryInUse(false);

    // The hint sits in the status line, where it cannot cover a long result.
    auto *const copiedTimer = new QTimer(this);
    copiedTimer->setSingleShot(true);
    copiedTimer->setInterval(1200);
    connect(copiedTimer, &QTimer::timeout, copied_label, &QLabel::clear);
    connect(calc_display, &KCalcDisplay::copied, this, [this, copiedTimer]() {
        copied_label->setText(i18nc("The result was copied to the clipboard", "Copied"));
        copiedTimer->start();
    });
}

//------------------------------------------------------------------------------
// Name: createConstantsMenu
// Desc: additional setup for button keys
// NOTE: all alphanumeric shorts set in ui file
//------------------------------------------------------------------------------
void KCalculator::setupKeys()
{
    setupNumberKeys();
    setupRightKeypad();
    setupNumericKeypad();
    setupLogicKeys();
    setupScientificKeys();
    setupStatisticKeys();
    setupConstantsKeys();
    setupMiscKeys();

    // other button lists

    m_functionButtonList.append(pbHyp);
    m_functionButtonList.append(pbShift);
    m_functionButtonList.append(pbEE);
    m_functionButtonList.append(pbSin);
    m_functionButtonList.append(pbPlusMinus);
    m_functionButtonList.append(pbCos);
    m_functionButtonList.append(pbReci);
    m_functionButtonList.append(pbTan);
    m_functionButtonList.append(pbFactorial);
    m_functionButtonList.append(pbLog);
    m_functionButtonList.append(pbSquare);
    m_functionButtonList.append(pbLn);
    m_functionButtonList.append(pbI);
    m_functionButtonList.append(pbPower);
    m_functionButtonList.append(pbSqrt);

    m_memButtonList.append(pbMemRecall);
    m_memButtonList.append(pbMemPlusMinus);
    m_memButtonList.append(pbMemStore);
    m_memButtonList.append(pbMemClear);
    m_memButtonList.append(pbClear);
    m_memButtonList.append(pbAllClear);
    m_memButtonList.append(pbBackspace);

    m_operationButtonList.append(pbMultiplication);
    m_operationButtonList.append(pbParenOpen);
    m_operationButtonList.append(pbParenClose);
    m_operationButtonList.append(pbAND);
    m_operationButtonList.append(pbDivision);
    m_operationButtonList.append(pbOR);
    m_operationButtonList.append(pbXOR);
    m_operationButtonList.append(pbPlus);
    m_operationButtonList.append(pbMinus);
    m_operationButtonList.append(pbLsh);
    m_operationButtonList.append(pbRsh);
    m_operationButtonList.append(pbPeriod);
    m_operationButtonList.append(pbEqual);
    m_operationButtonList.append(pbPercent);
    m_operationButtonList.append(pbCmp);
    m_operationButtonList.append(pbMod);
}

//------------------------------------------------------------------------------
// Name: updateGeometry
// Desc: makes all the buttons have reasonable sizes
//------------------------------------------------------------------------------
void KCalculator::updateGeometry()
{
    // Create font metrics using base font (at base size)
    const QFontMetrics fm(baseFont());

    // Calculate some useful values
    const QSize em = fm.size(0, QStringLiteral("M"));
    int margin = QApplication::style()->pixelMetric(QStyle::PM_ButtonMargin, nullptr, nullptr);
    margin = qMax(qMin(margin / 2, 3), 3);

    // left pad
    const auto leftPadList = leftPad->children();
    for (QObject *obj : leftPadList) {
        if (auto const button = qobject_cast<KCalcButton *>(obj)) {
            button->setMinimumWidth(em.width() * 4 + margin * 2);
            button->setMinimumHeight(em.height() * 1.25 + margin * 2);
            button->installEventFilter(this);
        }
    }

    // right pad
    const auto rightPadList = rightPad->children();
    for (QObject *obj : rightPadList) {
        if (auto const button = qobject_cast<KCalcButton *>(obj)) {
            button->setMinimumWidth(em.width() * 3 + margin * 2);
            button->setMinimumHeight(em.height() * 1.25 + margin * 2);
            button->installEventFilter(this);
        }
    }

    // numeric pad
    const auto numericPadList = numericPad->children();
    for (QObject *obj : numericPadList) {
        if (auto const button = qobject_cast<KCalcButton *>(obj)) {
            button->setMinimumWidth(em.width() * 3 + margin * 2);
            button->setMinimumHeight(em.height() * 1.25 + margin * 2);
            button->installEventFilter(this);
        }
    }
}

//------------------------------------------------------------------------------
// Name: slotConstantToDisplay
// Desc: inserts a constant
//------------------------------------------------------------------------------
void KCalculator::slotConstantToDisplay(const ScienceConstant &constChosen)
{
    QString val = constChosen.label;
    this->insertToInputDisplay(val);
}

//------------------------------------------------------------------------------
// Name: slotBaseSelected
// Desc: changes the selected numeric base. What was typed is replaced by its result, converted:
//       the same digits would have another value in the new base. A line that has no result yet,
//       or a complex one, stays as it is.
//------------------------------------------------------------------------------
void KCalculator::slotBaseSelected()
{
    const int base = m_baseChooseGroup->checkedId();
    int currentBase = 0;

    std::optional<KNumber> result;
    if (!input_display->text().isEmpty()) {
        commitInput(); // still in the previous base
        if (!m_parsingFailure && !m_calculationFailure && m_core.getResult().type() != KNumber::TypeComplex) {
            result = m_core.getResult();
        }
    }

    // set display
    switch (base) {
    case BinMode:
        currentBase = calc_display->setBase(KCalcNumberBase(2));
        m_baseMode = 2;
        break;
    case OctMode:
        currentBase = calc_display->setBase(KCalcNumberBase(8));
        m_baseMode = 8;
        break;
    case DecMode:
        currentBase = calc_display->setBase(KCalcNumberBase(10));
        m_baseMode = 10;
        break;
    case HexMode:
        currentBase = calc_display->setBase(KCalcNumberBase(16));
        m_baseMode = 16;
        break;
    default:
        return;
    }

    input_display->setNumberBase(m_baseMode);

    // Enable the buttons available in this base
    for (int i = 0; i < currentBase; ++i) {
        (m_numButtonGroup->buttons().at(i))->setEnabled(true);
    }

    // Disable the buttons not available in this base
    for (int i = currentBase; i < 16; ++i) {
        (m_numButtonGroup->buttons().at(i))->setEnabled(false);
    }

    showHexDigits(m_baseMode == 16);

    // Only enable the decimal point in decimal
    pbPeriod->setEnabled(currentBase == KCalcNumberBase::NbDecimal);

    // Only enable the x*10^y button in decimal
    pbEE->setEnabled(currentBase == KCalcNumberBase::NbDecimal);

    // Disable buttons that make only sense with floating point numbers
    if (currentBase != KCalcNumberBase::NbDecimal) {
        for (QAbstractButton *btn : std::as_const(m_scientificButtons)) {
            btn->setEnabled(false);
        }
    } else {
        for (QAbstractButton *btn : std::as_const(m_scientificButtons)) {
            btn->setEnabled(true);
        }
    }
    enableReciprocalKey();

    if (result) {
        // Outside decimal, this keeps the integer part only, or fails when a number has lost its last digits.
        m_core.setIntegersOnly(m_baseMode != 10);
        QQueue<KCalcToken> value;
        value.enqueue(KCalcToken(*result));
        int errorIndex = 0;
        if (m_core.calculate(value, errorIndex) == CalcEngine::ResultCode::Success) {
            input_display->reset(true); // undoing would bring the same digits back, in the wrong base
            updateDisplay(UpdateFromCore);
            const KNumber amount = calc_display->getAmount();
            m_resultNote = calc_display->statusText(0);
            continueFromResult();
            showResult(amount, QStringLiteral(" ")); // nothing above it
            return;
        }
    }
    slotInputChanged();
}

//------------------------------------------------------------------------------
// Name: keyPressEvent
// Desc: handles keypress events
//------------------------------------------------------------------------------
void KCalculator::keyPressEvent(QKeyEvent *e)
{
    // Fix for bug #314586
    // Basically, on some keyboards such as French, even though the decimal separator
    // is "," the numeric keypad has a "." key. So we fake it so people can more seamlessly
    // enter numbers using the keypad
    if (KNumber::decimalSeparator() != QLatin1String(".")) {
        if (e->key() == Qt::Key_Period && e->modifiers() & Qt::KeypadModifier) {
            pbPeriod->animateClick();
        }
    }

    if (((e->modifiers() & Qt::NoModifier) == 0) || (e->modifiers() & Qt::ShiftModifier)) {
        switch (e->key()) {
        case Qt::Key_Backspace:
            slotBackspaceclicked();
            switchShiftOff();
            break;
        }
    }

    if (e->key() == Qt::Key_Control) {
        Q_EMIT switchShowAccels(true);
    }

    // Workaround for bug #283521
    // Unfortunately adding multiple shortcuts (A, Shift+A) to pushbuttons
    // does not work properly, so we handle the A-F keypresses with shift in Hex mode here
    if (m_baseMode == 16 && e->modifiers() & Qt::ShiftModifier) {
        switch (e->key()) {
        case Qt::Key_A:
            pbA->animateClick();
            break;
        case Qt::Key_B:
            pbB->animateClick();
            break;
        case Qt::Key_C:
            pbC->animateClick();
            break;
        case Qt::Key_D:
            pbD->animateClick();
            break;
        case Qt::Key_E:
            pbE->animateClick();
            break;
        case Qt::Key_F:
            pbF->animateClick();
            break;
        default:
            break;
        }
    }
}

//------------------------------------------------------------------------------
// Name: keyReleaseEvent
// Desc: handles keyrelease events
//------------------------------------------------------------------------------
void KCalculator::keyReleaseEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Control) {
        Q_EMIT switchShowAccels(false);
    }
}

//------------------------------------------------------------------------------
// Name: slotAngleSelected
// Desc: changes the selected angle system
//------------------------------------------------------------------------------
void KCalculator::slotAngleSelected(QAbstractButton *button, bool checked)
{
    if (checked) {
        const int mode = m_angleChooseGroup->id(button);
        m_angleMode = mode;
        m_parser.setTrigonometricMode(m_angleMode);

        KCalcSettings::setAngleMode(m_angleMode);
        if (!m_resultShown) { // a result stays what it is
            slotInputChanged();
        }
    }
}

//------------------------------------------------------------------------------
// Name: slotEEclicked
// Desc: starts the entering of numbers using scientific notation
//------------------------------------------------------------------------------
void KCalculator::slotEEclicked()
{
    input_display->insertExponent();
}

//------------------------------------------------------------------------------
// Name: slotShifttoggled
// Desc: updates the shift state for alternate button functionality
//------------------------------------------------------------------------------
void KCalculator::slotShifttoggled(bool flag)
{
    m_shiftMode = flag;

    Q_EMIT switchMode(ModeShift, flag);
    enableReciprocalKey();
    paintShiftKey();

    if (m_shiftMode) {
        shift_label->setText(i18nc("Second function mode", "Shift"));
    } else {
        shift_label->setText(QStringLiteral(""));
    }
}

//------------------------------------------------------------------------------
// Name: enableReciprocalKey
// Desc: outside decimal only whole numbers are shown, and 1/x is 0 for nearly all of them.
//       With Shift the key is nCm, which is right in every base.
//------------------------------------------------------------------------------
void KCalculator::enableReciprocalKey()
{
    pbReci->setEnabled(m_baseMode == 10 || m_shiftMode);
}

//------------------------------------------------------------------------------
// Name: showHexDigits
// Desc: A to F are only there in hexadecimal; the other keys of the left pad take their room
//------------------------------------------------------------------------------
void KCalculator::showHexDigits(bool shown)
{
    if (pbA->isHidden() != shown) {
        return;
    }
    // A narrow window grows to hold them: it gets its width back, unless it was resized since.
    const bool grown = !shown && m_widthBeforeHex < width() && width() == minimumWidth();
    if (shown) {
        m_widthBeforeHex = width();
    }
    for (int i = 10; i < 16; ++i) {
        m_numButtonGroup->button(i)->setVisible(shown);
    }
    if (grown) {
        for (QWidget *widget = leftPad; widget; widget = widget->parentWidget()) {
            if (widget->layout()) {
                widget->layout()->activate(); // from the pad up to the window, for its new minimum width
            }
        }
        resize(m_widthBeforeHex, height());
    }
    forceResizeEvent(); // the size of the text depends on the width of the keys
}

//------------------------------------------------------------------------------
// Name: switchShiftOff
// Desc: back to the normal functions, slotShifttoggled() does the rest
//------------------------------------------------------------------------------
void KCalculator::switchShiftOff()
{
    pbShift->setChecked(false);
}

//------------------------------------------------------------------------------
// Name: slotHyptoggled
// Desc: updates the Hyp state for alternate trig button functionality
//------------------------------------------------------------------------------
void KCalculator::slotHyptoggled(bool flag)
{
    // toggle between hyperbolic and standard trig functions
    m_hypMode = flag;

    Q_EMIT switchMode(ModeHyperbolic, flag);
    paintTrigKeys();
}

//------------------------------------------------------------------------------
// Name: setMemoryInUse
// Desc: there is nothing to recall or to clear while the memory is empty
//------------------------------------------------------------------------------
void KCalculator::setMemoryInUse(bool inUse)
{
    pbMemRecall->setEnabled(inUse);
    pbMemClear->setEnabled(inUse);
    memory_label->setText(inUse ? QStringLiteral("M") : QString());
}

//------------------------------------------------------------------------------
// Name: signedText
// Desc: a whole number for the input line, outside decimal. A negative one is written with its
//       sign: its two's complement would be read as a huge positive number.
//------------------------------------------------------------------------------
QString KCalculator::signedText(const KNumber &whole) const
{
    const QString digits = QString::number(whole.abs().toUint64(), m_baseMode).toUpper();
    return whole < KNumber::Zero ? QLatin1Char('-') + digits : digits;
}

//------------------------------------------------------------------------------
// Name: slotMemRecallclicked
// Desc: recalls a value from memory
//------------------------------------------------------------------------------
void KCalculator::slotMemRecallclicked()
{
    QString recalled = m_memoryNum.toQString(KCalcSettings::precision());

    if (m_baseMode != 10 && m_memoryNum.type() != KNumber::TypeError && m_memoryNum.type() != KNumber::TypeComplex) {
        // The input line is read in the current base, and only takes whole numbers there.
        const KNumber whole = m_memoryNum.integerPart();
        if (KNumber(whole.abs().toUint64()) == whole.abs()) { // else too large for these bases: left as it was
            recalled = signedText(whole);
        }
    }

    input_display->insertExactNumber(recalled, m_memoryNum);
}

//------------------------------------------------------------------------------
// Name: slotMemStoreclicked
// Desc: stores a value into memory
//------------------------------------------------------------------------------
void KCalculator::slotMemStoreclicked()
{
    this->commitInput();

    if (m_parsingFailure) {
        handleParsingError();
    } else if (m_calculationFailure) {
        handleCalculationError();
    } else {
        updateDisplay(UpdateFromCore);
        setMemoryInUse(true);

        calc_history->addToHistory(QStringLiteral("M ="), false);
        calc_history->addResultToHistory(calc_display->getAmount().toQString(KCalcSettings::precision()));
        m_memoryNum = calc_display->getAmount();
        QString result = calc_display->getAmountQString();

        input_display->clear();
        input_display->insert(QStringLiteral("M =") + result);
        input_display->slotSetHardOverwrite();
    }
}

//------------------------------------------------------------------------------
// Name: slotNumberclicked
// Desc: user has entered a digit
//------------------------------------------------------------------------------
void KCalculator::slotNumberclicked(QAbstractButton *button)
{
    if (button) {
        const int numberClicked = m_numButtonGroup->id(button);
        QString s = QString::number(numberClicked, m_baseMode).toUpper();
        this->input_display->insertTokenNumeric(s);
    }
}

//------------------------------------------------------------------------------
// Name: slotSinclicked
// Desc: executes the sine function
//------------------------------------------------------------------------------
void KCalculator::slotSinclicked()
{
    if (m_hypMode) {
        // sinh or arcsinh
        if (!m_shiftMode) {
            insertFunctionToInputDisplay(KCalcToken::TokenCode::Sinh);
        } else {
            insertFunctionToInputDisplay(KCalcToken::TokenCode::Asinh);
        }
    } else {
        // sin or arcsin
        if (!m_shiftMode) {
            insertFunctionToInputDisplay(KCalcToken::TokenCode::Sin);
        } else {
            insertFunctionToInputDisplay(KCalcToken::TokenCode::Asin);
        }
    }
}

//------------------------------------------------------------------------------
// Name: slotPlusMinusclicked
// Desc: changes sign of number being displayed
//------------------------------------------------------------------------------
void KCalculator::slotPlusMinusclicked()
{
    this->input_display->slotClearOverwrite();
    if (input_display->toggleNextSign()) {
        return;
    }
    this->input_display->home(false);
    this->insertToInputDisplay(KCalcToken::TokenCode::InvertSign);
    this->insertToInputDisplay(KCalcToken::TokenCode::OpeningParenthesis);
    this->input_display->end(false);
    this->insertToInputDisplay(KCalcToken::TokenCode::ClosingParenthesis);
    this->chainResult();
}

//------------------------------------------------------------------------------
// Name: slotMemPlusMinusclicked
// Desc: handles arithmetic on values stored in memory
//------------------------------------------------------------------------------
void KCalculator::slotMemPlusMinusclicked()
{
    bool tmpShiftMode = m_shiftMode; // store this, because next command deletes shiftMode

    pbShift->setChecked(false);

    this->commitInput();
    //
    if (m_parsingFailure) {
        handleParsingError();
    } else if (m_calculationFailure) {
        handleCalculationError();
    } else {
        updateDisplay(UpdateFromCore);
        KNumber result = calc_display->getAmount();
        QString resultQString = calc_display->getAmountQString();
        setMemoryInUse(true);
        input_display->clear();
        if (!tmpShiftMode) {
            input_display->insert(QStringLiteral("M+=") + resultQString);
            calc_history->addToHistory(QStringLiteral("M+="), false);
            m_memoryNum += result;
        } else {
            input_display->insert(QStringLiteral("M-=") + resultQString);
            calc_history->addToHistory(QStringLiteral("M-="), false);
            m_memoryNum -= result;
        }
        calc_history->addResultToHistory(resultQString);
        input_display->slotSetHardOverwrite();
    }
}

//------------------------------------------------------------------------------
// Name: slotSinclicked
// Desc: executes the cosine function
//------------------------------------------------------------------------------
void KCalculator::slotCosclicked()
{
    if (m_hypMode) {
        // cosh or arcosh
        if (!m_shiftMode) {
            insertFunctionToInputDisplay(KCalcToken::TokenCode::Cosh);
        } else {
            insertFunctionToInputDisplay(KCalcToken::TokenCode::Acosh);
        }
    } else {
        // cosine or arccosine
        if (!m_shiftMode) {
            insertFunctionToInputDisplay(KCalcToken::TokenCode::Cos);
        } else {
            insertFunctionToInputDisplay(KCalcToken::TokenCode::Acos);
        }
    }
}

//------------------------------------------------------------------------------
// Name: slotSinclicked
// Desc: executes the reciprocal function
//------------------------------------------------------------------------------
void KCalculator::slotReciclicked()
{
    if (m_shiftMode) {
        this->insertToInputDisplay(KCalcToken::TokenCode::Binomial);
    } else {
        this->insertToInputDisplay(KCalcToken::TokenCode::Reciprocal);
    }
}

//------------------------------------------------------------------------------
// Name: slotSinclicked
// Desc: executes the tangent function
//------------------------------------------------------------------------------
void KCalculator::slotTanclicked()
{
    if (m_hypMode) {
        // tanh or artanh
        if (!m_shiftMode) {
            insertFunctionToInputDisplay(KCalcToken::TokenCode::Tanh);
        } else {
            insertFunctionToInputDisplay(KCalcToken::TokenCode::Atanh);
        }
    } else {
        // tan or arctan
        if (!m_shiftMode) {
            insertFunctionToInputDisplay(KCalcToken::TokenCode::Tan);
        } else {
            insertFunctionToInputDisplay(KCalcToken::TokenCode::Atan);
        }
    }
}

//------------------------------------------------------------------------------
// Name: slotFactorialclicked
// Desc: executes the factorial function
//------------------------------------------------------------------------------
void KCalculator::slotFactorialclicked()
{
    QApplication::setOverrideCursor(QCursor(Qt::WaitCursor));
    if (!m_shiftMode) {
        this->insertToInputDisplay(KCalcToken::TokenCode::Factorial);
    } else {
        insertFunctionToInputDisplay(KCalcToken::TokenCode::Gamma);
    }
    QApplication::restoreOverrideCursor();
}

//------------------------------------------------------------------------------
// Name: slotLogclicked
// Desc: executes the Log function
//------------------------------------------------------------------------------
void KCalculator::slotLogclicked()
{
    if (!m_shiftMode) {
        insertFunctionToInputDisplay(KCalcToken::TokenCode::Log10);
    } else {
        m_updateHistoryWindow = false;
        this->insertToInputDisplay(KCalcToken::TokenCode::Exp10);
    }
}

//------------------------------------------------------------------------------
// Name: slotSquareclicked
// Desc: executes the x^2 function
//------------------------------------------------------------------------------
void KCalculator::slotSquareclicked()
{
    if (!m_shiftMode) {
        insertToInputDisplay(KCalcToken::TokenCode::Square);
    } else {
        insertToInputDisplay(KCalcToken::TokenCode::Cube);
    }
}

//------------------------------------------------------------------------------
// Name: slotSqrtclicked
// Desc: executes the sqrt function
//------------------------------------------------------------------------------
void KCalculator::slotSqrtclicked()
{
    if (!m_shiftMode) {
        insertFunctionToInputDisplay(KCalcToken::TokenCode::SquareRoot);
    } else {
        insertFunctionToInputDisplay(KCalcToken::TokenCode::CubicRoot);
    }
}

//------------------------------------------------------------------------------
// Name: slotLnclicked
// Desc: executes the ln function
//------------------------------------------------------------------------------
void KCalculator::slotLnclicked()
{
    if (!m_shiftMode) {
        insertFunctionToInputDisplay(KCalcToken::TokenCode::Ln);
    } else {
        insertFunctionToInputDisplay(KCalcToken::TokenCode::Exp);
    }
}

void KCalculator::slotIclicked()
{
    if (!m_shiftMode) {
        this->insertToInputDisplay(KCalcToken::TokenCode::I);
    } else {
        insertFunctionToInputDisplay(KCalcToken::TokenCode::Polar);
    }
}

//------------------------------------------------------------------------------
// Name: slotPowerclicked
// Desc: executes the x^y function
//------------------------------------------------------------------------------
void KCalculator::slotPowerclicked()
{
    if (m_shiftMode) {
        this->insertToInputDisplay(KCalcToken::TokenCode::PowerRoot);
    } else {
        this->insertToInputDisplay(KCalcToken::TokenCode::Power);
    }
}

//------------------------------------------------------------------------------
// Name: slotMemClearclicked
// Desc: executes the MC function
//------------------------------------------------------------------------------
void KCalculator::slotMemClearclicked()
{
    m_memoryNum = KNumber::Zero;
    setMemoryInUse(false);

    this->input_display->clear();
    this->input_display->slotSetHardOverwrite();
    this->input_display->insert(i18nc("Memory cleared", "M cleared"));
    calc_history->addToHistory(i18nc("Memory cleared", "M cleared"), true);
    updateDisplay(UpdateClear);
}

//------------------------------------------------------------------------------
// Name: slotBackspaceclicked
// Desc: removes the last input digit
//------------------------------------------------------------------------------
void KCalculator::slotBackspaceclicked()
{
    this->input_display->slotClearOverwrite();
    updateDisplay(UpdateClear);
    this->input_display->backspace();
}

//------------------------------------------------------------------------------
// Name: slotClearclicked
// Desc: clears the display
//------------------------------------------------------------------------------
void KCalculator::slotClearclicked()
{
    this->input_display->reset();
    updateDisplay(UpdateClear);
}

//------------------------------------------------------------------------------
// Name: slotAllClearclicked
// Desc: clears everything
//------------------------------------------------------------------------------
void KCalculator::slotAllClearclicked()
{
    this->input_display->reset(true);
    updateDisplay(UpdateClear);
}

//------------------------------------------------------------------------------
// Name: slotParenOpenclicked
// Desc: starts a sub-expression
//------------------------------------------------------------------------------
void KCalculator::slotParenOpenclicked()
{
    this->insertToInputDisplay(KCalcToken::TokenCode::OpeningParenthesis);
}

//------------------------------------------------------------------------------
// Name: slotParenCloseclicked
// Desc: ends a sub-expression
//------------------------------------------------------------------------------
void KCalculator::slotParenCloseclicked()
{
    insertToInputDisplay(KCalcToken::TokenCode::ClosingParenthesis);
}

//------------------------------------------------------------------------------
// Name: slotANDclicked
// Desc: executes a bitwise AND
//------------------------------------------------------------------------------
void KCalculator::slotANDclicked()
{
    this->insertToInputDisplay(KCalcToken::TokenCode::And);
}

//------------------------------------------------------------------------------
// Name: slotMultiplicationclicked
// Desc: executes multiplication
//------------------------------------------------------------------------------
void KCalculator::slotMultiplicationclicked()
{
    this->insertToInputDisplay(KCalcToken::TokenCode::Multiplication);
}

//------------------------------------------------------------------------------
// Name: slotDivisionclicked
// Desc: executes division
//------------------------------------------------------------------------------
void KCalculator::slotDivisionclicked()
{
    this->insertToInputDisplay(KCalcToken::TokenCode::Division);
}

//------------------------------------------------------------------------------
// Name: slotORclicked
// Desc: executes a bitwise OR
//------------------------------------------------------------------------------
void KCalculator::slotORclicked()
{
    this->insertToInputDisplay(KCalcToken::TokenCode::Or);
}

//------------------------------------------------------------------------------
// Name: slotXORclicked
// Desc: executes a bitwise XOR
//------------------------------------------------------------------------------
void KCalculator::slotXORclicked()
{
    this->insertToInputDisplay(KCalcToken::TokenCode::Xor);
}

//------------------------------------------------------------------------------
// Name: slotPlusclicked
// Desc: executes addition
//------------------------------------------------------------------------------
void KCalculator::slotPlusclicked()
{
    this->insertToInputDisplay(KCalcToken::TokenCode::Plus);
}

//------------------------------------------------------------------------------
// Name: slotMinusclicked
// Desc: executes subtraction
//------------------------------------------------------------------------------
void KCalculator::slotMinusclicked()
{
    this->insertToInputDisplay(KCalcToken::TokenCode::Minus);
}

//------------------------------------------------------------------------------
// Name: slotLeftShiftclicked
// Desc: executes a bitwise left shift
//------------------------------------------------------------------------------
void KCalculator::slotLeftShiftclicked()
{
    this->insertToInputDisplay(KCalcToken::TokenCode::Lsh);
}

//------------------------------------------------------------------------------
// Name: slotLeftShiftclicked
// Desc: executes a bitwise right shift
//------------------------------------------------------------------------------
void KCalculator::slotRightShiftclicked()
{
    this->insertToInputDisplay(KCalcToken::TokenCode::Rsh);
}

//------------------------------------------------------------------------------
// Name: slotPeriodclicked
// Desc: enters a decimal into the input stream
//------------------------------------------------------------------------------
void KCalculator::slotPeriodclicked()
{
    this->insertNumericToInputDisplay(KCalcToken::TokenCode::DecimalPoint);
}

//------------------------------------------------------------------------------
// Name: updateResultDisplay
// Desc: pastest result in result_display
//------------------------------------------------------------------------------
void KCalculator::updateResultDisplay()
{
    updateDisplay(UpdateFromCore);
}

//------------------------------------------------------------------------------
// Name: slotEqualclicked
// Desc: calculates and displays the result of the pending operations
//------------------------------------------------------------------------------
void KCalculator::slotEqualclicked()
{
    if (m_resultShown) {
        return; // already done
    }

    const QString expression = input_display->text();
    const std::optional<KNumber> result = chainResult();
    if (result && !expression.isEmpty()) {
        showResult(*result, expression + QStringLiteral(" ="));
    }
}

//------------------------------------------------------------------------------
// Name: showResult
// Desc: keeps a result on display, with where it comes from above. Everything else is as after
//       continueFromResult(): the next key finds the result in the input line.
//------------------------------------------------------------------------------
void KCalculator::showResult(const KNumber &amount, const QString &origin)
{
    calc_display->setAmount(amount);
    calc_display->setStatusText(0, m_resultNote);
    input_display->showExpression(origin);
    m_resultShown = true;
}

//------------------------------------------------------------------------------
// Name: resultNote
// Desc: outside decimal, tells what is left of the result: 7÷2 is 3 "integer part"
//------------------------------------------------------------------------------
QString KCalculator::resultNote() const
{
    QStringList notes;
    if (m_core.isCut()) {
        notes << i18nc("Shown next to a result, when a fraction was dropped to get it", "integer part");
    }
    if (calc_display->isOver64Bits()) {
        notes << i18nc("Shown next to a result, when it has more bits than the display", "last 64 bits");
    }
    return notes.join(QStringLiteral(", "));
}

//------------------------------------------------------------------------------
// Name: chainResult
// Desc: ends the calculation: its result becomes the text of the input line
//------------------------------------------------------------------------------
std::optional<KNumber> KCalculator::chainResult()
{
    this->commitInput();

    if (m_parsingFailure) {
        handleParsingError();
    } else if (m_calculationFailure) {
        handleCalculationError();
    } else {
        commitResult();
        const KNumber amount = calc_display->getAmount();
        m_resultNote = calc_display->statusText(0); // the line starts over from the result
        continueFromResult();
        return amount;
    }
    return std::nullopt;
}

//------------------------------------------------------------------------------
// Name: continueFromResult
// Desc: what is on display becomes the text of the input line, for the next key to go on from.
//       The line also gets the value itself, which has more digits than its text.
//------------------------------------------------------------------------------
void KCalculator::continueFromResult()
{
    const KNumber amount = calc_display->getAmount();
    const QString result = m_baseMode != 10 && amount < KNumber::Zero ? signedText(amount) : calc_display->getAmountQString(false);
    input_display->clear();
    input_display->insertExactNumber(result, amount);
    input_display->setHasResult();
}

//------------------------------------------------------------------------------
// Name: showStatResult
// Desc: displays what a statistics key has just computed. The label used to be the text of the
//       input line, so that the next key had no number to go on from: Mean, + 1 = gave 1.
//------------------------------------------------------------------------------
void KCalculator::showStatResult(const QString &label)
{
    input_display->reset(); // what was typed, and the wish of the last message to be overwritten

    bool error = false;
    m_core.lastOutput(error);
    if (error) { // not enough data; the line stays empty, as there is no number to go on from
        updateDisplay(UpdateMathError);
        calc_history->addResultToHistory(calc_display->text());
        input_display->showExpression(label);
        input_display->clearFocus();
        m_resultShown = true; // until the next change of the line, as after =
        return;
    }

    updateDisplay(UpdateFromCore);
    const KNumber amount = calc_display->getAmount();
    calc_history->addResultToHistory(amount.toQString(KCalcSettings::precision()));
    continueFromResult();
    showResult(amount, label);
}

//------------------------------------------------------------------------------
// Name: slotInputChanged
// Desc: updates result upon input change, does not commit to history
//------------------------------------------------------------------------------
void KCalculator::slotInputChanged()
{
    if (m_resultShown) { // it stayed after =, until now
        m_resultShown = false;
        updateDisplay(UpdateClear);
    }

    this->commitInput();

    if (m_parsingFailure) {
        updateDisplay(UpdateClear);
        return;
    } else if (m_calculationFailure) {
        switch (m_calculationResultCode) {
        case CalcEngine::ResultCode::MissingRightUnaryArg:
        case CalcEngine::ResultCode::MissingRightBinaryArg:
            if (calc_display->text().isEmpty()) {
                numeralSystemView->clearNumber();
            }
            break;
        case CalcEngine::ResultCode::MathError:
            updateDisplay(UpdateClear);
            break;
        default:
            updateDisplay(UpdateClear);
            break;
        }
        return;
    } else if (m_ParsingResult == KCalcParser::ParsingResult::SuccessSingleKNumber) {
        const bool isNegative = m_core.getResult() < KNumber::Zero;
        // Outside decimal -5 is still to be shown as FFFFFFFFFFFFFFFB.
        updateDisplay(m_baseMode != 10 && isNegative ? UpdateFromCore : UpdateClear);
        if (m_baseMode) {
            slotBaseModeAmountChanged(m_core.getResult());
            slotUpdateBitset(m_core.getResult());
            mBitset->setReadOnly(false);
        }
        return;
    } else {
        this->commitResult(false);
        slotUpdateBitset(m_core.getResult());
        mBitset->setReadOnly(true);
        return;
    }
}

//------------------------------------------------------------------------------
// Name: slotClearResult
// Desc: clears result in all displays
//------------------------------------------------------------------------------
void KCalculator::slotClearResult()
{
    calc_display->sendEvent(KCalcDisplay::EventReset);
    slotClearBaseModeAmount();
    mBitset->clear();
}

//------------------------------------------------------------------------------
// Name: slotPercentclicked
// Desc: calculates and displays the result of the pending operations as a percent
//------------------------------------------------------------------------------
void KCalculator::slotPercentclicked()
{
    this->insertToInputDisplay(KCalcToken::TokenCode::Percentage);
}

//------------------------------------------------------------------------------
// Name: slotNegateclicked
// Desc: executes a bitwise 2's compliment
// NOTE: implicitly converts the value to an unsigned quantity
//------------------------------------------------------------------------------
void KCalculator::slotNegateclicked()
{
    this->insertToInputDisplay(KCalcToken::TokenCode::OnesComplement);
}

//------------------------------------------------------------------------------
// Name: slotModclicked
// Desc: executes modulous (remainder division)
//------------------------------------------------------------------------------
void KCalculator::slotModclicked()
{
    if (m_shiftMode) {
        this->insertToInputDisplay(KCalcToken::TokenCode::IntegerDivision);
    } else {
        this->insertToInputDisplay(KCalcToken::TokenCode::Modulo);
    }
}

//------------------------------------------------------------------------------
// Name: slotStatNumclicked
// Desc: executes Sum function
//------------------------------------------------------------------------------
void KCalculator::slotStatNumclicked()
{
    QString label;
    if (!m_shiftMode) {
        m_core.statCount(KNumber::Zero);
        this->calc_history->addToHistory(i18n("Number of data entered = "), false);
        label = i18n("Number of data entered =");
    } else {
        pbShift->setChecked(false);
        m_core.statSum(KNumber::Zero);
        calc_history->addToHistory(QString::fromUtf8("\xce\xa3") + QLatin1Char('x') + QLatin1Char('='), false);
        label = i18n("Sum of all data items =");
    }

    showStatResult(label);
}

//------------------------------------------------------------------------------
// Name: slotStatMeanclicked
// Desc: executes Mean function
//------------------------------------------------------------------------------
void KCalculator::slotStatMeanclicked()
{
    QString label;
    if (!m_shiftMode) {
        m_core.statMean(KNumber::Zero);
        label = QStringLiteral("Mean =");
        calc_history->addToHistory(i18n("Mean = "), false);
    } else {
        pbShift->setChecked(false);
        m_core.statSumSquares(KNumber::Zero);
        label = i18n("Sum of squares =");
        calc_history->addToHistory(QString::fromUtf8("\xce\xa3") + QStringLiteral("x<sub>i</sub><sup>2</sup> = "), false);
    }

    showStatResult(label);
}

//------------------------------------------------------------------------------
// Name: slotStatStdDevclicked
// Desc: executes STD function
//------------------------------------------------------------------------------
void KCalculator::slotStatStdDevclicked()
{
    QString label;
    if (m_shiftMode) {
        // std (n-1)
        m_core.statStdSample(KNumber::Zero);
        pbShift->setChecked(false);
        label = QString::fromUtf8("\xcf\x83") + QStringLiteral("N-1 =");
        calc_history->addToHistory(QString::fromUtf8("\xcf\x83") + QStringLiteral("<sub>N-1</sub> = "), false);
    } else {
        m_core.statStdDeviation(KNumber::Zero);
        label = QString::fromUtf8("\xcf\x83") + QStringLiteral("N =");
        calc_history->addToHistory(QString::fromUtf8("&sigma;") + QStringLiteral("<sub>N</sub> = "), false);
    }

    showStatResult(label);
}

//------------------------------------------------------------------------------
// Name: slotStatMedianclicked
// Desc: executes Median function
//------------------------------------------------------------------------------
void KCalculator::slotStatMedianclicked()
{
    m_core.statMedian(KNumber::Zero);
    calc_history->addToHistory(i18n("Median = "), false);

    if (m_shiftMode) {
        pbShift->setChecked(false);
    }

    showStatResult(i18n("Median ="));
}

//------------------------------------------------------------------------------
// Name: slotStatDataInputclicked
// Desc: enters a value for statistical functions
//------------------------------------------------------------------------------
void KCalculator::slotStatDataInputclicked()
{
    if (!m_shiftMode) {
        this->commitInput();
        //
        if (m_parsingFailure) {
            handleParsingError();
        } else if (m_calculationFailure) {
            handleCalculationError();
        } else {
            commitResult(false);

            bool tmpError = false;

            KNumber result = calc_display->getAmount();
            QString resultQString = calc_display->getAmountQString();

            m_core.statDataNew(result);

            this->input_display->clear();
            input_display->insert(i18n("DAT [") + m_core.lastOutput(tmpError).toQString() + i18n("] = ") + resultQString);
            calc_history->addToHistory(i18n("DAT [") + m_core.lastOutput(tmpError).toQString() + i18n("] = ") + resultQString, true);
            this->input_display->slotSetHardOverwrite();
        }
    } else {
        pbShift->setChecked(false);
        this->input_display->clear();
        this->input_display->slotSetHardOverwrite();
        input_display->insert(i18n("Last stat data erased"));
        m_core.statDataDel();
        calc_history->addToHistory(i18n("Last stat data erased"), true);
        updateDisplay(UpdateClear);
    }
}

//------------------------------------------------------------------------------
// Name: slotStatClearDataclicked
// Desc: clears memory for statical functions
//------------------------------------------------------------------------------
void KCalculator::slotStatClearDataclicked()
{
    this->input_display->clear();
    this->input_display->insert(i18n("Stat mem cleared"));
    this->input_display->slotSetHardOverwrite();
    m_core.statClearAll();
    calc_history->addToHistory(i18n("Stat mem cleared"), true);

    if (m_shiftMode) {
        pbShift->setChecked(false);
    }
    updateDisplay(UpdateClear);
}

//------------------------------------------------------------------------------
// Name: slotConstclicked
// Desc: enters a constant
//------------------------------------------------------------------------------
void KCalculator::slotConstclicked(int button)
{
    if (auto btn = qobject_cast<KCalcConstButton *>(m_constButtons[button])) {
        if (!m_shiftMode) {
            // set the display to the configured value of constant button
            // internally, we deal with C locale style numbers, we need to convert
            QString val = btn->constant();
            val.remove(KCalcNumberFormatter::SiGroupSeparator); // stored along with the number by versions 1.0 and 1.1
            val.replace(QLatin1Char('.'), KNumber::decimalSeparator());
            const KNumber value(val);
            const QString shown = value.toQString(KCalcSettings::precision());
            if (value.type() == KNumber::TypeError || (value.type() != KNumber::TypeComplex && value >= KNumber::Zero && KNumber(shown) == value)) {
                this->insertToInputDisplay(val);
            } else {
                input_display->insertExactNumber(shown, value); // as MR does: with all its digits, and taken as a whole
            }

        } else {
            pbShift->setChecked(false);

            if (m_parsingFailure) {
                handleParsingError();
                return;
            }
            if (m_calculationFailure) {
                handleCalculationError();
                return;
            }
            updateDisplay(UpdateFromCore);

            // The number, not its text on the display, which is rounded and has its digits in groups.
            const KNumber value = calc_display->getAmount();
            const int storedDigits = KCalcSettings::precision() + 10;

            // internally, we deal with C locale style numbers, we need to convert
            QString val = value.toQString(storedDigits);
            val.replace(KNumber::decimalSeparator(), QLatin1String("."));
            KCalcSettings::setValueConstant(button, val);

            // below set new tooltip
            btn->setLabelAndTooltip();
        }
    }
}

//------------------------------------------------------------------------------
// Name: showSettings
// Desc: opens the shows the settings dialog
//------------------------------------------------------------------------------
void KCalculator::showSettings()
{
    // Check if there is already a dialog and if so bring
    // it to the foreground.
    if (KConfigDialog::showDialog(QStringLiteral("settings"))) {
        return;
    }

    // Create a new dialog with the same name as the above checking code.
    auto const dialog = new KConfigDialog(this, QStringLiteral("settings"), KCalcSettings::self());

    // general settings
    auto *const general = new General(nullptr);
    general->kcfg_Precision->setMaximum(maxprecision);
    dialog->addPage(general, i18n("General"), QStringLiteral("io.github.mirilindo.smartkcalc"), i18n("General Settings"));

    // font settings
    auto *const fonts = new Fonts(nullptr);
    dialog->addPage(fonts, i18n("Fonts"), QStringLiteral("preferences-desktop-font"), i18n("Fonts"));

    // color settings
    auto *const color = new Colors(nullptr);
    dialog->addPage(color, i18n("Colors"), QStringLiteral("preferences-desktop-color"), i18n("Button & Display Colors"));

    // constant settings
    if (!m_constants) {
        m_constants = new Constants(nullptr);

        KCalcConstMenu *tmpMenu = nullptr;
        tmpMenu = new KCalcConstMenu(m_constants);
        connect(tmpMenu, &KCalcConstMenu::triggeredConstant, this, &KCalculator::slotChooseScientificConst0);
        m_constants->pushButton0->setMenu(tmpMenu);

        tmpMenu = new KCalcConstMenu(m_constants);
        connect(tmpMenu, &KCalcConstMenu::triggeredConstant, this, &KCalculator::slotChooseScientificConst1);
        m_constants->pushButton1->setMenu(tmpMenu);

        tmpMenu = new KCalcConstMenu(m_constants);
        connect(tmpMenu, &KCalcConstMenu::triggeredConstant, this, &KCalculator::slotChooseScientificConst2);
        m_constants->pushButton2->setMenu(tmpMenu);

        tmpMenu = new KCalcConstMenu(m_constants);
        connect(tmpMenu, &KCalcConstMenu::triggeredConstant, this, &KCalculator::slotChooseScientificConst3);
        m_constants->pushButton3->setMenu(tmpMenu);

        tmpMenu = new KCalcConstMenu(m_constants);
        connect(tmpMenu, &KCalcConstMenu::triggeredConstant, this, &KCalculator::slotChooseScientificConst4);
        m_constants->pushButton4->setMenu(tmpMenu);

        tmpMenu = new KCalcConstMenu(m_constants);
        connect(tmpMenu, &KCalcConstMenu::triggeredConstant, this, &KCalculator::slotChooseScientificConst5);
        m_constants->pushButton5->setMenu(tmpMenu);

        tmpMenu = new KCalcConstMenu(m_constants);
        connect(tmpMenu, &KCalcConstMenu::triggeredConstant, this, &KCalculator::slotChooseScientificConst6);
        m_constants->pushButton6->setMenu(tmpMenu);
    }

    dialog->addPage(m_constants, i18n("Constants"), QStringLiteral("preferences-kcalc-constants"), i18n("Define Constants"));

    // When the user clicks OK or Apply we want to update our settings.
    connect(dialog, &KConfigDialog::settingsChanged, this, &KCalculator::updateSettings);

    // Display the dialog.
    dialog->show();
}

// these 7 slots are just a quick hack, instead of setting the
// TextEdit fields in the configuration dialog, we are setting the
// Settingvalues themselves!!

//------------------------------------------------------------------------------
// Name: slotChooseScientificConst0
// Desc: updates constants value
//------------------------------------------------------------------------------
void KCalculator::slotChooseScientificConst0(const ScienceConstant &chosenConst)
{
    m_constants->kcfg_valueConstant0->setText(chosenConst.value);
    m_constants->kcfg_nameConstant0->setText(chosenConst.label);
}

//------------------------------------------------------------------------------
// Name: slotChooseScientificConst1
// Desc: updates constants value
//------------------------------------------------------------------------------
void KCalculator::slotChooseScientificConst1(const ScienceConstant &chosenConst)
{
    m_constants->kcfg_valueConstant1->setText(chosenConst.value);
    m_constants->kcfg_nameConstant1->setText(chosenConst.label);
}

//------------------------------------------------------------------------------
// Name: slotChooseScientificConst2
// Desc: updates constants value
//------------------------------------------------------------------------------
void KCalculator::slotChooseScientificConst2(const ScienceConstant &chosenConst)
{
    m_constants->kcfg_valueConstant2->setText(chosenConst.value);
    m_constants->kcfg_nameConstant2->setText(chosenConst.label);
}

//------------------------------------------------------------------------------
// Name: slotChooseScientificConst3
// Desc: updates constants value
//------------------------------------------------------------------------------
void KCalculator::slotChooseScientificConst3(const ScienceConstant &chosenConst)
{
    m_constants->kcfg_valueConstant3->setText(chosenConst.value);
    m_constants->kcfg_nameConstant3->setText(chosenConst.label);
}

//------------------------------------------------------------------------------
// Name: slotChooseScientificConst4
// Desc: updates constants value
//------------------------------------------------------------------------------
void KCalculator::slotChooseScientificConst4(const ScienceConstant &chosenConst)
{
    m_constants->kcfg_valueConstant4->setText(chosenConst.value);
    m_constants->kcfg_nameConstant4->setText(chosenConst.label);
}

//------------------------------------------------------------------------------
// Name: slotChooseScientificConst5
// Desc: updates constants value
//------------------------------------------------------------------------------
void KCalculator::slotChooseScientificConst5(const ScienceConstant &chosenConst)
{
    m_constants->kcfg_valueConstant5->setText(chosenConst.value);
    m_constants->kcfg_nameConstant5->setText(chosenConst.label);
}

//------------------------------------------------------------------------------
// Name: slotChooseScientificConst6
// Desc: updates constants value
//------------------------------------------------------------------------------
void KCalculator::slotChooseScientificConst6(const ScienceConstant &chosenConst)
{
    m_constants->kcfg_valueConstant6->setText(chosenConst.value);
    m_constants->kcfg_nameConstant6->setText(chosenConst.label);
}

//------------------------------------------------------------------------------
// Name: slotSetSimpleMode
// Desc: sets the calculator to have a simple layout
//------------------------------------------------------------------------------
void KCalculator::slotSetSimpleMode()
{
    bool wasMinimumSize = isMinimumSize();

    m_actionConstantsShow->setChecked(false);
    m_actionConstantsShow->setEnabled(false);
    m_actionBitsetShow->setEnabled(false);
    m_actionHistoryShow->setChecked(KCalcSettings::showHistory());
    showMemButtons(false);
    showScienceButtons(false);
    showStatButtons(false);
    showLogicButtons(false);
    m_parser.setNumeralMode(false); // after the conversion of ff to decimal

    switchShiftOff();
    // hide some individual buttons, which are not in one of the above groups
    pbShift->hide();
    pbMod->hide();
    pbReci->hide();
    pbFactorial->hide();
    pbSquare->hide();
    pbPower->hide();
    pbEE->hide();

    // delete the constant menu since it doesn't fit
    delete m_constantsMenu;
    m_constantsMenu = nullptr;

    KCalcSettings::setCalculatorMode(KCalcSettings::EnumCalculatorMode::simple);
    // must be done after setting the calculator mode because the
    // slotBitsetshow slot should save the state only in numeral mode
    m_actionBitsetShow->setChecked(false);

    // disable leftPad from affecting the layout
    setLeftPadLayoutActive(false);

    // update font size
    QApplication::processEvents();
    setFonts();
    updateGeometry();

    if (!m_isStillInLaunch) {
        forceResizeEvent();
        QApplication::processEvents();
        if (wasMinimumSize) {
            resize(minimumSize());
        }
    }
}

//------------------------------------------------------------------------------
// Name: slotSetScienceMode
// Desc: sets the calculator to science mode
//------------------------------------------------------------------------------
void KCalculator::slotSetScienceMode()
{
    bool wasMinimumSize = isMinimumSize();

    m_actionConstantsShow->setEnabled(true);
    m_actionConstantsShow->setChecked(KCalcSettings::showConstants());
    m_actionBitsetShow->setEnabled(false);
    m_actionHistoryShow->setChecked(KCalcSettings::showHistory());

    // show some individual buttons
    pbShift->show();
    pbMod->show();
    pbReci->show();
    pbFactorial->show();
    pbSquare->show();
    pbPower->show();
    pbEE->show();

    // show or hide some groups of buttons
    showStatButtons(false);
    showLogicButtons(false);
    m_parser.setNumeralMode(false); // after the conversion of ff to decimal
    showMemButtons(true);
    showScienceButtons(true);

    if (!m_constantsMenu) {
        m_constantsMenu = createConstantsMenu();
        menuBar()->insertMenu((menuBar()->actions)()[2], m_constantsMenu);
    }

    KCalcSettings::setCalculatorMode(KCalcSettings::EnumCalculatorMode::science);
    // must be done after setting the calculator mode because the
    // slotBitsetshow slot should save the state only in numeral mode
    m_actionBitsetShow->setChecked(false);

    // enable leftPad to affect the layout
    setLeftPadLayoutActive(true);

    // update font size
    QApplication::processEvents();
    setFonts();
    updateGeometry();

    if (!m_isStillInLaunch) {
        forceResizeEvent();
        QApplication::processEvents();
        if (wasMinimumSize) {
            resize(minimumSize());
        }
    }
}

//------------------------------------------------------------------------------
// Name: slotSetStatisticMode
// Desc: sets the calculator to stats mode
//------------------------------------------------------------------------------
void KCalculator::slotSetStatisticMode()
{
    bool wasMinimumSize = isMinimumSize();

    m_actionConstantsShow->setEnabled(true);
    m_actionConstantsShow->setChecked(KCalcSettings::showConstants());
    m_actionBitsetShow->setEnabled(false);
    m_actionHistoryShow->setChecked(KCalcSettings::showHistory());

    // show some individual buttons
    pbShift->show();
    pbMod->show();
    pbReci->show();
    pbFactorial->show();
    pbSquare->show();
    pbPower->show();
    pbEE->show();

    // show or hide some groups of buttons
    showLogicButtons(false);
    m_parser.setNumeralMode(false); // after the conversion of ff to decimal
    showMemButtons(true);
    showScienceButtons(true);
    showStatButtons(true);

    if (!m_constantsMenu) {
        m_constantsMenu = createConstantsMenu();
        menuBar()->insertMenu((menuBar()->actions)()[2], m_constantsMenu);
    }

    KCalcSettings::setCalculatorMode(KCalcSettings::EnumCalculatorMode::statistics);
    // must be done after setting the calculator mode because the
    // slotBitsetshow slot should save the state only in numeral mode
    m_actionBitsetShow->setChecked(false);

    // enable leftPad to affect the layout
    setLeftPadLayoutActive(true);

    // update font size
    QApplication::processEvents();
    setFonts();
    updateGeometry();

    if (!m_isStillInLaunch) {
        forceResizeEvent();
        QApplication::processEvents();
        if (wasMinimumSize) {
            resize(minimumSize());
        }
    }
}

//------------------------------------------------------------------------------
// Name: slotSetNumeralMode
// Desc: sets the calculator to numerical ("programmers") mode
//------------------------------------------------------------------------------
void KCalculator::slotSetNumeralMode()
{
    bool wasMinimumSize = isMinimumSize();

    this->m_parser.setNumeralMode(true);

    m_actionConstantsShow->setChecked(false);
    m_actionConstantsShow->setEnabled(false);
    m_actionBitsetShow->setEnabled(true);
    m_actionBitsetShow->setChecked(KCalcSettings::showBitset());
    m_actionHistoryShow->setChecked(KCalcSettings::showHistory());

    // show some individual buttons
    pbShift->show();
    pbMod->show();
    pbReci->show();
    pbFactorial->show();
    pbSquare->show();
    pbPower->show();
    pbEE->show();

    // show or hide some groups of buttons
    showScienceButtons(false);
    showStatButtons(false);
    showMemButtons(true);
    showLogicButtons(true);

    if (!m_constantsMenu) {
        m_constantsMenu = createConstantsMenu();
        menuBar()->insertMenu((menuBar()->actions)()[2], m_constantsMenu);
    }

    KCalcSettings::setCalculatorMode(KCalcSettings::EnumCalculatorMode::numeral);

    // enable leftPad to affect the layout
    setLeftPadLayoutActive(true);

    // update font size
    QApplication::processEvents();
    setFonts();
    updateGeometry();

    if (!m_isStillInLaunch) {
        forceResizeEvent();
        QApplication::processEvents();
        if (wasMinimumSize) {
            resize(minimumSize());
        }
    }
}

//------------------------------------------------------------------------------
// Name: slotBaseModeAmountChanged
// Desc: updates numerical base conversions
//------------------------------------------------------------------------------
void KCalculator::slotBaseModeAmountChanged(const KNumber &number)
{
    if (number.isRounded()) {
        numeralSystemView->clearNumber();
        return;
    }
    const KNumber shown = calc_display->last64Bits(number);
    numeralSystemView->setNumber(shown.toUint64(), KCalcNumberBase(m_baseMode), !(shown == number.integerPart()));
}

//------------------------------------------------------------------------------
// Name: slotClearBaseModeAmount
// Desc: clears numerical base conversions
//------------------------------------------------------------------------------
void KCalculator::slotClearBaseModeAmount()
{
    if (m_ParsingResult != KCalcParser::ParsingResult::SuccessSingleKNumber) {
        numeralSystemView->clearNumber();
    }
}

//------------------------------------------------------------------------------
// Name: showMemButtons
// Desc: hides or shows the memory buttons
//------------------------------------------------------------------------------
void KCalculator::showMemButtons(bool toggled)
{
    if (toggled) {
        for (QAbstractButton *btn : std::as_const(m_memButtonList)) {
            btn->show();
        }
    } else {
        for (QAbstractButton *btn : std::as_const(m_memButtonList)) {
            btn->hide();
        }

        // these are in the memButtonList but should not be hidden
        pbClear->show();
        pbAllClear->show();
    }

    // rightPad has 3 button columns when the memory column is shown, only 2 otherwise;
    // scale its width stretch accordingly so its columns stay the same width as numericPad's
    QSizePolicy rightPadPolicy = rightPad->sizePolicy();
    rightPadPolicy.setHorizontalStretch(toggled ? 3 : 2);
    rightPad->setSizePolicy(rightPadPolicy);
}

//------------------------------------------------------------------------------
// Name: showStatButtons
// Desc: hides or shows the stat buttons
//------------------------------------------------------------------------------
void KCalculator::showStatButtons(bool toggled)
{
    if (toggled) {
        for (QAbstractButton *btn : std::as_const(m_statButtons)) {
            btn->show();
        }
    } else {
        for (QAbstractButton *btn : std::as_const(m_statButtons)) {
            btn->hide();
        }
    }
}

//------------------------------------------------------------------------------
// Name: showScienceButtons
// Desc: hides or shows the science buttons
//------------------------------------------------------------------------------
void KCalculator::showScienceButtons(bool toggled)
{
    if (toggled) {
        angle_selector->show();
        for (QAbstractButton *btn : std::as_const(m_scientificButtons)) {
            btn->show();
        }
        const auto buttons = m_angleChooseGroup->buttons();
        for (QAbstractButton *btn : buttons) {
            btn->show();
        }

        setAngle();
    } else {
        angle_selector->hide();
        for (QAbstractButton *btn : std::as_const(m_scientificButtons)) {
            btn->hide();
        }

        const auto buttons = m_angleChooseGroup->buttons();
        for (QAbstractButton *btn : buttons) {
            btn->hide();
        }
    }
}

//------------------------------------------------------------------------------
// Name: showLogicButtons
// Desc: hides or shows the logic buttons
//------------------------------------------------------------------------------
void KCalculator::showLogicButtons(bool toggled)
{
    if (toggled) {
        base_selector->show();
        mBitset->setEnabled(true);
        connect(mBitset, &KCalcBitset::valueChanged, this, &KCalculator::slotBitsetChanged);
        connect(calc_display, &KCalcDisplay::changedAmount, this, &KCalculator::slotUpdateBitset);

        for (QAbstractButton *btn : std::as_const(m_logicButtons)) {
            btn->show();
        }

        setBase();

        numeralSystemView->show();

        connect(calc_display, &KCalcDisplay::changedAmount, this, &KCalculator::slotBaseModeAmountChanged);

        showHexDigits(m_baseMode == 16);
    } else {
        base_selector->hide();
        mBitset->setEnabled(false);
        disconnect(mBitset, &KCalcBitset::valueChanged, this, &KCalculator::slotBitsetChanged);
        disconnect(calc_display, &KCalcDisplay::changedAmount, this, &KCalculator::slotUpdateBitset);

        for (QAbstractButton *btn : std::as_const(m_logicButtons)) {
            btn->hide();
        }

        numeralSystemView->hide();

        decButton->setChecked(true);

        connect(calc_display, &KCalcDisplay::changedAmount, this, &KCalculator::slotBaseModeAmountChanged);

        showHexDigits(false);
    }
}

//------------------------------------------------------------------------------
// Name: slotHistoryshow
// Desc: hides or shows the history
//------------------------------------------------------------------------------
void KCalculator::slotHistoryshow(bool toggled)
{
    bool wasMinimumSize = isMinimumSize();

    calc_history->setVisible(toggled);
    KCalcSettings::setShowHistory(toggled);
    updateGeometry();

    if (!m_isStillInLaunch) {
        forceResizeEvent();
        QApplication::processEvents();
        if (wasMinimumSize) {
            resize(minimumSize());
        }
    }
}

//------------------------------------------------------------------------------
// Name: slotConstantsShow
// Desc: hides or shows the constants buttons
//------------------------------------------------------------------------------
void KCalculator::slotConstantsShow(bool toggled)
{
    bool wasMinimumSize = isMinimumSize();

    if (toggled) {
        for (QAbstractButton *btn : std::as_const(m_constButtons)) {
            btn->show();
        }
    } else {
        for (QAbstractButton *btn : std::as_const(m_constButtons)) {
            btn->hide();
        }
    }

    KCalcSettings::setShowConstants(toggled);
    updateGeometry();

    if (!m_isStillInLaunch) {
        forceResizeEvent();
        QApplication::processEvents();
        if (wasMinimumSize) {
            // In this specific case, we need to invalidate the layout before resize
            layout()->invalidate();
            QApplication::processEvents();
            resize(minimumSize());
        }
    }
}

//------------------------------------------------------------------------------
// Name: slotBitsetshow
// Desc: hides or shows the bitset buttons
//------------------------------------------------------------------------------
void KCalculator::slotBitsetshow(bool toggled)
{
    bool wasMinimumSize = isMinimumSize();

    mBitset->setVisible(toggled);
    if (KCalcSettings::calculatorMode() == KCalcSettings::EnumCalculatorMode::numeral) {
        KCalcSettings::setShowBitset(toggled);
    }
    updateGeometry();

    if (!m_isStillInLaunch) {
        forceResizeEvent();
        QApplication::processEvents();
        if (wasMinimumSize) {
            resize(minimumSize());
        }
    }
}

//------------------------------------------------------------------------------
// Name: slotToggleForceScientificNotation
// Desc: enable or disable showing calculation result always
//       in scientific notation (e.g. 17 235 is shown as 1,7235e+4)
//------------------------------------------------------------------------------
void KCalculator::slotToggleForceScientificNotation()
{
    KCalcSettings::setForceScientificNotation(m_actionForceScientificNotation->isChecked());
    if (!calc_display->text().isEmpty()) {
        this->updateResultDisplay();
    }
}

//------------------------------------------------------------------------------
// Name: slotBitsetshow
// Desc: This function is for setting the constant names configured in the
//       kcalc settings menu. If the user doesn't enter a name for the
//       constant C1 to C7 is used.
//------------------------------------------------------------------------------
void KCalculator::changeButtonNames()
{
    for (QAbstractButton *btn : std::as_const(m_constButtons)) {
        if (auto const constbtn = qobject_cast<KCalcConstButton *>(btn)) {
            constbtn->setLabelAndTooltip();
        }
    }
}

//------------------------------------------------------------------------------
// Name: slotBitsetChanged
// Desc: updates the bitset display
// NOTE: sets display to *unsigned* value
//------------------------------------------------------------------------------
void KCalculator::slotBitsetChanged(qint64 value)
{
    input_display->clear();
    input_display->insert(QString::number(value, m_baseMode).toUpper());
}

//------------------------------------------------------------------------------
// Name: slotUpdateBitset
// Desc: updates the bitset itself
//------------------------------------------------------------------------------
void KCalculator::slotUpdateBitset(const KNumber &nr)
{
    mBitset->setValue(calc_display->last64Bits(nr).toUint64());
}

//------------------------------------------------------------------------------
// Name: updateSettings
// Desc: updates the persistent settings
//------------------------------------------------------------------------------
void KCalculator::updateSettings()
{
    changeButtonNames();
    setColors();
    setBaseFont(KCalcSettings::buttonFont());
    setFonts();
    setPrecision();

    // Show the result in the app's caption in taskbar (wishlist - bug #52858)
    disconnect(calc_display, SIGNAL(changedText(QString)), this, nullptr);

    if (KCalcSettings::captionResult()) {
        connect(calc_display, &KCalcDisplay::changedText, this, &KCalculator::setWindowTitle);
    } else {
        setCaption(QString());
    }

    calc_display->changeSettings();
    calc_history->changeSettings();
    numeralSystemView->changeSettings();
    updateGeometry();
}

//------------------------------------------------------------------------------
// Name: updateDisplay
// Desc: updates the display
//------------------------------------------------------------------------------

void KCalculator::updateDisplay(UpdateFlags flags)
{
    if (flags & UpdateFromCore) {
        calc_display->updateFromCore(m_core);
    } else if (flags & UpdateMathError) {
        calc_display->showErrorMessage(KCalcDisplay::ErrorMessage::MathError);
    } else if (flags & UpdateSyntaxError) {
        calc_display->showErrorMessage(KCalcDisplay::ErrorMessage::SyntaxError);
    } else if (flags & UpdateMalformedExpression) {
        calc_display->showErrorMessage(KCalcDisplay::ErrorMessage::MalformedExpression);
    } else if (flags & UpdateClear) {
        slotClearResult();
    } else {
        calc_display->update();
        return; // what is on display stays
    }
    calc_display->setStatusText(0, flags & UpdateFromCore ? resultNote() : QString());
}

//------------------------------------------------------------------------------
// Name: insertNumericToInputDisplay
// Desc: inserts function into the input display
//------------------------------------------------------------------------------

void inline KCalculator::insertNumericToInputDisplay(KCalcToken::TokenCode token)
{
    input_display->insertTokenNumeric(m_parser.tokenToString(token));
}

//------------------------------------------------------------------------------
// Name: insertFunctionToInputDisplay
// Desc: inserts function into the input display
//------------------------------------------------------------------------------

void inline KCalculator::insertFunctionToInputDisplay(KCalcToken::TokenCode token)
{
    input_display->insertTokenFunction(m_parser.tokenToString(token));
}

//------------------------------------------------------------------------------
// Name: insertToInputDisplay
// Desc: inserts into the input display
//------------------------------------------------------------------------------

void inline KCalculator::insertToInputDisplay(KCalcToken::TokenCode token)
{
    // After a result or the memory, a key applies to the whole value and not only to the digits
    // next to it: -3 then x² is (-3)², where -3² would be -(3²).
    KCalcInputDisplay::Group group = KCalcInputDisplay::Group::Nothing;
    switch (token) {
    case KCalcToken::TokenCode::Square:
    case KCalcToken::TokenCode::Cube:
    case KCalcToken::TokenCode::Power:
    case KCalcToken::TokenCode::PowerRoot:
    case KCalcToken::TokenCode::Reciprocal:
    case KCalcToken::TokenCode::Factorial:
    case KCalcToken::TokenCode::Percentage:
        group = KCalcInputDisplay::Group::Signed;
        break;
    case KCalcToken::TokenCode::Modulo:
    case KCalcToken::TokenCode::IntegerDivision:
    case KCalcToken::TokenCode::Binomial:
        group = KCalcInputDisplay::Group::Term;
        break;
    case KCalcToken::TokenCode::Multiplication:
    case KCalcToken::TokenCode::Division:
    case KCalcToken::TokenCode::OpeningParenthesis: // these three multiply what is before them
    case KCalcToken::TokenCode::Exp10:
    case KCalcToken::TokenCode::I:
        group = KCalcInputDisplay::Group::Complex; // -3×4 is the same either way
        break;
    default:
        break;
    }
    input_display->insertToken(m_parser.tokenToString(token), group);
}

//------------------------------------------------------------------------------
// Name: insertToInputDisplay
// Desc: inserts into the input display
//------------------------------------------------------------------------------

void inline KCalculator::insertToInputDisplay(const QString &token)
{
    input_display->insertToken(token, KCalcInputDisplay::Group::Complex); // a constant, multiplied too
}

//------------------------------------------------------------------------------
// Name: commitInput
// Desc: takes string from display and queries parsing, if success, queries calculation
//------------------------------------------------------------------------------
int KCalculator::commitInput()
{
    // The input line is grouped for display ("12 345"), but the parser would read the grouping
    // space as the gap between two numbers, which the engine multiplies: 12 345.6 x 3 came
    // out as 12 441.6. Parse the bare literals, then map error positions back onto the text
    // the user sees.
    QList<int> rawToText;
    const QString rawInput = KCalcNumberFormatter::stripGrouping(input_display->text(), &rawToText);
    const auto toTextIndex = [&rawToText](int rawIndex) {
        return rawToText.value(rawIndex, rawToText.isEmpty() ? rawIndex : rawToText.last());
    };

    m_ParsingResult = m_parser.stringToTokenQueue(rawInput, m_baseMode, m_tokenQueue, m_inputErrorIndex, input_display->exactNumbers());
    m_inputErrorIndex = toTextIndex(m_inputErrorIndex);
    if (input_display->hasUnfinishedExponent()) {
        m_ParsingResult = KCalcParser::ParsingResult::Success;
        m_parsingFailure = false;
        m_calculationResultCode = CalcEngine::ResultCode::MissingRightUnaryArg;
        m_calculationFailure = true;
        m_inputErrorIndex = input_display->cursorPosition();
        return -1;
    }

    if (m_ParsingResult == KCalcParser::ParsingResult::Empty || m_ParsingResult == KCalcParser::ParsingResult::InvalidToken) {
        m_parsingFailure = true;
        return -1;
    } else {
        m_parsingFailure = false;
        m_core.setIntegersOnly(m_baseMode != 10);
        m_calculationResultCode = m_core.calculate(m_tokenQueue, m_calculationErrorTokenIndex);
        if (m_calculationResultCode != CalcEngine::ResultCode::Success) {
            m_inputErrorIndex = toTextIndex(m_tokenQueue.at(m_calculationErrorTokenIndex).getStringIndex());
            m_calculationFailure = true;
            return -1;
        } else {
            m_calculationFailure = false;
        }
    }
    return 0;
}

//------------------------------------------------------------------------------
// Name: commit_Result_
// Desc: updates result display with last core output, and history if requested
//------------------------------------------------------------------------------
void KCalculator::commitResult(bool toHistory /*=true*/)
{
    updateResultDisplay();
    if (toHistory) {
        QString input = this->input_display->text().toHtmlEscaped();
        QString result = calc_display->getAmountQString();

        calc_history->addToHistory(input + QStringLiteral("="), false);
        const QString note = calc_display->statusText(0);
        calc_history->addResultToHistory(note.isEmpty() ? result : result + QStringLiteral(" (%1)").arg(note));
    }
}

//------------------------------------------------------------------------------
// Name: handleParsingError
// Desc: moves cursor to found error position, when input is Empty does nothing
//------------------------------------------------------------------------------
void inline KCalculator::handleParsingError()
{
    switch (this->m_parser.getParsingResult()) {
    case KCalcParser::InvalidToken:
        input_display->setCursorPosition(m_inputErrorIndex);
        input_display->setFocus();
        updateDisplay(UpdateSyntaxError);
        break;
    case KCalcParser::Empty:
    default:
        break;
    }
}

//------------------------------------------------------------------------------
// Name: handleCalculationError
// Desc: moves cursor to found error position during calculaton
//------------------------------------------------------------------------------
void inline KCalculator::handleCalculationError()
{
    input_display->setCursorPosition(m_inputErrorIndex);
    input_display->setFocus();
    switch (m_calculationResultCode) {
    case CalcEngine::ResultCode::MissingLeftUnaryArg:
    case CalcEngine::ResultCode::MissingRightUnaryArg:
    case CalcEngine::ResultCode::MissingRightBinaryArg:
    case CalcEngine::ResultCode::IncompleteInput:
        updateDisplay(UpdateMalformedExpression);
        break;
    case CalcEngine::ResultCode::MathError:
        updateDisplay(UpdateMathError);
        break;
    case CalcEngine::ResultCode::SyntaxError:
        updateDisplay(UpdateMalformedExpression);
        break;
    default:
        updateDisplay(UpdateMalformedExpression);
        break;
    }
}

//------------------------------------------------------------------------------
// Name: load_constants
// Desc: loads science constants into menu and parser.
//------------------------------------------------------------------------------
int KCalculator::loadConstants(const QString &filePath)
{
    QDomDocument doc(QStringLiteral("list_of_constants"));
    QFile file(filePath);

    if (!file.open(QIODevice::ReadOnly)) {
        qCDebug(KCALC_LOG) << "Did not find file \"scienceconstants.xml\". No constants will be available.";
        return -1;
    }
    if (!doc.setContent(&file)) {
        file.close();
        qCDebug(KCALC_LOG) << "The file \"scienceconstants.xml\" does not seem to be a valid description file. No constants will be available.";
        return -1;
    }
    file.close();

    m_parser.loadConstants(doc);
    KCalcConstMenu::initConsts(doc);

    return 0;
}

//------------------------------------------------------------------------------
// Name: setColors
// Desc: set the various colours
//------------------------------------------------------------------------------
void KCalculator::setColors()
{
    calc_display->changeSettings();
    calc_history->changeSettings();

    // One block in two tones: the result on its own surface, what leads to it around, quieter.
    const KCalcDisplay::Colors display = KCalcDisplay::colors();
    calc_display_frame->setFillColor(display.surround);
    QPalette input = input_display->palette();
    input.setColor(QPalette::Base, display.surround);
    input.setColor(QPalette::Text, display.muted);
    input_display->setPalette(input);
    for (QLabel *const label : {shift_label, memory_label, copied_label}) {
        QPalette p = label->palette();
        p.setColor(QPalette::WindowText, display.muted);
        label->setPalette(p);
    }
    // The angle units, and the bases, each as one switch recessed like the result.
    const QString selectorCss =
        QStringLiteral(
            "QFrame { background-color: %1; border-radius: 6px }"
            "QPushButton { color: %2; background-color: transparent; padding: 0 8px; border: 1px solid transparent; border-radius: 4px }"
            "QPushButton:hover { color: %3 }"
            "QPushButton:focus { border-color: %2 }"
            "QPushButton:checked { color: %3; background-color: %4 }")
            .arg(display.base.name(), display.muted.name(), display.text.name(), mixed(display.surround, display.text, 0.16).name());
    angle_selector->setStyleSheet(selectorCss);
    base_selector->setStyleSheet(selectorCss);

    // Which scheme are we actually drawn in? Read from the palette this window will be
    // painted with -- not from QStyleHints::colorScheme(), and not from the desktop's stated
    // preference. Measured on the Hyprland machine: colorScheme() reports Unknown there, and
    // the portal reports "prefer dark" while qt6ct paints the application light. The palette
    // is the only signal that describes what the keys will actually sit against.
    const bool dark = relativeLuminance(palette().color(QPalette::Window)) < 0.4;

    // The color actually used for a role. A color the user picked in Settings > Colors wins in
    // both schemes -- it was picked on purpose, and the computed label color keeps it legible
    // either way. An untouched role follows the scheme instead.
    auto roleColor = [dark](KeyRole role) {
        auto *const settings = KCalcSettings::self();
        QColor configured;
        KConfigSkeletonItem *item = nullptr;
        switch (role) {
        case RoleConstants:
            configured = KCalcSettings::constantsButtonsColor();
            item = settings->constantsButtonsColorItem();
            break;
        case RoleClear:
            configured = KCalcSettings::clearButtonsColor();
            item = settings->clearButtonsColorItem();
            break;
        case RoleResult:
            configured = KCalcSettings::resultButtonsColor();
            item = settings->resultButtonsColorItem();
            break;
        case RolePlusMinus:
            configured = KCalcSettings::plusMinusButtonsColor();
            item = settings->plusMinusButtonsColorItem();
            break;
        case RoleMulDiv:
            configured = KCalcSettings::mulDivButtonsColor();
            item = settings->mulDivButtonsColorItem();
            break;
        case RolePercentSqrt:
            configured = KCalcSettings::percentSqrtButtonsColor();
            item = settings->percentSqrtButtonsColorItem();
            break;
        case RoleSignParen:
            configured = KCalcSettings::signParenButtonsColor();
            item = settings->signParenButtonsColorItem();
            break;
        case RoleAdvanced:
            configured = KCalcSettings::advancedButtonsColor();
            item = settings->advancedButtonsColorItem();
            break;
        case RoleFunction:
            configured = KCalcSettings::functionButtonsColor();
            item = settings->functionButtonsColorItem();
            break;
        // Groups inside a family have no setting of their own: they are shades of its default,
        // and a color picked for the family is applied to all of it.
        case RoleTrig:
            item = settings->functionButtonsColorItem();
            configured = item->isDefault() ? QColor(0xbc, 0xb6, 0xeb) : KCalcSettings::functionButtonsColor();
            break;
        case RoleLog:
            item = settings->functionButtonsColorItem();
            configured = item->isDefault() ? QColor(0xef, 0xba, 0xd7) : KCalcSettings::functionButtonsColor();
            break;
        case RolePower:
            item = settings->functionButtonsColorItem();
            configured = item->isDefault() ? QColor(0xfa, 0xb7, 0x9f) : KCalcSettings::functionButtonsColor();
            break;
        case RoleImaginary:
            item = settings->functionButtonsColorItem();
            configured = item->isDefault() ? QColor(0xd2, 0xd9, 0x9e) : KCalcSettings::functionButtonsColor();
            break;
        case RoleStatData:
            item = settings->statButtonsColorItem();
            configured = item->isDefault() ? QColor(0x8b, 0xcb, 0xcb) : KCalcSettings::statButtonsColor();
            break;
        case RoleMemory:
            configured = KCalcSettings::memoryButtonsColor();
            item = settings->memoryButtonsColorItem();
            break;
        case RoleStat:
            configured = KCalcSettings::statButtonsColor();
            item = settings->statButtonsColorItem();
            break;
        case RoleLogic:
            configured = KCalcSettings::logicButtonsColor();
            item = settings->logicButtonsColorItem();
            break;
        case RoleNumber:
            configured = KCalcSettings::numberButtonsColor();
            item = settings->numberButtonsColorItem();
            break;
        case RoleComma:
            configured = KCalcSettings::commaButtonsColor();
            item = settings->commaButtonsColorItem();
            break;
        }
        return (dark && item && item->isDefault()) ? darkColorFor(role) : configured;
    };

    const QColor window = dark ? palette().color(QPalette::Window) : kLightBody;
    QPalette body = centralWidget()->palette();
    body.setColor(QPalette::Window, window);
    centralWidget()->setPalette(body);
    centralWidget()->setAutoFillBackground(true);
    auto applyColor = [&window](const QColor &color, const QList<QAbstractButton *> &buttons) {
        paintKeys(color, window, buttons);
    };

    // Constants, digits and the decimal separator carry a fixed neutral default like every
    // other role (see the note in kcalc.kcfg for why the old KColorScheme(Button) query was
    // dropped). They used to be left completely unstyled so they kept the native rendering,
    // because a flat CSS fill reads differently from a real button even at an identical
    // color value. Rounding the keys made that impossible to preserve (see the note above),
    // so they are painted like every other key now -- which also means the isDefault()
    // branch that used to guard the styling is gone: default or not, the stored color is
    // applied. Note the distinction with the scheme detection above: reading the palette's
    // Window LUMINANCE to learn whether we are drawn light or dark is sound, because that is
    // the surface the keys sit on. Taking palette().button() as a key FILL is not, and stays
    // banned: it is a value the theme picked for a native button, which these are not.

    // fork color scheme: color-code buttons by role, each role independently
    // configurable in Settings > Colors (these roles instead of KCalc's original
    // seven, since several of those no longer map to a distinct visual group here).
    // Always applied, independent of "Use the default display colors" (that toggle only
    // affects the LCD display colors below) -- differentiating keys by color is
    // this fork's whole point, not an opt-in extra.
    applyColor(roleColor(RoleConstants), m_constButtons);
    applyColor(roleColor(RoleClear), {pbAllClear, pbClear});
    applyColor(roleColor(RoleResult), {pbEqual});
    applyColor(roleColor(RolePlusMinus), {pbPlus, pbMinus});
    applyColor(roleColor(RoleMulDiv), {pbMultiplication, pbDivision});
    applyColor(roleColor(RolePercentSqrt), {pbPercent, pbSqrt});
    applyColor(roleColor(RoleSignParen), {pbPlusMinus, pbParenOpen});
    m_parenColor = roleColor(RoleSignParen);
    m_parenPendingColor = mixed(m_parenColor, roleColor(RolePlusMinus), 0.6);
    paintParenKey();

    // The left pad of the science, statistics and numeral modes used to be one grey for
    // everything; each family now has its own soft tint (see kcalc.kcfg).
    applyColor(roleColor(RoleFunction), {pbMod, pbReci, pbFactorial});
    applyColor(roleColor(RolePower), {pbSquare, pbPower, pbEE});
    m_trigColor = roleColor(RoleTrig);
    paintTrigKeys();
    applyColor(roleColor(RoleLog), {pbLog, pbLn});
    applyColor(roleColor(RoleImaginary), {pbI});
    applyColor(roleColor(RoleMemory), {pbMemStore, pbMemClear, pbMemPlusMinus, pbMemRecall});
    applyColor(roleColor(RoleStat), {pbNData, pbMean, pbSd, pbMed});
    applyColor(roleColor(RoleStatData), {pbDat, pbCSt});
    applyColor(roleColor(RoleLogic), m_logicButtons);
    applyColor(roleColor(RoleAdvanced), {pbBackspace});
    m_shiftColor = roleColor(RoleAdvanced);
    paintShiftKey();

    // digits and the decimal separator are left unstyled by default (their color
    // entries default to the theme's own button color), but are still individually
    // configurable for anyone who wants to color-code them too
    // A-F included: in base 16 they are digits, and wear the digit colour rather than that of
    // the function keys around them.
    QList<QAbstractButton *> digitButtons;
    for (int i = 0; i < 16; ++i) {
        digitButtons += m_numButtonGroup->button(i);
    }
    applyColor(roleColor(RoleNumber), digitButtons);
    applyColor(roleColor(RoleComma), {pbPeriod});
}

//------------------------------------------------------------------------------
// Name: paintShiftKey, paintTrigKeys, paintParenKey
// Desc: the keys whose color also tells a state, repainted alone when it changes
//------------------------------------------------------------------------------
void KCalculator::paintShiftKey()
{
    paintKeys(m_shiftMode ? activeColorFor(m_shiftColor) : m_shiftColor, centralWidget()->palette().color(QPalette::Window), {pbShift});
}

void KCalculator::paintTrigKeys()
{
    // Hyp lights up the keys it acts on, not only itself.
    paintKeys(m_hypMode ? activeColorFor(m_trigColor) : m_trigColor, centralWidget()->palette().color(QPalette::Window), {pbHyp, pbSin, pbCos, pbTan});
}

void KCalculator::paintParenKey()
{
    paintKeys(m_openParentheses > 0 ? m_parenPendingColor : m_parenColor, centralWidget()->palette().color(QPalette::Window), {pbParenClose});
}

//------------------------------------------------------------------------------
// Name: updateOpenParentheses
// Desc: shows on the ) key how many parentheses are still to be closed
//------------------------------------------------------------------------------
void KCalculator::updateOpenParentheses()
{
    int open = 0;
    const QString expression = input_display->text();
    for (const QChar c : expression) {
        if (c == QLatin1Char('(')) {
            ++open;
        } else if (c == QLatin1Char(')') && open > 0) {
            --open;
        }
    }
    if (open == m_openParentheses) {
        return;
    }
    const bool repaint = (open > 0) != (m_openParentheses > 0);
    m_openParentheses = open;
    pbParenClose->setBadge(open);
    if (repaint) {
        paintParenKey();
    }
}

//------------------------------------------------------------------------------
// Name: setFonts
// Desc: set the various fonts
//------------------------------------------------------------------------------
void KCalculator::setFonts()
{
    // Input line font: no dynamic per-button scaling to key off here (unlike the result
    // display or the buttons), so just bump the default UI font size by a flat factor.
    // Recomputed from QApplication::font() every time (never from input_display's own,
    // already-scaled font) so repeated calls to setFonts() don't compound the increase.
    const auto setScaledFont = [](QWidget *widget, qreal scale) {
        QFont font = widget->font();
        const QFont appFont = QApplication::font();
        if (appFont.pointSizeF() > 0) {
            font.setPointSizeF(appFont.pointSizeF() * scale);
        } else {
            // A font specified in pixels reports pointSizeF() == -1, and setPointSizeF() rejects
            // anything non-positive -- scaling it would silently leave the font untouched.
            font.setPixelSize(qRound(appFont.pixelSize() * scale));
        }
        widget->setFont(font);
    };
    setScaledFont(input_display, kInputFontScale);
    setScaledFont(numeralSystemView, kOtherBasesFontScale);

    // The display keeps the same proportions in every mode, whether or not it holds a selector
    // and the value in the other bases.
    int selectorHeight = 0;
    for (QWidget *const selector : {angle_selector, base_selector}) {
        selector->ensurePolished();
        selectorHeight = qMax(selectorHeight, selector->sizeHint().height());
    }
    shift_label->setMinimumHeight(selectorHeight);
    calc_display->setMinimumHeight(kResultMinimumHeight + numeralSystemView->sizeHint().height());

    // Get the font selected in the settings
    QFont buttonFont = baseFont();

    // Step 1: Gather the minimum button width and height of all buttons

    int minButtonWidth = INT_MAX;
    int minButtonHeight = INT_MAX;

    const auto leftPadLst = leftPad->children();
    for (QObject *obj : leftPadLst) {
        if (auto const button = qobject_cast<KCalcButton *>(obj)) {
            if (button->isVisible()) {
                if (button->width() < minButtonWidth)
                    minButtonWidth = button->width();
                if (button->height() < minButtonHeight)
                    minButtonHeight = button->height();
            }
        }
    }

    const auto numericPadLst = numericPad->children();
    for (QObject *obj : numericPadLst) {
        if (auto const button = qobject_cast<KCalcButton *>(obj)) {
            if (button->isVisible()) {
                if (button->width() < minButtonWidth)
                    minButtonWidth = button->width();
                if (button->height() < minButtonHeight)
                    minButtonHeight = button->height();
            }
        }
    }

    const auto rightPadLst = rightPad->children();
    for (QObject *obj : rightPadLst) {
        if (auto const button = qobject_cast<KCalcButton *>(obj)) {
            if (button->isVisible() && button != pbShift) {
                if (button->width() < minButtonWidth)
                    minButtonWidth = button->width();
                if (button->height() < minButtonHeight)
                    minButtonHeight = button->height();
            }
        }
    }

    // Step 2: If step 1 worked, calculate new font size

    if (minButtonWidth != INT_MAX && minButtonHeight != INT_MAX) {
        // Calculate new font size. Use the font size from the settings as minimum font size.
        // Please note these constants are arbitrarily chosen for lack of a better solution.
        // If issues with scaling arise (due to abnormally wide/tall fonts), increase them to compensate.
        buttonFont.setPointSizeF(qMax(KCalcSettings::buttonFont().pointSizeF(), qMin(minButtonWidth / 3.2, minButtonHeight / 2.4)));
    }

    // Step 3: Apply the new font (and size) to all buttons.

    for (QObject *obj : leftPadLst) {
        if (auto const button = qobject_cast<KCalcButton *>(obj)) {
            button->setFont(buttonFont);
        }
    }

    for (QObject *obj : numericPadLst) {
        if (auto const button = qobject_cast<KCalcButton *>(obj)) {
            button->setFont(buttonFont);
        }
    }

    for (QObject *obj : rightPadLst) {
        if (auto const button = qobject_cast<KCalcButton *>(obj)) {
            button->setFont(buttonFont);
        }
    }
}

//------------------------------------------------------------------------------
// Name: setBaseFont
// Desc: set the base font
//------------------------------------------------------------------------------
void KCalculator::setBaseFont(const QFont &font)
{
    // Overwrite current baseFont
    m_baseFont = font;
}

//------------------------------------------------------------------------------
// Name: baseFont
// Desc: get the base font
//------------------------------------------------------------------------------
const QFont &KCalculator::baseFont() const
{
    return m_baseFont;
}

//------------------------------------------------------------------------------
// Name: isMinimumSize
// Desc: Is KCalc currently at minimum size?
//------------------------------------------------------------------------------
bool KCalculator::isMinimumSize()
{
    QSize contentSize = KCalculator::contentsRect().size();
    QMargins contentMargins = KCalculator::contentsMargins();
    QSize actualSize(contentSize.width() + contentMargins.left() + contentMargins.right(),
                     contentSize.height() + contentMargins.top() + contentMargins.bottom());
    QSize minSize = KCalculator::minimumSize();
    return actualSize == minSize;
}

//------------------------------------------------------------------------------
// Name: forceResizeEvent
// Desc: Force a resize event with no size changes
//------------------------------------------------------------------------------
void KCalculator::forceResizeEvent()
{
    QApplication::postEvent(this, new QResizeEvent(size(), size()));
}

//------------------------------------------------------------------------------
// Name: setLeftPadLayoutActive
// Desc: Enable/disable whether leftPad affects the layout
//------------------------------------------------------------------------------
void KCalculator::setLeftPadLayoutActive(bool active)
{
    leftPad->setVisible(active);
}

//------------------------------------------------------------------------------
// Name: event
// Desc: catch application's palette and font change events
//------------------------------------------------------------------------------
bool KCalculator::event(QEvent *e)
{
    // setColors() restyles every key, which can bring us straight back here; without this the
    // first palette swap would recurse instead of repainting.
    static bool recoloring = false;

    switch (e->type()) {
    case QEvent::ApplicationFontChange:
        setBaseFont(KCalcSettings::buttonFont());
        setFonts();
        updateGeometry();
        break;
    case QEvent::ApplicationPaletteChange:
    case QEvent::PaletteChange:
        // Both, and PaletteChange is the one that matters. Measured: when the platform theme
        // swaps the palette shortly after startup, ApplicationPaletteChange is delivered
        // FIRST and palette() still returns the OLD colors at that point; PaletteChange
        // follows in the same millisecond, carrying the new one. Listening only to the
        // former -- as this did -- meant the keypad was recolored against a palette that no
        // longer existed, which is why querying the theme here used to give nonsense.
        if (!recoloring) {
            recoloring = true;
            setColors();
            recoloring = false;
        }
        break;
    case QEvent::WindowDeactivate:
        // From here on a Ctrl release goes to another window and keyReleaseEvent() never sees
        // it: without this the keys keep showing their shortcuts (KDE bug 531066).
        Q_EMIT switchShowAccels(false);
        break;
    default:
        break;
    }
    return KXmlGuiWindow::event(e);
}

//------------------------------------------------------------------------------
// Name: setPrecision
// Desc: set the precision of the calculations, from the one of the display
//------------------------------------------------------------------------------
void KCalculator::setPrecision()
{
    KNumber::setDefaultFloatPrecision(KCalcSettings::precision() + guardDigits);
    updateDisplay({});
}

//------------------------------------------------------------------------------
// Name: setAngle
// Desc: sets the angle mode
//------------------------------------------------------------------------------
void KCalculator::setAngle()
{
    if (QAbstractButton *const btn = m_angleChooseGroup->button(KCalcSettings::angleMode())) {
        btn->click();
        slotAngleSelected(btn, true);
    }
}

//------------------------------------------------------------------------------
// Name: setBase
// Desc: sets the numeric base
//------------------------------------------------------------------------------
void KCalculator::setBase()
{
    if (QAbstractButton *const button = m_baseChooseGroup->button(KCalcSettings::baseMode())) {
        button->setChecked(true);
    }
}

//------------------------------------------------------------------------------
// Name: eventFilter
// Desc: general event filter used to track events like drag/drop
//------------------------------------------------------------------------------
bool KCalculator::eventFilter(QObject *o, QEvent *e)
{
    switch (e->type()) {
    case QEvent::DragEnter: {
        auto *const ev = reinterpret_cast<QDragEnterEvent *>(e);
        ev->setAccepted(KColorMimeData::canDecode(ev->mimeData()));
        return true;
    }
    case QEvent::DragLeave: {
        return true;
    }
    case QEvent::Drop: {
        auto const calcButton = qobject_cast<KCalcButton *>(o);
        if (!calcButton) {
            return false;
        }

        auto *const ev = reinterpret_cast<QDropEvent *>(e);
        QColor c = KColorMimeData::fromMimeData(ev->mimeData());

        if (c.isValid()) {
            QString cn = c.name();
            QString sheet = QStringLiteral("background-color: %1");

            QList<QAbstractButton *> *list = nullptr;
            const int numBut = m_numButtonGroup->buttons().indexOf(calcButton);
            if (numBut != -1) {
                // Was it hex-button or normal digit??
                if (numBut < 10) {
                    for (int i = 0; i < 10; ++i) {
                        (m_numButtonGroup->buttons().at(i))->setStyleSheet(sheet.arg(cn));
                    }
                } else {
                    for (int i = 10; i < 16; ++i) {
                        (m_numButtonGroup->buttons().at(i))->setStyleSheet(sheet.arg(cn));
                    }
                }
                return true;
            } else if (m_functionButtonList.contains(calcButton)) {
                list = &m_functionButtonList;
            } else if (m_statButtonList.contains(calcButton)) {
                list = &m_statButtonList;
            } else if (m_memButtonList.contains(calcButton)) {
                list = &m_memButtonList;
            } else if (m_operationButtonList.contains(calcButton)) {
                list = &m_operationButtonList;
            } else {
                return false;
            }

            for (auto i : *list) {
                i->setStyleSheet(sheet.arg(cn));
            }
        }
        return true;
    }
    // FALL THROUGH
    default:
        return KXmlGuiWindow::eventFilter(o, e);
    }
}

//------------------------------------------------------------------------------
// Name: slotPaste
// Desc: paste a number from the clipboard
//------------------------------------------------------------------------------
void KCalculator::slotPaste()
{
    input_display->paste();
}

//------------------------------------------------------------------------------
// Name: showEvent
// Desc: the buttons are only really QWidget::isVisible() once the top-level window
//       itself has been mapped, which is after the constructor's setFonts() call
//       (and possibly after its one initial resizeEvent too) -- so without this,
//       button font scaling silently never applies until the user manually resizes
//------------------------------------------------------------------------------
void KCalculator::showEvent(QShowEvent *event)
{
    KXmlGuiWindow::showEvent(event);
    setFonts();
}

//------------------------------------------------------------------------------
// Name: resizeEvent
// Desc: resize window and make sure it's large enough for its content
//------------------------------------------------------------------------------
void KCalculator::resizeEvent(QResizeEvent *event)
{
    // Call the overridden resize event
    KXmlGuiWindow::resizeEvent(event);

    updateGeometry();

    // If the content size is now larger than the window size, resize window to fit
    QSize actualSize = KCalculator::size();
    QSize minSize = KCalculator::minimumSize();
    if (actualSize.width() < minSize.width() || actualSize.height() < minSize.height()) {
        KCalculator::resize(actualSize.expandedTo(minSize)); // the other dimension stays as it is
    }

    // Adjust button fonts
    setFonts();

    // Update mBitset max size
    if (mBitset->isVisible()) {
        mBitset->calculateMaxSize();
    }
}

////////////////////////////////////////////////////////////////
// Include the meta-object code for classes in this file
//

//------------------------------------------------------------------------------
// Name: main
// Desc: entry point of the application
//------------------------------------------------------------------------------
int main(int argc, char *argv[])
{
    /**
     * trigger initialization of proper icon theme
     */
#if KICONTHEMES_VERSION >= QT_VERSION_CHECK(6, 3, 0)
    KIconTheme::initTheme();
#endif

    QApplication app(argc, argv);

#if HAVE_STYLE_MANAGER
    /**
     * trigger initialization of proper application style
     */
    KStyleManager::initStyle();
#else
    /**
     * For Windows and macOS: use Breeze if available
     * Of all tested styles that works the best for us
     */
#if defined(Q_OS_MACOS) || defined(Q_OS_WIN)
    QApplication::setStyle(QStringLiteral("breeze"));
#endif
#endif

    KLocalizedString::setApplicationDomain(QByteArrayLiteral("kcalc"));

    KAboutData aboutData(QStringLiteral("smartkcalc"),
                         i18n("SmartKCalc"),
                         QStringLiteral(SMARTKCALC_VERSION_STRING),
                         i18n("Scientific Calculator (community fork of KDE's KCalc)"),
                         KAboutLicense::GPL,
                         i18n("Copyright © 2026, mirilindo (SmartKCalc fork: keypad layout and colors)\n"
                              "Copyright © 2008-2013, Evan Teran\n"
                              "Copyright © 2000-2026, The KDE Team\n"
                              "Copyright © 2003-2005, Klaus Niederkr"
                              "\xc3\xbc"
                              "ger\n"
                              "Copyright © 1996-2000, Bernd Johannes Wuebben"),
                         QString(),
                         QStringLiteral("https://github.com/mirilindo/smartkcalc"));
    aboutData.addLicense(KAboutLicense::GPL_V3);

    aboutData.addAuthor(i18n("mirilindo"),
                        i18n("SmartKCalc fork (keypad layout and colors)"),
                        QString(),
                        QStringLiteral("https://github.com/mirilindo/smartkcalc"));
    // Klaus Niederkrueger
    aboutData.addAuthor(i18n("Gabriel Barrantes"), i18n("Maintainer"), QStringLiteral("gabriel.barrantes.dev@outlook.com"));
    aboutData.addAuthor(i18n("Klaus Niederkr"
                             "\xc3\xbc"
                             "ger"),
                        QString(),
                        QStringLiteral("kniederk@math.uni-koeln.de"));
    aboutData.addAuthor(i18n("Bernd Johannes Wuebben"), QString(), QStringLiteral("wuebben@kde.org"));
    aboutData.addAuthor(i18n("Evan Teran"), QString(), QStringLiteral("eteran@alum.rit.edu"));
    aboutData.addAuthor(i18n("Espen Sand"), QString(), QStringLiteral("espen@kde.org"));
    aboutData.addAuthor(i18n("Chris Howells"), QString(), QStringLiteral("howells@kde.org"));
    aboutData.addAuthor(i18n("Aaron J. Seigo"), QString(), QStringLiteral("aseigo@olympusproject.org"));
    aboutData.addAuthor(i18n("Charles Samuels"), QString(), QStringLiteral("charles@altair.dhs.org"));
    // Rene Merou
    aboutData.addAuthor(i18n("Ren"
                             "\xc3\xa9"
                             " M"
                             "\xc3\xa9"
                             "rou"),
                        QString(),
                        QStringLiteral("ochominutosdearco@yahoo.es"));
    aboutData.addAuthor(i18n("Michel Marti"), QString(), QStringLiteral("mma@objectxp.com"));
    aboutData.addAuthor(i18n("David Johnson"), QString(), QStringLiteral("david@usermode.org"));
    aboutData.addAuthor(i18n("Niklas Freund"), QString(), QStringLiteral("nalquas.dev@gmail.com"));

    // 🔴 Without this the desktop file name is DERIVED, and derived wrong: KAboutData falls
    // back to the homepage's domain reversed plus the component name, which gave
    // "com.github.smartkcalc" -- measured as the window's app_id under KWin. No such .desktop
    // exists, so the window was tied to no application at all: no icon, no pinning, no
    // grouping in the task manager. Same family as the XMLGUI trap: renaming the app's
    // identity means renaming every key derived from it.
    aboutData.setDesktopFileName(QStringLiteral("io.github.mirilindo.smartkcalc"));

    KAboutData::setApplicationData(aboutData);
    KCrash::initialize();

    // The fork's OWN icon. Upstream asks the theme for "accessories-calculator", the generic
    // calculator icon -- which is precisely what made SmartKCalc indistinguishable from KCalc,
    // here in the title bar as it once did in the launcher. The theme lookup only succeeds once
    // installed, so the in-binary copies (kcalc.qrc) are the fallback.
    QIcon appIcon = QIcon::fromTheme(QStringLiteral("io.github.mirilindo.smartkcalc"));
    if (appIcon.isNull()) {
        for (const int size : {16, 22, 32, 48, 64, 128, 256}) {
            appIcon.addFile(QStringLiteral(":/icons/io.github.mirilindo.smartkcalc/%1.png").arg(size), QSize(size, size));
        }
    }
    QApplication::setWindowIcon(appIcon);

    QCommandLineParser parser;
    aboutData.setupCommandLine(&parser);
    parser.process(app);
    aboutData.processCommandLine(&parser);

    // KNumber only stores this; nothing in knumber/ reads it back today. Kept in sync with
    // the formatter's separator anyway, so the day something does read it, it is the right one.
    KNumber::setGroupSeparator(KCalcNumberFormatter::displayGroupSeparator());
    KNumber::setDecimalSeparator(QLocale().decimalPoint());

    auto *calc = new KCalculator(nullptr);

    calc->show();
    return QApplication::exec();
}

#include "moc_kcalc.cpp"
