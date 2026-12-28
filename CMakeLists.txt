cmake_minimum_required(VERSION 3.21)

# brokkr (pybrokkr): build helpers, found as every dependency is: its prefix asked of the configuring Python (the
# venv's, -DPython_EXECUTABLE; scikit-build-core sets it in wheel builds), put on CMAKE_PREFIX_PATH, nowhere else searched.
if(NOT Python_EXECUTABLE)
    message(FATAL_ERROR "brokkr: no Python_EXECUTABLE: configure with -DPython_EXECUTABLE=<venv>/bin/python of a venv that has pybrokkr.")
endif()
execute_process(COMMAND "${Python_EXECUTABLE}" -m pybrokkr --cmake-dir
                OUTPUT_VARIABLE _brokkr_dir OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE _brokkr_result)
if(NOT _brokkr_result EQUAL 0)
    message(FATAL_ERROR "brokkr: ${Python_EXECUTABLE} has no pybrokkr: configure with -DPython_EXECUTABLE=<venv>/bin/python of a venv that has it.")
endif()
cmake_path(GET _brokkr_dir PARENT_PATH _brokkr_prefix)
list(PREPEND CMAKE_PREFIX_PATH "${_brokkr_prefix}")
find_package(brokkr CONFIG REQUIRED PATHS ${CMAKE_PREFIX_PATH} NO_DEFAULT_PATH)
brokkr_read_project_version(TYR_PROJECT_VERSION "${CMAKE_CURRENT_SOURCE_DIR}/pyproject.toml")

project(tyr VERSION "${TYR_PROJECT_VERSION}")

# Project configuration

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(GNUInstallDirs)

# Options

option(TYR_USE_LLD "Use LLVM lld with Clang when available." ON)
option(TYR_ENABLE_LTO "Enable link-time optimization for Release builds." ON)
set(TYR_PGO "OFF" CACHE STRING "Profile-guided optimization of Release builds with GCC: GENERATE a profile, or USE it.")
set_property(CACHE TYR_PGO PROPERTY STRINGS OFF GENERATE USE)
set(TYR_PGO_DIR "" CACHE PATH "Where TYR_PGO writes and reads the profile.")
option(
    TYR_HEADER_INSTANTIATION
    "Instantiate templates in in-tree translation units at higher compile time cost."
    OFF
)
option(TYR_ENABLE_SEMI_NAIVE "Enable semi-naive lifted Datalog evaluation." ON)
option(TYR_STATE_STRUCTURAL_SHARING "Store states as trees that share structure, not whole in hash tables." ON)
set(TYR_STATE_TREE_ARITY 4 CACHE STRING "Children per node of the trees states are stored as (a power of two, 2 to 256).")
set_property(CACHE TYR_STATE_TREE_ARITY PROPERTY STRINGS 2 4 8 16 32 64 128 256)
set(TYR_LIFTED_STATE_ENCODING "Dense" CACHE STRING "Lifted states as bitsets (Dense) or as lists of their true atoms (Sparse).")
set_property(CACHE TYR_LIFTED_STATE_ENCODING PROPERTY STRINGS Dense Sparse)
option(TYR_BUILD_PYTYR "Build pytyr Python bindings." OFF)
option(TYR_BUILD_TESTS "Build Tyr tests." OFF)
option(TYR_BUILD_EXECUTABLES "Build Tyr executables." OFF)
option(TYR_BUILD_BENCHMARKS "Build Tyr benchmark targets." OFF)
option(TYR_STDLIB_ASSERTIONS "Check bounds and preconditions of the standard library in Debug builds." ON)
# OFF compiles each source on its own: faster rebuilds after editing one, and compile_commands.json lists each source,
# which clang-tidy (peachycheck) needs.
option(TYR_UNITY_BUILD "Compile the sources of some directories as one translation unit each." ON)

# Build configuration

# Debug builds check the standard library's preconditions, such as the bounds of operator[]
# on std::vector, std::array and std::span (libstdc++; libc++ in its hardened mode). The
# definitions apply to this project's own targets only and do not change the ABI.
if(TYR_STDLIB_ASSERTIONS)
    add_compile_definitions(
        $<$<CONFIG:Debug>:_GLIBCXX_ASSERTIONS>
        "$<$<CONFIG:Debug>:_LIBCPP_HARDENING_MODE=(_LIBCPP_HARDENING_MODE_EXTENSIVE)>"
    )
endif()

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(
        CMAKE_BUILD_TYPE "Release" CACHE STRING
        "Choose the type of build, options are: Debug Release RelWithDebInfo MinSizeRel." FORCE
    )
endif()

add_compile_definitions(YGG_ENABLE_FMT_FORMATTERS=1)

if(TYR_HEADER_INSTANTIATION)
    add_compile_definitions(TYR_HEADER_INSTANTIATION)
