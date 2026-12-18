install_data(
  'org.freedesktop.miracle.conf',
  install_dir: join_paths(get_option('sysconfdir'), 'dbus-1', 'system.d')
)

install_data('miracle-gst', 'gstplayer', 'uibc-viewer', 'miracle-gui',
  install_dir: get_option('bindir'),
  install_mode: 'rwxr-xr-x')

# miracle-gui: privileged helper started through pkexec, its polkit action
# and the desktop entry
install_data('miracle-gui-helper',
  install_dir: get_option('libexecdir'),
  install_mode: 'rwxr-xr-x')

configure_file(
  input: 'org.freedesktop.miracle.gui.policy',
  output: 'org.freedesktop.miracle.gui.policy',
  configuration: {
    'LIBEXECDIR': join_paths(get_option('prefix'), get_option('libexecdir')),
  },
  install_dir: join_paths(get_option('datadir'), 'polkit-1', 'actions'))

install_data('org.freedesktop.miracle.Gui.desktop',
  install_dir: join_paths(get_option('datadir'), 'applications'))

install_data(
  'miracle-wifid', 'miracle-sinkctl', 'miracle-wifictl',
  install_dir: join_paths(get_option('datadir'), 'bash-completion', 'completions')
)
