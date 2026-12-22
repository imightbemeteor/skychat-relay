# CommonLibSSE NG v22.2.0, from its own repository; it has no port in the vcpkg registry.
# To update: change the REFs (openvr's is the commit of the submodule extern/openvr at that tag) and their
# SHA512s, the version and dependencies in vcpkg.json here, the vcpkg baseline in plugin/vcpkg.json, and
# ../commonlib-shared, a copy of the port of that name in the same repository.
vcpkg_check_linkage(ONLY_STATIC_LIBRARY)

vcpkg_from_github(
    OUT_SOURCE_PATH SOURCE_PATH
    REPO alandtse/CommonLibSSE-NG
    REF 3dd2ae7aca879cda9e74963f658e95024fd65506
    SHA512 078be6a71bc0c92064299001ac57ea834869a0cd52b03e026d4d64b4987ee3131cf7cbf68cc3fcb1f9d9d2d8ff3bb0858b4ef8bebbbb54bc05be01d54c234e61
    HEAD_REF ng
)
vcpkg_from_github(
    OUT_SOURCE_PATH OPENVR_PATH
    REPO ValveSoftware/openvr
    REF 60eb187801956ad277f1cae6680e3a410ee0873b
    SHA512 bb85b4705e7095ac65df9969112b2df8930cee7917cc5f14231c5a0ffeed7a73ffa60727fd32f8786a403656f95a3ec0f80bf3ceabc5b8ede964aefb920bc718
    HEAD_REF master
)
file(COPY "${OPENVR_PATH}/headers" "${OPENVR_PATH}/lib" DESTINATION "${SOURCE_PATH}/extern/openvr")

# IPO off: objects built with it link only with the exact toolset that built them.
vcpkg_cmake_configure(
    SOURCE_PATH "${SOURCE_PATH}"
    OPTIONS -DBUILD_TESTS=OFF -DCOMMONLIB_ENABLE_IPO=OFF -DSKSE_SUPPORT_PATCH_SAFETY=OFF
)
vcpkg_cmake_install()
vcpkg_cmake_config_fixup(PACKAGE_NAME CommonLibSSE CONFIG_PATH lib/cmake/CommonLibSSE)
vcpkg_copy_pdbs()

file(REMOVE_RECURSE "${CURRENT_PACKAGES_DIR}/debug/include")
vcpkg_install_copyright(FILE_LIST "${SOURCE_PATH}/COPYING.txt" "${SOURCE_PATH}/EXCEPTIONS.md" "${SOURCE_PATH}/licenses/LICENSE-MIT.txt")
