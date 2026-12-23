# Makefile to help building packages

TOP_DIR := ../..
# CMake build directory, relative to TOP_DIR; required by "make tar"
BUILD_DIR ?= build
CMAKE ?= cmake

PROJECT_VERSION := ${shell sed -n -e '/^project(/,/)/s/^[[:space:]]*VERSION[[:space:]]*//p' $(TOP_DIR)/CMakeLists.txt}
EXTRAVERSION := ${shell sed -n -e 's/^set(EXTRAVERSION "\(.*\)")/\1/p' $(TOP_DIR)/CMakeLists.txt}
RELEASE ?= $(PROJECT_VERSION)$(EXTRAVERSION)

RPMBUILD_TOP := /tmp/kamailio_rpmbuild
RPM_VER = ${shell echo "$(RELEASE)" | sed -e "s/-dev[0-9]//" -e "s/-rc[0-9]//" -e "s/-pre[0-9]//"}
RPM_REL = ${shell echo "$(RELEASE)." | grep -o -P "dev[0-9]\." }
DIST_ARCHIVE = ${shell echo "kamailio-$(RPM_VER)_src.tar.gz"}
APK_VERSION = ${shell echo "$(RELEASE)" | grep -o "^[0-9.]*"}
RPMBUILD_OPT= --define "_topdir $(RPMBUILD_TOP)"
GIT_TAG = ${shell git rev-parse HEAD 2> /dev/null}

# configure the CMake build directory when it does not exist yet
$(TOP_DIR)/$(BUILD_DIR)/CMakeCache.txt:
	$(CMAKE) -S $(TOP_DIR) -B $(TOP_DIR)/$(BUILD_DIR)

# generate the tarball with source tree
.PHONY: tar
tar: $(TOP_DIR)/$(BUILD_DIR)/CMakeCache.txt
	rm -f $(TOP_DIR)/kamailio*_src.tar.gz
	$(MAKE) -C $(TOP_DIR) tar BUILD_DIR=$(BUILD_DIR)

# build alpine apk packages
.PHONY: apk
apk:
	echo Building alpine packages using commit ${GIT_TAG}
	sed -e "s/^_gitcommit=.*/_gitcommit=${GIT_TAG}/" \
	    -e "s/^pkgver=.*/pkgver=${APK_VERSION}/" \
	    -i alpine/APKBUILD
	abuild -C alpine git_archive
	abuild -C alpine checksum
	@echo \"abuild\" cannot be started from Makefile please start manually \"abuild -C alpine -r\"

# build source rpm package
.PHONY: src.rpm
src.rpm: tar
	mkdir -p ${RPMBUILD_TOP}/SOURCES
	mv $(TOP_DIR)/kamailio-$(RELEASE)_src.tar.gz ${RPMBUILD_TOP}/SOURCES/${DIST_ARCHIVE}
	sed -e 's/%define ver .*/%define ver ${RPM_VER}/' \
            -e 's/%define rel .*/%define rel ${RPM_REL}0%{dist}/' \
            -e 's/setup -n %{name}-%{ver}/setup -n kamailio-$(RELEASE)/' \
            -i obs/kamailio.spec
	rpmbuild ${RPMBUILD_OPT} -bs obs/kamailio.spec
	mv ${RPMBUILD_TOP}/SRPMS/kamailio-${RPM_VER}*.src.rpm $(TOP_DIR)
	rm -Rf ${RPMBUILD_TOP}

# build rpm packages
.PHONY: rpm
rpm: src.rpm
	mock $(TOP_DIR)/kamailio-$(RPM_VER)-*.src.rpm

# build debian packages
.PHONY: deb
deb:
	$(MAKE) -C $(TOP_DIR) deb
