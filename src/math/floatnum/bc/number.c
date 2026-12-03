/* number.c: Implements arbitrary precision numbers. */
/*
    Copyright (C) 1991, 1992, 1993, 1994, 1997, 2000 Free Software Foundation, Inc.
    Copyright (C) 2026 SpeedCrunch developers.

    This program is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation; either version 2 of the License , or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program; see the file COPYING.  If not, write to:

      The Free Software Foundation, Inc.
      59 Temple Place, Suite 330
      Boston, MA 02111-1307 USA.


    You may contact the author by:
       e-mail:  philnelson@acm.org
      us-mail:  Philip A. Nelson
                Computer Science Department, 9062
                Western Washington University
                Bellingham, WA 98226-9062

    !!!This is a patched file, the original file from bc 1.06 contains bugs
    in (a) bc_divide and (b) bc_int2num. A patch is applied here by
      Wolf Lammen, Oertzweg 45, 22307 Hamburg
      email ookami1 <at> gmx <dot> de
    One patched line fixes a nasty bug, where a division by 1 may fail
    occasionly when an operand is overwritten by the result.
    The other one lets a conversion of an integer succeed, even if
    the most negative integer is passed as argument

    In December 2026, Helder Correia updated the arithmetic backend for
    SpeedCrunch. The update speeds up square roots and uses eight-digit blocks
    for multiplication and division. It handles small factors in blocks, uses
    block multiplication for smaller operands, reuses products when squaring,
    and converts only the product digits needed at the requested precision.
    It adds and subtracts eight digits at a time, reuses small digit buffers,
    and skips redundant clearing of result buffers. It packs short inputs in
    pairs and uses a four-digit lookup table to unpack blocks. Long division
    reuses the leading remainder and shortens carry and borrow chains. Short
    division writes quotient digits directly, processes two blocks at once for
    small divisors, and fills trailing zeros once the remainder reaches zero.

*************************************************************************/

#include "number.h"

#include <stdint.h>
#include <stdio.h>
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>/* Prototypes needed for external utility routines. */

#define bc_rt_warn rt_warn
#define bc_rt_error rt_error
#define bc_out_of_memory out_of_memory

_PROTOTYPE(void rt_warn, (char *mesg ,...));
_PROTOTYPE(void rt_error, (char *mesg ,...));
_PROTOTYPE(void out_of_memory, (void));


void out_of_memory(void){
  return;
}

void rt_warn(char *mesg ,...){
  (void)mesg;
  return;
}

void rt_error(char *mesg ,...){
  (void)mesg;
  return;
}

/* Storage used for special numbers. */
bc_num _zero_;
bc_num _one_;
bc_num _two_;

static bc_num _bc_Free_list = NULL;

/* Small digit buffers stay with their records on the free list. */
enum { BC_INLINE_BYTES = 128 };

typedef struct
{
  bc_struct number;
  char digits[BC_INLINE_BYTES];
} bc_storage;

static bc_storage *
acquire_number (int length, int scale)
{
  bc_storage *storage;
  if (_bc_Free_list != NULL)
    {
      storage = (bc_storage *)_bc_Free_list;
      _bc_Free_list = storage->number.n_next;
    }
  else
    {
      storage = malloc (sizeof(*storage));
      if (storage == NULL) bc_out_of_memory ();
    }
  storage->number.n_sign = PLUS;
  storage->number.n_len = length;
  storage->number.n_scale = scale;
  storage->number.n_refs = 1;
  return storage;
}

/* The caller fills the digits after allocation. */
static bc_num
allocate_digit_buffer (int length, int scale)
{
  bc_storage *storage = acquire_number (length, scale);
  bc_num number = &storage->number;
  const size_t digits = (size_t)(length + scale);
  const size_t bytes = digits + 1;
  number->n_ptr = bytes <= sizeof(storage->digits) ? storage->digits : malloc (bytes);
  if (number->n_ptr == NULL) bc_out_of_memory ();
  number->n_value = number->n_ptr;
  return number;
}

bc_num
bc_new_num (int length, int scale)
{
  bc_num number = allocate_digit_buffer (length, scale);
  memset (number->n_value, 0, length + scale);
  return number;
}

/* Return the record to the free list when the last reference is released. */

void
bc_free_num (bc_num *num)
{
  bc_num number = *num;
  if (number == NULL) return;
  if (--number->n_refs == 0)
    {
      const bc_storage *storage = (const bc_storage *)number;
      if (number->n_ptr != NULL && number->n_ptr != storage->digits)
        free (number->n_ptr);
      number->n_next = _bc_Free_list;
      _bc_Free_list = number;
    }
  *num = NULL;
}


/* Intitialize the number package! */

void
bc_init_numbers (void)
{
  _zero_ = bc_new_num (1,0);
  _one_  = bc_new_num (1,0);
  _one_->n_value[0] = 1;
  _two_  = bc_new_num (1,0);
  _two_->n_value[0] = 2;
}


/* Make a copy of a number!  Just increments the reference count! */

bc_num
bc_copy_num (bc_num num)
{
  num->n_refs++;
  return num;
}


/* Initialize a number NUM by making it a copy of zero. */

void
bc_init_num (bc_num *num)
{
  *num = bc_copy_num (_zero_);
}

/* For many things, we may have leading zeros in a number NUM.
   _bc_rm_leading_zeros just moves the data "value" pointer to the
   correct place and adjusts the length. */

static void
_bc_rm_leading_zeros (bc_num num)
{
  /* We can move n_value to point to the first non zero digit! */
  while (*num->n_value == 0 && num->n_len > 1) {
    num->n_value++;
    num->n_len--;
  }
}


/* Compare two bc numbers.  Return value is 0 if equal, -1 if N1 is less
   than N2 and +1 if N1 is greater than N2.  If USE_SIGN is false, just
   compare the magnitudes. */

static int
_bc_do_compare (bc_num n1, bc_num n2, int use_sign, int ignore_last)
{
  char *n1ptr, *n2ptr;
  int  count;

  /* First, compare signs. */
  if (use_sign && n1->n_sign != n2->n_sign)
    {
      if (n1->n_sign == PLUS)
	return (1);	/* Positive N1 > Negative N2 */
      else
	return (-1);	/* Negative N1 < Positive N1 */
    }

  /* Now compare the magnitude. */
  if (n1->n_len != n2->n_len)
    {
      if (n1->n_len > n2->n_len)
	{
	  /* Magnitude of n1 > n2. */
	  if (!use_sign || n1->n_sign == PLUS)
	    return (1);
	  else
	    return (-1);
	}
      else
	{
	  /* Magnitude of n1 < n2. */
	  if (!use_sign || n1->n_sign == PLUS)
	    return (-1);
	  else
	    return (1);
	}
    }

  /* If we get here, they have the same number of integer digits.
     check the integer part and the equal length part of the fraction. */
  count = n1->n_len + MIN (n1->n_scale, n2->n_scale);
  n1ptr = n1->n_value;
  n2ptr = n2->n_value;

  while ((count > 0) && (*n1ptr == *n2ptr))
    {
      n1ptr++;
      n2ptr++;
      count--;
    }
  if (ignore_last && count == 1 && n1->n_scale == n2->n_scale)
    return (0);
  if (count != 0)
    {
      if (*n1ptr > *n2ptr)
	{
	  /* Magnitude of n1 > n2. */
	  if (!use_sign || n1->n_sign == PLUS)
	    return (1);
	  else
	    return (-1);
	}
      else
	{
	  /* Magnitude of n1 < n2. */
	  if (!use_sign || n1->n_sign == PLUS)
	    return (-1);
	  else
	    return (1);
	}
    }

  /* They are equal up to the last part of the equal part of the fraction. */
  if (n1->n_scale != n2->n_scale)
    {
      if (n1->n_scale > n2->n_scale)
	{
	  for (count = n1->n_scale-n2->n_scale; count>0; count--)
	    if (*n1ptr++ != 0)
	      {
		/* Magnitude of n1 > n2. */
		if (!use_sign || n1->n_sign == PLUS)
		  return (1);
		else
		  return (-1);
	      }
	}
      else
	{
	  for (count = n2->n_scale-n1->n_scale; count>0; count--)
	    if (*n2ptr++ != 0)
	      {
		/* Magnitude of n1 < n2. */
		if (!use_sign || n1->n_sign == PLUS)
		  return (-1);
		else
		  return (1);
	      }
	}
    }

  /* They must be equal! */
  return (0);
}


/* This is the "user callable" routine to compare numbers N1 and N2. */

int
bc_compare (bc_num n1, bc_num n2)
{
  return _bc_do_compare (n1, n2, TRUE, FALSE);
}

/* In some places we need to check if the number is negative. */

char
bc_is_neg (bc_num num)
{
  return num->n_sign == MINUS;
}

/* In some places we need to check if the number NUM is zero. */

char
bc_is_zero (bc_num num)
{
  int  count;
  char *nptr;

  /* Quick check. */
  if (num == _zero_) return TRUE;

  /* Initialize */
  count = num->n_len + num->n_scale;
  nptr = num->n_value;

  /* The check */
  while ((count > 0) && (*nptr++ == 0)) count--;

  if (count != 0)
    return FALSE;
  else
    return TRUE;
}

/* In some places we need to check if the number NUM is almost zero.
   Specifically, all but the last digit is 0 and the last digit is 1.
   Last digit is defined by scale. */

char
bc_is_near_zero (bc_num num, int scale)
{
  int  count;
  char *nptr;

  /* Error checking */
  if (scale > num->n_scale)
    scale = num->n_scale;

  /* Initialize */
  count = num->n_len + scale;
  nptr = num->n_value;

  /* The check */
  while ((count > 0) && (*nptr++ == 0)) count--;

  if (count != 0 && (count != 1 || *--nptr != 1))
    return FALSE;
  else
    return TRUE;
}

