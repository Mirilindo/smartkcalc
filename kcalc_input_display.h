/*
    SPDX-FileCopyrightText: 2023 Gabriel Barrantes <gabriel.barrantes.dev@outlook.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include <QKeyEvent>
#include <QLineEdit>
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
    void regroupDigits();

private:
    bool m_overwrite;
    bool m_hardOverwrite;
    bool m_hasResult;
    int m_numberBase = 10;
    bool m_reformatting = false;
    QString m_expression; // drawn in place of the text, see showExpression()
};
