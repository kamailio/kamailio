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
BUILD_DIR ?= $(if $(filter Darwin,$(shell uname -s)),buildmac,build)
ifneq ($(origin build),undefined)
BUILD_DIR := $(build)
endif

# Prefer prefix over PREFIX when both are supplied.
CFG_PREFIX = $(if $(filter undefined,$(origin prefix)),$(PREFIX),$(prefix))
CFG_ARGS = $(if $(CFG_PREFIX),"-DCMAKE_INSTALL_PREFIX=$(CFG_PREFIX)") \
	$(if $(filter-out undefined,$(origin include_modules)),"-DINCLUDE_MODULES=$(include_modules)") \
	$(if $(filter-out undefined,$(origin exclude_modules)),"-DEXCLUDE_MODULES=$(exclude_modules)") \
	$(if $(filter-out undefined,$(origin verbose)),"-DVERBOSE=$(verbose)")

.PHONY: cfg
cfg:
	$(CMAKE) -S . -B "$(BUILD_DIR)" $(CFG_ARGS)

.PHONY: modules
modules: export REQUESTED_MODULE := $(strip $(modules))
modules:
	@set -e; \
		module=$$REQUESTED_MODULE; \
		if [ -n "$$module" ]; then \
			module=$${module#src/modules/}; \
			case "$$module" in ''|*[!A-Za-z0-9_-]*) \
				echo "invalid module name: $$module" >&2; exit 1;; \
			esac; \
			test -f "src/modules/$$module/CMakeLists.txt" || \
				{ echo "unknown module: $$module" >&2; exit 1; }; \
		fi; \
		if [ ! -f "$(BUILD_DIR)/CMakeCache.txt" ]; then $(MAKE) cfg; fi; \
		if [ -z "$$module" ]; then \
			$(CMAKE) --build "$(BUILD_DIR)" --target modules; \
		else \
			target_exists() { \
				printf '%s\n' "$$help_output" | awk -v target="$$module" \
					'($$1 == "..." && $$2 == target) || $$1 == (target ":") \
					{ found = 1 } END { exit !found }'; \
			}; \
			help_output=$$($(CMAKE) --build "$(BUILD_DIR)" --target help); \
			if ! target_exists; then \
				included=$$(sed -n 's/^INCLUDE_MODULES:STRING=//p' "$(BUILD_DIR)/CMakeCache.txt"); \
				excluded=$$(sed -n 's/^EXCLUDE_MODULES:STRING=//p' "$(BUILD_DIR)/CMakeCache.txt"); \
				case " $$included " in *" $$module "*) ;; \
					*) included="$${included:+$$included }$$module";; \
				esac; \
				new_excluded=; \
				for item in $$excluded; do \
					if [ "$$item" != "$$module" ]; then \
						new_excluded="$${new_excluded:+$$new_excluded }$$item"; \
					fi; \
				done; \
				$(MAKE) cfg "include_modules=$$included" "exclude_modules=$$new_excluded"; \
				help_output=$$($(CMAKE) --build "$(BUILD_DIR)" --target help); \
				target_exists || { echo "module target unavailable: $$module" >&2; exit 1; }; \
			fi; \
			$(CMAKE) --build "$(BUILD_DIR)" --target "$$module"; \
		fi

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

# Install a Debian systemd unit and default configuration for the CMake build.
.PHONY: install_systemd_debian install-systemd-debian
install_systemd_debian install-systemd-debian:
	@test -f "$(BUILD_DIR)/CMakeCache.txt" || \
		{ echo "configure $(BUILD_DIR) with CMake before installing systemd files" >&2; exit 1; }
	@test -f pkg/kamailio/deb/debian/kamailio.service \
		&& test -f pkg/kamailio/deb/debian/kamailio.default || \
		{ echo "Debian systemd templates not found" >&2; exit 1; }
	@test "$$(id -u)" -eq 0 || \
		{ echo "run make install-systemd-debian as root" >&2; exit 1; }
	@set -e; \
		$(GET_CMAKE_VAR); \
		name=$$(get_cmake_var MAIN_NAME); \
		cfgname=$$(get_cmake_var CFG_NAME); \
		sbindir=$$(get_cmake_var CMAKE_INSTALL_FULL_SBINDIR); \
		sysconfdir=$$(get_cmake_var CMAKE_INSTALL_FULL_SYSCONFDIR); \
		sed -e "s#Description=Kamailio#Description=$$name#g" \
			-e "s#User=kamailio#User=$$name#g" \
			-e "s#Group=kamailio#Group=$$name#g" \
			-e "s#RuntimeDirectory=kamailio#RuntimeDirectory=$$name#g" \
			-e "s#ExecStart=/usr/sbin/kamailio#ExecStart=$$sbindir/$$name#g" \
			-e "s#/run/kamailio/kamailio.pid#/run/$$name/$$name.pid#g" \
			-e "s#EnvironmentFile=-/etc/default/kamailio#EnvironmentFile=-/etc/default/$$name#g" \
			-e "s#CFGFILE=/etc/kamailio/kamailio.cfg#CFGFILE=$$sysconfdir/$$name/$$cfgname.cfg#g" \
			< pkg/kamailio/deb/debian/kamailio.service \
			> "/etc/systemd/system/$$name.service"; \
		sed -e 's/^#RUN_KAMAILIO=yes/RUN_KAMAILIO=yes/' \
			-e 's/^RUN_KAMAILIO=no/RUN_KAMAILIO=yes/' \
			< pkg/kamailio/deb/debian/kamailio.default \
			> "/etc/default/$$name"; \
		mkdir -p "/run/$$name" /etc/tmpfiles.d; \
		if ! id -u "$$name" >/dev/null 2>&1; then \
			adduser --quiet --system --group --disabled-password \
				--shell /bin/false --gecos "$$name" \
				--home "/run/$$name" "$$name"; \
		fi; \
		chown "$$name:$$name" "/run/$$name"; \
		printf 'D /run/%s 0700 %s %s -\n' "$$name" "$$name" "$$name" \
			> "/etc/tmpfiles.d/$$name.conf"; \
		printf 'To enable %s:\n  systemctl daemon-reload\n  systemctl enable %s\n' \
			"$$name" "$$name"

#
