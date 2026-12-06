#++
#	FACILITY: A yet another Network to Serial gateway - the OpenWrt feed
#
#	DESCRIPTION: The gateway package for OpenWrt: .ipk by the 24.10 SDK, .apk by the 25.12 one.
#		The sources are the tree this feed lives in (../../), not a download: a build of
#		the feed builds exactly its own commit. The version follows __REV__ of
#		src/main.c, as the .deb one does (REV 00.08.01 -> 0.8.1).
#
#		yaLIBCFG and StarLet are linked statically (../yalibcfg, ../starlet): the
#		package has no dependencies and is installed with no network.
#
#		The service is installed disabled, as in the .deb: the settings file has to be tuned
#		first, then 'uci set net2serial.main.enabled=1 && uci commit net2serial' and
#		'/etc/init.d/net2serial start'.
#
#	AUTHOR: StarLet Squad and Ruslan R. Laishev (AKA: BadAss SysMan)
#
#	CREATION DATE: 06-DEC-2026
#
#	MODIFICATION HISTORY:
#
#	06-DEC-2026	RRL	Initial revision (modelled on the feed of mbus-gw-t2r): the package carries the
#				control utility /usr/sbin/n2s-ctl too; -DN2S_TESTS=OFF - the CTest tests are not
#				for a cross build (tests/ is not copied).
#--

include $(TOPDIR)/rules.mk

N2S_TOPDIR:=$(abspath $(CURDIR)/../..)

PKG_NAME:=net2serial
PKG_VERSION:=$(shell sed -n 's/.*__REV__[[:space:]]*"0*\([0-9][0-9]*\)\.0*\([0-9][0-9]*\)\.0*\([0-9][0-9]*\)".*/\1.\2.\3/p' $(N2S_TOPDIR)/src/main.c)
PKG_RELEASE:=1

PKG_LICENSE:=Apache-2.0
PKG_LICENSE_FILES:=LICENSE
PKG_MAINTAINER:=Ruslan R. Laishev <zator@yandex.ru>

PKG_BUILD_DEPENDS:=starlet yalibcfg
PKG_INSTALL:=1

include $(INCLUDE_DIR)/package.mk
include $(INCLUDE_DIR)/cmake.mk

CMAKE_OPTIONS += -DN2S_TESTS=OFF

define Package/net2serial
  SECTION:=net
  CATEGORY:=Network
  TITLE:=A yet another Network to Serial gateway
  URL:=https://github.com/napilab/net2serial
  # libatomic: the 64 bits __atomic_*() of a 32 bits CPU (MIPS32, ARMv5, PowerPC)
  DEPENDS:=+(arm||armeb||mips||mipsel||powerpc):libatomic
endef

define Package/net2serial/description
 The Network to Serial gateway: gives TCP clients (RAW or TELNET, with the
 BREAK of the line) the serial lines (RS-232/RS-485, USB adapters). See
 the User Guide: https://github.com/napilab/net2serial
endef

define Package/net2serial/conffiles
/etc/config/net2serial
/etc/net2serial/net2serial.conf
/etc/net2serial/net2serial_settings.conf
endef

#	The local tree instead of a download; what CMakeLists.txt installs must be here
define Build/Prepare
	$(INSTALL_DIR) $(PKG_BUILD_DIR)
	$(CP) $(N2S_TOPDIR)/CMakeLists.txt $(N2S_TOPDIR)/cmake $(N2S_TOPDIR)/src $(N2S_TOPDIR)/contrib \
		$(N2S_TOPDIR)/docs $(N2S_TOPDIR)/*.conf $(N2S_TOPDIR)/*.md \
		$(N2S_TOPDIR)/LICENSE $(N2S_TOPDIR)/NOTICE $(PKG_BUILD_DIR)/
endef

#	The binaries (the gateway, n2s-ctl), the configuration and the procd service only: no docs on a
#	flash of 8..16 MB. n2s-ctl talks to the gateway over /var/run/net2serial.sock (the default /CONTROL).
define Package/net2serial/install
	$(INSTALL_DIR) $(1)/usr/sbin $(1)/etc/net2serial $(1)/etc/init.d $(1)/etc/config
	$(INSTALL_BIN) $(PKG_INSTALL_DIR)/usr/sbin/net2serial $(PKG_INSTALL_DIR)/usr/sbin/n2s-ctl $(1)/usr/sbin/
	$(INSTALL_DATA) $(PKG_BUILD_DIR)/net2serial.conf $(PKG_BUILD_DIR)/net2serial_settings.conf $(1)/etc/net2serial/
	$(INSTALL_BIN) ./files/net2serial.init $(1)/etc/init.d/net2serial
	$(INSTALL_CONF) ./files/net2serial.config $(1)/etc/config/net2serial
endef

$(eval $(call BuildPackage,net2serial))
