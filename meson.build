# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Furi Labs
# Copyright (C) 2026 Joaquin Philco <joaquin@furilabs.com>

project('iris', 'c',
  version: '0.1.0',
  license: 'GPL-3.0-or-later',
  license_files: 'LICENSE',
  default_options: ['c_std=gnu11', 'warning_level=2'],
)

gtk = dependency('gtk4')
adw = dependency('libadwaita-1')
camera2ndk = dependency('camera2ndk')
pulse = dependency('libpulse')
pulse_simple = dependency('libpulse-simple')
m = meson.get_compiler('c').find_library('m', required: false)

inc = include_directories('include')

subdir('src')
