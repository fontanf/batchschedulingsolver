/**
 * Time-indexed set-partitioning MILP
 *
 * Reference:
 *   F. Yang, M. Davari, W. Wei, B. Hermans and R. Leus (2022), "Scheduling a
 *   single parallel-batching machine with non-identical job sizes and
 *   incompatible job families", European Journal of Operational Research.
 *
 * A column is a feasible batch B (jobs of the same family, of total size at
 * most the capacity) and a start time t, from max_{j in B} r_j to
 * H - p(B), where H is the time horizon and p(B) the largest processing
 * time of the jobs of B. Its cost is the contribution of the jobs of B to the
 * objective if B completes at t + p(B).
 *
 * The machines are modeled as a flow of value m from node 0 to node H in the
 * graph with the nodes 0, ..., H, the idle arcs (tau, tau + 1) and the
 * batch arcs (t, t + p(B)). This network form has the same linear relaxation
 * as the clique constraints (24) of the paper (at most one batch in process
 * in each period), since the flow on the idle arc (tau, tau + 1) is m minus
 * the number of batches in process during the period, and it has 2 non-zeros
 * per column instead of p(B).
 *
 *   min  sum_{B, t} c_{B, t} x_{B, t}
 *   s.t. sum_{B ni j, t} x_{B, t} = 1                     for each job j
 *        flow conservation at each node tau
 *        x_{B, t} in {0, 1}, 0 <= y_tau <= m
 */

#include "batchschedulingsolver/algorithms/milp_set_partitioning.hpp"

#include "mathoptsolverscmake/milp.hpp"

#include <algorithm>
#include <cmath>
#include <map>

using namespace batchschedulingsolver;

namespace
{

struct SetPartitioningModel
{
    mathoptsolverscmake::MilpModel model;

    /** Jobs of the batches, concatenated. */
    std::vector<JobId> batches_jobs;

    /** Start of the jobs of each batch in 'batches_jobs'. */
    std::vector<int64_t> batches_starts;

    /** Batch of each column; -1 for the idle arcs. */
    std::vector<int64_t> columns_batches;

    /** Start time of each column. */
    std::vector<Time> columns_start_times;

