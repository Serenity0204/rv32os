#!/bin/bash

# Regression tests: runs every programs/testN.elf on ./rv32os and checks the output.
# Builds nothing, run `bash build.sh` first.
# Usage: bash scripts/run_tests.sh [testN ...]   (default: all tests)
#        CORES=4 bash scripts/run_tests.sh        (runs every test with -cores 4; smp always uses 4)
#        RUN_ARGS="-ram 32" bash scripts/run_tests.sh   (extra emulator arguments for every run)
#        SAVE_OUTPUT_DIR=dir bash scripts/run_tests.sh  (also copies each test's output to dir/<name>.out)

cd "$(dirname "$0")/.." || exit 1

BIN=./rv32os
CORES_ARG=""
[ -n "$CORES" ] && CORES_ARG="-cores $CORES"
RUN_ARGS="${RUN_ARGS-}"
OUT_DIR=$(mktemp -d "${TMPDIR:-/tmp}/rv32os_tests.XXXXXX")

if [ ! -x "$BIN" ]; then
    echo "Error: $BIN not found, run bash build.sh first"
    exit 1
fi
# the tests are written for 8 MB of RAM; a -ram in RUN_ARGS comes later and wins
BIN="$BIN -ram 8"

GLOBAL_SPECS=("-KERNEL PANIC" "-Deadlock" "-Unknown Opcode" "-Illegal instruction")

PASSED=0
FAILED=0
FAILED_NAMES=""
SELECTED=" $* "

# check_test <name> <timeout seconds> <output file> <exit status> <elapsed seconds> <extra failure reasons> <spec>...
check_test() {
    local name="$1"
    local limit="$2"
    local out="$3"
    local status="$4"
    local elapsed="$5"
    local reasons="$6"
    shift 6

    [ -n "$SAVE_OUTPUT_DIR" ] && cp "$out" "$SAVE_OUTPUT_DIR/$name.out"

    if [ $status -eq 124 ]; then
        reasons="$reasons\n    timed out after ${limit}s"
    elif [ $status -ne 0 ]; then
        reasons="$reasons\n    exit status $status"
    fi

    local spec text
    for spec in "${GLOBAL_SPECS[@]}" "$@"; do
        text="${spec:1}"
        case "${spec:0:1}" in
        "+")
            grep -qF -- "$text" "$out" || reasons="$reasons\n    missing: $text"
            ;;
        "-")
            grep -qF -- "$text" "$out" && reasons="$reasons\n    unexpected: $text"
            ;;
        "~")
            grep -qE -- "$text" "$out" || reasons="$reasons\n    no match: $text"
            ;;
        esac
    done

    if [ -z "$reasons" ]; then
        echo "PASS $name (${elapsed}s)"
        PASSED=$((PASSED + 1))
    else
        echo "FAIL $name (${elapsed}s)"
        echo -e "${reasons:2}"
        echo "    output: $out"
        FAILED=$((FAILED + 1))
        FAILED_NAMES="$FAILED_NAMES $name"
    fi
}

# run_test <name> <timeout seconds> <stdin text or ""> <elf list> <spec>...
# elf list: space separated; with a ';' it is split on ';' instead, so an entry can carry arguments ("a.elf x y;b.elf")
# spec: "+text" output must contain text, "-text" must not contain text, "~regex" must match (grep -E)
run_test() {
    local name="$1"
    local limit="$2"
    local input="$3"
    local elfs="$4"
    shift 4

    if [ "$SELECTED" != "  " ] && [[ "$SELECTED" != *" $name "* ]]; then return; fi

    local out="$OUT_DIR/$name.out"
    local cores_arg="${RUN_CORES_ARG-$CORES_ARG}"
    local extra_args="${RUN_EXTRA_ARGS-}"
    local -a progs
    if [[ "$elfs" == *";"* ]]; then IFS=';' read -ra progs <<< "$elfs"; else read -ra progs <<< "$elfs"; fi
    local elf
    for elf in "${progs[@]}"; do
        elf="${elf%% *}"
        if [ ! -f "$elf" ]; then
            echo "FAIL $name: missing $elf"
            FAILED=$((FAILED + 1))
            FAILED_NAMES="$FAILED_NAMES $name"
            return
        fi
    done

    local start end status
    start=$(date +%s.%N)
    if [ -n "$input" ]; then
        printf '%s\n' "$input" | timeout "$limit" $BIN "${progs[@]}" -logs $cores_arg $RUN_ARGS $extra_args > "$out" 2>&1
    else
        timeout "$limit" $BIN "${progs[@]}" -logs $cores_arg $RUN_ARGS $extra_args < /dev/null > "$out" 2>&1
    fi
    status=$?
    end=$(date +%s.%N)
    local elapsed
    elapsed=$(awk -v s="$start" -v e="$end" 'BEGIN { printf "%.2f", e - s }')

    check_test "$name" "$limit" "$out" "$status" "$elapsed" "" "$@"
}

