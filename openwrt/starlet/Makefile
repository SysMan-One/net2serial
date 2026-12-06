#++
#	FACILITY: A yet another Network to Serial gateway - the OpenWrt feed
#
#	DESCRIPTION: The StarLet set (UTILITY$ROUTINES), a static library net2serial is linked
#		with. A build-only package: nothing goes to the device, the library and the
#		find_package(StarLet) files are put into the staging directory of the SDK.
#
#	AUTHOR: StarLet Squad and Ruslan R. Laishev (AKA: BadAss SysMan)
#
#	CREATION DATE: 06-DEC-2026
#
#	MODIFICATION HISTORY:
#
#	06-DEC-2026	RRL	Initial revision: StarLet 1.9.11 (01f9b05), net2serial needs 1.9.11 at least.
#--

include $(TOPDIR)/rules.mk

PKG_NAME:=starlet
PKG_VERSION:=1.9.11
PKG_RELEASE:=1

PKG_SOURCE_PROTO:=git
PKG_SOURCE_URL:=https://gitlab.com/SysMan-One/utility_routines.git
PKG_SOURCE_VERSION:=01f9b0571b7b7680fa7fcda50aaeb379b5c59b2b
PKG_MIRROR_HASH:=skip

PKG_LICENSE:=Apache-2.0
PKG_LICENSE_FILES:=LICENSE
PKG_MAINTAINER:=Ruslan R. Laishev <zator@yandex.ru>

PKG_INSTALL:=1

include $(INCLUDE_DIR)/package.mk
include $(INCLUDE_DIR)/cmake.mk

CMAKE_OPTIONS += -DBUILD_TESTING=OFF

define Package/starlet
  SECTION:=libs
  CATEGORY:=Libraries
  TITLE:=StarLet utility routines (a static library, build only)
  URL:=https://gitlab.com/SysMan-One/utility_routines
  BUILDONLY:=1
endef

define Package/starlet/description
 The StarLet set of the OpenVMS-styled utility routines: messages, logging,
 the command line. A static library: the programs are linked with it, nothing
 is installed on the device.
endef

define Build/InstallDev
	$(INSTALL_DIR) $(1)/usr
	$(CP) $(PKG_INSTALL_DIR)/usr/* $(1)/usr/
endef

$(eval $(call BuildPackage,starlet))
