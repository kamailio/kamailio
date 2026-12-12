#!/bin/bash
rm -rf build
cmake -S . -B build
cmake --build build --target dbschema_all
