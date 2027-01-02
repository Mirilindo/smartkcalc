/*
    SPDX-FileCopyrightText: 2001-2013 Evan Teran <evan.teran@gmail.com>

    SPDX-License-Identifier: GPL-2.0-or-later
*/
// clang-format off
#include "config-knumber.h"
// clang-format on
#include "knumber.h"
#include "knumber_base.h"
#include "knumber_complex.h"
#include "knumber_error.h"
#include "knumber_float.h"
#include "knumber_fraction.h"
#include "knumber_integer.h"
#include <QRegularExpression>
#include <QStringList>
#include <cmath>

QString KNumber::GroupSeparator = QStringLiteral(",");
QString KNumber::DecimalSeparator = QStringLiteral(".");

const KNumber KNumber::Zero(QStringLiteral("0"));
const KNumber KNumber::One(QStringLiteral("1"));
const KNumber KNumber::NegOne(QStringLiteral("-1"));
const KNumber KNumber::OneHundred(QStringLiteral("100"));
const KNumber KNumber::I(QStringLiteral("i"));
const KNumber KNumber::OneThousand(QStringLiteral("1000"));
const KNumber KNumber::PosInfinity(QStringLiteral("inf"));
const KNumber KNumber::NegInfinity(QStringLiteral("-inf"));
const KNumber KNumber::NaN(QStringLiteral("nan"));

namespace
{
namespace impl
{
void increment(QString &str, int position)
{
    for (int i = position; i >= 0; i--) {
        const char last_char = str[i].toLatin1();
        switch (last_char) {
        case '0':
            str[i] = QLatin1Char('1');
            break;
        case '1':
            str[i] = QLatin1Char('2');
            break;
        case '2':
            str[i] = QLatin1Char('3');
            break;
        case '3':
            str[i] = QLatin1Char('4');
            break;
        case '4':
            str[i] = QLatin1Char('5');
            break;
        case '5':
            str[i] = QLatin1Char('6');
            break;
        case '6':
            str[i] = QLatin1Char('7');
            break;
        case '7':
            str[i] = QLatin1Char('8');
            break;
        case '8':
            str[i] = QLatin1Char('9');
            break;
        case '9':
            str[i] = QLatin1Char('0');
            if (i == 0) {
                str.prepend(QLatin1Char('1'));
            }
            continue;
        default:
            continue;
        }
        break;
    }
}

QString exponent(qint64 value)
{
    return QStringLiteral("e%1%2").arg(QLatin1Char(value < 0 ? '-' : '+')).arg(qAbs(value), 2, 10, QLatin1Char('0'));
}

void round(QString &str, int precision, const QString &decimalSeparator)
{
    int decimalSymbolPos = str.indexOf(decimalSeparator);
    if (decimalSymbolPos == -1) {
        if (precision == 0) {
            return;
        } else {
            str.append(decimalSeparator);
            str.append(QString().fill(QLatin1Char('0'), precision));
            return;
        }
    } else {
        int desiredLength = decimalSymbolPos + precision + 1;
        int extraZeroNeeded = desiredLength - str.length();

        if (extraZeroNeeded == 0) {
            return;
        } else if (extraZeroNeeded > 0) {
            str.append(QString().fill(QLatin1Char('0'), extraZeroNeeded));
        } else {
            // decide whether to round up or down based on the digit after desired length
            if (str.at(desiredLength).toLatin1() >= '5') {
                increment(str, desiredLength - 1);
            }
            decimalSymbolPos = str.indexOf(decimalSeparator);
            str.truncate(precision > 0 ? decimalSymbolPos + precision + 1 : decimalSymbolPos);
        }
    }
}
}
}

QString KNumber::round(const QString &s, int precision) const
{
    QString tmp = s;

    const QRegularExpression rx(QString(QLatin1String(R"(^[+-]?\d+(%1\d+)*(e[+-]?\d+)?$)")).arg(QRegularExpression::escape(DecimalSeparator)));

    if (precision < 0 || !rx.match(tmp).hasMatch()) {
        return s;
    }

    // Skip the sign (for now)
    const bool neg = (tmp[0] == QLatin1Char('-'));
    if (neg || tmp[0] == QLatin1Char('+')) {
        tmp.remove(0, 1);
    }

    // Split off exponential part (including 'e'-symbol)
    QString mantString = tmp.section(QLatin1Char('e'), 0, 0, QString::SectionCaseInsensitiveSeps);
    QString expString = tmp.section(QLatin1Char('e'), 1, 1, QString::SectionCaseInsensitiveSeps | QString::SectionIncludeLeadingSep);

    if (expString.length() == 1) {
        expString.clear();
    }

    impl::round(mantString, precision, KNumber::decimalSeparator());

    // 9.999e+20 is 1.00e+21, not 10.00e+20
    if (!expString.isEmpty() && mantString.startsWith(QLatin1String("10"))) {
        mantString.remove(1, 1);
        expString = impl::exponent(QStringView(expString).mid(1).toLongLong() + 1);
    }

    if (neg) {
        mantString.prepend(QLatin1Char('-'));
    }

    return mantString + expString;
}

