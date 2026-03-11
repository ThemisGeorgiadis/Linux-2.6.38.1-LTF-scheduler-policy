# LTF Linux Kernel Scheduling Policy

Custom Linux kernel scheduling policy implementing a **deadline‑driven task selection algorithm**.

The project introduces a new scheduler policy:

```c
#define SCHED_LTF 6
```

and a new scheduling class implemented in:

```
kernel/sched/sched_ltf.c
```

The scheduler evaluates runnable tasks using a computed metric (`t_value`) derived from task timing and deadline information.

---

## Scheduler Hierarchy

The policy is inserted into the Linux scheduler class hierarchy as:

```
stop_sched_class
→ ltf_sched_class
→ rt_sched_class
→ fair_sched_class
→ idle_sched_class
```

This placement gives **SCHED_LTF higher priority than RT and CFS tasks**, allowing LTF processes to preempt them.

---

## Scheduling Model

Tasks running under **SCHED_LTF** provide timing metadata (via a syscall) that the scheduler uses to compute a scheduling metric `t_value`.

The scheduler:

- evaluates all runnable LTF tasks
- computes `t_value`
- selects the most eligible task
- avoids unnecessary rescheduling if the current task remains optimal

Tasks that exceed their deadline are marked for termination.

---

## Kernel Structures

### Task Entity

Each task contains an `LTF_entity` stored inside `task_struct`.

```c
struct LTF_entity {
    struct task_struct *proc;
    long time;
    int start_time_ms;
    int t_value;
    int temp_time;
    int should_be_killed;
    int dead_task_running;
    struct list_head entity;
};
```

This structure stores:

- pointer to the owning task
- timing and deadline information
- computed scheduling metric
- flags related to deadline violations
- linkage for the runqueue list

---

### LTF Runqueue

Each CPU runqueue maintains an `LTF_rq`.

```c
struct LTF_rq {
    struct task_struct *fastSwitchTask;
    struct rq *rq;
    struct list_head tasks;
    unsigned int task_count;
    unsigned int to_be_killed_present;
};
```

Responsibilities:

- store all runnable LTF tasks
- track the number of runnable tasks
- cache the best candidate task (`fastSwitchTask`)
- track tasks marked for termination

The runqueue is embedded inside the kernel runqueue:

```c
struct LTF_rq ltf;
```

inside `struct rq`.

---

## Scheduler Operations

The scheduling class implements the standard Linux scheduler hooks:

```
enqueue_task_ltf()
dequeue_task_ltf()
pick_next_task_ltf()
task_tick_ltf()
check_preempt_curr_ltf()
```

All scheduling logic is implemented in:

```
kernel/sched/sched_ltf.c
```

---

## Enqueue / Dequeue

Tasks enter or leave the scheduler through:

```
enqueue_task_ltf()
dequeue_task_ltf()
```

These functions:

- insert/remove tasks from the `tasks` linked list
- update `task_count`
- maintain runqueue state

---

## Scheduling Decision

The main scheduling decision occurs in:

```
pick_next_task_ltf()
```

Runnable tasks are evaluated and their `t_value` is computed.  
The best candidate is stored in:

```
fastSwitchTask
```

This cached result allows the scheduler to avoid recomputing the decision unnecessarily.

---

## Scheduler Tick

On every scheduler tick:

```
task_tick_ltf()
```

the scheduler:

1. recomputes task `t_value`
2. checks whether the current task is still optimal
3. triggers rescheduling if a better task exists

Rescheduling is triggered with:

```
resched_task(current)
```

---

## Preemption

When a new task enters the runqueue:

```
check_preempt_curr_ltf()
```

determines whether the new task should immediately preempt the currently running task.

---

## Deadline Violations

If a task:

- exceeds its deadline, or
- cannot complete before its deadline

it is marked using:

```
should_be_killed
```

Such tasks are terminated using **SIGKILL**.

To avoid wasting CPU time, these tasks are scheduled **only after all valid tasks have completed**.

---

## Using the Scheduler

A program can enable the scheduler using:

```c
struct sched_param param;

sched_setscheduler(getpid(), SCHED_LTF, &param);
```

After selecting the policy, the process must define its deadline:

```c
set_proc_info(seconds - deadline, milliseconds - est. runtime);
```

---

## Testing

Programs can be compiled normally:

```
gcc test.c -o test
```

Because `SCHED_LTF` has higher priority than `SCHED_FAIR`, running multiple test programs directly from a shell may prevent the shell from executing.

To address this, a **launcher program** was implemented that runs under `SCHED_LTF` and spawns test programs simultaneously.

```
./launcher
```

Scheduler behavior can be inspected using:

```
dmesg
```

---

## Files

```
kernel/sched/sched_ltf.c   # scheduler implementation
launcher.c                 # test launcher
test.c                     # example workload
```

---

## Purpose

This project explores:

- Linux kernel scheduler internals
- custom scheduling policy design
- runqueue management
- kernel task preemption mechanisms
