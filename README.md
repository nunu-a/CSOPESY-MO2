# CSOPESY -- Operating System Emulator

A C++17 operating-system emulator that demonstrates command processing,
process management, CPU scheduling, and memory management through a
command-line interface.

## Overview

CSOPESY simulates a simplified operating-system environment. Users can
initialize the emulator, create or resume process sessions, inspect
process and memory information, and run scheduler-generated workloads.

The implementation includes:

-   Command parsing and validation
-   Process representation and lifecycle management
-   Multi-core CPU scheduling
-   Per-process virtual address spaces and page tables
-   Physical memory divided into frames
-   Demand paging with FIFO page replacement
-   Backing-store persistence for evicted pages
-   Runtime reports for CPU and memory utilization

## Requirements

-   C++17-compatible compiler
-   Standard C++ library
-   Threading support (`-pthread` when building with GCC on Linux)

Tested build environment: Linux with GCC and C++17.

## Project Structure

  -----------------------------------------------------------------------
  File                                Responsibility
  ----------------------------------- -----------------------------------
  `main.cpp`                          Application entry point and command
                                      dispatch

  `command_parser.h/.cpp`             Tokenization, command recognition,
                                      and validation

  `config.h`                          Reads and validates `config.txt`

  `process.h/.cpp`                    Process data and process state

  `process_memory.h/.cpp`             Virtual memory, symbol table, and
                                      page-table translation

  `instruction.h/.cpp`                Instruction representation and
                                      parsing

  `executor.h/.cpp`                   Executes process instructions

  `scheduler.h/.cpp`                  Scheduler interface and process
                                      queues

  `scheduler.cpp`                     Scheduler loop, core assignment,
                                      process state transitions, and
                                      page-fault coordination

  `memory_manager.h/.cpp`             Physical memory, frame allocation,
                                      and release

  `demand_pager.h/.cpp`               Demand paging and page replacement

  `backing_store.h/.cpp`              Stores and retrieves pages from the
                                      backing-store file

  `utils.h`                           Shared utilities
  -----------------------------------------------------------------------

## Build Instructions

### Linux (GCC)

Run the following command from the directory containing the source
files:

``` bash
g++ -std=c++17 -O2 -pthread \
  main.cpp command_parser.cpp instruction.cpp process.cpp \
  process_memory.cpp memory_manager.cpp backing_store.cpp \
  demand_pager.cpp executor.cpp scheduler.cpp \
  -o csopesy
```

Run the program:

``` bash
./csopesy
```

### Windows / Visual Studio

1.  Create or open a C++ project in Visual Studio.
2.  Add all project `.cpp` and `.h` files.
3.  Set the language standard to C++17 or later.
4.  Ensure the project's standard threading support is enabled.
5.  Build and run the project.

## Configuration

The emulator reads its settings from `config.txt`. All configuration
keys are required; the configuration loader does not provide defaults.

Example configuration:

``` text
num-cpu 8
scheduler "rr"
quantum-cycles 4
batch-process-freq 1
min-ins 10000
max-ins 10000
delay-per-exec 0
max-overall-mem 16384
mem-per-frame 8
min-mem-per-proc 32768
max-mem-per-proc 32768
```

### Configuration parameters

  -----------------------------------------------------------------------
  Parameter                           Description
  ----------------------------------- -----------------------------------
  `num-cpu`                           Number of simulated CPU cores
                                      (1--128)

  `scheduler`                         Scheduling policy: `fcfs` or `rr`

  `quantum-cycles`                    Round Robin time quantum; must be
                                      at least 1 when using `rr`

  `batch-process-freq`                Process-generation frequency

  `min-ins`                           Minimum generated instruction count

  `max-ins`                           Maximum generated instruction count

  `delay-per-exec`                    Delay between instruction
                                      executions, in milliseconds

  `max-overall-mem`                   Total physical memory size in bytes

  `mem-per-frame`                     Physical frame size in bytes

  `min-mem-per-proc`                  Minimum generated process memory
                                      size

  `max-mem-per-proc`                  Maximum generated process memory
                                      size
  -----------------------------------------------------------------------

