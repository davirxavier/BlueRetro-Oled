#!/bin/bash
dir="$(dirname "$(realpath "${BASH_SOURCE[0]}")")/esp-idf"
export IDF_TOOLS_PATH="$dir"
export IDF_PATH="$dir"
echo "IDF_PATH=$IDF_PATH"
echo "IDF_TOOLS_PATH=$IDF_TOOLS_PATH"
. "$dir/export.sh"
alias idf='idf.py'