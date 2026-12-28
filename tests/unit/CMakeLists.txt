enable_testing()

find_package(GTest "1.11.0" REQUIRED COMPONENTS GTest PATHS ${CMAKE_PREFIX_PATH} NO_DEFAULT_PATH)

# The tests' main, compiled once for all of them (an object library: it links nothing).
add_library(tyr_test_main OBJECT "${PROJECT_SOURCE_DIR}/tests/support/main.cpp")
target_link_libraries(tyr_test_main PRIVATE tyr::core TBB::tbb GTest::gtest)
target_include_directories(tyr_test_main PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
function(add_gtest test_name)
    add_executable(${test_name} ${ARGN} $<TARGET_OBJECTS:tyr_test_main>)
    target_link_libraries(${test_name} PRIVATE tyr::core TBB::tbb GTest::gtest)
    target_include_directories(${test_name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    add_test(NAME ${test_name} COMMAND ${test_name})
    set_tests_properties(${test_name} PROPERTIES FAIL_REGULAR_EXPRESSION "does NOT link in any test case;Running 0 tests")
endfunction()

# Compile related repository families together while keeping one source per public family.

add_gtest(
    formalism_core_types
    "formalism/row.cpp"
    "formalism/binary_operator.cpp"
    "formalism/function.cpp"
    "formalism/function_term_value.cpp"
    "formalism/literal.cpp"
    "formalism/multi_operator.cpp"
    "formalism/numeric_effect.cpp"
    "formalism/object.cpp"
    "formalism/parameter.cpp"
    "formalism/predicate.cpp"
    "formalism/term.cpp"
    "formalism/unary_operator.cpp"
    "formalism/variable.cpp"
)

add_gtest(
    formalism_datalog_types
    "formalism/datalog/conjunctive_condition.cpp"
    "formalism/datalog/program.cpp"
    "formalism/datalog/rule.cpp"
    "formalism/datalog/rule_cost.cpp"
)

add_gtest(
    formalism_planning_types
    "formalism/planning/action.cpp"
    "formalism/planning/atom.cpp"
    "formalism/planning/axiom.cpp"
    "formalism/planning/conditional_effect.cpp"
    "formalism/planning/conjunctive_condition.cpp"
    "formalism/planning/conjunctive_effect.cpp"
    "formalism/planning/domain.cpp"
    "formalism/planning/fdr_fact.cpp"
    "formalism/planning/fdr_variable.cpp"
    "formalism/planning/builders.cpp"
    "formalism/planning/formatter.cpp"
    "formalism/planning/function_term.cpp"
    "formalism/planning/metric.cpp"
    "formalism/planning/parser.cpp"
    "formalism/planning/task.cpp"
)

add_gtest(
    planning_match_tree_types
    "planning/successors/ground/match_tree/nodes/atom.cpp"
    "planning/successors/ground/match_tree/nodes/constraint.cpp"
    "planning/successors/ground/match_tree/nodes/generator.cpp"
    "planning/successors/ground/match_tree/nodes/negative_fact.cpp"
    "planning/successors/ground/match_tree/nodes/variable.cpp"
)

# Type tests of one directory include the same headers and check their types against them: batched, the headers and
# the types are compiled once (brokkr's template rules, rule 11). Each file has its own namespace, tyr::tests::<path>.
target_link_libraries(formalism_planning_types PRIVATE Boost::json)
brokkr_unity_directories(formalism_core_types ENABLED ${TYR_UNITY_BUILD} DIRECTORIES formalism)
brokkr_unity_directories(formalism_datalog_types ENABLED ${TYR_UNITY_BUILD} DIRECTORIES formalism/datalog)
brokkr_unity_directories(formalism_planning_types ENABLED ${TYR_UNITY_BUILD} DIRECTORIES formalism/planning)
brokkr_unity_directories(planning_match_tree_types ENABLED ${TYR_UNITY_BUILD} DIRECTORIES planning/successors/ground/match_tree/nodes)

add_gtest(
    planning_state_types
    "planning/states/ground_state.cpp"
    "planning/states/lifted_state.cpp"
    "planning/states/state.cpp"
)

add_gtest(planning_applicability "planning/successors/applicability.cpp" "planning/successors/applicability_schema.cpp")
add_gtest(planning_plan_reconstruction "planning/environments/deterministic/plans/plan_reconstruction.cpp")
add_gtest(planning_search_engine "planning/environments/deterministic/algorithms/search_engine.cpp")
target_include_directories(planning_search_engine PRIVATE ${PROJECT_SOURCE_DIR}/src)
add_gtest(planning_message_vocabulary "planning/environments/deterministic/algorithms/message_vocabulary.cpp")
target_include_directories(planning_message_vocabulary PRIVATE ${PROJECT_SOURCE_DIR}/src)
add_gtest(tyr_umbrella_header "tyr.cpp")
add_gtest(planning_workers "planning/workers.cpp")
add_gtest(planning_task_layers "planning/tasks/task_layers.cpp")
add_gtest(planning_state_routing "planning/environments/deterministic/algorithms/state_routing.cpp")
target_include_directories(planning_state_routing PRIVATE ${PROJECT_SOURCE_DIR}/src)
add_gtest(formalism_planning_invariants_synthesis "formalism/planning/invariants/synthesis.cpp")
target_link_libraries(formalism_planning_invariants_synthesis PRIVATE Boost::json)
add_gtest(planning_invariant_order "planning/tasks/lifted/invariant_order.cpp")
add_gtest(planning_goal_relevance "planning/tasks/lifted/goal_relevance.cpp")
add_gtest(planning_task_grounder "planning/tasks/lifted/task_grounder.cpp")
add_gtest(planning_temporal_network "planning/states/temporal_network.cpp")
add_gtest(planning_outcome_successors "planning/environments/successors/outcome_successors.cpp")
add_gtest(planning_temporal_successors "planning/successors/temporal_successors.cpp")
add_gtest(planning_initial_successors "planning/successors/initial_successors.cpp")
# It counts allocations: urd::count_allocations replaces operator new and delete in this executable.
target_link_libraries(planning_initial_successors PRIVATE urd::count_allocations)
add_gtest(formalism_unification "formalism/unification.cpp")
add_gtest(formalism_numeric_expression_utils "formalism/numeric_expression_utils.cpp")
add_gtest(formalism_analysis_static_literal_compatibility "formalism/analysis/static_literal_compatibility.cpp")
target_include_directories(formalism_analysis_static_literal_compatibility PRIVATE ${PROJECT_SOURCE_DIR}/src)
add_gtest(formalism_analysis_cardinality "formalism/analysis/cardinality.cpp")
target_include_directories(formalism_analysis_cardinality PRIVATE ${PROJECT_SOURCE_DIR}/src)

add_gtest(formalism_relational "formalism/relational/operations.cpp")

add_gtest(datalog_cost_policy "datalog/cost_policy.cpp")
add_gtest(datalog_ground_solver "datalog/ground/solver.cpp")
add_gtest(datalog_lifted_assignment_sets "datalog/assignment_sets.cpp")
add_gtest(datalog_lifted_solver "datalog/lifted/solver.cpp")
target_link_libraries(datalog_lifted_solver PRIVATE Boost::iostreams Boost::json)
add_gtest(datalog_lifted_delta_kckp "datalog/lifted/kckp/delta_kckp.cpp")


foreach(heuristic rpg_max rpg_add rpg_ff lmcut landmark_count positive_normal_form)
    add_gtest(planning_heuristics_${heuristic} "planning/heuristics/${heuristic}.cpp")
    target_link_libraries(planning_heuristics_${heuristic} PRIVATE Boost::json)
endforeach()
target_link_libraries(planning_heuristics_lmcut PRIVATE urd::count_allocations)
add_gtest(planning_landmarks "planning/landmarks.cpp")
target_link_libraries(planning_landmarks PRIVATE Boost::json)

foreach(algorithm brfs astar_eager gbfs_lazy iw siw)
    add_gtest(planning_algorithms_${algorithm}_statistics "planning/environments/deterministic/algorithms/${algorithm}/statistics.cpp")
    target_link_libraries(planning_algorithms_${algorithm}_statistics PRIVATE Boost::json)
endforeach()
add_gtest(planning_algorithms_utils "planning/environments/deterministic/algorithms/utils.cpp")
add_gtest(planning_algorithms_iw_novelty_table "planning/environments/deterministic/algorithms/iw/novelty_table.cpp")
add_gtest(planning_algorithms_serialized "planning/environments/deterministic/algorithms/serialized.cpp")
target_link_libraries(planning_algorithms_serialized PRIVATE Boost::json)

add_gtest(planning_serialization "planning/serialization.cpp" "planning/serialization_runtime.cpp")
target_link_libraries(planning_serialization PRIVATE Boost::json)
