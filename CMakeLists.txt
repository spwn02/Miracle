cmake_minimum_required(VERSION 4.4 FATAL_ERROR)

# CMake has no level 29: the reference toolchain retargets level 26 at
# -std=c++29.
set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# CMake 4.4 still gates import std support behind its experimental UUID.
# Standalone Miracle can enable it itself because CXX has not been discovered
# yet. A superproject must enable the gate before its own project() call.
if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR
   AND CMAKE_VERSION LESS 4.5
   AND NOT DEFINED CMAKE_EXPERIMENTAL_CXX_IMPORT_STD)
  set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "f35a9ac6-8463-4d38-8eec-5d6008153e7d")
endif()

project(
  Miracle
  VERSION 0.6.0
  DESCRIPTION "A modern C++29 foundation library."
  LANGUAGES CXX)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
include(cmake/Capabilities.cmake)
include(cmake/Features.cmake)

if(NOT CMAKE_GENERATOR MATCHES "^Ninja")
  message(
    FATAL_ERROR
      "Miracle 0.1.0 requires a Ninja generator because CMake 4.4 only "
      "supports 'import std;' for Ninja and Ninja Multi-Config.")
endif()

# CMake 4.5 made import std generally available and no longer reports it through
# CMAKE_CXX_COMPILER_IMPORT_STD; with 4.5 and newer the build itself decides.
if(CMAKE_VERSION VERSION_LESS 4.5 AND NOT 26 IN_LIST
                                      CMAKE_CXX_COMPILER_IMPORT_STD)
  message(
    FATAL_ERROR
      "Miracle requires toolchain support for C++23 'import std;'. "
      "When Miracle is a subproject, enable CMake's import-std support before "
      "the top-level project() call.")
endif()

set(miracle_private_compile_options)
set(miracle_gnu_clang_warning_options
    -Wall
    -Wextra
    -Wpedantic
    -Wunused-local-typedefs
    -Wunused-result
    -Wwrite-strings
    -Wno-missing-designated-field-initializers)

if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  list(
    APPEND
    miracle_private_compile_options
    ${miracle_gnu_clang_warning_options}
    -Wconversion-null
    -Woverlength-strings
    -Wpointer-arith
    -Wvarargs
    -Wvla)

