# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Furi Labs
# Copyright (C) 2026 Joaquin Philco <joaquin@furilabs.com>

executable('iris-camera',
  'main.c',
  'viewfinder/viewfinder.c',
  'viewfinder/preview.c',
  'camera/camera.c',
  'camera/camera_parameters.c',
  'top_menu_bar/top_menu_bar.c',
  include_directories: inc,
  dependencies: [gtk, adw, camera2ndk, m],
  c_args: '-DG_LOG_DOMAIN="iris"',
  install: true,
)
