#++
#	FACILITY: A yet another network 2 serial gateway
#
#	AUTHOR: StarLet Squad and Ruslan R. Laishev (AKA: BadAss sysman)
#
#	CREATION DATE: 27-NOV-2025
#
#	USAGE (see README.md for the whole installation sequence):
#		$ mkdir ./build && cd ./build
#		$ cmake ../ -DCMAKE_BUILD_TYPE=Release
#		$ make -s
#		$ sudo make install
#		$ sudo make uninstall
#	The packages (see the end of this file; they need the prefix /usr):
#		$ cmake ../ -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr -DN2S_SYSTEMD_UNIT=ON
#		$ make -s && cpack -G DEB && cpack -G RPM
#
#	MODIFICATION HISTORY:
#
#	07-DEC-2026	RRL	X.00-08ECO02: the package version is 0.8.2 (REV 00.08.02 of src/main.c): the speed of
#				<chars> is checked by $ISINRANGE() (TheWorks 49-126), "**...**" of the User Guide PDFs
#				is bold (TheWorks 49-127).
#
#	06-DEC-2026	RRL	X.00-08ECO01: the DEB and RPM packages by CPack (cpack -G DEB, cpack -G RPM; the
#				prefix /usr, the settings in /etc/net2serial, cmake/deb/, cmake/rpm/), the systemd unit
#				contrib/net2serial.service.in (N2S_SYSTEMD_UNIT, installed disabled); the OpenWrt feed
#				is openwrt/; the Debian changelog and copyright go to the docs. No code change.
#				The licence is Apache-2.0 (LICENSE, NOTICE). libatomic (MIPS32) is a dependency
#				of the .deb, .rpm and OpenWrt packages.
#
#	04-DEC-2026	CLD	X.00-08ECO01: the package version is 0.8.1 (REV 00.08.01 of src/main.c): <takeover> of a
#				listener is 0 by default.
#
#	04-DEC-2026	CLD	X.00-08: the control channel - src/ctl.c (N2S-CTL) and src/ctlproto.h (the
#				AVProto TLV protocol) in the gateway; the control utility n2s-ctl (src/n2s_ctl.c,
#				it shares the message catalogue) is built and installed next to the gateway, its
#				man page docs/n2s-ctl.8 goes to share/man/man8 (gzip-ed at the configure time when
#				gzip is there, as it is otherwise). libatomic is linked when the 64 bits __atomic_*()
#				of the octet counters need it (a 32 bits MIPS, ARMv5). The build type Tsan
#				(-fsanitize=thread -O1). The CTest test n2s_ctl_str (s_str() of n2s-ctl keeps its NUL
#				inside the buffer), -DN2S_TESTS=OFF skips it.
#				The configuration files are installed with the DESTDIR once: file (INSTALL) adds it
#				by itself (was <DESTDIR>/<DESTDIR>/... - from the review of 04-DEC-2026).
#
#	04-DEC-2026	CLD	X.00-07: yaLIBCFG (find_package(yaLIBCFG 1.4 CONFIG), a static library of the
#				StarLet family) reads the settings file instead of libconfig: pkg-config, the
#				libconfig include and library directories are gone. StarLet 1.9.11 at least,
#				found BEFORE yaLIBCFG (its find_dependency(StarLet) would take an older StarLet
#				first in CMAKE_PREFIX_PATH): <chars> and <bind> are parsed by its $SCAN_FAO.
#				The package has a version: project(... VERSION) is taken from __REV__ of
#				src/main.c (REV 00.07.00 -> VERSION 0.7.0), as mbus-gw-t2r does.
#
#	25-AUG-2026	RRL	X.00-06: The musl C library builds are supported: added the toolchain file
#				cmake/musl.cmake (the kernel headers are appended by -idirafter, so the
#				musl ones always win); the library directory reported by pkg-config is
#				given to the linker explicitly - a libconfig installed to a non-standard
#				prefix was not found at the link time.
#
#	25-AUG-2026	RRL	X.00-05ECO02: README is delivered in two languages (README.md +
#				README_RU.md), both are installed with the docs.
#
#	25-AUG-2026	RRL	X.00-05: Diagnostic options are ON for any build type (the -w of the
#				release build was hiding 35 real warnings), added the ASAN build type,
#				removed the -pg from the debug build (an option, not a definition, and
#				without the matching link flag it gives no profile anyway);
#				fixed CMAKE_HOST_SYSTEM_PROCESSOR -> CMAKE_SYSTEM_PROCESSOR (cross-building);
#				fixed the order of cmake_minimum_required()/project();
#				the undefined ${LIBCONFIG_DIR} is replaced by the pkg-config results;
#				the StarLet set is consumed as an installed find_package(StarLet) package
#				instead of the 3rdparty/ submodule;
#				added the <install> and <uninstall> targets.
#
#--

