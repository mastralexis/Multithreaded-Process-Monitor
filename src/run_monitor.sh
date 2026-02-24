#!/bin/bash

function handle_sigint() {
    echo -e "\nEnding program."
    #send -0 signal to check if the process exists
    if kill -0 $c_program_pid 2>/dev/null; then
        echo "Sending SIGINT to c program (PID: $c_program_pid)..."
        #send SIGINT to c program
        kill -SIGINT $c_program_pid
        wait $c_program_pid #wait C program to terminate
    fi

    exit 0
}
trap handle_sigint SIGINT

function check_file_existance() {
    #set cfile to the first func parameter
    local cfile=$1

    #if file not found end program execution
    if [ ! -f "$cfile" ]; then
        echo "Error: Loading c program. Exiting."
        exit 1
    fi
}

#compile file and return the executable name
function compile_c_file() {
    local cfile=$1

    #get file name without .c extention
    local cfile_exe=$(basename "$cfile" .c)

    #remove the previous executable if it exists
    if [ -f "$cfile_exe" ]; then
        rm "$cfile_exe"
    fi

    #compile the c file and check if it wasn't successful
    gcc "$cfile" -o "$cfile_exe" -pthread || {
        echo "C Program Compilation Failed"
        exit 1
    }

    #return the executable name
    echo "$cfile_exe"
}

#kill zombie process parents if they exist
function monitor_zombies() {

    #run ps command and pipe the output to processes.txt
    ps -eo pid,pcpu,pmem,rss,vsize,stat,ppid --sort -%cpu | head -11 >processes.txt

    #make a list of PPIDs that have zombie processes
    list_of_zombie_parents=$(ps -eo pid,pcpu,pmem,rss,vsize,stat,ppid | awk '$6 ~ /Z/ {print $7}')

    #iterate through the list and for each parent send kill signal
    for ppid in $list_of_zombie_parents; do
        echo "ZOMBIE PROCESS FOUND: KILLING PARENT: $ppid"
        kill -9 $ppid
    done
}

function main() {
    # get the directory where the script is located
    local script_dir=$(dirname "$0")

    # prepend the directory to the hardcoded file .c name
    local cfile="$script_dir/process_analyzer.c"

    #check if the cfile exists if not end program execution
    check_file_existance "$cfile"

    #compile the c file and get the executable name
    local executable=$(compile_c_file "$cfile")

    #check if the executable was created. If not something went wrong with the compilation and the program ends
    check_file_existance "$executable"

    #core program loop
    while true; do
        #clear the terminal
        clear

        #check for zombie processes, kill them if they exist and also save ps output to processes.txt
        monitor_zombies

        #run c program
        ./$executable &

        #store c program pid ($!: PID of the most recently executed background command)
        c_program_pid=$!

        #wait for c program to finish execution before entering the loop again
        wait $c_program_pid

        sleep 30

    done
}

#run main
main
