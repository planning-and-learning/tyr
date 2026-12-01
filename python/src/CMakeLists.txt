find_package(
    Python 3.11 REQUIRED
    COMPONENTS Interpreter Development.Module
    OPTIONAL_COMPONENTS Development.SABIModule
)

find_package(nanobind CONFIG REQUIRED PATHS ${CMAKE_PREFIX_PATH} NO_DEFAULT_PATH)
message(STATUS "Found nanobind: ${nanobind_DIR} (found version ${nanobind_VERSION})")

brokkr_python_package_init(PYTYR pytyr)

file(
    GLOB_RECURSE PYTYR_FORMALISM_SOURCES
    CONFIGURE_DEPENDS
    "pytyr/formalism/*.cpp"
)

nanobind_add_module(
    _pytyr
    NB_SUPPRESS_WARNINGS
    module.cpp
    pytyr/module.cpp
    ${PYTYR_FORMALISM_SOURCES}
    pytyr/datalog/module.cpp
    pytyr/datalog/ground/module.cpp
    pytyr/datalog/lifted/module.cpp
    pytyr/planning/module.cpp
    pytyr/planning/states/serialization.cpp
    pytyr/planning/nodes/serialization.cpp
    pytyr/planning/successors/serialization.cpp
    pytyr/planning/successors/ground/match_tree.cpp
    pytyr/planning/environments/successors/serialization.cpp
    pytyr/planning/environments/deterministic/nodes/serialization.cpp
    pytyr/planning/environments/deterministic/plans/serialization.cpp
    pytyr/planning/tasks/ground/task.cpp
    pytyr/planning/tasks/lifted/task.cpp
    pytyr/planning/programs/lifted/programs.cpp
    pytyr/planning/ground/module.cpp
    pytyr/planning/ground/deterministic/module.cpp
    pytyr/planning/ground/general/module.cpp
    pytyr/planning/ground/nondeterministic/module.cpp
    pytyr/planning/ground/probabilistic/module.cpp
    pytyr/planning/ground/deterministic/astar_eager/module.cpp
    pytyr/planning/ground/deterministic/brfs/module.cpp
    pytyr/planning/ground/deterministic/gbfs_lazy/module.cpp
    pytyr/planning/ground/deterministic/iw/module.cpp
    pytyr/planning/ground/deterministic/siw/module.cpp
    pytyr/planning/lifted/module.cpp
    pytyr/planning/lifted/deterministic/module.cpp
    pytyr/planning/lifted/general/module.cpp
    pytyr/planning/lifted/nondeterministic/module.cpp
    pytyr/planning/lifted/probabilistic/module.cpp
    pytyr/planning/lifted/deterministic/astar_eager/module.cpp
    pytyr/planning/lifted/deterministic/brfs/module.cpp
    pytyr/planning/lifted/deterministic/gbfs_lazy/module.cpp
    pytyr/planning/lifted/deterministic/iw/module.cpp
    pytyr/planning/lifted/deterministic/siw/module.cpp
    BACKEND_MODULE nanobind_backend
)