SUITE_START=$(date +%s.%N)

run_test test1 10 "" "programs/test1.elf" \
    "+terminated with code 120"

run_test test2 10 "" "programs/test2.elf" \
    "+terminated with code 59"

run_test test3 10 "" "programs/test3.elf" \
    "+Hello From Meow!" \
    "+terminated with code 67"

run_test test4 5 "exit" "programs/test4.elf" \
    "+Mini Shell> " \
    "+Bye!" \
    "-Echo:" \
    "+terminated with code 2026"

run_test test4_eof 5 "" "programs/test4.elf" \
    "+Mini Shell> " \
    "-Bye!" \
    "-Echo:" \
    "+terminated with code 2026"

run_test test5 10 "" "programs/test5.elf" \
    "+Attempting to write to invalid address" \
    "+Process 0 (CRASHED)" \
    "-ERROR: System did not crash"

run_test test6 10 "" "programs/test6.elf" \
    "+[Main] Successfully created Thread 1." \
    "+[Main] Successfully created Thread 2." \
    "+[Main] Main thread exiting." \
    "-Error: Failed to create" \
    "+terminated with code 0"

run_test test7 10 "" "programs/test7.elf" \
    "+[Main] BOOM! Calling exit_group()..." \
    "-I finished!" \
    "+terminated with code 99"

run_test test8 10 "" "programs/test8.elf" \
    "+[Main] Thread joined! Return code: 55" \
    "+[Main] SUCCESS: Result is correct (55)." \
    "+terminated with code 0"

run_test test9 10 "" "programs/test9.elf" \
    "+I am going to access invalid memory now" \
    "+Process 0 (CRASHED)" \
    "-I survived!" \
    "-[Main] Worker finished"

run_test test10 15 "" "programs/test10.elf" \
    "+[Main] Final Counter: 300" \
    "+[Main] SUCCESS." \
    "-FAILURE"

run_test test11 10 "" "programs/test11.elf" \
    "+Hello World From Doing File I/O!" \
    "+terminated with code 0"

run_test test12 20 "" "programs/test12.elf" \
    "+Verification successful! Swap mechanism is working perfectly." \
    "-ERROR: Data corruption"

run_test test13 20 "" "programs/test13.elf" \
    "+[Malloc Test] SUCCESS: All data matches perfectly!" \
    "+[Malloc Test] Test finished." \
    "-FAILURE"

run_test test14 10 "" "programs/test14.elf" \
    "+[CHILD] Hello! I am the spawned process." \
    "+terminated with code 99"

run_test test15 10 "" "programs/test15.elf" \
    "+[CHILD] Hello! I am the spawned process." \
    "+[PARENT] Successfully joined the child!" \
    "+[PARENT] SUCCESS: Child returned exit code 99!" \
    "-FAILURE" \
    "+terminated with code 123"

# a larger RAM holds the 6 MB without swapping
SWAP_SPECS=("~Total Page Swap Outs +: +[1-9]" "~Total Page Swap Ins +: +[1-9]")
[[ "$RUN_ARGS" == *-ram* ]] && SWAP_SPECS=()
run_test test16 60 "" "programs/test16.elf" \
    "+[Swap Test] SUCCESS: 6MB verified through swap." \
    "-FAILURE" \
    "${SWAP_SPECS[@]}"

run_test test17 30 "" "programs/test17.elf" \
    "+[CHILD] Hello! I am the spawned process." \
    "+[PARENT] SUCCESS: 12 children joined with exit code 99." \
    "-FAILURE" \
    "+Process 0 (Group Exit) terminated with code 0"

run_test test18 30 "" "programs/test18.elf" \
    "+[Thread/Heap Test] Threads OK." \
    "+[Thread/Heap Test] realloc OK." \
    "+[Thread/Heap Test] malloc/free reuse OK." \
    "+[Thread/Heap Test] SUCCESS." \
    "-FAILURE" \
    "-Thread Creation Failed"

