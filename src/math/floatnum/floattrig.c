// SPDX-FileCopyrightText: 2007-2008, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "floattrig.h"
#include "floatseries.h"
#include "floatconst.h"
#include "floatcommon.h"

/* atan(k/16), rounded to 136 places. */
static const char* const atanSixteenths[] =
{
  ".06241880999595734847397911298550511360627388779749919460752781689869"
  "02672168034578139693617234061160616458264243695653540202768320344564",
  ".12435499454676143503135484916387102557317019176980408991511411911572"
  "22674275667586237105943133533303263790513034383790438111630839683950",
  ".18534794999569476488602596122854464451526643871056919337192938313079"
  "93657695136657423320599637130402932141341386485497876401927214974593",
  ".24497866312686415417208248121127581091414409838118406712737591466735"
  "51195876420965745341576687019913638348044900371183742954854209950600",
  ".30288486837497140556055609450555821329153941131699860039932505320442"
  "12007419434159056476191008982249608461913567201882863208092653106959",
  ".35877067027057222039592006392646049977697565588091577964039886675470"
  "31842211293287432644092694253730707840674095909293933452435607471732",
  ".41241044159738730689979128966712693704680819187421173964972305966479"
  "25000486607874371781566764226263192480253787050358256080450467360385",
  ".46364760900080611621425623146121440202853705428612026381093308872019"
  "78641657417053006002839848878925565298522511908375135058181816250112",
  ".51238946031073770666660102058425925442123206266872675466872637713242"
  "72060000640393911197876143411384002893945790734087259620890712727518",
  ".55859931534356243597150821640166127034644758253401480613363603814174"
  "82360269765762752961879315300670952690750356440312368655628152976471",
  ".60228734613496418168212269420423290999947173997352771918511946599378"
  "76137207929330308430882769443759301302823755862578174143653663420553",
  ".64350110879328438680280922871732263804151059111531238286560611871351"
  "24748116210887128168447012827488780143387542594782965352859415252688",
  ".68231655487474807825642998171115299314293001019105646049449026277304"
  "06087438413140266664103010737937492249000123445566527161509422549623",
  ".71882999962162450541701415152590465395141912001831708554277968286112"
  "00091030244602752510405501618942413433595540299186477399954267716694",
  ".75315128096219438952473937026902888160009390652095217274408163784706"
  "57937731136053991980161969413307729054676083892167801859680168132581",
  ".78539816339744830961566084581987572104929234984377645524373614807695"
  "41015715522496570087063355292669955370216283205766617734611523876456",
};

void
_arctanlt1(
  floatnum x,
  int digits)
{
  static const char* const sixteenths[] =
  {
    ".0625", ".125", ".1875", ".25", ".3125", ".375", ".4375", ".5",
    ".5625", ".625", ".6875", ".75", ".8125", ".875", ".9375", "1"
  };
  floatstruct anchor, denominator;
  signed char sign;
  int index, workprec;

  if (float_iszero(x) || float_getexponent(x) < -2)
  {
    arctannear0(x, digits);
    return;
  }
  sign = float_getsign(x);
  float_abs(x);
  /* Take the nearest sixteenth. The thousandths are enough to pick
     an anchor with |x - anchor| <= 0.032, even at a midpoint. */
  index = (16*leadingdigits(x, 4 + float_getexponent(x)) + 500)/1000;
  if (index == 0)
  {
    float_setsign(x, sign);
    arctannear0(x, digits);
    return;
  }
  workprec = digits + 3;
  float_create(&anchor);
  float_create(&denominator);
  float_setscientific(&anchor, sixteenths[index-1], NULLTERMINATED);

  /* atan(x) - atan(anchor) = atan((x-anchor)/(1+x*anchor)). */
  float_mul(&denominator, x, &anchor, workprec);
  float_add(&denominator, &denominator, &c1, workprec);
  float_sub(x, x, &anchor, workprec);
  float_div(x, x, &denominator, workprec);
  arctannear0(x, digits + 2);
  float_setscientific(&anchor, atanSixteenths[index-1], NULLTERMINATED);
  float_add(x, x, &anchor, digits + 1);
  float_setsign(x, sign);
  float_free(&denominator);
  float_free(&anchor);
}

/* evaluates arctan x for all x. The result is in the
   range -pi/2 < result < pi/2
   relative error for a 100 digit result is 9e-100 */
void
_arctan(
  floatnum x,
  int digits)
{
  signed char sgn;

  if (float_abscmp(x, &c1) > 0)
  {
    sgn = float_getsign(x);
    float_abs(x);
    float_reciprocal(x, digits);
    _arctanlt1(x, digits);
    float_sub(x, &cPiDiv2, x, digits+1);
    float_setsign(x, sgn);
  }
  else
    _arctanlt1(x, digits);
}

