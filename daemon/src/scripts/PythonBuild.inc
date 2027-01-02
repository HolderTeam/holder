// Python 3.14.11 from https://github.com/astral-sh/python-build-standalone, release 20261215.
#if defined(__APPLE__) && defined(__aarch64__)
constexpr PythonBuild kPython{
    "3.14.11",
    "https://github.com/astral-sh/python-build-standalone/releases/download/20261215/"
    "cpython-3.14.11%2B20261215-aarch64-apple-darwin-install_only_stripped.tar.gz",
    24151264,
    "31560ea435133f1f81691492e56a84471e618ce242a835eb87e24c79c57c993c",
};
#elif defined(_M_ARM64)
constexpr PythonBuild kPython{
    "3.14.11",
    "https://github.com/astral-sh/python-build-standalone/releases/download/20261215/"
    "cpython-3.14.11%2B20261215-aarch64-pc-windows-msvc-install_only_stripped.tar.gz",
    22747385,
    "4293429d2be4d04c44dfa43310d4e58a96a4c15e57209285837b92fdf5bc04a6",
};
#elif defined(__linux__) && defined(__GLIBC__) && defined(__aarch64__)
constexpr PythonBuild kPython{
    "3.14.11",
    "https://github.com/astral-sh/python-build-standalone/releases/download/20261215/"
    "cpython-3.14.11%2B20261215-aarch64-unknown-linux-gnu-install_only_stripped.tar.gz",
    28284866,
    "0d5e1d3b73331d78d11d2d8653f20fb6efb1ac2fac62845cd7fdd87dc2da2758",
};
#elif defined(__APPLE__) && defined(__x86_64__)
constexpr PythonBuild kPython{
    "3.14.11",
    "https://github.com/astral-sh/python-build-standalone/releases/download/20261215/"
    "cpython-3.14.11%2B20261215-x86_64-apple-darwin-install_only_stripped.tar.gz",
    24054998,
    "9e108fdb39f20ebcd1e618c3ece8d34e9b98731429e5f81729c867e94604b191",
};
#elif defined(_M_X64)
constexpr PythonBuild kPython{
    "3.14.11",
    "https://github.com/astral-sh/python-build-standalone/releases/download/20261215/"
    "cpython-3.14.11%2B20261215-x86_64-pc-windows-msvc-install_only_stripped.tar.gz",
    23771439,
    "2f672c11688b2da2978d8cdad544ae6b8260e015a913f0890b57855da0d7a69d",
};
#elif defined(__linux__) && defined(__GLIBC__) && defined(__x86_64__)
constexpr PythonBuild kPython{
    "3.14.11",
    "https://github.com/astral-sh/python-build-standalone/releases/download/20261215/"
    "cpython-3.14.11%2B20261215-x86_64-unknown-linux-gnu-install_only_stripped.tar.gz",
    32766168,
    "af8720bd1e0d71d84f3da6cbf0d8ac93fc1bc381e868f173c880a3f134bd0b19",
};
#else
constexpr PythonBuild kPython{"3.14.11", nullptr, 0, ""};
#endif

// Holder's library and what it needs, with the hashes of the files on PyPI.
constexpr std::string_view kPackages = R"(anyio==4.17.0 \
    --hash=sha256:211f4001d0faeb9c51acbb0555f063aa074a1b19f93ae577af258c1a4b6db765 \
    --hash=sha256:2515199c94f945303809de7ec0437b677bee5d6e3900542e3b2d3c437aa39a87
attrs==26.2.0 \
    --hash=sha256:6e19876ece1d8bd5020d0b66478b4142e1e24ba33a98e56124f3fec104b5fcb2 \
    --hash=sha256:8ce5fc34601b12750c76ec11f80e940ae90a292b2f881d7f20a2a5a7a6a5f410
certifi==2026.11.20 \
    --hash=sha256:7422df25243767b9877031a2248cb14d09ddac9beee846f4cef3d5c9191d488f \
    --hash=sha256:af1cb240a8133f105aa52684a3a3258339d7f2fd0bd4e2812698ff5cf5588c4e
h11==0.16.0 \
    --hash=sha256:4e35b956cf45792e4caa5885e69fba00bdbc6ffafbfa020300e549b208ee5ff1 \
    --hash=sha256:63cf8bbe7522de3bf65932fda1d9c2772064ffb3dae62d55932da54b31cb6c86
holder-python==0.2.7 \
    --hash=sha256:22b73067e45b6a1d33e9f4ac8a897aa7182ea1d85ec55bb1e48db32a5bb05c9e \
    --hash=sha256:73d2169a4bcae767a94dd4ac11ce44e06d2a44b37022a4451768fc4ffe06ae39
httpcore==1.0.9 \
    --hash=sha256:2d400746a40668fc9dec9810239072b40b4484b640a8c38fd654a024c7a1bf55 \
    --hash=sha256:6e34463af53fd2ab5d807f399a9b45ea31c3dfa2276f15a2c3f00afff6e176e8
httpx==0.28.1 \
    --hash=sha256:75e98c5f16b0f35b567856f597f06ff2270a374470a5c2392242528e3e3e42fc \
    --hash=sha256:d909fcccc110f8c7faf814ca82a9a4d816bc5a6dbfea25d6591d6985b8ba59ad
idna==3.22 \
    --hash=sha256:136575f565152762663bf6bd8c7f11b78fc2e31c9b7bc2305c5a7bc61b7788ed \
    --hash=sha256:31a31af1332d71003834bba75d6ace36b5c68932a27e803d745d3fb0e78988e4
typing-extensions==4.16.0 \
    --hash=sha256:481caa481374e813c1b176ada14e97f1f67a4539ce9cfeb3f350d78d6370c2e8 \
    --hash=sha256:dc983d19a509c94dba722ee6abd33940f7c05a89e243c47e907eb4db6f1a43e5
)";
