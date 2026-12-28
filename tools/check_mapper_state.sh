#!/bin/bash
# tools/check_mapper_state.sh NM OBJECT
# Every variable of InfoNES_Mapper's object (bss) has to lie between MapperStateBegin and MapperStateEnd: that
# range is what a state file keeps of the mapper (src/NES_State.cpp). In it every mapper's file has a section of
# its own (the top of src/InfoNES_Mapper.cpp): a MAPPER_SECTION before its #include, and a MAPPER_ENTRY for it in
# the table, both in the same order. Fails the build if one is missing or out of place.
set -u
"$1" -n "$2" | awk '
    $2 ~ /^[bB]$/ { if (first == "") first = $3; last = $3; n++ }
    END {
        if (first != "MapperStateBegin" || last != "MapperStateEnd") {
            printf "check_mapper_state: the mapper variables are not between the marks (first %s, last %s)\n", first, last
            exit 1
        }
        printf "check_mapper_state: %d variables between the marks\n", n
    }' || exit 1
cd "$(dirname "$0")/.." || exit 1
awk '
    function bad(text) { print "check_mapper_state: " text; failed = 1 }
    /^MAPPER_SECTION\(/ { id = $2; sub(/,.*/, "", id); marks[++m] = id; now = id; next }
    /^#include "mapper\/InfoNES_Mapper_[0-9]+\.cpp"/ {
        match($0, /_[0-9]+\.cpp/); id = substr($0, RSTART + 1, RLENGTH - 5) + 0
        if (now != id) bad("mapper " id " has no MAPPER_SECTION( " id ", 0 ) before its #include")
    }
    /^  MAPPER_ENTRY\(/ {
        line = $0
        while (match(line, /MAPPER_ENTRY\( *[0-9]+/)) {
            id = substr(line, RSTART, RLENGTH); sub(/.*\( */, "", id); entries[++e] = id
            line = substr(line, RSTART + RLENGTH)
        }
    }
    END {
        for (i = 1; i <= (m > e ? m : e) && !failed; i++)
            if (marks[i] != entries[i])
                bad("MAPPER_SECTION and MAPPER_ENTRY differ at number " i ": " marks[i] " and " entries[i])
        exit failed
    }' src/InfoNES_Mapper.cpp
