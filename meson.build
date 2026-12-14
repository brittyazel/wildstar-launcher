# meson.build - build definition for Wildstar Launcher
#
# Cross-compiles the launcher (a Windows GUI executable) with MinGW-w64. See the README for the
# commands.
#
# SPDX-License-Identifier: AGPL-3.0-or-later
# Part of Wildstar Launcher. See the LICENSE file in the repository root.

project(
    'wildstar-launcher', 'c',
    version : '0.2.0',
    license : 'AGPL-3.0-or-later',
    default_options : [
        'c_std=c23,c2x',
        'warning_level=2',
        'werror=true',
        'buildtype=plain',
        'optimization=2',
        'debug=false',
        'strip=true'
    ]
)

if host_machine.system() != 'windows'
    error('wildstar-launcher is a Windows program; configure with a MinGW-w64 cross file, e.g. --cross-file cross/mingw64.txt')
endif

windows = import('windows')

# a non-static function must be declared in a header ("public means in a header"); anything else is
# accidentally public and fails the build
add_project_arguments('-Wmissing-prototypes', language : 'c')

# --------------------------------------------------------------
# ------------------------- Sources ----------------------------
# --------------------------------------------------------------
sources = files(
    'src/install_path.c',
    'src/launcher.c',
    'src/main.c',
    'src/main_window.c',
    'src/patchindex_check.c',
    'src/settings.c',
    'src/theme.c',
    'src/widgets.c'
)

# Embedded resources (icon, fonts, manifest). Paths in the .rc are relative to the repo root.
resources = windows.compile_resources(
    'src/resources.rc',
    include_directories : include_directories('.', 'src'),
    depend_files : files(
        'src/app.manifest',
        'src/resource_ids.h',
        'assets/fonts/Inter-Regular-latinsubset.ttf',
        'assets/fonts/Inter-SemiBold-latinsubset.ttf',
        'assets/fonts/Inter-Bold-latinsubset.ttf',
        'assets/images/wildstar-logo.ico'
    )
)

cc = meson.get_compiler('c')
deps = [
    cc.find_library('ole32'),
    cc.find_library('gdi32'),
    cc.find_library('shell32')
]

# --------------------------------------------------------------
# ------------------------- Launcher ---------------------------
# --------------------------------------------------------------
executable(
    'wildstar-launcher', sources, resources,
    dependencies : deps,
    win_subsystem : 'windows',
    # -s strips the symbols and the debug info that the MinGW runtime objects carry; Meson's own
    # strip option only applies at `meson install`
    link_args : ['-static-libgcc', '-s']
)