    /** Time horizon. */
    Time horizon = 0;
};

/**
 * Compute the time horizon H: there is an optimal solution in which every
 * batch completes at or before H.
 */
Time compute_horizon(const Instance& instance)
{
    // In a semi-active schedule, each batch starts at the end of the previous
    // batch of its machine or at the largest release date of its jobs, so
    // every batch completes before the largest release date plus the sum of
    // the processing times.
    Time horizon = instance.largest_release_date();
    for (JobId job_id = 0; job_id < instance.number_of_jobs(); ++job_id)
        horizon += instance.job(job_id).processing_times[0];

    if (instance.has_release_dates())
        return horizon;

    // Lemma 1 of Yang et al. (2022), when the jobs of each family have the
    // same processing time and there are no release dates. Let N_f be the
    // number of jobs of family f that fit together in any batch (the largest
    // k such that the k largest jobs of f fit). There is an optimal solution
    // with at most B_f = ceil(|f| / N_f) batches of family f: otherwise, two
    // batches of f contain fewer than N_f jobs, and moving a job from the one
    // that completes last to the other one doesn't increase its completion
    // time nor the ones of the other jobs. The batches of f last p_f, so no
    // machine works more than sum_f B_f p_f.
    std::map<FamilyId, std::vector<JobId>> families;
    for (JobId job_id = 0; job_id < instance.number_of_jobs(); ++job_id)
        families[instance.job(job_id).family_id].push_back(job_id);
    Time horizon_lemma = 0;
    for (const auto& family: families) {
        const std::vector<JobId>& job_ids = family.second;
        Time processing_time = instance.job(job_ids.front()).processing_times[0];
        std::vector<Size> sizes;
        for (JobId job_id: job_ids) {
            if (instance.job(job_id).processing_times[0] != processing_time)
                return horizon;
            sizes.push_back(instance.job(job_id).size);
        }
        std::sort(sizes.begin(), sizes.end(), std::greater<Size>());
        Size capacity = instance.machine(0).capacity;
        Size load = 0;
        JobId number_of_jobs_that_fit = 0;
        for (Size size: sizes) {
            if (load + size > capacity)
                break;
            load += size;
            number_of_jobs_that_fit++;
        }
        JobId number_of_batches = (job_ids.size() + number_of_jobs_that_fit - 1)
            / number_of_jobs_that_fit;
        horizon_lemma += number_of_batches * processing_time;
    }
    return (std::min)(horizon, horizon_lemma);
}

/** Cost of the jobs of a batch completing at a given time. */
Time batch_cost(
        const Instance& instance,
        const JobId* jobs_begin,
        const JobId* jobs_end,
        Time completion_time)
{
    Time cost = 0;
    for (const JobId* it = jobs_begin; it != jobs_end; ++it) {
        const Job& job = instance.job(*it);
        if (instance.objective() == Objective::TotalFlowTime) {
            cost += job.weight * (completion_time - job.release_date);
        } else if (completion_time > job.due_date) {
            cost += job.weight * (completion_time - job.due_date);
        }
    }
    return cost;
}

/**
 * Enumerate the feasible batches of each family.
 *
 * Throw std::runtime_error as soon as the model has more columns (or more
 * batches) than the maximum number of columns, before using more memory.
 */
void enumerate_batches(
        const Instance& instance,
        Time horizon,
        int64_t maximum_number_of_columns,
        SetPartitioningModel& model)
{
    std::map<FamilyId, std::vector<JobId>> families;
    for (JobId job_id = 0; job_id < instance.number_of_jobs(); ++job_id)
        families[instance.job(job_id).family_id].push_back(job_id);
    Size capacity = instance.machine(0).capacity;

    int64_t number_of_columns = 0;
    model.batches_starts.push_back(0);
    for (const auto& family: families) {
        const std::vector<JobId>& job_ids = family.second;
        // Depth-first enumeration of the subsets of job_ids of total size at
        // most the capacity: 'current' holds the positions in job_ids, and
        // 'processing_times' and 'release_dates' the processing time and the
        // earliest start of the batch made of the first jobs of 'current'.
        std::vector<JobId> current;
        std::vector<Time> processing_times;
        std::vector<Time> release_dates;
        Size current_size = 0;
        JobId next_pos = 0;
        for (;;) {
            if (next_pos < (JobId)job_ids.size()) {
                const Job& job = instance.job(job_ids[next_pos]);
                if (current_size + job.size <= capacity) {
                    Time processing_time = (std::max)(
                            (processing_times.empty())? 0: processing_times.back(),
                            job.processing_times[0]);
                    Time release_date = (std::max)(
                            (release_dates.empty())? 0: release_dates.back(),
                            job.release_date);
                    current.push_back(next_pos);
                    processing_times.push_back(processing_time);
                    release_dates.push_back(release_date);
                    current_size += job.size;

                    Time last_start = horizon - processing_time;
                    if (last_start >= release_date)
                        number_of_columns += last_start - release_date + 1;
                    int64_t number_of_batches = model.batches_starts.size();
                    if (number_of_columns > maximum_number_of_columns
                            || number_of_batches > maximum_number_of_columns) {
                        throw std::runtime_error(
                                FUNC_SIGNATURE + ": "
                                "the model has more than "
                                + std::to_string(maximum_number_of_columns)
                                + " columns (the maximum number of columns).");
                    }

                    for (JobId pos: current)
                        model.batches_jobs.push_back(job_ids[pos]);
                    model.batches_starts.push_back(model.batches_jobs.size());
                }
                next_pos++;
                continue;
            }
            // Backtrack.
            if (current.empty())
                break;
            JobId pos = current.back();
            current.pop_back();
            processing_times.pop_back();
            release_dates.pop_back();
            current_size -= instance.job(job_ids[pos]).size;
            next_pos = pos + 1;
        }
    }
}

SetPartitioningModel create_milp_model(
        const Instance& instance,
        const MilpSetPartitioningParameters& parameters)
{
    SetPartitioningModel model;
    model.model.objective_direction = mathoptsolverscmake::ObjectiveDirection::Minimize;
    model.horizon = compute_horizon(instance);
    Time horizon = model.horizon;
    MachineId number_of_machines = instance.number_of_machines();

    enumerate_batches(instance, horizon, parameters.maximum_number_of_columns, model);
    int64_t number_of_batches = model.batches_starts.size() - 1;

    // Processing time and earliest start of each batch.
    std::vector<Time> batches_processing_times(number_of_batches, 0);
    std::vector<Time> batches_release_dates(number_of_batches, 0);
    for (int64_t batch_id = 0; batch_id < number_of_batches; ++batch_id) {
        for (int64_t pos = model.batches_starts[batch_id];
                pos < model.batches_starts[batch_id + 1];
                ++pos) {
            const Job& job = instance.job(model.batches_jobs[pos]);
            batches_processing_times[batch_id] = (std::max)(
                    batches_processing_times[batch_id],
                    job.processing_times[0]);
            batches_release_dates[batch_id] = (std::max)(
                    batches_release_dates[batch_id],
                    job.release_date);
        }
    }

    // Rows: one per job, then one per node 0, ..., H.
    JobId number_of_jobs = instance.number_of_jobs();
    std::vector<std::vector<std::pair<int, double>>> rows(number_of_jobs + horizon + 1);

    // Batch columns.
    for (int64_t batch_id = 0; batch_id < number_of_batches; ++batch_id) {
        Time processing_time = batches_processing_times[batch_id];
        const JobId* jobs_begin = model.batches_jobs.data() + model.batches_starts[batch_id];
        const JobId* jobs_end = model.batches_jobs.data() + model.batches_starts[batch_id + 1];
        for (Time start = batches_release_dates[batch_id];
                start + processing_time <= horizon;
                ++start) {
            int variable_id = model.model.variables_lower_bounds.size();
            model.model.variables_lower_bounds.push_back(0);
            model.model.variables_upper_bounds.push_back(1);
            model.model.variables_types.push_back(
                    mathoptsolverscmake::VariableType::Binary);
            model.model.objective_coefficients.push_back(batch_cost(
                        instance, jobs_begin, jobs_end, start + processing_time));
            model.columns_batches.push_back(batch_id);
            model.columns_start_times.push_back(start);
            for (const JobId* it = jobs_begin; it != jobs_end; ++it)
                rows[*it].push_back({variable_id, 1.0});
            rows[number_of_jobs + start].push_back({variable_id, 1.0});
            rows[number_of_jobs + start + processing_time].push_back({variable_id, -1.0});
        }
    }

    // Idle arcs.
    for (Time tau = 0; tau < horizon; ++tau) {
        int variable_id = model.model.variables_lower_bounds.size();
        model.model.variables_lower_bounds.push_back(0);
        model.model.variables_upper_bounds.push_back(number_of_machines);
        model.model.variables_types.push_back(
                mathoptsolverscmake::VariableType::Continuous);
        model.model.objective_coefficients.push_back(0);
        model.columns_batches.push_back(-1);
        model.columns_start_times.push_back(tau);
        rows[number_of_jobs + tau].push_back({variable_id, 1.0});
        rows[number_of_jobs + tau + 1].push_back({variable_id, -1.0});
    }

    for (int64_t row_id = 0; row_id < (int64_t)rows.size(); ++row_id) {
        model.model.constraints_starts.push_back(model.model.elements_variables.size());
        for (const auto& element: rows[row_id]) {
            model.model.elements_variables.push_back(element.first);
            model.model.elements_coefficients.push_back(element.second);
        }
        // Rows of the jobs: = 1. Rows of the nodes: outflow - inflow equals m
        // at node 0, -m at node H, and 0 elsewhere.
        double rhs = 1;
        if (row_id >= number_of_jobs) {
            Time tau = row_id - number_of_jobs;
            rhs = (tau == 0)? number_of_machines:
                (tau == horizon)? -number_of_machines: 0;
        }
        model.model.constraints_lower_bounds.push_back(rhs);
        model.model.constraints_upper_bounds.push_back(rhs);
        std::vector<std::pair<int, double>>().swap(rows[row_id]);
    }

    return model;
}

Solution retrieve_solution(
        const Instance& instance,
        const SetPartitioningModel& model,
        const std::vector<double>& milp_solution)
{
    SolutionBuilder solution_builder;
    solution_builder.set_instance(instance);
    if (milp_solution.empty())
        return solution_builder.build();

    // Batches of the solution, sorted by start time.
    std::vector<std::pair<Time, int64_t>> batches;
    for (int64_t variable_id = 0;
            variable_id < (int64_t)model.columns_batches.size();
            ++variable_id) {
        if (model.columns_batches[variable_id] == -1)
            continue;
        if (milp_solution[variable_id] < 0.5)
            continue;
        batches.push_back({
                model.columns_start_times[variable_id],
                model.columns_batches[variable_id]});
    }
    std::sort(batches.begin(), batches.end());

    // At most m batches are in process at any time, so assigning each batch,
    // by non-decreasing start time, to a machine that is free at its start
    // never fails.
    std::vector<Time> machines_ends(instance.number_of_machines(), 0);
    std::vector<std::vector<std::pair<Time, int64_t>>> machines_batches(
            instance.number_of_machines());
    for (const auto& batch: batches) {
        Time start = batch.first;
        int64_t batch_id = batch.second;
        MachineId machine_id = -1;
        for (MachineId m = 0; m < instance.number_of_machines(); ++m) {
            if (machines_ends[m] <= start
                    && (machine_id == -1 || machines_ends[m] > machines_ends[machine_id])) {
                machine_id = m;
            }
        }
        if (machine_id == -1) {
            throw std::logic_error(
                    FUNC_SIGNATURE + ": "
                    "more batches in process than machines.");
        }
        Time processing_time = 0;
        for (int64_t pos = model.batches_starts[batch_id];
                pos < model.batches_starts[batch_id + 1];
                ++pos) {
            processing_time = (std::max)(
                    processing_time,
                    instance.job(model.batches_jobs[pos]).processing_times[0]);
        }
        machines_ends[machine_id] = start + processing_time;
        machines_batches[machine_id].push_back(batch);
    }

    for (MachineId machine_id = 0;
            machine_id < instance.number_of_machines();
            ++machine_id) {
        for (const auto& batch: machines_batches[machine_id]) {
            solution_builder.append_batch(machine_id, batch.first);
            for (int64_t pos = model.batches_starts[batch.second];
                    pos < model.batches_starts[batch.second + 1];
                    ++pos) {
                solution_builder.add_job_to_last_batch(
                        machine_id,
                        model.batches_jobs[pos]);
            }
        }
    }
    return solution_builder.build();
}

/** Smallest integer larger than a value up to the solver tolerance. */
Time ceil_bound(double value)
{
    return std::ceil(value - 1e-6 * (std::max)(1.0, std::abs(value)));
}

void update_bound(
        const Instance& instance,
        AlgorithmFormatter& algorithm_formatter,
        Time bound,
        const std::string& s)
{
    if (instance.objective() == Objective::TotalFlowTime) {
        algorithm_formatter.update_total_flow_time_bound(bound, s);
    } else {
        algorithm_formatter.update_total_tardiness_bound(bound, s);
    }
}

}  // namespace