target_link_libraries(_pytyr PRIVATE tyr::core TBB::tbb)
target_include_directories(_pytyr PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
# The bindings of one directory bind types of one family and share most of their instantiations: batched, they compile
# them once (brokkr's template rules, rule 11).
brokkr_unity_directories(_pytyr ENABLED ${TYR_UNITY_BUILD} DIRECTORIES pytyr/formalism/datalog)
# formalism and formalism/planning exceed the heaviest translation unit merged whole: batched by family, so that a batch
# instantiates only what its family shares. A source in no batch compiles alone: the conversions, the serialization
# hooks, the actions, the constraints, the rows and the task, each the heaviest of its directory.
if(TYR_UNITY_BUILD)
    set_source_files_properties(pytyr/formalism/atom.cpp pytyr/formalism/literal.cpp pytyr/formalism/function_term.cpp
                                pytyr/formalism/function_term_value.cpp pytyr/formalism/parameter.cpp pytyr/formalism/bound.cpp
                                pytyr/formalism/duration.cpp pytyr/formalism/bindings.cpp pytyr/formalism/module.cpp
                                pytyr/formalism/planning.cpp
                                PROPERTIES UNITY_GROUP pytyr_formalism_terms)
    set_source_files_properties(pytyr/formalism/unary_operator.cpp pytyr/formalism/binary_operator.cpp pytyr/formalism/multi_operator.cpp
                                pytyr/formalism/numeric_effect.cpp pytyr/formalism/conjunctive_condition.cpp
                                PROPERTIES UNITY_GROUP pytyr_formalism_expressions)
    set_source_files_properties(pytyr/formalism/planning/object.cpp pytyr/formalism/planning/variable.cpp pytyr/formalism/planning/parameters.cpp
                                pytyr/formalism/planning/predicate.cpp pytyr/formalism/planning/function.cpp
                                PROPERTIES UNITY_GROUP pytyr_formalism_planning_symbols)
    set_source_files_properties(pytyr/formalism/planning/choice_effect.cpp pytyr/formalism/planning/conditional_effect.cpp
                                pytyr/formalism/planning/conjunctive_effect.cpp pytyr/formalism/planning/axiom.cpp
                                PROPERTIES UNITY_GROUP pytyr_formalism_planning_effects)
    set_source_files_properties(pytyr/formalism/planning/fdr_fact.cpp pytyr/formalism/planning/fdr_variable.cpp
                                pytyr/formalism/planning/invariant.cpp pytyr/formalism/planning/invariants.cpp
                                PROPERTIES UNITY_GROUP pytyr_formalism_planning_invariants)
    set_source_files_properties(pytyr/formalism/planning/domain.cpp pytyr/formalism/planning/domains.cpp pytyr/formalism/planning/metric.cpp
                                pytyr/formalism/planning/parser.cpp pytyr/formalism/planning/bindings.cpp
                                PROPERTIES UNITY_GROUP pytyr_formalism_planning_problems)
endif()
# The bindings are the build's heaviest translation units: where memory is tight, cap how many compile at once
# (-DTYR_PYTHON_COMPILE_JOBS=6 at -j12 lowers the peak memory by about 3 GB for 10 s more), so that they do not take
# every parallel slot at the same time.
set(TYR_PYTHON_COMPILE_JOBS "" CACHE STRING "Most pytyr translation units compiled at once (Ninja); empty: no limit.")
brokkr_limit_compile_jobs(_pytyr JOBS "${TYR_PYTHON_COMPILE_JOBS}")

brokkr_python_module_rpaths(PYTYR _pytyr)

install(TARGETS _pytyr DESTINATION "pytyr" COMPONENT pytyr)

set_property(
    TARGET core PROPERTY INTERFACE_INCLUDE_DIRECTORIES
    "$<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/include>"
)
brokkr_install_native_export(
    PKG_UPPER PYTYR
    PACKAGE pytyr
    CONFIG_NAME tyr
    NAMESPACE tyr::
    EXPORT_NAME pytyrTyrcoreTargets
    EXPORT_FILE tyrcoreTargets.cmake
    TARGETS core
    HEADER_DIRS "${CMAKE_SOURCE_DIR}/include/tyr"
    CONFIG_TEMPLATE "${CMAKE_SOURCE_DIR}/Config.cmake.in"
    VERSION_FILE "${CMAKE_BINARY_DIR}/tyrConfigVersion.cmake"
)

brokkr_install_runtime_path_fixup(PYTYR pytyr)

set(PYTYR_GENERATED_VERSION_FILE "${CMAKE_CURRENT_BINARY_DIR}/pytyr/_version.py")
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/pytyr")
file(WRITE "${PYTYR_GENERATED_VERSION_FILE}" "__version__ = \"${PROJECT_VERSION}\"\n")
install(
    FILES "${PYTYR_GENERATED_VERSION_FILE}"
    DESTINATION "pytyr"
    COMPONENT pytyr
)

brokkr_install_python_files(
    pytyr "${CMAKE_CURRENT_SOURCE_DIR}"
    FILES
        pytyr/py.typed
        pytyr/__init__.py
        pytyr/__main__.py
        pytyr/__init__.pyi
        pytyr/formalism/__init__.py
        pytyr/datalog/__init__.py
        pytyr/datalog/ground/__init__.py
        pytyr/datalog/lifted/__init__.py
        pytyr/planning/__init__.py
        pytyr/planning/ground/__init__.py
        pytyr/planning/ground/deterministic/__init__.py
        pytyr/planning/ground/deterministic/astar_eager/__init__.py
        pytyr/planning/ground/deterministic/brfs/__init__.py
        pytyr/planning/ground/deterministic/gbfs_lazy/__init__.py
        pytyr/planning/ground/deterministic/iw/__init__.py
        pytyr/planning/ground/deterministic/siw/__init__.py
        pytyr/planning/ground/general/__init__.py
        pytyr/planning/ground/nondeterministic/__init__.py
        pytyr/planning/ground/probabilistic/__init__.py
        pytyr/planning/lifted/__init__.py
        pytyr/planning/lifted/deterministic/__init__.py
        pytyr/planning/lifted/deterministic/astar_eager/__init__.py
        pytyr/planning/lifted/deterministic/brfs/__init__.py
        pytyr/planning/lifted/deterministic/gbfs_lazy/__init__.py
        pytyr/planning/lifted/deterministic/iw/__init__.py
        pytyr/planning/lifted/deterministic/siw/__init__.py
        pytyr/planning/lifted/general/__init__.py
        pytyr/planning/lifted/nondeterministic/__init__.py
        pytyr/planning/lifted/probabilistic/__init__.py
)

brokkr_install_provider_env(
    PYTYR pytyr
    PREFIXES "${LOKI_NATIVE_PREFIX}" "${YGGDRASIL_NATIVE_PREFIX}" "${URD_NATIVE_PREFIX}" "${VEFR_NATIVE_PREFIX}"
)

brokkr_install_python_stubs(
    PYTYR pytyr
    MODULE pytyr._pytyr
    PRIVATE_MODULE _pytyr
    RENAME_PACKAGES pytyr pypddl pyyggdrasil
)

add_custom_target(pytyr_wheel DEPENDS _pytyr)