void KNumber::setGroupSeparator(const QString &ch)
{
    GroupSeparator = ch;
}

void KNumber::setDecimalSeparator(const QString &ch)
{
    DecimalSeparator = ch;
}

QString KNumber::groupSeparator()
{
    return GroupSeparator;
}

const QString KNumber::decimalSeparator()
{
    return DecimalSeparator;
}

void KNumber::setDefaultFloatPrecision(int precision)
{
    // Need to transform decimal digits into binary digits
    const auto bin_prec = static_cast<unsigned long int>(::ceil(precision * M_LN10 / M_LN2) + 1);
    // The default range ends at 10^323 million, 9^9^9 has 370 million digits.
    mpfr_set_emax(mpfr_exp_t(1) << 40);
    mpfr_set_emin(-(mpfr_exp_t(1) << 40));
    mpfr_set_default_prec(static_cast<mpfr_prec_t>(bin_prec));
}

void KNumber::setSplitoffIntegerForFractionOutput(bool x)
{
    detail::KNumberFraction::setSplitOffIntegerForFractionOutput(x);
}

void KNumber::setDefaultFractionalInput(bool x)
{
    detail::KNumberFraction::setDefaultFractionalInput(x);
}

void KNumber::setDefaultFloatOutput(bool x)
{
    detail::KNumberFraction::setDefaultFractionalOutput(!x);
}

// 230 digits are written below: up to 200 are displayed, and the calculations have 20 more. They are
// cut a little after the ones the precision can hold, as the others would only slow down the
// calculations that keep a fraction exact.
static QString usefulDigits(const char *digits)
{
    const auto needed = static_cast<int>(::ceil(static_cast<double>(mpfr_get_default_prec()) * M_LN2 / M_LN10)) + 10;
    return QString::fromLatin1(digits).left(needed + 1); // and the point
}

QString KNumber::piDigits()
{
    return usefulDigits(
        "3.14159265358979323846264338327950288419716939937510582097494459230781640628620899862803482534211706"
        "7982148086513282306647093844609550582231725359408128481117450284102701938521105559644622948954930381"
        "9644288109756659334461284756482");
}

QString KNumber::eulerDigits()
{
    return usefulDigits(
        "2.71828182845904523536028747135266249775724709369995957496696762772407663035354759457138217852516642"
        "7427466391932003059921817413596629043572900334295260595630738132328627943490763233829880753195251019"
        "0115738341879307021540891499348");
}

QString KNumber::goldenRatioDigits()
{
    return usefulDigits(
        "1.61803398874989484820458683436563811772030917980576286213544862270526046281890244970720720418939113"
        "7484754088075386891752126633862223536931793180060766726354433389086595939582905638322661319928290267"
        "8806752087668925017116962070322");
}

KNumber KNumber::Pi()
{
    QString s = piDigits();
    s.replace(QLatin1Char('.'), DecimalSeparator);
    return KNumber(s);
}

KNumber KNumber::Euler()
{
    QString s = eulerDigits();
    s.replace(QLatin1Char('.'), DecimalSeparator);
    return KNumber(s);
}

KNumber::KNumber()
    : m_value(new detail::KNumberInteger(0))
{
}