elseif(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
  list(
    APPEND
    miracle_private_compile_options
    ${miracle_gnu_clang_warning_options}
    -Woverlength-strings
    -Wpointer-arith
    -Wvarargs
    -Wvla
    -Wmodule-file-config-mismatch)
endif()
unset(miracle_gnu_clang_warning_options)

miracle_check_capabilities()

# Convert probe results once at configure time so generated C++ module facts do
# not depend on preprocessor definitions or compiler/vendor checks.
set(miracle_capability_names
    import_std
    reflection_core
    reflection_queries
    reflection_annotations
    reflection_static_storage
    expansion_statements
    std_vocabulary
    std_hive
    contracts
    debugging
    stacktrace
    literal_utf8)

foreach(name IN LISTS miracle_capability_names)
  string(TOUPPER "${name}" capability_name)
  if(MIRACLE_CAPABILITY_${capability_name})
    set(MIRACLE_CAPABILITY_${capability_name}_CPP true)
  else()
    set(MIRACLE_CAPABILITY_${capability_name}_CPP false)
  endif()
endforeach()

# Resolve build-selectable features before generated module configuration and
# target source lists are created. Future facilities register their heavy module
# sources through cmake/Features.cmake; For now it has no optional heavy feature
# enabled by default.
miracle_configure_build_features()

miracle_compute_feature_build_identity(MIRACLE_FEATURE_BUILD_IDENTITY
                                       ${miracle_capability_names})

option(MIRACLE_WARNINGS_AS_ERRORS
       "Treat warnings emitted while compiling Miracle itself as errors" OFF)

if(MIRACLE_WARNINGS_AS_ERRORS)
  list(APPEND miracle_private_compile_options -Werror)
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  set(MIRACLE_BUILD_PLATFORM Linux)
  set(miracle_memory_source src/private/linux/Memory.cpp)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Windows")
  set(MIRACLE_BUILD_PLATFORM Windows)
  set(miracle_memory_source src/private/windows/Memory.cpp)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
  set(MIRACLE_BUILD_PLATFORM MacOS)
  set(miracle_memory_source src/private/unsupported/Memory.cpp)
elseif(CMAKE_SYSTEM_NAME STREQUAL "iOS")
  set(MIRACLE_BUILD_PLATFORM IOS)
  set(miracle_memory_source src/private/unsupported/Memory.cpp)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Android")
  set(MIRACLE_BUILD_PLATFORM Android)
  set(miracle_memory_source src/private/unsupported/Memory.cpp)
elseif(CMAKE_SYSTEM_NAME STREQUAL "FreeBSD")
  set(MIRACLE_BUILD_PLATFORM FreeBSD)
  set(miracle_memory_source src/private/unsupported/Memory.cpp)
else()
  set(MIRACLE_BUILD_PLATFORM Unsupported)
  set(miracle_memory_source src/private/unsupported/Memory.cpp)
endif()

string(TOLOWER "${CMAKE_SYSTEM_PROCESSOR}" miracle_processor)
if(miracle_processor MATCHES "^(x86_64|amd64)$")
  set(MIRACLE_BUILD_ARCHITECTURE x86_64)
elseif(miracle_processor MATCHES "^(aarch64|arm64)$")
  set(MIRACLE_BUILD_ARCHITECTURE AArch64)
else()
  set(MIRACLE_BUILD_ARCHITECTURE Unknown)
endif()

set(MIRACLE_OPTIMIZED
    "AUTO"
    CACHE STRING "Miracle optimization policy: AUTO, ON, or OFF")
set_property(CACHE MIRACLE_OPTIMIZED PROPERTY STRINGS AUTO ON OFF)

string(TOUPPER "${MIRACLE_OPTIMIZED}" miracle_optimized)
if(NOT miracle_optimized MATCHES "^(AUTO|ON|OFF)$")
  message(FATAL_ERROR "MIRACLE_OPTIMIZED must be AUTO, ON, or OFF; received "
                      "'${MIRACLE_OPTIMIZED}'")
endif()

if(miracle_optimized STREQUAL "ON")
  set(MIRACLE_BUILD_OPTIMIZED true)
elseif(miracle_optimized STREQUAL "OFF")
  set(MIRACLE_BUILD_OPTIMIZED false)
elseif(CMAKE_CONFIGURATION_TYPES)
  message(
    FATAL_ERROR
      "MIRACLE_OPTIMIZED=AUTO is ambiguous with a multi-config generator. "
      "Set MIRACLE_OPTIMIZED explicitly ON or OFF.")
elseif(CMAKE_BUILD_TYPE MATCHES "^(Release|RelWithDebInfo|MinSizeRel)$")
  set(MIRACLE_BUILD_OPTIMIZED true)
else()
  set(MIRACLE_BUILD_OPTIMIZED false)
endif()

set(miracle_generated_dir "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${miracle_generated_dir}")
configure_file(
  src/public/build/Build.cppm.in "${miracle_generated_dir}/build/Build.cppm"
  @ONLY NEWLINE_STYLE LF)
configure_file(
  src/public/build/Capabilities.cppm.in
  "${miracle_generated_dir}/build/Capabilities.cppm" @ONLY NEWLINE_STYLE LF)
configure_file(
  src/public/build/FeatureConfiguration.cppm.in
  "${miracle_generated_dir}/build/FeatureConfiguration.cppm" @ONLY
  NEWLINE_STYLE LF)

add_library(Miracle STATIC)
add_library(Miracle::Miracle ALIAS Miracle)

target_compile_features(Miracle PUBLIC cxx_std_26)

set_target_properties(
  Miracle
  PROPERTIES CXX_EXTENSIONS OFF
             CXX_STANDARD_REQUIRED ON
             CXX_SCAN_FOR_MODULES ON
             CXX_MODULE_STD ON)

target_sources(
  Miracle
  PUBLIC FILE_SET
         miracle_modules
         TYPE
         CXX_MODULES
         BASE_DIRS
         "${CMAKE_CURRENT_SOURCE_DIR}/src/public"
         "${miracle_generated_dir}"
         FILES
         src/public/Miracle.cppm
         src/public/numeric/Numeric.cppm
         src/public/static_string/StaticString.cppm
         "${miracle_generated_dir}/build/Build.cppm"
         "${miracle_generated_dir}/build/Capabilities.cppm"
         "${miracle_generated_dir}/build/FeatureConfiguration.cppm"
         src/public/range/Range.cppm
         src/public/types/Types.cppm
         src/public/feature/Types.cppm
         src/public/feature/Descriptor.cppm
         src/public/feature/Set.cppm
         src/public/feature/Catalog.cppm
         src/public/feature/Requirement.cppm
         src/public/feature/Feature.cppm
         src/public/iter/Iter.cppm
         src/public/iter/Detail.cppm
         src/public/iter/SourceViews.cppm
         src/public/iter/Views.cppm
         src/public/iter/Core.cppm
         src/public/iter/SourceFactories.cppm
         src/public/diagnostics/Diagnostics.cppm
         src/public/error/Error.cppm
         src/public/panic/Panic.cppm
         src/public/fs/Fs.cppm
         src/public/memory/Memory.cppm
         src/public/profiling/Profiling.cppm
         src/public/concepts/Concepts.cppm
         src/public/format/Format.cppm
         src/public/format/Code.cppm
         src/public/format/Fragment.cppm
         src/public/format/Text.cppm
         src/public/format/Emit.cppm
         src/public/format/Message.cppm
         src/public/format/Render.cppm
         src/public/format/Style.cppm
         src/public/format/Types.cppm
         src/public/color/Color.cppm
         src/public/meta/Meta.cppm
         src/public/meta/Types.cppm
         src/public/meta/Storage.cppm
         src/public/meta/Operators.cppm
         src/public/meta/Names.cppm
         src/public/meta/Predicates.cppm
         src/public/meta/Access.cppm
         src/public/meta/Cache.cppm
         src/public/meta/Members.cppm
         src/public/meta/Layout.cppm
         src/public/meta/Annotations.cppm
         src/public/meta/Values.cppm
         src/public/meta/Substitution.cppm
         src/public/meta/Generation.cppm
         src/public/meta/TypeQueries.cppm
         src/public/meta/TypeTransforms.cppm
         src/public/meta/Reflect.cppm
         src/public/meta/QueryIR.cppm
         src/public/meta/QueryPlan.cppm
         src/public/meta/QueryState.cppm
         src/public/meta/QueryEval.cppm
         src/public/meta/Query.cppm
         src/public/bitflags/Bitflags.cppm
         src/public/debug/Debug.cppm
         src/public/validation/Validation.cppm
         src/public/validation/Evaluate.cppm
         src/public/validation/Rule.cppm
         src/public/validation/Selection.cppm
         src/public/validation/Sink.cppm
         src/public/validation/Types.cppm
         src/public/macros/Macros.cppm
         src/public/static_tuple/StaticTuple.cppm
         ${MIRACLE_BUILD_FEATURE_SOURCES}
  PRIVATE src/private/Diagnostics.cpp src/private/Error.cpp
          src/private/Panic.cpp src/private/Fs.cpp src/private/Profiling.cpp
          "${miracle_memory_source}")

if(MIRACLE_BUILD_FEATURE_PUBLIC_LIBRARIES)
  target_link_libraries(Miracle
                        PUBLIC ${MIRACLE_BUILD_FEATURE_PUBLIC_LIBRARIES})
endif()
if(MIRACLE_BUILD_FEATURE_PRIVATE_LIBRARIES)
  target_link_libraries(Miracle
                        PRIVATE ${MIRACLE_BUILD_FEATURE_PRIVATE_LIBRARIES})
endif()

target_compile_options(Miracle PRIVATE ${miracle_private_compile_options})

set(miracle_cmake_install_dir "${CMAKE_INSTALL_LIBDIR}/cmake/Miracle")

configure_package_config_file(
  cmake/MiracleConfig.cmake.in "${CMAKE_CURRENT_BINARY_DIR}/MiracleConfig.cmake"
  INSTALL_DESTINATION "${miracle_cmake_install_dir}")

write_basic_package_version_file(
  "${CMAKE_CURRENT_BINARY_DIR}/MiracleConfigVersion.cmake"
  VERSION "${PROJECT_VERSION}"
  COMPATIBILITY SemanticVersion)

install(
  TARGETS Miracle
  EXPORT MiracleTargets
  ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
  LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
  RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
          FILE_SET miracle_modules
          DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/Miracle")

install(
  EXPORT MiracleTargets
  FILE MiracleTargets.cmake
  NAMESPACE Miracle::
  DESTINATION "${miracle_cmake_install_dir}"
  CXX_MODULES_DIRECTORY modules)

install(FILES "${CMAKE_CURRENT_BINARY_DIR}/MiracleConfig.cmake"
              "${CMAKE_CURRENT_BINARY_DIR}/MiracleConfigVersion.cmake"
        DESTINATION "${miracle_cmake_install_dir}")

install(FILES LICENSE DESTINATION "${CMAKE_INSTALL_DATADIR}/Miracle")

option(MIRACLE_BUILD_EXAMPLES "Build Miracle examples" OFF)
option(MIRACLE_BUILD_TESTS "Build Miracle's self-test suite" OFF)
option(MIRACLE_BUILD_BENCHMARKS "Build Miracle benchmarks and stress gates" OFF)

if(MIRACLE_BUILD_EXAMPLES)
  add_subdirectory(examples)
endif()

if(MIRACLE_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

if(MIRACLE_BUILD_BENCHMARKS)
  add_subdirectory(benchmarks)
endif()