run_test test19 10 "" "programs/test19.elf" \
    "+[Holder] Locked the mutex, exiting without unlocking." \
    "+[Waiter] Got the mutex." \
    "+[Main] Got the mutex." \
    "+[Main] SUCCESS: mutex released by the dying thread." \
    "-FAILURE" \
    "+terminated with code 0"

run_test test20 30 "" "programs/test20.elf" \
    "+[SMP Test] SUCCESS." \
    "-FAILURE" \
    "+terminated with code 0"

run_test test21 10 "" "programs/test21.elf alpha beta;" \
    "+argc=3" \
    "+argv[0]=programs/test21.elf" \
    "+argv[1]=alpha" \
    "+argv[2]=beta" \
    "+terminated with code 3"

# the framebuffer and keyboard have no web counterpart yet, so the web parity tests skip this run (it is not a plain run_test line)
RUN_EXTRA_ARGS="-nogui -keys ab -fbdump $OUT_DIR/test22.ppm" run_test test22 10 "" "programs/test22.elf" \
    "+fb 320x200" \
    "+key a down" \
    "+key a up" \
    "+key b down" \
    "+presented 3" \
    "-FAILURE" \
    "+terminated with code 0"
if [ -f "$OUT_DIR/test22.ppm" ]; then
    PPM_SUM=$(sha256sum "$OUT_DIR/test22.ppm" | cut -d' ' -f1)
    if [ "$PPM_SUM" == "1933413a45fe67db4d17651b4f4ff919fd40e104f2059d9e83bca28e6d19de83" ]; then echo "PASS test22 framebuffer"; PASSED=$((PASSED + 1))
    else echo "FAIL test22 framebuffer: sha256 $PPM_SUM"; FAILED=$((FAILED + 1)); FAILED_NAMES="$FAILED_NAMES test22_fb"; fi
elif [ "$SELECTED" == "  " ] || [[ "$SELECTED" == *" test22 "* ]]; then
    echo "FAIL test22 framebuffer: no PPM written"; FAILED=$((FAILED + 1)); FAILED_NAMES="$FAILED_NAMES test22_fb"
fi

run_test test23 10 "" "programs/test23.elf" \
    "+[Main] Thread joined with code 0." \
    "+[Main] Reading through NULL" \
    "+Process 0 (CRASHED)" \
    "-FAILURE"

run_test test24 10 "" "programs/test24.elf" \
    "+[CHILD] Hello! I am the spawned process." \
    "+[Main] SUCCESS: every process got a fresh console." \
    "-FAILURE" \
    "+terminated with code 0"

run_test test25 30 "" "programs/test25.elf" \
    "+[Main] SUCCESS: sbrk gave the memory back." \
    "+[Main] Reading above the break" \
    "+Process 0 (CRASHED)" \
    "-FAILURE"

run_test test27 30 "" "programs/test27.elf" \
    "+[Main] SUCCESS: kill ended every child." \
    "+Process 1 (KILLED)" \
    "-FAILURE" \
    "+Process 0 (Group Exit) terminated with code 0"

run_test test28 30 "" "programs/test28.elf" \
    "+[Main] SUCCESS: futexes and mutexes." \
    "-FAILURE" \
    "+Process 0 (Group Exit) terminated with code 0"

run_test test29 30 "" "programs/test29.elf" \
    "+[Main] SUCCESS: synchronisation library." \
    "-FAILURE" \
    "+Process 0 (Group Exit) terminated with code 0"

run_test test30 30 "" "programs/test30.elf" \
    "+[Main] SUCCESS: malloc from four threads." \
    "-FAILURE" \
    "+Process 0 (Group Exit) terminated with code 0"

run_test test31 30 "" "programs/test31.elf" \
    "+[Main] SUCCESS: files shared by threads and processes." \
    "-FAILURE" \
    "+Process 0 (Group Exit) terminated with code 0"

run_test test32 30 "" "programs/test32.elf" \
    "+[Main] SUCCESS: the disk works while others run." \
    "-FAILURE" \
    "+Process 0 (Group Exit) terminated with code 0"

# with a larger RAM one program cannot fill memory and swap
if [[ "$RUN_ARGS" != *-ram* ]]; then
run_test test33 60 "" "programs/test33.elf" \
    "+[Main] SUCCESS: running out of memory killed only the biggest program." \
    "+[KERNEL] Out of memory: killed PID " \
    "-Segmentation Fault" \
    "-FAILURE" \
    "+Process 0 (Group Exit) terminated with code 0"