KNumber::KNumber(const QString &s)
    : m_value(nullptr)
{
    static const QRegularExpression specialRegex(QLatin1String("^(inf|-inf|complexInf|nan)$"));
    // const QRegularExpression integerRegex(QLatin1String("^[+-]?\\d+$"));
    static const QRegularExpression integerRegex(QLatin1String("^[+-]?\\[1-9]d+$"));
    static const QRegularExpression binaryIntegerRegex(QLatin1String("^0b[0-1]{1,64}$"));
    static const QRegularExpression octalIntegerRegex(QLatin1String("^0[01]?[0-7]{1,21}$"));
    static const QRegularExpression hexIntegerRegex(QLatin1String("^0x[0-9A-Fa-f]{1,16}$"));
    static const QRegularExpression fractionRegex(QLatin1String("^[+-]?\\d+/\\d+$"));

    const QString floatPattern = QString(QLatin1String("(([+-]?\\d*)(%1\\d*)?([eE]([+-]?\\d+))?)")).arg(QRegularExpression::escape(DecimalSeparator));
    const QRegularExpression floatRegex(QStringLiteral("^") + floatPattern + QStringLiteral("$"));

    static const QRegularExpression imaginaryUnitRegex(QLatin1String("^i$"));
    const QRegularExpression complexRegex(QStringLiteral("^") + floatPattern + floatPattern + QStringLiteral("i$"));
    const QRegularExpression complexPolarRegex(QStringLiteral("^") + floatPattern + QStringLiteral("∠") + floatPattern + QStringLiteral("$"));

    if (specialRegex.match(s).hasMatch()) {
        m_value = new detail::KNumberError(s);
    } else if (integerRegex.match(s).hasMatch()) {
        m_value = new detail::KNumberInteger(s);
    } else if (fractionRegex.match(s).hasMatch()) {
        m_value = new detail::KNumberFraction(s);
        simplify();
    } else if (hexIntegerRegex.match(s).hasMatch() || octalIntegerRegex.match(s).hasMatch() || binaryIntegerRegex.match(s).hasMatch()) {
        m_value = new detail::KNumberInteger(s.toULongLong(nullptr, 0));
    } else if (imaginaryUnitRegex.match(s).hasMatch()) {
        QString imaginaryUnit(QStringLiteral("(0 1)"));
        m_value = new detail::KNumberComplex(imaginaryUnit);
    } else if (const auto match = floatRegex.match(s); match.hasMatch()) {
        bool isExponentSmall = true;
        const int e_val = match.captured(5).isEmpty() ? 0 : match.captured(5).toInt(&isExponentSmall);
        isExponentSmall = isExponentSmall && ::abs(e_val) <= detail::KNumberFloat::largestIntegerBits * M_LN2 / M_LN10;
        // A fraction has all its digits: the zeros of 1e99999999 would take seconds to write.
        if (detail::KNumberFraction::defaultFractionalInput && isExponentSmall) {
            const QString ipart = match.captured(2);
            const QString fpart = match.captured(3);

            QString num = ipart + fpart.mid(1);
            QString den = QLatin1String("1") + QString(fpart.size() - 1, QLatin1Char('0'));

            if (e_val < 0) {
                den = den + QString(::abs(e_val), QLatin1Char('0'));
            } else if (e_val > 0) {
                num = num + QString(::abs(e_val), QLatin1Char('0'));
            }

            m_value = new detail::KNumberFraction(QStringLiteral("%1/%2").arg(num, den));
            simplify();
            return;
        }

        // we need to normalize the decimal separator to US style because that's
        // the only type that the GMP function accept
        QString new_s = s;
        new_s.replace(DecimalSeparator, QLatin1String("."));

        auto const f = new detail::KNumberFloat(new_s);
        m_value = f;
        if (mpfr_inf_p(f->m_mpfr)) {
            m_value = new detail::KNumberError(f->sign() > 0 ? detail::KNumberError::PositiveInfinity : detail::KNumberError::NegativeInfinity);
            delete f;
        }
        simplify();
    } else if (const auto match = complexRegex.match(s); match.hasMatch()) {
        // s is assumed as a+bi with and b valid floating point
        // strings according to the mpfr specification
        // mpc needs the numbers as "(a b)"
        QString realPart = match.captured(1);
        if (realPart.isEmpty()) {
            realPart = QStringLiteral("0");
        }
        QString imaginaryPart = match.captured(6);
        if (imaginaryPart.isEmpty()) {
            imaginaryPart = realPart;
            realPart = QStringLiteral("0");
        }
        if (imaginaryPart == QStringLiteral("+") || imaginaryPart == QStringLiteral("-")) {
            imaginaryPart += QStringLiteral("1");
        }
        QString sFormatted = QStringLiteral("(") + realPart + QStringLiteral(" ") + imaginaryPart + QStringLiteral(")");
        sFormatted = sFormatted.replace(DecimalSeparator, QLatin1String("."));

        m_value = new detail::KNumberComplex(sFormatted);
    } else if (const auto match = complexPolarRegex.match(s); match.hasMatch()) {
        QString modulo = match.captured(1);
        if (modulo.isEmpty()) {
            modulo = QStringLiteral("1");
        }
        QString arg = match.captured(6);
        if (arg.isEmpty()) {
            arg = QStringLiteral("0");
        }
        modulo = modulo.replace(DecimalSeparator, QLatin1String("."));
        arg = arg.replace(DecimalSeparator, QLatin1String("."));
        m_value = new detail::KNumberComplex(modulo, arg);
    } else {
        m_value = new detail::KNumberError(detail::KNumberError::Undefined);
    }
}

