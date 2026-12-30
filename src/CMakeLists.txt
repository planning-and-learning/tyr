set(SUBDIRECTORIES "buffer" "common" "formalism" "datalog" "planning" "serialization")

set(TYR_SRC_FILES "")
set(TYR_PRIVATE_HEADER_FILES "")
set(TYR_PUBLIC_HEADER_FILES "")

foreach(subdir ${SUBDIRECTORIES})
    file(GLOB_RECURSE TMP_PRIVATE_HEADER_FILES "${subdir}/*.hpp" "${subdir}/**/*.hpp")
    list(APPEND TYR_PRIVATE_HEADER_FILES ${TMP_PRIVATE_HEADER_FILES})

    file(
        GLOB_RECURSE TMP_PUBLIC_HEADER_FILES
        "../include/tyr/${subdir}/*.hpp"
        "../include/tyr/${subdir}/**/*.hpp"
    )
    list(APPEND TYR_PUBLIC_HEADER_FILES ${TMP_PUBLIC_HEADER_FILES})
endforeach()


add_library(
    core SHARED ${TYR_PRIVATE_HEADER_FILES} ${TYR_PUBLIC_HEADER_FILES}
    formalism/datalog/analysis/listeners.cpp
    formalism/datalog/analysis/program_domains.cpp
    formalism/datalog/analysis/stratification.cpp
    formalism/planning/analysis/task_domains.cpp
    formalism/planning/analysis/domains_translation.cpp

    formalism/formatter.cpp
    formalism/grounder.cpp
    formalism/repository.cpp
    formalism/repository_builder.cpp
    formalism/relational/free_relations.cpp
    formalism/relational/plan_construction.cpp
    formalism/relational/plan_data.cpp
    formalism/repository_terms.cpp
    formalism/repository_expressions.cpp
    formalism/repository_actions_lifted.cpp
    formalism/repository_actions_ground.cpp
    formalism/repository_tasks.cpp
    formalism/repository_datalog.cpp
    formalism/variable_dependency_graph.cpp
    formalism/datalog/formatter.cpp
    formalism/datalog/grounder.cpp

    formalism/planning/invariants/constraints.cpp
    formalism/planning/invariants/matching.cpp
    formalism/planning/invariants/matcher.cpp
    formalism/planning/invariants/mutexes.cpp
    formalism/planning/invariants/normalization.cpp
    formalism/planning/invariants/ordering.cpp
    formalism/planning/invariants/proof.cpp
    formalism/planning/invariants/refinement.cpp
    formalism/planning/invariants/synthesis.cpp
    formalism/planning/formatter.cpp
    formalism/planning/grounder.cpp
    formalism/planning/effect_binder.cpp
    formalism/planning/fdr_context.cpp
    formalism/planning/loki_to_tyr.cpp
    formalism/planning/parser.cpp
    formalism/planning/planning_task.cpp

    datalog/formatter.cpp
    datalog/translator/decompose_static_literals.cpp
    datalog/translator/drop_achieved_heads.cpp
    datalog/translator/positive_normal_form.cpp
    datalog/translator/restrict_variables.cpp
    datalog/translator/split_rules.cpp
    datalog/translator/renumber_variables.cpp
    datalog/static_rule_filter.cpp
    datalog/policies/annotation.cpp
    datalog/policies/cost.cpp
    datalog/policies/termination.cpp
    datalog/lifted/programs/program.cpp
    datalog/lifted/workspaces/facts.cpp
    datalog/lifted/workspaces/program.cpp
    datalog/lifted/kckp/workspaces/rule.cpp
    datalog/lifted/kckp/workspaces/program.cpp
    datalog/lifted/applicability.cpp
    datalog/lifted/applicability_lifted.cpp
    datalog/lifted/kckp/assignment_sets.cpp
    datalog/lifted/solver.cpp
    datalog/lifted/kckp/consistency_graph.cpp
    datalog/ground/programs/program.cpp
    datalog/ground/workspaces/facts.cpp
    datalog/ground/workspaces/program.cpp
    datalog/ground/solver.cpp
    datalog/lifted/scheduler.cpp

    planning/formatter.cpp
    planning/states/storages/policies/numeric.cpp
    planning/states/storages/ground/state_storage.cpp

    planning/landmarks.cpp
    planning/heuristics/action_cost_policy.cpp
    planning/heuristics/heuristic.cpp
    planning/heuristics/goal_count.cpp
    planning/heuristics/landmark_count.cpp
    planning/heuristics/lmcut.cpp
    planning/heuristics/rpg_add.cpp
    planning/heuristics/rpg_ff.cpp
    planning/heuristics/rpg_max.cpp
    planning/states/state.cpp
    planning/states/state_delta.cpp
    planning/states/state_repository.cpp
    planning/states/state_symbol_repository.cpp

    planning/axioms/axiom_evaluator.cpp
    planning/successors/ground/match_tree.cpp
    planning/successors/ground/successor_generator.cpp
    planning/successors/lifted/successor_generator.cpp
    planning/tasks/lifted/causal_graph.cpp
    planning/tasks/lifted/goal_relevance.cpp
    planning/tasks/lifted/grounder.cpp
    planning/tasks/lifted/task_grounder.cpp

    planning/programs/lifted/action.cpp
    planning/programs/lifted/axiom.cpp
    planning/programs/common.cpp
    planning/programs/lifted/rpg.cpp
    planning/programs/lifted/ground.cpp
    planning/programs/ground/axiom.cpp
    planning/programs/ground/rpg.cpp

    planning/environments/deterministic/algorithms/astar_eager.cpp
    planning/environments/deterministic/algorithms/astar_eager/event_handler.cpp
    planning/environments/deterministic/algorithms/brfs.cpp
    planning/environments/deterministic/algorithms/brfs/event_handler.cpp
    planning/environments/deterministic/algorithms/gbfs_lazy.cpp
    planning/environments/deterministic/algorithms/gbfs_lazy/event_handler.cpp
    planning/environments/deterministic/algorithms/iw.cpp
    planning/environments/deterministic/algorithms/siw.cpp
    planning/environments/deterministic/algorithms/utils.cpp
    planning/environments/deterministic/algorithms/search_engine/mpi_transport.cpp


    planning/successors/applicability.cpp
    planning/successors/applicability_lifted.cpp
    planning/successors/firing.cpp
    planning/successors/schedule_recorder.cpp
    planning/tasks/task.cpp
    planning/nodes/nodes.cpp
    planning/environments/successors/successors.cpp
    planning/environments/deterministic/plans/plans.cpp
)
add_library(tyr::core ALIAS core)

