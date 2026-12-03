// SPDX-FileCopyrightText: 2007, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "floatseries.h"
#include "floatconst.h"
#include "floatcommon.h"
#include "floatexp.h"

/* Though all these serieses can be used with arguments |x| < 1 or
   even more, the computation time increases rapidly with x.
   Tests show, that for 100 digit results, it is best to limit x
   to |x| < 0.01..0.02, and use reduction formulas for greater x */

/* the Taylor series of arctan/arctanh x at x == 0. For small
   |x| < 0.01 this series converges very fast, yielding 4 or
   more digits of the result with every summand. The working
   precision is adjusted, so that the relative error for
   100-digit arguments is around 5.0e-100. This means, the error
   is 1 in the 100-th place (or less) */
static void
arctanseriesForward(
  floatnum x,
  int digits,
  char alternating)
{
  int expx;
  int expsqrx;
  int pwrsz;
  int addsz;
  int i;
  floatstruct xsqr;
  floatstruct pwr;
  floatstruct smd;
  floatstruct sum;

  /* upper limit of log(x) and log(result) */
  expx = float_getexponent(x)+1;

  /* the summands of the series from the second on are
     bounded by x^(2*i-1)/3. So the summation yields a
     result bounded by (x^3/(1-x*x))/3.
     For x < sqrt(1/3) approx.= 0.5, this is less than 0.5*x^3.
     We need to sum up only, if the first <digits> places
     of the result (roughly x) are touched. Ignoring the effect of
     a possile carry, this is only the case, if
     x*x >= 2*10^(-digits) > 10^(-digits)
     Example: for x = 9e-51, a 100-digits result covers
     the decimal places from 1e-51 to 1e-150. x^3/3
     is roughly 3e-151, and so is the sum of the series.
     So we can ignore the sum, but we couldn't for x = 9e-50 */
  if (float_iszero(x) || 2*expx < -digits)
    /* for very tiny arguments arctan/arctanh x is approx.== x */
    return;
  float_create(&xsqr);
  float_create(&pwr);
  float_create(&smd);
  float_create(&sum);

  /* we adapt the working precision to the decreasing
     summands, saving time when multiplying. Unfortunately,
     there is no error bound given for the operations of
     bc_num. Tests show, that the last digit in an incomplete
     multiplication is usually not correct up to 5 ULP's. */
  pwrsz = digits + 2*expx + 1;
  /* the precision of the addition must not decrease, of course */
  addsz = pwrsz;
  i = 3;
  float_mul(&xsqr, x, x, pwrsz);
  float_setsign(&xsqr, alternating? -1 : 1);
  expsqrx = float_getexponent(&xsqr);
  float_copy(&pwr, x, pwrsz);
  float_setzero(&sum);

  for(; pwrsz > 0; )
  {
    /* x^i */
    float_mul(&pwr, &pwr, &xsqr, pwrsz+1);
    /* x^i/i */
    float_divi(&smd, &pwr, i, pwrsz);
    /* The addition virtually does not introduce errors */
    float_add(&sum, &sum, &smd, addsz);
    /* reduce the working precision according to the decreasing powers */
    pwrsz = digits - expx + float_getexponent(&smd) + expsqrx + 3;
    i += 2;
  }
  /* add the first summand */
  float_add(x, x, &sum, digits+1);

  float_free(&xsqr);
  float_free(&pwr);
  float_free(&smd);
  float_free(&sum);
}

/* arctan(x) or artanh(x) = x + x*z*(1/3 + z/5 + z^2/7 + ...),
   with z = -x^2 or x^2. The decimal exponent of z bounds the tail,
   and lets us start Horner evaluation with a shorter precision. */