KNumber::KNumber(qint32 value)
    : m_value(new detail::KNumberInteger(value))
{
}

KNumber::KNumber(qint64 value)
    : m_value(new detail::KNumberInteger(value))
{
}

KNumber::KNumber(quint32 value)
    : m_value(new detail::KNumberInteger(value))
{
}

KNumber::KNumber(quint64 value)
    : m_value(new detail::KNumberInteger(value))
{
}

KNumber::KNumber(qint64 num, quint64 den)
    : m_value(new detail::KNumberFraction(num, den))
{
}

KNumber::KNumber(quint64 num, quint64 den)
    : m_value(new detail::KNumberFraction(num, den))
{
}

#ifdef HAVE_LONG_DOUBLE
KNumber::KNumber(long double value)
    : m_value(new detail::KNumberFloat(value))
{
    simplify();
}

KNumber::KNumber(long double re, long double img)
    : m_value(new detail::KNumberComplex(re, img))
{
    simplify();
}
#endif

KNumber::KNumber(double value)
    : m_value(new detail::KNumberFloat(value))
{
    simplify();
}

KNumber::KNumber(double re, double img)
    : m_value(new detail::KNumberComplex(re, img))
{
    simplify();
}

KNumber::KNumber(const KNumber &other)
    : m_value(nullptr)
    , m_isRounded(other.m_isRounded)
{
    if (&other != this) {
        m_value = other.m_value->clone();
    }
}

KNumber::~KNumber()
{
    delete m_value;
}

KNumber::Type KNumber::type() const
{
    if (dynamic_cast<detail::KNumberInteger *>(m_value)) {
        return TypeInteger;
    } else if (dynamic_cast<detail::KNumberFloat *>(m_value)) {
        return TypeFloat;
    } else if (dynamic_cast<detail::KNumberFraction *>(m_value)) {
        return TypeFraction;
    } else if (dynamic_cast<detail::KNumberComplex *>(m_value)) {
        return TypeComplex;
    } else if (dynamic_cast<detail::KNumberError *>(m_value)) {
        return TypeError;
    } else {
        Q_ASSERT(0);
        return TypeError;
    }
}

KNumber &KNumber::operator=(const KNumber &rhs)
{
    KNumber(rhs).swap(*this);
    return *this;
}

void KNumber::swap(KNumber &other)
{
    qSwap(m_value, other.m_value);
    qSwap(m_isRounded, other.m_isRounded);
}

KNumber KNumber::integerPart() const
{
    KNumber x(*this);

    if (isHuge()) {
        return x; // nothing after the point at this size
    }

    if (auto const p = dynamic_cast<detail::KNumberInteger *>(m_value)) {
        // NO-OP
        Q_UNUSED(p);
    } else if (auto const p = dynamic_cast<detail::KNumberFloat *>(m_value)) {
        detail::KNumberBase *v = new detail::KNumberInteger(p);
        qSwap(v, x.m_value);
        delete v;
    } else if (auto const p = dynamic_cast<detail::KNumberFraction *>(m_value)) {
        detail::KNumberBase *v = new detail::KNumberInteger(p);
        qSwap(v, x.m_value);
        delete v;
    } else if (auto const p = dynamic_cast<detail::KNumberComplex *>(m_value)) {
        detail::KNumberBase *v = new detail::KNumberInteger(p);
        qSwap(v, x.m_value);
        delete v;
    } else if (auto const p = dynamic_cast<detail::KNumberError *>(m_value)) {
        // NO-OP
        Q_UNUSED(p);
    } else {
        Q_ASSERT(0);
    }

    return x;
}

KNumber KNumber::realPart() const
{
    KNumber r(*this);
    r.m_value = r.m_value->realPart();
    r.simplify();
    return r;
}

KNumber KNumber::imaginaryPart() const
{
    KNumber i(*this);
    i.m_value = i.m_value->imaginaryPart();
    i.simplify();
    return i;
}

