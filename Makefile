#
# Root Makefile for Kamailio project
# - forward all commands to the Makefile in the src/ subfolder
#


# path to the source code folder
KSR_DIR ?= src/

# default target for makefile
.DEFAULT_GOAL := default

ifneq ($(wildcard modules),)
$(warning "old Kamailio modules directory found, you should clean that")
endif

# strip the src/ from the path to modules
SMODPARAM=
ifneq ($(modules),)
ifneq (,$(findstring src/,$(modules)))
smodules=$(subst src/,,$(modules))
SMODPARAM=modules=$(smodules)
endif
endif

MKTAGS?=ctags
EMACS_COMPAT=
ifneq ($(INSIDE_EMACS),)
EMACS_COMPAT=-e
endif

# default target
default:
	@echo "use cmake to compile"

# the install target
.PHONY: install
install:
	@echo "use cmake to install"

.PHONY: TAGS
.PHONY: tags
TAGS tags:
	$(MKTAGS) $(EMACS_COMPAT) --exclude="misc/*" --exclude="test/*" -R .

# clean everything generated - shortcut on maintainer-clean
.PHONY: clean
.PHONY: pure
clean pure distclean:
	@echo "removing temporary files and folders"
	@rm -f .*.swp tags TAGS
	@rm -rf build

# clean everything possibly generated
.PHONY: cleanall
.PHONY: pureall
cleanall pureall:
	@echo "removing all possible temporary files and folders"
	@rm -f .*.swp tags TAGS
	@rm -rf build
	@rm -rf buildlin
	@rm -rf buildmac

#
