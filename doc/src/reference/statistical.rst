.. meta::
   :description: Look up SpeedCrunch statistical functions for averages, variance, standard deviation, probability distributions, random numbers and summation.

Statistical Functions
=====================

General
-------

.. function:: average(x1; x2; ...)

    .. versionadded:: 1.0

    Computes the arithmetic average of the arguments (sum of the arguments divided by their number). The arguments must share the same dimension.

    A single list or matrix argument is also accepted. Matrix inputs are
    flattened and reduced over all elements.

.. function:: mean(x1; x2; ...)

    .. versionadded:: 1.0

    Alias for :func:`average`.

.. function:: geomean(x1; x2; ...)

    Computes the geometric mean of the arguments, defined by ``prod({x1; x2; ...})^(1/n)`` where ``n`` is the number of arguments. All the arguments may each have a different dimension. The geometric mean is useful for comparing sets of quantities that are very different in order of magnitude and even possibly dimension.

    A single list or matrix argument is also accepted. Matrix inputs are
    flattened first.

.. function:: median(x1; x2; ...)

    .. versionadded:: 1.0

    Computes the median of the arguments, i.e. the value dividing the set of arguments into two evenly sized parts.

    First the set of arguments is sorted. If the number of arguments is odd, the element in the middle of the sorted list is returned. If the number of arguments is even, the arithmetic mean of the two central elements is returned.

    A single list or matrix argument is also accepted. Matrix inputs are
    flattened first.

.. function:: min(x1; x2; ...)

    .. versionadded:: 1.0

    Returns the minimum out of the supplied argument list. The arguments must be real and share the same dimension.

    A single list or matrix argument is also accepted. Matrix inputs are
    flattened first.

.. function:: max(x1; x2; ...)

    .. versionadded:: 1.0

    Returns the maximum out of the supplied argument list. The arguments must be real and share the same dimension.

    A single list or matrix argument is also accepted. Matrix inputs are
    flattened first.

.. function:: sum(lower; upper; expression)
              sum(list-or-matrix)

    .. versionadded:: 1.0

    .. versionchanged:: 1.3
       ``sum`` replaces ``summation``. To add separate values, put them in a
       list, as in ``sum({1; 2; 3})``.

    With bounds, computes a summation over integer values of ``n`` from
    ``lower`` to ``upper`` (inclusive), evaluating ``expression`` at each step.
    Inside ``expression``, the identifier ``n`` is bound to the current
    iteration value. Terms with units add up when they share a dimension,
    as in ``sum(1; 3; n[m]) = 6[m]``. Terms with different dimensions give
    an error.

    With finite bounds, SpeedCrunch adds the terms one by one, so a sum
    accepts at most one million terms. A longer range, such as
    ``sum(1; 1e9; n)``, gives an error that the indexed calculation limit
    was exceeded.

    With a list or matrix, computes the sum of its elements. Matrix inputs
    are flattened first.

    Alias: ``∑``.

    Examples::

        sum(1; 10; 2+n)
        = 75

        sum(0; inf; 0.5^n)
        = 2

        sum(-inf; inf; 0.5^abs(n))
        = 3

        sum({1; 2; 3})
        = 6

    Use ``-inf`` or ``inf`` for an infinite bound. You can also type
    ``-oo`` and ``oo``, or ``-∞`` and ``∞``. Reversing the bounds gives the
    same sum. If both bounds are infinite, SpeedCrunch checks each side on
    its own.
    If the two sides grow without bound in opposite directions, the sum
    gives an error.
    Two bounds at the same infinity give an error. With automatic input
    adjustments on, the result display shows infinite bounds with ``∞``.

    Infinite sums support some real series without units, including geometric
    series, reciprocal powers, reciprocal factorials, and Gaussian series.
    For example, ``sum(1; inf; 1/n^2)`` gives about
    ``1.64493406684822643647``. The harmonic series
    ``sum(1; inf; 1/n)`` grows without bound and returns ``∞``.
    If the partial sums swing back and forth without settling on a
    value, as in ``sum(0; inf; (-1)^n)``, SpeedCrunch gives an
    error. It also gives an error when it cannot determine the result.
    An estimate of an infinite sum is right to every displayed digit, even
    at the highest result precision.

    The term of an infinite sum can be a product of powers of linear
    expressions in ``n``, as in ``1/(n*(n+1))``, exponentials, and
    factorials. A quadratic expression in ``n`` that is not split into
    linear factors is not supported: ``sum(2; inf; 1/(n^2-1))`` gives an
    error, but ``sum(2; inf; 1/((n-1)*(n+1)))`` gives ``3/4``. Quadratics
    without real roots, as in ``1/(n^2+1)``, cannot be split and are not
    supported. Series that converge only because their terms change sign
    irregularly, as ``sin(n)/n``, and series that diverge very slowly, as
    ``1/(n*ln(n))``, also give an error.

    A sum with bounds can also show an exact form: a fraction, or a
    fraction times a power of π, e, 1/e or ln(2). The exact form comes
    before a rounded decimal result::

        sum(1; 3; 1/n)
        = 11 / 6
        ≈ 1.83333333333333333333

    When SpeedCrunch estimates an infinite sum, the exact form also starts
    with ``≈`` and comes after the estimate::

        sum(0; inf; 1/n!)
        ≈ 2.71828182845904523536
        ≈ e

    Sums of list or matrix elements show no exact form.

