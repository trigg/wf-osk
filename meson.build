project(
	'wf-simple-osk',
	'c',
	'cpp',
	version: '0.1',
	license: 'MIT',
	meson_version: '>=0.43.0',
	default_options: [
		'cpp_std=c++17',
		'c_std=c11',
		'warning_level=2',
		'werror=false',
	],
)

wayfire = dependency('wayfire')
gtkmm = dependency('gtkmm-4.0')
xkb = dependency('xkbcommon')
xkbregistry = dependency('xkbregistry')
wayland_client = dependency('wayland-client')
wayland_protos = dependency('wayland-protocols')
gtkls = dependency('gtk4-layer-shell-0', version: '>=1.3.0')
json = subproject('wf-json').get_variable('wfjson')

resource_dir = join_paths(get_option('prefix'), 'share', 'wf-osk')
metadata_dir = join_paths(resource_dir, 'metadata')

add_project_link_arguments(['-rdynamic'], language: 'cpp')
add_project_arguments(['-Wno-unused-parameter'], language: 'cpp')

subdir('metadata')
subdir('data')
subdir('proto')
subdir('src')

install_data(
	'wf-osk.desktop',
	install_dir: '@0@/share/applications'.format(get_option('prefix')),
)