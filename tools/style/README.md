# tools/style

[check_names.py](check_names.py) finds abbreviations and names that are too short, by the rules in the [coding standard](../../docs/CODING_STANDARD.md#names). It reads the code with Clang, so it knows a variable from a word in a comment.

```sh
cmake --preset portable -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build --preset portable
python3 tools/style/check_names.py build/portable
```

It needs `python3-clang` on Ubuntu, or `pip install libclang` and any Clang. `modules/skse` is not checked, because it only compiles on Windows.

Formatting is separate: [cmake/Format.cmake](../../cmake/Format.cmake).