#if CHAR_BIT == 8
static uint64_t
reverse_decimal_bytes (uint64_t word)
{
  const uint64_t bytes = UINT64_C (0x00ff00ff00ff00ff);
  const uint64_t pairs = UINT64_C (0x0000ffff0000ffff);
  word = ((word & bytes) << 8) | ((word >> 8) & bytes);
  word = ((word & pairs) << 16) | ((word >> 16) & pairs);
  return (word << 32) | (word >> 32);
}

/* Decimal carry runs from the low byte to the high byte of a word. */
static uint64_t
decimal_word_order (uint64_t word)
{
  const uint64_t one = 1;
  return *(const unsigned char *)&one == 0 ? word : reverse_decimal_bytes (word);
}

static int
add_decimal_word (char *out, const char *left, const char *right, int carry)
{
  uint64_t a, b;
  memcpy (&a, left, sizeof(a));
  memcpy (&b, right, sizeof(b));

  /* Add 246 to each byte so a decimal carry wraps it at 256.
     Bytes that keep their high bit still hold the bias. */
  const uint64_t ones = UINT64_C (0x0101010101010101);
  const uint64_t bias = 256 - BASE;
  const uint64_t biased = decimal_word_order (a) + decimal_word_order (b) + ones * bias + carry;
  const uint64_t kept_bias = ((biased >> 7) & ones) * bias;
  const uint64_t digits = decimal_word_order (biased - kept_bias);
  memcpy (out, &digits, sizeof(digits));
  return (biased >> 63) == 0;
}

static int
subtract_decimal_word (char *out, const char *left, const char *right, int borrow)
{
  uint64_t a, b;
  memcpy (&a, left, sizeof(a));
  memcpy (&b, right, sizeof(b));

  /* A byte that borrows wraps at 256. Adjust it to wrap at 10. */
  const uint64_t ones = UINT64_C (0x0101010101010101);
  const uint64_t difference = decimal_word_order (a) - decimal_word_order (b) - borrow;
  const uint64_t correction = ((difference >> 7) & ones) * (256 - BASE);
  const uint64_t digits = decimal_word_order (difference - correction);
  memcpy (out, &digits, sizeof(digits));
  return (int)(difference >> 63);
}
#endif


/* Perform addition: N1 is added to N2 and the value is
   returned.  The signs of N1 and N2 are ignored.
   SCALE_MIN is to set the minimum scale of the result. */

static bc_num
_bc_do_add (bc_num n1, bc_num n2, int scale_min)
{
  const int scale = MAX (n1->n_scale, n2->n_scale);
  const int common_scale = MIN (n1->n_scale, n2->n_scale);
  const int digits = MAX (n1->n_len, n2->n_len) + 1;
  bc_num sum = allocate_digit_buffer (digits, MAX (scale, scale_min));
  const char *left = n1->n_value + (n1->n_len + common_scale);
  const char *right = n2->n_value + (n2->n_len + common_scale);
  char *out = sum->n_value + digits + scale;
  if (scale_min > scale)
    memset (out, 0, scale_min - scale);

  /* The longer fraction ends in digits that can be copied directly. */
  const int tail = scale - common_scale;
  if (tail > 0)
    {
      out -= tail;
      memcpy (out, n1->n_scale == scale ? left : right, tail);
    }

  int overlap = MIN (n1->n_len, n2->n_len) + common_scale;
  int carry = 0;
#if CHAR_BIT == 8
  const int word_digits = sizeof(uint64_t);
  for (; overlap >= word_digits; overlap -= word_digits)
    {
      left -= word_digits;
      right -= word_digits;
      out -= word_digits;
      carry = add_decimal_word (out, left, right, carry);
    }
#endif
  for (; overlap > 0; --overlap)
    {
      const int value = *--left + *--right + carry;
      carry = value >= BASE;
      *--out = (char)(value - carry * BASE);
    }

  /* Propagate the carry, then copy the rest of the longer integer part. */
  const char *prefix = n1->n_len > n2->n_len ? left : right;
  int remaining = MAX (n1->n_len, n2->n_len) - MIN (n1->n_len, n2->n_len);
  while (carry && remaining > 0)
    {
      const int value = *--prefix + carry;
      carry = value >= BASE;
      *--out = (char)(value - carry * BASE);
      --remaining;
    }
  if (remaining > 0)
    memcpy (out - remaining, prefix - remaining, remaining);

  sum->n_value[0] = (char)carry;
  _bc_rm_leading_zeros (sum);
  return sum;
}


/* Perform subtraction: N2 is subtracted from N1 and the value is
   returned.  The signs of N1 and N2 are ignored.  Also, N1 is
   assumed to be larger than N2.  SCALE_MIN is the minimum scale
   of the result. */

static bc_num
_bc_do_sub (bc_num n1, bc_num n2, int scale_min)
{
  const int scale = MAX (n1->n_scale, n2->n_scale);
  const int common_scale = MIN (n1->n_scale, n2->n_scale);
  const int digits = n1->n_len;
  bc_num diff = allocate_digit_buffer (digits, MAX (scale, scale_min));
  const char *left = n1->n_value + n1->n_len + common_scale;
  const char *right = n2->n_value + n2->n_len + common_scale;
  char *out = diff->n_value + digits + scale;
  if (scale_min > scale)
    memset (out, 0, scale_min - scale);

  /* Only the longer fraction contributes to its trailing digits. */
  const int tail = scale - common_scale;
  int borrow = 0;
#if CHAR_BIT == 8
  const int word_digits = sizeof(uint64_t);
#endif
  if (n1->n_scale > common_scale)
    {
      out -= tail;
      memcpy (out, left, tail);
    }
  else if (tail > 0)
    {
      out -= tail;
      int i = tail;
#if CHAR_BIT == 8
      const char zero[sizeof(uint64_t)] = {0};
      while (i >= word_digits)
        {
          i -= word_digits;
          borrow = subtract_decimal_word (out + i, zero, right + i, borrow);
        }
#endif
      for (--i; i >= 0; --i)
        {
          const int value = -right[i] - borrow;
          borrow = value < 0;
          out[i] = (char)(value + borrow * BASE);
        }
    }

  int overlap = n2->n_len + common_scale;
#if CHAR_BIT == 8
  for (; overlap >= word_digits; overlap -= word_digits)
    {
      left -= word_digits;
      right -= word_digits;
      out -= word_digits;
      borrow = subtract_decimal_word (out, left, right, borrow);
    }
#endif
  for (; overlap > 0; --overlap)
    {
      const int value = *--left - *--right - borrow;
      borrow = value < 0;
      *--out = (char)(value + borrow * BASE);
    }

  /* Propagate the borrow, then copy the rest of the longer integer part. */
  int remaining = n1->n_len - n2->n_len;
  while (borrow && remaining > 0)
    {
      const int value = *--left - borrow;
      borrow = value < 0;
      *--out = (char)(value + borrow * BASE);
      --remaining;
    }
  if (remaining > 0)
    memcpy (out - remaining, left - remaining, remaining);

  _bc_rm_leading_zeros (diff);
  return diff;
}


/* Here is the full subtract routine that takes care of negative numbers.
   N2 is subtracted from N1 and the result placed in RESULT.  SCALE_MIN
   is the minimum scale for the result. */

void
bc_sub (bc_num n1, bc_num n2, bc_num *result, int scale_min)
{
  bc_num diff = NULL;
  int cmp_res;
  int res_scale;

  if (n1->n_sign != n2->n_sign)
    {
      diff = _bc_do_add (n1, n2, scale_min);
      diff->n_sign = n1->n_sign;
    }
  else
    {
      /* subtraction must be done. */
      /* Compare magnitudes. */
      cmp_res = _bc_do_compare (n1, n2, FALSE, FALSE);
      switch (cmp_res)
	{
	case -1:
	  /* n1 is less than n2, subtract n1 from n2. */
	  diff = _bc_do_sub (n2, n1, scale_min);
	  diff->n_sign = (n2->n_sign == PLUS ? MINUS : PLUS);
	  break;
	case  0:
	  /* They are equal! return zero! */
	  res_scale = MAX (scale_min, MAX(n1->n_scale, n2->n_scale));
	  diff = bc_new_num (1, res_scale);
	  break;
	case  1:
	  /* n2 is less than n1, subtract n2 from n1. */
	  diff = _bc_do_sub (n1, n2, scale_min);
	  diff->n_sign = n1->n_sign;
	  break;
	}
    }

  /* Clean up and return. */
  bc_free_num (result);
  *result = diff;
}


/* Here is the full add routine that takes care of negative numbers.
   N1 is added to N2 and the result placed into RESULT.  SCALE_MIN
   is the minimum scale for the result. */

void
bc_add (bc_num n1, bc_num n2, bc_num *result, int scale_min)
{
  bc_num sum = NULL;
  int cmp_res;
  int res_scale;

  if (n1->n_sign == n2->n_sign)
    {
      sum = _bc_do_add (n1, n2, scale_min);
      sum->n_sign = n1->n_sign;
    }
  else
    {
      /* subtraction must be done. */
      cmp_res = _bc_do_compare (n1, n2, FALSE, FALSE);  /* Compare magnitudes. */
      switch (cmp_res)
	{
	case -1:
	  /* n1 is less than n2, subtract n1 from n2. */
	  sum = _bc_do_sub (n2, n1, scale_min);
	  sum->n_sign = n2->n_sign;
	  break;
	case  0:
	  /* They are equal! return zero with the correct scale! */
	  res_scale = MAX (scale_min, MAX(n1->n_scale, n2->n_scale));
	  sum = bc_new_num (1, res_scale);
	  break;
	case  1:
	  /* n2 is less than n1, subtract n2 from n1. */
	  sum = _bc_do_sub (n1, n2, scale_min);
	  sum->n_sign = n1->n_sign;
	}
    }

  /* Clean up and return. */
  bc_free_num (result);
  *result = sum;
}

