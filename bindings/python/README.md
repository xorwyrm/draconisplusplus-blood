# Python binding

The `draconis` package uses `ctypes` to call `libdraconis_c.so` from the
Draconis++ C library. It looks for the shared library in `DRACONIS_LIB_DIR`,
defaulting to the repository's `out/lib` directory.

Run the example and integration test from this directory:

```sh
PYTHONPATH=src python3 examples/demo.py
PYTHONPATH=src python3 integration/test_binding.py
```

To install the package, build and install it with setuptools:

```sh
python3 -m pip install .
```

The shared library must remain available on the runtime search path, or its
directory must be given in `DRACONIS_LIB_DIR`.