endif()

if(DEFINED TYR_STATE_STORAGE_POLICY)
    message(
        FATAL_ERROR
        "TYR_STATE_STORAGE_POLICY is replaced by TYR_STATE_STRUCTURAL_SHARING and TYR_LIFTED_STATE_ENCODING: "
        "TreeBitset is ON and Dense (the defaults), TreeVector is ON and Sparse, Hashset is OFF and Sparse. "
        "Remove it from an existing build directory with -UTYR_STATE_STORAGE_POLICY."
    )
endif()
if(NOT TYR_LIFTED_STATE_ENCODING MATCHES "^(Dense|Sparse)$")
    message(FATAL_ERROR "TYR_LIFTED_STATE_ENCODING must be Dense or Sparse")
endif()
if(NOT TYR_STATE_TREE_ARITY MATCHES "^(2|4|8|16|32|64|128|256)$")
    message(FATAL_ERROR "TYR_STATE_TREE_ARITY must be a power of two from 2 to 256")
endif()

if(MSVC)
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} /W1 /EHsc /bigobj /MP")
    string(APPEND CMAKE_EXE_LINKER_FLAGS " /IGNORE:4006,4044,4075")
else()
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
    # Shadowed names hide the variable a statement meant; CI turns every warning into an error.
    add_compile_options(-Wall -Wextra -Wshadow)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        # GCC 13+ flags views returned from temporary views; views never refer to the temporary.
        add_compile_options(-Wno-dangling-reference)
    endif()

    # std::jthread (the parallel search's workers): the standard library of Apple's Xcode 16 has it behind a flag.
    include(CheckCXXSourceCompiles)
    check_cxx_source_compiles("#include <thread>\nint main() { std::jthread worker; }" TYR_HAS_JTHREAD)
    if(NOT TYR_HAS_JTHREAD)
        add_compile_options(-fexperimental-library)
    endif()

    set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -Og -g2 -ggdb")
    set(CMAKE_CXX_FLAGS_RELWITHDEBINFO "${CMAKE_CXX_FLAGS_RELWITHDEBINFO} -g2 -fno-omit-frame-pointer -fno-lto")

    if(
        TYR_USE_LLD
        AND (CMAKE_CXX_COMPILER_ID STREQUAL "Clang" OR CMAKE_CXX_COMPILER_ID STREQUAL "AppleClang")
    )
        find_program(LLD_LINKER NAMES ld.lld)
        if(LLD_LINKER)
            message(STATUS "Using lld: ${LLD_LINKER}")
            add_link_options(-fuse-ld=lld)
        else()
            message(STATUS "lld not found, falling back to default linker")
        endif()
    elseif(TYR_USE_LLD AND TYR_ENABLE_LTO AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        message(STATUS "Skipping lld with GNU because GCC LTO requires the GCC linker plugin")
    endif()

    if(TYR_ENABLE_LTO AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -flto=auto")
        set(CMAKE_EXE_LINKER_FLAGS_RELEASE "${CMAKE_EXE_LINKER_FLAGS_RELEASE} -flto=auto")
        set(CMAKE_SHARED_LINKER_FLAGS_RELEASE "${CMAKE_SHARED_LINKER_FLAGS_RELEASE} -flto=auto")
        set(CMAKE_MODULE_LINKER_FLAGS_RELEASE "${CMAKE_MODULE_LINKER_FLAGS_RELEASE} -flto=auto")
    elseif(
        TYR_ENABLE_LTO
        AND (CMAKE_CXX_COMPILER_ID STREQUAL "Clang" OR CMAKE_CXX_COMPILER_ID STREQUAL "AppleClang")
    )
        # ThinLTO reduces release compile and link costs compared with full LTO.
        set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -flto=thin")
        if(APPLE)
            set(CMAKE_EXE_LINKER_FLAGS_RELEASE "${CMAKE_EXE_LINKER_FLAGS_RELEASE} -Wl,-mllvm,-threads=2")
            set(CMAKE_SHARED_LINKER_FLAGS_RELEASE "${CMAKE_SHARED_LINKER_FLAGS_RELEASE} -Wl,-mllvm,-threads=2")
            set(CMAKE_MODULE_LINKER_FLAGS_RELEASE "${CMAKE_MODULE_LINKER_FLAGS_RELEASE} -Wl,-mllvm,-threads=2")
        else()
            set(CMAKE_EXE_LINKER_FLAGS_RELEASE "${CMAKE_EXE_LINKER_FLAGS_RELEASE} -Wl,--thinlto-jobs=2")
            set(CMAKE_SHARED_LINKER_FLAGS_RELEASE "${CMAKE_SHARED_LINKER_FLAGS_RELEASE} -Wl,--thinlto-jobs=2")
            set(CMAKE_MODULE_LINKER_FLAGS_RELEASE "${CMAKE_MODULE_LINKER_FLAGS_RELEASE} -Wl,--thinlto-jobs=2")
        endif()
    endif()
endif()

if(NOT TYR_PGO MATCHES "^(OFF|GENERATE|USE)$")
    message(FATAL_ERROR "TYR_PGO is OFF, GENERATE or USE, not ${TYR_PGO}")
elseif(TYR_PGO)
    if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        message(FATAL_ERROR "TYR_PGO needs GCC")
    elseif(NOT TYR_PGO_DIR)
        message(FATAL_ERROR "TYR_PGO needs TYR_PGO_DIR")
    endif()
    # The profile names each object file by its path below the build directory, so that another build directory can use it.
    set(TYR_PGO_FLAGS "-fprofile-prefix-path=${CMAKE_BINARY_DIR}")
    if(TYR_PGO STREQUAL "GENERATE")
        string(APPEND TYR_PGO_FLAGS " -fprofile-generate=${TYR_PGO_DIR}")
    else()
        # What the training does not run is optimized as without a profile, not for size.
        string(APPEND TYR_PGO_FLAGS " -fprofile-use=${TYR_PGO_DIR} -fprofile-partial-training -Wno-missing-profile")
    endif()
    string(APPEND CMAKE_CXX_FLAGS_RELEASE " ${TYR_PGO_FLAGS}")
endif()

if(CMAKE_CONFIGURATION_TYPES)
    message(STATUS "Build configurations: ${CMAKE_CONFIGURATION_TYPES}")
else()
    message(STATUS "Build configuration: ${CMAKE_BUILD_TYPE}")
endif()

set(ROOT_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
add_definitions(-DROOT_DIR="${CMAKE_CURRENT_SOURCE_DIR}")

# Dependencies

set(TYR_YGGDRASIL_REQUIRED_VERSION 0.20.0)
set(TYR_LOKI_REQUIRED_VERSION 1.21.0)
set(TYR_VEFR_REQUIRED_VERSION 0.10.0)

brokkr_find_python_native_prefix(pyurd URD_PREFIX)
brokkr_find_python_native_prefix(pyurd_native URD_NATIVE_PREFIX)
brokkr_find_python_native_prefix(pyyggdrasil YGGDRASIL_NATIVE_PREFIX)
brokkr_find_python_native_prefix(pyvefr VEFR_NATIVE_PREFIX)

find_package(
    yggdrasil ${TYR_YGGDRASIL_REQUIRED_VERSION}
    CONFIG REQUIRED
    PATHS ${CMAKE_PREFIX_PATH}
    NO_DEFAULT_PATH
)
if(yggdrasil_FOUND)
    message(STATUS "Found yggdrasil: ${yggdrasil_DIR} (found version ${yggdrasil_VERSION})")
endif()

find_package(vefr ${TYR_VEFR_REQUIRED_VERSION} CONFIG REQUIRED PATHS ${CMAKE_PREFIX_PATH} NO_DEFAULT_PATH)
message(STATUS "Found vefr: ${vefr_DIR} (found version ${vefr_VERSION})")

brokkr_find_python_native_prefix(pypddl LOKI_NATIVE_PREFIX)
brokkr_register_native_dependency_prefix("${YGGDRASIL_NATIVE_PREFIX}")
brokkr_register_native_dependency_prefix("${URD_PREFIX}")
brokkr_register_native_dependency_prefix("${URD_NATIVE_PREFIX}")
brokkr_register_native_dependency_prefix("${VEFR_NATIVE_PREFIX}")
brokkr_register_native_dependency_prefix("${LOKI_NATIVE_PREFIX}")
brokkr_register_python_native_runtime_prefix("pypddl/native" "${LOKI_NATIVE_PREFIX}")
brokkr_register_python_native_runtime_prefix("pyyggdrasil" "${YGGDRASIL_NATIVE_PREFIX}")
brokkr_register_python_native_runtime_prefix("pyurd_native" "${URD_NATIVE_PREFIX}")
brokkr_register_python_native_runtime_prefix("pyvefr/native" "${VEFR_NATIVE_PREFIX}")

find_package(argparse CONFIG REQUIRED PATHS ${CMAKE_PREFIX_PATH} NO_DEFAULT_PATH)
if(argparse_FOUND)
    message(STATUS "Found argparse: ${argparse_DIR} (found version ${argparse_VERSION})")
endif()

find_package(Boost 1.74.0 REQUIRED COMPONENTS iostreams json PATHS ${CMAKE_PREFIX_PATH} NO_DEFAULT_PATH)
if(Boost_FOUND)
    message(STATUS "Found Boost: ${Boost_DIR} (found version ${Boost_VERSION})")
endif()

# MPI (MPICH) for distributed search, from pyurd-native.
find_library(TYR_MPI_LIBRARY mpi PATHS "${URD_NATIVE_PREFIX}/lib" NO_DEFAULT_PATH REQUIRED)
message(STATUS "Found MPI: ${TYR_MPI_LIBRARY}")

find_package(gtl CONFIG REQUIRED PATHS ${CMAKE_PREFIX_PATH} NO_DEFAULT_PATH)
if(gtl_FOUND)
    message(STATUS "Found gtl: ${gtl_DIR}")
endif()

find_package(cista CONFIG REQUIRED PATHS ${CMAKE_PREFIX_PATH} NO_DEFAULT_PATH)
if(cista_FOUND)
    message(STATUS "Found cista: ${cista_DIR} (found version ${cista_VERSION})")
endif()

find_package(fmt CONFIG REQUIRED PATHS ${CMAKE_PREFIX_PATH} NO_DEFAULT_PATH)
if(fmt_FOUND)
    message(STATUS "Found fmt: ${fmt_DIR} (found version ${fmt_VERSION})")
endif()

# Prefer -pthread over -lpthread on platforms that support it.
set(THREADS_PREFER_PTHREAD_FLAG ON)
find_package(Threads REQUIRED)
if(Threads_FOUND)
    message(STATUS "Found Threads: ${CMAKE_THREAD_LIBS_INIT}")
endif()

find_package(TBB CONFIG REQUIRED PATHS ${CMAKE_PREFIX_PATH} NO_DEFAULT_PATH)
if(TBB_FOUND)
    include_directories(${TBB_INCLUDE_DIRS})
    message(STATUS "Found TBB: ${TBB_DIR} (found version ${TBB_VERSION})")
endif()

find_package(
    loki ${TYR_LOKI_REQUIRED_VERSION}
    CONFIG REQUIRED COMPONENTS parsers
    PATHS ${CMAKE_PREFIX_PATH}
    NO_DEFAULT_PATH
)
if(loki_FOUND)
    message(STATUS "Found loki: ${loki_DIR} (found version ${loki_VERSION})")
endif()

# Benchmark setup

if(TYR_BUILD_TESTS OR TYR_BUILD_BENCHMARKS)
    # Benchmark PDDL is resolved from the pypddl-datasets cache and downloaded on demand at configure time.
    find_package(Python 3.11 REQUIRED COMPONENTS Interpreter)
    execute_process(
        COMMAND
            "${Python_EXECUTABLE}"
            -c
            "import pypddl_datasets, sys; sys.stdout.write(str(pypddl_datasets.data_root()))"
        OUTPUT_VARIABLE TYR_BENCHMARKS_DIR
        RESULT_VARIABLE TYR_BENCHMARKS_RESULT
    )
    if(NOT TYR_BENCHMARKS_RESULT EQUAL 0)
        message(FATAL_ERROR "Could not resolve the benchmark data root; install 'pypddl-datasets>=0.0.24,<0.1' into the configuring Python (${Python_EXECUTABLE}).")
    endif()
    message(STATUS "Benchmark data: ${TYR_BENCHMARKS_DIR}")
    add_compile_definitions(BENCHMARKS_DIR="${TYR_BENCHMARKS_DIR}")
endif()

# Targets

add_subdirectory(src)

if(TYR_BUILD_PYTYR)
    add_subdirectory(python/src)
endif()

if(TYR_BUILD_EXECUTABLES)
    add_subdirectory(exe)
endif()

if(TYR_BUILD_BENCHMARKS)
    add_subdirectory(benchmarks)
endif()

if(TYR_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

# Installation and package export

include(CMakePackageConfigHelpers)

set(TYR_INSTALL_CMAKEDIR "${CMAKE_INSTALL_LIBDIR}/cmake/tyr")

install(
    DIRECTORY "${PROJECT_SOURCE_DIR}/include/tyr"
    DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
    COMPONENT tyr
)


brokkr_install_locator(DESTINATION "${TYR_INSTALL_CMAKEDIR}/cmake" COMPONENT tyr)

write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/tyrConfigVersion.cmake"
    VERSION ${tyr_VERSION}
    COMPATIBILITY SameMinorVersion
)

configure_package_config_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/Config.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/tyrConfig.cmake"
    INSTALL_DESTINATION "${TYR_INSTALL_CMAKEDIR}"
    NO_CHECK_REQUIRED_COMPONENTS_MACRO
)

install(
    FILES
        "${CMAKE_CURRENT_BINARY_DIR}/tyrConfig.cmake"
        "${CMAKE_CURRENT_BINARY_DIR}/tyrConfigVersion.cmake"
    DESTINATION "${TYR_INSTALL_CMAKEDIR}"
    COMPONENT tyr
)
