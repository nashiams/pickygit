vcpkg_check_linkage(ONLY_STATIC_LIBRARY)
vcpkg_from_github(
  OUT_SOURCE_PATH SOURCE_PATH
  REPO tree-sitter/tree-sitter-cpp
  REF f41e1a044c8a84ea9fa8577fdd2eab92ec96de02
  SHA512 de4f1542761967eba4efc0a94a39a1a4f79e3c9196d39cc58de1386cbaf63b7c71126da2c8e633607dadd3e39e51931bc38580bed8e6d2fc34bf18fc613956a4
)
file(COPY_FILE "${CMAKE_CURRENT_LIST_DIR}/CMakeLists.txt" "${SOURCE_PATH}/CMakeLists.txt")
vcpkg_cmake_configure(SOURCE_PATH "${SOURCE_PATH}")
vcpkg_cmake_install()
vcpkg_cmake_config_fixup(PACKAGE_NAME unofficial-tree-sitter-cpp)
file(REMOVE_RECURSE "${CURRENT_PACKAGES_DIR}/debug/include")
vcpkg_install_copyright(FILE_LIST "${SOURCE_PATH}/LICENSE")
