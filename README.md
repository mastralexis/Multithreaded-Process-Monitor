# Multithreaded System Monitor & Process Analyzer

> **Note:** Developed for the "Operating Systems" course (2024).
> **Tech Stack:** C, Bash, Pthreads, Linux API.

## Overview

This project is a hybrid C/Bash application designed to monitor system processes, analyze resource usage, and manage process lifecycles on Linux.

It consists of two main components:

1. **C Backend:** A multithreaded analyzer that reads raw process data, calculates statistics (CPU/MEM usage), and ensures thread safety using **Mutexes**.
2. **Bash Controller:** A watchdog script that captures system state (via `ps`), compiles the C program, handles **Zombie Processes**, and manages execution cycles.

## Key Features

* **Multithreading:** Uses `pthread` to parallelize data processing, assigning specific file offsets to different threads.
* **Synchronization:** Implements `pthread_mutex` to safely access shared resources (file descriptors and global sum variables).
* **Process Management:** Automatically detects and kills parent processes of "Zombie" (defunct) entries.
* **Signal Handling:** Intercepts `SIGINT` to gracefully shut down both the shell script and the C executable.
* **System Calls:** Direct use of Linux system calls (`open`, `read`, `lseek`, `getpagesize`).

## How to Run

### Prerequisites

* Linux Environment (Ubuntu/Debian recommended)
* GCC Compiler

### Execution

The project is controlled entirely by the shell script, which handles compilation and data generation.

1. **Clone the repository:**

    ```bash
    git clone [https://github.com/mastralexis/Multithreaded-Process-Monitor.git](https://github.com/mastralexis/Multithreaded-Process-Monitor.git)
    cd Multithreaded-Process-Monitor
    ```

2. **Make the script executable:**

    ```bash
    chmod +x src/run_monitor.sh
    ```

3. **Run the monitor:**

    ```bash
    ./src/run_monitor.sh
    ```

*The script will run in a loop, refreshing data every 30 seconds. Press `Ctrl+C` to exit safely.*

## Project Structure

* `process_analyzer.c`: The core C logic for parsing `processes.txt` using 10 concurrent threads.
* `run_monitor.sh`: The orchestration script that runs `ps`, compiles the C code, and cleans up zombies.

---

### Created By

| Ονοματεπώνυμο         | Email                    |
|-----------------------|--------------------------|
| Πολίτης Αλέξιος       | <it2023100@hua.gr>         |
