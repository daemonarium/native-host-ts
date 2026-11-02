# Architecture

`nativeHost.node` is an N-API addon. `@daemonarium/kernel` defines
`NativeProcessAddon`. This module implements that list: create a
process, open sockets, read and write circular buffers, `handleData`,
`handleDrain`, `flush`, `kill`.

## Registry

`service_registry` maps a service name to a factory.
`createNativeProcess(name, id, socketCount)` looks the name up.
This tag registers `echo` only. An unknown name throws.

## Echo

`echo_service` owns one `waos::native::native_process`. On
`on_socket_opened` it registers a data handler. The handler reads
the socket input buffer and writes those bytes to the output buffer,
then flushes. It does not interpret the bytes.

## Where the buffers come from

Two files from rpc-cpp `v0.1.0` are compiled into the addon:

- `src/native/native_process.cpp`
- `src/io/circular_buffer.c`

They are not linked as the reflection library. Echo does not use
`[[=...]]` reflection, so this build does not need
`reflection-toolchain`.

## Database services

`option(NATIVE_HOST_DB OFF)`. When ON, the addon compiles
`src/db_service.cpp` and `db_native_process.cpp`, switches that build to
C++26, and registers two services: `db` (key_value_store) and `key_store`.
`createNativeProcess` reads `opts.storeMode` (`"kv"` or `"key_store"`).
The default echo build stays C++20 and does not link the LSM.

This target needs the reflection clang (`[[=...]]` on `db.hpp`). CMake
adds `-freflection` and the sysroot libc++ from `P2996_COMPILER_SYSROOT`,
or from `daemonarium/reflection-toolchain/sysroot` when that variable is
unset. It links `pthread` and does not link `libcpp_rpc` —
`circular_buffer.c` is already in the addon. The in-repo `rpc-cpp` is
used when it sits next to this package; a standalone checkout fetches
the published tag. The host opens socket 0, and `on_socket_opened(0)` calls
`open_control_socket()`. `uv_async` stays referenced for both `db` and
`key_store` so WAL workers can wake the loop.
