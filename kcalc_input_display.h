/*
    SPDX-FileCopyrightText: 2023 Gabriel Barrantes <gabriel.barrantes.dev@outlook.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include "kcalc_exact_number.h"

#include <QKeyEvent>
#include <QLineEdit>
#include <QList>
#include <QString>

class KCalcInputDisplay : public QLineEdit
{
    Q_OBJECT

public:
    explicit KCalcInputDisplay(QWidget *parent = nullptr);
    ~KCalcInputDisplay() override;

    // Which value put in the line by insertExactNumber() needs parentheses, for what comes next to
    // apply to the whole of it.
    enum class Group {
        Nothing,
        Complex, // before × for example: (1+2i)×3, but -3×4
        Signed, // a negative one too: (-3)²
        Term, // and the one this term starts with: (-3)×4 mod 5
    };

    void insertToken(const QString &token, Group group = Group::Nothing);
    void insertExponent();
    bool hasUnfinishedExponent() const;
    bool toggleNextSign();
    void insertTokenNumeric(const QString &token);
    void insertTokenFunction(const QString &token);
    void insertExactNumber(const QString &number, const KNumber &value);
    QList<KCalcExactNumber> exactNumbers() const;
    void setNumberBase(int base);
    void showExpression(const QString &expression);
    QString shownExpression() const;

public Q_SLOTS:
    void reset(bool clearRedoUndo = false);
    void setHasResult();
    void slotSetOverwrite();
    void slotSetHardOverwrite();
    void slotClearOverwrite();
    void clearHasResult();
    void undoCalculation();
    void redoCalculation();

Q_SIGNALS:
    void equalTyped();
    void typed(); // straight into the line, not through a key of the calculator

protected:
    void keyPressEvent(QKeyEvent *event) override;
    void focusInEvent(QFocusEvent *e) override;
    void paintEvent(QPaintEvent *e) override;

private Q_SLOTS:
    void trackExactNumbers();
    void regroupDigits();

private:
    QString groupedText() const;
    void groupValues(Group group);
    bool isMultiplied(int end) const;

    bool m_overwrite;
    bool m_hardOverwrite;
    bool m_hasResult;
    int m_numberBase = 10;
    bool m_reformatting = false;
    QStringList m_undoneTexts; // what each undo left, for redo to go back to it
    QList<KCalcExactNumber> m_exactNumbers;
    QString m_trackedText; // what their positions refer to: the text, without the digit grouping
    QString m_insertedNumber; // only while insertExactNumber() is at work
    KNumber m_insertedValue;
    struct Value {
        int start;
        QString line; // up to the end of the value, which is forgotten if this changes
        bool isComplex;
    };
    QList<Value> m_values;
    QString m_signLine; // up to the "-" of the sign key, see toggleNextSign()
    QString m_exponentLine; // up to the "e" of the exponent key, see insertExponent()
    QString m_expression; // drawn in place of the text, see showExpression()
};
