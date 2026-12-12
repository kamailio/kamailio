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

# Archive settings; use values from the configured CMake build.
TAR ?= tar
CMAKE ?= cmake
BUILD_DIR ?= build

GET_CMAKE_VAR = get_cmake_var() { \
	output=$$(varname="$$1" $(CMAKE) --build "$(BUILD_DIR)" \
		--target print-var 2>&1) || \
		{ printf '%s\n' "$$output" >&2; return 1; }; \
	printf '%s\n' "$$output" | awk -v marker="print-var:$$1" \
		'$$0 == marker { if (getline > 0) { value = $$0; found = 1 } } \
		 END { if (found) print value; else exit 1 }'; \
}

.PHONY: tar dist
dist: tar

tar:
	@test -f "$(BUILD_DIR)/CMakeCache.txt" || \
		{ echo "configure $(BUILD_DIR) with CMake before running make tar" >&2; exit 1; }
	@stage=$$(mktemp -d) || exit 1; \
		trap 'rm -rf "$$stage"' EXIT; \
		$(GET_CMAKE_VAR); \
		name=$$(get_cmake_var MAIN_NAME) || exit 1; \
		release=$$(get_cmake_var RELEASE) || exit 1; \
		COPYFILE_DISABLE=1; export COPYFILE_DISABLE; \
		$(TAR) -C .. \
			--exclude='$(notdir $(CURDIR))/test*' \
			--exclude='$(notdir $(CURDIR))/tmp*' \
			--exclude='$(notdir $(CURDIR))/build*' \
			--exclude='$(notdir $(CURDIR))/debian' \
			--exclude="$(notdir $(CURDIR))/$${name}_tls*" \
			--exclude='$(notdir $(CURDIR))/misc/obsolete' \
			--exclude='.git*' \
			--exclude='._*' \
			--exclude='tags' \
			--exclude='TAGS' \
			--exclude='librpath.lst' \
			--exclude='libiname.lst' \
			--exclude='makecfg.lst' \
			--exclude='config.mak' \
			--exclude='modules.lst' \
			--exclude='*.[do]' \
			--exclude='*.so' \
			--exclude='*.il' \
			--exclude="$(notdir $(CURDIR))/$$name" \
			--exclude="$(notdir $(CURDIR))/src/$$name" \
			--exclude='*.gz' \
			--exclude='*.bz2' \
			--exclude='*.tar' \
			--exclude='*.patch' \
			--exclude='.#*' \
			--exclude='*.swp' \
			--exclude='*.swo' \
			-cf "$$stage/source.tar" '$(notdir $(CURDIR))' && \
		$(TAR) -C "$$stage" -xf "$$stage/source.tar" && \
		rm "$$stage/source.tar" && \
		mv "$$stage/$(notdir $(CURDIR))" "$$stage/$$name-$$release" && \
		$(TAR) -C "$$stage" -zcf "$(CURDIR)/$${name}-$${release}_src.tar.gz" \
			"$$name-$$release"

# Binary archive from an already configured CMake build.
.PHONY: bin
bin:
	@test -f "$(BUILD_DIR)/CMakeCache.txt" || \
		{ echo "configure $(BUILD_DIR) with CMake before running make bin" >&2; exit 1; }
	@$(CMAKE) --build "$(BUILD_DIR)"
	@stage=$$(mktemp -d) || exit 1; \
		trap 'rm -rf "$$stage"' EXIT; \
		$(GET_CMAKE_VAR); \
		name=$$(get_cmake_var MAIN_NAME) || exit 1; \
		release=$$(get_cmake_var RELEASE) || exit 1; \
		os=$$(get_cmake_var CMAKE_SYSTEM_NAME) || exit 1; \
		arch=$$(get_cmake_var TARGET_ARCH) || exit 1; \
		DESTDIR="$$stage/install" $(CMAKE) --install "$(BUILD_DIR)" || exit 1; \
		COPYFILE_DISABLE=1; export COPYFILE_DISABLE; \
		$(TAR) -C "$$stage/install" --exclude='._*' -zcf "$$stage/bin.tar.gz" . && \
		mv "$$stage/bin.tar.gz" "$(CURDIR)/$${name}-$${release}_$${os}_$${arch}.tar.gz"

# Debian packages using the packaging files for sid.
DPKG_BUILDPACKAGE ?= dpkg-buildpackage
.PHONY: deb
deb:
	@test -d pkg/kamailio/deb/sid || \
		{ echo "Debian packaging files not found" >&2; exit 1; }
	@set -e; \
		if [ -e debian ] || [ -L debian ]; then \
			$(DPKG_BUILDPACKAGE) -rfakeroot -tc -uc -us; \
		else \
			ln -s pkg/kamailio/deb/sid debian; \
			trap 'rm -f debian' EXIT; \
			$(DPKG_BUILDPACKAGE) -rfakeroot -tc -uc -us; \
		fi

#
