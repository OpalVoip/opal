#!/bin/bash

set -e

function usage() {
  echo "Usage: $(basename $0) [ -B <build-dir> ] { configure | build | clean }"
  exit 1
}

ROOT="$(cd "$(dirname "$0")" && pwd)"

if [ "$1" == "-B" ]; then
  BUILD_DIR="$2"
  shift 2
else
  BUILD_DIR="${ROOT}/build"
fi
echo "Build directory: ${BUILD_DIR}"

[ -n "$1" ] || usage

if [ "$(uname)" = "Darwin" ]; then
  NPROC=$(sysctl -n hw.ncpu)
else
  NPROC=$(nproc)
fi

while [ -n "$1" ]; do
  case "$1" in
    configure)
      echo "Configuring ..."
      cmake -S "${ROOT}" -B "${BUILD_DIR}" -DOPAL_BUILD_SAMPLES=ON
      echo "=========================================================================="
      ;;
    build)
      if [ ! -f "${BUILD_DIR}/CMakeCache.txt" ]; then
        echo "CMakeCache.txt not found."
        $0 -B "${BUILD_DIR}" configure
      fi
      echo "Building the project..."
      cmake --build "${BUILD_DIR}" -j $(nproc)
      echo "=========================================================================="
      ;;
    clean)
      echo "Cleaning the project..."
      rm -rf "${BUILD_DIR}"
      ;;
    *)
      echo "Unknown command: $1"
      usage
      ;;
  esac
  shift
done
