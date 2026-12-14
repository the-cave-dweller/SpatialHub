#!/usr/bin/env bash
# The Windows port's role from its probes (src/vm_role.h, tools/test_vm_role.cpp).
#   tools/test_vm_role.sh
set -eu
cd "$(dirname "$0")/.."
scratch=$(mktemp -d /tmp/vm-role-XXXXXX)
trap 'rm -rf -- "$scratch"' EXIT
c++ -O1 -std=c++17 -Wall -Wextra -Werror tools/test_vm_role.cpp -o "$scratch/test"
"$scratch/test"