Memory-size values must be powers of two from 8 through 65,536 bytes.
The configuration loader also checks numeric ranges, duplicate keys,
missing keys, and incompatible values.

## Running the Emulator

Start the program and enter commands in its console.

  --------------------------------------------------------------------------------
  Command                                      Purpose
  -------------------------------------------- -----------------------------------
  `initialize`                                 Loads `config.txt` and initializes
                                               the emulator

  `screen -s <name> <size>`                    Starts a process with a generated
                                               instruction stream

  `screen -c <name> <size> "<instructions>"`   Creates a process using the
                                               supplied instructions

  `screen -r <name>`                           Resumes or attaches to an existing
                                               process session

  `screen -ls`                                 Lists process and scheduler
                                               information

  `scheduler-start`                            Starts automatic process generation

  `scheduler-test`                             Alias for `scheduler-start`

  `scheduler-stop`                             Stops automatic process generation

  `process-smi`                                Displays process and memory
                                               information

  `vmstat`                                     Displays memory, CPU tick, and
                                               paging statistics

  `report-util`                                Writes the screen-list report to
                                               `csopesy-log.txt`

  `exit`                                       Exits the current screen session or
                                               application, depending on context
  --------------------------------------------------------------------------------

A process screen session accepts `process-smi` and `exit`.

**Typical startup sequence:**

``` text
initialize
screen -ls
scheduler-start
vmstat
process-smi
scheduler-stop
exit
```

Commands other than `initialize` require the emulator to have been
initialized first.

## System Design

### 1. Command Recognition

The command parser tokenizes the input line, validates the command and
its arguments, and produces a `ParsedCommand`. The main application
dispatches the resulting command type.

The parser supports quoted instruction strings for process creation,
allowing a sequence of instructions to be passed as one command
argument.

### 2. Process Representation

A process stores its identity, instruction sequence, program-counter
position, execution state, timing information, logs, and its
`ProcessMemory` object.

The process states used by the implementation are:

-   `Ready`
-   `Running`
-   `Waiting`
-   `BlockedMemory`
-   `Finished`
-   `Violated`

### 3. CPU Scheduling

The scheduler manages the ready queue, CPU core assignments, sleeping
processes, and page-fault waiters.

The configured scheduling policy is either:

-   **FCFS (First-Come, First-Served):** processes are selected in
    ready-queue order.
-   **RR (Round Robin):** a running process is preempted when its
    configured time quantum expires and is returned to the back of the
    ready queue.

The scheduler runs through a worker thread and uses synchronization to
protect shared scheduler state.

### 4. Memory Management

Each process has a virtual address space represented by a page table.
Physical memory is modeled as a byte array divided into fixed-size
frames.

The memory manager tracks frame usage and ownership, allocates free
frames, and releases frames when they are no longer needed.

### 5. Demand Paging and FIFO Replacement

Pages are brought into physical memory when an instruction needs to
access a page that is not currently resident. This event is a **page
fault**.

The pager uses **FIFO (First-In, First-Out) page replacement**:

1.  The requested virtual page is checked.
2.  If the page is not resident, the pager attempts to obtain a physical
    frame.
3.  If no free frame is available, the oldest eligible resident page is
    selected for eviction.
4.  The evicted page is saved to the backing store.
5.  The requested page is loaded and its page-table entry is updated.
6.  The instruction can be retried once the pages it requires are
    resident.

FIFO page replacement is separate from CPU scheduling. FIFO determines
which resident memory page is replaced; FCFS or Round Robin determines
which process receives CPU time.

### 6. Backing Store

The backing store preserves page contents when pages are evicted from
physical memory. Pages are indexed by process ID and page number, with a
stored file offset used to locate the page data.

