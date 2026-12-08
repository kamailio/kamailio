# Add a new module to Kamailio

This guide is for developers who submit a new Kamailio module, including first-time contributors who are new to the Kamailio internals. It adds the module-specific steps to [Contribute to Kamailio](CONTRIBUTING.md), whose rules still apply to every commit and pull request.

A module is a shared library in [src/modules/](../src/modules/) that Kamailio loads with `loadmodule` from its configuration file. If you are unsure whether your functionality needs a new module or fits an existing one, ask on the [sr-dev mailing list](https://lists.kamailio.org/mailman3/postorius/lists/sr-dev.lists.kamailio.org/) first.


## Create the module folder and source files

Copy an existing module and adapt it. [statsc](../src/modules/statsc/) is one compact example: it has no extra libraries and already has parameters, configuration functions, KEMI, init and destroy, CMake, Makefile and docbook. If the module wraps an external library, start from a module that already finds that kind of dependency.

1. Choose a name in lowercase, with `_` between words, that no existing module in [src/modules/](../src/modules/) uses yet. Use the established prefix if your module belongs to one of these types:
   - `db_` for a database driver, such as [db_mysql](../src/modules/db_mysql/)
   - `presence_` for a presence server extension, such as [presence_xml](../src/modules/presence_xml/)
   - `pua_` for a presence user agent (PUA) extension, such as [pua_dialoginfo](../src/modules/pua_dialoginfo/)
2. Create the folder `src/modules/<name>/`.
3. Name the main C file `<name>_mod.c` or `<name>.c`. Both forms exist in the tree.
4. Put `MODULE_VERSION` in the main C file. The macro in [src/core/sr_module.h](../src/core/sr_module.h) defines the module version and compile flags. The loader function `ksr_version_control()` in [src/core/sr_module.c](../src/core/sr_module.c) refuses a module without them.
5. Define `struct module_exports exports` in the main C file. The core reads the fields in the order of `struct module_exports` in [src/core/sr_module.h](../src/core/sr_module.h), so copy that order from an existing module.
6. If the module exports functions to the configuration file, export them through KEMI, the Kamailio Embedded Interface for script languages, as well. Existing modules register their KEMI functions with `sr_kemi_modules_add()`, declared in [src/core/kemi.h](../src/core/kemi.h), from `mod_register()`.
7. Put a copyright and license header at the top of every source file, following [Choose the license for new code](CONTRIBUTING.md#choose-the-license-for-new-code).

This excerpt from [src/modules/statsc/statsc_mod.c](../src/modules/statsc/statsc_mod.c) shows the two required parts:

```c
MODULE_VERSION

struct module_exports exports = {
	"statsc",        /* module name */
	DEFAULT_DLFLAGS, /* dlopen flags */
	cmds,            /* exported functions */
	params,          /* exported parameters */
	0,               /* exported rpc functions */
	0,               /* exported pseudo-variables */
	0,               /* response handling function */
	mod_init,        /* module init function */
	child_init,      /* per-child init function */
	mod_destroy      /* module destroy function */
};
```

## Add the module to the build

CMake builds only the modules of the selected module groups and the modules named in `INCLUDE_MODULES`, as [src/modules/CMakeLists.txt](../src/modules/CMakeLists.txt) defines. A `CMakeLists.txt` file alone therefore leaves the module out of the build.

1. Add a `CMakeLists.txt` file to the module folder and format it as described in [Format the code](CONTRIBUTING.md#format-the-code).
2. Add the module name to the matching `MOD_LIST_...` list in [cmake/groups.cmake](../cmake/groups.cmake). A new list also needs a `MODULE_GROUP_...` entry in the same file; copy how a similar module appears there.
3. While the Makefile build system exists, also add a `Makefile` to the module folder and add the module name to the matching list in [src/Makefile.groups](../src/Makefile.groups). The module `Makefile` includes [src/Makefile.defs](../src/Makefile.defs), sets `NAME=<name>.so` and includes [src/Makefile.modules](../src/Makefile.modules).

To build only your module with CMake, run from the repository root:

```sh
# from the repository root
cmake -S . -B build -DINCLUDE_MODULES="<name>"
cmake --build build --target <name>
```

## Document the module

Write the module documentation as docbook XML, the format that the build turns into the module `README.md`, in `src/modules/<name>/doc/`, following [Document new features](CONTRIBUTING.md#document-new-features):

1. Create `<name>.xml` as the main docbook file. It can include other files, either one `<name>_admin.xml` or separate files such as `<name>_params.xml` and `<name>_functions.xml`.
2. Document every module parameter, function and remote procedure call (RPC) command.
3. Create `doc/Makefile` with the three lines shown below.
4. Generate the `README.md` with the commands in [Document new features](CONTRIBUTING.md#document-new-features) and commit it once with the XML files.

The `doc/Makefile` of [src/modules/statsc/doc/](../src/modules/statsc/doc/) is a complete example:

```makefile
docs = statsc.xml

docbook_dir = ../../../../doc/docbook
include $(docbook_dir)/Makefile.module
```

The wiki page [Writing Docbook Files for Module Readme](https://www.kamailio.org/wikidocs/devel/module-docbook-readme/) describes the file names and section IDs.

## Submit the module

1. Put the new module in one commit, and start its first line with the module name, for example `<name>: new module for ...`. Leave credits out of the message, as [Write the message body](CONTRIBUTING.md#write-the-message-body) explains.
2. Test the module locally, then go through [Check your change before you open the pull request](CONTRIBUTING.md#check-your-change-before-you-open-the-pull-request).
3. Open the pull request and say in its description that it adds a new module and what the module does.

Maintainers can add the packaging entries, such as the files in [pkg/kamailio/deb/](../pkg/kamailio/deb/), when they merge the module.