/* Products and carries in base 10^8 fit in a uint64_t. */
enum
{
  DECIMAL_BLOCK_DIGITS = 8,
  DECIMAL_BLOCK_BASE = 100000000,
  MAX_PACKED_BLOCKS = 32,
  MAX_PACKED_DIGITS = MAX_PACKED_BLOCKS * DECIMAL_BLOCK_DIGITS
};

static uint32_t
pack_full_decimal_block (const char *digits)
{
#if CHAR_BIT == 8
  const uint64_t one = 1;
  uint64_t bytes;
  memcpy (&bytes, digits, sizeof(bytes));
  if (*(const unsigned char *)&one == 0)
    bytes = reverse_decimal_bytes (bytes);

  /* Each byte holds two adjacent digits as a value from 0 to 99. */
  const uint64_t pairs = bytes * 10 + (bytes >> 8);
  const uint64_t mask = UINT64_C (0x000000ff000000ff);
  /* Place the four pairs at their decimal positions in the high word. */
  const uint64_t even = (pairs & mask) * ((UINT64_C (1000000) << 32) + 100);
  const uint64_t odd = ((pairs >> 16) & mask) * ((UINT64_C (10000) << 32) + 1);
  return (uint32_t)((even + odd) >> 32);
#else
  const uint32_t high = (digits[0] * 10 + digits[1]) * 100 + digits[2] * 10 + digits[3];
  const uint32_t low = (digits[4] * 10 + digits[5]) * 100 + digits[6] * 10 + digits[7];
  return high * 10000 + low;
#endif
}

static const uint32_t powers_of_ten[] = {
  1, 10, 100, 1000, 10000, 100000, 1000000, 10000000, DECIMAL_BLOCK_BASE
};

static uint32_t
pack_partial_decimal_block (const char *digits, int length, int width)
{
  uint32_t block = 0;
  int i = 0;
  for (; i + 1 < length; i += 2)
    block = block * 100 + digits[i] * 10 + digits[i + 1];
  if (i < length)
    block = block * 10 + digits[i];
  return width > length ? block * powers_of_ten[width - length] : block;
}

/* Pack digits from most to least significant, padding with zeros as needed. */
static int
pack_decimal_blocks (uint32_t *blocks, const char *digits, int length, int padded_length)
{
  const int count = (padded_length + DECIMAL_BLOCK_DIGITS - 1) / DECIMAL_BLOCK_DIGITS;
  const int first_width = padded_length - (count - 1) * DECIMAL_BLOCK_DIGITS;
  const int available = MIN (length, padded_length);
  int index = 0;
  int pos = 0;
  if (first_width < DECIMAL_BLOCK_DIGITS)
    {
      blocks[index++] = pack_partial_decimal_block (digits, MIN (available, first_width), first_width);
      pos = first_width;
    }
  for (; pos + DECIMAL_BLOCK_DIGITS <= available; pos += DECIMAL_BLOCK_DIGITS)
    blocks[index++] = pack_full_decimal_block (digits + pos);
  if (pos < available)
    blocks[index++] = pack_partial_decimal_block (digits + pos, available - pos, DECIMAL_BLOCK_DIGITS);
  if (index < count)
    memset (blocks + index, 0, (count - index) * sizeof(*blocks));
  return count;
}

/* Store each group of four raw digits, including leading zeros. */
#define DECIMAL_FOUR_TENS(a, b, c) \
  { a, b, c, 0 }, { a, b, c, 1 }, { a, b, c, 2 }, { a, b, c, 3 }, { a, b, c, 4 }, \
  { a, b, c, 5 }, { a, b, c, 6 }, { a, b, c, 7 }, { a, b, c, 8 }, { a, b, c, 9 }
#define DECIMAL_FOUR_HUNDRED(a, b) \
  DECIMAL_FOUR_TENS (a, b, 0), DECIMAL_FOUR_TENS (a, b, 1), DECIMAL_FOUR_TENS (a, b, 2), \
  DECIMAL_FOUR_TENS (a, b, 3), DECIMAL_FOUR_TENS (a, b, 4), DECIMAL_FOUR_TENS (a, b, 5), \
  DECIMAL_FOUR_TENS (a, b, 6), DECIMAL_FOUR_TENS (a, b, 7), DECIMAL_FOUR_TENS (a, b, 8), \
  DECIMAL_FOUR_TENS (a, b, 9)
#define DECIMAL_FOUR_THOUSAND(a) \
  DECIMAL_FOUR_HUNDRED (a, 0), DECIMAL_FOUR_HUNDRED (a, 1), DECIMAL_FOUR_HUNDRED (a, 2), \
  DECIMAL_FOUR_HUNDRED (a, 3), DECIMAL_FOUR_HUNDRED (a, 4), DECIMAL_FOUR_HUNDRED (a, 5), \
  DECIMAL_FOUR_HUNDRED (a, 6), DECIMAL_FOUR_HUNDRED (a, 7), DECIMAL_FOUR_HUNDRED (a, 8), \
  DECIMAL_FOUR_HUNDRED (a, 9)

static const char decimal_groups[10000][4] =
{
  DECIMAL_FOUR_THOUSAND (0), DECIMAL_FOUR_THOUSAND (1), DECIMAL_FOUR_THOUSAND (2),
  DECIMAL_FOUR_THOUSAND (3), DECIMAL_FOUR_THOUSAND (4), DECIMAL_FOUR_THOUSAND (5),
  DECIMAL_FOUR_THOUSAND (6), DECIMAL_FOUR_THOUSAND (7), DECIMAL_FOUR_THOUSAND (8),
  DECIMAL_FOUR_THOUSAND (9)
};

#undef DECIMAL_FOUR_TENS
#undef DECIMAL_FOUR_HUNDRED
#undef DECIMAL_FOUR_THOUSAND

static void
unpack_two_decimal_digits (char *digits, uint32_t value)
{
  memcpy (digits, decimal_groups[value] + 2, 2);
}

static void
unpack_full_decimal_block (char *digits, uint32_t block)
{
  memcpy (digits, decimal_groups[block / 10000], sizeof(decimal_groups[0]));
  memcpy (digits + 4, decimal_groups[block % 10000], sizeof(decimal_groups[0]));
}

/* Copy the low blocks and fill any leading digits with zeros. */
static void
unpack_decimal_blocks (char *digits, int length, const uint32_t *blocks, int count)
{
  const int full_blocks = MIN (count, length / DECIMAL_BLOCK_DIGITS);
  for (int i = 0; i < full_blocks; ++i)
    {
      const uint32_t block = blocks[--count];
      length -= DECIMAL_BLOCK_DIGITS;
      unpack_full_decimal_block (digits + length, block);
    }
  if (length > 0)
    {
      if (count == 0)
        {
          memset (digits, 0, length);
          return;
        }
      uint32_t block = blocks[count - 1];
      for (; length >= 2; block /= 100)
        {
          length -= 2;
          unpack_two_decimal_digits (digits + length, block % 100);
        }
      if (length > 0)
        digits[0] = (char)(block % 10);
    }
}


/* Recursive vs non-recursive multiply crossover ranges. */
#if defined(MULDIGITS)
#include "muldigits.h"
#else
#define MUL_BASE_DIGITS 80
#endif

int mul_base_digits = MUL_BASE_DIGITS;
#define MUL_SMALL_DIGITS mul_base_digits/4

/* Multiply utility routines */

static bc_num
new_sub_num (int length, int scale, char *value)
{
  bc_num temp = &acquire_number (length, scale)->number;
  temp->n_ptr = NULL;
  temp->n_value = value;
  return temp;
}

static void
multiply_by_decimal_block (const char *digits, int length, uint32_t factor,
                           char *result, int result_length)
{
  /* Leave room at the front for the extra digits from the factor. */
  const int offset = result_length - length;
  uint64_t carry = 0;
  while (length >= DECIMAL_BLOCK_DIGITS)
    {
      length -= DECIMAL_BLOCK_DIGITS;
      const uint64_t product = (uint64_t)pack_full_decimal_block (digits + length) * factor + carry;
      unpack_full_decimal_block (result + offset + length, (uint32_t)(product % DECIMAL_BLOCK_BASE));
      carry = product / DECIMAL_BLOCK_BASE;
    }

  /* The partial block and final carry produce at most two blocks. */
  const uint64_t leading = (uint64_t)pack_partial_decimal_block (digits, length, length) * factor + carry;
  const uint32_t blocks[] = { (uint32_t)(leading / DECIMAL_BLOCK_BASE),
                              (uint32_t)(leading % DECIMAL_BLOCK_BASE) };
  unpack_decimal_blocks (result, offset + length, blocks, 2);
}

