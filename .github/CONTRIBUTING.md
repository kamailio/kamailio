# Contribute to Kamailio

*First, thank you for taking the time to contribute to Kamailio project!*

This guide is for everyone who changes Kamailio code or documentation or reports an issue. That includes first-time contributors, regular contributors and developers with commit access. If you add a new module, also follow [Add a new module to Kamailio](NEW_MODULE.md).

Kamailio is a community managed project with developers world wide, and every contribution to code or documentation is welcome.

The [Kamailio organization on GitHub](https://github.com/kamailio) hosts the source tree. The rules below keep the commit history and the ChangeLog consistent. Treat them as guidelines rather than strict rules, use your judgment, and propose changes to this file in a pull request.

## Find the steps for your change

| You want to | Read |
|---|---|
| fix a bug or make a small change in core, a library, a module or a tool | [Prepare your change](#prepare-your-change), [Write the commit message](#write-the-commit-message), [Open the pull request](#open-the-pull-request) |
| add a feature to an existing module or to core | the rows above, plus [Document new features](#document-new-features) |
| add a new module | the rows above, plus [Add a new module to Kamailio](NEW_MODULE.md) |
| change only documentation or example configs | [Document new features](#document-new-features), [Write the commit message](#write-the-commit-message) (`[skip ci]`) |
| report a bug or request a feature | [Report an issue](#report-an-issue) |
| push commits directly | [Commit with developer access](#commit-with-developer-access) |

## Prepare your change

### Split the work into pull requests and commits

Kamailio takes contributions as GitHub pull requests in the [kamailio/kamailio pull requests list](https://github.com/kamailio/kamailio/pulls).

1. Make the pull request against the `master` branch. Developers can backport the commits to stable branches later with `git cherry-pick -x`.
2. Make one pull request for each new feature. For example, a feature for the usrloc module and an unrelated feature for the auth module go in two pull requests.
3. Make one commit for each affected component. A pull request can, and sometimes should, contain more than one commit.
4. If you have several commits for the same component, for example fixes after a review, squash them into one commit for that component.
5. Try to make smaller commits when the overall result is expected to be a large changeset, especially when creating pull requests. They can be squashed at merge if that is considered better.

A component is one of the following:

| Component | Location |
|---|---|
| core | [src/core/](../src/core/) |
| internal library | [src/lib/](../src/lib/) |
| module | [src/modules/](../src/modules/) |
| tool | [utils/](../utils/) |
| example or main config | [etc/](../etc/) or [misc/examples/](../misc/examples/) |

Every commit message follows the format and content rules in [Write the commit message](#write-the-commit-message).

### Format the code

Format C code with clang-format, the C code formatter of the LLVM project, in version 18 and the [.clang-format](../.clang-format) file in the repository root. The `check-format` job in [workflows/pull_request.yml](workflows/pull_request.yml) checks the lines your pull request changes. Format the lines you change; leave the rest of a file as it is. Where a component does not follow `.clang-format` yet, match the style of that component.

Format changed `CMakeLists.txt` and `*.cmake` files with the cmake-format tool and the config file [cmake/cmake-format.py](../cmake/cmake-format.py). The script [scripts/check-cmake-format.sh](scripts/check-cmake-format.sh) checks these files.

Run both tools from the repository root, for example:

```sh
# from the repository root, with clang-format 18 installed: format only the C lines changed since master
git clang-format master
# from the repository root: format one CMake file in place
cmake-format -i --config-files=cmake/cmake-format.py src/modules/<name>/CMakeLists.txt
```

The repository also contains [.pre-commit-config.yaml](../.pre-commit-config.yaml). Its clang-format (v18) and cmake-format hooks use the same settings as the CI. The file also runs a few hooks that the CI skips. Use it as a convenience, because this guide and the CI define the rules.

### Document new features

Each new feature needs documentation where users look for it:

| You add | Document it in |
|---|---|
| a module parameter, function or RPC command | the module documentation |
| a pseudo-variable or transformation | the wiki: [pseudo-variables cookbook](https://www.kamailio.org/wikidocs/cookbooks/devel/pseudovariables/) or [transformations cookbook](https://www.kamailio.org/wikidocs/cookbooks/devel/transformations/) |
| a function exported to the configuration file | export it both as a native configuration function and as a [KEMI](https://www.kamailio.org/docs/tutorials/devel/kamailio-kemi-framework/) function |

Module documentation lives in docbook XML files. Docbook is the XML format that the build turns into each module's `README.md`. Follow these rules for the `README.md`:

1. Edit the XML files in `src/modules/<name>/doc/` and commit only those files.
2. Leave the module `README.md` file unchanged. A script on the Kamailio server regenerates the `README.md` files from the XML files every few hours.
3. A new module is the one exception: commit its first `README.md` once, together with the XML files.
4. To check the result locally, regenerate the `README.md`, then restore it before you commit (see the commands below).

The regeneration needs xsltproc and pandoc installed:

```sh
# from the repository root, with the Makefile build system
make modules-readme modules=src/modules/<name>
# from the repository root, with CMake, after configuring a build directory named build
cmake --build build --target <name>_readme
# from the repository root: restore the README.md of an existing module before committing
git checkout src/modules/<name>/README.md
```

The wiki page [Writing Docbook Files for Module Readme](https://www.kamailio.org/wikidocs/devel/module-docbook-readme/) describes the file names and section IDs.

### Choose the license for new code

Kamailio's main license is the GNU General Public License version 2 (GPLv2), see [COPYING](../COPYING). Each source file states its license and copyright at the top. Most of the code uses GPLv2 with the "any later version" clause, and some parts use the permissive BSD license.

| Your contribution | License |
|---|---|
| new code in the core or in the modules auth, corex, sl, tls or tm | BSD |
| new code under the GPL | GPL with the GPL-OpenSSL linking exception |
| changes to an existing component released under BSD | BSD |

## Write the commit message

### Use the commit message format

Follow the GIT convention:

1. Start with one short line, preferably under 50 characters, that summarizes the changes. This guide calls it the first line of the commit message.
2. Leave one empty line.
3. Write a more detailed description, the commit message content.

### Write the first line

Treat the first line like the subject of an email. Kamailio uses it as the subject of the generated commit emails and when it generates the [ChangeLog](../ChangeLog), for example with `git log --pretty=oneline`.

Write meaningful text about what the commit does. A bare reference to a bug tracker or pull request item is not enough.

Always start with the prefix of the component (subsystem) that the commit modifies, followed by a colon. The script [scripts/check-commit.sh](scripts/check-commit.sh) rejects commits without a known prefix. Examples:

| Prefix | First line |
|---|---|
| `core` | `core: more fixup helper functions` |
| `core` | `core: tcp - support for haproxy protocol` |
| `core` | `core: mem - added faster malloc` |
| `modname` | `modname: support for foo rfc extension` |
| `usrloc` | `usrloc: support for gruu rfc extension` |
| `lib` | `lib: srutils - critical bug fix for abc case` |
| `etc` | `etc: kamailio.cfg - added core reply route block` |
| `misc` | `misc: examples/kemi lua - added debug callback function` |
| `kamctl` | `kamctl: added support for management of module xyz` |

Slightly different formats are acceptable, such as `etc/kamailio.cfg: ...` instead of `etc: kamailio.cfg - ...`, or `modules/usrloc: ...` instead of `usrloc: ...`. The first line has to name the component that the commit changes.

You can add a CI flag at the end of the first line. The only flag at the moment is `[skip ci]`, which skips the CI builds for source code. Add it when you update documentation, example configs or other utilities:

```text
msilo: docs - updated example for m_dump() function [skip ci]
```

### Write the message body

Describe the changes that the commit makes. Other details, such as how to reproduce a problem, a backtrace or the Session Initiation Protocol (SIP) packets, belong in the pull request comments. A full commit message looks like this:

```text
core: added latency_limit_cfg global parameter

- print execution time for configuration script only if it exceeds this value
- default is 0 - print always (behaviour so far)
- it is printed to latency_cfg_log level
```

Follow these rules for the body:

- Keep the message technical:
  - without emoticons or personal statements. For example, leave out that John Smith requested the feature, and especially that he owes you a beer now.
- Credits can be given:
  - as a short statement that names the person or entity
  - but a commit that introduces a new module carries no credits. The copyright holder appears in the `README.md` and in the copyright header of each file instead.
- Reference bug tracker items or pull requests in the body, never in the first line, as `GH #XYZ` with the issue number.
- For fixes reported by a static analyzer or another tool, describe what you fixed or changed. You can name a well known tool in the body, after the technical details.
- Reference only public resources. Leave out private links and the IDs of non-public analyzer reports.
- When you fix an issue from an old commit, reference that commit by its hash. Leave out the name of its developer, including your own.

A reference to an issue in the body:

```text
dialplan: basic safety for concurrent rpc reload

- reported by GH #1874
```

First lines that **_break the rules_** above:

```text
...: fix for whatever-tool reports
...: fix for whatever-tool report #1234
...: fix for http://private-tracker.lab/1234
```

### AI-Assisted Commits

Do not add references to the AI agent name or sessions. Do not include fields like:

- `Co-Authored-By`
- `Claude-Session`

Declare AI involvement in the [pull request template](PULL_REQUEST_TEMPLATE.md) instead.

### Commit Message Examples

A change to the usrloc module:

```text
usrloc: fixed name conflict

- destroy_avps() renamed to reg_destroy_avps() to avoid conflicts
  with the usr_avp.h version
```

A change to the core:

```text
core: loadpath can now use a list of directories

- loadpath can use a list of directories separated by ':',
  e.g.: loadpath "modules:modules_s:modules_k".
  First match wins (e.g. for loadmodule "textops" if
  modules/textops.so or modules/textops/textops.so exists, it will
  be loaded and the search will stop).
```

A change to the `etc/kamailio.cfg` file:

```text
etc: kamailio.cfg - set load_backends to 1 for permissions module

- the config uses only address table
```

### Read more about commit messages

- [Creating good commit messages in the Git user manual](https://git-scm.com/docs/user-manual#creating-good-commit-messages)

## Open the pull request

### Check your change before you open the pull request

The [pull request template](PULL_REQUEST_TEMPLATE.md) repeats the main checks as check boxes.

### Fix a failed automatic check

GitHub Actions run these jobs on each pull request to `master`. When a job fails, fix the commits and force-push them to the same branch.

| Job | What it checks | How to fix it |
|---|---|---|
| `check-format` | changed C lines against clang-format 18 and `.clang-format` | run `git clang-format master` from the repository root |
| `check-cmake-format` | changed `CMakeLists.txt` and `*.cmake` files against `cmake/cmake-format.py` | run `cmake-format -i` as shown in [Format the code](#format-the-code) |
| `check-commit` | the first-line prefix and AI trailer lines | edit the messages with `git rebase -i` or `git commit --amend` |
| `build` | the build with gcc and clang on Debian trixie | fix the compile errors |

The `build` job runs [.github/scripts/deb_build.sh](../.github/scripts/deb_build.sh), which builds the Debian package from [pkg/kamailio/deb/](../pkg/kamailio/deb/). Other workflows in [workflows/](workflows/), such as [cmake_build.yml](workflows/cmake_build.yml) and cifuzz, also run on pull requests. They are not part of the checks table above.

### Keep the pull request active

Kamailio is an open source collaborative project, and volunteers spend their time and resources on it. To be fair to them, submitters have to stay engaged after they report an issue or open a pull request.

To reduce the workload on volunteer contributors, GitHub Actions handle several project tasks, such as the builds and format checks above. The workflow [workflows/issue_management.yml](workflows/issue_management.yml) also watches open issues and pull requests:

1. After 6 weeks without activity, it labels the issue or pull request `stale`.
2. After two more weeks without activity, it labels the item `expired` and closes it.

A registered developer can remove the labels and reopen a closed item. Other contributors write a comment that contains `/notstale` to remove the `stale` label, or `/notexpired` to reopen a closed item.

## Report an issue

Use GitHub issues for bugs in the code and for feature requests. Fill in the [bug report template](ISSUE_TEMPLATE/bug_report.md) or the [feature request template](ISSUE_TEMPLATE/feature_request.md). Those templates list what to include. Ask questions about using or configuring Kamailio on the [sr-users mailing list](https://lists.kamailio.org/mailman3/postorius/lists/sr-users.lists.kamailio.org/). Report security issues as described in [SECURITY.md](../SECURITY.md).

Replace sensitive information before you post it. For example, replace passwords in modparams with `xyz`, and replace each IP address with a token such as `a.b.c.d` or `f.g.h.j`. The stale and expired rules in [Keep the pull request active](#keep-the-pull-request-active) apply to issues too.

## Commit with developer access

Kamailio grants developer access (commit rights) to people who contribute relevant components, such as modules, or who contribute consistently over a long time.

1. Create an account on [GitHub](https://github.com). Your GitHub username is your `developerid`.
2. Push commits to your own components directly, or open a pull request when you want others to review them.
3. Prefer pull requests for commits to other components, so that the main developer of that component and the other developers can review them.
4. Prefix your personal branches in the Kamailio repository with `developerid/`, for example `alice/new-feature`. Names such as `new-feature` or `alice-new-feature` lack the required prefix.

All the rules in [Prepare your change](#prepare-your-change) and [Write the commit message](#write-the-commit-message) still apply after you get developer access.

## Ask for help

Ask other developers on the [sr-dev mailing list](https://lists.kamailio.org/mailman3/postorius/lists/sr-dev.lists.kamailio.org/) (sr-dev [at] lists.kamailio.org) about anything in this guide or about developing Kamailio.
