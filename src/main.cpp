#include "batchschedulingsolver/algorithm_formatter.hpp"
#include "batchschedulingsolver/instance_builder.hpp"
#include "batchschedulingsolver/algorithms/greedy_longest_processing_time.hpp"
#include "batchschedulingsolver/algorithms/milp_rank_based.hpp"
#include "batchschedulingsolver/algorithms/milp_arc_flow.hpp"
#include "batchschedulingsolver/algorithms/milp_set_partitioning.hpp"
#include "batchschedulingsolver/algorithms/brute_force.hpp"
#include "batchschedulingsolver/algorithms/tree_search.hpp"
#include "batchschedulingsolver/algorithms/local_search.hpp"
#include "batchschedulingsolver/algorithms/column_generation.hpp"

#include <boost/program_options.hpp>
#include <boost/filesystem.hpp>

#include <string>

using namespace batchschedulingsolver;
namespace po = boost::program_options;

void read_args(
        batchschedulingsolver::Parameters& parameters,
        const po::variables_map& vm)
{
    parameters.timer.set_sigint_handler();
    parameters.messages_to_stdout = true;
    if (vm.count("time-limit"))
        parameters.timer.set_time_limit(vm["time-limit"].as<double>());
    if (vm.count("verbosity-level"))
        parameters.verbosity_level = vm["verbosity-level"].as<int>();
    if (vm.count("log2stderr"))
        parameters.log_to_stderr = vm["log-to-stderr"].as<bool>();
    if (vm.count("log"))
        parameters.log_path = vm["log"].as<std::string>();
    parameters.log_to_stderr = vm.count("log-to-stderr");
    bool only_write_at_the_end = vm.count("only-write-at-the-end");
    if (!only_write_at_the_end) {

        std::string certificate_path = "";
        if (vm.count("certificate"))
            certificate_path = vm["certificate"].as<std::string>();

        std::string json_output_path = "";
        if (vm.count("output"))
            json_output_path = vm["output"].as<std::string>();
        std::string certificate_format = "json";
        if (vm.count("certificate-format"))
            certificate_format = vm["certificate-format"].as<std::string>();

        parameters.new_solution_callback = [
            json_output_path,
            certificate_path,
            certificate_format](
                    const batchschedulingsolver::Output& output)
        {
            if (!json_output_path.empty())
                output.write_json_output(json_output_path);
            if (!certificate_path.empty()) {
                output.solution.write(
                        certificate_path,
                        certificate_format);
            }
        };
    }
}

