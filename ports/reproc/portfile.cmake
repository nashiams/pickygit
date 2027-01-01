vcpkg_from_github(
  OUT_SOURCE_PATH SOURCE_PATH
  REPO DaanDeMeyer/reproc
  REF 904a0dc087674729c334eccb8bafc142aa0d1c92
  SHA512 48c1423373a8fe6dc6fe95f79aa6f9d530596df00605f751b4c608e1a6463e1cbf5e4453318ebbe6b6c330ac38d24c2900fba1308128f9f570086b9a1a05b689
  HEAD_REF main
  PATCHES
    loopback-connect.diff
    env-changes.diff
    no-console.diff
    wait-for-child.diff
)
vcpkg_cmake_configure(
  SOURCE_PATH "${SOURCE_PATH}"
  OPTIONS
    -DREPROC++=ON
    -DREPROC_INSTALL_PKGCONFIG=OFF
    -DREPROC_INSTALL_CMAKECONFIGDIR=share
)
vcpkg_cmake_install()
file(REMOVE_RECURSE "${CURRENT_PACKAGES_DIR}/debug/include")
foreach(TARGET reproc reproc++)
  vcpkg_cmake_config_fixup(PACKAGE_NAME ${TARGET})
endforeach()
vcpkg_install_copyright(FILE_LIST "${SOURCE_PATH}/LICENSE")