## Memory Admission Policy

This implementation applies a **full-process fit eligibility check**
before a process can enter CPU scheduling:

-   The process's complete virtual address space is rounded up to a
    whole number of physical frames.
-   If that rounded footprint is larger than total physical RAM, the
    process remains in `BlockedMemory` and is not assigned to a CPU
    core.
-   Processes that individually fit are admitted and may compete for
    physical frames through the FIFO demand pager.

This is a project-specific admission rule. It is distinct from
conventional virtual-memory systems that may allow a process larger than
physical RAM to execute when its active working set fits.

## Data Structures Used

  -----------------------------------------------------------------------
  Data structure                      Use in this project
  ----------------------------------- -----------------------------------
  `std::vector`                       CPU core slots, process registry,
                                      physical memory bytes, frame
                                      metadata, instruction lists, page
                                      tables, and logs

  `std::deque`                        FIFO ready queue and page-fault
                                      waiter queue

  `std::map`                          Maps a `(process ID, page number)`
                                      key to a backing-store file offset

  `std::unordered_map`                Maps variable names to virtual
                                      addresses and process IDs to memory
                                      objects

  `std::set`                          Tracks available physical frame
                                      indexes and detects duplicate
                                      configuration keys

  `std::pair`                         Combines process ID and page number
                                      for backing-store indexing

  `std::string`                       Stores command text, process names,
                                      instructions, and messages

  Smart pointers                      `std::shared_ptr` shares process
                                      ownership across scheduler
                                      containers; `std::unique_ptr` owns
                                      the scheduler in `main.cpp`
  -----------------------------------------------------------------------

## Runtime Monitoring

Use the following commands to inspect runtime behavior:

-   `screen -ls` --- process and scheduler overview
-   `process-smi` --- process-level memory and CPU information
-   `vmstat` --- total, used, and free memory; CPU ticks; page-in and
    page-out counters
-   `report-util` --- saves the screen-list report to `csopesy-log.txt`

## Validation Notes

The updated implementation was built on Linux using GCC in C++17 mode
with warning flags enabled. The implementation notes record the
following observed test outcomes:

-   A four-core configuration reached 100% CPU utilization with positive
    and increasing memory use.
-   A constrained-memory, multi-process configuration generated
    substantial page-in and page-out activity. Exact totals depend on
    runtime and the generated instruction stream.
-   With a non-zero `delay-per-exec`, periodic sampling observed both
    idle and fully utilized CPU states.
-   A sixteen-core configuration exceeded the 50% CPU utilization target
    while recording page-in activity.
-   When each process required 32 KB but total physical memory was 16
    KB, processes remained blocked and CPU utilization remained at 0%.

These are observed test results, not guarantees for every machine or
run. Process generation, random instruction access, and execution
duration affect runtime counters.

## Notes

-   Keep `config.txt` in the working directory from which the executable
    is launched.
-   The backing-store file is used by the paging implementation and may
    be created or updated during execution.
-   Runtime statistics such as page-in and page-out totals vary with
    workload and execution time.

## License

No license is specified in this repository. Add a `LICENSE` file if you
intend to publish the project with explicit reuse permissions.


## AI Use Disclosure

AI tools were used as supporting tools during the preparation and documentation of this project. Their use included:

- **Markdown documentation:** Assistance with formatting and organizing the GitHub `README.md` file.
- **Presentation layout:** Assistance in planning and structuring the layout of the PowerPoint technical report, including the organization of its sections and suggested screenshot placements.
- **Code research:** Use as a research and reference tool to help examine, understand, and discuss the project's code, including its command-processing, scheduling, process representation, and memory-management components.

AI assistance was used to support research, presentation, and documentation. It should not be interpreted as a substitute for reviewing the source code or validating the system's behavior. The project author remains responsible for reviewing the materials, confirming that the descriptions accurately reflect the implementation, and testing the program.
