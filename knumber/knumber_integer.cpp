/*
    SPDX-FileCopyrightText: 2001-2013 Evan Teran <evan.teran@gmail.com>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include <QDebug>

#include "knumber_complex.h"
#include "knumber_error.h"
#include "knumber_float.h"
#include "knumber_fraction.h"
#include "knumber_integer.h"
#include <QScopeGuard>
#include <QScopedArrayPointer>
#include <config-knumber.h>

#include <limits>
#include <mpfr.h>
#include <numeric>
#include <vector>

namespace detail
{

KNumberInteger::KNumberInteger(const QString &s)
{
    mpz_init(m_mpz);
    mpz_set_str(m_mpz, s.toLatin1().constData(), 10);
}

KNumberInteger::KNumberInteger(qint32 value)
{
    mpz_init_set_si(m_mpz, static_cast<signed long int>(value));
}

KNumberInteger::KNumberInteger(qint64 value)
{
    mpz_init(m_mpz);
#if SIZEOF_SIGNED_LONG == 8
    mpz_set_si(m_mpz, static_cast<signed long int>(value));
#elif SIZEOF_SIGNED_LONG == 4
    mpz_set_si(m_mpz, static_cast<signed long int>(value >> 32));
    mpz_mul_2exp(m_mpz, m_mpz, 32);
    mpz_add_ui(m_mpz, m_mpz, static_cast<signed long int>(value));
#else
#error "SIZEOF_SIGNED_LONG is a unhandled case"
#endif
}

KNumberInteger::KNumberInteger(quint32 value)
{
    mpz_init_set_ui(m_mpz, static_cast<unsigned long int>(value));
}

KNumberInteger::KNumberInteger(quint64 value)
{
    mpz_init(m_mpz);
#if SIZEOF_UNSIGNED_LONG == 8
    mpz_set_ui(m_mpz, static_cast<unsigned long int>(value));
#elif SIZEOF_UNSIGNED_LONG == 4
    mpz_set_ui(m_mpz, static_cast<unsigned long int>(value >> 32));
    mpz_mul_2exp(m_mpz, m_mpz, 32);
    mpz_add_ui(m_mpz, m_mpz, static_cast<unsigned long int>(value));
#else
#error "SIZEOF_UNSIGNED_LONG is a unhandled case"
#endif
}

KNumberInteger::KNumberInteger(mpz_t mpz)
{
    mpz_init_set(m_mpz, mpz);
}

KNumberInteger::KNumberInteger(const KNumberInteger *value)
{
    mpz_init_set(m_mpz, value->m_mpz);
}

KNumberInteger::KNumberInteger(const KNumberFloat *value)
{
    mpz_init(m_mpz);

    mpf_t mpf;
    mpf_init(mpf);

    mpfr_get_f(mpf, value->m_mpfr, KNumberFloat::rounding_mode);
    mpz_set_f(m_mpz, mpf);

    mpf_clear(mpf);
}

KNumberInteger::KNumberInteger(const KNumberFraction *value)
{
    mpz_init(m_mpz);
    mpz_set_q(m_mpz, value->m_mpq);
}

KNumberInteger::KNumberInteger(const KNumberComplex *value)
{
    mpf_t mpf;
    mpf_init(mpf);
    mpfr_get_f(mpf, mpc_realref(value->m_mpc), KNumberFloat::rounding_mode);

    mpz_init(m_mpz);
    mpz_set_f(m_mpz, mpf);

    mpf_clear(mpf);
}

KNumberBase *KNumberInteger::clone()
{
    return new KNumberInteger(this);
}

KNumberInteger::~KNumberInteger()
{
    mpz_clear(m_mpz);
}

KNumberBase *KNumberInteger::add(KNumberBase *rhs)
{
    if (auto const p = dynamic_cast<KNumberInteger *>(rhs)) {
        mpz_add(m_mpz, m_mpz, p->m_mpz);
        return this;
    } else if (auto const p = dynamic_cast<KNumberFloat *>(rhs)) {
        auto const f = new KNumberFloat(this);
        delete this;
        return f->add(p);
    } else if (auto const p = dynamic_cast<KNumberFraction *>(rhs)) {
        auto const q = new KNumberFraction(this);
        delete this;
        return q->add(p);
    } else if (auto const p = dynamic_cast<KNumberComplex *>(rhs)) {
        auto const q = new KNumberComplex(this);
        delete this;
        return q->add(p);
    } else if (auto const p = dynamic_cast<KNumberError *>(rhs)) {
        delete this;
        return p->clone();
    }

    Q_ASSERT(0);
    return nullptr;
}

KNumberBase *KNumberInteger::sub(KNumberBase *rhs)
{
    if (auto const p = dynamic_cast<KNumberInteger *>(rhs)) {
        mpz_sub(m_mpz, m_mpz, p->m_mpz);
        return this;
    } else if (auto const p = dynamic_cast<KNumberFloat *>(rhs)) {
        auto f = new KNumberFloat(this);
        delete this;
        return f->sub(p);
    } else if (auto const p = dynamic_cast<KNumberFraction *>(rhs)) {
        auto q = new KNumberFraction(this);
        delete this;
        return q->sub(p);
    } else if (auto const p = dynamic_cast<KNumberComplex *>(rhs)) {
        auto q = new KNumberComplex(this);
        delete this;
        return q->sub(p);
    } else if (auto const p = dynamic_cast<KNumberError *>(rhs)) {
        KNumberBase *e = p->clone();
        delete this;
        return e->neg();
    }

    Q_ASSERT(0);
    return nullptr;
}

KNumberBase *KNumberInteger::mul(KNumberBase *rhs)
{
    if (auto const p = dynamic_cast<KNumberInteger *>(rhs)) {
        mpz_mul(m_mpz, m_mpz, p->m_mpz);
        return this;
    } else if (auto const p = dynamic_cast<KNumberFloat *>(rhs)) {
        auto f = new KNumberFloat(this);
        delete this;
        return f->mul(p);
    } else if (auto const p = dynamic_cast<KNumberFraction *>(rhs)) {
        auto q = new KNumberFraction(this);
        delete this;
        return q->mul(p);
    } else if (auto const p = dynamic_cast<KNumberComplex *>(rhs)) {
        auto q = new KNumberComplex(this);
        delete this;
        return q->mul(p);
    } else if (auto const p = dynamic_cast<KNumberError *>(rhs)) {
        if (isZero()) {
            delete this;
            auto e = new KNumberError(KNumberError::Undefined);
            return e->neg();
        }

        if (sign() < 0) {
            delete this;
            KNumberBase *e = p->clone();
            return e->neg();
        } else {
            delete this;
            return p->clone();
        }
    }

    Q_ASSERT(0);
    return nullptr;
}

KNumberBase *KNumberInteger::div(KNumberBase *rhs)
{
    if (rhs->isZero()) {
        if (sign() < 0) {
            delete this;
            return new KNumberError(KNumberError::NegativeInfinity);
        } else {
            delete this;
            return new KNumberError(KNumberError::PositiveInfinity);
        }
    }

    if (auto const p = dynamic_cast<KNumberInteger *>(rhs)) {
        auto q = new KNumberFraction(this);
        delete this;
        return q->div(p);
    } else if (auto const p = dynamic_cast<KNumberFloat *>(rhs)) {
        auto f = new KNumberFloat(this);
        delete this;
        return f->div(p);
    } else if (auto const p = dynamic_cast<KNumberFraction *>(rhs)) {
        auto q = new KNumberFraction(this);
        delete this;
        return q->div(p);
    } else if (auto const p = dynamic_cast<KNumberComplex *>(rhs)) {
        auto q = new KNumberComplex(this);
        delete this;
        return q->div(p);
    } else if (auto const p = dynamic_cast<KNumberError *>(rhs)) {
        if (p->sign() > 0) {
            delete this;
            return new KNumberInteger(0);
        } else if (p->sign() < 0) {
            delete this;
            return new KNumberInteger(0);
        }

        delete this;
        return p->clone();
    }

    Q_ASSERT(0);
    return nullptr;
}

KNumberBase *KNumberInteger::mod(KNumberBase *rhs)
{
    if (rhs->isZero()) {
        delete this;
        return new KNumberError(KNumberError::Undefined);
    }

    if (auto const p = dynamic_cast<KNumberInteger *>(rhs)) {
        mpz_mod(m_mpz, m_mpz, p->m_mpz);
        return this;
    } else if (auto const p = dynamic_cast<KNumberFloat *>(rhs)) {
        auto f = new KNumberFloat(this);
        delete this;
        return f->mod(p);
    } else if (auto const p = dynamic_cast<KNumberFraction *>(rhs)) {
        auto q = new KNumberFraction(this);
        delete this;
        return q->mod(p);
    } else if (auto const p = dynamic_cast<KNumberComplex *>(rhs)) {
        auto q = new KNumberComplex(this);
        delete this;
        return q->mod(p);
    } else if (auto const p = dynamic_cast<KNumberError *>(rhs)) {
        delete this;
        return p->clone();
    }

    Q_ASSERT(0);
    return nullptr;
}

KNumberBase *KNumberInteger::bitwiseAnd(KNumberBase *rhs)
{
    if (auto const p = dynamic_cast<KNumberInteger *>(rhs)) {
        mpz_and(m_mpz, m_mpz, p->m_mpz);
        return this;
    } else if (auto const p = dynamic_cast<KNumberFloat *>(rhs)) {
        auto f = new KNumberFloat(this);
        delete this;
        return f->bitwiseAnd(p);
    } else if (auto const p = dynamic_cast<KNumberComplex *>(rhs)) {
        auto f = new KNumberComplex(this);
        delete this;
        return f->bitwiseAnd(p);
    } else if (auto const p = dynamic_cast<KNumberFraction *>(rhs)) {
        auto f = new KNumberFraction(this);
        delete this;
        return f->bitwiseAnd(p);
    } else if (auto const p = dynamic_cast<KNumberError *>(rhs)) {
        delete this;
        return p->clone();
    }

    Q_ASSERT(0);
    return nullptr;
}

KNumberBase *KNumberInteger::bitwiseXor(KNumberBase *rhs)
{
    if (auto const p = dynamic_cast<KNumberInteger *>(rhs)) {
        mpz_xor(m_mpz, m_mpz, p->m_mpz);
        return this;
    } else if (auto const p = dynamic_cast<KNumberFloat *>(rhs)) {
        auto f = new KNumberFloat(this);
        delete this;
        return f->bitwiseXor(p);
    } else if (auto const p = dynamic_cast<KNumberFraction *>(rhs)) {
        auto f = new KNumberFraction(this);
        delete this;
        return f->bitwiseXor(p);
    } else if (auto const p = dynamic_cast<KNumberComplex *>(rhs)) {
        auto f = new KNumberComplex(this);
        delete this;
        return f->bitwiseXor(p);
    } else if (auto const p = dynamic_cast<KNumberError *>(rhs)) {
        delete this;
        return p->clone();
    }

    Q_ASSERT(0);
    return nullptr;
}

KNumberBase *KNumberInteger::bitwiseOr(KNumberBase *rhs)
{
    if (auto const p = dynamic_cast<KNumberInteger *>(rhs)) {
        mpz_ior(m_mpz, m_mpz, p->m_mpz);
        return this;
    } else if (auto const p = dynamic_cast<KNumberFloat *>(rhs)) {
        auto f = new KNumberFloat(this);
        delete this;
        return f->bitwiseOr(p);
    } else if (auto const p = dynamic_cast<KNumberFraction *>(rhs)) {
        auto f = new KNumberFraction(this);
        delete this;
        return f->bitwiseOr(p);
    } else if (auto const p = dynamic_cast<KNumberComplex *>(rhs)) {
        auto f = new KNumberComplex(this);
        delete this;
        return f->bitwiseOr(p);
    } else if (auto const p = dynamic_cast<KNumberError *>(rhs)) {
        delete this;
        return p->clone();
    }

    Q_ASSERT(0);
    return nullptr;
}

KNumberBase *KNumberInteger::bitwiseShift(KNumberBase *rhs)
{
    if (auto const p = dynamic_cast<KNumberInteger *>(rhs)) {
        if (isZero() || p->isZero()) {
            return this;
        }
        const bool isLeft = p->sign() > 0;
        if (!mpz_fits_slong_p(p->m_mpz)) {
            if (isLeft) {
                delete this;
                return new KNumberError(KNumberError::Undefined);
            }
            mpz_set_si(m_mpz, sign() < 0 ? -1 : 0); // no bit is left
            return this;
        }
        const mp_bitcnt_t bit_count = mpz_get_ui(p->m_mpz); // without its sign

        // TODO: left shift with high bit set is broken in
        //       non decimal modes :-/, always displays 0
        //       interestingly, the bit is not "lost"
        //       we simply don't have a mechanism to display
        //       values in HEX/DEC/OCT mode which are greater than
        //       64-bits

        if (isLeft) {
            // left shift
            if (mpz_sizeinbase(m_mpz, 2) + bit_count > KNumberFloat::largestIntegerBits + 64) { // as in isPowerHuge()
                auto f = new KNumberFloat(this);
                delete this;
                mpfr_mul_2ui(f->m_mpfr, f->m_mpfr, bit_count, KNumberFloat::rounding_mode);
                return f->ensureIsValid(f->m_mpfr); // an error if it is out of range
            }
            mpz_mul_2exp(m_mpz, m_mpz, bit_count);
        } else {
            // right shift
            if (mpz_sgn(m_mpz) < 0) {
                mpz_fdiv_q_2exp(m_mpz, m_mpz, bit_count);
            } else {
                mpz_tdiv_q_2exp(m_mpz, m_mpz, bit_count);
            }
        }
        return this;
    } else if (auto const p = dynamic_cast<KNumberFloat *>(rhs)) {
        Q_UNUSED(p);
        auto e = new KNumberError(KNumberError::Undefined);
        delete this;
        return e;
    } else if (auto const p = dynamic_cast<KNumberFraction *>(rhs)) {
        Q_UNUSED(p);
        auto e = new KNumberError(KNumberError::Undefined);
        delete this;
        return e;
    } else if (auto const p = dynamic_cast<KNumberComplex *>(rhs)) {
        Q_UNUSED(p);
        auto e = new KNumberError(KNumberError::Undefined);
        delete this;
        return e;
    } else if (auto const p = dynamic_cast<KNumberError *>(rhs)) {
        Q_UNUSED(p);
        auto e = new KNumberError(KNumberError::Undefined);
        delete this;
        return e;
    }

    Q_ASSERT(0);
    return nullptr;
}

KNumberBase *KNumberInteger::neg()
{
    mpz_neg(m_mpz, m_mpz);
    return this;
}

KNumberBase *KNumberInteger::cmp()
{
#if 0
	// unfortunately this breaks things pretty badly
	// for non-decimal modes :-(
	mpz_com(mpz_, mpz_);
#else
    mpz_swap(m_mpz, KNumberInteger(~toUint64()).m_mpz);
#endif
    return this;
}

KNumberBase *KNumberInteger::abs()
{
    mpz_abs(m_mpz, m_mpz);
    return this;
}

KNumberBase *KNumberInteger::sqrt()
{
    if (sign() < 0) {
        auto f = new KNumberComplex(this);
        delete this;
        return f->sqrt();
    }

    if (mpz_perfect_square_p(m_mpz)) {
        mpz_sqrt(m_mpz, m_mpz);
        return this;
    } else {
        auto f = new KNumberFloat(this);
        delete this;
        return f->sqrt();
    }
}

KNumberBase *KNumberInteger::cbrt()
{
    mpz_t x;
    mpz_init_set(x, m_mpz);
    if (mpz_root(x, x, 3)) {
        mpz_swap(m_mpz, x);
        mpz_clear(x);
        return this;
    }

    mpz_clear(x);
    auto f = new KNumberFloat(this);
    delete this;
    return f->cbrt();
}

bool KNumberInteger::isPowerHuge(const mpz_t base, const mpz_t exponent)
{
    long exponentOfTwo;
    const double mantissa = mpz_get_d_2exp(&exponentOfTwo, base);
    // The margin: a power just over the limit is still calculated exactly, not rounded and then
    // taken for an integer with all its digits.
    return (exponentOfTwo + std::log2(std::fabs(mantissa))) * std::fabs(mpz_get_d(exponent)) > KNumberFloat::largestIntegerBits + 64;
}

KNumberBase *KNumberInteger::pow(KNumberBase *rhs)
{
    if (auto const p = dynamic_cast<KNumberInteger *>(rhs)) {
        if (isZero() && p->isEven() && p->sign() < 0) {
            delete this;
            return new KNumberError(KNumberError::PositiveInfinity);
        }

        if (isPowerHuge(m_mpz, p->m_mpz)) {
            auto f = new KNumberFloat(this);
            delete this;
            return f->pow(p);
        }

        mpz_pow_ui(m_mpz, m_mpz, mpz_get_ui(p->m_mpz));

        if (p->sign() < 0) {
            return reciprocal();
        } else {
            return this;
        }
    } else if (auto const p = dynamic_cast<KNumberFloat *>(rhs)) {
        auto f = new KNumberFloat(this);
        delete this;
        return f->pow(p);
    } else if (auto const p = dynamic_cast<KNumberFraction *>(rhs)) {
        // An exact root keeps all its digits, like sqrt() and cbrt().
        if (sign() > 0 && mpz_cmp_ui(mpq_numref(p->m_mpq), 1) == 0 && mpz_fits_ulong_p(mpq_denref(p->m_mpq))) {
            mpz_t root;
            mpz_init(root);
            const bool isExact = mpz_root(root, m_mpz, mpz_get_ui(mpq_denref(p->m_mpq)));
            if (isExact) {
                mpz_swap(m_mpz, root);
            }
            mpz_clear(root);
            if (isExact) {
                return this;
            }
        }

        auto f = new KNumberFraction(this);
        delete this;
        return f->pow(p);
    } else if (auto const p = dynamic_cast<KNumberComplex *>(rhs)) {
        auto f = new KNumberComplex(this);
        delete this;
        return f->pow(p);
    } else if (auto const p = dynamic_cast<KNumberError *>(rhs)) {
        if (p->sign() > 0) {
            auto e = new KNumberError(KNumberError::PositiveInfinity);
            delete this;
            return e;
        } else if (p->sign() < 0) {
            mpz_init_set_si(m_mpz, 0);
            return this;
        } else {
            auto e = new KNumberError(KNumberError::Undefined);
            delete this;
            return e;
        }
    }

    Q_ASSERT(0);
    return nullptr;
}

KNumberBase *KNumberInteger::sin()
{
    auto f = new KNumberFloat(this);
    delete this;
    return f->sin();
}

KNumberBase *KNumberInteger::cos()
{
    auto f = new KNumberFloat(this);
    delete this;
    return f->cos();
}

KNumberBase *KNumberInteger::tan()
{
    auto f = new KNumberFloat(this);
    delete this;
    return f->tan();
}

KNumberBase *KNumberInteger::asin()
{
    auto f = new KNumberFloat(this);
    delete this;
    return f->asin();
}

KNumberBase *KNumberInteger::acos()
{
    auto f = new KNumberFloat(this);
    delete this;
    return f->acos();
}

KNumberBase *KNumberInteger::atan()
{
    auto f = new KNumberFloat(this);
    delete this;
    return f->atan();
}

KNumberBase *KNumberInteger::tgamma()
{
    auto f = new KNumberFloat(this);
    delete this;
    return f->tgamma();
}

KNumberBase *KNumberInteger::sinh()
{
    auto f = new KNumberFloat(this);
    delete this;
    return f->sinh();
}

KNumberBase *KNumberInteger::cosh()
{
    auto f = new KNumberFloat(this);
    delete this;
    return f->cosh();
}

KNumberBase *KNumberInteger::tanh()
{
    auto f = new KNumberFloat(this);
    delete this;
    return f->tanh();
}

KNumberBase *KNumberInteger::asinh()
{
    auto f = new KNumberFloat(this);
    delete this;
    return f->asinh();
}

KNumberBase *KNumberInteger::acosh()
{
    auto f = new KNumberFloat(this);
    delete this;
    return f->acosh();
}

KNumberBase *KNumberInteger::atanh()
{
    auto f = new KNumberFloat(this);
    delete this;
    return f->atanh();
}

KNumberBase *KNumberInteger::factorial()
{
    if (sign() < 0) {
        delete this;
        return new KNumberError(KNumberError::Undefined);
    }

    // The margin is the one of isPowerHuge().
    if (std::lgamma(mpz_get_d(m_mpz) + 1) / M_LN2 > KNumberFloat::largestIntegerBits + 64) {
        auto f = new KNumberFloat(this);
        delete this;
        return f->factorial();
    }

    mpz_fac_ui(m_mpz, mpz_get_ui(m_mpz));
    return this;
}

int KNumberInteger::compare(KNumberBase *rhs)
{
    if (auto const p = dynamic_cast<KNumberInteger *>(rhs)) {
        return mpz_cmp(m_mpz, p->m_mpz);
    } else if (auto const p = dynamic_cast<KNumberFloat *>(rhs)) {
        return KNumberFloat(this).compare(p);
    } else if (auto const p = dynamic_cast<KNumberFraction *>(rhs)) {
        return KNumberFraction(this).compare(p);
    } else if (auto const p = dynamic_cast<KNumberComplex *>(rhs)) {
        return KNumberComplex(this).compare(p);
    } else if (auto const p = dynamic_cast<KNumberError *>(rhs)) {
        // NOTE: any number compared to NaN/Inf/-Inf always compares less
        //       at the moment
        return -1;
    }

    Q_ASSERT(0);
    return 0;
}

QString KNumberInteger::toString(int precision) const
{
    Q_UNUSED(precision);

    const size_t size = gmp_snprintf(nullptr, 0, "%Zd", m_mpz) + 1;
    QScopedArrayPointer<char> buf(new char[size]);
    gmp_snprintf(&buf[0], size, "%Zd", m_mpz);
    return QLatin1String(&buf[0]);
}

quint64 KNumberInteger::toUint64() const
{
    // libgmp doesn't have unsigned long long conversion
    // so convert to string and then to unsigned long long
    const QString tmpstring = toString(-1);

    bool ok;
    quint64 value;

    if (sign() < 0) {
        const qint64 signedvalue = tmpstring.toLongLong(&ok, 10);
        value = static_cast<quint64>(signedvalue);
    } else {
        value = tmpstring.toULongLong(&ok, 10);
    }

    if (!ok) {
        // TODO: what to do if error?
        value = 0;
    }
    return value;
}

qint64 KNumberInteger::toInt64() const
{
    // libgmp doesn't have long long conversion
    // so convert to string and then to long long
    const QString tmpstring = toString(-1);

    bool ok;
    qint64 value = tmpstring.toLongLong(&ok, 10);

    if (!ok) {
        // TODO: what to do if error?
        value = 0;
    }

    return value;
}

bool KNumberInteger::isReal() const
{
    return true;
}

bool KNumberInteger::isInteger() const
{
    return true;
}

bool KNumberInteger::isZero() const
{
    return mpz_sgn(m_mpz) == 0;
}

int KNumberInteger::sign() const
{
    return mpz_sgn(m_mpz);
}

bool KNumberInteger::isEven() const
{
    return mpz_even_p(m_mpz);
}

bool KNumberInteger::isOdd() const
{
    return mpz_odd_p(m_mpz);
}

KNumberBase *KNumberInteger::reciprocal()
{
    auto q = new KNumberFraction(this);
    delete this;
    return q->reciprocal();
}

KNumberBase *KNumberInteger::log2()
{
    auto f = new KNumberFloat(this);
    delete this;
    return f->log2();
}

KNumberBase *KNumberInteger::floor()
{
    // should have no effect on the value
    return this;
}

KNumberBase *KNumberInteger::ceil()
{
    // should have no effect on the value
    return this;
}

KNumberBase *KNumberInteger::log10()
{
    auto f = new KNumberFloat(this);
    delete this;
    return f->log10();
}

KNumberBase *KNumberInteger::ln()
{
    auto f = new KNumberFloat(this);
    delete this;
    return f->ln();
}

KNumberBase *KNumberInteger::exp2()
{
    auto f = new KNumberFloat(this);
    delete this;
    return f->exp2();
}

KNumberBase *KNumberInteger::exp10()
{
    auto f = new KNumberFloat(this);
    delete this;
    return f->exp10();
}

KNumberBase *KNumberInteger::exp()
{
    if (KNumberFraction::defaultFractionalInput && mpz_cmpabs_ui(m_mpz, 1000) <= 0) {
        // With 100 digits after the point (e^1000 has 1443 bits before it), so that the result can be
        // used like an exact number, in exp(100) mod 7 for example.
        mpfr_t result;
        mpfr_init2(result, 1443 + 333);
        mpfr_set_z(result, m_mpz, KNumberFloat::rounding_mode);
        mpfr_exp(result, result, KNumberFloat::rounding_mode);
        auto q = new KNumberFraction(this);
        mpfr_get_q(q->m_mpq, result);
        mpfr_clear(result);
        delete this;
        return q;
    }
    auto f = new KNumberFloat(this);
    delete this;
    return f->exp();
}

KNumberBase *KNumberInteger::realPart()
{
    return this;
}

KNumberBase *KNumberInteger::imaginaryPart()
{
    auto z = new KNumberInteger(0);
    delete this;
    return z;
}

KNumberBase *KNumberInteger::arg()
{
    if (sign() >= 0) {
        auto z = new KNumberInteger(0);
        delete this;
        return z;
    } else {
        delete this;
        return new KNumberFloat(M_PI);
    }
}

KNumberBase *KNumberInteger::conj()
{
    return this;
}

// Multiplies the factors by halves, so that the numbers multiplied have about the same size.
static void product(mpz_t result, const unsigned long *factors, size_t count)
{
    if (count <= 16) {
        mpz_set_ui(result, 1);
        for (size_t i = 0; i < count; ++i) {
            mpz_mul_ui(result, result, factors[i]);
        }
        return;
    }
    mpz_t half;
    mpz_init(half);
    product(result, factors, count / 2);
    product(half, factors + count / 2, count - count / 2);
    mpz_mul(result, result, half);
    mpz_clear(half);
}

// n × (n-1) × … × (n-k+1) ÷ k!, with the division done first, prime by prime: up to 4 times faster than mpz_bin_ui().
static void binByPrimes(mpz_t result, unsigned long n, unsigned long k)
{
    std::vector<unsigned long> factors(k);
    std::iota(factors.rbegin(), factors.rend(), n - k + 1);
    std::vector<bool> isComposite(k + 1);
    for (unsigned long prime = 2; prime <= k; ++prime) {
        if (isComposite[prime]) {
            continue;
        }
        for (unsigned long i = 2 * prime; i <= k; i += prime) {
            isComposite[i] = true;
        }
        unsigned long power = 0;
        for (unsigned long i = n % prime; i < k; i += prime) {
            for (; factors[i] % prime == 0; factors[i] /= prime) {
                ++power;
            }
        }
        for (unsigned long i = k / prime; i > 0; i /= prime) {
            power -= i;
        }
        factors.insert(factors.end(), power, prime);
    }
    size_t count = 0;
    for (const unsigned long factor : factors) { // as few factors as possible, each one within 64 bits
        if (count > 0 && factor <= std::numeric_limits<unsigned long>::max() / factors[count - 1]) {
            factors[count - 1] *= factor;
        } else {
            factors[count++] = factor;
        }
    }
    product(result, factors.data(), count);
}

KNumberBase *KNumberInteger::bin(KNumberBase *rhs)
{
    if (auto const p = dynamic_cast<KNumberInteger *>(rhs)) {
        mpz_t k, other;
        mpz_init_set(k, p->m_mpz);
        mpz_init(other);
        const auto clear = qScopeGuard([&k, &other]() {
            mpz_clears(k, other, nullptr);
        });
        const bool isNegative = sign() < 0 && p->isOdd();
        if (sign() < 0) { // the same as k-n-1 nCm k, but for the sign
            mpz_sub(m_mpz, k, m_mpz);
            mpz_sub_ui(m_mpz, m_mpz, 1);
        }
        if (mpz_sgn(k) < 0 || mpz_cmp(k, m_mpz) > 0) {
            mpz_set_ui(m_mpz, 0);
            return this;
        }
        mpz_sub(other, m_mpz, k); // n nCm k is n nCm n-k
        if (mpz_cmp(other, k) < 0) {
            mpz_swap(other, k);
        }
        if (!mpz_fits_ulong_p(k)) {
            delete this;
            return new KNumberError(isNegative ? KNumberError::NegativeInfinity : KNumberError::PositiveInfinity);
        }
        const unsigned long small = mpz_get_ui(k);
        KNumberBase *result = this;
        if (auto const huge = KNumberFloat::hugeBin(m_mpz, small)) {
            delete this;
            result = huge;
        } else if (mpz_fits_ulong_p(m_mpz) && small > mpz_get_ui(m_mpz) / 16) {
            mpz_bin_uiui(m_mpz, mpz_get_ui(m_mpz), small); // much faster here, much slower for a smaller k
        } else if (mpz_fits_ulong_p(m_mpz)) {
            binByPrimes(m_mpz, mpz_get_ui(m_mpz), small);
        } else {
            mpz_bin_ui(m_mpz, m_mpz, small);
        }
        return isNegative ? result->neg() : result;

    } else if (auto const p = dynamic_cast<KNumberFloat *>(rhs)) {
        delete this;
        return new KNumberError(KNumberError::Undefined);
    } else if (auto const p = dynamic_cast<KNumberFraction *>(rhs)) {
        delete this;
        return new KNumberError(KNumberError::Undefined);
    } else if (auto const p = dynamic_cast<KNumberComplex *>(rhs)) {
        delete this;
        return new KNumberError(KNumberError::Undefined);
    } else if (auto const p = dynamic_cast<KNumberError *>(rhs)) {
        delete this;
        return new KNumberError(KNumberError::Undefined);
    }

    Q_ASSERT(0);
    return nullptr;
}

}
