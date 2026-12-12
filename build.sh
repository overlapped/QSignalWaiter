#!/bin/bash

set -e

cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTS=ON -DBUILD_EXAMPLES=ON
cmake --build build --parallel "$(nproc)"
ctest --test-dir build --output-on-failure
