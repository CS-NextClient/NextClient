# Only an installation needs the server runtime. CMake reuses a matching cached archive.
set(regamedll_version "5.30.0.814")
set(regamedll_archive "regamedll-bin-${regamedll_version}.zip")
set(regamedll_directory "${CMAKE_CURRENT_BINARY_DIR}/regamedll")
file(DOWNLOAD
        "https://github.com/rehlds/ReGameDLL_CS/releases/download/${regamedll_version}/${regamedll_archive}"
        "${regamedll_directory}/${regamedll_archive}"
        EXPECTED_HASH SHA256=457f5c96a4d10280fcad47f106cbd5be86363a47df1ccab91c514e9d1bc6fd18
        TLS_VERIFY ON)
file(ARCHIVE_EXTRACT INPUT "${regamedll_directory}/${regamedll_archive}"
        DESTINATION "${regamedll_directory}" PATTERNS "bin/*")
