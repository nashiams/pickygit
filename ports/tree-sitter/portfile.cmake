if(VCPKG_TARGET_IS_WINDOWS)
  vcpkg_check_linkage(ONLY_STATIC_LIBRARY)
endif()
vcpkg_from_github(
  OUT_SOURCE_PATH SOURCE_PATH
  REPO tree-sitter/tree-sitter
  REF 3fb7be49145acfb07e33b61ed5689e2b6771b2e9
  SHA512 fa67c7318aa926b630bba2d11d0f1016baebb25c3b75108737306ecead42a27392b688cfcd42bb01d8a5bb65b4988521ecde872162dbdc2f1a35835cae2d6a51
  HEAD_REF master
  PATCHES
    unofficial-cmake.diff
    work-limit.diff
)
vcpkg_cmake_configure(SOURCE_PATH "${SOURCE_PATH}")
vcpkg_cmake_install()
vcpkg_fixup_pkgconfig()
vcpkg_cmake_config_fixup(PACKAGE_NAME "unofficial-tree-sitter")
file(REMOVE_RECURSE "${CURRENT_PACKAGES_DIR}/debug/include")
vcpkg_install_copyright(FILE_LIST "${SOURCE_PATH}/LICENSE" "${SOURCE_PATH}/lib/src/unicode/LICENSE")