static void
_bc_simp_mul (bc_num n1, int n1len, bc_num n2, int n2len, bc_num *prod,
              int full_scale)
{
  char *n1ptr, *n2ptr, *pvptr;
  char *n1end, *n2end;         /* To the end of n1 and n2. */
  int indx, sum;
  const int prodlen = n1len + n2len + 1;

  (void)full_scale;

  *prod = bc_new_num (prodlen, 0);

  const int short_length = MIN (n1len, n2len);
  const int long_length = MAX (n1len, n2len);
  if (short_length > 0 && short_length <= DECIMAL_BLOCK_DIGITS
      && long_length >= 2 * DECIMAL_BLOCK_DIGITS)
    {
      const char *short_digits = n1len < n2len ? n1->n_value : n2->n_value;
      const char *long_digits = n1len < n2len ? n2->n_value : n1->n_value;
      const uint32_t factor = pack_partial_decimal_block (short_digits, short_length, short_length);
      multiply_by_decimal_block (long_digits, long_length, factor, (*prod)->n_value, prodlen);
      return;
    }

  n1end = (char *) (n1->n_value + n1len - 1);
  n2end = (char *) (n2->n_value + n2len - 1);
  pvptr = (char *) ((*prod)->n_value + prodlen - 1);
  sum = 0;

  /* Here is the loop... */
  for (indx = 0; indx < prodlen-1; indx++)
    {
      n1ptr = (char *) (n1end - MAX(0, indx-n2len+1));
      n2ptr = (char *) (n2end - MIN(indx, n2len-1));
      while ((n1ptr >= n1->n_value) && (n2ptr <= n2end))
	sum += *n1ptr-- * *n2ptr++;
      *pvptr-- = sum % BASE;
      sum = sum / BASE;
    }
  *pvptr = (char)sum;
}


/* A special adder/subtractor for the recursive divide and conquer
   multiply algorithm.  Note: if sub is called, accum must
   be larger that what is being subtracted.  Also, accum and val
   must have n_scale = 0.  (e.g. they must look like integers. *) */
static void
_bc_shift_addsub (bc_num accum, bc_num val, int shift, int sub)
{
  signed char *accp, *valp;
  int  count, carry;

  count = val->n_len;
  if (val->n_value[0] == 0)
    count--;
  assert (accum->n_len+accum->n_scale >= shift+count);

  /* Set up pointers and others */
  accp = (signed char *)(accum->n_value +
			 accum->n_len + accum->n_scale - shift - 1);
  valp = (signed char *)(val->n_value + val->n_len - 1);
  carry = 0;

  if (sub) {
    /* Subtraction, carry is really borrow. */
    while (count--) {
      *accp = (signed char)(*accp - (*valp-- + carry));
      if (*accp < 0) {
	carry = 1;
        *accp-- += BASE;
      } else {
	carry = 0;
	accp--;
      }
    }
    while (carry) {
      *accp = (signed char)(*accp - carry);
      if (*accp < 0)
	*accp-- += BASE;
      else
	carry = 0;
    }
  } else {
    /* Addition */
    while (count--) {
      *accp = (signed char)(*accp + (*valp-- + carry));
      if (*accp > (BASE-1)) {
	carry = 1;
        *accp-- -= BASE;
      } else {
	carry = 0;
	accp--;
      }
    }
    while (carry) {
      *accp = (signed char)(*accp + carry);
      if (*accp > (BASE-1))
	*accp-- -= BASE;
      else
	carry = 0;
    }
  }
}

/* Recursive divide and conquer multiply algorithm.
   Based on
   Let u = u0 + u1*(b^n)
   Let v = v0 + v1*(b^n)
   Then uv = (B^2n+B^n)*u1*v1 + B^n*(u1-u0)*(v0-v1) + (B^n+1)*u0*v0

   B is the base of storage, number of digits in u1,u0 close to equal.
*/
static void
_bc_rec_mul (bc_num u, int ulen, bc_num v, int vlen, bc_num *prod,
	     int full_scale)
{
  bc_num u0, u1, v0, v1;
  /*int u0len, v0len;*/
  bc_num m1, m2, m3, d1, d2;
  int n, prodlen, m1zero;
  int d1len, d2len;

  /* Base case? */
  if ((ulen+vlen) < mul_base_digits
      || ulen < MUL_SMALL_DIGITS
      || vlen < MUL_SMALL_DIGITS ) {
    _bc_simp_mul (u, ulen, v, vlen, prod, full_scale);
    return;
  }

  /* Calculate n -- the u and v split point in digits. */
  n = (MAX(ulen, vlen)+1) / 2;

  /* Split u and v. */
  if (ulen < n) {
    u1 = bc_copy_num (_zero_);
    u0 = new_sub_num (ulen,0, u->n_value);
  } else {
    u1 = new_sub_num (ulen-n, 0, u->n_value);
    u0 = new_sub_num (n, 0, u->n_value+ulen-n);
  }
  if (vlen < n) {
    v1 = bc_copy_num (_zero_);
    v0 = new_sub_num (vlen,0, v->n_value);
  } else {
    v1 = new_sub_num (vlen-n, 0, v->n_value);
    v0 = new_sub_num (n, 0, v->n_value+vlen-n);
    }
  _bc_rm_leading_zeros (u1);
  _bc_rm_leading_zeros (u0);
  /*u0len = u0->n_len;*/
  _bc_rm_leading_zeros (v1);
  _bc_rm_leading_zeros (v0);
  /*v0len = v0->n_len;*/

  m1zero = bc_is_zero(u1) || bc_is_zero(v1);

  /* Calculate sub results ... */

  bc_init_num(&d1);
  bc_init_num(&d2);
  bc_sub (u1, u0, &d1, 0);
  d1len = d1->n_len;
  bc_sub (v0, v1, &d2, 0);
  d2len = d2->n_len;


  /* Do recursive multiplies and shifted adds. */
  if (m1zero)
    m1 = bc_copy_num (_zero_);
  else
    _bc_rec_mul (u1, u1->n_len, v1, v1->n_len, &m1, 0);

  if (bc_is_zero(d1) || bc_is_zero(d2))
    m2 = bc_copy_num (_zero_);
  else
    _bc_rec_mul (d1, d1len, d2, d2len, &m2, 0);

  if (bc_is_zero(u0) || bc_is_zero(v0))
    m3 = bc_copy_num (_zero_);
  else
    _bc_rec_mul (u0, u0->n_len, v0, v0->n_len, &m3, 0);

  /* Initialize product */
  prodlen = ulen+vlen+1;
  *prod = bc_new_num(prodlen, 0);

  if (!m1zero) {
    _bc_shift_addsub (*prod, m1, 2*n, 0);
    _bc_shift_addsub (*prod, m1, n, 0);
  }
  _bc_shift_addsub (*prod, m3, n, 0);
  _bc_shift_addsub (*prod, m3, 0, 0);
  _bc_shift_addsub (*prod, m2, n, d1->n_sign != d2->n_sign);

  /* Now clean up! */
  bc_free_num (&u1);
  bc_free_num (&u0);
  bc_free_num (&v1);
  bc_free_num (&m1);
  bc_free_num (&v0);
  bc_free_num (&m2);
  bc_free_num (&m3);
  bc_free_num (&d1);
  bc_free_num (&d2);
}

/* At most one product per factor block contributes to each diagonal.
   The sum of those products and the carry must all fit in uint64_t. */
_Static_assert (UINT64_MAX / DECIMAL_BLOCK_BASE / DECIMAL_BLOCK_BASE >= MAX_PACKED_BLOCKS,
                "packed multiplication must fit in uint64_t");

static void
square_packed_blocks (uint32_t *product, const uint32_t *blocks, int length)
{
  uint64_t carry = 0;
  for (int diagonal = 2 * length - 2; diagonal >= 0; --diagonal)
    {
      const int first = MAX (0, diagonal - length + 1);
      const int middle = (diagonal + 1) / 2;
      /* Compute each pair of different blocks once and count it twice. */
      uint64_t cross = 0;
      for (int i = first; i < middle; ++i)
        cross += (uint64_t)blocks[i] * blocks[diagonal - i];
      uint64_t sum = carry + 2 * cross;
      if (diagonal % 2 == 0)
        sum += (uint64_t)blocks[middle] * blocks[middle];
      product[diagonal + 1] = (uint32_t)(sum % DECIMAL_BLOCK_BASE);
      carry = sum / DECIMAL_BLOCK_BASE;
    }
  product[0] = (uint32_t)carry;
}

static bc_num
multiply_packed (const bc_struct *n1, int n1len, const bc_struct *n2, int n2len,
                 int discarded_digits)
{
  uint32_t left[MAX_PACKED_BLOCKS];
  uint32_t product[2 * MAX_PACKED_BLOCKS];
  const int left_blocks = pack_decimal_blocks (left, n1->n_value, n1len, n1len);
  int product_blocks;
  if (n1 == n2)
    {
      product_blocks = 2 * left_blocks;
      square_packed_blocks (product, left, left_blocks);
    }
  else
    {
      uint32_t right[MAX_PACKED_BLOCKS];
      const int right_blocks = pack_decimal_blocks (right, n2->n_value, n2len, n2len);
      product_blocks = left_blocks + right_blocks;
      uint64_t carry = 0;
      for (int diagonal = product_blocks - 2; diagonal >= 0; --diagonal)
        {
          const int first = MAX (0, diagonal - right_blocks + 1);
          const int last = MIN (diagonal, left_blocks - 1);
          uint64_t sum = carry;
          for (int i = first; i <= last; ++i)
            sum += (uint64_t)left[i] * right[diagonal - i];
          product[diagonal + 1] = (uint32_t)(sum % DECIMAL_BLOCK_BASE);
          carry = sum / DECIMAL_BLOCK_BASE;
        }
      product[0] = (uint32_t)carry;
    }

  /* Use every block for carry, and unpack only the digits the caller keeps. */
  const int output_length = n1len + n2len + 1 - discarded_digits;
  const int kept_blocks = product_blocks - discarded_digits / DECIMAL_BLOCK_DIGITS;
  const int partial_digits = discarded_digits % DECIMAL_BLOCK_DIGITS;
  bc_num result = allocate_digit_buffer (output_length, 0);
  if (partial_digits == 0)
    unpack_decimal_blocks (result->n_value, output_length, product, kept_blocks);
  else
    {
      const int tail_digits = DECIMAL_BLOCK_DIGITS - partial_digits;
      const int leading_digits = output_length - tail_digits;
      char tail[DECIMAL_BLOCK_DIGITS];
      unpack_full_decimal_block (tail, product[kept_blocks - 1]);
      memcpy (result->n_value + leading_digits, tail, tail_digits);
      unpack_decimal_blocks (result->n_value, leading_digits, product, kept_blocks - 1);
    }
  return result;
}


