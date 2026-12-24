# Rust binding

The binding links the standalone `draconis_c` shared runtime. `build.rs` runs
bindgen on `draconis_c.h` and links `libdraconis_c`.

- `DRACONIS_INCLUDE_DIR` overrides the header directory (default:
  `<repo>/c-api/include`).
- `DRACONIS_LIB_DIR` overrides the library directory (default: `<repo>/out/lib`).

Make `DRACONIS_LIB_DIR` available to the runtime loader (`PATH` on Windows,
`LD_LIBRARY_PATH` on Linux, `DYLD_LIBRARY_PATH` on macOS), or install the
runtime normally before executing the application. Ship the runtime with
applications using this binding.
