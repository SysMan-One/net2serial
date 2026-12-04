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
#
#	MODIFICATION HISTORY:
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
#   pair is the single source of the revision, X.00-08ECO01 -> REV 00.08.01 -> VERSION 0.8.1.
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
install (TARGETS ${N2S_TARGET} ${N2S_CTL_TARGET}
	RUNTIME DESTINATION ${CMAKE_INSTALL_SBINDIR}
)

find_program (N2S_GZIP gzip)
set_property (DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/docs/n2s-ctl.8")
if (N2S_GZIP)
	execute_process (COMMAND "${N2S_GZIP}" -n -9 -c "${CMAKE_CURRENT_SOURCE_DIR}/docs/n2s-ctl.8"
		OUTPUT_FILE "${CMAKE_CURRENT_BINARY_DIR}/n2s-ctl.8.gz" RESULT_VARIABLE l_gzip_result)
	if (NOT l_gzip_result STREQUAL "0")
		message (FATAL_ERROR "Failed to compress docs/n2s-ctl.8: ${l_gzip_result}")
	endif ()
	install (FILES "${CMAKE_CURRENT_BINARY_DIR}/n2s-ctl.8.gz" DESTINATION ${CMAKE_INSTALL_MANDIR}/man8)
else ()
	install (FILES docs/n2s-ctl.8 DESTINATION ${CMAKE_INSTALL_MANDIR}/man8)
endif ()

install (FILES
	README.md
	README_RU.md
	BLOCKNOTE.md
	net2serial.conf
	net2serial_settings.conf
	docs/UserGuide_EN.md
	docs/UserGuide_RU.md
	docs/UserGuide_EN.pdf
	docs/UserGuide_RU.pdf
	DESTINATION ${CMAKE_INSTALL_DOCDIR}
)

#	The configuration files are put to etc/ only when they are absent: an update must not
#	destroy the has been tuned working configuration.
install (CODE "
	file (MAKE_DIRECTORY \"\$ENV{DESTDIR}${CMAKE_INSTALL_FULL_SYSCONFDIR}/net2serial\")
	foreach (l_conf net2serial.conf net2serial_settings.conf)
		set (l_dst \"\$ENV{DESTDIR}${CMAKE_INSTALL_FULL_SYSCONFDIR}/net2serial/\${l_conf}\")
		if (NOT EXISTS \"\${l_dst}\")
			file (INSTALL \"${CMAKE_CURRENT_SOURCE_DIR}/\${l_conf}\"
				DESTINATION \"${CMAKE_INSTALL_FULL_SYSCONFDIR}/net2serial\")	# file (INSTALL) adds DESTDIR itself
		else ()
			message (STATUS \"Keeping the existing \${l_dst}\")
		endif ()
	endforeach ()
")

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