run_test test39_oom 60 "" "programs/test39.elf oom;" \
    "+[Main] SUCCESS: copy-on-write under pressure." \
    "+[KERNEL] Out of memory: killed PID " \
    "-Segmentation Fault" \
    "-FAILURE" \
    "+Process 0 (Group Exit) terminated with code 0"
fi

run_test test35 30 "" "programs/test35.elf" \
    "+[Main] SUCCESS: pipes." \
    "-FAILURE" \
    "+Process 0 (Group Exit) terminated with code 0"

run_test test36 60 "" "programs/test36.elf" \
    "+[Main] SUCCESS: shared memory." \
    "-FAILURE" \
    "+Process 0 (Group Exit) terminated with code 0"

run_test test38 60 "" "programs/test38.elf" \
    "+[Main] SUCCESS: fork." \
    "-FAILURE" \
    "+Process 0 (Group Exit) terminated with code 0"

run_test test40 60 "" "programs/test40.elf" \
    "+[Main] SUCCESS: exec and dup2." \
    "-FAILURE" \
    "+Process 0 (Group Exit) terminated with code 0"

run_test test42 60 "" "programs/test42.elf" \
    "+[Main] SUCCESS: mmap and munmap." \
    "-FAILURE" \
    "+Process 0 (Group Exit) terminated with code 0"

# with a larger RAM nothing is swapped, which is fine here
run_test test39 60 "" "programs/test39.elf" \
    "+[Main] SUCCESS: copy-on-write under pressure." \
    "-FAILURE" \
    "-Out of memory" \
    "+Process 0 (Group Exit) terminated with code 0"

# test26 deadlocks on purpose, so it exits 1 and check_test does not apply; without -logs to check the console
# not a plain run_test line: the web parity tests skip it
run_deadlock_test() {
    local name="test26"
    if [ "$SELECTED" != "  " ] && [[ "$SELECTED" != *" $name "* ]]; then return; fi
    local out="$OUT_DIR/$name.out"
    local reasons=""

    local start end status elapsed
    start=$(date +%s.%N)
    timeout 10 $BIN programs/test26.elf $CORES_ARG $RUN_ARGS < /dev/null > "$out" 2>&1
    status=$?
    end=$(date +%s.%N)
    elapsed=$(awk -v s="$start" -v e="$end" 'BEGIN { printf "%.2f", e - s }')

    [ -n "$SAVE_OUTPUT_DIR" ] && cp "$out" "$SAVE_OUTPUT_DIR/$name.out"
    [ $status -eq 1 ] || reasons="$reasons\n    exit status $status, expected 1"
    local text
    for text in "[KERNEL] Deadlock: every thread is blocked, powering off." \
        "blocked: PID 0 (programs/test26.elf) thread 0" "blocked: PID 0 (programs/test26.elf) thread 1"; do
        grep -qF -- "$text" "$out" || reasons="$reasons\n    missing: $text"
    done
    for text in "FAILURE" "KERNEL PANIC"; do
        grep -qF -- "$text" "$out" && reasons="$reasons\n    unexpected: $text"
    done

    if [ -z "$reasons" ]; then
        echo "PASS $name (${elapsed}s)"
        PASSED=$((PASSED + 1))
    else
        echo "FAIL $name (${elapsed}s)"
        echo -e "${reasons:2}"
        echo "    output: $out"
        FAILED=$((FAILED + 1))
        FAILED_NAMES="$FAILED_NAMES $name"
    fi
}

run_deadlock_test

run_test test37 60 "" "programs/test37.elf" \
    "+[Main] SUCCESS: fair shares and nice." \
    "-FAILURE" \
    "+Process 0 (Group Exit) terminated with code 0"

# sleeps real time; a function, so that the web parity tests skip it
run_sleep_test() {
    run_test test34 30 "" "programs/test34.elf" \
        "+[Main] SUCCESS: sleep and yield." \
        "-FAILURE" \
        "+Process 0 (Group Exit) terminated with code 0"
    run_test test41 60 "" "programs/test41.elf" \
        "+[Handler] printf with signal 2" \
        "+[Handler] write" \
        "+[Main] SUCCESS: signals." \
        "-FAILURE" \
        "+Process 0 (Group Exit) terminated with code 0"
}

run_sleep_test

