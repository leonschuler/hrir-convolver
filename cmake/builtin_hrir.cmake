# Builds the KU100 HRIR set (HRIR_L2702.sofa, whole sphere) INTO the plugin, so it works
# without loading a file. The file is NOT stored in the repo (third-party data, CC-BY 3.0):
# it comes from hrir-data/ (tools/download_hrirs.sh), or is downloaded here at configure time.
#
# Result: target HRIRBuiltinData with BinaryData::HRIR_L2702_sofa (+ ...Size), and the
# define HRIR_HAS_BUILTIN_SET=1. If the download fails, the plugin still builds (=0)
# and simply starts without HRIRs (passthrough).

set (HRIR_BUILTIN_FILE "${CMAKE_SOURCE_DIR}/hrir-data/HRIR_L2702.sofa")
set (HRIR_BUILTIN_HASH "d33e675d20f5456426bf79560187122e4278fecb5aaa1b2608f1727acb91e974")

if (NOT EXISTS "${HRIR_BUILTIN_FILE}")
    message (STATUS "Downloading the built-in HRIR set (HRIR_L2702.sofa, 3.4 MB) from zenodo.org")
    file (DOWNLOAD "https://zenodo.org/records/3928297/files/HRIR_L2702.sofa?download=1" "${HRIR_BUILTIN_FILE}"
          EXPECTED_HASH SHA256=${HRIR_BUILTIN_HASH} STATUS downloadStatus)
    list (GET downloadStatus 0 downloadError)
    if (NOT downloadError EQUAL 0)
        file (REMOVE "${HRIR_BUILTIN_FILE}")
        message (WARNING "Could not download HRIR_L2702.sofa (${downloadStatus}): building without a built-in HRIR set")
    endif()
endif()

if (EXISTS "${HRIR_BUILTIN_FILE}")
    juce_add_binary_data (HRIRBuiltinData HEADER_NAME HrirBuiltinData.h NAMESPACE BinaryData
                          SOURCES "${HRIR_BUILTIN_FILE}")
    set (HRIR_HAS_BUILTIN_SET 1)
else()
    set (HRIR_HAS_BUILTIN_SET 0)
endif()

# Adds the built-in set (if there is one) to a target.
function (hrir_use_builtin_set target)
    target_compile_definitions (${target} PRIVATE HRIR_HAS_BUILTIN_SET=${HRIR_HAS_BUILTIN_SET})
    if (HRIR_HAS_BUILTIN_SET)
        target_link_libraries (${target} PRIVATE HRIRBuiltinData)
    endif()
endfunction()
