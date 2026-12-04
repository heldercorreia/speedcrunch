// SPDX-FileCopyrightText: 2007-2008, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "floatconst.h"
#include "floatcommon.h"
#include "floatseries.h"
#include "floatexp.h"

char
_coshminus1lt1(
  floatnum x,
  int digits)
{
  return cosminus1scaled(x, digits, 0);
}

/* sinh x == sqrt((cosh x - 1) * (cosh x + 1)) */
static void
_sinhfromcoshminus1(
  floatnum x,
  int digits)
{
  floatstruct tmp;

  float_create(&tmp);
  float_add(&tmp, x, &c2, digits);
  float_mul(&tmp, &tmp, x, digits+1);
  float_sqrt(&tmp, digits+1);
  /* The caller may change the sign of the result. */
  float_copy(x, &tmp, EXACT);
  float_free(&tmp);
}

/* sinh x for |x| < 1. Derived from cosh x - 1.
   The relative error is < 8e-100 for a 100 digit result */
void
_sinhlt1(
  floatnum x,
  int digits)
{
  signed char sgn;
  if (float_getexponent(x) < -digits)
    /* for very small x: sinh(x) approx. == x. */
    return;
  sgn = float_getsign(x);
  _coshminus1lt1(x, digits);
  _sinhfromcoshminus1(x, digits);
  float_setsign(x, sgn);
}

/* Evaluate exp(x)-1 at a small argument, then undo the halvings
   using exp(2x)-1 = (exp(x)-1)*(2 + exp(x)-1). */
void
_expminus1lt1(
  floatnum x,
  int digits)
{
  floatstruct term, sum, factor;
  int exponent, order, reductions, workprec;

  if (float_iszero(x) || float_getexponent(x) < -digits)
    return;
  float_create(&term);
  float_create(&sum);
  float_create(&factor);
  reductions = halveForSeries(x, digits + 3);
  exponent = float_getexponent(x);
  float_copy(&term, x, digits + 3);
  float_copy(&sum, x, digits + 3);
  workprec = digits + exponent + 4;
  for (order = 2; workprec > 0; ++order)
  {
    float_mul(&term, &term, x, workprec + 1);
    float_divi(&term, &term, order, workprec);
    if (float_iszero(&term))
      break;
    float_add(&sum, &sum, &term, digits + 3);
    workprec = digits + float_getexponent(&term) + 4;
  }
  float_move(x, &sum);
  while (reductions-- > 0)
  {
    float_add(&factor, &c2, x, digits + 3);
    float_mul(x, x, &factor, digits + 3);
  }
  float_free(&factor);
  float_free(&sum);
  float_free(&term);
}

/* exp(x) for 0 <= x < ln 10
   relative error < 5e-100 */
void
_expltln10(
  floatnum x,
  int digits)
{
  int expx;
  int factor;
  char sgnf;

  expx = float_getexponent(x);
  factor = 1;
  if (expx >= -1)
  {
    sgnf = (char)leadingdigits(x, 2 + expx);
    if (sgnf > 4)
    {
      if (sgnf < 9)
      {
        factor = 2;
        float_sub(x, x, &cLn2, digits+1);
      }
      else if (sgnf < 14)
      {
        factor = 3;
        float_sub(x, x, &cLn3, digits+1);
      }
      else if (sgnf < 21)
      {
        factor = 7;
        float_sub(x, x, &cLn7, digits+1);
      }
      else
      {
        factor = 10;
        float_sub(x, x, &cLn10, digits+1);
      }
    }
  }
  _expminus1lt1(x, digits);
  float_add(x, x, &c1, digits+1);
  if (factor != 1)
    float_muli(x, x, factor, digits+1);
}

/* exp(x) for all x. Underflow or overflow is
   indicated by the return value (0, if error)
   relative error for 100 digit results is 5e-100 */
char
_exp(
  floatnum x,
  int digits)
{
  floatstruct exp, tmp;
  int expx, extra;
  char ok;

  if (float_iszero(x))
  {
    float_copy(x, &c1, EXACT);
    return 1;
  }
  expx = float_getexponent(x);
  if (expx < 0)
  {
    _expminus1lt1(x, digits);
    return float_add(x, x, &c1, digits+1);
  }
  if (expx >= (int)(BITS_IN_EXP >> 1))
    /* obvious overflow or underflow */
    return 0;

  float_create(&exp);
  float_create(&tmp);

  float_div(&exp, x, &cLn10, expx+1);
  float_int(&exp);
  extra = float_getexponent(&exp)+1;
  float_mul(&tmp, &exp, &cLn10, digits+extra);
  float_sub(x, x, &tmp, digits+extra);
  if (float_cmp(x, &cLn10) >= 0)
  {
    float_add(&exp, &exp, &c1, EXACT);
    float_sub(x, x, &cLn10, digits);
  }
  if (float_getsign(x) < 0)
  {
    float_sub(&exp, &exp, &c1, EXACT);
    float_add(x, x, &cLn10, digits);
  }
  /* when we get here 0 <= x < ln 10 */
  _expltln10(x, digits);
  /* just in case rounding leads to a value >= 10 */
  expx = float_getexponent(x);
  if (expx != 0)
    float_addi(&exp, &exp, expx, EXACT);

  ok = 1;
  if (!float_iszero(&exp))
  {
    expx = float_asinteger(&exp);
    ok = expx != 0;
    float_setexponent(x, expx);
  }
  float_free(&exp);
  float_free(&tmp);
  return ok && !float_isnan(x);
}

