# Release-only derivative of the x64-windows triplet, used by CI.
#
# Without VCPKG_BUILD_TYPE=release, vcpkg installs debug dep variants too,
# and its toolchain puts the DEBUG tree first in the search paths whenever
# CMAKE_BUILD_TYPE is unset or Debug — which is exactly the state of a
# multi-config (Visual Studio) generator at configure time. pkg_check_modules
# then resolves gumbo.pc / webp.pc from the debug tree, and every Release
# link pulls /MDd-built import libs:
#   LINK : warning LNK4098: defaultlib 'MSVCRTD' conflicts with use of other
#   libs (seen on test_html_parser.vcxproj and every other gumbo/webp target)
# because the debug gumbo/webp were compiled with the debug CRT. A debug CRT
# DLL would also refuse to load against a release app at runtime, so this is
# a real mismatch, not cosmetic noise.
#
# Release-only removes the debug tree entirely (nothing can resolve into it)
# and roughly halves the vcpkg dependency build time on the runners.
set(VCPKG_TARGET_ARCHITECTURE x64)
set(VCPKG_CRT_LINKAGE dynamic)
set(VCPKG_LIBRARY_LINKAGE dynamic)
set(VCPKG_BUILD_TYPE release)
