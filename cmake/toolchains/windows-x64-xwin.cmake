# Cross-compiles Windows x64 (MSVC ABI) from macOS/Linux with clang-cl and
# lld-link, against the CRT and Windows SDK splatted by xwin
# (`xwin splat --output ~/xwin`, giving ~/xwin/{crt,sdk}).
#
#   cmake -G Ninja -B build/win -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/windows-x64-xwin.cmake

set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_VERSION 10.0)
set(CMAKE_SYSTEM_PROCESSOR AMD64)

set(XWIN_DIR "$ENV{HOME}/xwin" CACHE PATH "xwin splat output (crt/ and sdk/)")
set(LLVM_BIN "/opt/local/libexec/llvm-23/bin" CACHE PATH "LLVM tools holding clang-cl and lld-link")

set(CMAKE_C_COMPILER "${LLVM_BIN}/clang-cl")
set(CMAKE_CXX_COMPILER "${LLVM_BIN}/clang-cl")
set(CMAKE_LINKER "${LLVM_BIN}/lld-link")
set(CMAKE_AR "${LLVM_BIN}/llvm-lib")
set(CMAKE_RC_COMPILER "${LLVM_BIN}/llvm-rc")
set(CMAKE_MT "${LLVM_BIN}/llvm-mt")
set(CMAKE_C_COMPILER_TARGET x86_64-pc-windows-msvc)
set(CMAKE_CXX_COMPILER_TARGET x86_64-pc-windows-msvc)

set(_inc "")
foreach(d crt/include sdk/include/ucrt sdk/include/um sdk/include/shared)
    string(APPEND _inc " /imsvc \"${XWIN_DIR}/${d}\"")
endforeach()
set(CMAKE_C_FLAGS_INIT "${_inc}")
set(CMAKE_CXX_FLAGS_INIT "${_inc} /EHsc")

set(_lib "")
foreach(d crt/lib/x86_64 sdk/lib/um/x86_64 sdk/lib/ucrt/x86_64)
    string(APPEND _lib " /libpath:\"${XWIN_DIR}/${d}\"")
endforeach()
set(CMAKE_SHARED_LINKER_FLAGS_INIT "${_lib} /manifest:no")
set(CMAKE_MODULE_LINKER_FLAGS_INIT "${_lib} /manifest:no")
set(CMAKE_EXE_LINKER_FLAGS_INIT "${_lib} /manifest:no")

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)

# xwin ships no debug CRT: compiler checks and every config use the release,
# statically linked CRT (no vcruntime DLL dependency for the plugins either).
set(CMAKE_TRY_COMPILE_CONFIGURATION Release)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")
