vcpkg_check_linkage(ONLY_STATIC_LIBRARY)
vcpkg_from_github(
  OUT_SOURCE_PATH SOURCE_PATH
  REPO tree-sitter/tree-sitter-python
  REF 293fdc02038ee2bf0e2e206711b69c90ac0d413f
  SHA512 7aaa9f2e439b2870eb4a8f754205e72194ca9eb2d836381453c97e898d1cd5fed4e4d022a342abbcd533920bb0a83dac96b90075cdea2a1a4eb942122b56490a
  PATCHES scan-comments-once.patch
)
file(COPY_FILE "${CMAKE_CURRENT_LIST_DIR}/CMakeLists.txt" "${SOURCE_PATH}/CMakeLists.txt")
vcpkg_cmake_configure(SOURCE_PATH "${SOURCE_PATH}")
vcpkg_cmake_install()
vcpkg_cmake_config_fixup(PACKAGE_NAME unofficial-tree-sitter-python)
file(REMOVE_RECURSE "${CURRENT_PACKAGES_DIR}/debug/include")
vcpkg_install_copyright(FILE_LIST "${SOURCE_PATH}/LICENSE")