void KNumber::simplify()
{
    // Close to the limit of the precision, a rounded number can look like an integer.
    const bool isCloseToLimit = (type() == TypeFloat || type() == TypeComplex) && bits() > mpfr_get_default_prec() - 20;
    m_isRounded = isCloseToLimit || (m_isRounded && bits() > guardBits);

    if (m_value->isInteger()) {
        if (auto const p = dynamic_cast<detail::KNumberInteger *>(m_value)) {
            // NO-OP
            Q_UNUSED(p);
        } else if (auto const p = dynamic_cast<detail::KNumberComplex *>(m_value)) {
            detail::KNumberBase *v = new detail::KNumberInteger(p);
            qSwap(v, m_value);
            delete v;
        } else if (auto const p = dynamic_cast<detail::KNumberFloat *>(m_value)) {
            detail::KNumberBase *v = new detail::KNumberInteger(p);
            qSwap(v, m_value);
            delete v;
        } else if (auto const p = dynamic_cast<detail::KNumberFraction *>(m_value)) {
            detail::KNumberBase *v = new detail::KNumberInteger(p);
            qSwap(v, m_value);
            delete v;
        } else if (auto const p = dynamic_cast<detail::KNumberError *>(m_value)) {
            // NO-OP
            Q_UNUSED(p);
        } else {
            Q_ASSERT(0);
        }
    } else if (m_value->isReal()) {
        if (auto const p = dynamic_cast<detail::KNumberComplex *>(m_value)) {
            detail::KNumberBase *v = new detail::KNumberFloat(p);
            qSwap(v, m_value);
            delete v;
        }
    }
}

// How many bits at the end of a rounded number can be wrong after a few calculations.
static constexpr qint64 lastBits = 10;

// The cube root of 5 is rounded, so its cube minus 5 is not 0 but what the rounding took away. A
// result that is not clearly larger than the error of the two numbers has hardly any right digit: it
// is 0.
void KNumber::addOrSubtract(const KNumber &rhs, detail::KNumberBase *(detail::KNumberBase::*function)(detail::KNumberBase *))
{
    const bool hasTwoNumbers = !m_value->isZero() && !rhs.m_value->isZero() && type() != TypeComplex && rhs.type() != TypeComplex;
    const qint64 error = qMax(bits(), rhs.bits()) - (mpfr_get_default_prec() - lastBits);

    m_isRounded |= rhs.m_isRounded;
    m_value = (m_value->*function)(rhs.m_value);
    simplify();

    if (hasTwoNumbers && type() == TypeFloat && bits() < error) {
        const bool isRounded = m_isRounded;
        *this = Zero;
        m_isRounded = isRounded;
    }
}

KNumber &KNumber::operator+=(const KNumber &rhs)
{
    addOrSubtract(rhs, &detail::KNumberBase::add);
    return *this;
}

KNumber &KNumber::operator-=(const KNumber &rhs)
{
    addOrSubtract(rhs, &detail::KNumberBase::sub);
    return *this;
}

KNumber &KNumber::operator*=(const KNumber &rhs)
{
    m_isRounded |= rhs.m_isRounded;
    m_value = m_value->mul(rhs.m_value);
    simplify();
    return *this;
}

KNumber &KNumber::operator/=(const KNumber &rhs)
{
    // Fix for bug #330577, x/0  is undefined, not infinity
    // Also indirectly fixes bug #329897, tan(90) is undefined, not infinity
    if (rhs == Zero) {
        *this = NaN;
        return *this;
    }

    m_isRounded |= rhs.m_isRounded;
    m_value = m_value->div(rhs.m_value);
    simplify();
    return *this;
}

KNumber &KNumber::operator%=(const KNumber &rhs)
{
    if (isRemainderLost(rhs)) {
        *this = NaN;
        return *this;
    }

    m_isRounded |= rhs.m_isRounded;
    m_value = m_value->mod(rhs.m_value);
    simplify();
    return *this;
}

KNumber &KNumber::operator&=(const KNumber &rhs)
{
    if (isRounded() || rhs.isRounded()) {
        *this = NaN;
        return *this;
    }
    m_value = m_value->bitwiseAnd(rhs.m_value);
    return *this;
}

KNumber &KNumber::operator|=(const KNumber &rhs)
{
    if (isRounded() || rhs.isRounded()) {
        *this = NaN;
        return *this;
    }
    m_value = m_value->bitwiseOr(rhs.m_value);
    return *this;
}

KNumber &KNumber::operator^=(const KNumber &rhs)
{
    if (isRounded() || rhs.isRounded()) {
        *this = NaN;
        return *this;
    }
    m_value = m_value->bitwiseXor(rhs.m_value);
    return *this;
}

KNumber &KNumber::operator<<=(const KNumber &rhs)
{
    if (isRounded() || rhs.isRounded()) {
        *this = NaN;
        return *this;
    }
    m_value = m_value->bitwiseShift(rhs.m_value);
    return *this;
}

KNumber &KNumber::operator>>=(const KNumber &rhs)
{
    const KNumber rhs_neg(-rhs);
    if (isRounded() || rhs.isRounded()) {
        *this = NaN;
        return *this;
    }
    m_value = m_value->bitwiseShift(rhs_neg.m_value);
    return *this;
}

