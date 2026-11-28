add_library(BatchSchedulingSolver_batchschedulingsolver)
target_sources(BatchSchedulingSolver_batchschedulingsolver PRIVATE
    instance.cpp
    instance_builder.cpp
    solution.cpp
    solution_builder.cpp
    algorithm_formatter.cpp)
target_include_directories(BatchSchedulingSolver_batchschedulingsolver PUBLIC
    ${PROJECT_SOURCE_DIR}/include)
target_include_directories(BatchSchedulingSolver_batchschedulingsolver PRIVATE
    ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(BatchSchedulingSolver_batchschedulingsolver PUBLIC
    OptimizationTools::utils)
add_library(BatchSchedulingSolver::batchschedulingsolver ALIAS BatchSchedulingSolver_batchschedulingsolver)

add_subdirectory(algorithms)

if(BATCHSCHEDULINGSOLVER_BUILD_MAIN)
    add_executable(BatchSchedulingSolver_main)
    target_sources(BatchSchedulingSolver_main PRIVATE
        main.cpp)
    target_link_libraries(BatchSchedulingSolver_main PUBLIC
        BatchSchedulingSolver_batchschedulingsolver
        BatchSchedulingSolver_greedy_longest_processing_time
        BatchSchedulingSolver_milp_rank_based
        BatchSchedulingSolver_milp_arc_flow
        BatchSchedulingSolver_brute_force
        BatchSchedulingSolver_tree_search
        BatchSchedulingSolver_local_search
        BatchSchedulingSolver_column_generation
        BatchSchedulingSolver_milp_set_partitioning
        Boost::program_options
        Boost::filesystem)
    set_target_properties(BatchSchedulingSolver_main PROPERTIES OUTPUT_NAME "batchschedulingsolver")
    install(TARGETS BatchSchedulingSolver_main)
endif()

add_library(BatchSchedulingSolver_generator)
target_sources(BatchSchedulingSolver_generator PRIVATE
    generator.cpp)
target_link_libraries(BatchSchedulingSolver_generator PUBLIC
    BatchSchedulingSolver_batchschedulingsolver)
add_library(BatchSchedulingSolver::generator ALIAS BatchSchedulingSolver_generator)

if(BATCHSCHEDULINGSOLVER_BUILD_MAIN)
    add_executable(BatchSchedulingSolver_generator_main)
    target_sources(BatchSchedulingSolver_generator_main PRIVATE
        generator_main.cpp)
    target_link_libraries(BatchSchedulingSolver_generator_main PUBLIC
        BatchSchedulingSolver_generator
        Boost::program_options)
    set_target_properties(BatchSchedulingSolver_generator_main PROPERTIES OUTPUT_NAME "batchschedulingsolver_generator")
    install(TARGETS BatchSchedulingSolver_generator_main)
endif()