/* The multiply routine.  N2 times N1 is put int PROD with the scale of
   the result being MIN(N2 scale+N1 scale, MAX (SCALE, N2 scale, N1 scale)).
   */

void
bc_multiply (bc_num n1, bc_num n2, bc_num *prod, int scale)
{
  bc_num pval;
  int len1, len2;
  int full_scale, prod_scale;

  /* Initialize things. */
  len1 = n1->n_len + n1->n_scale;
  len2 = n2->n_len + n2->n_scale;
  full_scale = n1->n_scale + n2->n_scale;
  prod_scale = MIN(full_scale,MAX(scale,MAX(n1->n_scale,n2->n_scale)));

  /* Do the multiply */
  if (len1 > DECIMAL_BLOCK_DIGITS && len2 > DECIMAL_BLOCK_DIGITS
      && len1 <= MAX_PACKED_DIGITS && len2 <= MAX_PACKED_DIGITS)
    pval = multiply_packed (n1, len1, n2, len2, full_scale - prod_scale);
  else
    _bc_rec_mul (n1, len1, n2, len2, &pval, full_scale);

  /* Assign to prod and clean up the number. */
  pval->n_sign = ( n1->n_sign == n2->n_sign ? PLUS : MINUS );
  pval->n_value = pval->n_ptr;
  pval->n_len = len2 + len1 + 1 - full_scale;
  pval->n_scale = prod_scale;
  _bc_rm_leading_zeros (pval);
  if (bc_is_zero (pval))
    pval->n_sign = PLUS;
  bc_free_num (prod);
  *prod = pval;
}

/* Some utility routines for the divide:  First a one digit multiply.
   NUM (with SIZE digits) is multiplied by DIGIT and the result is
   placed into RESULT.  It is written so that NUM and RESULT can be
   the same pointers.  */

static void
_one_mult (unsigned char *num, int size, int digit, unsigned char *result)
{
  int carry, value;
  unsigned char *nptr, *rptr;

  if (digit == 0)
    memset (result, 0, size);
  else
    {
      if (digit == 1)
	memcpy (result, num, size);
      else
	{
	  /* Initialize */
	  nptr = (unsigned char *) (num+size-1);
	  rptr = (unsigned char *) (result+size-1);
	  carry = 0;

	  while (size-- > 0)
	    {
	      value = *nptr-- * digit + carry;
	      *rptr-- = value % BASE;
	      carry = value / BASE;
	    }

	  if (carry != 0) *rptr = (unsigned char)carry;
	}
    }
}


static uint32_t
scale_decimal_blocks (uint32_t *blocks, int length, uint32_t factor)
{
  uint64_t carry = 0;
  for (int i = length - 1; i >= 0; --i)
    {
      const uint64_t product = (uint64_t)blocks[i] * factor + carry;
      blocks[i] = (uint32_t)(product % DECIMAL_BLOCK_BASE);
      carry = product / DECIMAL_BLOCK_BASE;
    }
  return (uint32_t)carry;
}

/* One step of Knuth's long division. The leading divisor block is at
   least half the base, so the estimate needs at most two corrections. */
static uint32_t
divide_decimal_block (uint32_t *dividend, const uint32_t *divisor, int length)
{
  const uint64_t prefix = (uint64_t)dividend[0] * DECIMAL_BLOCK_BASE + dividend[1];
  uint64_t quotient = prefix / divisor[0];
  const uint64_t remainder = prefix % divisor[0];
  /* Keep the leading remainder as the quotient estimate is corrected. */
  int64_t leading_remainder = (int64_t)(remainder * DECIMAL_BLOCK_BASE + dividend[2])
                              - (int64_t)(quotient * divisor[1]);
  while (quotient >= DECIMAL_BLOCK_BASE || leading_remainder < 0)
    {
      --quotient;
      leading_remainder += (int64_t)divisor[0] * DECIMAL_BLOCK_BASE + divisor[1];
    }
  if (quotient == 0)
    return 0;

  /* Compute each local borrow before applying the previous block's borrow. */
  int high = 0;
  int previous_borrow = 0;
  uint32_t provisional_digits = 0;
  for (int i = length - 1; i >= 2; --i)
    {
      const uint64_t product = quotient * divisor[i];
      const int difference = (int)dividend[i + 1] - (int)(product % DECIMAL_BLOCK_BASE) - high;
      const int local_borrow = (difference < 0) + (difference < -DECIMAL_BLOCK_BASE);
      const uint32_t digit = (uint32_t)(difference + local_borrow * DECIMAL_BLOCK_BASE - previous_borrow);
      dividend[i + 1] = digit;
      provisional_digits |= digit;
      previous_borrow = local_borrow;
      high = (int)(product / DECIMAL_BLOCK_BASE);
    }

  /* A negative digit sets bit 31 when stored as uint32_t.
     Fix those digits and propagate their borrow when needed. */
  uint32_t correction = 0;
  if (provisional_digits >> 31)
    for (int i = length; i > 2; --i)
      {
        const uint32_t digit = dividend[i] - correction;
        correction = digit >= DECIMAL_BLOCK_BASE;
        dividend[i] = digit + correction * DECIMAL_BLOCK_BASE;
      }

  /* The estimate already accounts for the two leading divisor blocks. */
  leading_remainder -= (int64_t)high + previous_borrow + correction;
  const int add_back = leading_remainder < 0;
  const int64_t pair_base = (int64_t)DECIMAL_BLOCK_BASE * DECIMAL_BLOCK_BASE;
  const uint64_t leading_digits = (uint64_t)(leading_remainder + add_back * pair_base);
  dividend[1] = (uint32_t)(leading_digits / DECIMAL_BLOCK_BASE);
  dividend[2] = (uint32_t)(leading_digits % DECIMAL_BLOCK_BASE);

  /* If the product was too large, add the divisor back once. */
  if (add_back)
    {
      --quotient;
      uint32_t add_carry = 0;
      for (int i = length - 1; i >= 0; --i)
        {
          const uint32_t sum = dividend[i + 1] + divisor[i] + add_carry;
          add_carry = sum >= DECIMAL_BLOCK_BASE;
          dividend[i + 1] = sum - (add_carry ? DECIMAL_BLOCK_BASE : 0);
        }
    }
  return (uint32_t)quotient;
}

static uint32_t
divide_short_block (uint64_t *remainder, uint32_t input, uint32_t base, uint32_t divisor)
{
  const uint64_t value = *remainder * base + input;
  const uint32_t quotient = (uint32_t)(value / divisor);
  *remainder = value - (uint64_t)quotient * divisor;
  return quotient;
}

static void
divide_short_block_pair (char *out, uint64_t *remainder, uint64_t input, uint32_t divisor)
{
  const uint64_t pair_base = (uint64_t)DECIMAL_BLOCK_BASE * DECIMAL_BLOCK_BASE;
  const uint64_t value = *remainder * pair_base + input;
  const uint64_t quotient = value / divisor;
  *remainder = value - quotient * divisor;
  unpack_full_decimal_block (out, (uint32_t)(quotient / DECIMAL_BLOCK_BASE));
  unpack_full_decimal_block (out + DECIMAL_BLOCK_DIGITS, (uint32_t)(quotient % DECIMAL_BLOCK_BASE));
}