KNumber KNumber::operator-() const
{
    KNumber x(*this);
    x.m_value = x.m_value->neg();
    return x;
}

KNumber KNumber::operator~() const
{
    KNumber x(*this);
    x.m_value = x.m_value->cmp();
    return x;
}

QString KNumber::toQString(int width, int precision) const
{
    if (m_value->isZero()) {
        return QStringLiteral("0");
    }

    QString s;

    if (auto const p = dynamic_cast<detail::KNumberInteger *>(m_value)) {
        if (width > 0) {
            s = detail::KNumberFloat::toString(detail::KNumberFraction(p).m_mpq, width);
        } else {
            s = m_value->toString(width);
        }
    } else if (dynamic_cast<detail::KNumberFloat *>(m_value)) {
        if (width > 0) {
            s = m_value->toString(width);
        } else {
            s = m_value->toString(3 * mpf_get_default_prec() / 10);
        }
        localizeDecimalSeparator(s);
    } else if (dynamic_cast<detail::KNumberFraction *>(m_value)) {
        s = m_value->toString(width);
        localizeDecimalSeparator(s);
    } else if (dynamic_cast<detail::KNumberComplex *>(m_value)) {
        QString sRe = this->realPart().toQString(width, precision);
        QString sIm = this->imaginaryPart().toQString(width, precision);

        if (sRe == QStringLiteral("0")) {
            sRe.clear();
            if (sIm == QStringLiteral("1")) {
                sIm.clear();
            } else if (sIm == QStringLiteral("-1")) {
                sIm = QStringLiteral("-");
            }
        } else {
            if (sIm.at(0) != QStringLiteral("-")) {
                sIm = QStringLiteral("+") + sIm;
            }

            if (sIm == QStringLiteral("+1")) {
                sIm = QStringLiteral("+");
            }

            if (sIm == QStringLiteral("-1")) {
                sIm = QStringLiteral("-");
            }
        }

        return sRe + sIm + QStringLiteral("i");
    } else {
        return m_value->toString(width);
    }

    // now do some rounding to make sure things are displayed reasonably
    if (precision >= 0) {
        if (width > 0) {
            // Rounding to the width first would change the decimals: 123456789013.00 for 123456789012.555
            const int moreDigits = 10;
            const QString rounded = round(toQString(width + moreDigits), precision);
            const QString integer = rounded.section(DecimalSeparator, 0, 0);
            if (integer.length() - integer.count(QLatin1Char('-')) <= width) {
                return rounded;
            }
        }
        return round(s, precision);
    } else {
        return s;
    }
}

QString KNumber::toScientificQString(int width, int precision) const
{
    const QString number = toQString(width);
    const bool isNegative = number.startsWith(QLatin1Char('-'));
    QString digits = number.mid(isNegative ? 1 : 0);

    int point = digits.indexOf(DecimalSeparator);
    if (point < 0) {
        point = digits.length();
    } else {
        digits.remove(point, DecimalSeparator.length());
    }

    static const QRegularExpression significantDigits(QStringLiteral("^0*([1-9]\\d*?)0*$"));
    const QRegularExpressionMatch match = significantDigits.match(digits);
    if (!match.hasMatch()) { // zero, complex, infinite or already 1e+20
        return toQString(width, precision);
    }

    QString result = match.captured(1);
    if (result.length() > 1) {
        result.insert(1, DecimalSeparator);
    }
    if (isNegative) {
        result.prepend(QLatin1Char('-'));
    }
    return round(result + impl::exponent(point - match.capturedStart(1) - 1), precision);
}

void KNumber::localizeDecimalSeparator(QString &knumber)
{
    knumber.replace(QLatin1Char('.'), KNumber::DecimalSeparator);
}

bool KNumber::isHuge() const
{
    if (auto const p = dynamic_cast<detail::KNumberComplex *>(m_value)) {
        return detail::KNumberFloat::isHuge(mpc_realref(p->m_mpc));
    }
    auto const p = dynamic_cast<detail::KNumberFloat *>(m_value);
    return p && p->isHuge();
}

bool KNumber::isRounded() const
{
    return m_isRounded || isHuge();
}

bool KNumber::isRemainderLost(const KNumber &divisor) const
{
    // The rounding of either number is multiplied by the quotient.
    const bool isExact = !isRounded() && !divisor.isRounded() && type() != TypeFloat && divisor.type() != TypeFloat;
    return !isExact && !divisor.m_value->isZero() && bits() - divisor.bits() > guardBits;
}

