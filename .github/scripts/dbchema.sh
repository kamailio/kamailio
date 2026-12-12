#!/bin/bash
rm -rf build
# TODO: include db_orable without checking dependencies to just build the schema?
# TODO: how to produce xhttp_pi files?
cmake -S . -B build -DINCLUDE_MODULES="db_redis db_sqlite db_text db_mongodb db_mysql db_postgres xhttp_pi"
cmake --build build dbschema
