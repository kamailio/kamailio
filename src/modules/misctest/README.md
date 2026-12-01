# The misctest Module

**Authors**

- Andrei Pelinescu-Onciul, iptelorg GmbH, <andrei@iptel.org>

Copyright © 2010 iptelorg GmbH

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [Parameters](#parameters)
    - [`memory` (int)](#memory-int)
    - [`mem_check_content` (int)](#mem_check_content-int)
    - [`message` (int)](#message-int)
    - [`message_data` (str)](#message_data-str)
    - [`message_file` (str)](#message_file-str)
    - [`lock_threads_mode` (int)](#lock_threads_mode-int)
  - [Functions](#functions)
    - [`mt_mem_alloc(size)`](#mt_mem_allocsize)
    - [`mt_mem_free()`](#mt_mem_free)
    - [`mt_tcp_thread_exec(text)`](#mt_tcp_thread_exectext)
    - [`mt_lock_test(count)`](#mt_lock_testcount)
    - [`mt_lock_threads(nrthreads)`](#mt_lock_threadsnrthreads)
    - [`mt_unlock_threads(nrops)`](#mt_unlock_threadsnrops)
  - [RPC Commands](#rpc-commands)
    - [`mt.mem_alloc size [unit]`](#mtmem_alloc-size-unit)
    - [`mt.mem_free [size] [unit]`](#mtmem_free-size-unit)
    - [`mt.mem_used [unit]`](#mtmem_used-unit)
    - [`mt.mem_rnd_alloc min max total [unit]`](#mtmem_rnd_alloc-min-max-total-unit)
    - [`mt.mem_test_start min max total min_int max_int total_time [unit]`](#mtmem_test_start-min-max-total-min_int-max_int-total_time-unit)
    - [`mt.mem_test_stop id`](#mtmem_test_stop-id)
    - [`mt.mem_test_destroy id`](#mtmem_test_destroy-id)
    - [`mt.mem_test_destroy_all id`](#mtmem_test_destroy_all-id)
    - [`mt.mem_test_list [id] [unit]`](#mtmem_test_list-id-unit)
    - [`mt.lock_test [executions]`](#mtlock_test-executions)

## Admin Guide

### Overview

This is a debugging/test module. It implements functions (both script and rpcs) that can be used to stress the memory allocator or force memory leaks.

> [!WARNING]
> This module should never be used in a production environment.

### Parameters

#### `memory` (int)

Initialize for memory testing. Set it to 1 to prepare the memory testing.

Default: 0 (off).

**Example: Set `memory` in the config file**

```
...
modparam("misctest", "memory", 1)
...
```

#### `mem_check_content` (int)

When doing the tests, check also for the possibility of the memory being overwritten. When activated, the allocated memory will be filled with a special pattern, that will be checked on free.

Default: 0 (off).

It can be changed also at runtime, via the rpc interface.

**Example: Set `mem_check_content` in the config file**

```
...
modparam("misctest", "mem_check_content", 1)
...
```

**Example: Set `mem_check_content` at runtime via kamctl**

```
...
$ kamctl rpc cfg.seti misctest mem_check_content 1
...
```

#### `message` (int)

Initialize and perform message testing.

Default: 0 (off).

**Example: Set `message` in the config file**

```
...
modparam("misctest", "message", 1)
...
```

#### `message_data` (str)

Set SIP message data for testing.

Default: NULL (not set).

**Example: Set `message_data` in the config file**

```
...
modparam("misctest", "message_data", "...")
...
```

#### `message_file` (str)

Set path to file from where to read SIP message data for testing.

Default: NULL (not set).

**Example: Set `message_file` in the config file**

```
...
modparam("misctest", "message_file", "/tmp/sip-data.txt")
...
```

#### `lock_threads_mode` (int)

Initialize (1) or not (0) the internal lock for pthreads testing.

Default: 0 (no initialization).

**Example: Set `lock_threads_mode` in the config file**

```
...
modparam("misctest", "lock_threads_mode", 1)
...
```

### Functions

#### `mt_mem_alloc(size)`

Allocates size bytes.

> [!NOTE]
> This is a debugging function for simulating memory leaks or stressing the memory allocator. It should not be used in production setups

**Example: `men_alloc` usage**

```
...
mem_alloc(1048576); # 1MB
...
```

#### `mt_mem_free()`

Frees all the memory allocated with mem_alloc() up to this point.

> [!NOTE]
> This is a debugging function for simulating memory leaks or stressing the memory allocator. It should not be used in production setups

**Example: `mem_free` usage**

```
...
mem_free();
...
```

#### `mt_tcp_thread_exec(text)`

Print the text via the tcp main process threads.

> [!NOTE]
> This is a debugging function for simulating execution on tcp main process threads. It should not be used in production setups

**Example: `mt_tcp_thread_exec` usage**

```
...
mt_tcp_thread_exec("request $rm uri $ru");
...
```

#### `mt_lock_test(count)`

Lock and unlock the global lock count times.

> [!NOTE]
> This is a debugging function for simulating locking and unlocking of global lock. It should not be used in production setups

**Example: `mt_lock_test` usage**

```
...
mt_lock_test(100000000);
...
```

#### `mt_lock_threads(nrthreads)`

Creates a set of threads that try to use the internal lock (see also lock_threads_mode parameter).

> [!NOTE]
> This is a debugging function to do locking and unlocking of an internal global lock from threads. It should not be used in production setups.

**Example: `mt_lock_threads` usage**

```
...
mt_lock_threads("4");
...
```

#### `mt_unlock_threads(nrops)`

Unlock the internal global lock used by mt_lock_threads(). It is done nrops-times.

> [!NOTE]
> This is a debugging function to do locking and unlocking of an internal global lock from threads. It should not be used in production setups.

**Example: `mt_lock_threads` usage**

```
...
mt_unlock_threads("4");
...
```

### RPC Commands

#### `mt.mem_alloc size [unit]`

Allocates the specified number of bytes. `unit` is optional and can be one of:

- *b* - bytes
- *k* - KB
- *m* - MB
- *g* - GB

**Example: `mt.mem_alloc` usage**

```
 $ kamctl rpc mt.mem_alloc 10 k
```

#### `mt.mem_free [size] [unit]`

Frees at least `size` bytes from the memory allocated by other misctest functions (e.g. mt.mem_alloc).

`size` is optional. If missing, everything will be freed.

`unit` is optional and can be one of:

- *b* - bytes
- *k* - KB
- *m* - MB
- *g* - GB

**Example: `mt.mem_free` usage**

```
 $ kamctl rpc mt.mem_free 1 m
```

#### `mt.mem_used [unit]`

Returns/displays how many bytes are allocated. The default unit is bytes (for all the possible units see above).

`unit` is optional and can be one of:

- *b* - bytes
- *k* - KB
- *m* - MB
- *g* - GB

**Example: `mt.mem_used` usage**

```
 $ kamctl rpc mt.mem_used
9221460
```

#### `mt.mem_rnd_alloc min max total [unit]`

Allocates `total_size` memory, in pieces of random size between `min` .. `max` (inclusive). `unit` is optional and represents the unit for all the given sizes (see above).

**Example: `mt.mem_rnd_alloc` usage**

```
 $ kamctl rpc mt.mem_rnd_alloc 1 64 10240 k
```

#### `mt.mem_test_start min max total min_int max_int total_time [unit]`

Starts a malloc test that will take `total_time` to execute. Memory allocations will be performed at intervals randomly chosen between `min_int` and `max_int` (in ms). Each allocation will have a randomly chosen size between `min` and `max` `unit` bytes. After `total` `unit` bytes are allocated, everything is released/freed again and the allocations are restarted. All the times are expressed in milliseconds. `unit` is optional and represents the unit for all the given sizes (see above).

Several tests can be run in parallel.

Returns the test id.

**Example: `mt.mem_test_start` usage**

```
 $ kamctl rpc mt.mem_test_start 15 64 25000 128 1500 3600000 k
1
```

#### `mt.mem_test_stop id`

Stops the test identified by `id`.

**Example: `mt.mem_test_stop` usage**

```
 $ kamctl rpc mt.mem_test_stop 1
```

#### `mt.mem_test_destroy id`

Destroys the test identified by `id` (besides stopping it, it also frees all the data, including the statistics).

**Example: `mt.mem_test_destroy` usage**

```
 $ kamcmd mt.mem_test_destroy 1
```

#### `mt.mem_test_destroy_all id`

Destroys all the running or stopped tests.

**Example: `mt.mem_test_destroy_all` usage**

```
 $ kamcmd mt.mem_test_destroy_all
```

#### `mt.mem_test_list [id] [unit]`

Returns/displays data about the test identified by `id`, or if no `id` is specified, it lists all the tests (running or stopped).

`unit` is optional. The default is is bytes (for all the possible units see above).

**Example: `mt.mem_test_list` usage**

```
 $ kamcmd mt.mem_test_list
{
    ID           : 2
    run time (s) : 1471
    remaining (s): 2128
    allocations  : 1749
    errors       : 24
    overflows    : 2
    total alloc  : 69614530
    min          : 15360
    max          : 65536
    total        : 25600000
}
{
    ID           : 1
    run time (s) : 3600
    remaining (s): 0
    allocations  : 4268
    errors       : 640
    overflows    : 4
    total alloc  : 144220713
    min          : 15360
    max          : 65536
    total        : 29696000
}
```

#### `mt.lock_test [executions]`

The *mt.lock_test* RPC command performs a lock/unlock stress test using a global lock. It is primarily intended for debugging and performance testing of the locking subsystem.

*Usage:*

```
        kamctl rpc mt.lock_test [executions]
```

- *executions* (integer): Number of times to lock and unlock.

If the argument is provided, it must be a positive integer. If if the argument is not a positive integer, the command will return an error.

Example:

```
        kamctl rpc mt.lock_test 10000
```

This will perform 10,000 lock/unlock operations.
