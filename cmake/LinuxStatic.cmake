# Apply static linking to CMake's compiler checks as well as the target.
# The Dyne SDK does not include the shared GCC runtime.
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_EXE_LINKER_FLAGS_INIT "-static")
