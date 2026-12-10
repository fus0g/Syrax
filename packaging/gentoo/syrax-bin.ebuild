# SPDX-License-Identifier: MIT
# Binary ebuild of Syrax @VERSION@. Release tarball SHA-256: @SHA256@
# Put it in a local overlay under app-text/syrax-bin/ and run `ebuild <file> manifest`.

EAPI=8

inherit desktop xdg

DESCRIPTION="Offline LaTeX editor with live PDF preview"
HOMEPAGE="https://github.com/fus0g/syrax"
SRC_URI="https://github.com/fus0g/syrax/releases/download/v${PV}/syrax-${PV}-linux-x86_64.tar.xz"
S="${WORKDIR}/syrax-${PV}"

LICENSE="MIT"
SLOT="0"
KEYWORDS="-* ~amd64"
RESTRICT="strip"

RDEPEND="
	>=sys-libs/glibc-2.38
	dev-libs/wayland
	media-libs/vulkan-loader
	x11-libs/libxkbcommon
"

QA_PREBUILT="*"

src_install() {
	insinto /opt/syrax
	doins -r lib share
	exeinto /opt/syrax/bin
	doexe bin/syrax
	echo managed > "${T}/INSTALL_FORMAT"   # Portage updates it, not Syrax
	insinto /opt/syrax/share/syrax
	doins "${T}/INSTALL_FORMAT"
	dosym ../../opt/syrax/bin/syrax /usr/bin/syrax
	domenu share/applications/syrax.desktop
	local f
	for f in share/icons/hicolor/*/apps/syrax.*; do
		insinto "/usr/${f%/*}"
		doins "${f}"
	done
}
