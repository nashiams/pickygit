vcpkg_check_linkage(ONLY_STATIC_LIBRARY)
vcpkg_from_github(
  OUT_SOURCE_PATH SOURCE_PATH
  REPO tree-sitter/tree-sitter-typescript
  REF f975a621f4e7f532fe322e13c4f79495e0a7b2e7
  SHA512 8a6e542a63844cdb5d8def2a165edaee9e3b990f436d080ddb6e2cd59c8087d8844514358311ea21ffc2e123ccd81a0836753238bfabf081a11323d20ec1f2a9
  PATCHES asi-comments-once.patch
)
file(COPY_FILE "${CMAKE_CURRENT_LIST_DIR}/CMakeLists.txt" "${SOURCE_PATH}/CMakeLists.txt")
vcpkg_cmake_configure(SOURCE_PATH "${SOURCE_PATH}")
vcpkg_cmake_install()
vcpkg_cmake_config_fixup(PACKAGE_NAME unofficial-tree-sitter-typescript)
file(REMOVE_RECURSE "${CURRENT_PACKAGES_DIR}/debug/include")
vcpkg_install_copyright(FILE_LIST "${SOURCE_PATH}/LICENSE")
