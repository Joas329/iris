executable('iris-camera',
  'main.c',
  'camera/camera.c',
  'camera/camera_parameters.c',
  include_directories: inc,
  dependencies: [gtk, adw, camera2ndk],
  c_args: '-DG_LOG_DOMAIN="iris"',
  install: true,
)
