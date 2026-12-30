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

    void insertToken(const QString &token);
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
    void typed(); // straight into the line, not through a key of the calculator

protected:
    void keyPressEvent(QKeyEvent *event) override;
    void focusInEvent(QFocusEvent *e) override;
    void paintEvent(QPaintEvent *e) override;

private Q_SLOTS:
    void trackExactNumbers();
    void regroupDigits();

private:
    bool m_overwrite;
    bool m_hardOverwrite;
    bool m_hasResult;
    int m_numberBase = 10;
    bool m_reformatting = false;
    QList<KCalcExactNumber> m_exactNumbers;
    QString m_trackedText; // what their positions refer to: the text, without the digit grouping
    QString m_insertedNumber; // only while insertExactNumber() is at work
    KNumber m_insertedValue;
    QString m_expression; // drawn in place of the text, see showExpression()
};
