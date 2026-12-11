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

# Source archive; keep the project and release in sync with CMakeLists.txt.
TAR ?= tar
CMAKE ?= cmake
BUILD_DIR ?= build

.PHONY: tar dist
dist: tar

tar:
	@name=$$(sed -n '/^project(/ { n; s/^[[:space:]]*\([^[:space:]]*\).*/\1/p; }' CMakeLists.txt); \
		version=$$(sed -n '/^project(/,/^)/s/^[[:space:]]*VERSION[[:space:]]*\([^[:space:]]*\).*/\1/p' CMakeLists.txt); \
		extra=$$(sed -n 's/^set(EXTRAVERSION[[:space:]]*"\([^"]*\)".*/\1/p' CMakeLists.txt); \
		test -n "$$name" && test -n "$$version" || \
			{ echo "could not read project name and version from CMakeLists.txt" >&2; exit 1; }; \
		release="$$version$$extra"; \
		stage=$$(mktemp -d) || exit 1; \
		trap 'rm -rf "$$stage"' EXIT; \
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
	@$(CMAKE) --build "$(BUILD_DIR)" || exit 1; \
		cache="$(BUILD_DIR)/CMakeCache.txt"; \
		name=$$(sed -n 's/^MAIN_NAME:[^=]*=//p' "$$cache"); \
		version=$$(sed -n '/^project(/,/^)/s/^[[:space:]]*VERSION[[:space:]]*\([^[:space:]]*\).*/\1/p' CMakeLists.txt); \
		extra=$$(sed -n 's/^set(EXTRAVERSION[[:space:]]*"\([^"]*\)".*/\1/p' CMakeLists.txt); \
		for system_file in "$(BUILD_DIR)"/CMakeFiles/*/CMakeSystem.cmake; do \
			test -f "$$system_file" && break; \
		done; \
		test -f "$$system_file" || \
			{ echo "CMake target system details not found in $(BUILD_DIR)" >&2; exit 1; }; \
		os=$$(sed -n 's/^set(CMAKE_SYSTEM_NAME "\([^"]*\)".*/\1/p' "$$system_file"); \
		processor=$$(sed -n 's/^set(CMAKE_SYSTEM_PROCESSOR "\([^"]*\)".*/\1/p' "$$system_file"); \
		test -n "$$name" && test -n "$$version" && test -n "$$os" && \
			test -n "$$processor" || \
			{ echo "could not read binary package details from CMake" >&2; exit 1; }; \
		case "$$processor" in \
			i386|i486|i586|i686) arch=i386 ;; \
			x86_64|amd64) arch=x86_64 ;; \
			arm64) arch=aarch64 ;; \
			armv8*|armv7*|arm) arch=arm ;; \
			armv6*) arch=arm6 ;; \
			ppc64le) arch=ppc64 ;; \
			*) arch=$$processor ;; \
		esac; \
		stage=$$(mktemp -d) || exit 1; \
		trap 'rm -rf "$$stage"' EXIT; \
		DESTDIR="$$stage/install" $(CMAKE) --install "$(BUILD_DIR)" || exit 1; \
		COPYFILE_DISABLE=1; export COPYFILE_DISABLE; \
		$(TAR) -C "$$stage/install" --exclude='._*' -zcf "$$stage/bin.tar.gz" . && \
		mv "$$stage/bin.tar.gz" \
			"$(CURDIR)/$${name}-$${version}$${extra}_$${os}_$${arch}.tar.gz"

#
