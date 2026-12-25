#!/usr/bin/env bash
# Build every step and run it in QEMU.
# Usage: ./test.sh [step folder...]      CROSS=/path/riscv64-unknown-elf- ./test.sh
cd "$(dirname "$0")" || exit 1

steps=("$@")
[ $# -eq 0 ] && steps=(step[0-9][0-9]-*)

logs=$(mktemp -d)
trap 'rm -rf "$logs"' EXIT

# What to expect from one run of a step (a step may run more than once, on the
# same disk; spec returns 1 when there is no run number $2):
#   status   QEMU exit status (124: the kernel never stops and timeout ends it)
#   limit    seconds before timeout ends QEMU
#   input    pieces typed into the console: piece i is sent when the output has
#            shown enough prompts, so nothing depends on how fast anything is
#   prompt   the text that says the system is ready for input
#   expect   lines that must appear in the output, in this order
#            (fixed text; after a leading ~ an extended regular expression)
#   check    a function that looks at the whole output
spec()
{
    status=0 limit=15 input=() prompt='' expect=() check=''
    # "N free pages at the end, N at the start": nothing leaked.
    local no_leak='~free pages: ([0-9]+) \(at start: \1\)'
    [ "$2" = 1 ] || [[ $1 == step13-* ]] || return 1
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
    step10-*)
        expect=("child: my pid is 2, x = 2" "init: wait returned pid 2, status 7" "init: my x is still 1"
            "init: wait returned pid 3, status 0" "orphan: my parent is gone"
            "init: wait returned pid 4, status 3" "init: wait(kernel address) returned -1"
            "init: wait returned pid 5, status 5" "init: fork returned -1 after 15 children"
            "init: wait without children returned -1" "$no_leak") ;;
    step11-*)
        prompt='init: type lines'
        # A pasted line with a backspace, a line longer than one read, Ctrl-D.
        input=($'helq\x7flo\n0123456789abcdefghij\n\004')
        expect=("block 0: this is block 0" "init: reading block 100000 returned -1"
            "init: 3 children read their own block" "init: read 6 bytes: hello"
            "init: read 15 bytes: 0123456789abcde" "init: read 6 bytes: fghij"
            "init: end of input" "$no_leak") ;;
    step12-*)
        expect=("Welcome to mini-rv32os!" "init: cannot open nothing"
            "init: numbers has 8893 bytes, 2000 lines" "from the child" "from the parent"
            "hello from exec" "init: exec nothing failed" "init: exec motd failed" "$no_leak") ;;
    step13-*)
        prompt='$ ' limit=60
        case $2 in
        1) shell_session ;;
        2) # after a restart, on the same disk
            input=($'cat note\n' $'cat b\n' $'exit\n')
            expect=("keep this" "second file" "$no_leak") ;;
        *) return 1 ;;
        esac ;;
    *)
        return 1 ;;
    esac
}

shell_session()
{
    input=($'free\n' $'ls\n' $'cat motd\n' $'echo hello   world\n' $'\n' $'nosuch\n'
        $'echo first file > a\n' $'echo second file>b\n' $'cat a b\n'
        $'cat numbers > copy\n' $'cat copy\n'
        $'echo one\necho two\necho three\n'                # three lines pasted at once
        $'cat > typed\nline one\nline two\n\004'           # typed into a file, then Ctrl-D
        $'cat typed\n' $'rm busy > busy\n')
    local i
    for i in {1..50}; do
        input+=("echo number $i > f"$'\n' $'cat f\n')
    done
    input+=($'rm a\n' $'cat a\n' $'free\n' $'echo keep this > note\n' $'exit\n')
    expect=("init " "motd " "numbers 8893" "Welcome to mini-rv32os!" "hello world"
        "sh: nosuch: unknown command" "first file" "second file" '~(^|\$ )three$'
        "line one" "line two" "rm: cannot remove busy" "number 1" "number 50"
        "cat: cannot open a" "$no_leak")
    check=check_shell
}

check_shell()
{
    # The 100 commands in between did not cost a page.
    [ "$(grep -c 'free pages: [0-9]*$' "$1")" -eq 2 ] &&
        [ "$(grep -o 'free pages: [0-9]*$' "$1" | sort -u | wc -l)" -eq 1 ] ||
        { echo "free pages changed"; return 1; }
    # "cat copy" printed all of the file, 3 blocks long.
    diff <(sed -n '/^\$ cat copy$/,/^\$ /p' "$1" | sed '1d;$d') <(seq 1 2000) >/dev/null ||
        { echo "cat of a big file is wrong"; return 1; }
}

# Types input[] into QEMU. $1 is the file its output goes to.
feed()
{
    local piece newlines need=1 tries
    for piece in "${input[@]}"; do
        tries=0
        while [ "$(grep -a -o -F -- "$prompt" "$1" | wc -l)" -lt "$need" ]; do
            sleep 0.02
            [ $((tries += 1)) -lt 500 ] || return
        done
        printf '%s' "$piece"
        # The next piece waits for one prompt per command: each line is one,
        # except the lines before a Ctrl-D, which are input to the command.
        newlines=${piece//[!$'\n']/}
        if [[ $piece == *$'\004'* ]]; then newlines=$'\n'; fi
        need=$((need + ${#newlines}))
    done
}

run_qemu()
{
    local dir=$1 out=$2
    shift 2

    local got=0
    : >"$out"
    (cd "$dir" && feed "$out" | timeout -k 2 "$limit" "$@") >"$out" 2>/dev/null || got=$?
    tr -d '\r' <"$out" >"$out.txt"

    local from=1 line found kind
    for line in "${expect[@]}"; do
        kind=-F
        [ "${line:0:1}" = '~' ] && kind=-E
        found=$(tail -n +"$from" "$out.txt" | grep -a -n $kind -m1 -- "${line#\~}" | cut -d: -f1)
        [ -n "$found" ] || { echo "missing: $line"; cat "$out.txt"; return 1; }
        from=$((from + found - 1)) # the next one may be on the same line
    done
    [ "$got" -eq "$status" ] || { echo "exit status $got, expected $status"; cat "$out.txt"; return 1; }
    [ -z "$check" ] || $check "$out.txt" || { cat "$out.txt"; return 1; }
}

run_step()
{
    local dir=${1%/} name
    name=$(basename "$dir")
    local log="$logs/$name.make"
    spec "$name" 1 || { echo "no expectations in test.sh"; return 1; }

    # A build directory of its own, so the user's build/ is left alone.
    local make_args=(-C "$dir" BUILD=build/test)
    [ -n "$CROSS" ] && make_args+=(CROSS="$CROSS")
    { make "${make_args[@]}" clean && make "${make_args[@]}"; } >"$log" 2>&1 ||
        { echo "build failed"; tail -n 20 "$log"; return 1; }
    ! grep -i 'warning' "$log" || { echo "build has warnings"; return 1; }

    # make run without make, so that the exit status is QEMU's own.
    local qemu
    qemu=$(make -s --no-print-directory "${make_args[@]}" -n run | sed -n '/^qemu-system/,$p' | tr -d '\\\n')

    local run=1 disk="$dir/build/test/disk.img" before
    while spec "$name" $run; do
        if [ $run -gt 1 ]; then
            # Running make again must not throw away what is on the disk.
            before=$(cksum <"$disk")
            make "${make_args[@]}" >>"$log" 2>&1 && [ "$(cksum <"$disk")" = "$before" ] ||
                { echo "make changed the disk image"; return 1; }
        fi
        run_qemu "$dir" "$logs/$name.run$run" $qemu || return 1
        run=$((run + 1))
    done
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
