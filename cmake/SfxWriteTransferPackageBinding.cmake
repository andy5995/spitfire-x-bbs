file(SHA256 "${RUNTIME}" runtime_sha256)
file(SHA256 "${FILE_HELPER}" file_sha256)
file(SHA256 "${QWK_HELPER}" qwk_sha256)
file(READ "${HASH_DIR}/sfx_file_helper_hash.hpp" file_pin)
file(READ "${HASH_DIR}/sfx_qwk_helper_hash.hpp" qwk_pin)
if(NOT file_pin STREQUAL "#define SFX_FILE_HELPER_SHA256 \"${file_sha256}\"\n"
        OR NOT qwk_pin STREQUAL "#define SFX_QWK_HELPER_SHA256 \"${qwk_sha256}\"\n")
    message(FATAL_ERROR "The transfer helpers differ from the generated runtime pins")
endif()
file(WRITE "${OUT}"
    "{\n  \"bin/sfxruntime\": \"${runtime_sha256}\",\n"
    "  \"bin/tools/sfxfiletransfer\": \"${file_sha256}\",\n"
    "  \"bin/tools/sfxqwktransfer\": \"${qwk_sha256}\"\n}\n")
