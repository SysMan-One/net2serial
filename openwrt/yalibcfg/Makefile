#++
#	FACILITY: A yet another Network to Serial gateway - the OpenWrt feed
#
#	DESCRIPTION: yaLIBCFG, a static library net2serial reads its settings file with (the
#		libconfig syntax, a schema, the positional diagnostics). A build-only package: nothing
#		goes to the device, the library and the find_package(yaLIBCFG) files are put into the
#		staging directory of the SDK. It is built on StarLet (../starlet).
#
#	AUTHOR: StarLet Squad and Ruslan R. Laishev (AKA: BadAss SysMan)
#
#	CREATION DATE: 06-DEC-2026
#
#	MODIFICATION HISTORY:
#
#	06-DEC-2026	RRL	Initial revision: the release X.01-04 (1.4.0, 38cf7b5) - net2serial needs 1.4 at least.
#--

include $(TOPDIR)/rules.mk

PKG_NAME:=yalibcfg
PKG_VERSION:=1.4.0
PKG_RELEASE:=1

PKG_SOURCE_PROTO:=git
PKG_SOURCE_URL:=https://github.com/SysMan-One/yaLIBCFG.git
PKG_SOURCE_VERSION:=38cf7b5e6b13eed2846897703d02accbcc00917d
PKG_MIRROR_HASH:=skip

PKG_LICENSE:=Apache-2.0
PKG_LICENSE_FILES:=LICENSE
PKG_MAINTAINER:=Ruslan R. Laishev <zator@yandex.ru>

PKG_BUILD_DEPENDS:=starlet
PKG_INSTALL:=1

include $(INCLUDE_DIR)/package.mk
include $(INCLUDE_DIR)/cmake.mk

CMAKE_OPTIONS += -DYALIBCFG_M_HELPLIB=OFF -DYALIBCFG_M_EXAMPLES=OFF -DYALIBCFG_M_TESTS=OFF

define Package/yalibcfg
  SECTION:=libs
  CATEGORY:=Libraries
  TITLE:=yaLIBCFG configuration trees (a static library, build only)
  URL:=https://github.com/SysMan-One/yaLIBCFG
  BUILDONLY:=1
endef

define Package/yalibcfg/description
 yaLIBCFG: configuration files in the libconfig syntax, with a schema
 validation and the positional diagnostics. A static library: the programs
 are linked with it, nothing is installed on the device.
endef

define Build/InstallDev
	$(INSTALL_DIR) $(1)/usr
	$(CP) $(PKG_INSTALL_DIR)/usr/* $(1)/usr/
endef

$(eval $(call BuildPackage,yalibcfg))