cmake_minimum_required (VERSION 3.10)
cmake_policy(SET CMP0048 NEW)

include(CMakePrintHelpers)
include(CheckSymbolExists)



#
#   The package version is taken from __REV__ of the head module (src/main.c): the IDENT/REV
#   pair is the single source of the revision, X.00-08ECO02 -> REV 00.08.02 -> VERSION 0.8.2.
#
file (STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/src/main.c" N2S_REV_LINE REGEX "^#define[ \t]+__REV__[ \t]+\"[0-9.]+\"")
string (REGEX REPLACE ".*\"([0-9]+)\.([0-9]+)\.([0-9]+)\".*" "\\1;\\2;\\3" N2S_REV_LIST "${N2S_REV_LINE}")
list (LENGTH N2S_REV_LIST N2S_REV_N)
if (NOT N2S_REV_N EQUAL 3)
	message (FATAL_ERROR "Cannot get __REV__ from src/main.c: <${N2S_REV_LINE}>")
endif ()
list (GET N2S_REV_LIST 0 N2S_REV_MAJOR)
list (GET N2S_REV_LIST 1 N2S_REV_MINOR)
list (GET N2S_REV_LIST 2 N2S_REV_ECO)
math (EXPR N2S_REV_MAJOR "${N2S_REV_MAJOR}")				# "00" -> "0"
math (EXPR N2S_REV_MINOR "${N2S_REV_MINOR}")
math (EXPR N2S_REV_ECO "${N2S_REV_ECO}")

project(net2serial VERSION ${N2S_REV_MAJOR}.${N2S_REV_MINOR}.${N2S_REV_ECO} LANGUAGES C)
message (STATUS "net2serial package version: ${PROJECT_VERSION}")

include(GNUInstallDirs)							# Must follow project(): needs the compiler info
set ( CMAKE_VERBOSE_MAKEFILE ON )
set ( CMAKE_COLOR_MAKEFILE   ON )

#
#   StarLet first: yaLIBCFG finds it too (find_dependency(StarLet)), and the first one found makes the
#   imported target StarLet::starlet - an older StarLet earlier in CMAKE_PREFIX_PATH would win otherwise.
#
find_package(StarLet 1.9.11 REQUIRED)					# The installed UTILITY$ROUTINES package,
									# see README.md how to install it; 1.9.11 at
									# least: <chars> and <bind> are parsed by its
									# $SCAN_FAO (1.9.1+), the message records
									# are initialized by the field names
message (STATUS "StarLet: ${StarLet_VERSION} from ${StarLet_DIR}")

#
#   yaLIBCFG - the settings file (the libconfig syntax, a schema, the positional diagnostics): a
#   static library of the StarLet family, found as StarLet is (CMAKE_PREFIX_PATH); see README.md.
#
find_package(yaLIBCFG 1.4 REQUIRED CONFIG)				# X.01-04: CFG$M_FALLBACK, cfg$diagcount()
message (STATUS "yaLIBCFG: ${yaLIBCFG_VERSION} from ${yaLIBCFG_DIR}")

set ( N2S_TARGET        "net2serial" )

add_definitions( -D__ARCH__NAME__="${CMAKE_SYSTEM_PROCESSOR}" )		# NOT ..._HOST_..., see cross-building
add_definitions( -D_REENTRANT=1 )
cmake_print_variables(CMAKE_CURRENT_SOURCE_DIR)


add_compile_options(							# Diagnostic is ON for any build type
	-Wall -Wextra -Wformat=2
	-Werror=format
	-Werror=return-type
	-Werror=implicit-function-declaration
	-Wno-unused-parameter
	-Wno-missing-braces						# The StarLet's $ASCINI/OPTS_NULL macro style
)

string(TOLOWER "${CMAKE_BUILD_TYPE}" build_type)			# Additional definitons for DEBUG builds
if (build_type STREQUAL debug)
	add_definitions( -D_DEBUG=1 -D__TRACE__=1 )
	add_compile_options( -g3 -O0 -fno-omit-frame-pointer )
endif()

#
#   An additional build type with the run-time checking of memory access and UB:
#	$ cmake ../ -DCMAKE_BUILD_TYPE=Asan
#
if (build_type STREQUAL asan)
	add_definitions( -D_DEBUG=1 -D__TRACE__=1 )
	add_compile_options( -g3 -O1 -fsanitize=address,undefined -fno-omit-frame-pointer )
	add_link_options( -fsanitize=address,undefined )
endif()

#
#   The data race checking build type (the threads of the sessions, the dispatcher, the control channel):
#	$ cmake ../ -DCMAKE_BUILD_TYPE=Tsan
#
if (build_type STREQUAL tsan)
	add_definitions( -D_DEBUG=1 -D__TRACE__=1 )
	add_compile_options( -g3 -O1 -fsanitize=thread -fno-omit-frame-pointer )
	add_link_options( -fsanitize=thread )
endif()

#
#   The octet counters of a session are 64 bits wide and are read by the control channel by __atomic_load_n():
#   a 32 bits CPU without the 64 bits atomic instructions (MIPS32, ARMv5) gets them from libatomic.
#
include(CheckCSourceCompiles)
set (l_atomic_src "#include <stdint.h>\nuint64_t g_v;\nint main(void) { __atomic_store_n(&g_v, __atomic_load_n(&g_v, __ATOMIC_RELAXED) + 1, __ATOMIC_RELAXED); return (int) g_v; }\n")
check_c_source_compiles ("${l_atomic_src}" N2S_ATOMIC64_INLINE)
set (N2S_ATOMIC_LIB "")
if (NOT N2S_ATOMIC64_INLINE)
	set (CMAKE_REQUIRED_LIBRARIES atomic)
	check_c_source_compiles ("${l_atomic_src}" N2S_ATOMIC64_LIBATOMIC)
	unset (CMAKE_REQUIRED_LIBRARIES)
	if (NOT N2S_ATOMIC64_LIBATOMIC)
		message (FATAL_ERROR "The 64 bits __atomic_*() builtins are not available, not even with libatomic")
	endif ()
	set (N2S_ATOMIC_LIB atomic)
endif ()


check_symbol_exists(TIOCSRS485 sys/ioctl.h HAVE_TIOCRS485)
if(HAVE_TIOCRS485)
    add_definitions(-DHAVE_TIOCRS485)
endif()


include_directories (
	src/
)

set ( N2S_SOURCES						# Network to Serial gateway
	src/defs.h
	src/msgs.h
	src/net.c
	src/tty.c
	src/ctl.c
	src/ctlproto.h
	src/main.c
)


add_executable ( ${N2S_TARGET} ${N2S_SOURCES})
target_link_libraries( ${N2S_TARGET} yaLIBCFG::yalibcfg StarLet::starlet pthread rt ${N2S_ATOMIC_LIB})

#
#   n2s-ctl - the monitoring and control utility: talks to the gateway over its local control socket
#   (see src/ctl.c, the protocol - src/ctlproto.h); it shares the message catalogue (src/msgs.h) with
#   the gateway.
#
set ( N2S_CTL_TARGET    "n2s-ctl" )

add_executable ( ${N2S_CTL_TARGET} src/n2s_ctl.c src/msgs.h src/defs.h src/ctlproto.h)
target_link_libraries( ${N2S_CTL_TARGET} StarLet::starlet pthread)


#------------------------------------------------------------------------------------------------------
#	The test of s_str() of n2s-ctl (CTest, not installed): it includes src/n2s_ctl.c with main() renamed,
#	so the static routine is tested as it is. -DN2S_TESTS=OFF skips it, so does a tree without tests/.
#
option (N2S_TESTS "Build the CTest tests" ON)

if (N2S_TESTS AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/n2s_ctl_str_test.c")
	enable_testing ()

	add_executable (n2s_ctl_str_test tests/n2s_ctl_str_test.c)
	target_link_libraries (n2s_ctl_str_test StarLet::starlet pthread)
	add_test (NAME n2s_ctl_str COMMAND n2s_ctl_str_test)
endif ()


#------------------------------------------------------------------------------------------------------
#	Installation:	sbin/net2serial, sbin/n2s-ctl
#			etc/net2serial/*.conf	- the existing configuration files are never overwritten
#			share/doc/net2serial/	- README, BLOCKNOTE, the User Guides, the reference configs
#			share/man/man8/n2s-ctl.8
#
set (N2S_CONFDIR "${CMAKE_INSTALL_FULL_SYSCONFDIR}/net2serial")

#	The systemd unit with the paths of this prefix (the binaries, the settings file, the docs)
configure_file (contrib/net2serial.service.in ${CMAKE_CURRENT_BINARY_DIR}/net2serial.service @ONLY)

install (TARGETS ${N2S_TARGET} ${N2S_CTL_TARGET}
	RUNTIME DESTINATION ${CMAKE_INSTALL_SBINDIR}
)

install (FILES cmake/deb/copyright DESTINATION ${CMAKE_INSTALL_DOCDIR})

find_program (N2S_GZIP gzip)
set_property (DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/docs/n2s-ctl.8")
set_property (DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/cmake/deb/changelog.Debian")
if (N2S_GZIP)
	execute_process (COMMAND "${N2S_GZIP}" -n -9 -c "${CMAKE_CURRENT_SOURCE_DIR}/cmake/deb/changelog.Debian"
		OUTPUT_FILE "${CMAKE_CURRENT_BINARY_DIR}/changelog.Debian.gz" RESULT_VARIABLE l_gzip_result)
	if (NOT l_gzip_result STREQUAL "0")
		message (FATAL_ERROR "Failed to compress cmake/deb/changelog.Debian: ${l_gzip_result}")
	endif ()
	install (FILES "${CMAKE_CURRENT_BINARY_DIR}/changelog.Debian.gz" DESTINATION ${CMAKE_INSTALL_DOCDIR})

	execute_process (COMMAND "${N2S_GZIP}" -n -9 -c "${CMAKE_CURRENT_SOURCE_DIR}/docs/n2s-ctl.8"
		OUTPUT_FILE "${CMAKE_CURRENT_BINARY_DIR}/n2s-ctl.8.gz" RESULT_VARIABLE l_gzip_result)
	if (NOT l_gzip_result STREQUAL "0")
		message (FATAL_ERROR "Failed to compress docs/n2s-ctl.8: ${l_gzip_result}")
	endif ()
	install (FILES "${CMAKE_CURRENT_BINARY_DIR}/n2s-ctl.8.gz" DESTINATION ${CMAKE_INSTALL_MANDIR}/man8)
else ()
	install (FILES docs/n2s-ctl.8 DESTINATION ${CMAKE_INSTALL_MANDIR}/man8)
	install (FILES cmake/deb/changelog.Debian DESTINATION ${CMAKE_INSTALL_DOCDIR})
endif ()

install (FILES
	README.md
	README_RU.md
	BLOCKNOTE.md
	LICENSE
	NOTICE
	net2serial.conf
	net2serial_settings.conf
	${CMAKE_CURRENT_BINARY_DIR}/net2serial.service
	contrib/98-napi-gmac-txcsum.rules
	docs/UserGuide_EN.md
	docs/UserGuide_RU.md
	docs/UserGuide_EN.pdf
	docs/UserGuide_RU.pdf
	DESTINATION ${CMAKE_INSTALL_DOCDIR}
)

#	The configuration files are put to etc/ only when they are absent: an update must not
#	destroy the has been tuned working configuration.
install (CODE "
	file (MAKE_DIRECTORY \"\$ENV{DESTDIR}${N2S_CONFDIR}\")
	foreach (l_conf net2serial.conf net2serial_settings.conf)
		set (l_dst \"\$ENV{DESTDIR}${N2S_CONFDIR}/\${l_conf}\")
		if (NOT EXISTS \"\${l_dst}\")
			file (INSTALL \"${CMAKE_CURRENT_SOURCE_DIR}/\${l_conf}\"
				DESTINATION \"${N2S_CONFDIR}\")	# file (INSTALL) adds DESTDIR itself
		else ()
			message (STATUS \"Keeping the existing \${l_dst}\")
		endif ()
	endforeach ()
")

#	The systemd unit is installed only when explicitly requested (the packages do).
option (N2S_SYSTEMD_UNIT "Install the systemd unit (for the .deb and .rpm packages)" OFF)

if (N2S_SYSTEMD_UNIT)
	install (FILES ${CMAKE_CURRENT_BINARY_DIR}/net2serial.service DESTINATION /usr/lib/systemd/system)
endif ()

#	'make uninstall': removes everything from install_manifest.txt; the configuration files
#	which were kept (not overwritten) at the install time are not touched.
add_custom_target (uninstall
	COMMAND ${CMAKE_COMMAND} -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/uninstall.cmake
	COMMENT "Uninstalling by install_manifest.txt"
)


add_custom_target(files_config SOURCES
	net2serial.conf
	net2serial_settings.conf

	README.md
	BLOCKNOTE.md
)


#------------------------------------------------------------------------------------------------------
#	The .deb package: 'cpack -G DEB' in the build directory. The configuration files are conffiles -
#	dpkg keeps the has been tuned ones on an upgrade; the unit is installed disabled.
#
configure_file (cmake/deb/conffiles.in ${CMAKE_CURRENT_BINARY_DIR}/deb/conffiles @ONLY)

set (CPACK_GENERATOR			"DEB")
set (CPACK_PACKAGE_NAME			"${PROJECT_NAME}")
set (CPACK_PACKAGE_VENDOR		"StarLet Squad")
set (CPACK_PACKAGE_CONTACT		"Ruslan R. Laishev <zator@yandex.ru>")
set (CPACK_PACKAGE_DESCRIPTION_SUMMARY	"Network to Serial gateway")
set (CPACK_DEBIAN_PACKAGE_DESCRIPTION	"The gateway gives TCP clients (RAW or TELNET, with the BREAK of the line) the serial lines.
It includes a local monitoring and control utility, n2s-ctl.")
set (CPACK_PACKAGING_INSTALL_PREFIX	"${CMAKE_INSTALL_PREFIX}")
if (N2S_SYSTEMD_UNIT)						# ON, 1, TRUE, YES -> ON: the CPack config script has no
	set (N2S_PKG_UNIT ON)						# cmake_minimum_required, CMP0012 is OLD there (cmake 3.25)
else ()								# and if (NOT ON) would take ON for a variable name
	set (N2S_PKG_UNIT OFF)
endif ()
configure_file (cmake/package-config.cmake.in ${CMAKE_CURRENT_BINARY_DIR}/package-config.cmake @ONLY)
set (CPACK_PROJECT_CONFIG_FILE		"${CMAKE_CURRENT_BINARY_DIR}/package-config.cmake")
set (CPACK_DEBIAN_FILE_NAME		DEB-DEFAULT)		# <name>_<version>-<release>_<arch>.deb
set (CPACK_DEBIAN_PACKAGE_RELEASE	1)
set (CPACK_DEBIAN_PACKAGE_SECTION	"net")
set (CPACK_DEBIAN_PACKAGE_HOMEPAGE	"https://github.com/napilab/net2serial")

#	libc6 (>= ...) by dpkg-shlibdeps; a cross build for an architecture which Debian 12 has no more
#	(mips) has no libc6:<arch> package for dpkg-shlibdeps to look at: -DN2S_DEB_SHLIBDEPS=OFF
#	gives the only dependency - the glibc of the build - explicitly.
option (N2S_DEB_SHLIBDEPS "Dependencies of the .deb by dpkg-shlibdeps" ON)

if (N2S_DEB_SHLIBDEPS)
	set (CPACK_DEBIAN_PACKAGE_SHLIBDEPS	ON)
else ()
	set (CPACK_DEBIAN_PACKAGE_SHLIBDEPS	OFF)
	set (CPACK_DEBIAN_PACKAGE_DEPENDS	"libc6 (>= 2.34)")
	if (N2S_ATOMIC_LIB)						# MIPS32: the 64 bits atomics from libatomic
		string (APPEND CPACK_DEBIAN_PACKAGE_DEPENDS ", libatomic1")
	endif ()
endif ()
set (CPACK_DEBIAN_PACKAGE_CONTROL_EXTRA
	${CMAKE_CURRENT_BINARY_DIR}/deb/conffiles
	${CMAKE_CURRENT_SOURCE_DIR}/cmake/deb/postinst
	${CMAKE_CURRENT_SOURCE_DIR}/cmake/deb/prerm
	${CMAKE_CURRENT_SOURCE_DIR}/cmake/deb/postrm
)
set (CPACK_DEBIAN_PACKAGE_CONTROL_STRICT_PERMISSION ON)

#	A cross build names the architecture of the package: dpkg of the build host would give its own
set (N2S_DEB_ARCH "" CACHE STRING "The Debian architecture of the .deb of a cross build (armhf, mips, mipsel, mips64el)")

if (N2S_DEB_ARCH)
	set (CPACK_DEBIAN_PACKAGE_ARCHITECTURE "${N2S_DEB_ARCH}")
endif ()

#------------------------------------------------------------------------------------------------------
#	The .rpm package: 'cpack -G RPM' in the build directory (needs rpmbuild). The same file layout as
#	of the .deb; the configuration files are %config(noreplace) - rpm keeps the tuned ones
#	on an upgrade; the unit is installed disabled, the scriptlets are cmake/rpm/{post,preun,postun}.
#
#	The dependency scan of rpmbuild is off: the host of a cross build cannot scan a foreign ELF, so
#	the only run-time requirement - the glibc of the build (2.34, Debian 12) - is given explicitly.
#	yaLIBCFG and StarLet are linked statically - nothing else is needed.
#
set (CPACK_RPM_FILE_NAME		RPM-DEFAULT)		# <name>-<version>-<release>.<arch>.rpm
set (CPACK_RPM_PACKAGE_RELEASE		1)
set (CPACK_RPM_PACKAGE_LICENSE		"Apache-2.0")		# see LICENSE, NOTICE
set (CPACK_RPM_PACKAGE_GROUP		"Applications/Communications")
set (CPACK_RPM_PACKAGE_URL		"https://github.com/napilab/net2serial")
set (CPACK_RPM_PACKAGE_AUTOREQPROV	OFF)
set (CPACK_RPM_PACKAGE_REQUIRES		"glibc >= 2.34")
if (N2S_ATOMIC_LIB)
	string (APPEND CPACK_RPM_PACKAGE_REQUIRES ", libatomic")		# AUTOREQPROV is OFF
endif ()
set (CPACK_RPM_POST_INSTALL_SCRIPT_FILE		${CMAKE_CURRENT_SOURCE_DIR}/cmake/rpm/post)
set (CPACK_RPM_PRE_UNINSTALL_SCRIPT_FILE	${CMAKE_CURRENT_SOURCE_DIR}/cmake/rpm/preun)
set (CPACK_RPM_POST_UNINSTALL_SCRIPT_FILE	${CMAKE_CURRENT_SOURCE_DIR}/cmake/rpm/postun)
set (CPACK_PACKAGE_RELOCATABLE		OFF)			# the unit is in /usr/lib/...: not relocatable
set (CPACK_RPM_PACKAGE_DESCRIPTION	"A yet another Network to Serial gateway: the TCP clients (RAW or TELNET) to the RS-485/RS-232 serial lines.
The unit net2serial.service is installed disabled: tune the settings file, then 'systemctl enable --now net2serial'.")
set (CPACK_RPM_USER_FILELIST
	"%config(noreplace) ${N2S_CONFDIR}/net2serial.conf"
	"%config(noreplace) ${N2S_CONFDIR}/net2serial_settings.conf"
)

#	CPack marks the files installed to an absolute path (the unit) as %config, and owns the
#	directories of systemd: the unit is an ordinary file, the directories belong to systemd.
if (N2S_SYSTEMD_UNIT)
	list (APPEND CPACK_RPM_USER_FILELIST "%attr(0644,root,root) /usr/lib/systemd/system/net2serial.service")
endif ()
set (CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION "/usr/lib/systemd;/usr/lib/systemd/system;/usr/sbin;/usr/share/man;/usr/share/man/man8")

#	A cross build names the architecture of the package (x86_64, armv7hl, aarch64, mips, mipsel,
#	mips64el) - CPack takes the one of the build host otherwise. The binary is of a foreign
#	architecture: rpmbuild must neither strip it by the strip of the host nor make a debuginfo.
set (N2S_RPM_ARCH "" CACHE STRING "The rpm architecture of the .rpm of a cross build (armv7hl, mips, mipsel, mips64el)")

set (CPACK_RPM_SPEC_MORE_DEFINE "%define _build_id_links none")		# no /usr/lib/.build-id/ links

if (N2S_RPM_ARCH)
	set (CPACK_RPM_PACKAGE_ARCHITECTURE "${N2S_RPM_ARCH}")
	set (CPACK_RPM_SPEC_MORE_DEFINE "%define _build_id_links none
%define __os_install_post %{nil}
%define debug_package %{nil}")
endif ()

include (CPack)
