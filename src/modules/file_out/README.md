# file_out Module

**Authors**

- Xenofon Karamanos, GILAWA Ltd, <xk@gilawa.com>, [https://gilawa.com/](http://www.gilawa.com)

Copyright © 2024 GILAWA Ltd

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [Dependencies](#dependencies)
    - [Kamailio Modules](#kamailio-modules)
    - [External Libraries or Applications](#external-libraries-or-applications)
  - [Parameters](#parameters)
    - [`base_folder` (string)](#base_folder-string)
    - [`file` (string)](#file-string)
    - [`worker_usleep` (int)](#worker_usleep-int)
  - [Functions](#functions)
    - [`file_out(filename, string)`](#file_outfilename-string)
  - [Exported pseudo-variables](#exported-pseudo-variables)

## Admin Guide

### Overview

This is a small module to support fast streaming output to files and process these changes depending on an interval. It implements only one function that streams a chunk of text to the current output file handle.

The module can be used to define up to 10 logical outputs. For each output, one or more writer workers can be configured; in multi-worker mode, each worker writes to its own file. Each logical output can be configured to have a different name and extension. The processed string can contain pseudo-variables. The module will replace the pseudo-variables with the actual values. The module will also rotate the log files at a specified interval. The interval is specified in seconds.

Each configured logical output can run with one or more dedicated writer workers. Every worker owns its own queue and file handle, so writes are distributed across per-worker files while preserving the same `file_out(filename, string)` API.

### Dependencies

#### Kamailio Modules

The following modules must be loaded before this module:

- *none*.

#### External Libraries or Applications

The following libraries or applications must be installed before running Kamailio with this module loaded:

- *none*.

### Parameters

#### `base_folder` (string)

Absolute path to the folder where log files should be saved.

*Default value is “/var/log/kamailio/file_out”.*

**Example: Set `base_folder` parameter**

```
...
modparam("file_out", "base_folder", "/tmp/file_out") # trailing slash will be added.
...
```

#### `file` (string)

The definition of a file and its properties. The value of the parameter may have the following format:

- "name=accounting;extension=.out;interval=20;prefix=accounting:;interval_range=20;workers=2"

*The parameter can be set multiple times to define more files in same configuration file.*

- name (Required) - the name of the file

  *No default value. This parameter is required.*

- extension (Optional) - the extension of the file

  *Default value is “.out”.*

- interval (Optional) - the interval in seconds of the file rotation

  *Default value is “600” (10min).*

- prefix (Optional) - the prefix for log messages

  *Default value is “""” (empty string).*

- interval_range (Optional) - range percentage for rotation interval

  *Default value is “0” (no change). Allowed range is “0..100”.*

- workers (Optional) - number of writer workers for this file

  *Default value is “1”. Allowed range is “1..16”.*

Flow summary: each call to `file_out()` resolves the configured file, selects one worker queue randomly for that file, enqueues the message, and that dedicated worker process flushes to its own output file. Rotation is checked per worker, using that worker's own effective interval \[(100 - interval_range)%\*interval..interval\].

**Example: Set `file` parameter**

```
...
modparam("file_out", "file", "name=missed_calls;interval=30;extension=.json;workers=3;interval_range=10")
modparam("file_out", "file", "name=accounting;extension=.txt;workers=1")
...
```

#### `worker_usleep` (int)

The time in microseconds which worker will sleep for until next iteration.

*Default value is “10000” (10 ms).*

**Example: Set `worker_usleep` parameter**

```
...
modparam("file_out", "worker_usleep", 1000)
...
```

### Functions

#### `file_out(filename, string)`

This function is used to write a string to a file. The file is determined by the filename parameter. The string parameter is the string to be written to the file. Filename is the name of the file defined in the configuration file as name=filename.

**Example: `file_out` usage**

```
...
modparam("file_out", "file", "name=accounting;interval=200")
modparam("file_out", "file", "name=missed_calls;extension=.json;interval=300")

request_route {
    file_out("accounting", "Writing to accounting.out file $rm from $fu");
    file_out("missed_calls", "Writing to missed_calls.out file $rm from $fu");
}
...
```

### Exported pseudo-variables

- *none*.