.. function:: count(x1; x2; ...)

    .. versionadded:: 1.0

    Returns the number of arguments. With a single list or matrix argument, it
    returns the number of contained elements.

.. function:: prod(lower; upper; expression)
              prod(list-or-matrix)

    .. versionchanged:: 1.3
       ``prod`` replaces ``product``. To multiply separate values, put them
       in a list, as in ``prod({2; 3; 4})``. Indexed products support
       infinite bounds and can show exact forms.

    With bounds, computes a product over integer values of ``n`` from
    ``lower`` to ``upper`` (inclusive), evaluating ``expression`` at each step.
    Inside ``expression``, the identifier ``n`` is bound to the current
    iteration value. Finite bounds must be integers. Reversing two finite
    bounds gives the same product.

    Put ``-inf`` in the lower bound or ``inf`` in the upper bound. An infinite
    product uses the limit of its finite partial products. With two infinite
    bounds, SpeedCrunch finds the product up to ``-1`` and the product from
    ``0`` on their own, then multiplies the results.

    A product with finite bounds that has an exact form can have any number
    of factors, as in ``prod(1; 1e30; n/(n+1))``. Without an exact form,
    SpeedCrunch multiplies the factors one by one and accepts at most one
    million of them.

    A product can tend to zero or grow toward positive or negative infinity.
    Every factor must be defined, including factors that follow a zero.
    Oscillation, undefined factors, and combinations such as zero times
    infinity give errors. SpeedCrunch can also report that it could not
    find the limit within its calculation limits. Numerical estimates use
    ``≈``. An exact form, when SpeedCrunch finds one, comes before a
    rounded decimal result. A numerical estimate aims at 66 significant
    digits. It is usually right to about 76, but at higher result
    precisions its last displayed digits are not guaranteed. Some
    convergent products are not recognized, such as
    ``prod(0; inf; 1+0.5^(2^n))``.

    With a list or matrix, computes the product of its elements. Matrix inputs
    are flattened first.

    Alias: ``∏``.

    Examples::

        prod(1; 5; n)
        = 120

        prod(1; 4; 1+1/n)
        = 5

        prod(3; inf; 1-1/n^2)
        = 2/3
        ≈ 0.66666666666666666667

        prod(1; inf; 4*n^2/(4*n^2-1))
        = π/2
        ≈ 1.57079632679489661923

        prod(-inf; 0; exp(2^n))
        = e²
        ≈ 7.38905609893065022723

        prod({2; 3; 4})
        = 24

.. function:: rand([digits])

    .. versionadded:: 1.0

    Generates a pseudo-random decimal in the range ``0 <= x < 1``.

    If ``digits`` is omitted, 16 random decimal digits are generated internally. If supplied, ``digits`` must be an integer between 0 and 78.

    Examples::

        rand()
        rand(6)

.. function:: randint(max)
.. function:: randint(min; max)

    .. versionadded:: 1.0

    Generates a pseudo-random integer between two inclusive bounds.

    With one argument, the range is from 0 to ``max`` (or from ``max`` to 0 if ``max`` is negative). With two arguments, both bounds are included and the argument order does not matter.

    Examples::

        randint(10)
        randint(1; 6)
        randint(6; 1)

.. function:: varp(x1; x2; ...)

    .. versionadded:: 1.0

    Computes the population variance of the arguments, using normalization by
    ``n``. The variance is a measure for the spreading of a set of numbers.

    The arguments must share the same dimension.

    A single list or matrix argument is also accepted. Matrix inputs are
    flattened first.