const MilpSetPartitioningOutput batchschedulingsolver::milp_set_partitioning(
        const Instance& instance,
        const MilpSetPartitioningParameters& parameters)
{
    if (instance.objective() != Objective::TotalFlowTime
            && instance.objective() != Objective::TotalTardiness) {
        throw std::invalid_argument(
                FUNC_SIGNATURE + ": "
                "only the total flow time and total tardiness objectives "
                "are supported.");
    }
    if (!instance.machine_independent_processing_times()) {
        throw std::invalid_argument(
                FUNC_SIGNATURE + ": "
                "only identical machines are supported.");
    }
    for (MachineId machine_id = 1;
            machine_id < instance.number_of_machines();
            ++machine_id) {
        if (instance.machine(machine_id).capacity != instance.machine(0).capacity) {
            throw std::invalid_argument(
                    FUNC_SIGNATURE + ": "
                    "the machines must have the same capacity.");
        }
    }
    for (JobId job_id = 0; job_id < instance.number_of_jobs(); ++job_id) {
        const Job& job = instance.job(job_id);
        if (job.weight < 0) {
            throw std::invalid_argument(
                    FUNC_SIGNATURE + ": "
                    "the weights must be non-negative.");
        }
        if (job.size > instance.machine(0).capacity) {
            throw std::invalid_argument(
                    FUNC_SIGNATURE + ": "
                    "job " + std::to_string(job_id) + " doesn't fit in the machines.");
        }
    }
    if (parameters.solver != mathoptsolverscmake::SolverName::Highs) {
        throw std::invalid_argument(
                FUNC_SIGNATURE + ": "
                "only the HiGHS solver is supported.");
    }

    MilpSetPartitioningOutput output(instance);
    AlgorithmFormatter algorithm_formatter(instance, parameters, output);
    algorithm_formatter.start("Set-partitioning MILP");
    algorithm_formatter.print_header();

    SetPartitioningModel milp_model = create_milp_model(instance, parameters);
    output.horizon = milp_model.horizon;
    output.number_of_batches = milp_model.batches_starts.size() - 1;
    output.number_of_columns = milp_model.columns_batches.size() - milp_model.horizon;

#ifdef HIGHS_FOUND
    Highs highs;
    mathoptsolverscmake::reduce_printout(highs);
    mathoptsolverscmake::set_log_file(highs, "highs.log");
    mathoptsolverscmake::load(highs, milp_model.model);
    // The objective coefficients are integers, so an absolute gap below 1
    // proves optimality, while the default relative gap of HiGHS (1e-4)
    // doesn't.
    highs.setOptionValue("mip_rel_gap", 0.0);
    highs.setOptionValue("mip_abs_gap", 1.0 - 1e-6);

    // Linear relaxation.
    highs.setOptionValue("solve_relaxation", true);
    mathoptsolverscmake::set_time_limit(highs, parameters.timer.remaining_time());
    highs.run();
    if (highs.getModelStatus() == HighsModelStatus::kOptimal) {
        output.root_relaxation_value = highs.getInfo().objective_function_value;
        update_bound(
                instance,
                algorithm_formatter,
                ceil_bound(output.root_relaxation_value),
                "linear relaxation");
    }
    highs.setOptionValue("solve_relaxation", false);
    // Otherwise, HiGHS uses the solution of the linear relaxation as a
    // starting solution of the MILP and first solves a sub-MILP to repair it,
    // which doesn't respect the time limit.
    highs.clearSolver();
    // The presolve of the MILP can take minutes on models with hundreds of
    // thousands of columns, without checking the time limit, and doesn't
    // reduce them much (on a model with 250,302 columns, it removed 16 of
    // them in 97 s).
    highs.setOptionValue("presolve", std::string("off"));

    if (!parameters.timer.needs_to_end()) {
        mathoptsolverscmake::set_time_limit(highs, parameters.timer.remaining_time());
        highs.setCallback([
                &instance,
                &parameters,
                &milp_model,
                &output,
                &algorithm_formatter](
                    const int,
                    const std::string&,
                    const HighsCallbackOutput* highs_output,
                    HighsCallbackInput* highs_input,
                    void*)
                {
                    if (!highs_output->mip_solution.empty()) {
                        if (!output.solution.feasible()
                                || output.solution.objective_value()
                                > highs_output->mip_primal_bound + 0.5) {
                            Solution solution = retrieve_solution(
                                    instance, milp_model,
                                    highs_output->mip_solution);
                            algorithm_formatter.update_solution(
                                    solution,
                                    "node " + std::to_string(
                                        highs_output->mip_node_count));
                        }
                        // The dual bound given to this callback is not
                        // always valid (it can be larger than the optimal
                        // value), so the bound is only updated at the end.
                    }
                    if (parameters.timer.needs_to_end())
                        highs_input->user_interrupt = 1;
                },
                nullptr);
        highs.startCallback(HighsCallbackType::kCallbackMipImprovingSolution);
        highs.startCallback(HighsCallbackType::kCallbackMipInterrupt);
        mathoptsolverscmake::solve(highs);

        const HighsInfo& info = highs.getInfo();
        if (info.primal_solution_status == kSolutionStatusFeasible) {
            Solution solution = retrieve_solution(
                    instance, milp_model, mathoptsolverscmake::get_solution(highs));
            algorithm_formatter.update_solution(solution, "");
        }
        if (highs.getModelStatus() == HighsModelStatus::kOptimal
                && output.solution.feasible()) {
            update_bound(
                    instance,
                    algorithm_formatter,
                    output.solution.objective_value(),
                    "");
        } else if (std::isfinite(info.mip_dual_bound)) {
            update_bound(
                    instance,
                    algorithm_formatter,
                    ceil_bound(info.mip_dual_bound),
                    "");
        }
    }
#else
    throw std::invalid_argument(FUNC_SIGNATURE + ": HiGHS is not available.");
#endif

    algorithm_formatter.end();
    return output;
}