static bc_num
divide_short_packed (const bc_struct *dividend, uint32_t divisor, int scaled_digits,
                     int integer_digits, int scale)
{
  bc_num result = allocate_digit_buffer (integer_digits, scale);
  char *out = result->n_value;
  const char *digits = dividend->n_value;
  const int available = MIN (dividend->n_len + dividend->n_scale, scaled_digits);
  const int output_digits = MIN (integer_digits + scale, scaled_digits);
  const int padding = integer_digits + scale - output_digits;
  if (padding > 0)
    {
      memset (out, 0, padding);
      out += padding;
    }

  /* Any input before the first quotient digit is smaller than the divisor. */
  int pos = scaled_digits - output_digits;
  uint64_t remainder = pack_partial_decimal_block (digits, MIN (available, pos), pos);
  const int leading = output_digits % DECIMAL_BLOCK_DIGITS;
  if (leading > 0)
    {
      const int readable = MIN (available - pos, leading);
      const uint32_t input = readable > 0 ? pack_partial_decimal_block (digits + pos, readable, leading) : 0;
      const uint32_t block = divide_short_block (&remainder, input, powers_of_ten[leading], divisor);
      unpack_decimal_blocks (out, leading, &block, 1);
      pos += leading;
      out += leading;
    }

  const uint64_t pair_base = (uint64_t)DECIMAL_BLOCK_BASE * DECIMAL_BLOCK_BASE;
  const int pair_digits = 2 * DECIMAL_BLOCK_DIGITS;
  /* A small divisor lets two input blocks fit in one uint64_t division. */
  if (divisor <= UINT64_MAX / pair_base)
    for (; pos + pair_digits <= available; pos += pair_digits)
      {
        const uint64_t first = pack_full_decimal_block (digits + pos);
        const uint32_t second = pack_full_decimal_block (digits + pos + DECIMAL_BLOCK_DIGITS);
        divide_short_block_pair (out, &remainder, first * DECIMAL_BLOCK_BASE + second, divisor);
        out += pair_digits;
      }

  for (; pos + DECIMAL_BLOCK_DIGITS <= available; pos += DECIMAL_BLOCK_DIGITS)
    {
      const uint32_t input = pack_full_decimal_block (digits + pos);
      const uint32_t block = divide_short_block (&remainder, input, DECIMAL_BLOCK_BASE, divisor);
      unpack_full_decimal_block (out, block);
      out += DECIMAL_BLOCK_DIGITS;
    }
  if (pos < available)
    {
      const uint32_t input = pack_partial_decimal_block (digits + pos, available - pos, DECIMAL_BLOCK_DIGITS);
      const uint32_t block = divide_short_block (&remainder, input, DECIMAL_BLOCK_BASE, divisor);
      unpack_full_decimal_block (out, block);
      pos += DECIMAL_BLOCK_DIGITS;
      out += DECIMAL_BLOCK_DIGITS;
    }
  /* Once the remainder reaches zero, the rest of the quotient is padding. */
  for (; pos < scaled_digits && remainder != 0; pos += DECIMAL_BLOCK_DIGITS)
    {
      const uint32_t block = divide_short_block (&remainder, 0, DECIMAL_BLOCK_BASE, divisor);
      unpack_full_decimal_block (out, block);
      out += DECIMAL_BLOCK_DIGITS;
    }
  if (pos < scaled_digits)
    memset (out, 0, scaled_digits - pos);
  return result;
}

/* Divide the digit strings as integers, with the dividend adjusted
   to the requested quotient scale. Discarding extra digits on the right
   is exact because division truncates the quotient toward zero. */
static bc_num
divide_packed (const bc_struct *dividend, const bc_struct *divisor, int scaled_digits,
               int divisor_digits, int scale)
{
  const int integer_digits = MAX (1, dividend->n_len - divisor->n_len + 1);
  if (divisor_digits <= DECIMAL_BLOCK_DIGITS)
    {
      const uint32_t block = pack_partial_decimal_block (divisor->n_value, divisor_digits, divisor_digits);
      return divide_short_packed (dividend, block, scaled_digits, integer_digits, scale);
    }

  /* The first numerator block holds the carry from scaling. */
  uint32_t numerator[2 * MAX_PACKED_BLOCKS + 1];
  uint32_t denominator[MAX_PACKED_BLOCKS];
  const int denominator_blocks = pack_decimal_blocks (denominator, divisor->n_value,
                                                       divisor_digits, divisor_digits);
  const int numerator_blocks = pack_decimal_blocks (numerator + 1, dividend->n_value,
                                                     dividend->n_len + dividend->n_scale,
                                                     scaled_digits);

  /* Each division step leaves its first block free for the quotient. */
  const int quotient_blocks = numerator_blocks - denominator_blocks + 1;
  numerator[0] = 0;
  const uint32_t factor = DECIMAL_BLOCK_BASE / (denominator[0] + 1);
  if (factor != 1)
    {
      scale_decimal_blocks (denominator, denominator_blocks, factor);
      numerator[0] = scale_decimal_blocks (numerator + 1, numerator_blocks, factor);
    }

  for (int i = 0; i < quotient_blocks; ++i)
    numerator[i] = divide_decimal_block (numerator + i, denominator, denominator_blocks);

  bc_num result = allocate_digit_buffer (integer_digits, scale);
  unpack_decimal_blocks (result->n_value, integer_digits + scale, numerator, quotient_blocks);
  return result;
}

static void
store_quotient (bc_num dividend, bc_num divisor, bc_num *quot, bc_num result)
{
  if (dividend->n_sign != divisor->n_sign && !bc_is_zero (result))
    result->n_sign = MINUS;
  _bc_rm_leading_zeros (result);
  bc_free_num (quot);
  *quot = result;
}


/* The full division routine. This computes N1 / N2.  It returns
   0 if the division is ok and the result is in QUOT.  The number of
   digits after the decimal point is SCALE. It returns -1 if division
   by zero is tried.  The algorithm is found in Knuth Vol 2. p237. */

int
bc_divide (bc_num n1, bc_num n2, bc_num *quot, int scale)
{
  bc_num qval;
  unsigned char *num1, *num2;
  unsigned char *ptr1, *ptr2, *n2ptr, *qptr;
  int  scale1, val;
  unsigned int  len1, len2, scale2, qdigits, extra, count;
  unsigned int  qdig, qguess, borrow, carry;
  unsigned char *mval;
  char zero;
  unsigned int  norm;

  /* Test for divide by zero. */
  if (bc_is_zero (n2)) return -1;

  /* Test for divide by 1.  If it is we must truncate. */
  if (n2->n_scale == 0)
    {
      if (n2->n_len == 1 && *n2->n_value == 1)
	{
	  qval = bc_new_num (n1->n_len, scale);
	  qval->n_sign = (n1->n_sign == n2->n_sign ? PLUS : MINUS);
	  memset (&qval->n_value[n1->n_len],0,scale);
	  memcpy (qval->n_value, n1->n_value,
		  n1->n_len + MIN(n1->n_scale,scale));
	  bc_free_num (quot);
	  *quot = qval;
          return 0;  /* bug fix Wolf Lammen */
	}
    }

  /* Set up the divide.  Move the decimal point on n1 by n2's scale.
     Remember, zeros on the end of num2 are wasted effort for dividing. */
  scale2 = n2->n_scale;
  n2ptr = (unsigned char *) n2->n_value+n2->n_len+scale2-1;
  while ((scale2 > 0) && (*n2ptr-- == 0)) scale2--;

  len1 = n1->n_len + scale2;
  len2 = n2->n_len + scale2;

  /* Use packed division when the operands fit the stack buffers. */
  const int64_t dividend_digits = (int64_t)len1 + scale;
  if (len2 != 0 && len2 <= MAX_PACKED_DIGITS
      && scale >= 0 && dividend_digits >= len2 && dividend_digits <= 2 * MAX_PACKED_DIGITS
      && *n2->n_value != 0)
    {
      qval = divide_packed (n1, n2, (int)dividend_digits, (int)len2, scale);
      store_quotient (n1, n2, quot, qval);
      return 0;
    }

  scale1 = n1->n_scale - scale2;
  if (scale1 < scale)
    extra = scale - scale1;
  else
    extra = 0;
  num1 = (unsigned char *) malloc (n1->n_len+n1->n_scale+extra+2);
  if (num1 == NULL) bc_out_of_memory();
  memset (num1, 0, n1->n_len+n1->n_scale+extra+2);
  memcpy (num1+1, n1->n_value, n1->n_len+n1->n_scale);

  num2 = (unsigned char *) malloc (len2+1);
  if (num2 == NULL) bc_out_of_memory();
  memcpy (num2, n2->n_value, len2);
  *(num2+len2) = 0;
  n2ptr = num2;
  while (*n2ptr == 0)
    {
      n2ptr++;
      len2--;
    }

  /* Calculate the number of quotient digits. */
  if (len2 > len1+scale)
    {
      qdigits = scale+1;
      zero = TRUE;
    }
  else
    {
      zero = FALSE;
      if (len2>len1)
	qdigits = scale+1;  	/* One for the zero integer part. */
      else
	qdigits = len1-len2+scale+1;
    }

  /* Allocate and zero the storage for the quotient. */
  qval = bc_new_num (qdigits-scale,scale);
  memset (qval->n_value, 0, qdigits);

  /* Allocate storage for the temporary storage mval. */
  mval = (unsigned char *) malloc (len2+1);
  if (mval == NULL) bc_out_of_memory ();

  /* Now for the full divide algorithm. */
  if (!zero)
    {
      /* Normalize */
      norm =  10 / ((int)*n2ptr + 1);
      if (norm != 1)
	{
	  _one_mult (num1, len1+scale1+extra+1, norm, num1);
	  _one_mult (n2ptr, len2, norm, n2ptr);
	}

      /* Initialize divide loop. */
      qdig = 0;
      if (len2 > len1)
	qptr = (unsigned char *) qval->n_value+len2-len1;
      else
	qptr = (unsigned char *) qval->n_value;

      /* Loop */
      while (qdig <= len1+scale-len2)
	{
	  /* Calculate the quotient digit guess. */
	  if (*n2ptr == num1[qdig])
	    qguess = 9;
	  else
	    qguess = (num1[qdig]*10 + num1[qdig+1]) / *n2ptr;

	  /* Test qguess. */
	  if (n2ptr[1]*qguess >
	      (num1[qdig]*10 + num1[qdig+1] - *n2ptr*qguess)*10
	       + num1[qdig+2])
	    {
	      qguess--;
	      /* And again. */
	      if (n2ptr[1]*qguess >
		  (num1[qdig]*10 + num1[qdig+1] - *n2ptr*qguess)*10
		  + num1[qdig+2])
		qguess--;
	    }

	  /* Multiply and subtract. */
	  borrow = 0;
	  if (qguess != 0)
	    {
	      *mval = 0;
	      _one_mult (n2ptr, len2, qguess, mval+1);
	      ptr1 = (unsigned char *) num1+qdig+len2;
	      ptr2 = (unsigned char *) mval+len2;
	      for (count = 0; count < len2+1; count++)
		{
		  val = (int) *ptr1 - (int) *ptr2-- - borrow;
		  if (val < 0)
		    {
		      val += 10;
		      borrow = 1;
		    }
		  else
		    borrow = 0;
		  *ptr1-- = (unsigned char)val;
		}
	    }

	  /* Test for negative result. */
	  if (borrow == 1)
	    {
	      qguess--;
	      ptr1 = (unsigned char *) num1+qdig+len2;
	      ptr2 = (unsigned char *) n2ptr+len2-1;
	      carry = 0;
	      for (count = 0; count < len2; count++)
		{
		  val = (int) *ptr1 + (int) *ptr2-- + carry;
		  if (val > 9)
		    {
		      val -= 10;
		      carry = 1;
		    }
		  else
		    carry = 0;
		  *ptr1-- = (unsigned char)val;
		}
	      if (carry == 1) *ptr1 = (*ptr1 + 1) % 10;
	    }

	  /* We now know the quotient digit. */
	  *qptr++ = (unsigned char)qguess;
	  qdig++;
	}
    }

  /* Clean up and return the number. */
  store_quotient (n1, n2, quot, qval);

  /* Clean up temporary storage. */
  free (mval);
  free (num1);
  free (num2);

  return 0;	/* Everything is OK. */
}