static char
_0_5exp(
  floatnum x,
  int digits)
{
  int exponent = float_getexponent(x);

  if (exponent >= (int)(BITS_IN_EXP >> 1))
    return 0;
  /* The subtraction must preserve absolute accuracy before exp. */
  return float_sub(x, x, &cLn2, digits + (exponent > 0 ? exponent : 0) + 3)
         && _exp(x, digits);
}

/* exp(x)-1 for all x. Overflow is
   indicated by the return value (0, if error)
   relative error for 100 digit results is 8e-100 */
char
_expminus1(
  floatnum x,
  int digits)
{
  if (float_abscmp(x, &c1Div2) < 0)
  {
    _expminus1lt1(x, digits);
    return 1;
  }
  if (float_getsign(x) < 0)
  {
    int exponent = float_getexponent(x);
    /* If x <= -3*(digits+1), exp(x) is too small to affect -1. */
    if (exponent >= 3
        || (exponent >= 0 && -leadingdigits(x, exponent+1) >= 3*(digits+1)))
      return float_copy(x, &cMinus1, EXACT);
  }
  return _exp(x, digits) && float_sub(x, x, &c1, digits);
}

static void
_addreciproc(
  floatnum x,
  int digits,
  signed char sgn)
{
  floatstruct tmp;
  int expx;

  expx = float_getexponent(x);
  if (2*expx < digits)
  {
    float_create(&tmp);
    float_muli(&tmp, x, 4, digits-2*expx);
    float_reciprocal(&tmp, digits-2*expx);
    float_setsign(&tmp, sgn);
    float_add(x, x, &tmp, digits+1);
    float_free(&tmp);
  }
}

/* cosh(x)-1 for all x. Underflow or overflow is
   indicated by the return value (0, if error)
   relative error for 100 digit results is 6e-100 */

char
_coshminus1(
  floatnum x,
  int digits)
{
  if (float_getexponent(x) < 0 || float_iszero(x))
    return _coshminus1lt1(x, digits);
  /* cosh is even. _addreciproc() needs exp(|x|)/2 >= 1: for x <= -1,
     exp(x)/2 is tiny and its reciprocal would need more than
     MAXDIGITS digits once x <= -195. */
  float_abs(x);
  if(!_0_5exp(x, digits))
    return 0;
  _addreciproc(x, digits, 1);
  float_sub(x, x, &c1, digits);
  return 1;
}

/* sinh(x) for all x. Overflow is
   indicated by the return value (0, if error)
   relative error for 100 digit results is < 8e-100 */
char
_sinh(
  floatnum x,
  int digits)
{
  signed char sgn;

  if (float_getexponent(x) < 0 || float_iszero(x))
    _sinhlt1(x, digits);
  else
  {
    /* sinh is odd. Work with |x| for the reason given in _coshminus1(). */
    sgn = float_getsign(x);
    float_abs(x);
    if(!_0_5exp(x, digits))
      return 0;
    _addreciproc(x, digits, -1);
    float_setsign(x, sgn);
  }
  return 1;
}

/* tanh(x) for |x| <= 0.5.
   relative error for 100 digit results is < 7e-100 */
void
_tanhlt0_5(
  floatnum x,
  int digits)
{
  floatstruct tmp;
  signed char sgn;

  float_create(&tmp);
  sgn = float_getsign(x);
  float_abs(x);
  float_add(x, x, x, digits+1);
  _expminus1lt1(x, digits);
  float_add(&tmp, x, &c2, digits);
  float_div(x, x, &tmp, digits);
  float_setsign(x, sgn);
  float_free(&tmp);
}

/* tanh(x)-1 for x > 0.
   relative error for 100 digit results is < 9e-100 */
char
_tanhminus1gt0(
  floatnum x,
  int digits)
{
  if (float_add(x, x, x, digits+1) && _0_5exp(x, digits))
  {
    float_add(x, x, &c1Div2, digits+1);
    float_reciprocal(x, digits+1);
    float_setsign(x, -1);
    return 1;
  }
  return 0;
}

void
_tanhgt0_5(
  floatnum x,
  int digits)
{
  floatstruct limit;
  int expx;

  /* 1 - tanh(x) < 2*exp(-2*x). For x >= 2*digits and digits >= 1,
     this is less than half an ulp below 1 at the requested precision.
     Compare before forming 2*x or exp(2*x), which may exceed the range. */
  float_create(&limit);
  float_setinteger(&limit, 2*digits);
  if (float_cmp(x, &limit) >= 0)
    float_copy(x, &c1, EXACT);
  else
  {
    expx = float_getexponent(x);
    _tanhminus1gt0(x, digits - 5*expx);
    float_add(x, x, &c1, digits);
  }
  float_free(&limit);
}

char
_power10(
  floatnum x,
  int digits)
{
  int exp;

  /* Split x before multiplying by ln(10). Otherwise the integer
     part consumes significant digits needed for the fraction. */
  exp = float_asinteger(x);
  if ((exp == 0 && float_getexponent(x) >= 0) || !float_isvalidexp(exp))
    return 0;
  if (float_isinteger(x))
    float_copy(x, &c1, EXACT);
  else
  {
    float_frac(x);
    if (!float_mul(x, x, &cLn10, digits+2) || !_exp(x, digits))
      return 0;
  }
  float_addexp(x, exp);
  return !float_isnan(x);
}