void
arctanseries(
  floatnum x,
  int digits,
  char alternating)
{
  floatstruct z, polynomial;
  int i, places, workprec;

  if (float_iszero(x) || 2*float_getexponent(x)+2 < -digits)
    return;
  if (float_getexponent(x) >= -1 || digits+3 > float_getprecision())
  {
    arctanseriesForward(x, digits, alternating);
    return;
  }
  float_create(&z);
  float_mul(&z, x, x, digits+3);
  if (float_isnan(&z) || float_iszero(&z))
  {
    float_free(&z);
    return;
  }
  float_setsign(&z, alternating ? -1 : 1);
  places = -float_getexponent(&z)-1;
  i = (digits+2)/places;
  if (i > MAXODDRECIPROCALS)
  {
    arctanseriesForward(x, digits, alternating);
    float_free(&z);
    return;
  }
  if (i > 0)
  {
    float_create(&polynomial);
    workprec = digits+3 - i*places;
    float_copy(&polynomial, &cOddReciprocal[--i], workprec);
    while (i > 0)
    {
      workprec += places;
      float_mul(&polynomial, &polynomial, &z, workprec+1);
      float_add(&polynomial, &polynomial, &cOddReciprocal[--i], workprec);
    }
    float_mul(&polynomial, &polynomial, &z, workprec+1);
    float_mul(&polynomial, &polynomial, x, workprec+1);
    float_add(x, x, &polynomial, digits+1);
    float_free(&polynomial);
  }
  float_free(&z);
}

/* Series expansion of cos/cosh - 1 for |x| < 0.02.
   The function returns 0, if an underflow occurs.
   The relative error seems to be less than 5e-100 for
   a 100-digit calculation with |x| < 0.01 */
char
cosminus1series(
  floatnum x,
  int digits,
  char alternating)
{
  floatstruct sum, smd;
  int expsqrx, pwrsz, addsz, i;

  expsqrx = 2 * float_getexponent(x);
  float_setexponent(x, 0);
  float_mul(x, x, x, digits+1);
  float_mul(x, x, &c1Div2, digits+1);
  float_setsign(x, alternating? -1 : 1);
  expsqrx += float_getexponent(x);
  if (float_iszero(x) || expsqrx < EXPMIN)
  {
    /* underflow */
    float_setzero(x);
    return expsqrx == 0;
  }
  float_setexponent(x, expsqrx);
  pwrsz = digits + expsqrx + 2;
  if (pwrsz <= 0)
    /* for very small x, cos/cosh(x) - 1 = (-/+)0.5*x*x */
    return 1;
  addsz = pwrsz;
  float_create(&sum);
  float_create(&smd);
  float_copy(&smd, x, pwrsz);
  float_setzero(&sum);
  i = 2;
  while (pwrsz > 0)
  {
    float_mul(&smd, &smd, x, pwrsz+1);
    float_divi(&smd, &smd, i*(2*i-1), pwrsz);
    float_add(&sum, &sum, &smd, addsz);
    ++i;
    pwrsz = digits + float_getexponent(&smd);
  }
  float_add(x, x, &sum, digits+1);
  float_free(&sum);
  float_free(&smd);
  return 1;
}

/* Scale |x| below .02 with one exact dyadic factor. Callers pass |x| <= 1. */
int
halveForSeries(
  floatnum x,
  int digits)
{
  static const char* const factors[] =
  {
    ".5", ".25", ".125", ".0625", ".03125", ".015625"
  };
  floatstruct factor;
  int exponent, halvings, milli;

  exponent = float_getexponent(x);
  if (exponent < -2)
    return 0;
  milli = leadingdigits(x, 4 + exponent);
  if (milli < 0)
    milli = -milli;
  for (halvings = 0; milli >= 20; ++halvings)
    milli /= 2;
  if (halvings == 0)
    return 0;
  float_create(&factor);
  float_setscientific(&factor, factors[halvings-1], NULLTERMINATED);
  float_mul(x, x, &factor, digits);
  float_free(&factor);
  return halvings;
}

/* cos(2x)-1 and cosh(2x)-1 both equal 2*(2*y+y*y),
   where y is cos(x)-1 or cosh(x)-1, respectively. This form uses
   the backend's faster squaring path. */
char
cosminus1scaled(
  floatnum x,
  int digits,
  char alternating)
{
  floatstruct square;
  int reductions;

  if (float_iszero(x))
    return 1;
  float_abs(x);
  reductions = halveForSeries(x, digits + 2);
  if (reductions == 0)
    return cosminus1series(x, digits, alternating) || !float_iszero(x);
  cosminus1series(x, digits, alternating);
  float_create(&square);
  while (reductions-- > 0)
  {
    float_mul(&square, x, x, digits);
    float_add(x, x, x, digits+2);
    float_add(x, x, &square, digits+2);
    float_add(x, x, x, digits+2);
  }
  float_free(&square);
  return 1;
}