// The size of the integer part, 0 or less below 1.
qint64 KNumber::bits() const
{
    if (m_value->isZero()) {
        return 0;
    } else if (auto const p = dynamic_cast<detail::KNumberInteger *>(m_value)) {
        return static_cast<qint64>(mpz_sizeinbase(p->m_mpz, 2));
    } else if (auto const p = dynamic_cast<detail::KNumberFraction *>(m_value)) {
        return static_cast<qint64>(mpz_sizeinbase(mpq_numref(p->m_mpq), 2)) - static_cast<qint64>(mpz_sizeinbase(mpq_denref(p->m_mpq), 2));
    } else if (auto const p = dynamic_cast<detail::KNumberFloat *>(m_value)) {
        return mpfr_get_exp(p->m_mpfr);
    } else if (auto const p = dynamic_cast<detail::KNumberComplex *>(m_value)) {
        return mpfr_regular_p(mpc_realref(p->m_mpc)) ? mpfr_get_exp(mpc_realref(p->m_mpc)) : 0;
    }
    return 0;
}

quint64 KNumber::toUint64() const
{
    return m_value->toUint64();
}

qint64 KNumber::toInt64() const
{
    return m_value->toInt64();
}

KNumber KNumber::abs() const
{
    KNumber z(*this);
    z.m_value = z.m_value->abs();
    z.simplify();
    return z;
}

KNumber KNumber::cbrt() const
{
    KNumber z(*this);
    z.m_value = z.m_value->cbrt();
    z.simplify();
    return z;
}

KNumber KNumber::sqrt() const
{
    KNumber z(*this);
    z.m_value = z.m_value->sqrt();
    z.simplify();
    return z;
}

KNumber KNumber::pow(const KNumber &x) const
{
    if (*this == Zero && x <= Zero) {
        return NaN;
    }

    // if the LHS is a special then we can use this function
    // no matter what, cause the result is a special too
    if (!dynamic_cast<detail::KNumberError *>(m_value)) {
        // number much bigger than this tend to crash GMP with
        // an abort
        if (x.abs() > KNumber(QStringLiteral("1000000000")) && x.type() != TypeError) {
            // These never grow. Above 64 bits, the rounding of a 1 that is not exactly 1 would count.
            if (x.bits() < 64 && x.type() != TypeComplex) {
                if (*this == Zero || *this == One) {
                    return *this;
                }
                if (*this == NegOne && x.type() == TypeInteger) {
                    return x % KNumber(2) == Zero ? One : NegOne;
                }
            }
            return PosInfinity;
        }
    }

    KNumber z(*this);
    z.m_value = z.m_value->pow(x.m_value);
    z.simplify();
    if (auto const p = dynamic_cast<detail::KNumberFloat *>(z.m_value); p && mpfr_inf_p(p->m_mpfr)) {
        return p->sign() > 0 ? PosInfinity : NegInfinity; // too large even for a rounded number
    }
    if (x.type() == TypeComplex) {
        z.removeResidue(x, ln() * z);
    }
    return z;
}

// Pi is rounded, so its sine is not 0 but what the rounding took away, and the same goes for
// everything calculated from it, like the imaginary part of exp(iπ). A part of the result that is
// not clearly larger than the error of the argument, times the derivative, has no right digit: it
// is 0. The sizes are in bits.
void KNumber::removeResidue(const KNumber &argument, const KNumber &derivative)
{
    if (argument.type() == TypeInteger || (type() != TypeFloat && type() != TypeComplex)) {
        return;
    }
    const auto size = [](const KNumber &part) {
        return part.m_value->isZero() ? -(qint64(1) << 60) : part.bits();
    };
    const qint64 accuracy = mpfr_get_default_prec() - lastBits;
    const qint64 re = size(argument.realPart()) - accuracy;
    const qint64 im = size(argument.imaginaryPart()) - accuracy;
    const qint64 derivativeRe = size(derivative.realPart());
    const qint64 derivativeIm = size(derivative.imaginaryPart());
    const qint64 errorRe = qMax(derivativeRe + re, derivativeIm + im);
    const qint64 errorIm = qMax(derivativeIm + re, derivativeRe + im);

    if (auto const p = dynamic_cast<detail::KNumberComplex *>(m_value)) {
        if (size(realPart()) < errorRe) {
            mpfr_set_zero(mpc_realref(p->m_mpc), 1);
        }
        if (size(imaginaryPart()) < errorIm) {
            mpfr_set_zero(mpc_imagref(p->m_mpc), 1);
        }
        simplify();
    } else if (size(*this) < errorRe) {
        *this = Zero;
    }
}