# Doom (only when `bash scripts/fetch_doom.sh` and the build made it): runs 50 timedemo frames, then the program exits itself
# not a plain run_test line: the web parity tests skip it like test22
run_doom_test() {
    local name="doom"
    local limit=60
    if [ ! -f programs/doom.elf ]; then return; fi
    if [ "$SELECTED" != "  " ] && [[ "$SELECTED" != *" $name "* ]]; then return; fi
    local out="$OUT_DIR/$name.out"
    local ppm="$OUT_DIR/$name.ppm"
    local reasons=""

    local start end status elapsed
    start=$(date +%s.%N)
    timeout "$limit" $BIN $RUN_ARGS -ram 32 "programs/doom.elf -timedemo demo1 -exitafter 50" -nogui -fbdump "$ppm" -logs $CORES_ARG < /dev/null > "$out" 2>&1
    status=$?
    end=$(date +%s.%N)
    elapsed=$(awk -v s="$start" -v e="$end" 'BEGIN { printf "%.2f", e - s }')

    if [ ! -f "$ppm" ]; then
        reasons="$reasons\n    no framebuffer dump"
    elif [ "$(head -c 15 "$ppm" | head -2 | tail -1)" != "320 200" ] || [ "$(tr -d '\0' < "$ppm" | wc -c)" -lt 100000 ]; then
        reasons="$reasons\n    framebuffer dump is empty"
    fi
    check_test "$name" "$limit" "$out" "$status" "$elapsed" "$reasons" \
        "+DOOM Shareware" "+I_InitGraphics: DOOM screen size: w x h: 320 x 200" \
        "-Error" "-not found" "+terminated with code 0"
}

run_doom_test

# always 4 harts: secondaries must retire real work (parked ones only ~13 instructions)
RUN_CORES_ARG="-cores 4" run_test smp 60 "" "programs/test20.elf programs/test10.elf" \
    "+[SMP Test] SUCCESS." \
    "+[Main] SUCCESS." \
    "-FAILURE" \
    "~Hart 1 Instructions +: +[0-9]{6,}" \
    "~Hart 2 Instructions +: +[0-9]{6,}" \
    "~Hart 3 Instructions +: +[0-9]{6,}"

# stdin must not stall the machine: test4 waits on an empty FIFO while test10 and test32 (disk I/O) finish, then "exit" ends it
run_stdin_test() {
    local name="stdin_idle"
    local limit=20
    if [ "$SELECTED" != "  " ] && [[ "$SELECTED" != *" $name "* ]]; then return; fi
    local out="$OUT_DIR/$name.out"
    local fifo="$OUT_DIR/$name.fifo"
    local reasons=""
    rm -f "$fifo"
    mkfifo "$fifo"

    local start end status elapsed
    start=$(date +%s.%N)
    timeout "$limit" $BIN programs/test4.elf programs/test10.elf programs/test32.elf -logs $CORES_ARG $RUN_ARGS < "$fifo" > "$out" 2>&1 &
    local pid=$!
    # the write end stays open: no input and no end of input until "exit" is sent
    exec 3> "$fifo"

    local tries=0
    while ! { grep -qF "[Main] SUCCESS." "$out" && grep -qF "[Main] SUCCESS: the disk" "$out"; } && [ $tries -lt 150 ]; do
        sleep 0.1
        tries=$((tries + 1))
    done
    grep -qF "[Main] SUCCESS." "$out" || reasons="$reasons\n    test10 did not finish while test4 waited for input"
    grep -qF "[Main] SUCCESS: the disk" "$out" || reasons="$reasons\n    test32 did not finish while test4 waited for input"
    grep -qF "Bye!" "$out" && reasons="$reasons\n    test4 ended before any input was sent"

    # a simulator that already exited must not kill the script with SIGPIPE
    ( trap '' PIPE; printf 'exit\n' >&3 ) 2> /dev/null
    exec 3>&-
    wait $pid
    status=$?
    end=$(date +%s.%N)
    elapsed=$(awk -v s="$start" -v e="$end" 'BEGIN { printf "%.2f", e - s }')
    check_test "$name" "$limit" "$out" "$status" "$elapsed" "$reasons" \
        "+Mini Shell> " "+Bye!" "-Echo:" "+terminated with code 2026" \
        "+[Main] Final Counter: 300" "+[Main] SUCCESS." "+[Main] SUCCESS: the disk" "-FAILURE"
}

