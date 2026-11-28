#include "tests.hpp"
#include "batchschedulingsolver/algorithms/milp_set_partitioning.hpp"

using namespace batchschedulingsolver;

TEST_P(ExactAlgorithmTest, ExactAlgorithm)
{
    TestParams test_params = GetParam();
    const Instance instance = get_instance(test_params.files);
    const Solution solution = get_solution(instance, test_params.files);
    auto output = test_params.algorithm(instance);
    std::cout << std::endl;
    std::cout << "Reference solution" << std::endl;
    std::cout << "------------------" << std::endl;
    solution.format(std::cout, 1);
    EXPECT_EQ(output.solution.feasible(), true);
    EXPECT_EQ(output.solution.objective_value(), solution.objective_value());
    EXPECT_EQ(output.bound(), solution.objective_value());
}

// The total (weighted) flow time and total (weighted) tardiness instances on
// one machine and on identical parallel machines solved by the brute force,
// that the algorithm solves to optimality within 1 s.
INSTANTIATE_TEST_SUITE_P(
        MilpSetPartitioning,
        ExactAlgorithmTest,
        testing::ValuesIn(get_test_params(
                {
                    [](const Instance& instance)
                    {
                        MilpSetPartitioningParameters parameters;
                        parameters.verbosity_level = 0;
                        return milp_set_partitioning(instance, parameters);
                    },
                },
                {
                    get_test_instance_paths(get_path({"test", "algorithms", "milp_set_partitioning_test.txt"})),
                })));