.. function:: vars(x1; x2; ...)

    .. versionadded:: 1.0

    Computes the sample variance of the arguments, using normalization by
    ``n-1``. Use this when the arguments are a sample of a larger population.

    The arguments must share the same dimension.

    A single list or matrix argument is also accepted. Matrix inputs are
    flattened first.

.. function:: stdevp(x1; x2; ...)

    .. versionadded:: 1.0

    Computes the population standard deviation of the given arguments. It is
    obtained by taking the square root of :func:`varp` and uses normalization
    by ``n``.

    A single list or matrix argument is also accepted. Matrix inputs are
    flattened first.

.. function:: stdevs(x1; x2; ...)

    .. versionadded:: 1.0

    Computes the sample standard deviation of the given arguments. It is
    obtained by taking the square root of :func:`vars` and uses normalization
    by ``n-1``.

    A single list or matrix argument is also accepted. Matrix inputs are
    flattened first.

.. function:: absdev(x1; x2; ...)

    Computes the average absolute deviation of the arguments from their mean. This means that, with ``x = average(x1; x2; ...)``, we have::

        absdev(x1; x2; ... ) = abs(x1 - x) + abs(x2 - x) + ...

    A single list or matrix argument is also accepted. Matrix inputs are
    flattened first.

.. function:: mad(x1; x2; ...)

    .. versionadded:: 1.0

    Computes the median absolute deviation of the arguments from their median::

        mad(x1; x2; ... ) = median(abs(x1 - median(x)); abs(x2 - median(x)); ...)

    A single list or matrix argument is also accepted. Matrix inputs are
    flattened first.


.. _binomial-distribution:

Binomial Distribution
---------------------

The binomial distribution is described by the parameters ``N`` and ``p``. It gives the probability distribution of the number of successful trials, when the total number of trials is given by ``N``, and each test is successful with probability ``p``. Not that unlike the :ref:`hypergeometric-distribution`, the probability ``p`` remains the same for all draws. The binomial distribution can be thought of drawing *with* replacement, while the hypergeometric distribution describes drawing *without* replacement.

.. function:: binomcdf(x; N; p)

    Binomial cumulative distribution function.

    :param x: maximum number of successes, must be integer
    :param N: number of trials, must be a positive integer
    :param p: probability to succeed a single trial, *0 <= p <= 1*

    The function computes the probability, that, for ``N`` independent repetitions of a test successful with probability ``p`` each, the total number of successes is **less than or equal** to ``x``.

    Example: When tossing a fair coin 9 times, what is the probability that we find Heads at most 5 times?

    ::

        binomcdf(5; 9; 0.5)
        = 0.74609375


.. function:: binompmf(x; N; p)

    Binomial probability mass function.

    :param x: maximum number of successes, must be integer
    :param N: number of trials, must be a positive integer
    :param p: probability to succeed a single trial, *0 <= p <= 1*

    The function computes the probability, that, for ``N`` independent repetitions of a test, each successful with probability ``p``, the total number of successes is **exactly equal** to ``x``.

    Example: When tossing a fair coin 9 times, what is the probability that we find Heads exactly 5 times?

    ::

        binompmf(5; 9; 0.5)
        = 0.24609375

.. function:: binommean(N; p)

    Mean (expectation) value of the given binomial distribution.

    The function computes the expected number of successes when an experiment is performed ``N`` times, each successful independently with probability ``p``. The result will simply be given by *N * p*.


.. function:: binomvar(N; p)

    Computes the variance of the given binomial distribution function, equal to *N \* p \* (1-p)*.

.. function:: ncr(N; k)

    Computes the binomial coefficient, equal to the number of possibilities of how to select ``k`` elements from a set of size ``N``. The order of the ``k`` elements is of no importance, i.e. permutations of a subset are not counted as an additional choice.

    In SpeedCrunch the domain of :func:`ncr` is extended to all real numbers. The result is *1/((\ N + 1) \* B(\ k + 1, N - k + 1))*, where *B(a, b)* is the complete Beta function.

.. function:: npr(N; k)

    Computes the binomial coefficient, equal to the number of possibilities of how to select ``k`` elements from a set of size ``N``. The order of the ``k`` elements **is** important, i.e. permutations of a subset are counted as an additional choice.

    In SpeedCrunch, the domain of :func:`npr` is extended to all real numbers. The result is *Γ(\ N + 1)/Γ(\ k)*, where *Γ* is the gamma function; see :func:`gamma`.


.. _hypergeometric-distribution:

Hypergeometric Distribution
---------------------------

