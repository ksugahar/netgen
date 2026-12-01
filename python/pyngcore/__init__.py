import os as _os

if _os.name == "nt":
    _native_dir = _os.path.realpath(
        _os.path.join(_os.path.dirname(__file__), "..", "@NETGEN_PYTHON_RPATH_BIN@")
    )
    _native_dll_directory = _os.add_dll_directory(_native_dir)
    del _native_dir

from .pyngcore import *