run_stdin_test

# a signal interrupts a console read: the line is typed only after the handler has run
run_signal_console_test() {
    local name="test41_console"
    local limit=20
    if [ "$SELECTED" != "  " ] && [[ "$SELECTED" != *" $name "* ]]; then return; fi
    local out="$OUT_DIR/$name.out"
    local fifo="$OUT_DIR/$name.fifo"
    rm -f "$fifo"
    mkfifo "$fifo"

    local start end status elapsed
    start=$(date +%s.%N)
    timeout "$limit" $BIN "programs/test41.elf console" -logs $CORES_ARG $RUN_ARGS < "$fifo" > "$out" 2>&1 &
    local pid=$!
    exec 3> "$fifo"

    local tries=0
    while ! grep -qF "[Console] handler" "$out" && [ $tries -lt 150 ]; do
        sleep 0.1
        tries=$((tries + 1))
    done
    ( trap '' PIPE; printf 'hello\n' >&3 ) 2> /dev/null
    exec 3>&-
    wait $pid
    status=$?
    end=$(date +%s.%N)
    elapsed=$(awk -v s="$start" -v e="$end" 'BEGIN { printf "%.2f", e - s }')
    check_test "$name" "$limit" "$out" "$status" "$elapsed" "" \
        "+[Console] handler" "+[Console] SUCCESS" "-FAILURE" "+terminated with code 0"
}

run_signal_console_test

# the machine log, alone and next to the kernel log: two sections that never mix
run_hwlogs_test() {
    local name="hwlogs"
    local limit=10
    if [ "$SELECTED" != "  " ] && [[ "$SELECTED" != *" $name "* ]]; then return; fi
    local out="$OUT_DIR/$name.out"
    local alone="$OUT_DIR/$name.alone"
    local reasons=""
    local kernel_line='^\[(KERNEL|PMM|VMM|SWAP|SHM|FS|PROCESS|SIGNAL|IRQ|SCHEDULER|LOADER|SYSCALL) *\]'
    local machine_line='^\[(MACHINE|CPU|MMU|CLINT|PLIC|DISK|RTC|UART|FB|KBD|SYSCON) *\]'

    local start end status elapsed
    start=$(date +%s.%N)
    timeout "$limit" $BIN programs/test3.elf -hwlogs $CORES_ARG $RUN_ARGS < /dev/null > "$alone" 2>&1
    status=$?
    [ $status -eq 0 ] || reasons="$reasons\n    exit status $status with -hwlogs alone"
    local text
    for text in "Hello From Meow!" "Machine Logs:" "[CPU      ] hart 0: trap from U: ecall" "[SYSCON   ] power off, exit code 0"; do
        grep -qF -- "$text" "$alone" || reasons="$reasons\n    missing with -hwlogs alone: $text"
    done
    grep -qE "$kernel_line|^Kernel Logs:" "$alone" && reasons="$reasons\n    kernel log with -hwlogs alone"

    timeout "$limit" $BIN programs/test3.elf -logs -hwlogs $CORES_ARG $RUN_ARGS < /dev/null > "$out" 2>&1
    status=$?
    end=$(date +%s.%N)
    elapsed=$(awk -v s="$start" -v e="$end" 'BEGIN { printf "%.2f", e - s }')
    # everything before the machine section, then the section itself
    sed -n '/^Machine Logs:/q;p' "$out" | grep -qE "$machine_line" && reasons="$reasons\n    machine line in the kernel section"
    sed -n '/^Machine Logs:/,$p' "$out" | grep -qE "$kernel_line" && reasons="$reasons\n    kernel line in the machine section"

    check_test "$name" "$limit" "$out" "$status" "$elapsed" "$reasons" \
        "+Kernel Logs:====" "+Machine Logs:====" "+[KERNEL   ] " "+[CPU      ] " "+Hello From Meow!" "+terminated with code 67"
}

run_hwlogs_test

SUITE_END=$(date +%s.%N)
TOTAL=$(awk -v s="$SUITE_START" -v e="$SUITE_END" 'BEGIN { printf "%.2f", e - s }')

echo "--------------------------------------------"
echo "$PASSED passed, $FAILED failed (${TOTAL}s)"
if [ $FAILED -ne 0 ]; then
    echo "Failed:$FAILED_NAMES"
    echo "Outputs kept in $OUT_DIR"
    exit 1
fi
rm -rf "$OUT_DIR"
exit 0