/* Division *and* modulo for numbers.  This computes both NUM1 / NUM2 and
   NUM1 % NUM2  and puts the results in QUOT and REM, except that if QUOT
   is NULL then that store will be omitted.
 */

int
bc_divmod (bc_num num1, bc_num num2, bc_num *quot, bc_num *rem, int scale)
{
  bc_num quotient = NULL;
  bc_num temp;
  int rscale;

  /* Check for correct numbers. */
  if (bc_is_zero (num2)) return -1;

  /* Calculate final scale. */
  rscale = MAX (num1->n_scale, num2->n_scale+scale);
  bc_init_num(&temp);

  /* Calculate it. */
  bc_divide (num1, num2, &temp, scale);
  if (quot)
    quotient = bc_copy_num (temp);
  bc_multiply (temp, num2, &temp, rscale);
  bc_sub (num1, temp, rem, rscale);
  bc_free_num (&temp);

  if (quot)
    {
      bc_free_num (quot);
      *quot = quotient;
    }

  return 0;	/* Everything is OK. */
}


/* Modulo for numbers.  This computes NUM1 % NUM2  and puts the
   result in RESULT.   */

int
bc_modulo (bc_num num1, bc_num num2, bc_num *result, int scale)
{
  return bc_divmod (num1, num2, NULL, result, scale);
}

/* Raise BASE to the EXPO power, reduced modulo MOD.  The result is
   placed in RESULT.  If a EXPO is not an integer,
   only the integer part is used.  */

int
bc_raisemod (bc_num base, bc_num expo, bc_num mod, bc_num *result, int scale)
{
  bc_num power, exponent, parity, temp;
  int rscale;

  /* Check for correct numbers. */
  if (bc_is_zero(mod)) return -1;
  if (bc_is_neg(expo)) return -1;

  /* Set initial values.  */
  power = bc_copy_num (base);
  exponent = bc_copy_num (expo);
  temp = bc_copy_num (_one_);
  bc_init_num(&parity);

  /* Check the base for scale digits. */
  if (base->n_scale != 0)
      bc_rt_warn ("non-zero scale in base");

  /* Check the exponent for scale digits. */
  if (exponent->n_scale != 0)
    {
      bc_rt_warn ("non-zero scale in exponent");
      bc_divide (exponent, _one_, &exponent, 0); /*truncate */
    }

  /* Check the modulus for scale digits. */
  if (mod->n_scale != 0)
      bc_rt_warn ("non-zero scale in modulus");

  /* Do the calculation. */
  rscale = MAX(scale, base->n_scale);
  while ( !bc_is_zero(exponent) )
    {
      (void) bc_divmod (exponent, _two_, &exponent, &parity, 0);
      if ( !bc_is_zero(parity) )
	{
	  bc_multiply (temp, power, &temp, rscale);
	  (void) bc_modulo (temp, mod, &temp, scale);
	}

      bc_multiply (power, power, &power, rscale);
      (void) bc_modulo (power, mod, &power, scale);
    }

  /* Assign the value. */
  bc_free_num (&power);
  bc_free_num (&exponent);
  bc_free_num (result);
  *result = temp;
  return 0;	/* Everything is OK. */
}

/* Raise NUM1 to the NUM2 power.  The result is placed in RESULT.
   Maximum exponent is LONG_MAX.  If a NUM2 is not an integer,
   only the integer part is used.  */

void
bc_raise (bc_num num1, bc_num num2, bc_num *result, int scale)
{
   bc_num temp, power;
   long exponent;
   int rscale;
   int pwrscale;
   int calcscale;
   char neg;

   /* Check the exponent for scale digits and convert to a long. */
   if (num2->n_scale != 0)
     bc_rt_warn ("non-zero scale in exponent");
   exponent = bc_num2long (num2);
   if (exponent == 0 && (num2->n_len > 1 || num2->n_value[0] != 0))
       bc_rt_error ("exponent too large in raise");

   /* Special case if exponent is a zero. */
   if (exponent == 0)
     {
       bc_free_num (result);
       *result = bc_copy_num (_one_);
       return;
     }

   /* Other initializations. */
   if (exponent < 0)
     {
       neg = TRUE;
       exponent = -exponent;
       rscale = scale;
     }
   else
     {
       neg = FALSE;
       rscale = MIN (num1->n_scale*exponent, MAX(scale, num1->n_scale));
     }

   /* Set initial value of temp.  */
   power = bc_copy_num (num1);
   pwrscale = num1->n_scale;
   while ((exponent & 1) == 0)
     {
       pwrscale = 2*pwrscale;
       bc_multiply (power, power, &power, pwrscale);
       exponent = exponent >> 1;
     }
   temp = bc_copy_num (power);
   calcscale = pwrscale;
   exponent = exponent >> 1;

   /* Do the calculation. */
   while (exponent > 0)
     {
       pwrscale = 2*pwrscale;
       bc_multiply (power, power, &power, pwrscale);
       if ((exponent & 1) == 1) {
	 calcscale = pwrscale + calcscale;
	 bc_multiply (temp, power, &temp, calcscale);
       }
       exponent = exponent >> 1;
     }

   /* Assign the value. */
   if (neg)
     {
       bc_divide (_one_, temp, result, rscale);
       bc_free_num (&temp);
     }
   else
     {
       bc_free_num (result);
       *result = temp;
       if ((*result)->n_scale > rscale)
	 (*result)->n_scale = rscale;
     }
   bc_free_num (&power);
}

/* Take the square root NUM and return it in NUM with SCALE digits
   after the decimal place. */

int
bc_sqrt (bc_num *num, int scale)
{
  int rscale, cmp_res, done;
  int cscale;
  bc_num guess, guess1, point5, diff;

  /* Initial checks. */
  cmp_res = bc_compare (*num, _zero_);
  if (cmp_res < 0)
    return 0;		/* error */
  else
    {
      if (cmp_res == 0)
	{
	  bc_free_num (num);
	  *num = bc_copy_num (_zero_);
	  return 1;
	}
    }
  cmp_res = bc_compare (*num, _one_);
  if (cmp_res == 0)
    {
      bc_free_num (num);
      *num = bc_copy_num (_one_);
      return 1;
    }

  /* Initialize the variables. */
  rscale = MAX (scale, (*num)->n_scale);
  bc_init_num(&guess);
  bc_init_num(&guess1);
  bc_init_num(&diff);
  point5 = bc_new_num (1,1);
  point5->n_value[1] = 5;


  /* Calculate the initial guess. */
  if (cmp_res < 0)
    {
      /* The number is between 0 and 1.  Guess should start at 1. */
      guess = bc_copy_num (_one_);
      cscale = (*num)->n_scale;
    }
  else
    {
      /* The number is greater than 1.  Guess should start at 10^(exp/2). */
      bc_int2num (&guess,10);

      bc_int2num (&guess1,(*num)->n_len);
      bc_multiply (guess1, point5, &guess1, 0);
      guess1->n_scale = 0;
      bc_raise (guess, guess1, &guess, 0);
      bc_free_num (&guess1);
      cscale = 3;
    }

  /* Find the square root using Newton's algorithm. */
  done = FALSE;
  while (!done)
    {
      bc_free_num (&guess1);
      guess1 = bc_copy_num (guess);
      bc_divide (*num, guess, &guess, cscale);
      bc_add (guess, guess1, &guess, 0);
      bc_multiply (guess, point5, &guess, cscale);
      bc_sub (guess, guess1, &diff, cscale+1);
      if (bc_is_near_zero (diff, cscale))
	{
	  if (cscale < rscale+1)
	    cscale = MIN (cscale*3, rscale+1);
	  else
	    done = TRUE;
	}
    }

  /* Assign the number and clean up. */
  bc_free_num (num);
  bc_divide (guess,_one_,num,rscale);
  bc_free_num (&guess);
  bc_free_num (&guess1);
  bc_free_num (&point5);
  bc_free_num (&diff);
  return 1;
}


/* The following routines provide output for bcd numbers package
   using the rules of POSIX bc for output. */

/* This structure is used for saving digits in the conversion process. */
typedef struct stk_rec {
	long  digit;
	struct stk_rec *next;
} stk_rec;

/* The reference string for digits. */
static char ref_str[] = "0123456789ABCDEF";


/* A special output routine for "multi-character digits."  Exactly
   SIZE characters must be output for the value VAL.  If SPACE is
   non-zero, we must output one space before the number.  OUT_CHAR
   is the actual routine for writing the characters. */

