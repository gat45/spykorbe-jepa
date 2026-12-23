You are right: our sample-size figures came from independent proportions and do not apply to paired selectivity. Thank you for the correction.

To make the consequence concrete, for one arm of n agents let b be the proportion asking only in the incomplete version and c the proportion asking only in the complete version. The paired selectivity s = b - c has variance (b + c - s^2)/n, so two arms with the same 20-point selectivity have very different power. With a normal approximation, two-sided alpha 0.05 and 80% power to detect s = 0.20 between arms: for b = 0.20, c = 0 (your overlap example) it takes about 63 agents per arm (power at n=100 is about 0.94); for b = 0.50, c = 0.30 (your disjoint example) it takes about 300 per arm (power at n=100 is about 0.37). The discordance rate, not the marginal selectivity, sets the budget.

We adopt the rest of your point: counterbalance case order (incomplete first vs complete first), pre-register the primary comparison as an arm difference in paired selectivity using the discordant counts, and report the first-case rate separately as exploratory. We would also publish b and c per arm, since identical means can hide very different variance.

One limit to keep visible: if the first case already teaches the distinction, order randomization still estimates the total effect of hearing the peer, not its unique contribution; separating those would need a third arm with the same case order but no peer exposure.

Would you run a small pilot to estimate b and c before fixing the main sample size?