# The sources of each directory listed share most of their instantiations: batched, they compile them once (brokkr's
# template rules, rule 11), each batch below the heaviest translation unit of the build. planning/lifted exceeds it in
# any batch.
brokkr_unity_directories(
    core
    ENABLED ${TYR_UNITY_BUILD}
    DIRECTORIES
        datalog
        datalog/ground/workspaces
        datalog/lifted
        datalog/lifted/kckp
        datalog/lifted/kckp/workspaces
        datalog/lifted/workspaces
        datalog/policies
        formalism
        formalism/datalog
        formalism/datalog/analysis
        formalism/planning/analysis
        formalism/planning/invariants
        planning
        planning/environments/deterministic/algorithms
        planning/axioms/ground
        planning/heuristics
        planning/programs/ground
        planning/programs/lifted
        planning/states
        planning/states/storages/ground
        planning/successors
        planning/successors/ground
        planning/tasks
)
# formalism/planning exceeds it merged whole: batched by family, its parsing and its grounding; the formatter compiles
# alone.
if(TYR_UNITY_BUILD)
    set_source_files_properties(formalism/planning/loki_to_tyr.cpp formalism/planning/parser.cpp PROPERTIES UNITY_GROUP formalism_planning_parsing)
    set_source_files_properties(formalism/planning/grounder.cpp formalism/planning/fdr_context.cpp formalism/planning/planning_task.cpp
                                PROPERTIES UNITY_GROUP formalism_planning_grounding)
endif()
# The repository's members, instantiated in their own source: the heaviest of the library's, alone.
set_source_files_properties(
    formalism/repository.cpp
    formalism/repository_builder.cpp
    formalism/relational/free_relations.cpp
    formalism/repository_terms.cpp
    formalism/repository_expressions.cpp
    formalism/repository_actions_lifted.cpp
    formalism/repository_actions_ground.cpp
    formalism/repository_tasks.cpp
    formalism/repository_datalog.cpp
    PROPERTIES SKIP_UNITY_BUILD_INCLUSION ON
)
# It sees the solver's definition: in one unit with the heuristics, they would instantiate the solver implicitly, and Apple's linker
# hides the explicit instantiations of the library behind those.
set_source_files_properties(planning/heuristics/action_cost_policy.cpp PROPERTIES SKIP_UNITY_BUILD_INCLUSION ON)
set_target_properties(core PROPERTIES OUTPUT_NAME tyr_core)