Output run(
        const Instance& instance,
        const po::variables_map& vm)
{
    Seed seed = 0;
    if (vm.count("seed"))
        seed = vm["seed"].as<Seed>();
    std::mt19937_64 generator(seed);
    //Solution solution = (vm.count("initial-solution"))?
    //    Solution(instance, vm["initial-solution"].as<std::string>()):
    //    Solution(instance);

    // Run algorithm.
    std::string algorithm = vm["algorithm"].as<std::string>();

    if (algorithm == "greedy-longest-processing-time") {
        Parameters parameters;
        read_args(parameters, vm);
        return greedy_longest_processing_time(instance, parameters);

    } else if (algorithm == "milp-rank-based-three-index-no-starts") {
        MilpRankBasedParameters parameters;
        read_args(parameters, vm);
        if (vm.count("solver"))
            parameters.solver = vm["solver"].as<mathoptsolverscmake::SolverName>();
        return milp_rank_based_three_index_no_starts(instance, parameters);

    } else if (algorithm == "milp-rank-based-three-index") {
        MilpRankBasedParameters parameters;
        read_args(parameters, vm);
        if (vm.count("solver"))
            parameters.solver = vm["solver"].as<mathoptsolverscmake::SolverName>();
        return milp_rank_based_three_index(instance, parameters);

    } else if (algorithm == "milp-rank-based-two-index-no-starts") {
        MilpRankBasedParameters parameters;
        read_args(parameters, vm);
        if (vm.count("solver"))
            parameters.solver = vm["solver"].as<mathoptsolverscmake::SolverName>();
        return milp_rank_based_two_index_no_starts(instance, parameters);

    } else if (algorithm == "milp-rank-based-two-index") {
        MilpRankBasedParameters parameters;
        read_args(parameters, vm);
        if (vm.count("solver"))
            parameters.solver = vm["solver"].as<mathoptsolverscmake::SolverName>();
        return milp_rank_based_two_index(instance, parameters);

    } else if (algorithm == "milp-arc-flow") {
        MilpArcFlowParameters parameters;
        read_args(parameters, vm);
        if (vm.count("solver"))
            parameters.solver = vm["solver"].as<mathoptsolverscmake::SolverName>();
        return milp_arc_flow(instance, parameters);

    } else if (algorithm == "milp-set-partitioning") {
        MilpSetPartitioningParameters parameters;
        read_args(parameters, vm);
        if (vm.count("solver"))
            parameters.solver = vm["solver"].as<mathoptsolverscmake::SolverName>();
        if (vm.count("maximum-number-of-columns"))
            parameters.maximum_number_of_columns = vm["maximum-number-of-columns"].as<int64_t>();
        return milp_set_partitioning(instance, parameters);

    } else if (algorithm == "brute-force") {
        Parameters parameters;
        read_args(parameters, vm);
        return brute_force(instance, parameters);

    } else if (algorithm == "local-search") {
        LocalSearchParameters parameters;
        read_args(parameters, vm);
        if (vm.count("maximum-number-of-iterations"))
            parameters.maximum_number_of_iterations = vm["maximum-number-of-iterations"].as<int64_t>();
        return local_search(instance, generator, nullptr, parameters);

    } else if (algorithm == "column-generation") {
        ColumnGenerationParameters parameters;
        read_args(parameters, vm);
        if (vm.count("source-first-branching"))
            parameters.source_first_branching = vm["source-first-branching"].as<bool>();
        if (vm.count("solver"))
            parameters.solver = vm["solver"].as<mathoptsolverscmake::SolverName>();
        return column_generation(instance, parameters);

    } else if (algorithm == "tree-search") {
        TreeSearchParameters parameters;
        read_args(parameters, vm);
        return tree_search(instance, parameters);

    } else {
        throw std::invalid_argument(
                FUNC_SIGNATURE + ": "
                "unknown algorithm \"" + algorithm + "\".");
    }

    return Output(instance);
}

int main(int argc, char *argv[])
{

    // Parse program options
    po::options_description desc("Allowed options");
    desc.add_options()
        (",h", "Produce help message")

        ("input,i", po::value<std::string>()->required(), "Input path")
        ("format,f", po::value<std::string>(), "Input format")

        ("algorithm,a", po::value<std::string>()->required(), "set algorithm")

        ("output,o", po::value<std::string>(), "Output path")
        ("certificate,c", po::value<std::string>(), "Certificate path")
        ("log,l", po::value<std::string>(), "Log path")
        ("time-limit,t", po::value<double>(), "Time limit in seconds")
        ("seed,s", po::value<Seed>(), "Seed")
        ("only-write-at-the-end,e", "Only write output and certificate files at the end")
        ("verbosity-level,v", po::value<int>(), "Verbosity level")
        ("log-to-stderr,w", "Write log in stderr")

        ("solver,", po::value<mathoptsolverscmake::SolverName>(), "set solver")
        ("source-first-branching,", po::value<bool>(), "column generation: fix the arcs from the source")
        ("maximum-number-of-columns,", po::value<int64_t>(), "set-partitioning MILP: maximum number of columns")
        ("maximum-number-of-iterations,", po::value<int64_t>(), "Maximum number of iterations (local search)")
        ;
    po::variables_map vm;
    po::store(po::parse_command_line(argc, argv, desc), vm);
    if (vm.count("help")) {
        std::cout << desc << std::endl;;
        return 1;
    }
    try {
        po::notify(vm);
    } catch (const po::required_option& e) {
        std::cout << desc << std::endl;;
        return 1;
    }

    // Build instance.
    InstanceBuilder instance_builder;
    std::string input_format = "";
    if (vm.count("format"))
        input_format = vm["format"].as<std::string>(),
    instance_builder.read(
            vm["input"].as<std::string>(),
            input_format);
    Instance instance = instance_builder.build();

    // Run.
    Output output = run(instance, vm);

    // Write output.
    if (vm.count("certificate")) {
        std::string certificate_format = "json";
        if (vm.count("certificate-format"))
            certificate_format = vm["certificate-format"].as<std::string>();
        output.solution.write(
                vm["certificate"].as<std::string>(),
                certificate_format);
    }
    if (vm.count("output"))
        output.write_json_output(vm["output"].as<std::string>());

    return 0;
}