KNumber KNumber::sin() const
{
    KNumber z(*this);
    z.m_value = z.m_value->sin();
    z.simplify();
    KNumber derivative(*this);
    derivative.m_value = derivative.m_value->cos();
    z.removeResidue(*this, derivative);
    return z;
}

KNumber KNumber::cos() const
{
    KNumber z(*this);
    z.m_value = z.m_value->cos();
    z.simplify();
    KNumber derivative(*this);
    derivative.m_value = derivative.m_value->sin();
    z.removeResidue(*this, derivative);
    return z;
}

KNumber KNumber::tan() const
{
    KNumber z(*this);
    z.m_value = z.m_value->tan();
    z.simplify();
    return z;
}

KNumber KNumber::tgamma() const
{
    KNumber z(*this);
    if (z > KNumber(QStringLiteral("10000000000"))) {
        return PosInfinity;
    }
    z.m_value = z.m_value->tgamma();
    z.simplify();
    return z;
}

KNumber KNumber::asin() const
{
    KNumber z(*this);
    z.m_value = z.m_value->asin();
    z.simplify();
    return z;
}

KNumber KNumber::acos() const
{
    KNumber z(*this);
    z.m_value = z.m_value->acos();
    z.simplify();
    return z;
}

KNumber KNumber::atan() const
{
    KNumber z(*this);
    z.m_value = z.m_value->atan();
    z.simplify();
    return z;
}

KNumber KNumber::sinh() const
{
    KNumber z(*this);
    z.m_value = z.m_value->sinh();
    z.simplify();
    KNumber derivative(*this);
    derivative.m_value = derivative.m_value->cosh();
    z.removeResidue(*this, derivative);
    return z;
}

KNumber KNumber::cosh() const
{
    KNumber z(*this);
    z.m_value = z.m_value->cosh();
    z.simplify();
    KNumber derivative(*this);
    derivative.m_value = derivative.m_value->sinh();
    z.removeResidue(*this, derivative);
    return z;
}

KNumber KNumber::tanh() const
{
    if (type() == TypeComplex && cosh() == Zero) {
        return NaN; // like tan(π/2)
    }
    KNumber z(*this);
    z.m_value = z.m_value->tanh();
    z.simplify();
    z.removeResidue(*this, One - z * z);
    return z;
}

KNumber KNumber::asinh() const
{
    KNumber z(*this);
    z.m_value = z.m_value->asinh();
    z.simplify();
    return z;
}

KNumber KNumber::acosh() const
{
    KNumber z(*this);
    z.m_value = z.m_value->acosh();
    z.simplify();
    return z;
}

KNumber KNumber::atanh() const
{
    KNumber z(*this);
    z.m_value = z.m_value->atanh();
    z.simplify();
    return z;
}

KNumber KNumber::factorial() const
{
    KNumber z(*this);

    // number much bigger than this tend to crash GMP with
    // an abort
    if (z > KNumber(QStringLiteral("10000000000"))) {
        return PosInfinity;
    }

    z.m_value = z.m_value->factorial();
    z.simplify();
    return z;
}

KNumber KNumber::log2() const
{
    KNumber z(*this);
    z.m_value = z.m_value->log2();
    z.simplify();
    return z;
}

KNumber KNumber::log10() const
{
    KNumber z(*this);
    z.m_value = z.m_value->log10();
    z.simplify();
    return z;
}

KNumber KNumber::ln() const
{
    KNumber z(*this);
    z.m_value = z.m_value->ln();
    z.simplify();
    return z;
}

KNumber KNumber::floor() const
{
    KNumber z(*this);
    z.m_value = z.m_value->floor();
    z.simplify();
    return z;
}

KNumber KNumber::ceil() const
{
    KNumber z(*this);
    z.m_value = z.m_value->ceil();
    z.simplify();
    return z;
}

KNumber KNumber::exp2() const
{
    KNumber z(*this);
    z.m_value = z.m_value->exp2();
    z.simplify();
    return z;
}

KNumber KNumber::exp10() const
{
    KNumber z(*this);
    z.m_value = z.m_value->exp10();
    z.simplify();
    return z;
}

KNumber KNumber::exp() const
{
    KNumber z(*this);
    z.m_value = z.m_value->exp();
    z.simplify();
    return z;
}

KNumber KNumber::arg() const
{
    KNumber a(*this);
    a.m_value = a.m_value->arg();
    a.simplify();
    return a;
}

KNumber KNumber::conj() const
{
    KNumber z(*this);
    z.m_value = z.m_value->conj();
    z.simplify();
    return z;
}

KNumber KNumber::bin(const KNumber &x) const
{
    KNumber z(*this);
    z.m_value = z.m_value->bin(x.m_value);
    z.simplify();
    return z;
}
