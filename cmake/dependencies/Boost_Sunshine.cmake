#
# Loads the boost library giving the priority to the system package first, with a fallback to FetchContent.
#
include_guard(GLOBAL)

set(BOOST_VERSION "1.89.0")
set(BOOST_COMPONENTS
        filesystem
        locale
        log
        program_options
        system
)
# system is not used by Sunshine, but by Simple-Web-Server, added here for convenience

# algorithm, preprocessor, scope, and uuid are not used by Sunshine, but by libdisplaydevice, added here for convenience
if(WIN32)
    list(APPEND BOOST_COMPONENTS
            algorithm
            preprocessor
            scope
            uuid
    )
endif()

if(BOOST_USE_STATIC)
    set(Boost_USE_STATIC_LIBS ON)  # cmake-lint: disable=C0103
endif()

if (CMAKE_VERSION VERSION_GREATER_EQUAL "3.30")
    cmake_policy(SET CMP0167 NEW)  # Get BoostConfig.cmake from upstream
endif()
find_package(Boost CONFIG ${BOOST_VERSION} EXACT COMPONENTS ${BOOST_COMPONENTS})
if(NOT Boost_FOUND)
    message(STATUS "Boost v${BOOST_VERSION} package not found in the system. Falling back to FetchContent.")
    include(FetchContent)

    if (CMAKE_VERSION VERSION_GREATER_EQUAL "3.24.0")
        cmake_policy(SET CMP0135 NEW)  # Avoid warning about DOWNLOAD_EXTRACT_TIMESTAMP in CMake 3.24
    endif()
    if (CMAKE_VERSION VERSION_GREATER_EQUAL "3.31.0")
        cmake_policy(SET CMP0174 NEW)  # Handle empty variables
    endif()

    # more components required for compiling boost targets
    list(APPEND BOOST_COMPONENTS
            asio
            crc
            format
            process
            property_tree)

    set(BOOST_ENABLE_CMAKE ON)

    # Limit boost to the required libraries only
    set(BOOST_INCLUDE_LIBRARIES ${BOOST_COMPONENTS})
    set(BOOST_URL "https://github.com/boostorg/boost/releases/download/boost-${BOOST_VERSION}/boost-${BOOST_VERSION}-cmake.tar.xz")  # cmake-lint: disable=C0301
    set(BOOST_HASH "SHA256=67acec02d0d118b5de9eb441f5fb707b3a1cdd884be00ca24b9a73c995511f74")
    find_package(Git REQUIRED)
    if(CMAKE_VERSION VERSION_LESS "3.24.0")
        FetchContent_Declare(
                Boost
                URL ${BOOST_URL}
                URL_HASH ${BOOST_HASH}
        )
    elseif(APPLE AND CMAKE_VERSION VERSION_GREATER_EQUAL "3.25.0")
        # add SYSTEM to FetchContent_Declare, this fails on debian bookworm
        FetchContent_Declare(
                Boost
                URL ${BOOST_URL}
                URL_HASH ${BOOST_HASH}
                SYSTEM  # requires CMake 3.25+
                OVERRIDE_FIND_PACKAGE  # requires CMake 3.24+, but we have a macro to handle it for other versions
        )
    elseif(CMAKE_VERSION VERSION_GREATER_EQUAL "3.24.0")
        FetchContent_Declare(
                Boost
                URL ${BOOST_URL}
                URL_HASH ${BOOST_HASH}
                OVERRIDE_FIND_PACKAGE  # requires CMake 3.24+, but we have a macro to handle it for other versions
        )
    endif()

    # Populate first so the pinned Boost.Locale source fix is applied before its CMake files are included.
    cmake_policy(PUSH)
    if(POLICY CMP0169)
        cmake_policy(SET CMP0169 OLD)
    endif()
    FetchContent_GetProperties(Boost)
    if(NOT boost_POPULATED)
        FetchContent_Populate(Boost)
    endif()
    cmake_policy(POP)

    set(BOOST_LOCALE_CMAKE "${boost_SOURCE_DIR}/libs/locale/CMakeLists.txt")
    file(READ "${BOOST_LOCALE_CMAKE}" BOOST_LOCALE_CMAKE_CONTENT)
    set(BOOST_LOCALE_FILTER "list(FILTER sources_inc EXCLUDE REGEX \"locale[.]hpp$\")")
    string(FIND "${BOOST_LOCALE_CMAKE_CONTENT}" "${BOOST_LOCALE_FILTER}" BOOST_LOCALE_FILTER_OFFSET)
    if(BOOST_LOCALE_FILTER_OFFSET EQUAL -1)
        set(BOOST_LOCALE_SOURCE_FILTER "list(FILTER sources_inc EXCLUDE REGEX \"^src/\")")
        string(FIND "${BOOST_LOCALE_CMAKE_CONTENT}" "${BOOST_LOCALE_SOURCE_FILTER}" BOOST_LOCALE_SOURCE_FILTER_OFFSET)
        if(BOOST_LOCALE_SOURCE_FILTER_OFFSET EQUAL -1)
            message(FATAL_ERROR "Pinned Boost.Locale source list has an unexpected structure.")
        endif()
        string(REPLACE "${BOOST_LOCALE_SOURCE_FILTER}"
                "${BOOST_LOCALE_SOURCE_FILTER}\n${BOOST_LOCALE_FILTER}"
                BOOST_LOCALE_CMAKE_CONTENT "${BOOST_LOCALE_CMAKE_CONTENT}")
        string(FIND "${BOOST_LOCALE_CMAKE_CONTENT}" "${BOOST_LOCALE_FILTER}" BOOST_LOCALE_FILTER_OFFSET)
        if(BOOST_LOCALE_FILTER_OFFSET EQUAL -1)
            message(FATAL_ERROR "Failed to prepare the pinned Boost.Locale source-group filter.")
        endif()
        file(WRITE "${BOOST_LOCALE_CMAKE}" "${BOOST_LOCALE_CMAKE_CONTENT}")
    endif()

    if(NOT boost_SOURCE_DIR OR NOT EXISTS "${boost_SOURCE_DIR}/CMakeLists.txt")
        message(FATAL_ERROR "Pinned Boost source was not populated before target configuration.")
    endif()

    # MakeAvailable skips adding a dependency already populated in this configure run.
    # Recreate its find_package redirects before adding the prepared source directly.
    if(CMAKE_VERSION VERSION_GREATER_EQUAL "3.24.0")
        set(BOOST_REDIRECT_CONFIG "${CMAKE_FIND_PACKAGE_REDIRECTS_DIR}/boost-config.cmake")
        set(BOOST_REDIRECT_VERSION "${CMAKE_FIND_PACKAGE_REDIRECTS_DIR}/boost-config-version.cmake")
        if(NOT EXISTS "${BOOST_REDIRECT_CONFIG}")
            file(WRITE "${BOOST_REDIRECT_CONFIG}"
                    "include(\"${CMAKE_FIND_PACKAGE_REDIRECTS_DIR}/boost-extra.cmake\" OPTIONAL)\ninclude(\"${CMAKE_FIND_PACKAGE_REDIRECTS_DIR}/BoostExtra.cmake\" OPTIONAL)\n")
        endif()
        if(NOT EXISTS "${BOOST_REDIRECT_VERSION}")
            file(WRITE "${BOOST_REDIRECT_VERSION}"
                    "set(PACKAGE_VERSION \"${BOOST_VERSION}\")\nif(PACKAGE_FIND_VERSION VERSION_GREATER PACKAGE_VERSION)\n    set(PACKAGE_VERSION_COMPATIBLE FALSE)\nelse()\n    set(PACKAGE_VERSION_COMPATIBLE TRUE)\n    if(PACKAGE_FIND_VERSION VERSION_EQUAL PACKAGE_VERSION)\n        set(PACKAGE_VERSION_EXACT TRUE)\n    endif()\nendif()\n")
        endif()
    endif()

    set(Boost_SOURCE_DIR "${boost_SOURCE_DIR}")
    set(Boost_BINARY_DIR "${boost_BINARY_DIR}")
    if(APPLE AND CMAKE_VERSION VERSION_GREATER_EQUAL "3.25.0")
        add_subdirectory("${Boost_SOURCE_DIR}" "${Boost_BINARY_DIR}" SYSTEM)
    else()
        add_subdirectory("${Boost_SOURCE_DIR}" "${Boost_BINARY_DIR}")
    endif()
    if(NOT TARGET Boost::headers)
        message(FATAL_ERROR "Pinned Boost source did not define the required Boost::headers target.")
    endif()
    set(FETCH_CONTENT_BOOST_USED TRUE)

    set(Boost_FOUND TRUE)  # cmake-lint: disable=C0103
    set(Boost_INCLUDE_DIRS  # cmake-lint: disable=C0103
            "$<BUILD_INTERFACE:${Boost_SOURCE_DIR}/libs/headers/include>")

    if(WIN32)
        # Windows build is failing to create .h file in this directory
        file(MAKE_DIRECTORY ${Boost_BINARY_DIR}/libs/log/src/windows)
    endif()

    set(Boost_LIBRARIES "")  # cmake-lint: disable=C0103
    foreach(component ${BOOST_COMPONENTS})
        list(APPEND Boost_LIBRARIES "Boost::${component}")
    endforeach()
endif()

message(STATUS "Boost include dirs: ${Boost_INCLUDE_DIRS}")
message(STATUS "Boost libraries: ${Boost_LIBRARIES}")
