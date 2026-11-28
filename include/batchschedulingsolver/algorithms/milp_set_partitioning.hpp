/**
 * Mixed-integer linear programming, time-indexed set-partitioning model
 *
 * Set-partitioning formulation (SPF) of Yang et al. (2022), with all the
 * columns enumerated: a column is a feasible batch and its start time.
 *
 * Problems:
 * - P_m | p-batch, B, size_j, r_j, incompatible families | sum w_j F_j
 * - P_m | p-batch, B, size_j, r_j, incompatible families | sum w_j T_j
 * (one machine or identical parallel machines with the same capacity)
 *
 * The number of columns grows exponentially with the number of jobs that fit
 * in a batch, so the model is only suited for small batches or instances
 * with many families.
 *
 * See doc/milp_set_partitioning.md.
 */

#pragma once

#include "batchschedulingsolver/algorithm_formatter.hpp"

#include "mathoptsolverscmake/common.hpp"

namespace batchschedulingsolver
{

struct MilpSetPartitioningParameters: Parameters
{
    /** MILP solver (only HiGHS is supported). */
    mathoptsolverscmake::SolverName solver = mathoptsolverscmake::SolverName::Highs;

    /**
     * Maximum number of columns (batch and start time) of the model.
     *
     * The algorithm throws std::runtime_error before building a larger
     * model.
     */
    int64_t maximum_number_of_columns = 1'000'000;


    virtual int format_width() const override { return 37; }

    virtual void format(std::ostream& os) const override
    {
        Parameters::format(os);
        int width = format_width();
        os
            << std::setw(width) << std::left << "Solver: " << solver << std::endl
            << std::setw(width) << std::left << "Max. # of columns: " << maximum_number_of_columns << std::endl
            ;
    }

    virtual nlohmann::json to_json() const override
    {
        nlohmann::json json = Parameters::to_json();
        json.merge_patch({
                {"MaximumNumberOfColumns", maximum_number_of_columns},
                });
        return json;
    }
};

struct MilpSetPartitioningOutput: Output
{
    MilpSetPartitioningOutput(
            const Instance& instance):
        Output(instance) { }


    /** Number of batches (columns without their start times). */
    int64_t number_of_batches = 0;

    /** Length of the time horizon. */
    Time horizon = 0;

    /** Number of columns (batch and start time). */
    int64_t number_of_columns = 0;

    /** Value of the linear relaxation. */
    double root_relaxation_value = 0.0;


    virtual nlohmann::json to_json() const override
    {
        nlohmann::json json = Output::to_json();
        json.merge_patch({
                {"NumberOfBatches", number_of_batches},
                {"Horizon", horizon},
                {"NumberOfColumns", number_of_columns},
                {"RootRelaxationValue", root_relaxation_value},
                });
        return json;
    }

    virtual int format_width() const override { return 31; }

    virtual void format(std::ostream& os) const override
    {
        Output::format(os);
        int width = format_width();
        os
            << std::setw(width) << std::left << "Number of batches: " << number_of_batches << std::endl
            << std::setw(width) << std::left << "Horizon: " << horizon << std::endl
            << std::setw(width) << std::left << "Number of columns: " << number_of_columns << std::endl
            << std::setw(width) << std::left << "Root relaxation value: " << root_relaxation_value << std::endl
            ;
    }
};

const MilpSetPartitioningOutput milp_set_partitioning(
        const Instance& instance,
        const MilpSetPartitioningParameters& parameters = {});

}