The hypergeometric distribution is described by the three parameters ``N``, ``K`` and  ``n``. It describes the probability distribution of the number of successes when drawing ``n`` samples from a finite population of size ``N``, containing exactly ``K`` successes. Unlike the :ref:`binomial-distribution`, the hypergeometric distribution describes drawing *without* replacement.

.. function:: hyperpmf(k; N; K; n)

    Hypergeometric probability mass function.

    :param k: desired number of successes, must be integer
    :param N: total size of the population, must be positive integer
    :param K: number of successes within the population, *0 <= K <= N*, must be integer
    :param n: number of draws, *0 <= n <= N*, must be integer

    The function computes the probability that for ``n`` draws without replacement from a population of size ``N`` and containing ``K`` successes, the number of successes drawn is *exactly* equal to ``k``.

    Example: An urn contains 50 marbles, 40 of which are white, the rest are black. We draw 15 marbles without replacement. What is the probability of drawing 8 white ones?

    ::

        hyperpmf(8; 50; 40; 15)
        ≈ 0.00410007


.. function:: hypercdf(k; N; K; n)

    Hypergeometric cumulative distribution function.

    :param k: maximum desired number of successes, must be integer
    :param N: total size of the population, must be positive integer
    :param K: number of successes within the population, *0 <= K <= N*, must be integer
    :param n: number of draws, *0 <= n <= N*, must be integer

    The function computes the probability that for ``n`` draws without replacement from a population of size ``N`` and containing ``K`` successes, the number of successes drawn is *smaller than or equal* to ``k``.

    Example: An urn contains 50 marbles, 40 of which are white, the rest are black. We draw 15 marbles without replacement. What is the probability of drawing at most 8 white ones?

    ::

        hypercdf(8; 50; 40; 15)
        ≈ 0.00449015



.. function:: hypermean(N; k; n)

    Expected value of the given hypergeometric distribution.

    :param N: total size of the population, must be positive integer
    :param K: number of successes within the population, *0 <= K <= N*, must be integer
    :param n: number of draws, *0 <= n <= N*, must be integer

    Example: An urn contains 50 marbles, 40 of which are white, the rest are black. We draw 15 marbles without replacement. How many white marbles do we expect to find in our drawn sample?

    ::

        hypermean(50; 40; 15)
        = 12

.. function:: hypervar(N; k; n)

    Variance of the given hypergeometric distribution.

    :param N: total size of the population, must be positive integer
    :param K: number of successes within the population, *0 <= K <= N*, must be integer
    :param n: number of draws, *0 <= n <= N*, must be integer

    Example: An urn contains 50 marbles, 40 of which are white, the rest are black. We draw 15 marbles without replacement. We estimate the standard deviation of the experiment::

        sqrt(hypervar(50; 40; 15))
        ≈ 1.309

    This number is an estimate on by how many marbles our sample will deviate from the expectation value.


Poisson Distribution
--------------------

The Poisson distribution is characterized by only a single parameter, named ``mu``. It represents both the mean and the variance of the distribution. It describes the probability distribution of the number of events during a fixed period of time, when the average rate of events is known. The Poisson distribution requires the events to be independent. This is usually a good approximation when the rate is low compared to the total population size.

.. function:: poipmf(x; mu)

    Poisson probability mass function.

    :param x: Desired number of events, must be integer
    :param mu: Average number of events, must be positive

    Computes the probability to observe exactly ``x`` events.

    *Example 1*: In a manufacturing process with yield of 99%, what is the probability that 2 out of 10 manufactured products are failures?
    First, we note that according to the yield, the expected number of failures are given by::

        10 * (1-0.99)
        = 0.1

    Hence the answer to the problem is::

        poipmf(2; 0.1)
        ≈ 0.0045

    *Example 2* ::An insurance company expects 10 claims over the period of one year. What is the probability that instead as many as 20 claims will be filed?

    ::

        poipmf(20; 10)
        ≈ 0.001866

.. function:: poicdf(x; mu)

    Poisson cumulative distribution function.

    :param x: Desired number of events, must be integer
    :param mu: Average number of events, must be positive

    Computes the probability to observe ``x`` or fewer events.

    Example: An insurance company expects 10 claims over the period of one year. What is the probability that more than 12 claims will be filed?

    ::

        1 - poicdf(12; 10)
        ≈ 0.208


.. function:: poimean(mu)

    Computes the expectation value of the given Poisson distribution. By definition, this value is equal to ``mu``.

.. function:: poivar(mu)

    Computes the variance of the given Poisson distribution. By definition, this value is equal to ``mu``.
