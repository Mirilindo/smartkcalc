/*
    SPDX-FileCopyrightText: 2001-2013 Evan Teran <evan.teran@gmail.com>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include "knumber_operators.h"
#include <QString>

namespace detail
{
class KNumberBase;
}

class KNumber
{
private:
    friend bool operator==(const KNumber &lhs, const KNumber &rhs);
    friend bool operator!=(const KNumber &lhs, const KNumber &rhs);
    friend bool operator>=(const KNumber &lhs, const KNumber &rhs);
    friend bool operator<=(const KNumber &lhs, const KNumber &rhs);
    friend bool operator>(const KNumber &lhs, const KNumber &rhs);
    friend bool operator<(const KNumber &lhs, const KNumber &rhs);

public:
    enum Type {
        TypeError,
        TypeComplex,
        TypeInteger,
        TypeFloat,
        TypeFraction,
    };

    // useful constants
    static const KNumber Zero;
    static const KNumber One;
    static const KNumber NegOne;
    static const KNumber OneHundred;
    static const KNumber I;
    static const KNumber OneThousand;
    static const KNumber PosInfinity;
    static const KNumber NegInfinity;
    static const KNumber NaN;

    static KNumber Pi();
    static KNumber Euler();
    // As text, with a point, and as many digits as the precision needs.
    static QString piDigits();
    static QString eulerDigits();
    static QString goldenRatioDigits();

    // construction/destruction
    KNumber();
    explicit KNumber(const QString &s);

    explicit KNumber(qint32 value);
    explicit KNumber(qint64 value);
    explicit KNumber(quint32 value);
    explicit KNumber(quint64 value);

    KNumber(qint64 num, quint64 den);
    KNumber(quint64 num, quint64 den);

#ifdef HAVE_LONG_DOUBLE
    explicit KNumber(long double value);
    explicit KNumber(long double re, long double img);
#endif
    explicit KNumber(double value);
    explicit KNumber(double re, double img);

    KNumber(const KNumber &other);
    ~KNumber();

    Type type() const;

    // assignment
    KNumber &operator=(const KNumber &rhs);

    // basic math operators
    KNumber &operator+=(const KNumber &rhs);
    KNumber &operator-=(const KNumber &rhs);
    KNumber &operator*=(const KNumber &rhs);
    KNumber &operator/=(const KNumber &rhs);
    KNumber &operator%=(const KNumber &rhs);

    // bitwise operators
    KNumber &operator&=(const KNumber &rhs);
    KNumber &operator|=(const KNumber &rhs);
    KNumber &operator^=(const KNumber &rhs);
    KNumber &operator<<=(const KNumber &rhs);
    KNumber &operator>>=(const KNumber &rhs);

    // neg/cmp
    KNumber operator-() const;
    KNumber operator~() const;

    KNumber integerPart() const;
    KNumber realPart() const;
    KNumber imaginaryPart() const;

    QString toQString(int width = -1, int precision = -1) const;
    // The same, always as 5.75e+01. Zero and complex numbers do not change.
    QString toScientificQString(int width, int precision = -1) const;
    // Too large for all its digits (10 million at most): only the first ones are known, so that
    // neither its last ones nor its last bits mean anything.
    bool isHuge() const;
    // A number too large for the precision of the calculations: its last digits are not known, even
    // when it is an integer. exp(1001) has 435 digits, about 32 of them are right.
    bool isRounded() const;
    // The digits of *this % divisor are not known, because one of them is rounded.
    bool isRemainderLost(const KNumber &divisor) const;

    quint64 toUint64() const;
    qint64 toInt64() const;

private:
    QString round(const QString &s, int precision) const;

public:
    KNumber abs() const;
    KNumber cbrt() const;
    KNumber sqrt() const;
    KNumber pow(const KNumber &x) const;

    KNumber sin() const;
    KNumber cos() const;
    KNumber tan() const;
    KNumber asin() const;
    KNumber acos() const;
    KNumber atan() const;
    KNumber sinh() const;
    KNumber cosh() const;
    KNumber tanh() const;
    KNumber asinh() const;
    KNumber acosh() const;
    KNumber atanh() const;
    KNumber tgamma() const;

    KNumber factorial() const;

    KNumber log2() const;
    KNumber log10() const;
    KNumber ln() const;
    KNumber floor() const;
    KNumber ceil() const;
    KNumber exp2() const;
    KNumber exp10() const;
    KNumber exp() const;
    KNumber arg() const;
    KNumber conj() const;
    KNumber bin(const KNumber &x) const;

    static void setDefaultFloatPrecision(int precision);
    static void setSplitoffIntegerForFractionOutput(bool x);
    static void setDefaultFractionalInput(bool x);
    static void setDefaultFloatOutput(bool x);
    static void setGroupSeparator(const QString &ch);
    static void setDecimalSeparator(const QString &ch);

    static QString groupSeparator();
    static const QString decimalSeparator();

    void swap(KNumber &other);

private:
    void simplify();
    qint64 bits() const;
    void removeResidue(const KNumber &argument, const KNumber &derivative);
    void addOrSubtract(const KNumber &rhs, detail::KNumberBase *(detail::KNumberBase::*function)(detail::KNumberBase *));

    // The calculations have 20 digits more than the display, see KCalculator::setPrecision().
    static constexpr qint64 guardBits = 68;

    detail::KNumberBase *m_value;
    bool m_isRounded = false; // m_value comes from a rounded number, see isRounded()

    static void localizeDecimalSeparator(QString &knumber);

    static QString GroupSeparator;
    static QString DecimalSeparator;
};
