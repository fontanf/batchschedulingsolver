# Set-partitioning MILP

`--algorithm milp-set-partitioning`

Source: [`include/batchschedulingsolver/algorithms/milp_set_partitioning.hpp`](../include/batchschedulingsolver/algorithms/milp_set_partitioning.hpp), [`src/algorithms/milp_set_partitioning.cpp`](../src/algorithms/milp_set_partitioning.cpp)

Requires HiGHS: build with `-DBATCHSCHEDULINGSOLVER_USE_HIGHS=ON`. The other solvers are not supported.

## Supported problems

$P_m \mid \text{p-batch}, B, \text{size}\_j, r_j, \text{incompatible} \mid \sum w_j F_j$ and $\sum w_j T_j$, with one machine or identical parallel machines of the same capacity, and so all the variants without weights, release dates, families or with one machine.

The algorithm throws `std::invalid_argument` if the objective is not the total flow time or the total tardiness, if the machines are not identical (processing times or capacities), if a weight is negative, or if a job doesn't fit in the machines. It throws `std::runtime_error` if the model has more columns than `--maximum-number-of-columns` (default 1,000,000; HiGHS needs about 3.6 KB of memory per column, so about 3.6 GB for 1,000,000 columns). The columns are counted during the enumeration of the batches, so the algorithm throws before using more memory.

## Principle

This is the set-partitioning formulation (SPF) of Yang, Davari, Wei, Hermans and Leus (2022), with all the columns enumerated.

A column is a feasible batch $S$ (jobs of the same family, of total size at most $B$) and a start time $t$. Its cost $c_{S,t}$ is the contribution of the jobs of $S$ to the objective when $S$ completes at $t + p(S)$, where $p(S)$ is the largest processing time of its jobs:
* total flow time: $c_{S,t} = \sum_{j \in S} w_j (t + p(S) - r_j)$;
* total tardiness: $c_{S,t} = \sum_{j \in S} w_j \max(0, t + p(S) - d_j)$.

The objective is separable over the batches, so the model only has to choose the batches and their start times. The release dates restrict the start times: $t \ge \max_{j \in S} r_j$.

The paper restricts the jobs of a family to the same processing time. This implementation doesn't: the length of a column is $p(S)$, whatever its jobs.

## Model

**Variables:**
* $x_{S,t} \in \{0, 1\}$ for each feasible batch $S$ and each start time $t \in [\max_{j \in S} r_j, H - p(S)]$: batch $S$ starts at $t$;
* $y_\tau \in [0, m]$ for $\tau \in \{0, \ldots, H - 1\}$: number of idle machines during the period $[\tau, \tau + 1)$.

**Objective:** $\min \sum_{S,t} c_{S,t}\, x_{S,t}$.

**Constraints:**
* each job is in exactly one batch: $\sum_{S \ni j} \sum_t x_{S,t} = 1$ for each job $j$;
* flow conservation in the graph with the nodes $0, \ldots, H$, the idle arcs $(\tau, \tau + 1)$ and the batch arcs $(t, t + p(S))$: a flow of value $m$ goes from node 0 to node $H$.

The paper writes the machine constraint as "at most one batch in process during each period", with a non-zero for each period covered by a batch. The network form above has the same linear relaxation: the flow on the idle arc $(\tau, \tau + 1)$ is $m$ minus the number of batches in process during $[\tau, \tau + 1)$, so it is non-negative if and only if at most $m$ batches are in process. Each column then has $|S| + 2$ non-zeros instead of $|S| + p(S)$. With $m$ machines, the flow decomposes into $m$ paths, one per machine.