/* evaluates arccos(1+x) for -0.5 <= x <= 0
   arccos(1+x) = arctan(sqrt(-x*(2+x))/(1+x))
   the relative error of a 100 digit result is < 5e-100 */
void
_arccosxplus1lt0_5(
  floatnum x,
  int digits)
{
  floatstruct tmp;

  float_create(&tmp);
  float_add(&tmp, x, &c2, digits+1);
  float_mul(x, x, &tmp, digits+1);
  float_setsign(x, 1);
  float_sqrt(x, digits);
  float_sub(&tmp, &tmp, &c1, digits);
  float_div(x, x, &tmp, digits+1);
  _arctan(x, digits);
  float_free(&tmp);
}

/* evaluates arcsin x for -0.5 <= x <= 0.5
   arcsin x = arctan(x/sqrt(1-x*x))
   the relative error of a 100 digit result is < 5e-100 */
void
_arcsinlt0_5(
  floatnum x,
  int digits)
{
  floatstruct tmp;

  if (2*float_getexponent(x) < -digits)
    return;
  float_create(&tmp);
  float_mul(&tmp, x, x, digits);
  float_sub(&tmp, &c1, &tmp, digits);
  float_sqrt(&tmp, digits);
  float_div(x, x, &tmp, digits+1);
  _arctanlt1(x, digits);
  float_free(&tmp);
}

/* evaluates arccos x for -1 <= x <= 1.
   The result is in the range 0 <= result <= pi.
   The relative error for a 100 digit result is < 5e-100 */
void
_arccos(
  floatnum x,
  int digits)
{
  signed char sgn;

  sgn = float_getsign(x);
  float_abs(x);
  if (float_cmp(x, &c1Div2) > 0)
  {
    float_sub(x, x, &c1, digits+1);
    _arccosxplus1lt0_5(x, digits);
  }
  else
  {
    _arcsinlt0_5(x, digits);
    float_sub(x, &cPiDiv2, x, digits+1);
  }
  if (sgn < 0)
    float_sub(x, &cPi, x, digits+1);
}

/* evaluates arccos (1+x) for -2 <= x <= 0.
   The result is in the range 0 <= x <= pi */
void
_arccosxplus1(
  floatnum x,
  int digits)
{
  if (float_abscmp(x, &c1Div2) <= 0)
    _arccosxplus1lt0_5(x, digits);
  else
  {
    float_add(x, x, &c1, digits);
    _arccos(x, digits);
  }
}

/* evaluates arcsin x for -1 <= x <= 1.
   The result is in the range -pi/2 <= result <= pi/2 
   The relative error for a 100 digit result is < 8e-100 */
void
_arcsin(
  floatnum x,
  int digits)
{
  signed char sgn;

  if (float_abscmp(x, &c1Div2) <= 0)
    _arcsinlt0_5(x, digits);
  else
  {
    sgn = float_getsign(x);
    float_abs(x);
    _arccos(x, digits);
    float_sub(x, &cPiDiv2, x, digits);
    float_setsign(x, sgn);
  }
}

char
_cosminus1ltPiDiv4(
  floatnum x,
  int digits)
{
  return cosminus1scaled(x, digits, 1);
}

/* Evaluate sine by its Taylor series at x/9 and recover sin(x)
   with sin(3y) = sin(y)*(3-4*sin(y)^2). This avoids a square root. */
void
_sinltPiDiv4(
  floatnum x,
  int digits)
{
  floatstruct square, term, sum;
  int exponent, workprec, order, reductions;

  exponent = float_getexponent(x);
  if (float_iszero(x) || 2*exponent + 2 < -digits)
    return;
  workprec = digits + 3;
  float_create(&square);
  float_create(&term);
  float_create(&sum);
  reductions = 0;
  if (exponent >= -2)
  {
    reductions = exponent + 3;
    float_divi(x, x, reductions == 1 ? 3 : 9, workprec);
  }
  exponent = float_getexponent(x);
  float_mul(&square, x, x, workprec);
  float_neg(&square);
  float_copy(&term, x, EXACT);
  float_copy(&sum, x, EXACT);

  workprec = digits + float_getexponent(&square) + 4;
  for (order = 3; workprec > 0; order += 2)
  {
    float_mul(&term, &term, &square, workprec+1);
    float_divi(&term, &term, order*(order-1), workprec);
    if (float_iszero(&term))
      break;
    float_add(&sum, &sum, &term, digits+3);
    workprec = digits - exponent + float_getexponent(&term)
               + float_getexponent(&square) + 5;
  }
  float_move(x, &sum);
  while (reductions-- > 0)
  {
    float_mul(&square, x, x, digits+3);
    float_muli(&square, &square, 4, digits+3);
    float_sub(&square, &c3, &square, digits+3);
    float_mul(x, x, &square, digits+3);
  }
  float_free(&sum);
  float_free(&term);
  float_free(&square);
}

/* evaluates tan x for |x| <= pi/4.
   The relative error for a 100 digit result is < 6e-100 */

