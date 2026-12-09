# Builds libmysofa (reads SOFA HRIR files) as a small static library.
# We compile its sources ourselves instead of using its own CMakeLists,
# which needs extra tools (nuget) on Windows and builds things we don't need.
#
# libmysofa needs zlib (SOFA files are compressed HDF5). macOS and Linux
# have it installed; on Windows we download and build it.

find_package (ZLIB QUIET)

if (NOT ZLIB_FOUND)
    include (FetchContent)
    set (CMAKE_POLICY_VERSION_MINIMUM 3.5)   # zlib's CMakeLists is older than CMake 4 accepts
    FetchContent_Declare (zlib
        URL      https://github.com/madler/zlib/releases/download/v1.3.1/zlib-1.3.1.tar.gz
        URL_HASH SHA256=9a93b2b7dfdac77ceba5a558a580e74667dd6fede4585b91eefb60f03b72df23)
    set (ZLIB_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable (zlib)
    # zlib 1.3.1 doesn't attach its include folders to the target, so we do it.
    target_include_directories (zlibstatic INTERFACE ${zlib_SOURCE_DIR} ${zlib_BINARY_DIR})
    add_library (ZLIB::ZLIB ALIAS zlibstatic)
endif()

set (MYSOFA_DIR ${CMAKE_CURRENT_LIST_DIR}/../libs/libmysofa/src)
set (MYSOFA_GENERATED ${CMAKE_CURRENT_BINARY_DIR}/mysofa-generated)

# The two headers libmysofa normally generates with CMake.
set (CPACK_PACKAGE_VERSION_MAJOR 1)
set (CPACK_PACKAGE_VERSION_MINOR 3)
set (CPACK_PACKAGE_VERSION_PATCH 5)
configure_file (${MYSOFA_DIR}/config.h.in ${MYSOFA_GENERATED}/config.h)
configure_file (${MYSOFA_DIR}/hrtf/mysofa_export.h.in ${MYSOFA_GENERATED}/mysofa_export.h COPYONLY)

add_library (mysofa STATIC
    ${MYSOFA_DIR}/hrtf/reader.c      ${MYSOFA_DIR}/hdf/superblock.c  ${MYSOFA_DIR}/hdf/dataobject.c
    ${MYSOFA_DIR}/hdf/btree.c        ${MYSOFA_DIR}/hdf/fractalhead.c ${MYSOFA_DIR}/hdf/gunzip.c
    ${MYSOFA_DIR}/hdf/gcol.c         ${MYSOFA_DIR}/hrtf/check.c      ${MYSOFA_DIR}/hrtf/spherical.c
    ${MYSOFA_DIR}/hrtf/lookup.c      ${MYSOFA_DIR}/hrtf/tools.c      ${MYSOFA_DIR}/hrtf/kdtree.c
    ${MYSOFA_DIR}/hrtf/neighbors.c   ${MYSOFA_DIR}/hrtf/interpolate.c ${MYSOFA_DIR}/hrtf/resample.c
    ${MYSOFA_DIR}/hrtf/loudness.c    ${MYSOFA_DIR}/hrtf/minphase.c   ${MYSOFA_DIR}/hrtf/easy.c
    ${MYSOFA_DIR}/hrtf/cache.c       ${MYSOFA_DIR}/resampler/speex_resampler.c)

set_target_properties (mysofa PROPERTIES C_STANDARD 99 POSITION_INDEPENDENT_CODE ON)
# mysofa.h includes the generated mysofa_export.h, so users need both folders.
target_include_directories (mysofa PUBLIC ${MYSOFA_DIR}/hrtf ${MYSOFA_GENERATED})
target_link_libraries (mysofa PRIVATE ZLIB::ZLIB)
if (NOT WIN32)
    target_link_libraries (mysofa PRIVATE m)
endif()
# Someone else's code: don't drown our build output in its warnings.
if (MSVC)
    target_compile_options (mysofa PRIVATE /w)
else()
    target_compile_options (mysofa PRIVATE -w)
endif()