**Horizon $H$.** In a semi-active schedule, each batch starts at the end of the previous batch of its machine or at the largest release date of its jobs, so all the batches complete before $H = \max_j r_j + \sum_j p_j$. Without release dates, when the jobs of each family have the same processing time $p_f$, the algorithm uses Lemma 1 of the paper when it gives a smaller value: let $N_f$ be the number of jobs of family $f$ that fit together in any batch (the largest $k$ such that the $k$ largest jobs of $f$ fit). There is an optimal solution with at most $B_f = \lceil |f| / N_f \rceil$ batches of family $f$ (otherwise, a job can be moved from a batch of $f$ with fewer than $N_f$ jobs to an earlier one without delaying any job), so $H = \sum_f B_f\, p_f$. This holds for any regular objective, and with several machines.

**Enumeration.** The batches of each family are enumerated by a depth-first search over its jobs, pruned when the size exceeds the capacity. The number of batches grows exponentially with the number of jobs that fit in a batch: the model is suited to small batches or to instances with many families of few jobs.

## Solution

The batches with $x_{S,t} = 1$ are sorted by start time and assigned to a machine that is free at their start (the one that became free last): at most $m$ batches are in process at any time, so this never fails.

## Solver

The linear relaxation is solved first, with the HiGHS option `solve_relaxation`; its value is reported as a bound (`RootRelaxationValue` in the output). Then the MILP is solved, with:
* `mip_rel_gap = 0` and `mip_abs_gap` just below 1: the costs are integers, so an absolute gap below 1 proves optimality, while the default relative gap of HiGHS (1e-4) doesn't;
* the solver cleared between the two solves (`clearSolver`): otherwise, HiGHS uses the solution of the relaxation as a starting solution and first solves a sub-MILP to repair it, which doesn't respect the time limit;
* presolve off: on large models, the presolve of the MILP can take minutes without checking the time limit, and reduces them little (on a model with 250,302 columns, it removed 16 of them in 97 s).

The bound is updated with the linear relaxation and at the end of the solve. The dual bound that HiGHS passes to the improving-solution callback is not used: it is not always valid (on a test instance, it was 192 while the optimal value is 179).

## Optimality

The solution is optimal when the bound equals its value, which happens when HiGHS proves optimality before the time limit.

## Results

The total (weighted) flow time and total (weighted) tardiness instances of the unit tests solved by the brute force (530 instances, one machine or identical parallel machines, with and without release dates and weights; see [`tests.md`](tests.md)), with `--maximum-number-of-columns 100000`, a time limit of 30 s, HiGHS 1.16.0, 2 instances in parallel on 6 cores:
* 511 instances solved to optimality (the value and the bound are the optimal value of the brute force), 487 of them within 1 s;
* 16 instances not solved: their model has more than 100,000 columns (up to 254,097), so the algorithm throws before building it;
* 3 instances stop at about the time limit, so the result depends on the run: `tt_n1x2x4_s1` (37,498 columns) is solved to optimality in 29 s in one run out of two; `twt_n1x2x4_s1` (37,498 columns, bound 14,992 for an optimum of 15,001) and `twft_n1x5x2_release_dates_s1` (17,986 columns, bound 42,335 for an optimum of 43,834) are not solved to optimality, with a solution that is optimal or not depending on the run.

With HiGHS 1.11.0, some runs didn't stop at the time limit (one ran for 3,409 s with a limit of 30 s); with HiGHS 1.16.0, the longest run took 31 s.

## Tests

`test/algorithms/milp_set_partitioning_test.cpp`, with the instances of `test/algorithms/milp_set_partitioning_test.txt`: the total (weighted) flow time and total (weighted) tardiness instances on one machine and on identical parallel machines, with and without release dates, solved by the brute force, that the algorithm solves to optimality within 1 s (487 instances, see the results above). The algorithm finds and proves the optimal value of the certificate.

## References

F. Yang, M. Davari, W. Wei, B. Hermans and R. Leus (2022). Scheduling a single parallel-batching machine with non-identical job sizes and incompatible job families. *European Journal of Operational Research*. [doi:10.1016/j.ejor.2022.03.027](https://doi.org/10.1016/j.ejor.2022.03.027). Preprint: [arXiv:2102.02002](https://arxiv.org/abs/2102.02002)