void
_tanltPiDiv4(
  floatnum x,
  int digits)
{
  floatstruct tmp;
  signed char sgn;

  if (2*float_getexponent(x)+2 < -digits)
    /* for small x: tan x approx.== x */
    return;
  float_create(&tmp);
  sgn = float_getsign(x);
  _cosminus1ltPiDiv4(x, digits);
  float_add(&tmp, x, &c2, digits+1);
  float_mul(x, x, &tmp, digits+1);
  float_abs(x);
  float_sqrt(x, digits);
  float_sub(&tmp, &tmp, &c1, digits);
  float_div(x, x, &tmp, digits+1);
  float_setsign(x, sgn);
  float_free(&tmp);
}

/* evaluates cos x for |x| <= pi */

void
_cos(
  floatnum x,
  int digits)
{
  signed char sgn;

  float_abs(x);
  sgn = 1;
  if (float_cmp(x, &cPiDiv2) > 0)
  {
    sgn = -1;
    float_sub(x, &cPi, x, digits+1);
  }
  if (float_cmp(x, &cPiDiv4) <= 0)
  {
    if (2*float_getexponent(x)+2 < - digits)
      float_setzero(x);
    else
      _cosminus1ltPiDiv4(x, digits);
    float_add(x, x, &c1, digits);
  }
  else
  {
    float_sub(x, &cPiDiv2, x, digits+1);
    _sinltPiDiv4(x, digits);
  }
  float_setsign(x, sgn);
}

/* evaluates cos x - 1 for |x| <= pi.
   This function may underflow, which
   is indicated by the return value 0 */
char
_cosminus1(
  floatnum x,
  int digits)
{
  float_abs(x);
  if (float_cmp(x, &cPiDiv4) <= 0)
    return _cosminus1ltPiDiv4(x, digits);
  _cos(x, digits);
  float_sub(x, x, &c1, digits);
  return 1;
}

/* evaluates sin x for |x| <= pi. */
void
_sin(
  floatnum x,
  int digits)
{
  signed char sgn;

  sgn = float_getsign(x);
  float_abs(x);
  if (float_cmp(x, &cPiDiv2) > 0)
    float_sub(x, &cPi, x, digits+1);
  if (float_cmp(x, &cPiDiv4) <= 0)
    _sinltPiDiv4(x, digits);
  else
  {
    float_sub(x, &cPiDiv2, x, digits+1);
    if (2*float_getexponent(x)+2 < - digits)
      float_setzero(x);
    else
      _cosminus1ltPiDiv4(x, digits);
    float_add(x, x, &c1, digits);
  }
  float_setsign(x, sgn);
}

/* evaluates tan x for |x| <= pi.
   A return value of 0 indicates
   that x = +/- pi/2 within
   small tolerances, so that tan x
   cannot be reliable computed */
char
_tan(
  floatnum x,
  int digits)
{
  signed char sgn;

  sgn = float_getsign(x);
  float_abs(x);
  if (float_cmp(x, &cPiDiv2) > 0)
  {
    float_sub(x, &cPi, x, digits+1);
    sgn = -sgn;
  }
  if (float_cmp(x, &cPiDiv4) <= 0)
    _tanltPiDiv4(x, digits);
  else
  {
    float_sub(x, &cPiDiv2, x, digits+1);
    if (float_iszero(x) || float_getexponent(x) < -digits)
      return 0;
    _tanltPiDiv4(x, digits);
    float_reciprocal(x, digits);
  }
  float_setsign(x, sgn);
  return 1;
}

char
_trigreduce(
  floatnum x,
  int digits)
{
  floatstruct tmp;
  int expx, save;
  signed char sgn;
  char odd;

  if (float_abscmp(x, &cPi) <= 0)
    return 1;
  expx = float_getexponent(x);
  if (expx > float_getlength(&cPi) - digits)
    return 0;
  save = float_setprecision(MAXDIGITS);
  float_create(&tmp);
  sgn = float_getsign(x);
  float_abs(x);
  float_divmod(&tmp, x, x, &cPi, INTQUOT);
  float_setprecision(save);
  odd = float_isodd(&tmp);
  if (odd)
    float_sub(x, x, &cPi, digits+1);
  if (sgn < 0)
    float_neg(x);
  float_free(&tmp);
  return 1;
}

void
_sinpix(
  floatnum x,
  int digits)
{
  char odd;

  odd = float_isodd(x);
  float_frac(x);
  if (float_abscmp(x, &c1Div2) > 0)
  {
    /* Reduce to [-1/2, 1/2] before multiplying by pi. Near integers,
       multiplying first would lose significant digits when reducing. */
    float_sub(x, x, float_getsign(x) > 0 ? &c1 : &cMinus1, digits+2);
    odd = !odd;
  }
  float_mul(x, &cPi, x, digits+1);
  _sin(x, digits);
  if (odd)
    float_neg(x);
}
