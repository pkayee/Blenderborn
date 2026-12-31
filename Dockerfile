# Checks a change without Windows or Skyrim: formatting, names, documentation, and that everything outside
# modules/skse compiles.
#   docker build .
# The mod itself is built on Windows. See modules/skse/README.md.
FROM ubuntu:24.04
RUN apt-get update && apt-get install -y --no-install-recommends \
      build-essential ca-certificates clang cmake ninja-build python3 python3-clang \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /source
COPY . .
RUN cmake -DCHECK=ON -P cmake/Format.cmake
RUN cmake -P cmake/CheckDocs.cmake
RUN cmake --preset portable -DCMAKE_EXPORT_COMPILE_COMMANDS=ON && cmake --build --preset portable
RUN python3 tools/style/check_names.py build/portable
