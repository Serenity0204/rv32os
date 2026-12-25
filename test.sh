#!/usr/bin/env bash
# Build every step and run it in QEMU.
# Usage: ./test.sh [step folder...]      CROSS=/path/riscv64-unknown-elf- ./test.sh
cd "$(dirname "$0")" || exit 1

steps=("$@")
[ $# -eq 0 ] && steps=(step[0-9][0-9]-*)

logs=$(mktemp -d)
trap 'rm -rf "$logs"' EXIT

# What to expect from one step:
#   status   QEMU exit status (124: the kernel never stops and timeout ends it)
#   limit    seconds before timeout ends QEMU
#   input    bytes typed into the console (printf format), empty for none
#   expect   lines that must appear in the output, in this order
#            (fixed text; after a leading ~ an extended regular expression)
spec()
{
    status=0 limit=15 input='' expect=()
    # "N free pages at the end, N at the start": nothing leaked.
    local no_leak='~free pages: ([0-9]+) \(at start: \1\)'
    case $1 in
    step01-*)
        status=124 limit=5
        expect=("mini-rv32os" "Hello from the kernel!") ;;
    step02-*)
        expect=("Hello from the kernel!" "kernel ends at 0x8" "formats: -42 3000000000 beef string A %") ;;
    step03-*)
        status=1
        expect=("before ebreak" "breakpoint at 0x8" "after ebreak" "PANIC at trap.c" "cause=2 ") ;;
    step04-*)
        expect=("second 1: ticks = 100" "second 2: ticks = 200" "second 3: ticks = 300") ;;
    step05-*)
        expect=("a = 0x87fff000, b = 0x87ffe000" "c = 0x87fff000, c[0] = 0" "free pages: 327") ;;
    step06-*)
        expect=("thread A: step 1" "thread B: step 1" "thread A: step 2" "thread B: step 2"
            "thread A: step 3" "thread B: step 3" "all threads done" "$no_leak") ;;
    step07-*)
        expect=("pages used: 4" "exec  0x00010000 -> 0x87" "read  0x00010123 -> 0x87ffe123"
            "write 0x00010000 -> not allowed" "write 0x003ffffc -> 0x87"
            "read  0x00400000 -> not allowed" "read  0x80000000 -> not allowed" "$no_leak") ;;
    step08-*)
        expect=("pid 1: ecall from user mode, a0=3" "pid 2: killed: cause=13 "
            "pid 1: ecall from user mode, a0=1" "pid 1: killed: cause=2 " "$no_leak") ;;
    step09-*)
        expect=("hello: my pid is 1" "write of a kernel address returned -1"
            "pid 3: killed: cause=15 " "hello: awake again" "pid 1 exited with status 0"
            "sleeper: 3" "pid 2 exited with status 7" "$no_leak") ;;
    *)
        return 1 ;;
    esac
}

run_step()
{
    local dir=${1%/} out="$logs/$(basename "$1").run" log="$logs/$(basename "$1").make"
    spec "$(basename "$dir")" || { echo "no expectations in test.sh"; return 1; }

    # A build directory of its own, so the user's build/ is left alone.
    local make_args=(-C "$dir" BUILD=build/test)
    [ -n "$CROSS" ] && make_args+=(CROSS="$CROSS")
    { make "${make_args[@]}" clean && make "${make_args[@]}"; } >"$log" 2>&1 ||
        { echo "build failed"; tail -n 20 "$log"; return 1; }
    ! grep -i 'warning' "$log" || { echo "build has warnings"; return 1; }

    # make run without make, so that the exit status is QEMU's own.
    local qemu
    qemu=$(make -s --no-print-directory "${make_args[@]}" -n run | grep '^qemu-system')
    local got=0
    (cd "$dir" && { sleep 1; printf "$input"; } | timeout -k 2 "$limit" $qemu) >"$out" 2>/dev/null || got=$?
    tr -d '\r' <"$out" >"$out.txt"

    local from=1 line found kind
    for line in "${expect[@]}"; do
        kind=-F
        [ "${line:0:1}" = '~' ] && kind=-E
        found=$(tail -n +"$from" "$out.txt" | grep -n $kind -m1 -- "${line#\~}" | cut -d: -f1)
        [ -n "$found" ] || { echo "missing: $line"; cat "$out.txt"; return 1; }
        from=$((from + found - 1)) # the next one may be on the same line
    done
    [ "$got" -eq "$status" ] || { echo "exit status $got, expected $status"; cat "$out.txt"; return 1; }
}

pids=()
for i in "${!steps[@]}"; do
    run_step "${steps[$i]}" >"$logs/$i.result" 2>&1 &
    pids[$i]=$!
done

failed=0
for i in "${!steps[@]}"; do
    if wait "${pids[$i]}"; then
        echo "PASS ${steps[$i]%/}"
    else
        echo "FAIL ${steps[$i]%/}"
        sed 's/^/    /' "$logs/$i.result"
        failed=1
    fi
done
exit $failed
