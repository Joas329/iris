# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Furi Labs
# Copyright (C) 2026 Joaquin Philco <joaquin@furilabs.com>

gnome = import('gnome')

resources = gnome.compile_resources('iris-resources',
  'iris.gresource.xml',
  c_name: 'iris',
)

executable('iris-camera',
  'main.c',
  'viewfinder/viewfinder.c',
  'viewfinder/preview.c',
  'camera/camera.c',
  'camera/preview_stream.c',
  'camera/photo_stream.c',
  'camera/video_stream.c',
  'camera/audio_stream.c',
  'camera/camera_parameters.c',
  'top_menu_bar/top_menu_bar.c',
  'top_menu_bar/aspect_ratio.c',
  'top_menu_bar/resolution.c',
  'bottom_menu_bar/bottom_bar.c',
  'bottom_menu_bar/shutter.c',
  resources,
  include_directories: inc,
  dependencies: [gtk, adw, camera2ndk, pulse, pulse_simple, m],
  c_args: '-DG_LOG_DOMAIN="iris"',
  install: true,
)
