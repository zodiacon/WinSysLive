# WinSysLive Documentation

WinSysLive shows a live view of a Windows system: processes and everything inside them, performance, services and
drivers, users, network connections, kernel modules, RPC/ALPC traffic, the object manager, kernel pools, disk I/O,
autoruns, devices, event logs and more, with the tools to act on them.

This document describes every tab, dialog and option. For installation, see the [README](../README.md).

## Contents

- [Getting started](#getting-started)
- [The main window](#the-main-window)
- [Processes](#processes)
- [Process properties](#process-properties)
- [Services](#services)
- [Performance](#performance)
- [Users](#users)
- [Network](#network)
- [Kernel Modules](#kernel-modules)
- [Drivers](#drivers)
- [RPC/ALPC](#rpcalpc)
- [Zombie Processes](#zombie-processes)
- [Object Types](#object-types)
- [Object Manager](#object-manager)
- [Pool Tags](#pool-tags)
- [Disk](#disk)
- [Registry](#registry)
- [History](#history)
- [Autoruns](#autoruns)
- [Devices](#devices)
- [Event Log](#event-log)
- [WSL](#wsl)
- [Command palette and Search](#command-palette-and-search)
- [Find Handle or DLL](#find-handle-or-dll)
- [File menu](#file-menu)
- [Snapshots](#snapshots)
- [PE files](#pe-files)
- [System menu](#system-menu)
- [Computer menu](#computer-menu)
- [Tools menu](#tools-menu)
- [Options](#options)
- [Process Rules](#process-rules)
- [Alerts](#alerts)
- [Symbols](#symbols)
- [VirusTotal](#virustotal)
- [Updates](#updates)
- [Keyboard shortcuts](#keyboard-shortcuts)
- [What needs elevation](#what-needs-elevation)

## Getting started

Run `WinSysLive.exe`. It works without administrator rights, but much of what it shows (other users' processes,
network traffic, RPC/ALPC, pool tags, physical memory...) needs it to run elevated. **File > Run as Administrator**
restarts it elevated. To start it elevated every time without a UAC prompt, use **Options > Run at Windows Startup
(Elevated)**, or let it replace Task Manager (see [Options](#options)).

Keep `dbghelp.dll` and `symsrv.dll` (included in the release zip) beside the exe: without them, symbols can't be
downloaded from a symbol server.

## The main window

The window holds tabs. **Processes** is always open; the others open and close from the **Details** menu (or the toolbar's
buttons, or their shortcuts): choosing a closed tab opens it, choosing an open tab that isn't active activates it, and
choosing the active tab closes it. A tab's close button closes it too, and so does **Details > Close Tab** (Ctrl+W or
Ctrl+F4) for the active tab. **Details > Reopen Closed Tab** (Ctrl+Shift+F4) opens the tab closed last again, where it was;
again for the one before it (up to 20, while the window is open; a tab opened again meanwhile is passed over). Drag
tabs to reorder them. The open tabs, their order and the active one are remembered.

**Details > Go Back** (Alt+Left, the toolbar's left arrow, or the mouse's back button) returns to where the window was before the last **Go to**
(Go to Process, Go to Kernel Module, Go to Driver, Go to Service, an object's path, a search result): the tab, and in the
Processes, Services, Drivers, Kernel Modules and Object Manager tabs what was selected. **Go Forward** (Alt+Right, the
toolbar's right arrow, or the mouse's forward button) goes where Back came from; a new Go to clears it. Choosing a tab yourself isn't a Go to. A Go to
from a dialog closes the dialog: Back returns to the tab under it, not to the dialog. A tab closed since opens again;
something that's gone (an exited process) leaves just the tab. The history lasts while the window is open.

Everything refreshes together at the **update interval** (View > Update Interval: 0.5, 1, 2 or 5 seconds, or **Other...** for
an interval of your own, from 0.1 to 60 seconds, such as 0.25 or 10).
**View > Pause Updates** (Space) stops refreshing; **View > Refresh** (F5) refreshes once.

Common to the list tabs:

- **Filter box** above the list (Ctrl+F focuses it): the rows that match, case-insensitively, in the columns the tab
  describes. Escape clears it; Enter or Down goes to the list. Words separated by spaces must all match, each in any
  of those columns:

  | Typed | Matches the rows |
  |---|---|
  | `svchost netsvcs` | with both words, in any of the columns |
  | `"-k netsvcs"` | with the phrase, spaces and all |
  | `!defender` | without the word |
  | `user:system` | with the word in that column: the start of the column's name, without its spaces (`pid:`, `command:`, `commandline:`) |
  | `!command:netsvcs` | without the word in that column |

  A word with a colon that names none of the columns stays a word, so `C:\Windows` and `http://...` match as typed.
- **Columns:** right-click a column header to hide it, choose columns or **Size All Columns to Fit** (each shown column
  as wide as its widest text or its header; a column drawn as a graph keeps its width); drag headers to reorder them.
  The layout and widths are remembered per tab. Click a header to sort; click it again to reverse.
- **Highlighting:** new items are green and removed ones red for a few seconds (Options > Highlighting...).
- **Copy** (Ctrl+C) copies the selected rows' shown columns, tab separated. A row's menu also has **Copy** followed by
  the name of the column that was right-clicked (**Copy PID**, **Copy Command Line**), which copies that one cell.
  **Copy All Rows** (Ctrl+Shift+C) copies the whole list; **File > Export List** (Ctrl+S) saves it as CSV or
  tab-separated text.
- **Properties** (Alt+Enter) or a double-click opens the selected item's details where there are any.
- **Kill** (the toolbar's button, or Delete) acts on the list with the focus: it kills a process, terminates a thread or
  closes a handle. Its tooltip says which.

The toolbar also has the **window finder**: drag the target button onto any window to select its process in the
Processes tab, as in Process Explorer. While dragging, WinSysLive's main window is hidden, so the windows under it can
be picked, and the window under the cursor is outlined; Escape cancels.

**View > Command Palette...** (Ctrl+Q) runs any menu command by typing part of its name, and **View > Search...**
(Ctrl+Shift+Q) finds processes, services, drivers, devices, connections and the open tabs' rows (see
[Command palette and Search](#command-palette-and-search)). Dropping a file on the window opens it as a
[PE file](#pe-files).

## Processes

The processes as a tree (each under its parent) or a flat list (**View > Process Tree**, Ctrl+T), colored by kind.

![The Processes tab with the lower pane showing explorer.exe's handles](images/processes.png)

### Row colors

Each process gets the color of the first kind that applies, in this order: Exited, New, Tampered, Pinned, Suspended,
Secure (IUM), Protected, Immersive (Store apps), .NET, Services, Jobs, Own (your own processes). **Options > Process
Colors...** turns each kind on or off and sets its light and dark mode colors.

### Pinned processes

**Process > Pin to Top** (also in a process's menu) pins the selected process's image name: every process with that
name stays at the top of the list, in either sort direction and unsorted too, and is shown whatever the filter box
and **View > Hide Processes** leave out. In the tree, a pinned process's branch comes first (its ancestors with it).
Pinned processes get the Pinned row color. Choose it again to unpin the name. Pinned names are remembered.

### Columns

**View > Select Columns...** opens a tree of the columns by category:

| Category | Columns |
|---|---|
| General | Name, PID, Parent PID, Parent Name, Status, Session, User Name, Start Time, Architecture, DPI Awareness, Package Name, Window Title, Description, COM Server, Virtual Machine, Image Path, Command Line |
| CPU | CPU (%), CPU Time, Kernel Time, User Time, CPU Cycles, Ctx Switches, Ctx Switch Delta, Threads, Peak Threads, Priority, CPU History |
| Memory | Private Bytes, Private Bytes Delta, Peak Private Bytes, Working Set, Peak Working Set, Virtual Size, Page Faults, Paged Pool, Non-Paged Pool, Memory Priority, Private Bytes History |
| I/O | I/O Pri, I/O Read Bytes, I/O Write Bytes, I/O Other Bytes, I/O History |
| Network | Network Send Bytes, Network Recv Bytes, Network History |
| GPU and NPU | GPU (%), Dedicated GPU Memory, Shared GPU Memory, NPU (%), NPU Memory |
| Handles and Objects | Handles, GDI Objects, Peak GDI Objects, User Objects, Peak User Objects |
| Security | Integrity, Elevated, Protection, Critical, CFG, Mitigations, UAC Virtualization, Job ID, Silo, VirusTotal |

Notes:

- **Status** is Task Manager's: Running, Suspended or Not responding.
- **Silo** is the server silo (a Windows container's) the process runs in; empty for the host's processes.
- The **History** columns draw a small graph per process; hover over one for its last, minimum, maximum and average.
- The **Network** columns need elevation (they come from an ETW trace).
- Columns that need the process opened are empty for processes WinSysLive can't open (other users' and protected
  processes, when not elevated).

### Filtering and hiding

The filter box matches the image name, PID, user, description and command line. A matching process's ancestors stay
in the tree, grayed. **View > Hide Processes** (also the Hide button beside the filter) hides other users' processes,
services, Windows processes and signed processes (by a verified signature).

**View > Keep Selection Visible** scrolls to the selected process on every update instead of keeping the scroll
position.

### Lower pane

**View > Lower Pane** (Ctrl+L) shows the selected process's **Threads**, **Modules** and **Handles** below the list.
Each page has its own filter box, columns and Copy.
The Threads page (and the Threads tab) can show a **CPU History** column: a small graph of each thread's CPU since the
column was shown, as a percent of one processor (a thread that's always running is at 100%); in the Threads tab grouped by
process, a process's row graphs its threads' total as a percent of the whole machine.

- **Threads:** CPU, context switches and their deltas, state, priorities, start address (with its symbol), service
  (for service hosts) and more. The context menu has **Stack** (also a double-click: the call stack with symbols),
  **Wait Chain...**, **Set Priority**, **Affinity...**, **Suspend**, **Resume** and **Terminate**.
- **Modules:** loaded images and mapped data files with their version information. Properties opens the shell's file
  properties; Open File Location opens the folder; **Image Details...** shows the image as a [PE file](#pe-files).
- **Handles:** the process's handles with their types, names, access (decoded) and, while the Address column is shown,
  the kernel object addresses (elevated). **View > Show Unnamed Handles** shows or hides handles without a name.
  Properties (or a double-click) opens the **handle sheet**: general information, the object's type-specific details
  (event state, mutex owner, section, file, key, token...) and its security (the system's permissions editor). On the
  property pages, Copy copies the selected property (name and value), Copy Value only its value, and Copy All every
  property; the list's context menu has them too. Close
  Handle closes the handle in its process.

### Process commands

The **Process** menu and the row context menu:

| Command | What it does |
|---|---|
| Kill Process | Terminates the process |
| Kill Process Tree | Terminates the process and all its descendants |
| Kill All with the Same Name | Terminates every process with the same image name |
| Restart | Terminates the process and starts it again with the same command line, directory, environment, user and elevation (not for services, packaged apps or WinSysLive itself) |
| Suspend / Resume | Suspends or resumes all the process's threads |
| Priority Class, I/O Priority, Memory Priority | Sets the priority; the current one is checked |
| Set Affinity... | Chooses the processors it may run on (by processor group on systems with more than 64 processors) |
| Efficiency Mode | Low priority and EcoQoS, as Task Manager's |
| Reduce Working Set | Empties the working set |
| Advanced > Critical Process | Marks or unmarks the process critical (elevated; Windows crashes when a critical process exits) |
| Advanced > Inject DLL... | Loads a DLL into the process (64-bit processes only) |
| Debug | Attaches the registered postmortem debugger (AeDebug) |
| Analyze Wait Chain... | What the process's threads wait for, deadlocks first (red) |
| Create Dump | Writes a minidump or a full dump |
| Open File Location | Opens the image's folder with the file selected |
| VirusTotal | Open Report, Check Again, Submit File... (see [VirusTotal](#virustotal)) |
| Find Handle or DLL... | See [Find Handle or DLL](#find-handle-or-dll) |

## Process properties

Double-click a process (or Alt+Enter, or Properties in the context menu) to open its property sheet. Each sheet is a
separate window with its own taskbar button and stays open while you keep working. It has these pages:

![The General page of a process's properties](images/process-general.png)

| Page | Contents |
|---|---|
| General | Image, command line, directories, parent, user, start time, architecture, mitigations (ASLR, CFG, CET, DEP); signature verification; Kill |
| Statistics | CPU, memory, I/O, handles and GUI objects counters, with their peaks and the change since the last update |
| Performance | CPU, memory, I/O and network graphs of the process, starting with its last two minutes (WinSysLive records them for every process; network traffic only while it was being tracked) |
| GPU | Per adapter, a graph per engine (3D, Copy, Video Decode...) and the dedicated and shared memory (on systems with a GPU) |
| Threads, Modules, Handles | As in the lower pane |
| Unloaded | The DLLs the process unloaded lately (the last 64 the loader keeps), newest first: name, base address, size, version, link time stamp and checksum. For a 32-bit process, only its 64-bit DLLs |
| Image | The executable as a [PE file](#pe-files) |
| .NET | For a .NET process: its runtimes and loaded assemblies (elevated; a .NET Core or later runtime is named without elevation), and a managed heap line that follows its garbage collections: heap size by generation, collections, pauses (elevated) |
| Memory | The address space as a tree of allocations and regions (with the PEB, TEBs, stacks and mapped files named), and a hex view of a region: group bytes by 1, 2, 4 or 8, Find (Ctrl+F; text, Unicode text or hex bytes; F3 finds the next), Go To (Ctrl+G), Save a region to a file, and Edit to change memory |
| Heaps | The process's heaps: NT or segment heap, class (the default heap said), committed and reserved sizes, the bytes in use (NT heaps), segments and flags; refreshed while shown. Not for 32-bit or protected processes; other users' processes need elevation |
| Environment | The environment variables |
| Token | User, groups, privileges (enable or disable them), integrity level (lower it), logon session, AppContainer capabilities; Security... for the token's permissions |
| Windows | The process's windows and child windows with their styles, rectangles and DPI; Show, Hide, Bring to Front, Close Window |
| TCP/IP | The process's connections and endpoints, highlighted as they come and go; Close Connection |
| Security | The process's permissions (the system's editor) |
| Job | For a process in a job: the job (and the jobs it's nested in), its limits, accounting and processes; for a silo (an app silo or a container), its ID, parent, root directory and, for a container, its state; right-click the statistics (or double-click Root directory) to open the silo's root directory in the Object Manager tab |
| Services | For a service host: its services with their configuration, DLL and triggers; Start and Stop |

![The Memory page with the hex view](images/process-memory.png)

## Services

Every service, with its state, start type, process, account, description, binary path, dependencies, required
privileges and triggers (columns as in the other tabs). The filter matches the name, display name, description, process
and binary path.

![The Services tab](images/services.png)

The context menu has **Start**, **Stop**, **Pause**, **Continue** and **Restart** (stopping and restarting the running
dependents too, after a confirmation that lists them), **Start Type** (Automatic, Automatic (Delayed Start), Manual,
Disabled), **Go to Process**, **New Service...**, **Delete Service** and **Properties**.

The **service properties** have the pages of the Services console and more: **General**, **Log On**, **Recovery**,
**Dependencies** (what the service depends on and what depends on it, as trees), **Triggers** and **Security**.
Changes are applied with OK or Apply.

## Performance

A list of resources on the left, each with a small graph, and the selected one's page on the right. The pages keep
their history while hidden.

![The Performance tab's Summary page](images/performance-summary.png)

- **Summary:** CPU, memory, network and disk at a glance.
- **CPU:** total use (stacked: interrupts, DPCs, kernel, user), a graph per processor with its current frequency
  (uncheck **Show processors** to hide them), speed, interrupt and DPC rates. Hover over the graph to see the busiest
  processes at that time. On a hybrid processor (P- and E-cores, such as Intel's 12th generation and later), each
  processor's title says which kind of core it is, **(P)**, **(E)** or **(LP-E)** (low-power E-core), the E-cores'
  graphs are teal, and the text below counts the cores of each kind.
- **Memory:** use, commit, composition, and (on a wide enough page) the memory lists in detail: zeroed, free,
  modified, standby by priority.
- **Network:** a graph per active adapter.
- **I/O:** the system's read, write and other transfer rates.
- **Disk (one per drive):** read and write rates, active time and response time. Below them, the health of the
  physical disk the drive is on, as the disk reports it: **Good**, **Warning** (worn out, media errors, bad sectors,
  running hot) or **Critical** (the disk itself warns, or predicts a failure), with the reasons; its temperature and
  warning threshold, power-on hours and power cycles; an NVMe SSD's endurance used, spare capacity, data read and
  written, unsafe shutdowns and errors; a SATA disk's reallocated, pending and uncorrectable sectors. Read every 30
  seconds, without elevation; a hard disk that has spun down isn't woken for it. USB drives mostly report nothing.
- **GPU and NPU (one per adapter):** a graph per engine, and dedicated and shared memory.
- **Power** (on a machine with a battery or ACPI thermal zones, such as a laptop): the batteries' charge and charging or discharging power, the thermal zones' temperatures, and below them each battery's state, rate, voltage, time left, capacity against its design (its wear), cycles and chemistry, and the power source.

![The CPU page with a graph per processor](images/performance-cpu.png)

![The Memory page with the memory lists](images/performance-memory.png)

## Users

A row per session, with its user, state, client and logon time, and the session's processes under it, with totals per
session. **Disconnect** and **Log Off** in the context menu (after a confirmation).

![The Users tab](images/users.png)

## Network

Every TCP connection and UDP endpoint, IPv4 and IPv6, with its process, addresses, ports and state. New connections are
green and closed ones red. When elevated, **Sent**, **Received** and their rates (hidden by default) show each
connection's traffic since the tab started tracking.

With **Options > Resolve Addresses** on, addresses show as DNS names (looked up in the background and cached). The
context menu has **Go to Process**, **Close Connection** (elevated; IPv4 TCP), **Resolve Again** and **Copy**.

## Kernel Modules

The drivers and other modules loaded in the kernel, with their base addresses (elevated), sizes, version information
and signature status. The context menu has **Properties**, **Open File Location**, **Go to Driver** (the driver service
that loaded it) and **VirusTotal**.

![The Kernel Modules tab](images/kernel-modules.png)

## Drivers

The driver services (kernel and file system drivers), as the Services tab shows services, with **Start Type** including
Boot and System, and **Go to Kernel Module** for a running driver.

## RPC/ALPC

Which processes talk to which (elevated): ALPC messages between client and server processes, and RPC calls by
interface (named where known), endpoint and protocol, with their counts and rates. Only traffic seen since the tab
opened shows (since WinSysLive started, with **Options > Record from Startup**). Calls to COM objects and to COM's
activation have **COM** as their kind, and the **COM Server** column says what the server process serves. Double-click
goes to the server or the client.

![The RPC/ALPC tab, filtered to RPC calls](images/rpc-alpc.png)

## Zombie Processes

Processes that have exited but are kept in memory because other processes still hold handles to them, with each
holder process, its handle count and access. **Show All Handles** lists every handle keeping a zombie, with **Close
Selected** and **Close All**; **Close Handles** and **Close All Handles** in the context menu close them directly.
Scanned every 5 seconds while the tab is active.

![The Zombie Processes tab](images/zombies.png)

## Object Types

The kernel's object types with their object and handle counts (and peaks), pool type, default charges, valid access
and generic mapping. A count that changed since the last update is colored (green up, red down).

![The Object Types tab](images/object-types.png)

## Object Manager

The object manager namespace, as WinObj shows it: directories on the left and their objects on the right, with types,
symbolic link targets, creation times and handle counts. Double-click opens a directory, follows a symbolic link, or
opens an object's properties (the handle sheet). The last directory is reopened at startup.

![The Object Manager tab at the namespace root](images/object-manager.png)

## Pool Tags

The kernel pools' use by tag (elevated): paged and non-paged allocations, frees, outstanding allocations and bytes,
with each tag's driver and description (from the Debugging Tools' `pooltag.txt` if installed, else the copy built
into WinSysLive). Changed values are colored.

![The Pool Tags tab](images/pool-tags.png)

## Disk

File I/O per process and file (elevated): reads and writes, bytes and operations, and their rates. Files idle for a
minute drop off. **Go to Process**, **File Properties** and **Open File Location** in the context menu.

![The Disk tab, filtered to files under C:\Windows](images/disk.png)

## Registry

Registry operations per process and key (elevated): opens, reads, writes and failures, the operations a second, and the last operation, value and result. Keys idle for a minute drop off. A key opened before the tab started watching is named from the handle that opened it; one only the kernel or a protected process has open can't be, and shows as **(kernel key 0x...)** or **(key 0x... of a protected process)**. **Go to Process**, **Open in Registry Editor**, **Copy** and **Copy Key** in the context menu.

## History

A log of events while the tab is open (or since WinSysLive started, with **Options > Record from Startup**): processes started (with parent, user and command line) and exited (with how
long they ran and the exit code), and services started, stopped, failed, paused, resumed, installed and deleted. The
log has its own filter, search (Ctrl+F) and level buttons. The context menu chooses the **Events** to log and has
**Go to Process**, **Copy**, **Save Log** (also Ctrl+S) and **Clear**.

![The History tab, filtered to one program's runs](images/history.png)

## Autoruns

What starts by itself, as Sysinternals' Autoruns shows it: Run and RunOnce keys, startup folders, Active Setup,
packaged apps' startup tasks (Store and MSIX apps such as Spotify, as Task Manager lists them), scheduled tasks, auto-start services and drivers, Winlogon, AppInit, BootExecute, LSA packages, and Image File
Execution Options debuggers and silent process exit monitors. Each entry's image is checked for a signature; an image
that isn't there is yellow and a disabled entry gray.

The toolbar beside the filter has **Hide Microsoft Entries** (on by default: entries signed by Microsoft are left out)
and **Scan Again**. The tab scans when it first opens and again when it's activated a minute or more after the last
scan. The context menu has **Enabled** (Run keys, startup items and tasks), **Delete** (after a confirmation), **Jump to
Entry** (Regedit at the key, Explorer at the file), **Properties**, **Open File Location**, **VirusTotal** and **Copy**.
Changing entries outside your own Run key and startup folder needs elevation.

## Devices

The device tree, as Device Manager shows it: by type (a row per class, with how many of its devices have problems) or,
with **By Connection**, from the computer down. Each device has its status (the problem in words), driver, manufacturer,
driver version and date, INF, location, instance ID and more. A device with a problem has a warm background; disabled
and disconnected devices are gray. The toolbar also has **Problem Devices** (only those with problems or disabled),
**Hidden Devices**, **Disconnected Devices** and **Scan Again**; the tree updates by itself when devices come and go.

The context menu:

- **Resources and Drivers...** (also a double-click): the device's memory and I/O ranges, interrupts, DMA channels and
  bus numbers, and its driver stack with each file's version and signature; **Go to Driver** selects a driver in the
  Drivers tab.
- **Properties:** Device Manager's property sheet.
- **Enable Device** / **Disable Device...** (elevated; disabling asks first, with a stronger warning for the devices the
  computer or its input depends on).
- **Go to Driver**, **Copy Instance ID**, **Copy**.
- **Resources by Type...:** every device's resources in one list, ordered by type and address, as Device Manager's View
  > Resources by type.
- **Scan for Hardware Changes** (elevated).

## WSL

The installed WSL distributions (docker-desktop's too) and, under each running WSL 2 one, its Linux processes as a tree by parent: PID, parent, user, state, CPU, CPU time, threads, memory, start time and command line. WinSysLive runs a small helper in each running distribution while the tab is open (it never starts a distribution, but keeps a running one from stopping while the tab is open). **Terminate** (SIGTERM) and **Kill** (SIGKILL) in the context menu end a process, as root in the distribution, after a confirmation. The toolbar's **Show Threads** button lists each process's threads under it (each with its thread ID, state, CPU and CPU time), and a distribution's row has its thread total. **Properties** opens a Linux process's property sheet, whose General page has its control group and all its namespaces, each marked as the same as PID 1's or not (a container's or a sandboxed service's differ). A distribution's **Properties** has its details, performance graphs, systemd services, its control groups (the cgroup hierarchy as a tree, with each group's processes, memory, CPU time and limits) and its PID namespaces (nested ones as a tree, with each process's PID in the distribution and inside its namespace). WSL 1 distributions' processes are Windows processes, in the Processes tab.

## Event Log

The newest events of the chosen logs (System and Application by default; also Security, Setup, PowerShell, Defender,
Task Scheduler and Sysmon's logs where they exist) over the chosen time span (the last hour to 30 days), merged by time,
then the new ones as they're written. Errors and critical events are always shown; the toolbar's **Warnings** and
**Information** buttons add those levels, and its **Logs** and time span drop-downs choose the rest. The Security log
needs elevation; its events show as Audit Success or Audit Failure (orange).

Errors are red and warnings yellow. The **Details** column words the event's data where the message says little, so
a Security event 4688 reads "C:\Windows\System32\cmd.exe created by ..., parent ...". The filter matches the source,
message, log, process and details; `id:4625`, `id:4624,4625` or `id:4720-4767` choose event IDs.

Double-click (or **Details...**) opens the event with all its fields and the message, or its XML (**Show XML**);
**Previous** and **Next** walk the list. The context menu also has **Open in Event Viewer**, **Alert on Events Like
This...** (see [Alerts](#alerts)), **Go to Process** and **Copy**.

## Command palette and Search

**View > Command Palette...** (Ctrl+Q) lists the menus' commands that are available now: type any words of a command's
name or menu path, then Enter runs it. With nothing typed, the commands you ran from it last come first. From two
characters on, it also lists matching items below the commands, as Search does.

**View > Search...** (Ctrl+Shift+Q) searches alone: processes (by name or `PID n`), services, loaded drivers, present
devices, network connections, and the rows of the open tabs, such as the Event Log's events. Choosing an item goes to
it: its tab opens with the row selected, or a device's Resources and Drivers opens.

## Find Handle or DLL

**Process > Find Handle or DLL...** (Ctrl+Shift+F) searches every process for handles and loaded modules whose names
contain the text. Double-click a result to go to its process; **Properties** opens a handle's sheet.

## File menu

- **Run...** (Ctrl+R) runs a command line as the shell does (a program, document, folder or URL), optionally
  elevated.
- **Run As...** runs a program as another user (with their profile, or with the credentials for network access only,
  as `runas /netonly`).
- **Run as Limited User...** runs a program without administrator rights, from an elevated WinSysLive.
- **Run as System...** runs a program as the LocalSystem account (elevated).
- **Run as Administrator** restarts WinSysLive elevated.
- **Export List...** and **Copy All Rows**: see [The main window](#the-main-window).
- **Snapshots...** (Ctrl+Shift+N): see [Snapshots](#snapshots).
- **Open PE File...**: see [PE files](#pe-files).

## Snapshots

**File > Snapshots...** saves the system's state to a file and compares two states: processes (with their command
lines, users and loaded modules), services with their configuration, kernel modules and autoruns. Handles aren't
recorded.

**Save Snapshot** captures the system now (a few seconds) to a `.wslsnap` file and makes it **Before**; later, Compare
against **After**, the system now (captured again on each Compare) or another file. Rows show what was added (green),
removed (red) or changed (amber), such as a service whose start type changed or a new autorun entry. With no Before,
the list shows After's contents. The filter matches every column; Copy and Open File Location (also a double-click) act
on the rows.

## PE files

**File > Open PE File...** (or a file dropped on the window), a process's **Image** page and the Modules lists' **Image
Details...** show an executable image's contents. A combo box chooses the view:

| View | Contents |
|---|---|
| Headers | The signature, the file and optional headers in words (machine, time stamp, entry point, subsystem, DLL characteristics such as ASLR, DEP and CFG, the checksum, checked), and the data directories |
| Sections | Each section's addresses, sizes, protection and contents |
| Imports | Each imported function by library, delay-loaded ones said |
| Exports | Each exported function with its ordinal, address or forwarder |
| Debug | The debug directory: the PDB's path, GUID and age, and the extended characteristics (CET compatible...) |
| Resources | Each resource by type, name and language |
| Icons | Every icon in every size the file has |
| Version | The version resource |
| Manifest | The embedded manifest, indented |
| .NET | For a managed image: the CLR header (IL only or mixed, the metadata version, the entry point) |

**Open in TotalPE** opens the file in TotalPE when it's installed.

## System menu

| Command | What it shows |
|---|---|
| System Information... | A tab per area: Operating System (edition, version and build, install and boot times, uptime, names), Computer (SMBIOS system, baseboard and BIOS), Processor (model, microcode, cores with the P/E split, caches, features), Memory (each module) and Security (Secure Boot, VBS, memory integrity, Credential Guard, LSA protection, speculation mitigations, UAC...) |
| Firmware and TPM... | Firmware type, Secure Boot, boot entries and order, the TPM; and (elevated) every UEFI variable with its value |
| Logon Sessions... | Every logon session with its user, type, package, time and server, and details |
| Page Files... | The page files in use, commit charge, the page file configuration and the swap file |
| Network Shares... | The local shares with their settings and share permissions |
| Network Information... | Listening ports with their processes, the DNS cache (with Flush DNS Cache), neighbors (ARP) and routes |
| ETW Sessions... | The running event tracing sessions and each one's providers; the filter finds who traces a provider. Providers lists every provider, registered or known, with the processes that registered it and the sessions that enable it (Enabled Only for those some session enables). Stop Session, and Stop Orphaned for sessions left by a WinSysLive that's gone |
| Window Stations and Desktops... | Sessions, window stations and desktops, and a desktop's top-level windows; Show, Hide, Minimize, Maximize, Restore, Bring to Front, Close..., and Child Windows and Properties (the window's tree of child windows with their styles) |
| Power Requests... | What keeps the display or the system awake (power requests by process, service or driver, with their reasons), the wake timers and the system timer resolution (elevated), as `powercfg /requests` |
| Pipes and Mailslots... | Every named pipe and mailslot |
| Firewall Rules... | Windows Defender Firewall's profiles and rules: direction, action, enabled, profiles, protocol, ports, addresses, program, service; Enable or Disable rules (elevated), Open File Location, Go to Process |
| COM Registration... | Four tabs: **Classes**, **Interfaces** (the proxy/stub class and DLL that marshal each, its type library), **Type Libraries** (their 64- and 32-bit files; red for one that names a moniker such as `script:` instead of a file, or a file an ordinary user could replace) and **App IDs** (account, service, surrogate, authentication, permissions; also in DCOM and Running Objects). The filter, the hives, **Suspicious Only**, the **Concern** column, Copy and **Save...** work in each. Classes: the registered COM classes (64- and 32-bit, the machine's, the user's and packaged ones; **Local Machine** and **Current User** choose the hives, both being what programs see): where each runs, its server and its signature, app ID, service, and a **Concern** column saying why a class stands out; also when its registry key last changed (sort by **Last Changed** to see what was registered lately), its **Treat As** redirection and whether it can be elevated (**Elevation**, "without a prompt" for those UAC lets through silently). Red: a machine-wide class whose server an ordinary user could replace or plant, a scriptlet, a server that runs an interpreter (PowerShell, mshta, rundll32 of a non-Windows DLL), an invalid signature; orange: a user's class over the machine's; yellow: other per-user classes; gray: a missing server only an administrator could put back. A **Treat As** to a per-user class is red, and a per-user ProgID that points a machine-wide name at a different class is orange. **Suspicious Only** lists just those; Open File Location, Open in Registry Editor, the launch and access permissions; **Save...** to CSV, Ctrl+F to the filter |
| DCOM and Running Objects... | DCOM's machine-wide settings and limits; every app ID with its Run As, service, authentication level and launch and access permissions (red: no authentication; orange: remote rights for anyone who can log on; yellow: a stored account or a per-user app ID); the classes that can be created elevated, and which without a UAC prompt; DCOM's errors from the System log (failed activations: successful ones aren't logged anywhere); and the Running Object Table. Right-click a permission or an app ID to see its permissions, or to open its key in the Registry Editor |
| Installed Packages... | The installed MSIX/AppX packages: name, version, architecture, kind (main, framework, resource...), publisher, signature, status, install date, running processes and location; every user's with All Users (elevated). Launch (one of the package's apps, from a submenu when it has several), Open Folder, Go to Process |
| Virtual Machines and Containers... | What Hyper-V runs: its VMs (also those that are off or saved), WSL 2's VM, Windows Sandbox and containers, with their state, CPU (counted on the VM's memory process, as Task Manager shows it), virtual processors, memory, worker and memory processes and start time (elevated). Double-click goes to the worker process. The Processes tab's **Virtual Machine** column (General) and the process General page's **VM** field name the VM a vmwp, vmmem, vmsp or wslhost process belongs to |
| RAM... | Physical memory by use (process private, mapped files, page tables, pools...) and by list, as RAMMap (elevated; takes a few seconds) |
| Memory Lists | Empty Working Sets, Flush Modified List, Purge Standby List, Purge Low-Priority Standby List (elevated) |

![The Firmware and TPM dialog](images/firmware.png)

![The Firmware and TPM dialog's UEFI variables](images/uefi-variables.png)

![The Page Files dialog](images/page-files.png)

![The RAM dialog: physical memory by use and list](images/ram.png)

## Computer menu

Lock, Log Off, Sleep, Hibernate, Restart, Shut Down, **Restart to Boot Options** (Windows' advanced startup) and
**Restart to Firmware** (the UEFI setup; elevated). The commands that close programs ask first.

## Tools menu

**Install Driver/Service...** creates a service or a driver: name, display name, binary path, type, start type, error
control, account and dependencies, and optionally starts it.

## Options

| Option | What it does |
|---|---|
| Dark Mode | **Off**, **On**, or **Same as Windows**: dark or light as Windows' app mode (Settings > Personalization > Colors), switching when it does |
| Font... / Default Font | The font of the lists, trees, tabs, filter boxes and the views' tool bars |
| Process Colors... | The Processes tab's row colors per kind |
| Highlighting... | How long new and removed items stay highlighted, in seconds (0 turns it off) |
| Resolve Symbols / Symbol Settings... | See [Symbols](#symbols) |
| VirusTotal... | See [VirusTotal](#virustotal) |
| Resolve Addresses | Show network addresses as DNS names |
| Record from Startup | Records History, RPC/ALPC, Disk, Registry and per-connection network traffic from WinSysLive's start, so their tabs show what happened before they were opened (all but History need elevation; it costs a little all the time) |
| Tray Icons... | Up to five notification area icons with small graphs: CPU, I/O, commit charge, physical memory, network. Click one to bring the window back; right-click for a menu |
| Alerts... | See [Alerts](#alerts) |
| Leak Watch | Off by default. While it's on, every process is sampled every 10 seconds (handles, private bytes, GDI and USER objects), and a counter that has grown steadily for 10 minutes or more is reported as a suspected leak: in the Processes tab's **Leaks** column (Memory) and by **A process leaks** alert rules. Growth that falls back (a garbage collector), stops, or happened once (a cache filled at startup) isn't a leak. It's judged on the last half hour; turning it off forgets everything |
| Process Rules... | See [Process Rules](#process-rules) |
| Minimize to Tray | A minimized window goes to the tray (while an icon is shown) |
| Close to Tray | The window's close button and Alt+F4 send the window to the tray instead of exiting (while an icon is shown). File > Exit and the tray menu's Exit still exit |
| Always on Top | Keeps the window above others |
| Global Hotkey... | A key (Ctrl or Alt with a key) that shows WinSysLive from any program, or minimizes it when it's already in front. None by default; a key another program uses is refused |
| Single Instance | Starting WinSysLive again brings the running instance to the front |
| Replace Task Manager | Starts WinSysLive instead of Task Manager (Ctrl+Shift+Esc, the taskbar's menu). Like Task Manager, it starts elevated without a UAC prompt; if it's already running, that instance comes to the front. Changing it needs elevation |
| Run at Windows Startup | Starts WinSysLive minimized when you sign in |
| Run at Windows Startup (Elevated) | The same, elevated without a UAC prompt (a scheduled task; changing it needs elevation) |
| Check for Updates at Startup | Checks once a day at most |
| Export Settings... / Import Settings... | Saves all settings to an INI file, or loads them (applied on restart) |

## Process Rules

**Options > Process Rules...** sets a process's priority, efficiency mode, affinity or CPU sets by its image name, whenever it starts. **Process > Add Process Rule...** makes a rule for the selected process's image.

- A rule applies when a matching process starts, within one update. It also applies to the running processes when it's added, changed or turned on, and when WinSysLive starts.
- It's applied once per process: whatever the process or you change afterwards stays. Turning a rule off or removing it doesn't undo what it did.
- With several matching rules, the lower one's settings win. A rule's priority wins over the idle priority its efficiency mode brings.
- Rules run only while WinSysLive runs and updates aren't paused. A process that lives shorter than an update isn't seen.
- WinSysLive must be allowed to change the process: unelevated, that excludes elevated processes and other users'; elevated, protected ones. The dialog's lower list shows what each rule did and why it failed.

## Alerts

**Options > Alerts...** (also in the tray icons' menu) sets rules that raise a notification balloon when:

- a process starts or exits (by image name; wildcards and `;`-separated patterns);
- the system's CPU, commit charge or physical memory stays above a percentage for some seconds;
- a process's CPU or private bytes stays above a threshold;
- a service starts, stops or fails;
- an event is logged (System, Application, Security or any, by source and ID), or a Security audit failure is;
- a process leaks, as **Options > Leak Watch** sees it (once per process and kind of leak; nothing while Leak Watch is
  off).

Rules are checked on every update (not while paused). A rule with many alerts at once makes one ("and 24 more like
it"), and a quiet period limits a rule to one alert in that time. Clicking a balloon brings the window back and goes to
the alert's process. The dialog lists the rules, how often each fired, and the recent alerts. The Event Log tab's
**Alert on Events Like This...** fills in a rule from an event.

## Symbols

WinSysLive resolves addresses (thread start addresses, call stacks) to symbols. **Options > Symbol Settings...** sets
the symbol path: extra local paths, `_NT_SYMBOL_PATH`, and a symbol server with its local cache (the Microsoft symbol
server by default). **Options > Resolve Symbols** turns resolution off, showing addresses only. Downloading symbols
needs `dbghelp.dll` and `symsrv.dll` beside the exe.

A thread's **Stack** shows each frame with its module and where its symbols came from; double-click a frame to open
its module's folder.

## VirusTotal

The **VirusTotal** column (Processes, Modules, Kernel Modules; hidden by default) shows each file's detections, such as
`0/72`. Files are looked up by their SHA-256 hash; nothing is uploaded unless you choose **Submit File...**, which
asks first, as VirusTotal shares submitted files with its partners.

Lookups need a VirusTotal API key (free from virustotal.com): enter it in **Options > VirusTotal...**, with the number
of requests a minute (4 for the free API). The key is stored encrypted for your account. **Open Report** opens the
file's page on virustotal.com and needs no key.

## Updates

**Help > Check for Updates...** compares the version with the latest GitHub release. If there's a newer one,
**Download and Install** downloads it, verifies its signature, installs it beside the current exe and restarts.
When installed with WinGet, update with `winget upgrade ScorpioSoftware.WinSysLive` instead.

## Keyboard shortcuts

| Keys | Command |
|---|---|
| Ctrl+1 ... Ctrl+9, Ctrl+0 | Processes, Services, Performance, Users, Network, Kernel Modules, Drivers, RPC/ALPC, Zombie Processes, Object Types |
| Ctrl+Shift+O / P / D / H | Object Manager, Pool Tags, Disk, History |
| Ctrl+Shift+A / E / L / W / R | Autoruns, Devices, Event Log, WSL, Registry |
| Ctrl+W, Ctrl+F4 | Close the active tab |
| Ctrl+Shift+F4 | Reopen the tab closed last |
| Alt+Left, Alt+Right | Go back, go forward (after Go to) |
| Ctrl+Q | Command palette |
| Ctrl+Shift+Q | Search |
| Ctrl+Shift+N | Snapshots |
| Ctrl+T | Process tree / flat list |
| Ctrl+L | Lower pane |
| F5 | Refresh |
| Space | Pause or resume updates |
| Ctrl+F | Focus the filter box |
| Ctrl+Shift+F | Find Handle or DLL |
| Ctrl+C | Copy |
| Ctrl+Shift+C | Copy all rows |
| Ctrl+S | Export list |
| Ctrl+R | Run |
| Delete | Kill process / terminate thread / close handle |
| Alt+Enter | Properties |
| Escape | Clear the filter |
| Ctrl+F, F3, Ctrl+G | Find, Find Next and Go To in the Memory page's hex view |

## What needs elevation

Without elevation, WinSysLive still shows your own processes in full and the rest in part. These need it to run
elevated:

- Details of other users' and system processes (columns, threads' start addresses, handles, memory)
- Kernel object addresses in handle lists, and zombie processes held by other users' processes
- Network traffic per process and connection, Close Connection
- The RPC/ALPC, Pool Tags and Disk tabs
- Kernel module base addresses
- UEFI variables and Restart to Firmware
- RAM and Memory Lists
- Critical Process
- Run as System
- The Security event log
- Power requests and wake timers
- A .NET process's assemblies and garbage collections
- Enabling and disabling devices, and Scan for Hardware Changes
- Replace Task Manager and Run at Windows Startup (Elevated) (to change them)