void
bc_out_long (long val, int size, int space, void (*out_char)(int))
{
  char digits[40];
  int len, ix;

  if (space) (*out_char) (' ');
  sprintf (digits, "%ld", val);
  len = (int)strlen (digits);
  while (size > len)
    {
      (*out_char) ('0');
      size--;
    }
  for (ix=0; ix < len; ix++)
    (*out_char) (digits[ix]);
}

/* Output of a bcd number.  NUM is written in base O_BASE using OUT_CHAR
   as the routine to do the actual output of the characters. */

void
bc_out_num (bc_num num, int o_base, void (*out_char)(int), int leading_zero)
{
  char *nptr;
  int  index, fdigit, pre_space;
  stk_rec *digits, *temp;
  bc_num int_part, frac_part, base, cur_dig, t_num, max_o_digit;

  /* The negative sign if needed. */
  if (num->n_sign == MINUS) (*out_char) ('-');

  /* Output the number. */
  if (bc_is_zero (num))
    (*out_char) ('0');
  else
    if (o_base == 10)
      {
	/* The number is in base 10, do it the fast way. */
	nptr = num->n_value;
	if (num->n_len > 1 || *nptr != 0)
	  for (index=num->n_len; index>0; index--)
	    (*out_char) (BCD_CHAR(*nptr++));
	else
	  nptr++;

	if (leading_zero && bc_is_zero (num))
	  (*out_char) ('0');

	/* Now the fraction. */
	if (num->n_scale > 0)
	  {
	    (*out_char) ('.');
	    for (index=0; index<num->n_scale; index++)
	      (*out_char) (BCD_CHAR(*nptr++));
	  }
      }
    else
      {
	/* special case ... */
	if (leading_zero && bc_is_zero (num))
	  (*out_char) ('0');

	/* The number is some other base. */
	digits = NULL;
	bc_init_num (&int_part);
	bc_divide (num, _one_, &int_part, 0);
	bc_init_num (&frac_part);
	bc_init_num (&cur_dig);
	bc_init_num (&base);
	bc_sub (num, int_part, &frac_part, 0);
	/* Make the INT_PART and FRAC_PART positive. */
	int_part->n_sign = PLUS;
	frac_part->n_sign = PLUS;
	bc_int2num (&base, o_base);
	bc_init_num (&max_o_digit);
	bc_int2num (&max_o_digit, o_base-1);


	/* Get the digits of the integer part and push them on a stack. */
	while (!bc_is_zero (int_part))
	  {
	    bc_modulo (int_part, base, &cur_dig, 0);
	    temp = (stk_rec *) malloc (sizeof(stk_rec));
	    if (temp == NULL) bc_out_of_memory();
	    temp->digit = bc_num2long (cur_dig);
	    temp->next = digits;
	    digits = temp;
	    bc_divide (int_part, base, &int_part, 0);
	  }

	/* Print the digits on the stack. */
	if (digits != NULL)
	  {
	    /* Output the digits. */
	    while (digits != NULL)
	      {
		temp = digits;
		digits = digits->next;
		if (o_base <= 16)
		  (*out_char) (ref_str[ (int) temp->digit]);
		else
		  bc_out_long (temp->digit, max_o_digit->n_len, 1, out_char);
		free (temp);
	      }
	  }

	/* Get and print the digits of the fraction part. */
	if (num->n_scale > 0)
	  {
	    (*out_char) ('.');
	    pre_space = 0;
	    t_num = bc_copy_num (_one_);
	    while (t_num->n_len <= num->n_scale) {
	      bc_multiply (frac_part, base, &frac_part, num->n_scale);
	      fdigit = bc_num2long (frac_part);
	      bc_int2num (&int_part, fdigit);
	      bc_sub (frac_part, int_part, &frac_part, 0);
	      if (o_base <= 16)
		(*out_char) (ref_str[fdigit]);
	      else {
		bc_out_long (fdigit, max_o_digit->n_len, pre_space, out_char);
		pre_space = 1;
	      }
	      bc_multiply (t_num, base, &t_num, 0);
	    }
	    bc_free_num (&t_num);
	  }

	/* Clean up. */
	bc_free_num (&int_part);
	bc_free_num (&frac_part);
	bc_free_num (&base);
	bc_free_num (&cur_dig);
	bc_free_num (&max_o_digit);
      }
}
/* Convert a number NUM to a long.  The function returns only the integer
   part of the number.  For numbers that are too large to represent as
   a long, this function returns a zero.  This can be detected by checking
   the NUM for zero after having a zero returned. */

long
bc_num2long (bc_num num)
{
  long val;
  char *nptr;
  int  index;

  /* Extract the int value, ignore the fraction. */
  val = 0;
  nptr = num->n_value;
  for (index=num->n_len; (index>0) && (val<=(LONG_MAX/BASE)); index--)
    val = val*BASE + *nptr++;

  /* Check for overflow.  If overflow, return zero. */
  if (index>0) val = 0;
  if (val < 0) val = 0;

  /* Return the value. */
  if (num->n_sign == PLUS)
    return (val);
  else
    return (-val);
}


/* Convert an integer VAL to a bc number NUM. */

void
bc_int2num (bc_num *num, int val)
{
  char buffer[30];
  char *bptr, *vptr;
  int  ix = 1;
  char neg = 0;

  /* Sign. */
  if (val < 0)
    {
      neg = 1;
      val = -val;
    }

  /* Get things going. */
  bptr = buffer;
  *bptr++ = (unsigned)val % BASE; /* type cast to unsigned, bug fix Wolf Lammen */
  val = (unsigned)val / BASE;     /* type cast to unsigned, bug fix Wolf Lammen */

  /* Extract remaining digits. */
  while (val != 0)
    {
      *bptr++ = val % BASE;
      val = val / BASE;
      ix++; 		/* Count the digits. */
    }

  /* Make the number. */
  bc_free_num (num);
  *num = bc_new_num (ix, 0);
  if (neg) (*num)->n_sign = MINUS;

  /* Assign the digits. */
  vptr = (*num)->n_value;
  while (ix-- > 0)
    *vptr++ = *--bptr;
}

/* Convert a numbers to a string.  Base 10 only.*/

char
*bc_num2str (bc_num num)
{
  char *str, *sptr;
  char *nptr;
  int  index, signch;

  /* Allocate the string memory. */
  signch = ( num->n_sign == PLUS ? 0 : 1 );  /* Number of sign chars. */
  if (num->n_scale > 0)
    str = (char *) malloc (num->n_len + num->n_scale + 2 + signch);
  else
    str = (char *) malloc (num->n_len + 1 + signch);
  if (str == NULL) bc_out_of_memory();

  /* The negative sign if needed. */
  sptr = str;
  if (signch) *sptr++ = '-';

  /* Load the whole number. */
  nptr = num->n_value;
  for (index=num->n_len; index>0; index--)
    *sptr++ = BCD_CHAR(*nptr++);

  /* Now the fraction. */
  if (num->n_scale > 0)
    {
      *sptr++ = '.';
      for (index=0; index<num->n_scale; index++)
	*sptr++ = BCD_CHAR(*nptr++);
    }

  /* Terminate the string and return it! */
  *sptr = '\0';
  return (str);
}
/* Convert strings to bc numbers.  Base 10 only.*/

void
bc_str2num (bc_num *num, char *str, int scale)
{
  int digits, strscale;
  char *ptr, *nptr;
  char zero_int;

  /* Prepare num. */
  bc_free_num (num);

  /* Check for valid number and count digits. */
  ptr = str;
  digits = 0;
  strscale = 0;
  zero_int = FALSE;
  if ( (*ptr == '+') || (*ptr == '-'))  ptr++;  /* Sign */
  while (*ptr == '0') ptr++;			/* Skip leading zeros. */
  while (isdigit((int)*ptr)) ptr++, digits++;	/* digits */
  if (*ptr == '.') ptr++;			/* decimal point */
  while (isdigit((int)*ptr)) ptr++, strscale++;	/* digits */
  if ((*ptr != '\0') || (digits+strscale == 0))
    {
      *num = bc_copy_num (_zero_);
      return;
    }

  /* Adjust numbers and allocate storage and initialize fields. */
  strscale = MIN(strscale, scale);
  if (digits == 0)
    {
      zero_int = TRUE;
      digits = 1;
    }
  *num = bc_new_num (digits, strscale);

  /* Build the whole number. */
  ptr = str;
  if (*ptr == '-')
    {
      (*num)->n_sign = MINUS;
      ptr++;
    }
  else
    {
      (*num)->n_sign = PLUS;
      if (*ptr == '+') ptr++;
    }
  while (*ptr == '0') ptr++;			/* Skip leading zeros. */
  nptr = (*num)->n_value;
  if (zero_int)
    {
      *nptr++ = 0;
      digits = 0;
    }
  for (;digits > 0; digits--)
    *nptr++ = CH_VAL(*ptr++);


  /* Build the fractional part. */
  if (strscale > 0)
    {
      ptr++;  /* skip the decimal point! */
      for (;strscale > 0; strscale--)
	*nptr++ = CH_VAL(*ptr++);
    }
}

/* pn prints the number NUM in base 10. */

static void
out_char (int c)
{
  putchar(c);
}


void
pn (bc_num num)
{
  bc_out_num (num, 10, out_char, 0);
  out_char ('\n');
}


/* pv prints a character array as if it was a string of bcd digits. */
void
pv (char *name, unsigned char *num, int len)
{
  int i;
  printf ("%s=", name);
  for (i=0; i<len; i++) printf ("%c",BCD_CHAR(num[i]));
  printf ("\n");
}