# An executable shares the state of inline functions (a function's static, as yggdrasil's next_layer) with this
# library. Under link-time optimization Apple's linker gives the executable its own copy unless it keeps its
# global symbols.
target_link_options(core INTERFACE "$<$<AND:$<PLATFORM_ID:Darwin>,$<STREQUAL:$<TARGET_PROPERTY:TYPE>,EXECUTABLE>>:LINKER:-export_dynamic>")

target_compile_features(core PUBLIC cxx_std_20)

if(TYR_ENABLE_SEMI_NAIVE)
    target_compile_definitions(core PUBLIC TYR_ENABLE_SEMI_NAIVE)
endif()

# How states are stored (tyr/planning/states/storages/policies/config.hpp), and the lifted pools of that encoding.
target_sources(core PRIVATE planning/states/storages/policies/ground/vectors.cpp)
if(TYR_LIFTED_STATE_ENCODING STREQUAL "Dense")
    target_sources(core PRIVATE planning/states/storages/policies/lifted/bitset.cpp)
    set(TYR_LIFTED_STATE_POOLS_HEADER "tyr/planning/states/storages/policies/lifted/bitset.hpp")
else()
    target_sources(core PRIVATE planning/states/storages/policies/lifted/vectors.cpp)
    set(TYR_LIFTED_STATE_POOLS_HEADER "tyr/planning/states/storages/policies/lifted/vectors.hpp")
endif()
target_compile_definitions(
    core
    PUBLIC
        TYR_STATE_STRUCTURAL_SHARING=$<BOOL:${TYR_STATE_STRUCTURAL_SHARING}>
        TYR_STATE_TREE_ARITY=${TYR_STATE_TREE_ARITY}
        TYR_LIFTED_STATE_ENCODING=${TYR_LIFTED_STATE_ENCODING}
        "TYR_LIFTED_STATE_POOLS_HEADER=\"${TYR_LIFTED_STATE_POOLS_HEADER}\""
)

target_include_directories(
    core
    PUBLIC
        "$<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/include>"
        "$<BUILD_INTERFACE:${BROKKR_NATIVE_DEPENDENCY_INCLUDE_DIRECTORIES}>"
        "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>"
)

foreach(prefix IN LISTS CMAKE_PREFIX_PATH)
    if(EXISTS "${prefix}/include")
        target_include_directories(core PUBLIC "$<BUILD_INTERFACE:${prefix}/include>")
    endif()
endforeach()

target_link_libraries(
    core
    PUBLIC
        yggdrasil::yggdrasil
        vefr::vefr
        TBB::tbb
        fmt::fmt
        gtl::gtl
        loki::parsers
        Boost::json
    PRIVATE
        Threads::Threads
        "${TYR_MPI_LIBRARY}"
)
target_include_directories(core SYSTEM PRIVATE "${URD_NATIVE_PREFIX}/include")

if(APPLE)
    set(TYR_LIBRARY_ORIGIN "@loader_path")
elseif(UNIX)
    set(TYR_LIBRARY_ORIGIN "$ORIGIN")
endif()

foreach(prefix IN LISTS CMAKE_PREFIX_PATH)
    if(EXISTS "${prefix}/${CMAKE_INSTALL_LIBDIR}")
        list(APPEND TYR_CORE_BUILD_RPATHS "${prefix}/${CMAKE_INSTALL_LIBDIR}")
    endif()
endforeach()

set_target_properties(
    core
    PROPERTIES
        BUILD_RPATH "${TYR_CORE_BUILD_RPATHS}"
        INSTALL_RPATH "${TYR_LIBRARY_ORIGIN}"
)

install(
    TARGETS core
    EXPORT tyrcoreTargets
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT tyr
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT tyr
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT tyr
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

install(
    EXPORT tyrcoreTargets
    NAMESPACE tyr::
    COMPONENT tyr
    FILE "tyrcoreTargets.cmake"
    DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/tyr"
)

export(
    EXPORT tyrcoreTargets
    FILE "${CMAKE_CURRENT_BINARY_DIR}/cmake/tyrcoreTargets.cmake"
    NAMESPACE tyr::
)
