# Upstream exports a CMake target for shared builds.
vcpkg_check_linkage(ONLY_DYNAMIC_LIBRARY)

vcpkg_from_github(
    OUT_SOURCE_PATH SOURCE_PATH
    REPO OpenNMT/CTranslate2
    REF 88e735ac42a2a97c7c10daec4e7ce9db49edf562
    SHA512 892da76791dcfd568dd8525d79c83c672d834da9a8f13617d23bbbb9f7a73e2d75e0806791cde1224a4e3a33532973251e3fa9e56f229bd3ba8d6f4949897dbb
    PATCHES use-vcpkg-json.patch
)

# GitHub archives omit submodules. Use the gitlinks from the pinned upstream
# revision and include only the ones required by the CPU library.
function(install_submodule destination repo ref sha512)
    vcpkg_from_github(
        OUT_SOURCE_PATH SUBMODULE_PATH
        REPO "${repo}"
        REF "${ref}"
        SHA512 "${sha512}"
        ${ARGN}
    )
    file(COPY "${SUBMODULE_PATH}/" DESTINATION "${SOURCE_PATH}/${destination}")
endfunction()

install_submodule(third_party/spdlog gabime/spdlog
    76fb40d95455f249bd70824ecfcae7a8f0930fa3
    a9e236144af0b4eaabac1fad358d2188124711b036435deb1e69acb258cac096a8f72eec4508784d8c63f4f526ea29991206277415072df501be5ac52c97fba2
    PATCHES fmt-portable-iterator.patch)
install_submodule(third_party/cpu_features google/cpu_features
    8a494eb1e158ec2050e5f699a504fbc9b896a43b
    036a63bb0255491bdadcb9949abfb5b357465a9161c31dc0d82f27dc2168f9836baa62beee639da25efdf8a5d88de5110621b4656b005d32a7390478120cc48f)
install_submodule(third_party/ruy google/ruy
    363f252289fb7a1fba1703d99196524698cb884d
    7e401b212ee5a837fe87fc4fe81ed4aaa3f31e9e363a8aa14517e750dfb895ea8bce4305f26e44c3c34af59a711aee1a70e6d7525a01bcfd12362789a0687904)
install_submodule(third_party/ruy/third_party/cpuinfo pytorch/cpuinfo
    082deffc80ce517f81dc2f3aebe6ba671fcd09c9
    ebea69236562d08f3277b84ac8035bf3c3139c11ae3a8ef0f3c62fd2f65f06a65f33b8795d3cb5900290b123709d7eb6374e4f3f55084eee09fba807c5d9f102)

# model.h exposes nlohmann::json. Use the vcpkg headers for both the library
# and its consumers, and keep vendored JSON out of the shared include prefix.
file(REMOVE_RECURSE "${SOURCE_PATH}/include/nlohmann")

vcpkg_cmake_configure(
    SOURCE_PATH "${SOURCE_PATH}"
    OPTIONS
        -DCMAKE_POLICY_VERSION_MINIMUM=3.5
        -DBUILD_SHARED_LIBS=ON
        -DBUILD_CLI=OFF
        -DBUILD_TESTS=OFF
        -DRUY_MINIMAL_BUILD=ON
        -DOPENMP_RUNTIME=NONE
        -DWITH_MKL=OFF
        -DWITH_RUY=ON
)

vcpkg_cmake_install()
vcpkg_cmake_config_fixup(CONFIG_PATH lib/cmake/ctranslate2)
vcpkg_copy_pdbs()
file(REMOVE_RECURSE "${CURRENT_PACKAGES_DIR}/debug/include" "${CURRENT_PACKAGES_DIR}/debug/share")
vcpkg_install_copyright(FILE_LIST
    "${SOURCE_PATH}/LICENSE"
    "${SOURCE_PATH}/third_party/spdlog/LICENSE"
    "${SOURCE_PATH}/third_party/spdlog/include/spdlog/fmt/bundled/fmt.license.rst"
    "${SOURCE_PATH}/third_party/cpu_features/LICENSE"
    "${SOURCE_PATH}/third_party/ruy/LICENSE"
    "${SOURCE_PATH}/third_party/ruy/third_party/cpuinfo/LICENSE"
)
